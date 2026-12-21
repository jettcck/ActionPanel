#include "hostmodules.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <cstring>

#include <windows.h>
#include <oleauto.h>
#include <comdef.h>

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

class HostOp {
public:
    HostOp(const Step& step, ExecutionContext& context, QString& error)
        : step(step), context(context), error(error) {}

    QString raw(const QString& key) const
    {
        if (step.parameters.contains(key))
            return step.parameters.value(key);
        for (const auto& f : hostModuleFields(step.type)) {
            if (f.key == key)
                return f.initial;
        }
        return {};
    }

    QVariant value(const QString& key)
    {
        if (!ok)
            return {};
        const auto rawVal = raw(key);
        const auto trimmed = rawVal.trimmed();
        if (trimmed.startsWith(QLatin1Char('{')) && trimmed.endsWith(QLatin1Char('}'))
            && QJsonDocument::fromJson(trimmed.toUtf8()).isObject()) {
            return rawVal;
        }
        QVariant resolved;
        if (!context.resolve(rawVal, resolved, error))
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

// ============================================================================
// Process Execution Helper with Timeout & Cancellation
// ============================================================================

struct ProcessResult {
    bool started = false;
    bool timedOut = false;
    bool cancelled = false;
    int exitCode = -1;
    QByteArray stdoutBytes;
    QByteArray stderrBytes;
    QString errorText;
};

QString decodeProcessBytes(const QByteArray& bytes, const QString& encoding)
{
    if (bytes.isEmpty())
        return {};
    if (encoding == "gb18030" || encoding == "system") {
        const UINT cp = (encoding == "gb18030") ? 54936 : CP_ACP;
        const int count = MultiByteToWideChar(cp, 0, bytes.constData(), static_cast<int>(bytes.size()), nullptr, 0);
        if (count > 0) {
            QString out(count, Qt::Uninitialized);
            MultiByteToWideChar(cp, 0, bytes.constData(), static_cast<int>(bytes.size()),
                                reinterpret_cast<wchar_t*>(out.data()), count);
            return out;
        }
    }
    QStringDecoder dec(QStringConverter::Utf8);
    QString decoded = dec(bytes);
    if (!dec.hasError() || encoding == "utf8")
        return decoded;
    // Fallback to ACP on Windows if invalid UTF-8
    const int count = MultiByteToWideChar(CP_ACP, 0, bytes.constData(), static_cast<int>(bytes.size()), nullptr, 0);
    if (count > 0) {
        QString out(count, Qt::Uninitialized);
        MultiByteToWideChar(CP_ACP, 0, bytes.constData(), static_cast<int>(bytes.size()),
                            reinterpret_cast<wchar_t*>(out.data()), count);
        return out;
    }
    return QString::fromUtf8(bytes);
}

ProcessResult runProcessSync(const QString& program, const QStringList& args,
                             const QString& workDir, const QProcessEnvironment& env,
                             int timeoutMs, const std::function<bool()>& cancelled)
{
    ProcessResult res;
    QProcess proc;
    proc.setProgram(program);
    proc.setArguments(args);
    if (!workDir.isEmpty())
        proc.setWorkingDirectory(workDir);
    proc.setProcessEnvironment(env);

    QObject::connect(&proc, &QProcess::readyReadStandardOutput, &proc, [&] {
        res.stdoutBytes.append(proc.readAllStandardOutput());
    });
    QObject::connect(&proc, &QProcess::readyReadStandardError, &proc, [&] {
        res.stderrBytes.append(proc.readAllStandardError());
    });

    proc.start();
    if (!proc.waitForStarted(std::min(timeoutMs, 10000))) {
        res.errorText = QStringLiteral("无法启动进程 %1：%2").arg(program, proc.errorString());
        return res;
    }
    res.started = true;

    QElapsedTimer timer;
    timer.start();
    while (proc.state() != QProcess::NotRunning) {
        if (cancelled && cancelled()) {
            res.cancelled = true;
            proc.kill();
            proc.waitForFinished(2000);
            res.errorText = QStringLiteral("脚本执行已取消。");
            return res;
        }
        if (timer.elapsed() >= timeoutMs) {
            res.timedOut = true;
            proc.kill();
            proc.waitForFinished(2000);
            res.errorText = QStringLiteral("脚本执行超时（%1 ms）。").arg(timeoutMs);
            return res;
        }
        proc.waitForFinished(40);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    res.stdoutBytes.append(proc.readAllStandardOutput());
    res.stderrBytes.append(proc.readAllStandardError());
    res.exitCode = proc.exitCode();
    return res;
}

QStringList splitVarNames(const QString& text)
{
    QStringList names;
    for (const auto& part : text.split(QRegularExpression(QStringLiteral("[,;，；\\s]+")), Qt::SkipEmptyParts)) {
        const auto trimmed = part.trimmed();
        if (!trimmed.isEmpty())
            names.append(trimmed);
    }
    return names;
}

QJsonObject buildInputsJson(const ExecutionContext& context, const QStringList& varNames)
{
    QJsonObject obj;
    for (const auto& name : varNames) {
        if (context.values().contains(name))
            obj.insert(name, QJsonValue::fromVariant(context.values().value(name)));
    }
    return obj;
}

// ============================================================================
// Chrome DevTools Protocol (CDP) HTTP + Lightweight RFC 6455 WS Client
// ============================================================================

bool httpGetJson(const QUrl& url, int timeoutMs, const std::function<bool()>& cancelled,
                 QByteArray& outBody, QString& err)
{
    QNetworkAccessManager manager;
    QNetworkRequest req(url);
    QNetworkReply* reply = manager.get(req);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);

    bool timedOut = false, wasCancelled = false;
    QTimer tTimer;
    tTimer.setSingleShot(true);
    QObject::connect(&tTimer, &QTimer::timeout, &loop, [&] { timedOut = true; reply->abort(); loop.quit(); });
    tTimer.start(timeoutMs);

    QTimer cTimer;
    cTimer.setInterval(40);
    QObject::connect(&cTimer, &QTimer::timeout, &loop, [&] {
        if (cancelled && cancelled()) { wasCancelled = true; reply->abort(); loop.quit(); }
    });
    if (cancelled) cTimer.start();
    if (!reply->isFinished()) loop.exec();

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    outBody = reply->readAll();
    const auto netErr = reply->error();
    const auto errStr = reply->errorString();
    reply->deleteLater();

    if (wasCancelled) { err = QStringLiteral("浏览器控制已取消。"); return false; }
    if (timedOut) { err = QStringLiteral("连接浏览器调试端口超时。"); return false; }
    if (netErr != QNetworkReply::NoError && status == 0) {
        err = QStringLiteral("无法连接浏览器调试端口（%1）：%2").arg(url.toString(), errStr);
        return false;
    }
    if (status >= 400) {
        err = QStringLiteral("浏览器调试接口返回 HTTP %1。").arg(status);
        return false;
    }
    return true;
}

QByteArray makeWsMaskedFrame(quint8 opcode, const QByteArray& payload)
{
    QByteArray frame;
    frame.append(static_cast<char>(0x80 | (opcode & 0x0F)));
    const quint64 len = static_cast<quint64>(payload.size());
    if (len < 126) {
        frame.append(static_cast<char>(0x80 | len));
    } else if (len <= 0xFFFF) {
        frame.append(static_cast<char>(0x80 | 126));
        quint16 be = qToBigEndian(static_cast<quint16>(len));
        frame.append(reinterpret_cast<const char*>(&be), 2);
    } else {
        frame.append(static_cast<char>(0x80 | 127));
        quint64 be = qToBigEndian(len);
        frame.append(reinterpret_cast<const char*>(&be), 8);
    }
    quint32 mask = QRandomGenerator::global()->generate();
    const uchar m[4]{
        static_cast<uchar>((mask >> 24) & 0xFF), static_cast<uchar>((mask >> 16) & 0xFF),
        static_cast<uchar>((mask >> 8) & 0xFF), static_cast<uchar>(mask & 0xFF)};
    frame.append(reinterpret_cast<const char*>(m), 4);
    QByteArray masked(payload.size(), Qt::Uninitialized);
    for (qsizetype i = 0; i < payload.size(); ++i)
        masked[i] = static_cast<char>(static_cast<uchar>(payload[i]) ^ m[i & 3]);
    frame.append(masked);
    return frame;
}

bool consumeWsFrame(QByteArray& buf, quint8& opcode, QByteArray& payload)
{
    if (buf.size() < 2) return false;
    const uchar b0 = static_cast<uchar>(buf[0]);
    const uchar b1 = static_cast<uchar>(buf[1]);
    opcode = b0 & 0x0F;
    const bool masked = (b1 & 0x80) != 0;
    quint64 len = b1 & 0x7F;
    qsizetype off = 2;
    if (len == 126) {
        if (buf.size() < off + 2) return false;
        quint16 v = 0; memcpy(&v, buf.constData() + off, 2); len = qFromBigEndian(v); off += 2;
    } else if (len == 127) {
        if (buf.size() < off + 8) return false;
        quint64 v = 0; memcpy(&v, buf.constData() + off, 8); len = qFromBigEndian(v); off += 8;
    }
    uchar m[4]{};
    if (masked) {
        if (buf.size() < off + 4) return false;
        memcpy(m, buf.constData() + off, 4); off += 4;
    }
    if (static_cast<quint64>(buf.size() - off) < len) return false;
    payload = buf.mid(off, static_cast<qsizetype>(len));
    if (masked) {
        for (qsizetype i = 0; i < payload.size(); ++i)
            payload[i] = static_cast<char>(static_cast<uchar>(payload[i]) ^ m[i & 3]);
    }
    buf.remove(0, off + static_cast<qsizetype>(len));
    return true;
}

bool cdpSendCommand(const QString& wsUrlText, const QString& method, const QJsonObject& params,
                    int timeoutMs, const std::function<bool()>& cancelled,
                    QJsonObject& outResult, QString& err)
{
    const QUrl url(wsUrlText);
    if (!url.isValid() || url.host().isEmpty()) {
        err = QStringLiteral("无效的 CDP WebSocket 地址：%1").arg(wsUrlText);
        return false;
    }
    QTcpSocket sock;
    sock.connectToHost(url.host(), static_cast<quint16>(url.port(9222)));
    QElapsedTimer timer;
    timer.start();
    while (sock.state() != QAbstractSocket::ConnectedState) {
        if (cancelled && cancelled()) { err = QStringLiteral("CDP 操作已取消。"); return false; }
        if (timer.elapsed() >= timeoutMs || sock.state() == QAbstractSocket::UnconnectedState) {
            err = QStringLiteral("连接 CDP WebSocket 失败：%1").arg(sock.errorString());
            return false;
        }
        sock.waitForConnected(40);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }

    QByteArray nonce(16, Qt::Uninitialized);
    for (int i = 0; i < 16; ++i) nonce[i] = static_cast<char>(QRandomGenerator::global()->generate() & 0xFF);
    const QByteArray wsKey = nonce.toBase64();
    QString path = url.path();
    if (path.isEmpty()) path = QStringLiteral("/");
    if (url.hasQuery()) path += QLatin1Char('?') + url.query(QUrl::FullyEncoded);

    QByteArray hs = "GET " + path.toUtf8() + " HTTP/1.1\r\n"
        "Host: " + url.host().toUtf8() + ":" + QByteArray::number(url.port(9222)) + "\r\n"
        "Upgrade: websocket\r\nConnection: Upgrade\r\n"
        "Sec-WebSocket-Key: " + wsKey + "\r\nSec-WebSocket-Version: 13\r\n\r\n";
    sock.write(hs);
    sock.waitForBytesWritten(timeoutMs);

    QByteArray buf;
    while (!buf.contains("\r\n\r\n")) {
        if (cancelled && cancelled()) { err = QStringLiteral("CDP 操作已取消。"); return false; }
        if (timer.elapsed() >= timeoutMs) { err = QStringLiteral("CDP 握手超时。"); return false; }
        sock.waitForReadyRead(40);
        buf.append(sock.readAll());
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    const qsizetype hEnd = buf.indexOf("\r\n\r\n");
    const QString respLine = QString::fromLatin1(buf.left(hEnd)).section("\r\n", 0, 0);
    buf.remove(0, hEnd + 4);
    if (!respLine.contains(QStringLiteral(" 101"))) {
        err = QStringLiteral("CDP WebSocket 握手失败：%1").arg(respLine);
        return false;
    }

    const int reqId = 1;
    const QJsonObject msg{{"id", reqId}, {"method", method}, {"params", params}};
    sock.write(makeWsMaskedFrame(0x1, QJsonDocument(msg).toJson(QJsonDocument::Compact)));
    sock.waitForBytesWritten(timeoutMs);

    while (true) {
        if (cancelled && cancelled()) { err = QStringLiteral("CDP 操作已取消。"); return false; }
        if (timer.elapsed() >= timeoutMs) { err = QStringLiteral("等待 CDP 命令响应超时。"); return false; }
        quint8 op = 0;
        QByteArray payload;
        if (consumeWsFrame(buf, op, payload)) {
            if (op == 0x9) {
                sock.write(makeWsMaskedFrame(0xA, payload));
                continue;
            }
            if (op == 0x8) {
                err = QStringLiteral("CDP 连接被浏览器关闭。");
                return false;
            }
            if (op == 0x1) {
                const auto doc = QJsonDocument::fromJson(payload).object();
                if (doc.value("id").toInt() == reqId) {
                    if (doc.contains("error")) {
                        err = QStringLiteral("CDP 错误：%1").arg(doc.value("error").toObject().value("message").toString());
                        return false;
                    }
                    outResult = doc.value("result").toObject();
                    sock.disconnectFromHost();
                    return true;
                }
            }
            continue;
        }
        sock.waitForReadyRead(40);
        buf.append(sock.readAll());
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
}

// ============================================================================
// CSV / TSV RFC 4180 Helpers & Win32 COM IDispatch Helpers
// ============================================================================

QVariantList parseCsvText(const QString& text, QChar delimiter)
{
    QVariantList rows;
    QVariantList curRow;
    QString curField;
    bool inQuotes = false;

    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        if (inQuotes) {
            if (c == QLatin1Char('"')) {
                if (i + 1 < text.size() && text[i + 1] == QLatin1Char('"')) {
                    curField.append(QLatin1Char('"'));
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                curField.append(c);
            }
        } else {
            if (c == QLatin1Char('"') && curField.isEmpty()) {
                inQuotes = true;
            } else if (c == delimiter) {
                curRow.append(curField);
                curField.clear();
            } else if (c == QLatin1Char('\r') || c == QLatin1Char('\n')) {
                if (c == QLatin1Char('\r') && i + 1 < text.size() && text[i + 1] == QLatin1Char('\n'))
                    ++i;
                curRow.append(curField);
                curField.clear();
                rows.append(QVariant(curRow));
                curRow.clear();
            } else {
                curField.append(c);
            }
        }
    }
    if (!curField.isEmpty() || !curRow.isEmpty()) {
        curRow.append(curField);
        rows.append(QVariant(curRow));
    }
    return rows;
}

QString formatCsvRows(const QVariantList& rows, QChar delimiter)
{
    QStringList lines;
    for (const auto& rowVar : rows) {
        const auto cols = rowVar.toList();
        QStringList cells;
        for (const auto& cellVar : cols) {
            QString s = ExecutionContext::text(cellVar);
            if (s.contains(delimiter) || s.contains(QLatin1Char('"'))
                || s.contains(QLatin1Char('\n')) || s.contains(QLatin1Char('\r'))) {
                s.replace(QStringLiteral("\""), QStringLiteral("\"\""));
                s = QLatin1Char('"') + s + QLatin1Char('"');
            }
            cells.append(s);
        }
        lines.append(cells.join(delimiter));
    }
    return lines.join(QStringLiteral("\r\n"));
}

bool parseCellRef(const QString& cellRef, int& rowIdx, int& colIdx)
{
    static const QRegularExpression re(QStringLiteral("^([A-Za-z]+)([1-9][0-9]*)$"));
    const auto m = re.match(cellRef.trimmed());
    if (!m.hasMatch())
        return false;
    const QString letters = m.captured(1).toUpper();
    int col = 0;
    for (QChar ch : letters)
        col = col * 26 + (ch.unicode() - 'A' + 1);
    colIdx = col - 1;
    rowIdx = m.captured(2).toInt() - 1;
    return rowIdx >= 0 && colIdx >= 0;
}

QVariant variantFromCom(const VARIANT& v)
{
    switch (v.vt) {
    case VT_EMPTY:
    case VT_NULL:
        return {};
    case VT_BSTR:
        return v.bstrVal ? QString::fromWCharArray(v.bstrVal) : QString();
    case VT_I2:
        return static_cast<int>(v.iVal);
    case VT_I4:
        return static_cast<int>(v.lVal);
    case VT_I8:
        return static_cast<qlonglong>(v.llVal);
    case VT_R4:
        return static_cast<double>(v.fltVal);
    case VT_R8:
        return v.dblVal;
    case VT_BOOL:
        return v.boolVal != VARIANT_FALSE;
    default: {
        VARIANT strVar;
        VariantInit(&strVar);
        if (SUCCEEDED(VariantChangeType(&strVar, const_cast<VARIANT*>(&v), 0, VT_BSTR))) {
            const QString out = strVar.bstrVal ? QString::fromWCharArray(strVar.bstrVal) : QString();
            VariantClear(&strVar);
            return out;
        }
        return {};
    }
    }
}

bool comInvoke(IDispatch* disp, const QString& memberName, WORD flags,
               const QVariantList& args, VARIANT& outResult, QString& err)
{
    if (!disp) {
        err = QStringLiteral("COM 对象指针为空。");
        return false;
    }
    std::wstring wname = memberName.toStdWString();
    LPOLESTR names[1] = {wname.data()};
    DISPID dispId = DISPID_UNKNOWN;
    HRESULT hr = disp->GetIDsOfNames(IID_NULL, names, 1, LOCALE_USER_DEFAULT, &dispId);
    if (FAILED(hr)) {
        err = QStringLiteral("COM 对象缺少成员：%1 (0x%2)").arg(memberName).arg(static_cast<unsigned long>(hr), 8, 16, QLatin1Char('0'));
        return false;
    }

    // COM expects arguments in reverse order
    std::vector<VARIANT> comArgs(static_cast<size_t>(args.size()));
    for (int i = 0; i < args.size(); ++i) {
        auto& dst = comArgs[static_cast<size_t>(args.size() - 1 - i)];
        VariantInit(&dst);
        const auto& src = args[i];
        if (src.metaType().id() == QMetaType::Bool) {
            dst.vt = VT_BOOL;
            dst.boolVal = src.toBool() ? VARIANT_TRUE : VARIANT_FALSE;
        } else if (src.metaType().id() == QMetaType::Int || src.metaType().id() == QMetaType::LongLong) {
            dst.vt = VT_I4;
            dst.lVal = src.toInt();
        } else if (src.metaType().id() == QMetaType::Double) {
            dst.vt = VT_R8;
            dst.dblVal = src.toDouble();
        } else {
            dst.vt = VT_BSTR;
            const auto ws = ExecutionContext::text(src).toStdWString();
            dst.bstrVal = SysAllocString(ws.c_str());
        }
    }

    DISPPARAMS dp{};
    dp.cArgs = static_cast<UINT>(comArgs.size());
    dp.rgvarg = comArgs.empty() ? nullptr : comArgs.data();
    DISPID propPutId = DISPID_PROPERTYPUT;
    if (flags == DISPATCH_PROPERTYPUT) {
        dp.cNamedArgs = 1;
        dp.rgdispidNamedArgs = &propPutId;
    }

    VariantInit(&outResult);
    EXCEPINFO excep{};
    hr = disp->Invoke(dispId, IID_NULL, LOCALE_USER_DEFAULT, flags, &dp, &outResult, &excep, nullptr);
    for (auto& v : comArgs)
        VariantClear(&v);
    if (FAILED(hr)) {
        const QString desc = excep.bstrDescription ? QString::fromWCharArray(excep.bstrDescription) : QString();
        if (excep.bstrSource) SysFreeString(excep.bstrSource);
        if (excep.bstrDescription) SysFreeString(excep.bstrDescription);
        if (excep.bstrHelpFile) SysFreeString(excep.bstrHelpFile);
        err = QStringLiteral("COM 调用 %1 失败 (0x%2)%3")
            .arg(memberName)
            .arg(static_cast<unsigned long>(hr), 8, 16, QLatin1Char('0'))
            .arg(desc.isEmpty() ? QString() : QStringLiteral("：") + desc);
        return false;
    }
    return true;
}

} // namespace

bool isHostModule(StepType type)
{
    switch (type) {
    case StepType::ScriptExecute:
    case StepType::BrowserControl:
    case StepType::OfficeAutomation:
        return true;
    default:
        return false;
    }
}

QVector<ModuleField> hostModuleFields(StepType type)
{
    if (type == StepType::ScriptExecute) {
        return {
            choices("engine", QStringLiteral("脚本引擎"),
                    {{"PowerShell", "powershell"},
                     {"Python", "python"},
                     {"Node.js / JavaScript", "node"},
                     {"Windows Script Host (JScript)", "jscript"},
                     {"VBScript", "vbscript"},
                     {"CMD / Batch", "cmd"},
                     {"C# (.NET 编译缓存)", "csharp"}}),
            field("code", QStringLiteral("脚本代码"), Kind::Multiline, {}, true),
            field("inputVars", QStringLiteral("传入变量名（逗号分隔，自动注入）")),
            field("outputVars", QStringLiteral("回写变量名（逗号分隔，脚本写入输出 JSON）")),
            field("references", QStringLiteral("C# 程序集引用（每行一个 DLL，可选）"), Kind::Multiline),
            field("workingDirectory", QStringLiteral("工作目录（可选）")),
            choices("encoding", QStringLiteral("输出编码"),
                    {{QStringLiteral("自动 (UTF-8 / 系统代码页)"), "auto"},
                     {"UTF-8", "utf8"},
                     {"GB18030", "gb18030"},
                     {QStringLiteral("系统代码页 (ACP)"), "system"}}),
            field("timeoutMs", QStringLiteral("超时时间（毫秒）"), Kind::Text, "30000"),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("stdout", QStringLiteral("标准输出"), Kind::Output),
            field("stderr", QStringLiteral("标准错误"), Kind::Output),
            field("exitCode", QStringLiteral("退出码"), Kind::Output),
            field("jsonOutput", QStringLiteral("JSON 返回对象"), Kind::Output),
            field("elapsedMs", QStringLiteral("耗时（毫秒）"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    if (type == StepType::BrowserControl) {
        return {
            choices("operation", QStringLiteral("浏览器操作"),
                    {{QStringLiteral("获取标签页列表"), "listTabs"},
                     {QStringLiteral("新建标签页"), "newTab"},
                     {QStringLiteral("激活标签页"), "activateTab"},
                     {QStringLiteral("关闭标签页"), "closeTab"},
                     {QStringLiteral("页面跳转 (Navigate)"), "navigate"},
                     {QStringLiteral("执行页面 JS (Evaluate)"), "evalJs"},
                     {QStringLiteral("获取页面标题与 URL"), "getPageInfo"},
                     {QStringLiteral("获取 Cookie"), "getCookies"},
                     {QStringLiteral("页面截图 (PNG)"), "screenshot"}}),
            field("debugHost", QStringLiteral("CDP 调试主机"), Kind::Text, "127.0.0.1"),
            field("debugPort", QStringLiteral("CDP 调试端口"), Kind::Text, "9222"),
            field("tabMatch", QStringLiteral("标签页匹配（ID / 标题或 URL 子串，留空选首个）")),
            field("url", QStringLiteral("目标 URL")),
            field("script", QStringLiteral("JavaScript 表达式")),
            field("savePath", QStringLiteral("截图保存路径（PNG）")),
            field("timeoutMs", QStringLiteral("超时时间（毫秒）"), Kind::Text, "15000"),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("result", QStringLiteral("主文本结果"), Kind::Output),
            field("tabs", QStringLiteral("标签页列表"), Kind::Output),
            field("data", QStringLiteral("结构化数据 / Cookie / JS 值"), Kind::Output),
            field("imageOutput", QStringLiteral("截图图片变量"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    if (type == StepType::OfficeAutomation) {
        return {
            choices("operation", QStringLiteral("操作类型"),
                    {{QStringLiteral("读取 CSV / 表格"), "csvRead"},
                     {QStringLiteral("写入 CSV / 表格"), "csvWrite"},
                     {QStringLiteral("读取单元格 (CSV)"), "csvGetCell"},
                     {QStringLiteral("写入单元格 (CSV)"), "csvSetCell"},
                     {QStringLiteral("调用 COM 宿主属性/方法 (Excel/Word/CAD)"), "comInvoke"}}),
            field("filePath", QStringLiteral("表格文件路径 (.csv / .tsv)")),
            field("delimiter", QStringLiteral("列分隔符"), Kind::Text, ","),
            field("cellRef", QStringLiteral("单元格坐标（如 B2）"), Kind::Text, "A1"),
            field("cellValue", QStringLiteral("写入值 / 表格 JSON 二维数组"), Kind::Multiline),
            field("progId", QStringLiteral("COM ProgID（如 Excel.Application / Scripting.FileSystemObject）")),
            field("comAction", QStringLiteral("COM 调用方式"), Kind::Text, "method"),
            field("memberName", QStringLiteral("属性或方法名")),
            field("comArgs", QStringLiteral("参数列表（JSON 数组或每行一个参数）"), Kind::Multiline),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("result", QStringLiteral("文本 / 返回值"), Kind::Output),
            field("table", QStringLiteral("表格二维列表"), Kind::Output),
            field("rowCount", QStringLiteral("行数"), Kind::Output),
            field("colCount", QStringLiteral("列数"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    return {};
}

QString validateHostModule(const Step& step)
{
    const auto isExprOrVar = [](const QString& value) {
        return value.startsWith(QStringLiteral("$=")) || value.startsWith(QStringLiteral("$$"))
            || (value.startsWith(QLatin1Char('{')) && value.endsWith(QLatin1Char('}')));
    };

    for (const auto& f : hostModuleFields(step.type)) {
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

    if (step.type == StepType::BrowserControl) {
        const auto portText = step.parameters.value("debugPort", "9222");
        if (!isExprOrVar(portText)) {
            bool ok = false;
            const int p = portText.toInt(&ok);
            if (!ok || p < 1 || p > 65535)
                return QStringLiteral("CDP 调试端口应为 1–65535。");
        }
    }
    if (step.type == StepType::OfficeAutomation) {
        const auto op = step.parameters.value("operation", "csvRead");
        if (op == "comInvoke") {
            if (step.parameters.value("progId").trimmed().isEmpty())
                return QStringLiteral("请填写 COM ProgID。");
            if (step.parameters.value("memberName").trimmed().isEmpty())
                return QStringLiteral("请填写 COM 属性或方法名。");
        } else if (step.parameters.value("filePath").trimmed().isEmpty()) {
            return QStringLiteral("请填写表格文件路径。");
        }
    }
    return {};
}

bool executeHostModule(const Step& step, ExecutionContext& context, QString& error,
                       const ModuleServices& services)
{
    error.clear();
    HostOp op(step, context, error);
    const auto validation = validateHostModule(step);
    if (!validation.isEmpty())
        return op.fail(validation);

    if (services.cancelled && services.cancelled())
        return op.fail(QStringLiteral("宿主操作已取消。"));

    const bool stopIfFail = op.flag("stopIfFail");
    if (!op.ok)
        return false;

    // 1. ScriptExecute
    if (step.type == StepType::ScriptExecute) {
        const auto engine = op.raw("engine");
        const auto code = op.text("code");
        const auto inputVarList = splitVarNames(op.raw("inputVars"));
        const auto outputVarList = splitVarNames(op.raw("outputVars"));
        const auto referencesText = op.text("references");
        const auto workDir = op.text("workingDirectory").trimmed();
        const auto encoding = op.raw("encoding");
        const auto timeoutText = op.text("timeoutMs").trimmed();
        if (!op.ok)
            return false;

        bool tOk = false;
        const int timeoutMs = timeoutText.toInt(&tOk);
        if (!tOk || timeoutMs < 100 || timeoutMs > 600000)
            return op.failOrRecover(QStringLiteral("超时时间应为 100–600000 毫秒。"), stopIfFail);

        QTemporaryDir runDir;
        if (!runDir.isValid())
            return op.failOrRecover(QStringLiteral("无法创建脚本临时目录。"), stopIfFail);

        const QString inputsFile = runDir.filePath(QStringLiteral("ap_inputs.json"));
        const QString outputsFile = runDir.filePath(QStringLiteral("ap_outputs.json"));
        const QByteArray inputsBytes = QJsonDocument(buildInputsJson(context, inputVarList)).toJson(QJsonDocument::Compact);
        {
            QFile f(inputsFile);
            if (f.open(QIODevice::WriteOnly))
                f.write(inputsBytes);
        }

        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("AP_INPUTS_JSON"), QString::fromUtf8(inputsBytes));
        env.insert(QStringLiteral("AP_INPUTS_FILE"), QDir::toNativeSeparators(inputsFile));
        env.insert(QStringLiteral("AP_OUTPUTS_FILE"), QDir::toNativeSeparators(outputsFile));
        for (const auto& name : inputVarList) {
            if (context.values().contains(name))
                env.insert(QStringLiteral("AP_VAR_") + name, ExecutionContext::text(context.values().value(name)));
        }

        QElapsedTimer timer;
        timer.start();
        ProcessResult pr;

        if (engine == "powershell") {
            const QString scriptPath = runDir.filePath(QStringLiteral("script.ps1"));
            QFile sf(scriptPath);
            if (!sf.open(QIODevice::WriteOnly))
                return op.failOrRecover(QStringLiteral("无法写入 PowerShell 脚本文件。"), stopIfFail);
            QByteArray body;
            body.append("\xEF\xBB\xBF"); // UTF-8 BOM for Windows PowerShell 5.1
            body.append("[Console]::OutputEncoding = [System.Text.Encoding]::UTF8\r\n");
            body.append("$apInputs = Get-Content -LiteralPath $env:AP_INPUTS_FILE -Raw -Encoding UTF8 | ConvertFrom-Json\r\n");
            body.append("$apOutputs = @{}\r\n");
            for (const auto& name : inputVarList) {
                body.append(QStringLiteral("$%1 = $apInputs.%1\r\n").arg(name).toUtf8());
            }
            body.append(code.toUtf8());
            body.append("\r\nif ($apOutputs.Count -gt 0) { [System.IO.File]::WriteAllText($env:AP_OUTPUTS_FILE, ($apOutputs | ConvertTo-Json -Depth 10 -Compress), [System.Text.UTF8Encoding]::new($false)) }\r\n");
            sf.write(body);
            sf.close();
            pr = runProcessSync(QStringLiteral("powershell.exe"),
                                {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
                                 QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
                                 QStringLiteral("-File"), scriptPath},
                                workDir, env, timeoutMs, services.cancelled);
        } else if (engine == "python") {
            const QString scriptPath = runDir.filePath(QStringLiteral("script.py"));
            QFile sf(scriptPath);
            if (!sf.open(QIODevice::WriteOnly))
                return op.failOrRecover(QStringLiteral("无法写入 Python 脚本文件。"), stopIfFail);
            QByteArray body;
            body.append("# -*- coding: utf-8 -*-\nimport json, os, sys\n");
            body.append("with open(os.environ['AP_INPUTS_FILE'], 'r', encoding='utf-8') as _f:\n    ap_inputs = json.load(_f)\n");
            body.append("ap_outputs = {}\n");
            body.append("for _k, _v in ap_inputs.items():\n    globals()[_k] = _v\n");
            body.append(code.toUtf8());
            body.append("\nif ap_outputs:\n    with open(os.environ['AP_OUTPUTS_FILE'], 'w', encoding='utf-8') as _f:\n        json.dump(ap_outputs, _f, ensure_ascii=False)\n");
            sf.write(body);
            sf.close();
            env.insert(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));
            pr = runProcessSync(QStringLiteral("python"), {scriptPath}, workDir, env, timeoutMs, services.cancelled);
        } else if (engine == "node") {
            const QString scriptPath = runDir.filePath(QStringLiteral("script.js"));
            QFile sf(scriptPath);
            if (!sf.open(QIODevice::WriteOnly))
                return op.failOrRecover(QStringLiteral("无法写入 Node.js 脚本文件。"), stopIfFail);
            QByteArray body;
            body.append("const fs = require('fs');\n");
            body.append("const apInputs = JSON.parse(fs.readFileSync(process.env.AP_INPUTS_FILE, 'utf8'));\n");
            body.append("const apOutputs = {};\n");
            for (const auto& name : inputVarList)
                body.append(QStringLiteral("let %1 = apInputs[%2];\n").arg(name, QJsonDocument(QJsonArray{name}).toJson(QJsonDocument::Compact).mid(1).chopped(1)).toUtf8());
            body.append(code.toUtf8());
            body.append("\nif (Object.keys(apOutputs).length > 0) { fs.writeFileSync(process.env.AP_OUTPUTS_FILE, JSON.stringify(apOutputs), 'utf8'); }\n");
            sf.write(body);
            sf.close();
            pr = runProcessSync(QStringLiteral("node"), {scriptPath}, workDir, env, timeoutMs, services.cancelled);
        } else if (engine == "jscript" || engine == "vbscript") {
            const QString ext = (engine == "jscript") ? QStringLiteral(".js") : QStringLiteral(".vbs");
            const QString scriptPath = runDir.filePath(QStringLiteral("script") + ext);
            QFile sf(scriptPath);
            if (!sf.open(QIODevice::WriteOnly))
                return op.failOrRecover(QStringLiteral("无法写入 WSH 脚本文件。"), stopIfFail);
            sf.write(code.toUtf8());
            sf.close();
            pr = runProcessSync(QStringLiteral("cscript.exe"), {QStringLiteral("//Nologo"), scriptPath},
                                workDir, env, timeoutMs, services.cancelled);
        } else if (engine == "cmd") {
            const QString scriptPath = runDir.filePath(QStringLiteral("script.cmd"));
            QFile sf(scriptPath);
            if (!sf.open(QIODevice::WriteOnly))
                return op.failOrRecover(QStringLiteral("无法写入 CMD 脚本文件。"), stopIfFail);
            sf.write("@echo off\r\nchcp 65001 >nul\r\n" + code.toUtf8() + "\r\n");
            sf.close();
            pr = runProcessSync(QStringLiteral("cmd.exe"), {QStringLiteral("/c"), scriptPath},
                                workDir, env, timeoutMs, services.cancelled);
        } else if (engine == "csharp") {
            const QString cscPath = QStringLiteral("C:/Windows/Microsoft.NET/Framework64/v4.0.30319/csc.exe");
            if (!QFileInfo::exists(cscPath))
                return op.failOrRecover(QStringLiteral("未找到 .NET Framework C# 编译器：%1").arg(cscPath), stopIfFail);

            const QString cacheDir = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
                .filePath(QStringLiteral("ActionPanelCSharpCache"));
            QDir().mkpath(cacheDir);

            QStringList extraRefs;
            for (const auto& line : referencesText.split(QRegularExpression(QStringLiteral("\\r?\\n")), Qt::SkipEmptyParts)) {
                const auto r = line.trimmed();
                if (!r.isEmpty())
                    extraRefs.append(r);
            }

            // Build deterministic source wrapper
            QString csSource;
            csSource += QStringLiteral("using System;\nusing System.IO;\nusing System.Text;\nusing System.Linq;\nusing System.Collections.Generic;\nusing System.Web.Script.Serialization;\n");
            csSource += QStringLiteral("public static class ApScriptRunner {\n");
            csSource += QStringLiteral("    public static void Main(string[] args) {\n");
            csSource += QStringLiteral("        Console.OutputEncoding = Encoding.UTF8;\n");
            csSource += QStringLiteral("        var ser = new JavaScriptSerializer();\n");
            csSource += QStringLiteral("        var apInputs = ser.Deserialize<Dictionary<string, object>>(File.ReadAllText(Environment.GetEnvironmentVariable(\"AP_INPUTS_FILE\"), Encoding.UTF8)) ?? new Dictionary<string, object>();\n");
            csSource += QStringLiteral("        var apOutputs = new Dictionary<string, object>();\n");
            csSource += QStringLiteral("        Execute(apInputs, apOutputs);\n");
            csSource += QStringLiteral("        if (apOutputs.Count > 0) File.WriteAllText(Environment.GetEnvironmentVariable(\"AP_OUTPUTS_FILE\"), ser.Serialize(apOutputs), Encoding.UTF8);\n");
            csSource += QStringLiteral("    }\n");
            csSource += QStringLiteral("    static void Execute(Dictionary<string, object> apInputs, Dictionary<string, object> apOutputs) {\n");
            csSource += code + QStringLiteral("\n    }\n}\n");

            const QString cacheHash = QString::fromLatin1(
                QCryptographicHash::hash((csSource + extraRefs.join(";")).toUtf8(), QCryptographicHash::Sha256).toHex()).left(24);
            const QString exePath = QDir(cacheDir).filePath(QStringLiteral("ap_cs_%1.exe").arg(cacheHash));

            if (!QFileInfo::exists(exePath)) {
                const QString csPath = runDir.filePath(QStringLiteral("runner.cs"));
                QFile sf(csPath);
                if (!sf.open(QIODevice::WriteOnly))
                    return op.failOrRecover(QStringLiteral("无法写入 C# 源文件。"), stopIfFail);
                sf.write(csSource.toUtf8());
                sf.close();

                QStringList cscArgs{
                    QStringLiteral("/nologo"), QStringLiteral("/utf8output"),
                    QStringLiteral("/target:exe"), QStringLiteral("/optimize+"),
                    QStringLiteral("/out:") + QDir::toNativeSeparators(exePath),
                    QStringLiteral("/r:System.dll"), QStringLiteral("/r:System.Core.dll"),
                    QStringLiteral("/r:System.Web.Extensions.dll")};
                for (const auto& r : extraRefs)
                    cscArgs.append(QStringLiteral("/r:") + r);
                cscArgs.append(QDir::toNativeSeparators(csPath));

                const ProcessResult compileRes = runProcessSync(cscPath, cscArgs, workDir, env, timeoutMs, services.cancelled);
                if (compileRes.cancelled)
                    return op.fail(compileRes.errorText);
                if (compileRes.timedOut || !compileRes.started || compileRes.exitCode != 0) {
                    const QString cOut = decodeProcessBytes(compileRes.stdoutBytes + compileRes.stderrBytes, QStringLiteral("utf8")).trimmed();
                    return op.failOrRecover(QStringLiteral("C# 编译失败：%1").arg(cOut.isEmpty() ? compileRes.errorText : cOut),
                                            stopIfFail, {{"stderr", cOut}, {"exitCode", compileRes.exitCode}, {"elapsedMs", timer.elapsed()}});
                }
            }

            pr = runProcessSync(exePath, {}, workDir, env, timeoutMs, services.cancelled);
        } else {
            return op.fail(QStringLiteral("不支持的脚本引擎：%1").arg(engine));
        }

        if (pr.cancelled)
            return op.fail(pr.errorText);

        const QString stdoutStr = decodeProcessBytes(pr.stdoutBytes, encoding);
        const QString stderrStr = decodeProcessBytes(pr.stderrBytes, encoding);

        // Read back AP_OUTPUTS_FILE and update requested workflow variables
        QVariantMap outputMap;
        QFile outFile(outputsFile);
        if (outFile.exists() && outFile.open(QIODevice::ReadOnly)) {
            QByteArray rawOut = outFile.readAll();
            if (rawOut.startsWith("\xEF\xBB\xBF"))
                rawOut.remove(0, 3);
            const auto doc = QJsonDocument::fromJson(rawOut);
            if (doc.isObject())
                outputMap = doc.object().toVariantMap();
        }
        // Fallback: if stdout itself is valid JSON object/array, expose via jsonOutput
        QVariant jsonOutVal = outputMap.isEmpty() ? QVariant() : QVariant(outputMap);
        if (!jsonOutVal.isValid()) {
            const auto stdoutJson = QJsonDocument::fromJson(stdoutStr.trimmed().toUtf8());
            if (stdoutJson.isObject()) jsonOutVal = stdoutJson.object().toVariantMap();
            else if (stdoutJson.isArray()) jsonOutVal = stdoutJson.array().toVariantList();
        }

        const bool success = pr.started && !pr.timedOut && pr.exitCode == 0;
        QMap<QString, QVariant> outs{
            {"stdout", stdoutStr},
            {"stderr", stderrStr},
            {"exitCode", pr.exitCode},
            {"jsonOutput", jsonOutVal},
            {"elapsedMs", timer.elapsed()},
            {"isSuccess", success}};

        if (!success) {
            const QString msg = !pr.errorText.isEmpty()
                ? pr.errorText
                : QStringLiteral("脚本退出码非零 (%1)：%2").arg(pr.exitCode).arg(stderrStr.left(300));
            return op.failOrRecover(msg, stopIfFail, outs);
        }

        // Apply mapped outputVars atomically along with standard outputs
        auto next = context;
        for (const auto& vName : outputVarList) {
            if (outputMap.contains(vName) && !next.assign(vName, outputMap.value(vName), error))
                return false;
        }
        for (auto it = outs.cbegin(); it != outs.cend(); ++it) {
            const auto target = op.raw(it.key());
            if (!target.isEmpty() && !next.assign(target, it.value(), error))
                return false;
        }
        context = std::move(next);
        return true;
    }

    // 2. BrowserControl (Chrome DevTools Protocol)
    if (step.type == StepType::BrowserControl) {
        const auto method = op.raw("operation");
        const auto host = op.text("debugHost").trimmed();
        const auto portText = op.text("debugPort").trimmed();
        const auto tabMatch = op.text("tabMatch").trimmed();
        const auto targetUrl = op.text("url").trimmed();
        const auto script = op.text("script");
        const auto savePath = op.text("savePath").trimmed();
        const auto timeoutText = op.text("timeoutMs").trimmed();
        if (!op.ok)
            return false;

        bool pOk = false, tOk = false;
        const int port = portText.toInt(&pOk);
        const int timeoutMs = timeoutText.toInt(&tOk);
        if (!pOk || port < 1 || port > 65535)
            return op.failOrRecover(QStringLiteral("CDP 端口无效。"), stopIfFail);
        if (!tOk || timeoutMs < 100 || timeoutMs > 120000)
            return op.failOrRecover(QStringLiteral("超时时间应为 100–120000 毫秒。"), stopIfFail);

        const QString baseUrl = QStringLiteral("http://%1:%2").arg(host).arg(port);
        QByteArray rawTabs;
        QString httpErr;
        if (!httpGetJson(QUrl(baseUrl + QStringLiteral("/json/list")), timeoutMs, services.cancelled, rawTabs, httpErr))
            return op.failOrRecover(httpErr, stopIfFail);

        const auto tabsArr = QJsonDocument::fromJson(rawTabs).array();
        QVariantList tabList;
        QJsonObject matchedTab;
        for (const auto& entry : tabsArr) {
            const auto obj = entry.toObject();
            if (obj.value("type").toString() != "page")
                continue;
            const QVariantMap m{
                {"id", obj.value("id").toString()},
                {"title", obj.value("title").toString()},
                {"url", obj.value("url").toString()},
                {"webSocketDebuggerUrl", obj.value("webSocketDebuggerUrl").toString()}};
            tabList.append(m);
            if (matchedTab.isEmpty()) {
                if (tabMatch.isEmpty()
                    || obj.value("id").toString() == tabMatch
                    || obj.value("title").toString().contains(tabMatch, Qt::CaseInsensitive)
                    || obj.value("url").toString().contains(tabMatch, Qt::CaseInsensitive)) {
                    matchedTab = obj;
                }
            }
        }

        if (method == "listTabs") {
            return op.commitOutputs({
                {"result", QString::number(tabList.size())},
                {"tabs", tabList},
                {"data", tabList},
                {"isSuccess", true}});
        }
        if (method == "newTab") {
            QByteArray resp;
            const QString endpoint = targetUrl.isEmpty()
                ? (baseUrl + QStringLiteral("/json/new"))
                : (baseUrl + QStringLiteral("/json/new?") + QString::fromLatin1(QUrl::toPercentEncoding(targetUrl)));
            if (!httpGetJson(QUrl(endpoint), timeoutMs, services.cancelled, resp, httpErr))
                return op.failOrRecover(httpErr, stopIfFail);
            const auto created = QJsonDocument::fromJson(resp).object().toVariantMap();
            return op.commitOutputs({
                {"result", created.value("id").toString()},
                {"tabs", tabList},
                {"data", created},
                {"isSuccess", true}});
        }

        if (matchedTab.isEmpty())
            return op.failOrRecover(QStringLiteral("未找到匹配的浏览器标签页：%1").arg(tabMatch), stopIfFail, {{"tabs", tabList}});

        const QString tabId = matchedTab.value("id").toString();
        const QString wsUrl = matchedTab.value("webSocketDebuggerUrl").toString();

        if (method == "activateTab" || method == "closeTab") {
            QByteArray resp;
            const QString act = (method == "activateTab") ? QStringLiteral("/json/activate/") : QStringLiteral("/json/close/");
            if (!httpGetJson(QUrl(baseUrl + act + tabId), timeoutMs, services.cancelled, resp, httpErr))
                return op.failOrRecover(httpErr, stopIfFail);
            return op.commitOutputs({
                {"result", QString::fromUtf8(resp).trimmed()},
                {"tabs", tabList},
                {"isSuccess", true}});
        }
        if (method == "getPageInfo") {
            const QVariantMap info{{"id", tabId}, {"title", matchedTab.value("title").toString()}, {"url", matchedTab.value("url").toString()}};
            return op.commitOutputs({
                {"result", matchedTab.value("url").toString()},
                {"tabs", tabList},
                {"data", info},
                {"isSuccess", true}});
        }

        if (wsUrl.isEmpty())
            return op.failOrRecover(QStringLiteral("目标标签页未提供 WebSocket 调试地址。"), stopIfFail);

        QJsonObject cdpRes;
        QString cdpErr;
        if (method == "navigate") {
            if (!cdpSendCommand(wsUrl, QStringLiteral("Page.navigate"), {{"url", targetUrl}}, timeoutMs, services.cancelled, cdpRes, cdpErr))
                return op.failOrRecover(cdpErr, stopIfFail);
            return op.commitOutputs({{"result", targetUrl}, {"tabs", tabList}, {"data", cdpRes.toVariantMap()}, {"isSuccess", true}});
        }
        if (method == "evalJs") {
            if (!cdpSendCommand(wsUrl, QStringLiteral("Runtime.evaluate"),
                                {{"expression", script}, {"returnByValue", true}, {"awaitPromise", true}},
                                timeoutMs, services.cancelled, cdpRes, cdpErr)) {
                return op.failOrRecover(cdpErr, stopIfFail);
            }
            if (cdpRes.contains("exceptionDetails"))
                return op.failOrRecover(QStringLiteral("页面 JS 执行异常。"), stopIfFail, {{"data", cdpRes.toVariantMap()}});
            const auto val = cdpRes.value("result").toObject().value("value").toVariant();
            return op.commitOutputs({
                {"result", ExecutionContext::text(val)},
                {"tabs", tabList},
                {"data", val},
                {"isSuccess", true}});
        }
        if (method == "getCookies") {
            if (!cdpSendCommand(wsUrl, QStringLiteral("Network.getCookies"), {}, timeoutMs, services.cancelled, cdpRes, cdpErr))
                return op.failOrRecover(cdpErr, stopIfFail);
            const auto cookies = cdpRes.value("cookies").toArray().toVariantList();
            return op.commitOutputs({
                {"result", QString::number(cookies.size())},
                {"tabs", tabList},
                {"data", cookies},
                {"isSuccess", true}});
        }
        if (method == "screenshot") {
            if (!cdpSendCommand(wsUrl, QStringLiteral("Page.captureScreenshot"), {{"format", "png"}}, timeoutMs, services.cancelled, cdpRes, cdpErr))
                return op.failOrRecover(cdpErr, stopIfFail);
            const QByteArray pngBytes = QByteArray::fromBase64(cdpRes.value("data").toString().toLatin1());
            const QImage img = QImage::fromData(pngBytes, "PNG");
            if (img.isNull())
                return op.failOrRecover(QStringLiteral("解码浏览器截图 PNG 失败。"), stopIfFail);
            if (!savePath.isEmpty()) {
                QDir().mkpath(QFileInfo(savePath).absolutePath());
                if (!img.save(savePath))
                    return op.failOrRecover(QStringLiteral("保存浏览器截图失败：%1").arg(savePath), stopIfFail);
            }
            return op.commitOutputs({
                {"result", savePath.isEmpty() ? QStringLiteral("%1x%2").arg(img.width()).arg(img.height()) : QDir::toNativeSeparators(QFileInfo(savePath).absoluteFilePath())},
                {"tabs", tabList},
                {"imageOutput", QVariant::fromValue(img)},
                {"isSuccess", true}});
        }
        return op.fail(QStringLiteral("不支持的浏览器操作：%1").arg(method));
    }

    // 3. OfficeAutomation (CSV/TSV + Win32 COM Automation)
    if (step.type == StepType::OfficeAutomation) {
        const auto method = op.raw("operation");
        if (method == "comInvoke") {
            const auto progId = op.text("progId").trimmed();
            const auto comAction = op.text("comAction").trimmed().toLower();
            const auto memberName = op.text("memberName").trimmed();
            const auto comArgsText = op.text("comArgs").trimmed();
            if (!op.ok)
                return false;

            QVariantList args;
            if (!comArgsText.isEmpty()) {
                const auto jDoc = QJsonDocument::fromJson(comArgsText.toUtf8());
                if (jDoc.isArray()) {
                    args = jDoc.array().toVariantList();
                } else {
                    for (const auto& line : comArgsText.split(QRegularExpression(QStringLiteral("\\r?\\n")), Qt::SkipEmptyParts))
                        args.append(line);
                }
            }

            const HRESULT coHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            const bool needUninit = SUCCEEDED(coHr);
            struct CoGuard {
                bool u;
                ~CoGuard() { if (u) CoUninitialize(); }
            } guard{needUninit};

            CLSID clsid{};
            if (FAILED(CLSIDFromProgID(progId.toStdWString().c_str(), &clsid)))
                return op.failOrRecover(QStringLiteral("未找到 COM ProgID：%1").arg(progId), stopIfFail);

            IDispatch* disp = nullptr;
            const HRESULT createHr = CoCreateInstance(clsid, nullptr, CLSCTX_LOCAL_SERVER | CLSCTX_INPROC_SERVER,
                                                      IID_IDispatch, reinterpret_cast<void**>(&disp));
            if (FAILED(createHr) || !disp)
                return op.failOrRecover(QStringLiteral("无法创建 COM 实例 %1 (0x%2)").arg(progId).arg(static_cast<unsigned long>(createHr), 8, 16, QLatin1Char('0')), stopIfFail);

            WORD flags = DISPATCH_METHOD;
            if (comAction == "get" || comAction == "propertyget") flags = DISPATCH_PROPERTYGET;
            else if (comAction == "put" || comAction == "propertyset") flags = DISPATCH_PROPERTYPUT;

            VARIANT comResult;
            QString comErr;
            const bool invoked = comInvoke(disp, memberName, flags, args, comResult, comErr);
            disp->Release();
            if (!invoked)
                return op.failOrRecover(comErr, stopIfFail);

            const QVariant qtVal = variantFromCom(comResult);
            VariantClear(&comResult);
            return op.commitOutputs({
                {"result", ExecutionContext::text(qtVal)},
                {"isSuccess", true}});
        }

        // CSV / TSV operations
        const auto filePath = op.text("filePath").trimmed();
        const auto delimStr = op.text("delimiter");
        const QChar delim = (delimStr == QStringLiteral("\\t") || delimStr == QStringLiteral("\t"))
            ? QLatin1Char('\t')
            : (delimStr.isEmpty() ? QLatin1Char(',') : delimStr[0]);
        if (!op.ok)
            return false;

        if (method == "csvRead" || method == "csvGetCell" || method == "csvSetCell") {
            QFile file(filePath);
            if (!file.open(QIODevice::ReadOnly))
                return op.failOrRecover(QStringLiteral("无法读取表格文件：%1").arg(file.errorString()), stopIfFail);
            QByteArray raw = file.readAll();
            file.close();
            if (raw.startsWith("\xEF\xBB\xBF"))
                raw.remove(0, 3);
            QVariantList rows = parseCsvText(QString::fromUtf8(raw), delim);
            int maxCols = 0;
            for (const auto& r : rows)
                maxCols = std::max(maxCols, static_cast<int>(r.toList().size()));

            if (method == "csvRead") {
                return op.commitOutputs({
                    {"result", QString::fromUtf8(QJsonDocument(QJsonArray::fromVariantList(rows)).toJson(QJsonDocument::Compact))},
                    {"table", rows},
                    {"rowCount", rows.size()},
                    {"colCount", maxCols},
                    {"isSuccess", true}});
            }

            const auto cellRef = op.text("cellRef");
            if (!op.ok) return false;
            int rIdx = 0, cIdx = 0;
            if (!parseCellRef(cellRef, rIdx, cIdx))
                return op.failOrRecover(QStringLiteral("单元格坐标无效（如 A1 / B2）：%1").arg(cellRef), stopIfFail);

            if (method == "csvGetCell") {
                QString cellVal;
                if (rIdx < rows.size()) {
                    const auto rowCols = rows[rIdx].toList();
                    if (cIdx < rowCols.size())
                        cellVal = ExecutionContext::text(rowCols[cIdx]);
                }
                return op.commitOutputs({
                    {"result", cellVal},
                    {"table", rows},
                    {"rowCount", rows.size()},
                    {"colCount", maxCols},
                    {"isSuccess", true}});
            }

            // csvSetCell
            const auto newVal = op.text("cellValue");
            if (!op.ok) return false;
            while (rows.size() <= rIdx)
                rows.append(QVariant(QVariantList{}));
            QVariantList targetRow = rows[rIdx].toList();
            while (targetRow.size() <= cIdx)
                targetRow.append(QString());
            targetRow[cIdx] = newVal;
            rows[rIdx] = targetRow;
            maxCols = std::max(maxCols, static_cast<int>(targetRow.size()));

            QSaveFile out(filePath);
            if (!out.open(QIODevice::WriteOnly))
                return op.failOrRecover(QStringLiteral("无法写入表格文件：%1").arg(out.errorString()), stopIfFail);
            const QByteArray bytes = "\xEF\xBB\xBF" + formatCsvRows(rows, delim).toUtf8();
            if (out.write(bytes) != bytes.size() || !out.commit())
                return op.failOrRecover(QStringLiteral("保存表格文件失败：%1").arg(out.errorString()), stopIfFail);

            return op.commitOutputs({
                {"result", newVal},
                {"table", rows},
                {"rowCount", rows.size()},
                {"colCount", maxCols},
                {"isSuccess", true}});
        }

        if (method == "csvWrite") {
            const auto tableVal = op.value("cellValue");
            if (!op.ok) return false;
            QVariantList rows;
            if (tableVal.metaType().id() == QMetaType::QVariantList) {
                rows = tableVal.toList();
            } else {
                const auto txt = ExecutionContext::text(tableVal).trimmed();
                const auto jDoc = QJsonDocument::fromJson(txt.toUtf8());
                if (jDoc.isArray())
                    rows = jDoc.array().toVariantList();
                else
                    rows = parseCsvText(txt, delim);
            }
            int maxCols = 0;
            for (const auto& r : rows)
                maxCols = std::max(maxCols, static_cast<int>(r.toList().size()));

            QDir().mkpath(QFileInfo(filePath).absolutePath());
            QSaveFile out(filePath);
            if (!out.open(QIODevice::WriteOnly))
                return op.failOrRecover(QStringLiteral("无法创建表格文件：%1").arg(out.errorString()), stopIfFail);
            const QByteArray bytes = "\xEF\xBB\xBF" + formatCsvRows(rows, delim).toUtf8();
            if (out.write(bytes) != bytes.size() || !out.commit())
                return op.failOrRecover(QStringLiteral("保存表格文件失败：%1").arg(out.errorString()), stopIfFail);

            return op.commitOutputs({
                {"result", QDir::toNativeSeparators(QFileInfo(filePath).absoluteFilePath())},
                {"table", rows},
                {"rowCount", rows.size()},
                {"colCount", maxCols},
                {"isSuccess", true}});
        }
        return op.fail(QStringLiteral("不支持的 Office/表格操作：%1").arg(method));
    }

    return op.fail(QStringLiteral("未知宿主模块类型。"));
}

} // namespace ap
