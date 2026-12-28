#include "systemmodules.h"

#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHostInfo>
#include <QImage>
#include <QMimeData>
#include <QNetworkInterface>
#include <QOperatingSystemVersion>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QScreen>
#include <QSysInfo>
#include <QThread>
#include <QUrl>
#include <algorithm>
#include <cmath>
#include <vector>

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <tlhelp32.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>

namespace ap {
namespace {

using Kind = ModuleFieldKind;

ModuleField field(const QString& key, const QString& label, Kind kind = Kind::Text,
                  const QString& initial = {}, bool required = false)
{
    return {key, label, kind, initial, {}, required};
}

ModuleField choices(const QString& key, const QString& label,
                    const QVector<QPair<QString, QString>>& list)
{
    return {key, label, Kind::Choice, list.isEmpty() ? QString() : list.first().second, list, false};
}

class SysOp {
public:
    SysOp(const Step& step, ExecutionContext& context, QString& error)
        : step(step), context(context), error(error) {}

    QString raw(const QString& key) const
    {
        if (step.parameters.contains(key))
            return step.parameters.value(key);
        for (const auto& f : systemModuleFields(step.type)) {
            if (f.key == key)
                return f.initial;
        }
        return {};
    }

    QVariant value(const QString& key)
    {
        if (!ok)
            return {};
        QVariant resolved;
        if (!context.resolve(raw(key), resolved, error))
            ok = false;
        return resolved;
    }

    QString text(const QString& key)
    {
        return ExecutionContext::text(value(key));
    }

    bool flag(const QString& key)
    {
        bool result = false;
        if (!ExecutionContext::boolean(value(key), result))
            fail(QStringLiteral("选项需要布尔值：%1").arg(key));
        return result;
    }

    bool fail(const QString& message)
    {
        if (error.isEmpty())
            error = message;
        ok = false;
        return false;
    }

    bool commitOutputs(const QMap<QString, QVariant>& values)
    {
        auto next = context;
        for (auto it = values.cbegin(); it != values.cend(); ++it) {
            const auto target = raw(it.key());
            if (!target.isEmpty() && !next.assign(target, it.value(), error))
                return false;
        }
        context = std::move(next);
        return true;
    }

    bool failOrRecover(const QString& message, bool stopIfFail,
                       const QMap<QString, QVariant>& extraOutputs = {})
    {
        if (stopIfFail)
            return fail(message);
        auto outputs = extraOutputs;
        outputs.insert(QStringLiteral("isSuccess"), false);
        auto next = context;
        for (auto it = outputs.cbegin(); it != outputs.cend(); ++it) {
            const auto target = raw(it.key());
            if (!target.isEmpty() && !next.assign(target, it.value(), error))
                return false;
        }
        context = std::move(next);
        error.clear();
        return true;
    }

    const Step& step;
    ExecutionContext& context;
    QString& error;
    bool ok = true;
};

bool copyPathRecursive(const QString& srcPath, const QString& dstPath, bool overwrite,
                       const std::function<bool()>& cancelled, QString& error)
{
    if (cancelled && cancelled()) {
        error = QStringLiteral("文件复制已取消。");
        return false;
    }
    const QFileInfo srcInfo(srcPath);
    if (!srcInfo.exists()) {
        error = QStringLiteral("源路径不存在：%1").arg(srcPath);
        return false;
    }
    if (srcInfo.isFile() || srcInfo.isSymLink()) {
        const QFileInfo dstInfo(dstPath);
        QString targetFile = dstPath;
        if (dstInfo.exists() && dstInfo.isDir())
            targetFile = QDir(dstPath).filePath(srcInfo.fileName());
        const QFileInfo finalInfo(targetFile);
        if (!QDir().mkpath(finalInfo.absolutePath())) {
            error = QStringLiteral("无法创建目标目录：%1").arg(finalInfo.absolutePath());
            return false;
        }
        if (finalInfo.exists()) {
            if (!overwrite) {
                error = QStringLiteral("目标文件已存在：%1").arg(targetFile);
                return false;
            }
            if (!QFile::remove(targetFile)) {
                error = QStringLiteral("无法覆盖目标文件：%1").arg(targetFile);
                return false;
            }
        }
        if (!QFile::copy(srcPath, targetFile)) {
            error = QStringLiteral("复制文件失败：%1 -> %2").arg(srcPath, targetFile);
            return false;
        }
        return true;
    }

    // Directory copy
    const QString canonicalSrc = QDir::cleanPath(srcInfo.absoluteFilePath());
    const QString canonicalDst = QDir::cleanPath(QFileInfo(dstPath).absoluteFilePath());
    if (canonicalDst.compare(canonicalSrc, Qt::CaseInsensitive) == 0
        || canonicalDst.startsWith(canonicalSrc + QLatin1Char('/'), Qt::CaseInsensitive)) {
        error = QStringLiteral("不能将目录复制到其自身或子目录中。");
        return false;
    }
    if (!QDir().mkpath(dstPath)) {
        error = QStringLiteral("无法创建目标目录：%1").arg(dstPath);
        return false;
    }
    const QDir dir(srcPath);
    const auto entries = dir.entryInfoList(QDir::NoDotAndDotDot | QDir::AllEntries | QDir::Hidden | QDir::System);
    for (const auto& entry : entries) {
        if (!copyPathRecursive(entry.absoluteFilePath(), QDir(dstPath).filePath(entry.fileName()),
                               overwrite, cancelled, error)) {
            return false;
        }
    }
    return true;
}

bool sendPathToRecycleBin(const QString& path, QString& error)
{
    const QString native = QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath());
    if (!QFileInfo::exists(native)) {
        error = QStringLiteral("路径不存在：%1").arg(path);
        return false;
    }
    std::wstring wide = native.toStdWString();
    wide.push_back(L'\0');
    wide.push_back(L'\0');
    SHFILEOPSTRUCTW op{};
    op.wFunc = FO_DELETE;
    op.pFrom = wide.c_str();
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
    const int rc = SHFileOperationW(&op);
    if (rc != 0 || op.fAnyOperationsAborted) {
        error = QStringLiteral("移至回收站失败（错误码 %1）。").arg(rc);
        return false;
    }
    return true;
}

bool matchFilterPatterns(const QString& fileName, const QString& filter, bool useRegex)
{
    if (filter.trimmed().isEmpty())
        return true;
    if (useRegex) {
        const QRegularExpression rx(filter, QRegularExpression::CaseInsensitiveOption);
        return rx.isValid() && rx.match(fileName).hasMatch();
    }
    const auto patterns = filter.split(QRegularExpression(QStringLiteral("[;；,，]+")), Qt::SkipEmptyParts);
    for (const auto& raw : patterns) {
        const auto pat = raw.trimmed();
        if (pat.isEmpty())
            continue;
        const auto rx = QRegularExpression::fromWildcard(pat, Qt::CaseInsensitive);
        if (rx.match(fileName).hasMatch())
            return true;
    }
    return false;
}

QString winText(HWND hwnd)
{
    if (!hwnd || !IsWindow(hwnd))
        return {};
    const int len = GetWindowTextLengthW(hwnd);
    if (len <= 0)
        return {};
    std::wstring buf(static_cast<size_t>(len) + 1, L'\0');
    const int written = GetWindowTextW(hwnd, buf.data(), len + 1);
    return QString::fromWCharArray(buf.c_str(), written);
}

QString winClass(HWND hwnd)
{
    if (!hwnd || !IsWindow(hwnd))
        return {};
    wchar_t buf[256]{};
    const int written = GetClassNameW(hwnd, buf, 255);
    return QString::fromWCharArray(buf, written);
}

QString procExePath(DWORD pid)
{
    if (!pid)
        return {};
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h)
        return {};
    wchar_t buf[MAX_PATH * 4]{};
    DWORD size = MAX_PATH * 4;
    QString out;
    if (QueryFullProcessImageNameW(h, 0, buf, &size))
        out = QString::fromWCharArray(buf, static_cast<int>(size));
    CloseHandle(h);
    return out;
}

struct WindowSearchSpec {
    QString title;
    QString className;
    QString procFilter;
    bool useRegex = false;
    bool onlyVisible = true;
    HWND matched = nullptr;
};

BOOL CALLBACK findWindowCallback(HWND hwnd, LPARAM lParam)
{
    auto* spec = reinterpret_cast<WindowSearchSpec*>(lParam);
    if (spec->onlyVisible && !IsWindowVisible(hwnd))
        return TRUE;
    const auto matchText = [&](const QString& actual, const QString& expected) {
        if (expected.isEmpty())
            return true;
        if (spec->useRegex) {
            const QRegularExpression rx(expected, QRegularExpression::CaseInsensitiveOption);
            return rx.isValid() && rx.match(actual).hasMatch();
        }
        return actual.contains(expected, Qt::CaseInsensitive);
    };
    if (!matchText(winText(hwnd), spec->title))
        return TRUE;
    if (!matchText(winClass(hwnd), spec->className))
        return TRUE;
    if (!spec->procFilter.isEmpty()) {
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        bool pidOk = false;
        const auto wantedPid = spec->procFilter.toULongLong(&pidOk);
        if (pidOk) {
            if (pid != wantedPid)
                return TRUE;
        } else {
            QString wanted = spec->procFilter.trimmed();
            if (wanted.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive))
                wanted.chop(4);
            const auto actual = QFileInfo(procExePath(pid)).completeBaseName();
            if (actual.compare(wanted, Qt::CaseInsensitive) != 0)
                return TRUE;
        }
    }
    spec->matched = hwnd;
    return FALSE;
}

BOOL CALLBACK enumChildCallback(HWND hwnd, LPARAM lParam)
{
    auto* list = reinterpret_cast<QVariantList*>(lParam);
    QVariantMap item;
    item.insert(QStringLiteral("handle"), static_cast<qulonglong>(reinterpret_cast<quintptr>(hwnd)));
    item.insert(QStringLiteral("title"), winText(hwnd));
    item.insert(QStringLiteral("className"), winClass(hwnd));
    item.insert(QStringLiteral("isVisible"), static_cast<bool>(IsWindowVisible(hwnd)));
    RECT rc{};
    if (GetWindowRect(hwnd, &rc)) {
        item.insert(QStringLiteral("x"), static_cast<int>(rc.left));
        item.insert(QStringLiteral("y"), static_cast<int>(rc.top));
        item.insert(QStringLiteral("width"), static_cast<int>(rc.right - rc.left));
        item.insert(QStringLiteral("height"), static_cast<int>(rc.bottom - rc.top));
    }
    list->append(item);
    return TRUE;
}

bool parseUIntParam(const QString& text, quint64& out)
{
    const auto trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        out = 0;
        return true;
    }
    bool ok = false;
    if (trimmed.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive))
        out = trimmed.mid(2).toULongLong(&ok, 16);
    else
        out = trimmed.toULongLong(&ok, 10);
    return ok;
}

bool parseIntPtrParam(const QString& text, qint64& out)
{
    const auto trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        out = 0;
        return true;
    }
    bool ok = false;
    if (trimmed.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive)) {
        const auto u = trimmed.mid(2).toULongLong(&ok, 16);
        out = static_cast<qint64>(u);
    } else {
        out = trimmed.toLongLong(&ok, 10);
    }
    return ok;
}

HKEY registryRootKey(const QString& root)
{
    if (root == QStringLiteral("HKCU")) return HKEY_CURRENT_USER;
    if (root == QStringLiteral("HKLM")) return HKEY_LOCAL_MACHINE;
    if (root == QStringLiteral("HKCR")) return HKEY_CLASSES_ROOT;
    if (root == QStringLiteral("HKU")) return HKEY_USERS;
    return nullptr;
}

bool withEndpointVolume(const std::function<bool(IAudioEndpointVolume*, QString&)>& fn, QString& error)
{
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool shouldUninit = SUCCEEDED(init);
    if (FAILED(init) && init != RPC_E_CHANGED_MODE) {
        error = QStringLiteral("COM 初始化失败。");
        return false;
    }
    IMMDeviceEnumerator* enumerator = nullptr;
    IMMDevice* device = nullptr;
    IAudioEndpointVolume* endpoint = nullptr;
    bool ok = false;
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                  __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&enumerator));
    if (SUCCEEDED(hr) && enumerator) {
        hr = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device);
        if (SUCCEEDED(hr) && device) {
            hr = device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                                  reinterpret_cast<void**>(&endpoint));
            if (SUCCEEDED(hr) && endpoint) {
                ok = fn(endpoint, error);
            } else {
                error = QStringLiteral("无法激活系统音量接口。");
            }
        } else {
            error = QStringLiteral("未找到默认音频输出设备。");
        }
    } else {
        error = QStringLiteral("无法创建音频设备枚举器。");
    }
    if (endpoint) endpoint->Release();
    if (device) device->Release();
    if (enumerator) enumerator->Release();
    if (shouldUninit) CoUninitialize();
    return ok;
}

QMap<QString, QVariant> inspectCurrentClipboard(const QString& customFormat)
{
    const auto* mime = QApplication::clipboard()->mimeData();
    QString contentType = QStringLiteral("empty");
    QString text;
    QVariantList files;
    QVariantList formats;
    bool hasText = false, hasHtml = false, hasImage = false, hasFiles = false;

    if (mime) {
        for (const auto& fmt : mime->formats())
            formats.append(fmt);
        hasFiles = mime->hasUrls();
        if (hasFiles) {
            for (const auto& url : mime->urls()) {
                const auto path = url.isLocalFile() ? url.toLocalFile() : url.toString();
                if (!path.isEmpty())
                    files.append(path);
            }
            hasFiles = !files.isEmpty();
        }
        hasImage = mime->hasImage();
        hasHtml = mime->hasHtml();
        hasText = mime->hasText();

        if (!customFormat.isEmpty() && mime->hasFormat(customFormat)) {
            text = QString::fromUtf8(mime->data(customFormat));
            contentType = QStringLiteral("custom");
        } else if (hasFiles) {
            contentType = QStringLiteral("files");
            QStringList joined;
            for (const auto& f : files)
                joined.append(f.toString());
            text = joined.join(QStringLiteral("\n"));
        } else if (hasImage) {
            contentType = QStringLiteral("image");
        } else if (hasHtml) {
            contentType = QStringLiteral("html");
            text = mime->html();
        } else if (hasText) {
            contentType = QStringLiteral("text");
            text = mime->text();
        } else if (!formats.isEmpty()) {
            contentType = QStringLiteral("other");
        }
    }

    return {
        {"contentType", contentType},
        {"text", text},
        {"files", files},
        {"formats", formats},
        {"hasText", hasText},
        {"hasHtml", hasHtml},
        {"hasImage", hasImage},
        {"hasFiles", hasFiles}};
}

} // namespace

bool resolveWindowsShortcut(const QString& lnkPath, QString& target, QString& arguments,
                            QString& workingDir, QString& description, QString& error)
{
    target.clear();
    arguments.clear();
    workingDir.clear();
    description.clear();
    error.clear();

    const QFileInfo info(lnkPath);
    if (!info.exists() || !info.isFile()) {
        error = QStringLiteral("快捷方式文件不存在：%1").arg(lnkPath);
        return false;
    }

    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool shouldUninit = SUCCEEDED(init);
    if (FAILED(init) && init != RPC_E_CHANGED_MODE) {
        error = QStringLiteral("COM 初始化失败。");
        return false;
    }

    IShellLinkW* link = nullptr;
    IPersistFile* persist = nullptr;
    bool ok = false;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_IShellLinkW, reinterpret_cast<void**>(&link));
    if (SUCCEEDED(hr) && link) {
        hr = link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&persist));
        if (SUCCEEDED(hr) && persist) {
            const auto native = QDir::toNativeSeparators(info.absoluteFilePath()).toStdWString();
            hr = persist->Load(native.c_str(), STGM_READ);
            if (SUCCEEDED(hr)) {
                wchar_t targetBuf[MAX_PATH * 4]{};
                wchar_t argBuf[4096]{};
                wchar_t dirBuf[MAX_PATH * 4]{};
                wchar_t descBuf[1024]{};
                WIN32_FIND_DATAW findData{};
                if (SUCCEEDED(link->GetPath(targetBuf, MAX_PATH * 4, &findData, SLGP_RAWPATH)))
                    target = QString::fromWCharArray(targetBuf);
                if (SUCCEEDED(link->GetArguments(argBuf, 4096)))
                    arguments = QString::fromWCharArray(argBuf);
                if (SUCCEEDED(link->GetWorkingDirectory(dirBuf, MAX_PATH * 4)))
                    workingDir = QString::fromWCharArray(dirBuf);
                if (SUCCEEDED(link->GetDescription(descBuf, 1024)))
                    description = QString::fromWCharArray(descBuf);
                ok = true;
            } else {
                error = QStringLiteral("无法解析快捷方式文件：%1").arg(lnkPath);
            }
        } else {
            error = QStringLiteral("无法查询快捷方式持久化接口。");
        }
    } else {
        error = QStringLiteral("无法创建 ShellLink COM 对象。");
    }

    if (persist) persist->Release();
    if (link) link->Release();
    if (shouldUninit) CoUninitialize();
    return ok;
}

bool isSystemModule(StepType type)
{
    switch (type) {
    case StepType::FileOperation:
    case StepType::WindowOperation:
    case StepType::SystemInfo:
    case StepType::ClipboardWait:
        return true;
    default:
        return false;
    }
}

QVector<ModuleField> systemModuleFields(StepType type)
{
    if (type == StepType::FileOperation) {
        const QVector<QPair<QString, QString>> attrChoices{
            {QStringLiteral("保持不变"), "keep"},
            {QStringLiteral("设为开启"), "set"},
            {QStringLiteral("清除属性"), "clear"}};
        return {
            choices("operation", QStringLiteral("操作类型"),
                    {{QStringLiteral("复制文件/目录"), "copy"},
                     {QStringLiteral("移动文件/目录"), "move"},
                     {QStringLiteral("重命名"), "rename"},
                     {QStringLiteral("创建目录"), "createDir"},
                     {QStringLiteral("创建空文件"), "createFile"},
                     {QStringLiteral("永久删除"), "delete"},
                     {QStringLiteral("移至回收站"), "recycle"},
                     {QStringLiteral("枚举目录内容"), "list"},
                     {QStringLiteral("解析快捷方式 (.lnk)"), "resolveShortcut"},
                     {QStringLiteral("设置文件属性"), "setAttributes"},
                     {QStringLiteral("监视目录变化"), "watch"}}),
            field("source", QStringLiteral("源路径 / 目录"), Kind::Text, {}, true),
            field("destination", QStringLiteral("目标路径 / 新名称")),
            field("overwrite", QStringLiteral("覆盖已存在目标"), Kind::Boolean, "false"),
            field("recursive", QStringLiteral("递归子目录"), Kind::Boolean, "true"),
            choices("entryFilter", QStringLiteral("枚举范围"),
                    {{QStringLiteral("文件和目录"), "all"},
                     {QStringLiteral("仅文件"), "files"},
                     {QStringLiteral("仅目录"), "dirs"}}),
            field("filter", QStringLiteral("名称筛选（通配符或正则）")),
            field("useRegex", QStringLiteral("使用正则表达式筛选"), Kind::Boolean, "false"),
            choices("sortBy", QStringLiteral("排序方式"),
                    {{QStringLiteral("按名称"), "name"},
                     {QStringLiteral("按大小"), "size"},
                     {QStringLiteral("按修改时间"), "modified"},
                     {QStringLiteral("按创建时间"), "created"}}),
            field("descending", QStringLiteral("降序排列"), Kind::Boolean, "false"),
            choices("attrHidden", QStringLiteral("隐藏属性"), attrChoices),
            choices("attrReadonly", QStringLiteral("只读属性"), attrChoices),
            choices("attrSystem", QStringLiteral("系统属性"), attrChoices),
            field("watchTimeoutMs", QStringLiteral("监视超时（毫秒）"), Kind::Text, "10000"),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("result", QStringLiteral("结果路径 / 目标"), Kind::Output),
            field("listResult", QStringLiteral("路径列表"), Kind::Output),
            field("count", QStringLiteral("数量"), Kind::Output),
            field("lnkArguments", QStringLiteral("快捷方式参数"), Kind::Output),
            field("lnkWorkDir", QStringLiteral("快捷方式工作目录"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    if (type == StepType::WindowOperation) {
        return {
            choices("targetMode", QStringLiteral("目标来源"),
                    {{QStringLiteral("指定窗口句柄"), "handle"},
                     {QStringLiteral("当前前台窗口"), "foreground"},
                     {QStringLiteral("按条件查找窗口"), "find"}}),
            field("hWnd", QStringLiteral("窗口句柄")),
            field("windowName", QStringLiteral("窗口标题")),
            field("classFilter", QStringLiteral("窗口类名")),
            field("procIdOrName", QStringLiteral("进程名 / PID")),
            field("useRegex", QStringLiteral("使用正则匹配"), Kind::Boolean, "false"),
            field("onlyVisible", QStringLiteral("仅可见窗口"), Kind::Boolean, "true"),
            choices("operation", QStringLiteral("窗口操作"),
                    {{QStringLiteral("激活窗口"), "activate"},
                     {QStringLiteral("最小化"), "minimize"},
                     {QStringLiteral("最大化"), "maximize"},
                     {QStringLiteral("还原"), "restore"},
                     {QStringLiteral("显示"), "show"},
                     {QStringLiteral("隐藏"), "hide"},
                     {QStringLiteral("关闭窗口"), "close"},
                     {QStringLiteral("移动 / 调整大小"), "moveResize"},
                     {QStringLiteral("设置置顶"), "setTopmost"},
                     {QStringLiteral("取消置顶"), "unsetTopmost"},
                     {QStringLiteral("切换置顶"), "toggleTopmost"},
                     {QStringLiteral("设置透明度 (0–255)"), "setAlpha"},
                     {QStringLiteral("修改窗口标题"), "setTitle"},
                     {QStringLiteral("发送窗口消息 (SendMessage)"), "sendMessage"},
                     {QStringLiteral("投递窗口消息 (PostMessage)"), "postMessage"},
                     {QStringLiteral("枚举子窗口"), "getChildWindows"}}),
            field("x", QStringLiteral("X 坐标（留空保持）")),
            field("y", QStringLiteral("Y 坐标（留空保持）")),
            field("width", QStringLiteral("宽度（留空保持）")),
            field("height", QStringLiteral("高度（留空保持）")),
            field("alpha", QStringLiteral("透明度 (0–255)"), Kind::Text, "255"),
            field("newTitle", QStringLiteral("新窗口标题")),
            field("message", QStringLiteral("消息号 (十进制或 0x 十六进制)"), Kind::Text, "0"),
            field("wParam", QStringLiteral("wParam"), Kind::Text, "0"),
            field("lParam", QStringLiteral("lParam"), Kind::Text, "0"),
            field("timeoutMs", QStringLiteral("消息超时 (毫秒)"), Kind::Text, "3000"),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("handle", QStringLiteral("命中句柄"), Kind::Output),
            field("messageResult", QStringLiteral("消息返回值"), Kind::Output),
            field("listResult", QStringLiteral("子窗口列表"), Kind::Output),
            field("isTopmost", QStringLiteral("是否置顶"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    if (type == StepType::SystemInfo) {
        return {
            choices("operation", QStringLiteral("信息 / 控制项"),
                    {{QStringLiteral("系统概览 (OS / CPU / 内存)"), "overview"},
                     {QStringLiteral("显示器与分辨率"), "displays"},
                     {QStringLiteral("电源与电池状态"), "power"},
                     {QStringLiteral("网络接口与 IP"), "network"},
                     {QStringLiteral("读取环境变量"), "envGet"},
                     {QStringLiteral("全部环境变量"), "envList"},
                     {QStringLiteral("读取注册表值"), "regRead"},
                     {QStringLiteral("写入注册表值"), "regWrite"},
                     {QStringLiteral("删除注册表值"), "regDelete"},
                     {QStringLiteral("获取系统主音量"), "volumeGet"},
                     {QStringLiteral("设置系统主音量"), "volumeSet"}}),
            field("envName", QStringLiteral("环境变量名")),
            choices("regRoot", QStringLiteral("注册表根键"),
                    {{"HKEY_CURRENT_USER (HKCU)", "HKCU"},
                     {"HKEY_LOCAL_MACHINE (HKLM)", "HKLM"},
                     {"HKEY_CLASSES_ROOT (HKCR)", "HKCR"},
                     {"HKEY_USERS (HKU)", "HKU"}}),
            field("regPath", QStringLiteral("注册表子键路径")),
            field("regName", QStringLiteral("注册表值名称（留空为默认值）")),
            choices("regType", QStringLiteral("值类型"),
                    {{"字符串 (REG_SZ)", "REG_SZ"},
                     {"可扩展字符串 (REG_EXPAND_SZ)", "REG_EXPAND_SZ"},
                     {"32位整数 (REG_DWORD)", "REG_DWORD"},
                     {"64位整数 (REG_QWORD)", "REG_QWORD"}}),
            field("regValue", QStringLiteral("写入值")),
            field("volumeLevel", QStringLiteral("音量 (0–100，留空不改)")),
            choices("muteMode", QStringLiteral("静音操作"),
                    {{QStringLiteral("保持不变"), "keep"},
                     {QStringLiteral("静音"), "mute"},
                     {QStringLiteral("取消静音"), "unmute"},
                     {QStringLiteral("切换静音"), "toggle"}}),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("result", QStringLiteral("文本结果"), Kind::Output),
            field("numericResult", QStringLiteral("数值结果"), Kind::Output),
            field("boolResult", QStringLiteral("布尔结果"), Kind::Output),
            field("dictResult", QStringLiteral("详情词典"), Kind::Output),
            field("listResult", QStringLiteral("结果列表"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    if (type == StepType::ClipboardWait) {
        return {
            choices("operation", QStringLiteral("操作类型"),
                    {{QStringLiteral("检测剪贴板内容类型"), "inspect"},
                     {QStringLiteral("等待剪贴板变化"), "waitChange"},
                     {QStringLiteral("获取剪贴板 HTML"), "getHtml"},
                     {QStringLiteral("获取指定自定义格式"), "getFormat"}}),
            field("customFormat", QStringLiteral("自定义 MIME 格式名")),
            field("timeoutMs", QStringLiteral("等待超时（毫秒，100–60000）"), Kind::Text, "5000"),
            field("pollIntervalMs", QStringLiteral("轮询间隔（毫秒，20–1000）"), Kind::Text, "50"),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("changed", QStringLiteral("是否发生变化"), Kind::Output),
            field("contentType", QStringLiteral("内容类型"), Kind::Output),
            field("text", QStringLiteral("文本 / HTML 内容"), Kind::Output),
            field("files", QStringLiteral("文件路径列表"), Kind::Output),
            field("formats", QStringLiteral("可用格式列表"), Kind::Output),
            field("elapsedMs", QStringLiteral("耗时（毫秒）"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    return {};
}

QString validateSystemModule(const Step& step)
{
    const auto isExprOrVar = [](const QString& value) {
        return value.startsWith(QStringLiteral("$=")) || value.startsWith(QStringLiteral("$$"))
            || (value.startsWith(QLatin1Char('{')) && value.endsWith(QLatin1Char('}')));
    };

    for (const auto& f : systemModuleFields(step.type)) {
        const auto value = step.parameters.value(f.key, f.initial);
        if (f.required && value.isEmpty())
            return QStringLiteral("请填写%1。").arg(f.label);
        if (f.kind == Kind::Boolean && !QStringList{"true", "false"}.contains(value) && !isExprOrVar(value))
            return QStringLiteral("%1选项需要 true 或 false。").arg(f.label);
        if (f.kind == Kind::Variable || f.kind == Kind::Output) {
            if (!value.isEmpty() && !validVariableName(value))
                return QStringLiteral("变量名称无效：%1").arg(value);
        }
        if (f.kind == Kind::Choice) {
            bool valid = false;
            for (const auto& c : f.choices)
                if (c.second == value) valid = true;
            if (!valid)
                return QStringLiteral("选项无效：%1").arg(f.label);
        }
    }

    if (step.type == StepType::FileOperation) {
        const auto op = step.parameters.value("operation", "copy");
        if ((op == "copy" || op == "move" || op == "rename")
            && step.parameters.value("destination").trimmed().isEmpty()) {
            return QStringLiteral("请填写目标路径 / 新名称。");
        }
        if (op == "list" && step.parameters.value("useRegex", "false") == "true") {
            const auto pat = step.parameters.value("filter");
            if (!pat.isEmpty() && !isExprOrVar(pat) && !QRegularExpression(pat).isValid())
                return QStringLiteral("筛选正则表达式无效。");
        }
    }
    if (step.type == StepType::WindowOperation) {
        if (step.parameters.value("targetMode", "handle") == "handle"
            && step.parameters.value("hWnd").trimmed().isEmpty()) {
            return QStringLiteral("请填写窗口句柄。");
        }
    }
    if (step.type == StepType::SystemInfo) {
        const auto op = step.parameters.value("operation", "overview");
        if (op == "envGet" && step.parameters.value("envName").trimmed().isEmpty())
            return QStringLiteral("请填写环境变量名。");
        if ((op == "regRead" || op == "regWrite" || op == "regDelete")
            && step.parameters.value("regPath").trimmed().isEmpty()) {
            return QStringLiteral("请填写注册表子键路径。");
        }
    }
    if (step.type == StepType::ClipboardWait) {
        const auto op = step.parameters.value("operation", "inspect");
        if (op == "getFormat" && step.parameters.value("customFormat").trimmed().isEmpty())
            return QStringLiteral("请填写自定义 MIME 格式名。");
    }
    return {};
}

bool executeSystemModule(const Step& step, ExecutionContext& context, QString& error,
                         const ModuleServices& services)
{
    error.clear();
    SysOp op(step, context, error);
    const auto validation = validateSystemModule(step);
    if (!validation.isEmpty())
        return op.fail(validation);

    if (services.cancelled && services.cancelled())
        return op.fail(QStringLiteral("操作已取消。"));

    const bool stopIfFail = op.flag("stopIfFail");
    if (!op.ok)
        return false;

    // 1. FileOperation
    if (step.type == StepType::FileOperation) {
        const auto method = op.raw("operation");
        const auto source = op.text("source").trimmed();
        const auto destination = op.text("destination").trimmed();
        const bool overwrite = op.flag("overwrite");
        const bool recursive = op.flag("recursive");
        if (!op.ok)
            return false;
        if (source.isEmpty())
            return op.failOrRecover(QStringLiteral("源路径不能为空。"), stopIfFail);

        if (method == "createDir") {
            if (!QDir().mkpath(source))
                return op.failOrRecover(QStringLiteral("创建目录失败：%1").arg(source), stopIfFail);
            return op.commitOutputs({{"result", QDir::toNativeSeparators(QFileInfo(source).absoluteFilePath())}, {"isSuccess", true}});
        }
        if (method == "createFile") {
            const QFileInfo info(source);
            if (info.exists() && !overwrite)
                return op.failOrRecover(QStringLiteral("文件已存在：%1").arg(source), stopIfFail);
            if (!QDir().mkpath(info.absolutePath()))
                return op.failOrRecover(QStringLiteral("无法创建父目录：%1").arg(info.absolutePath()), stopIfFail);
            QFile file(source);
            if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
                return op.failOrRecover(QStringLiteral("创建文件失败：%1").arg(file.errorString()), stopIfFail);
            file.close();
            return op.commitOutputs({{"result", QDir::toNativeSeparators(info.absoluteFilePath())}, {"isSuccess", true}});
        }
        if (method == "copy") {
            QString copyErr;
            if (!copyPathRecursive(source, destination, overwrite, services.cancelled, copyErr))
                return op.failOrRecover(copyErr, stopIfFail);
            return op.commitOutputs({{"result", QDir::toNativeSeparators(QFileInfo(destination).absoluteFilePath())}, {"isSuccess", true}});
        }
        if (method == "move") {
            const QFileInfo srcInfo(source);
            if (!srcInfo.exists())
                return op.failOrRecover(QStringLiteral("源路径不存在：%1").arg(source), stopIfFail);
            QString target = destination;
            if (QFileInfo(target).exists() && QFileInfo(target).isDir() && srcInfo.isFile())
                target = QDir(target).filePath(srcInfo.fileName());
            const QFileInfo targetInfo(target);
            if (!QDir().mkpath(targetInfo.absolutePath()))
                return op.failOrRecover(QStringLiteral("无法创建目标目录：%1").arg(targetInfo.absolutePath()), stopIfFail);
            if (targetInfo.exists()) {
                if (!overwrite)
                    return op.failOrRecover(QStringLiteral("目标已存在：%1").arg(target), stopIfFail);
                if (targetInfo.isDir()) {
                    if (!QDir(target).removeRecursively())
                        return op.failOrRecover(QStringLiteral("无法覆盖目标目录：%1").arg(target), stopIfFail);
                } else if (!QFile::remove(target)) {
                    return op.failOrRecover(QStringLiteral("无法覆盖目标文件：%1").arg(target), stopIfFail);
                }
            }
            bool moved = QDir().rename(source, target);
            if (!moved) {
                QString copyErr;
                if (!copyPathRecursive(source, target, true, services.cancelled, copyErr))
                    return op.failOrRecover(copyErr, stopIfFail);
                if (srcInfo.isDir())
                    moved = QDir(source).removeRecursively();
                else
                    moved = QFile::remove(source);
                if (!moved)
                    return op.failOrRecover(QStringLiteral("移动后清理源路径失败：%1").arg(source), stopIfFail);
            }
            return op.commitOutputs({{"result", QDir::toNativeSeparators(QFileInfo(target).absoluteFilePath())}, {"isSuccess", true}});
        }
        if (method == "rename") {
            const QFileInfo srcInfo(source);
            if (!srcInfo.exists())
                return op.failOrRecover(QStringLiteral("源路径不存在：%1").arg(source), stopIfFail);
            if (destination.isEmpty() || destination.contains('/') || destination.contains('\\'))
                return op.failOrRecover(QStringLiteral("新名称不能包含路径分隔符或为空。"), stopIfFail);
            const QString target = QDir(srcInfo.absolutePath()).filePath(destination);
            if (QFileInfo::exists(target)) {
                if (!overwrite)
                    return op.failOrRecover(QStringLiteral("目标名称已存在：%1").arg(target), stopIfFail);
                if (QFileInfo(target).isDir()) QDir(target).removeRecursively();
                else QFile::remove(target);
            }
            if (!QDir().rename(srcInfo.absoluteFilePath(), target))
                return op.failOrRecover(QStringLiteral("重命名失败：%1").arg(source), stopIfFail);
            return op.commitOutputs({{"result", QDir::toNativeSeparators(target)}, {"isSuccess", true}});
        }
        if (method == "delete") {
            const QFileInfo info(source);
            if (!info.exists())
                return op.failOrRecover(QStringLiteral("路径不存在：%1").arg(source), stopIfFail);
            bool removed = false;
            if (info.isDir())
                removed = recursive ? QDir(source).removeRecursively() : QDir().rmdir(source);
            else
                removed = QFile::remove(source);
            if (!removed)
                return op.failOrRecover(QStringLiteral("删除失败：%1").arg(source), stopIfFail);
            return op.commitOutputs({{"result", QDir::toNativeSeparators(info.absoluteFilePath())}, {"isSuccess", true}});
        }
        if (method == "recycle") {
            QString recErr;
            if (!sendPathToRecycleBin(source, recErr))
                return op.failOrRecover(recErr, stopIfFail);
            return op.commitOutputs({{"result", QDir::toNativeSeparators(QFileInfo(source).absoluteFilePath())}, {"isSuccess", true}});
        }
        if (method == "list") {
            const QFileInfo dirInfo(source);
            if (!dirInfo.exists() || !dirInfo.isDir())
                return op.failOrRecover(QStringLiteral("目录不存在：%1").arg(source), stopIfFail);
            const auto entryFilter = op.raw("entryFilter");
            const auto filter = op.text("filter");
            const bool useRegex = op.flag("useRegex");
            const auto sortBy = op.raw("sortBy");
            const bool descending = op.flag("descending");
            if (!op.ok)
                return false;
            if (useRegex && !filter.isEmpty() && !QRegularExpression(filter).isValid())
                return op.failOrRecover(QStringLiteral("筛选正则表达式无效。"), stopIfFail);

            QDir::Filters qFilters = QDir::NoDotAndDotDot | QDir::Hidden;
            if (entryFilter == "files") qFilters |= QDir::Files;
            else if (entryFilter == "dirs") qFilters |= QDir::Dirs;
            else qFilters |= QDir::Files | QDir::Dirs;

            QVector<QFileInfo> infos;
            QDirIterator it(source, qFilters, recursive ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags);
            while (it.hasNext()) {
                if (services.cancelled && services.cancelled())
                    return op.fail(QStringLiteral("目录枚举已取消。"));
                it.next();
                const auto item = it.fileInfo();
                if (matchFilterPatterns(item.fileName(), filter, useRegex))
                    infos.append(item);
            }
            std::sort(infos.begin(), infos.end(), [&](const QFileInfo& a, const QFileInfo& b) {
                bool less = false;
                if (sortBy == "size") less = a.size() < b.size();
                else if (sortBy == "modified") less = a.lastModified() < b.lastModified();
                else if (sortBy == "created") less = a.birthTime() < b.birthTime();
                else less = a.absoluteFilePath().compare(b.absoluteFilePath(), Qt::CaseInsensitive) < 0;
                return descending ? !less : less;
            });
            QVariantList paths;
            paths.reserve(infos.size());
            for (const auto& item : infos)
                paths.append(QDir::toNativeSeparators(item.absoluteFilePath()));
            return op.commitOutputs({
                {"result", paths.isEmpty() ? QString() : paths.first().toString()},
                {"listResult", paths},
                {"count", static_cast<qint64>(paths.size())},
                {"isSuccess", true}});
        }
        if (method == "resolveShortcut") {
            QString target, args, workDir, desc, lnkErr;
            if (!resolveWindowsShortcut(source, target, args, workDir, desc, lnkErr))
                return op.failOrRecover(lnkErr, stopIfFail);
            return op.commitOutputs({
                {"result", target},
                {"lnkArguments", args},
                {"lnkWorkDir", workDir},
                {"isSuccess", true}});
        }
        if (method == "setAttributes") {
            const auto native = QDir::toNativeSeparators(QFileInfo(source).absoluteFilePath()).toStdWString();
            DWORD attrs = GetFileAttributesW(native.c_str());
            if (attrs == INVALID_FILE_ATTRIBUTES)
                return op.failOrRecover(QStringLiteral("无法读取文件属性：%1").arg(source), stopIfFail);
            const auto applyAttr = [&](const QString& key, DWORD bit) {
                const auto mode = op.raw(key);
                if (mode == "set") attrs |= bit;
                else if (mode == "clear") attrs &= ~bit;
            };
            applyAttr("attrHidden", FILE_ATTRIBUTE_HIDDEN);
            applyAttr("attrReadonly", FILE_ATTRIBUTE_READONLY);
            applyAttr("attrSystem", FILE_ATTRIBUTE_SYSTEM);
            if (!SetFileAttributesW(native.c_str(), attrs))
                return op.failOrRecover(QStringLiteral("设置文件属性失败：%1").arg(source), stopIfFail);
            return op.commitOutputs({{"result", QDir::toNativeSeparators(QFileInfo(source).absoluteFilePath())}, {"isSuccess", true}});
        }
        if (method == "watch") {
            const QFileInfo dirInfo(source);
            if (!dirInfo.exists() || !dirInfo.isDir())
                return op.failOrRecover(QStringLiteral("监视目录不存在：%1").arg(source), stopIfFail);
            bool tOk = false;
            const int timeoutMs = op.text("watchTimeoutMs").trimmed().toInt(&tOk);
            if (!op.ok)
                return false;
            if (!tOk || timeoutMs < 50 || timeoutMs > 600000)
                return op.failOrRecover(QStringLiteral("监视超时应为 50–600000 毫秒。"), stopIfFail);
            const auto nativeDir = QDir::toNativeSeparators(dirInfo.absoluteFilePath()).toStdWString();
            const DWORD notifyFilter = FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME
                | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE;
            HANDLE hChange = FindFirstChangeNotificationW(nativeDir.c_str(), recursive ? TRUE : FALSE, notifyFilter);
            if (hChange == INVALID_HANDLE_VALUE || hChange == nullptr)
                return op.failOrRecover(QStringLiteral("无法监视目录：%1").arg(source), stopIfFail);
            QElapsedTimer timer;
            timer.start();
            bool changed = false;
            while (timer.elapsed() < timeoutMs) {
                if (services.cancelled && services.cancelled()) {
                    FindCloseChangeNotification(hChange);
                    return op.fail(QStringLiteral("目录监视已取消。"));
                }
                const DWORD waitSlice = static_cast<DWORD>(std::min<qint64>(30, std::max<qint64>(1, timeoutMs - timer.elapsed())));
                const DWORD waitRes = WaitForSingleObject(hChange, waitSlice);
                if (waitRes == WAIT_OBJECT_0) {
                    changed = true;
                    break;
                }
                if (waitRes != WAIT_TIMEOUT)
                    break;
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            }
            FindCloseChangeNotification(hChange);
            if (!changed)
                return op.failOrRecover(QStringLiteral("监视目录超时，未检测到变化。"), stopIfFail);
            return op.commitOutputs({
                {"result", QDir::toNativeSeparators(dirInfo.absoluteFilePath())},
                {"count", static_cast<qint64>(1)},
                {"isSuccess", true}});
        }
        return op.failOrRecover(QStringLiteral("不支持的文件操作：%1").arg(method), stopIfFail);
    }

    // 2. WindowOperation
    if (step.type == StepType::WindowOperation) {
        const auto targetMode = op.raw("targetMode");
        const auto method = op.raw("operation");
        HWND hwnd = nullptr;
        if (targetMode == "foreground") {
            hwnd = GetForegroundWindow();
        } else if (targetMode == "handle") {
            quint64 rawHwnd = 0;
            const auto hText = op.text("hWnd");
            if (!op.ok)
                return false;
            if (!parseUIntParam(hText, rawHwnd) || rawHwnd == 0)
                return op.failOrRecover(QStringLiteral("窗口句柄无效：%1").arg(hText), stopIfFail);
            hwnd = reinterpret_cast<HWND>(static_cast<quintptr>(rawHwnd));
        } else {
            WindowSearchSpec spec;
            spec.title = op.text("windowName");
            spec.className = op.text("classFilter");
            spec.procFilter = op.text("procIdOrName");
            spec.useRegex = op.flag("useRegex");
            spec.onlyVisible = op.flag("onlyVisible");
            if (!op.ok)
                return false;
            EnumWindows(findWindowCallback, reinterpret_cast<LPARAM>(&spec));
            hwnd = spec.matched;
        }
        if (!hwnd || !IsWindow(hwnd))
            return op.failOrRecover(QStringLiteral("未找到有效的目标窗口。"), stopIfFail);

        const qulonglong handleVal = static_cast<qulonglong>(reinterpret_cast<quintptr>(hwnd));
        qint64 msgRet = 0;
        QVariantList children;

        if (method == "activate") {
            if (IsIconic(hwnd))
                ShowWindow(hwnd, SW_RESTORE);
            BringWindowToTop(hwnd);
            SetForegroundWindow(hwnd);
        } else if (method == "minimize") {
            ShowWindow(hwnd, SW_MINIMIZE);
        } else if (method == "maximize") {
            ShowWindow(hwnd, SW_MAXIMIZE);
        } else if (method == "restore") {
            ShowWindow(hwnd, SW_RESTORE);
        } else if (method == "show") {
            ShowWindow(hwnd, SW_SHOW);
        } else if (method == "hide") {
            ShowWindow(hwnd, SW_HIDE);
        } else if (method == "close") {
            if (!PostMessageW(hwnd, WM_CLOSE, 0, 0))
                return op.failOrRecover(QStringLiteral("发送关闭消息失败。"), stopIfFail);
        } else if (method == "moveResize") {
            RECT rc{};
            if (!GetWindowRect(hwnd, &rc))
                return op.failOrRecover(QStringLiteral("无法读取窗口当前位置。"), stopIfFail);
            const auto parseOptInt = [&](const QString& key, int fallback, bool& valid) -> int {
                const auto s = op.text(key).trimmed();
                if (s.isEmpty()) { valid = true; return fallback; }
                return s.toInt(&valid);
            };
            bool xOk = false, yOk = false, wOk = false, hOk = false;
            const int x = parseOptInt("x", rc.left, xOk);
            const int y = parseOptInt("y", rc.top, yOk);
            const int w = parseOptInt("width", rc.right - rc.left, wOk);
            const int h = parseOptInt("height", rc.bottom - rc.top, hOk);
            if (!op.ok)
                return false;
            if (!xOk || !yOk || !wOk || !hOk || w <= 0 || h <= 0)
                return op.failOrRecover(QStringLiteral("窗口坐标或尺寸无效。"), stopIfFail);
            if (!SetWindowPos(hwnd, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE))
                return op.failOrRecover(QStringLiteral("移动或调整窗口尺寸失败。"), stopIfFail);
        } else if (method == "setTopmost" || method == "unsetTopmost" || method == "toggleTopmost") {
            const bool currentlyTop = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
            const bool wantTop = (method == "setTopmost") ? true : (method == "unsetTopmost" ? false : !currentlyTop);
            if (!SetWindowPos(hwnd, wantTop ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                              SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE)) {
                return op.failOrRecover(QStringLiteral("设置窗口置顶状态失败。"), stopIfFail);
            }
        } else if (method == "setAlpha") {
            bool aOk = false;
            const int alpha = op.text("alpha").trimmed().toInt(&aOk);
            if (!op.ok)
                return false;
            if (!aOk || alpha < 0 || alpha > 255)
                return op.failOrRecover(QStringLiteral("透明度应为 0–255 的整数。"), stopIfFail);
            const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
            if ((ex & WS_EX_LAYERED) == 0)
                SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex | WS_EX_LAYERED);
            if (!SetLayeredWindowAttributes(hwnd, 0, static_cast<BYTE>(alpha), LWA_ALPHA))
                return op.failOrRecover(QStringLiteral("设置窗口透明度失败。"), stopIfFail);
        } else if (method == "setTitle") {
            const auto title = op.text("newTitle");
            if (!op.ok)
                return false;
            const auto wide = title.toStdWString();
            if (!SetWindowTextW(hwnd, wide.c_str()))
                return op.failOrRecover(QStringLiteral("修改窗口标题失败。"), stopIfFail);
        } else if (method == "sendMessage" || method == "postMessage") {
            quint64 msg = 0;
            qint64 wParam = 0, lParam = 0;
            const auto msgText = op.text("message"), wText = op.text("wParam"), lText = op.text("lParam");
            if (!op.ok)
                return false;
            if (!parseUIntParam(msgText, msg) || msg > 0xFFFFFFFFULL
                || !parseIntPtrParam(wText, wParam) || !parseIntPtrParam(lText, lParam)) {
                return op.failOrRecover(QStringLiteral("窗口消息参数无效。"), stopIfFail);
            }
            if (method == "postMessage") {
                if (!PostMessageW(hwnd, static_cast<UINT>(msg), static_cast<WPARAM>(wParam), static_cast<LPARAM>(lParam)))
                    return op.failOrRecover(QStringLiteral("投递窗口消息失败。"), stopIfFail);
                msgRet = 1;
            } else {
                bool tOk = false;
                const int timeout = op.text("timeoutMs").trimmed().toInt(&tOk);
                if (!op.ok)
                    return false;
                if (!tOk || timeout < 10 || timeout > 60000)
                    return op.failOrRecover(QStringLiteral("超时应为 10–60000 毫秒。"), stopIfFail);
                DWORD_PTR result = 0;
                if (!SendMessageTimeoutW(hwnd, static_cast<UINT>(msg), static_cast<WPARAM>(wParam),
                                         static_cast<LPARAM>(lParam), SMTO_ABORTIFHUNG,
                                         static_cast<UINT>(timeout), &result)) {
                    return op.failOrRecover(QStringLiteral("发送窗口消息失败或超时。"), stopIfFail);
                }
                msgRet = static_cast<qint64>(result);
            }
        } else if (method == "getChildWindows") {
            EnumChildWindows(hwnd, enumChildCallback, reinterpret_cast<LPARAM>(&children));
        }

        const bool isTop = IsWindow(hwnd) && ((GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0);
        return op.commitOutputs({
            {"handle", handleVal},
            {"messageResult", msgRet},
            {"listResult", children},
            {"isTopmost", isTop},
            {"isSuccess", true}});
    }

    // 3. SystemInfo
    if (step.type == StepType::SystemInfo) {
        const auto method = op.raw("operation");
        if (method == "overview") {
            MEMORYSTATUSEX mem{};
            mem.dwLength = sizeof(mem);
            GlobalMemoryStatusEx(&mem);
            SYSTEM_INFO sysInfo{};
            GetNativeSystemInfo(&sysInfo);
            const auto userName = qEnvironmentVariable("USERNAME");
            const auto hostName = QHostInfo::localHostName();
            const auto osName = QSysInfo::prettyProductName();
            const qint64 uptimeSec = static_cast<qint64>(GetTickCount64() / 1000ULL);
            QVariantMap dict{
                {"hostName", hostName},
                {"userName", userName},
                {"osName", osName},
                {"cpuArchitecture", QSysInfo::currentCpuArchitecture()},
                {"cpuCount", static_cast<qint64>(sysInfo.dwNumberOfProcessors)},
                {"totalMemoryMB", static_cast<qint64>(mem.ullTotalPhys / (1024ULL * 1024ULL))},
                {"availableMemoryMB", static_cast<qint64>(mem.ullAvailPhys / (1024ULL * 1024ULL))},
                {"memoryLoadPercent", static_cast<qint64>(mem.dwMemoryLoad)},
                {"uptimeSeconds", uptimeSec}};
            const QString summary = QStringLiteral("%1 | %2 | CPU %3 | RAM %4%")
                .arg(hostName, osName).arg(sysInfo.dwNumberOfProcessors).arg(mem.dwMemoryLoad);
            return op.commitOutputs({
                {"result", summary},
                {"numericResult", static_cast<qint64>(mem.dwMemoryLoad)},
                {"boolResult", true},
                {"dictResult", dict},
                {"isSuccess", true}});
        }
        if (method == "displays") {
            const auto screens = QGuiApplication::screens();
            QVariantList list;
            QString primarySummary;
            auto* primary = QGuiApplication::primaryScreen();
            for (int i = 0; i < screens.size(); ++i) {
                auto* s = screens[i];
                const auto g = s->geometry();
                const auto avail = s->availableGeometry();
                QVariantMap info{
                    {"index", i},
                    {"name", s->name()},
                    {"isPrimary", s == primary},
                    {"x", g.x()},
                    {"y", g.y()},
                    {"width", g.width()},
                    {"height", g.height()},
                    {"availableWidth", avail.width()},
                    {"availableHeight", avail.height()},
                    {"scale", s->devicePixelRatio()},
                    {"refreshRate", s->refreshRate()}};
                list.append(info);
                if (s == primary)
                    primarySummary = QStringLiteral("%1x%2").arg(g.width()).arg(g.height());
            }
            QVariantMap dict{{"count", static_cast<qint64>(screens.size())}, {"primaryResolution", primarySummary}};
            return op.commitOutputs({
                {"result", primarySummary},
                {"numericResult", static_cast<qint64>(screens.size())},
                {"boolResult", !screens.isEmpty()},
                {"dictResult", dict},
                {"listResult", list},
                {"isSuccess", true}});
        }
        if (method == "power") {
            SYSTEM_POWER_STATUS status{};
            if (!GetSystemPowerStatus(&status))
                return op.failOrRecover(QStringLiteral("无法获取电源状态。"), stopIfFail);
            const bool acOnline = status.ACLineStatus == 1;
            const int percent = status.BatteryLifePercent == 255 ? -1 : static_cast<int>(status.BatteryLifePercent);
            const bool charging = (status.BatteryFlag & 8) != 0;
            const bool hasBattery = (status.BatteryFlag & 128) == 0 && status.BatteryFlag != 255;
            QVariantMap dict{
                {"acOnline", acOnline},
                {"hasBattery", hasBattery},
                {"charging", charging},
                {"batteryPercent", percent},
                {"batteryLifeSeconds", status.BatteryLifeTime == 0xFFFFFFFFu ? -1 : static_cast<qint64>(status.BatteryLifeTime)}};
            const QString text = hasBattery
                ? QStringLiteral("%1% (%2)").arg(percent).arg(acOnline ? QStringLiteral("交流电") : QStringLiteral("电池"))
                : QStringLiteral("交流电（无电池）");
            return op.commitOutputs({
                {"result", text},
                {"numericResult", percent},
                {"boolResult", acOnline},
                {"dictResult", dict},
                {"isSuccess", true}});
        }
        if (method == "network") {
            QVariantList interfaces;
            QString firstIp;
            bool online = false;
            for (const auto& iface : QNetworkInterface::allInterfaces()) {
                const bool up = iface.flags().testFlag(QNetworkInterface::IsUp)
                    && iface.flags().testFlag(QNetworkInterface::IsRunning);
                const bool loopback = iface.flags().testFlag(QNetworkInterface::IsLoopBack);
                QVariantList ipv4s;
                for (const auto& entry : iface.addressEntries()) {
                    if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol) {
                        const auto ip = entry.ip().toString();
                        ipv4s.append(ip);
                        if (up && !loopback && firstIp.isEmpty())
                            firstIp = ip;
                    }
                }
                if (up && !loopback && !ipv4s.isEmpty())
                    online = true;
                interfaces.append(QVariantMap{
                    {"name", iface.humanReadableName()},
                    {"mac", iface.hardwareAddress()},
                    {"isUp", up},
                    {"isLoopback", loopback},
                    {"ipv4", ipv4s}});
            }
            return op.commitOutputs({
                {"result", firstIp},
                {"numericResult", static_cast<qint64>(interfaces.size())},
                {"boolResult", online},
                {"listResult", interfaces},
                {"isSuccess", true}});
        }
        if (method == "envGet") {
            const auto name = op.text("envName").trimmed();
            if (!op.ok)
                return false;
            const auto bytes = name.toLocal8Bit();
            const bool exists = qEnvironmentVariableIsSet(bytes.constData());
            if (!exists)
                return op.failOrRecover(QStringLiteral("环境变量不存在：%1").arg(name), stopIfFail,
                                        {{"boolResult", false}});
            return op.commitOutputs({
                {"result", qEnvironmentVariable(bytes.constData())},
                {"boolResult", true},
                {"isSuccess", true}});
        }
        if (method == "envList") {
            const auto env = QProcessEnvironment::systemEnvironment();
            QVariantMap dict;
            for (const auto& key : env.keys())
                dict.insert(key, env.value(key));
            return op.commitOutputs({
                {"numericResult", static_cast<qint64>(dict.size())},
                {"boolResult", true},
                {"dictResult", dict},
                {"isSuccess", true}});
        }
        if (method == "regRead" || method == "regWrite" || method == "regDelete") {
            const HKEY root = registryRootKey(op.raw("regRoot"));
            const auto subPath = op.text("regPath").trimmed();
            const auto valName = op.text("regName");
            if (!op.ok)
                return false;
            if (!root || subPath.isEmpty())
                return op.failOrRecover(QStringLiteral("注册表根键或子键路径无效。"), stopIfFail);
            const auto wPath = subPath.toStdWString();
            const auto wName = valName.toStdWString();

            if (method == "regRead") {
                HKEY key = nullptr;
                const LONG openRc = RegOpenKeyExW(root, wPath.c_str(), 0, KEY_READ, &key);
                if (openRc != ERROR_SUCCESS)
                    return op.failOrRecover(QStringLiteral("无法打开注册表键（错误码 %1）。").arg(openRc), stopIfFail);
                DWORD type = 0;
                DWORD size = 0;
                LONG qRc = RegQueryValueExW(key, wName.c_str(), nullptr, &type, nullptr, &size);
                if (qRc != ERROR_SUCCESS) {
                    RegCloseKey(key);
                    return op.failOrRecover(QStringLiteral("注册表值不存在（错误码 %1）。").arg(qRc), stopIfFail);
                }
                std::vector<BYTE> buf(size + 4, 0);
                qRc = RegQueryValueExW(key, wName.c_str(), nullptr, &type, buf.data(), &size);
                RegCloseKey(key);
                if (qRc != ERROR_SUCCESS)
                    return op.failOrRecover(QStringLiteral("读取注册表值失败（错误码 %1）。").arg(qRc), stopIfFail);

                QString textOut;
                QVariant numOut;
                if (type == REG_SZ || type == REG_EXPAND_SZ) {
                    textOut = QString::fromWCharArray(reinterpret_cast<const wchar_t*>(buf.data()));
                } else if (type == REG_DWORD && size >= sizeof(DWORD)) {
                    DWORD v = 0;
                    memcpy(&v, buf.data(), sizeof(DWORD));
                    textOut = QString::number(v);
                    numOut = static_cast<qint64>(v);
                } else if (type == REG_QWORD && size >= sizeof(quint64)) {
                    quint64 v = 0;
                    memcpy(&v, buf.data(), sizeof(quint64));
                    textOut = QString::number(v);
                    numOut = static_cast<qint64>(v);
                } else {
                    textOut = QString::fromLatin1(QByteArray(reinterpret_cast<const char*>(buf.data()), static_cast<qsizetype>(size)).toHex());
                }
                QMap<QString, QVariant> outs{{"result", textOut}, {"boolResult", true}, {"isSuccess", true}};
                if (numOut.isValid())
                    outs.insert("numericResult", numOut);
                return op.commitOutputs(outs);
            }

            if (method == "regWrite") {
                const auto regType = op.raw("regType");
                const auto regValue = op.text("regValue");
                if (!op.ok)
                    return false;
                HKEY key = nullptr;
                const LONG createRc = RegCreateKeyExW(root, wPath.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
                if (createRc != ERROR_SUCCESS)
                    return op.failOrRecover(QStringLiteral("无法打开或创建注册表键（错误码 %1）。").arg(createRc), stopIfFail);
                LONG setRc = ERROR_INVALID_PARAMETER;
                if (regType == "REG_DWORD") {
                    bool okNum = false;
                    const DWORD v = regValue.trimmed().toUInt(&okNum);
                    if (!okNum) {
                        RegCloseKey(key);
                        return op.failOrRecover(QStringLiteral("REG_DWORD 需要 32 位无符号整数。"), stopIfFail);
                    }
                    setRc = RegSetValueExW(key, wName.c_str(), 0, REG_DWORD, reinterpret_cast<const BYTE*>(&v), sizeof(v));
                } else if (regType == "REG_QWORD") {
                    bool okNum = false;
                    const quint64 v = regValue.trimmed().toULongLong(&okNum);
                    if (!okNum) {
                        RegCloseKey(key);
                        return op.failOrRecover(QStringLiteral("REG_QWORD 需要 64 位无符号整数。"), stopIfFail);
                    }
                    setRc = RegSetValueExW(key, wName.c_str(), 0, REG_QWORD, reinterpret_cast<const BYTE*>(&v), sizeof(v));
                } else {
                    const auto wideVal = regValue.toStdWString();
                    const DWORD winType = (regType == "REG_EXPAND_SZ") ? REG_EXPAND_SZ : REG_SZ;
                    setRc = RegSetValueExW(key, wName.c_str(), 0, winType,
                                           reinterpret_cast<const BYTE*>(wideVal.c_str()),
                                           static_cast<DWORD>((wideVal.size() + 1) * sizeof(wchar_t)));
                }
                RegCloseKey(key);
                if (setRc != ERROR_SUCCESS)
                    return op.failOrRecover(QStringLiteral("写入注册表值失败（错误码 %1）。").arg(setRc), stopIfFail);
                return op.commitOutputs({{"result", regValue}, {"boolResult", true}, {"isSuccess", true}});
            }

            // regDelete
            HKEY key = nullptr;
            const LONG openRc = RegOpenKeyExW(root, wPath.c_str(), 0, KEY_SET_VALUE, &key);
            if (openRc != ERROR_SUCCESS)
                return op.failOrRecover(QStringLiteral("无法打开注册表键（错误码 %1）。").arg(openRc), stopIfFail);
            const LONG delRc = RegDeleteValueW(key, wName.c_str());
            RegCloseKey(key);
            if (delRc != ERROR_SUCCESS)
                return op.failOrRecover(QStringLiteral("删除注册表值失败（错误码 %1）。").arg(delRc), stopIfFail);
            return op.commitOutputs({{"boolResult", true}, {"isSuccess", true}});
        }
        if (method == "volumeGet" || method == "volumeSet") {
            const auto levelText = op.text("volumeLevel").trimmed();
            const auto muteMode = op.raw("muteMode");
            if (!op.ok)
                return false;
            int outPercent = 0;
            bool outMuted = false;
            QString audioErr;
            const bool audioOk = withEndpointVolume([&](IAudioEndpointVolume* ep, QString& err) -> bool {
                if (method == "volumeSet") {
                    if (!levelText.isEmpty()) {
                        bool okNum = false;
                        const double lvl = levelText.toDouble(&okNum);
                        if (!okNum || !std::isfinite(lvl) || lvl < 0.0 || lvl > 100.0) {
                            err = QStringLiteral("音量应为 0–100 的数字。");
                            return false;
                        }
                        if (FAILED(ep->SetMasterVolumeLevelScalar(static_cast<float>(lvl / 100.0), nullptr))) {
                            err = QStringLiteral("设置系统音量失败。");
                            return false;
                        }
                    }
                    if (muteMode != "keep") {
                        BOOL curMute = FALSE;
                        ep->GetMute(&curMute);
                        const BOOL nextMute = (muteMode == "mute") ? TRUE : (muteMode == "unmute" ? FALSE : !curMute);
                        if (FAILED(ep->SetMute(nextMute, nullptr))) {
                            err = QStringLiteral("设置静音状态失败。");
                            return false;
                        }
                    }
                }
                float scalar = 0.0f;
                BOOL muted = FALSE;
                if (FAILED(ep->GetMasterVolumeLevelScalar(&scalar)) || FAILED(ep->GetMute(&muted))) {
                    err = QStringLiteral("读取系统音量失败。");
                    return false;
                }
                outPercent = qRound(scalar * 100.0f);
                outMuted = muted != FALSE;
                return true;
            }, audioErr);
            if (!audioOk)
                return op.failOrRecover(audioErr, stopIfFail);
            return op.commitOutputs({
                {"result", QStringLiteral("%1%").arg(outPercent)},
                {"numericResult", outPercent},
                {"boolResult", outMuted},
                {"dictResult", QVariantMap{{"volume", outPercent}, {"muted", outMuted}}},
                {"isSuccess", true}});
        }
        return op.failOrRecover(QStringLiteral("不支持的系统操作：%1").arg(method), stopIfFail);
    }

    // 4. ClipboardWait
    if (step.type == StepType::ClipboardWait) {
        const auto method = op.raw("operation");
        const auto customFormat = op.text("customFormat").trimmed();
        if (!op.ok)
            return false;

        QElapsedTimer timer;
        timer.start();

        if (method == "inspect" || method == "getHtml" || method == "getFormat") {
            auto info = inspectCurrentClipboard(method == "getFormat" ? customFormat : QString());
            if (method == "getHtml") {
                const auto* mime = QApplication::clipboard()->mimeData();
                const bool hasHtml = mime && mime->hasHtml();
                if (!hasHtml)
                    return op.failOrRecover(QStringLiteral("剪贴板中不包含 HTML 内容。"), stopIfFail,
                                            {{"changed", false}, {"contentType", info.value("contentType")}, {"elapsedMs", timer.elapsed()}});
                info["text"] = mime->html();
            } else if (method == "getFormat") {
                const auto* mime = QApplication::clipboard()->mimeData();
                if (!mime || !mime->hasFormat(customFormat))
                    return op.failOrRecover(QStringLiteral("剪贴板中不包含格式：%1").arg(customFormat), stopIfFail,
                                            {{"changed", false}, {"contentType", info.value("contentType")}, {"elapsedMs", timer.elapsed()}});
            }
            info.insert("changed", false);
            info.insert("elapsedMs", timer.elapsed());
            info.insert("isSuccess", true);
            return op.commitOutputs(info);
        }

        if (method == "waitChange") {
            bool tOk = false, pOk = false;
            const int timeoutMs = op.text("timeoutMs").trimmed().toInt(&tOk);
            const int pollMs = op.text("pollIntervalMs").trimmed().toInt(&pOk);
            if (!op.ok)
                return false;
            if (!tOk || timeoutMs < 100 || timeoutMs > 60000)
                return op.failOrRecover(QStringLiteral("等待超时应为 100–60000 毫秒。"), stopIfFail);
            if (!pOk || pollMs < 20 || pollMs > 1000)
                return op.failOrRecover(QStringLiteral("轮询间隔应为 20–1000 毫秒。"), stopIfFail);

            // Non-native Qt platforms have a process-local clipboard, independent of Win32.
            const bool native = QGuiApplication::platformName() == QStringLiteral("windows");
            const DWORD initialSeq = native ? GetClipboardSequenceNumber() : 0;
            bool changed = false;
            QObject observer;
            if (!native) {
                QObject::connect(QApplication::clipboard(), &QClipboard::dataChanged,
                                 &observer, [&changed] { changed = true; });
            }
            while (timer.elapsed() < timeoutMs) {
                if (services.cancelled && services.cancelled())
                    return op.fail(QStringLiteral("等待剪贴板变化已取消。"));
                QCoreApplication::processEvents(QEventLoop::AllEvents, pollMs);
                if (changed || (native && GetClipboardSequenceNumber() != initialSeq)) {
                    changed = true;
                    break;
                }
                const qint64 remaining = timeoutMs - timer.elapsed();
                if (remaining <= 0)
                    break;
                QThread::msleep(static_cast<unsigned long>(std::min<qint64>(pollMs, remaining)));
            }
            if (!changed && native && GetClipboardSequenceNumber() != initialSeq)
                changed = true;

            auto info = inspectCurrentClipboard({});
            info.insert("changed", changed);
            info.insert("elapsedMs", timer.elapsed());
            if (!changed)
                return op.failOrRecover(QStringLiteral("等待剪贴板变化超时。"), stopIfFail, info);
            info.insert("isSuccess", true);
            return op.commitOutputs(info);
        }
    }

    return op.fail(QStringLiteral("未知系统模块类型。"));
}

} // namespace ap
