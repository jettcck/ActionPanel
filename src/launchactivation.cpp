#include "launchactivation.h"
#include "systemmodules.h"
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <shellapi.h>
#include <windows.h>
#include <tlhelp32.h>
#include <dwmapi.h>

namespace ap {
namespace {
struct ProgramWindows {
    QSet<DWORD> pids;
    HWND selected = nullptr;
};

BOOL CALLBACK selectWindow(HWND window, LPARAM param)
{
    auto& candidates = *reinterpret_cast<ProgramWindows*>(param);
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (!candidates.pids.contains(pid) || !IsWindowVisible(window) || !IsWindowEnabled(window) ||
        (GetWindowLongPtrW(window, GWL_EXSTYLE) & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE))) return TRUE;
    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked) return TRUE;
    // EnumWindows follows the desktop Z order. Keep the first usable window.
    candidates.selected = window;
    return FALSE;
}

QString imagePath(DWORD pid)
{
    const auto process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return {};
    wchar_t buffer[32768];
    DWORD length = static_cast<DWORD>(std::size(buffer));
    const auto ok = QueryFullProcessImageNameW(process, 0, buffer, &length);
    CloseHandle(process);
    return ok ? QFileInfo(QString::fromWCharArray(buffer, static_cast<int>(length))).canonicalFilePath() : QString();
}

std::wstring windowsArgumentString(const QStringList& arguments)
{
    std::wstring result;
    for (const auto& argument : arguments) {
        if (!result.empty()) result.push_back(L' ');
        result.push_back(L'\"');
        size_t backslashes = 0;
        for (const auto character : argument.toStdWString()) {
            if (character == L'\\') {
                ++backslashes;
            } else if (character == L'\"') {
                result.append(backslashes * 2 + 1, L'\\');
                result.push_back(L'\"');
                backslashes = 0;
            } else {
                result.append(backslashes, L'\\');
                backslashes = 0;
                result.push_back(character);
            }
        }
        result.append(backslashes * 2, L'\\');
        result.push_back(L'\"');
    }
    return result;
}
}

RunningProgram runningProgram(const QString& target)
{
    QFileInfo file(target);
    if (!file.isFile()) return {};
    QString path = file.canonicalFilePath();
    if (file.suffix().compare("lnk", Qt::CaseInsensitive) == 0) {
        QString shortcutTarget, arguments, directory, description, error;
        if (resolveWindowsShortcut(file.filePath(), shortcutTarget, arguments, directory, description, error) &&
            !shortcutTarget.trimmed().isEmpty()) path = shortcutTarget.trimmed();
        else if (!file.symLinkTarget().isEmpty()) path = file.symLinkTarget();
        else return {};
    }
    QFileInfo executable(path);
    if (!executable.isAbsolute()) executable = QFileInfo(QDir::cleanPath(file.absolutePath() + QLatin1Char('/') + path));
    executable.setFile(executable.canonicalFilePath());
    if (!executable.isFile()) return {};
    const auto suffix = executable.suffix().toLower();
    if (suffix != "exe" && suffix != "com") return {};
    const auto snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return {};
    ProgramWindows matches;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (Process32FirstW(snapshot, &entry)) {
        do {
            const auto pid = entry.th32ProcessID;
            if (pid == GetCurrentProcessId() ||
                executable.fileName().compare(QString::fromWCharArray(entry.szExeFile), Qt::CaseInsensitive) != 0) continue;
            if (executable.filePath().compare(imagePath(pid), Qt::CaseInsensitive) == 0)
                matches.pids.insert(pid);
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    if (matches.pids.isEmpty()) return {};
    EnumWindows(selectWindow, reinterpret_cast<LPARAM>(&matches));
    return {true, reinterpret_cast<platform::Window>(matches.selected)};
}

bool parseActivationShortcut(const QString& text, HotkeySpec& spec, QString& error)
{
    const auto source = text.trimmed();
    QStringList parts;
    qsizetype pos = 0;
    while (pos < source.size()) {
        const auto mark = source[pos];
        if (mark == '^') parts.append("Ctrl");
        else if (mark == '%') parts.append("Alt");
        else if (mark == '+') parts.append("Shift");
        else break;
        ++pos;
    }
    auto key = source.mid(pos);
    if (key.startsWith('{') && key.endsWith('}')) key = key.mid(1, key.size() - 2);
    if (pos && key.contains('+')) {
        error = QStringLiteral("请使用一种快捷键格式，例如 ^%z 或 Ctrl+Alt+Z。");
        return false;
    }
    parts.append(key);
    if (parseHotkey(parts.join('+'), spec, error)) return true;
    error.prepend(QStringLiteral("激活窗口快捷键无效。"));
    return false;
}

const QList<LaunchStyle>& launchStyles()
{
    static const QList<LaunchStyle> entries{
        {"normal",QStringLiteral("普通(Normal)"),SW_SHOWNORMAL},
        {"hidden",QStringLiteral("隐藏(Hidden)"),SW_HIDE},
        {"minimized",QStringLiteral("最小化(Minimized)"),SW_SHOWMINIMIZED},
        {"maximized",QStringLiteral("最大化(Maximized)"),SW_SHOWMAXIMIZED}
    };
    return entries;
}

int launchShowCommand(const QString& style)
{
    if(style.isEmpty())return SW_SHOWNORMAL;
    for(const auto& item:launchStyles())if(item.key==style)return item.showCommand;
    return -1;
}

bool isShellLaunchTarget(const QString& program)
{
    const auto value = program.trimmed();
    static const QRegularExpression scheme(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]*:"));
    static const QRegularExpression drivePath(QStringLiteral("^[A-Za-z]:"));
    if (scheme.match(value).hasMatch() && !drivePath.match(value).hasMatch()) return true;
    const QFileInfo file(value);
    const auto suffix=file.suffix().toLower();
    if(suffix=="msc" || suffix=="cpl" || suffix=="lnk" || suffix=="url" || suffix=="appref-ms")return true;
    const auto local=QDir::fromNativeSeparators(value);
    // Do not probe a network share just to classify an executable name.
    if(local.startsWith("//"))return suffix!="exe" && suffix!="com";
    if(file.isDir())return true;
    if(suffix=="exe" || suffix=="com")return false;
    return file.isFile();
}

bool runProgramWithShellExecute(const QString& program, const QStringList& arguments,
                                const QString& workingDirectory, bool elevated, QString& error,
                                const ShellExecuteInvoker& invoke, int showCommand)
{
    const auto nativeProgram = QDir::toNativeSeparators(program.trimmed()).toStdWString();
    const auto nativeDirectory = QDir::toNativeSeparators(workingDirectory).toStdWString();
    const auto nativeArguments = windowsArgumentString(arguments);
    ShellExecuteRequest request{QString::fromWCharArray(nativeProgram.c_str()),arguments,
                                QString::fromWCharArray(nativeArguments.c_str()),
                                QString::fromWCharArray(nativeDirectory.c_str()),
                                elevated ? QStringLiteral("runas") : QStringLiteral("open"),
                                elevated,showCommand};
    SHELLEXECUTEINFOW execute{};
    execute.cbSize = sizeof(execute);
    execute.fMask = SEE_MASK_NOCLOSEPROCESS;
    execute.lpVerb = elevated ? L"runas" : L"open";
    execute.lpFile = nativeProgram.c_str();
    execute.lpParameters = nativeArguments.empty() ? nullptr : nativeArguments.c_str();
    execute.lpDirectory = nativeDirectory.empty() ? nullptr : nativeDirectory.c_str();
    execute.nShow = request.showCommand;
    DWORD errorCode = ERROR_SUCCESS;
    const auto succeeded = invoke ? invoke(request, errorCode) : ShellExecuteExW(&execute) != FALSE;
    if (!succeeded) {
        if (!invoke) errorCode = GetLastError();
        if (elevated && errorCode == ERROR_CANCELLED)
            error = QStringLiteral("已取消管理员权限请求，程序未启动。");
        else if (elevated)
            error = QStringLiteral("无法以管理员身份启动程序（Windows 错误 %1）。").arg(errorCode);
        else
            error = QStringLiteral("Windows Shell 无法打开目标（Windows 错误 %1）。").arg(errorCode);
        return false;
    }
    if (execute.hProcess) CloseHandle(execute.hProcess);
    return true;
}

bool runProgramAsAdministrator(const QString& program, const QStringList& arguments,
                               const QString& workingDirectory, QString& error,
                               const ShellExecuteInvoker& invoke)
{
    return runProgramWithShellExecute(program, arguments, workingDirectory, true, error, invoke);
}
}
