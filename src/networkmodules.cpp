#include "networkmodules.h"
#include "websocketpool.h"
#include "websocketservice.h"
#include "utilitymodules.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QHttpMultiPart>
#include <QImage>
#include <QTemporaryFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeDatabase>
#include <QNetworkAccessManager>
#include <QNetworkCookie>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSslSocket>
#include <QStringDecoder>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <windows.h>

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

class NetOp {
public:
    NetOp(const Step& step, ExecutionContext& context, QString& error)
        : step(step), context(context), error(error) {}

    QString raw(const QString& key) const
    {
        if (step.parameters.contains(key))
            return step.parameters.value(key);
        for (const auto& f : networkModuleFields(step.type)) {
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
        if (step.type == StepType::HttpRequest && raw("resultType") != "text") {
            const bool image = raw("resultType") == "image";
            const auto key = image ? QStringLiteral("imageOutput") : QStringLiteral("bodyOut");
            const auto target = raw(key);
            if (!target.isEmpty()) {
                const auto result = next.values().value(target);
                if (image && result.metaType().id() != QMetaType::QImage)
                    return fail(QStringLiteral("图片结果需要独立的对象变量。"));
                if (!image && result != values.value(key))
                    return fail(QStringLiteral("临时文件路径需要独立的文本变量。"));
            }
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

bool configureProxy(QNetworkAccessManager& manager, const QString& proxyText, QString& error)
{
    const auto trimmed = proxyText.trimmed();
    if (trimmed.isEmpty())
        return true;
    const QUrl url(trimmed.contains(QStringLiteral("://")) ? trimmed : (QStringLiteral("http://") + trimmed));
    if (!url.isValid() || url.host().isEmpty() || url.port() <= 0) {
        error = QStringLiteral("代理地址无效：%1").arg(trimmed);
        return false;
    }
    const auto scheme = url.scheme().toLower();
    QNetworkProxy::ProxyType type = QNetworkProxy::HttpProxy;
    if (scheme == QStringLiteral("socks5") || scheme == QStringLiteral("socks5h"))
        type = QNetworkProxy::Socks5Proxy;
    else if (scheme != QStringLiteral("http") && scheme != QStringLiteral("https")) {
        error = QStringLiteral("不支持的代理协议：%1").arg(scheme);
        return false;
    }
    QNetworkProxy proxy(type, url.host(), static_cast<quint16>(url.port()), url.userName(), url.password());
    manager.setProxy(proxy);
    return true;
}

bool splitWebSocketCredentials(QString text, QString& username, QString& password)
{
    if (text.isEmpty()) return true;
    text.replace("\r\n", "\n");
    const auto lines = text.split('\n');
    if (lines.size() != 2 || lines[0].trimmed().isEmpty() || text.contains('\r')) return false;
    username = lines[0];
    password = lines[1];
    return true;
}

QVector<QPair<QString, QString>> parseHeaderLines(const QString& text)
{
    QVector<QPair<QString, QString>> headers;
    const auto lines = text.split(QRegularExpression(QStringLiteral("\\r?\\n")), Qt::SkipEmptyParts);
    for (const auto& line : lines) {
        const auto colon = line.indexOf(QLatin1Char(':'));
        if (colon <= 0)
            continue;
        const auto name = line.left(colon).trimmed();
        const auto val = line.mid(colon + 1).trimmed();
        if (!name.isEmpty())
            headers.append({name, val});
    }
    return headers;
}

QVector<QPair<QString, QString>> parseKeyValueLines(const QString& text)
{
    QVector<QPair<QString, QString>> pairs;
    const auto trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return pairs;
    if (trimmed.startsWith(QLatin1Char('{'))) {
        const auto doc = QJsonDocument::fromJson(trimmed.toUtf8());
        if (doc.isObject()) {
            const auto obj = doc.object();
            for (auto it = obj.constBegin(); it != obj.constEnd(); ++it)
                pairs.append({it.key(), it.value().toVariant().toString()});
            return pairs;
        }
    }
    const auto lines = text.split(QRegularExpression(QStringLiteral("\\r?\\n")), Qt::SkipEmptyParts);
    for (const auto& line : lines) {
        const auto eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0)
            continue;
        pairs.append({line.left(eq).trimmed(), line.mid(eq + 1).trimmed()});
    }
    return pairs;
}

QString decodeNetworkBytes(const QByteArray& bytes, const QString& encoding)
{
    if (bytes.isEmpty())
        return {};
    if (encoding == QStringLiteral("latin1"))
        return QString::fromLatin1(bytes);
    if (encoding == QStringLiteral("gb18030")) {
        const int count = MultiByteToWideChar(54936, 0, bytes.constData(), static_cast<int>(bytes.size()), nullptr, 0);
        if (count > 0) {
            QString out(count, Qt::Uninitialized);
            MultiByteToWideChar(54936, 0, bytes.constData(), static_cast<int>(bytes.size()),
                                reinterpret_cast<wchar_t*>(out.data()), count);
            return out;
        }
    }
    QStringDecoder decoder(QStringConverter::Utf8);
    QString decoded = decoder(bytes);
    if (!decoder.hasError() || encoding == QStringLiteral("utf8"))
        return decoded;
    // auto fallback to GB18030 if invalid UTF-8
    const int count = MultiByteToWideChar(54936, 0, bytes.constData(), static_cast<int>(bytes.size()), nullptr, 0);
    if (count > 0) {
        QString out(count, Qt::Uninitialized);
        MultiByteToWideChar(54936, 0, bytes.constData(), static_cast<int>(bytes.size()),
                            reinterpret_cast<wchar_t*>(out.data()), count);
        return out;
    }
    return QString::fromUtf8(bytes);
}

// Frame complete byte lines before decoding. Both UTF-8 characters and CRLF can span packets.
class SseLines {
public:
    template<typename Deliver>
    bool consume(const QByteArray& bytes, bool final, Deliver deliver)
    {
        for (const char ch : bytes) {
            const bool skip = afterCr_ && ch == '\n';
            afterCr_ = ch == '\r';
            if (skip) continue;
            if (ch != '\r' && ch != '\n') {
                partial_.append(ch);
                continue;
            }
            if (!send(deliver)) return false;
        }
        return !final || partial_.isEmpty() || send(deliver);
    }
private:
    template<typename Deliver>
    bool send(Deliver& deliver)
    {
        if (first_ && partial_.startsWith("\xEF\xBB\xBF")) partial_.remove(0, 3);
        first_ = false;
        const QString line = QString::fromUtf8(partial_);
        partial_.clear();
        return deliver(line);
    }
    QByteArray partial_;
    bool first_ = true;
    bool afterCr_ = false;
};

enum class TransferKind { Http, Download, Upload };

void waitReplyWithTimeoutAndCancel(QNetworkReply* reply, int timeoutMs, const ModuleServices& services,
                                   bool& timedOut, bool& wasCancelled, bool showProgress,
                                   TransferKind kind, qint64 offset = 0)
{
    timedOut = false;
    wasCancelled = false;
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    const auto& cancelled = services.cancelled;
    if (showProgress && services.networkProgress) {
        // The loop owns the connections, including when a retry replaces this reply.
        const auto report = [&](const QString& phase, qint64 count, qint64 total) {
            if (!timedOut && !wasCancelled && !(cancelled && cancelled()))
                services.networkProgress(phase, count, total);
        };
        if (kind != TransferKind::Download) {
            QObject::connect(reply, &QNetworkReply::uploadProgress, &loop,
                             [report, kind](qint64 sent, qint64 total) {
                if (sent > 0)
                    report(kind == TransferKind::Http ? QStringLiteral("HTTP 发送") : QStringLiteral("文件上传"),
                           sent, total);
            });
        }
        QObject::connect(reply, &QNetworkReply::downloadProgress, &loop,
                         [report, reply, kind, offset](qint64 received, qint64 total) {
            const auto label = kind == TransferKind::Http ? QStringLiteral("HTTP 接收")
                : kind == TransferKind::Download ? QStringLiteral("文件下载") : QStringLiteral("上传响应");
            // A server may ignore Range and serve the complete file (200).
            const qint64 prefix = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 206
                ? offset : 0;
            const auto limit = std::numeric_limits<qint64>::max() - prefix;
            if (received < 0 || received > limit) return;
            report(label, received + prefix, total < 0 || total > limit ? -1 : total + prefix);
        });
        const auto phase = kind == TransferKind::Http ? QStringLiteral("HTTP 请求")
            : kind == TransferKind::Download ? QStringLiteral("文件下载") : QStringLiteral("文件上传");
        report(phase, 0, -1);
    }
    if (cancelled && cancelled()) {
        wasCancelled = true;
        reply->abort();
        return;
    }

    QTimer timeoutTimer;
    timeoutTimer.setSingleShot(true);
    QObject::connect(&timeoutTimer, &QTimer::timeout, &loop, [&] {
        timedOut = true;
        reply->abort();
        loop.quit();
    });
    timeoutTimer.start(timeoutMs);

    QTimer cancelTimer;
    cancelTimer.setInterval(40);
    QObject::connect(&cancelTimer, &QTimer::timeout, &loop, [&] {
        if (cancelled && cancelled()) {
            wasCancelled = true;
            reply->abort();
            loop.quit();
        }
    });
    if (cancelled)
        cancelTimer.start();

    if (!reply->isFinished())
        loop.exec();
    // A final progress callback can cancel before the polling timer fires.
    wasCancelled = wasCancelled || (cancelled && cancelled());
}

bool waitSocketCondition(QSslSocket& socket, int timeoutMs, const std::function<bool()>& cancelled,
                         const std::function<bool()>& readyPred, QString& error, bool& wasCancelled)
{
    wasCancelled = false;
    QElapsedTimer timer;
    timer.start();
    while (!readyPred()) {
        if (cancelled && cancelled()) {
            wasCancelled = true;
            error = QStringLiteral("网络操作已取消。");
            return false;
        }
        const qint64 remaining = timeoutMs - timer.elapsed();
        if (remaining <= 0) {
            error = QStringLiteral("网络操作超时。");
            return false;
        }
        if (socket.state() == QAbstractSocket::UnconnectedState && socket.bytesAvailable() == 0) {
            error = socket.errorString().isEmpty() ? QStringLiteral("连接已关闭。") : socket.errorString();
            return false;
        }
        const int slice = static_cast<int>(std::min<qint64>(40, remaining));
        socket.waitForReadyRead(slice);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    return true;
}

bool writeAllSocket(QSslSocket& socket, const QByteArray& data, int timeoutMs,
                    const std::function<bool()>& cancelled, QString& error, bool& wasCancelled)
{
    wasCancelled = false;
    if (data.isEmpty())
        return true;
    socket.write(data);
    QElapsedTimer timer;
    timer.start();
    while (socket.bytesToWrite() > 0) {
        if (cancelled && cancelled()) {
            wasCancelled = true;
            error = QStringLiteral("网络发送已取消。");
            return false;
        }
        const qint64 remaining = timeoutMs - timer.elapsed();
        if (remaining <= 0) {
            error = QStringLiteral("网络发送超时。");
            return false;
        }
        const int slice = static_cast<int>(std::min<qint64>(40, remaining));
        socket.waitForBytesWritten(slice);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        if (socket.state() == QAbstractSocket::UnconnectedState && socket.bytesToWrite() > 0) {
            error = socket.errorString().isEmpty() ? QStringLiteral("发送期间连接断开。") : socket.errorString();
            return false;
        }
    }
    return true;
}

bool connectSocketWithTls(QSslSocket& socket, const QString& host, quint16 port, bool directTls,
                          bool ignoreSslErrors, int timeoutMs, const std::function<bool()>& cancelled,
                          QString& error, bool& wasCancelled)
{
    wasCancelled = false;
    if (ignoreSslErrors) {
        QObject::disconnect(&socket, &QSslSocket::sslErrors, nullptr, nullptr);
        QObject::connect(&socket, &QSslSocket::sslErrors, &socket,
                         [&socket](const QList<QSslError>&) { socket.ignoreSslErrors(); });
    }
    if (directTls)
        socket.connectToHostEncrypted(host, port);
    else
        socket.connectToHost(host, port);

    QElapsedTimer timer;
    timer.start();
    while (true) {
        if (cancelled && cancelled()) {
            wasCancelled = true;
            socket.abort();
            error = QStringLiteral("连接已取消。");
            return false;
        }
        if (directTls ? socket.isEncrypted() : (socket.state() == QAbstractSocket::ConnectedState))
            return true;
        if (socket.state() == QAbstractSocket::UnconnectedState) {
            error = socket.errorString().isEmpty() ? QStringLiteral("连接失败。") : socket.errorString();
            return false;
        }
        const qint64 remaining = timeoutMs - timer.elapsed();
        if (remaining <= 0) {
            socket.abort();
            error = QStringLiteral("连接超时。");
            return false;
        }
        const int slice = static_cast<int>(std::min<qint64>(40, remaining));
        if (directTls)
            socket.waitForEncrypted(slice);
        else
            socket.waitForConnected(slice);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
}

QByteArray buildWsClientFrame(quint8 opcode, const QByteArray& payload)
{
    QByteArray frame;
    frame.append(static_cast<char>(0x80 | (opcode & 0x0F))); // FIN=1
    const quint64 len = static_cast<quint64>(payload.size());
    if (len < 126) {
        frame.append(static_cast<char>(0x80 | len));
    } else if (len <= 0xFFFF) {
        frame.append(static_cast<char>(0x80 | 126));
        quint16 be = qToBigEndian(static_cast<quint16>(len));
        frame.append(reinterpret_cast<const char*>(&be), sizeof(be));
    } else {
        frame.append(static_cast<char>(0x80 | 127));
        quint64 be = qToBigEndian(len);
        frame.append(reinterpret_cast<const char*>(&be), sizeof(be));
    }
    quint32 mask = QRandomGenerator::global()->generate();
    const uchar maskBytes[4]{
        static_cast<uchar>((mask >> 24) & 0xFF),
        static_cast<uchar>((mask >> 16) & 0xFF),
        static_cast<uchar>((mask >> 8) & 0xFF),
        static_cast<uchar>(mask & 0xFF)};
    frame.append(reinterpret_cast<const char*>(maskBytes), 4);
    QByteArray masked(payload.size(), Qt::Uninitialized);
    for (qsizetype i = 0; i < payload.size(); ++i)
        masked[i] = static_cast<char>(static_cast<uchar>(payload[i]) ^ maskBytes[i & 3]);
    frame.append(masked);
    return frame;
}

struct WsParsedFrame {
    bool fin = true;
    quint8 opcode = 0;
    QByteArray payload;
};

bool tryConsumeWsFrame(QByteArray& buffer, WsParsedFrame& out, QString& error)
{
    if (buffer.size() < 2)
        return false;
    const uchar b0 = static_cast<uchar>(buffer[0]);
    const uchar b1 = static_cast<uchar>(buffer[1]);
    const bool fin = (b0 & 0x80) != 0;
    const quint8 opcode = b0 & 0x0F;
    const bool masked = (b1 & 0x80) != 0;
    quint64 len = b1 & 0x7F;
    qsizetype offset = 2;

    if (len == 126) {
        if (buffer.size() < offset + 2) return false;
        quint16 raw = 0;
        memcpy(&raw, buffer.constData() + offset, 2);
        len = qFromBigEndian(raw);
        offset += 2;
    } else if (len == 127) {
        if (buffer.size() < offset + 8) return false;
        quint64 raw = 0;
        memcpy(&raw, buffer.constData() + offset, 8);
        len = qFromBigEndian(raw);
        offset += 8;
    }
    if (len > 32ULL * 1024ULL * 1024ULL) {
        error = QStringLiteral("WebSocket 帧大小超过 32 MB 限制。");
        return false;
    }
    uchar maskKey[4]{};
    if (masked) {
        if (buffer.size() < offset + 4) return false;
        memcpy(maskKey, buffer.constData() + offset, 4);
        offset += 4;
    }
    if (static_cast<quint64>(buffer.size() - offset) < len)
        return false;

    QByteArray payload = buffer.mid(offset, static_cast<qsizetype>(len));
    if (masked) {
        for (qsizetype i = 0; i < payload.size(); ++i)
            payload[i] = static_cast<char>(static_cast<uchar>(payload[i]) ^ maskKey[i & 3]);
    }
    buffer.remove(0, offset + static_cast<qsizetype>(len));
    out = {fin, opcode, payload};
    return true;
}

bool readSmtpReply(QSslSocket& socket, QByteArray& buffer, int timeoutMs,
                   const std::function<bool()>& cancelled, int& code, QString& fullReply,
                   QString& error, bool& wasCancelled)
{
    code = 0;
    fullReply.clear();
    QStringList lines;
    while (true) {
        if (!waitSocketCondition(socket, timeoutMs, cancelled, [&] {
                if (socket.bytesAvailable() > 0)
                    buffer.append(socket.readAll());
                return buffer.contains('\n');
            }, error, wasCancelled)) {
            return false;
        }
        while (true) {
            const qsizetype nl = buffer.indexOf('\n');
            if (nl < 0)
                break;
            QByteArray rawLine = buffer.left(nl + 1);
            buffer.remove(0, nl + 1);
            const QString line = QString::fromUtf8(rawLine).trimmed();
            if (line.isEmpty())
                continue;
            lines.append(line);
            if (line.size() >= 3 && line[0].isDigit() && line[1].isDigit() && line[2].isDigit()) {
                if (line.size() == 3 || line[3] == QLatin1Char(' ')) {
                    code = line.left(3).toInt();
                    fullReply = lines.join(QStringLiteral("\n"));
                    return true;
                }
            }
        }
    }
}

QString encodeRfc2047Utf8(const QString& text)
{
    return QStringLiteral("=?UTF-8?B?") + QString::fromLatin1(text.toUtf8().toBase64()) + QStringLiteral("?=");
}

QStringList splitAddressList(const QString& raw)
{
    QStringList result;
    const auto parts = raw.split(QRegularExpression(QStringLiteral("[,;，；\\r\\n]+")), Qt::SkipEmptyParts);
    for (const auto& p : parts) {
        const auto addr = p.trimmed();
        if (!addr.isEmpty())
            result.append(addr);
    }
    return result;
}

QString extractBareEmail(const QString& address)
{
    const auto lt = address.indexOf(QLatin1Char('<'));
    const auto gt = address.indexOf(QLatin1Char('>'), lt + 1);
    if (lt >= 0 && gt > lt + 1)
        return address.mid(lt + 1, gt - lt - 1).trimmed();
    return address.trimmed();
}

} // namespace

bool isNetworkModule(StepType type)
{
    switch (type) {
    case StepType::HttpRequest:
    case StepType::FileTransfer:
    case StepType::WebSocketClient:
    case StepType::SendEmail:
        return true;
    default:
        return false;
    }
}

QVector<ModuleField> networkModuleFields(StepType type)
{
    if (type == StepType::HttpRequest) {
        return {
            choices("method", QStringLiteral("请求方法"),
                    {{"GET", "GET"}, {"POST", "POST"}, {"PUT", "PUT"}, {"PATCH", "PATCH"},
                     {"DELETE", "DELETE"}, {"HEAD", "HEAD"}, {"OPTIONS", "OPTIONS"}}),
            field("url", QStringLiteral("请求 URL"), Kind::Text, {}, true),
            field("queryParams", QStringLiteral("查询参数（每行 key=value 或 JSON）"), Kind::Multiline),
            field("headers", QStringLiteral("请求头（每行 Name: Value）"), Kind::Multiline),
            field("cookies", QStringLiteral("Cookie（每行 name=value）"), Kind::Multiline),
            choices("contentType", QStringLiteral("正文格式"),
                    {{QStringLiteral("默认 / 由请求头指定"), "none"},
                     {"JSON (application/json)", "json"},
                     {"表单 (x-www-form-urlencoded)", "form"},
                     {"纯文本 (text/plain)", "text"},
                     {"XML (application/xml)", "xml"}}),
            field("body", QStringLiteral("请求正文"), Kind::Multiline),
            choices("resultType", QStringLiteral("结果类型"),
                    {{QStringLiteral("文本"), "text"}, {QStringLiteral("图片"), "image"},
                     {QStringLiteral("文件"), "file"}}),
            choices("encoding", QStringLiteral("响应编码"),
                    {{QStringLiteral("自动 (UTF-8 / GB18030)"), "auto"},
                     {"UTF-8", "utf8"},
                     {"GB18030", "gb18030"},
                     {"Latin-1", "latin1"}}),
            field("proxy", QStringLiteral("代理地址（可选，http:// 或 socks5://）")),
            field("ignoreSslErrors", QStringLiteral("忽略 SSL 证书错误"), Kind::Boolean, "false"),
            field("followRedirects", QStringLiteral("自动跟随重定向"), Kind::Boolean, "true"),
            field("useSse", QStringLiteral("使用 SSE 流式输出响应"), Kind::Boolean, "false"),
            field("sseHandler", QStringLiteral("SSE 流式响应处理子程序"), Kind::Subprogram),
            field("showProgress", QStringLiteral("显示进度条"), Kind::Boolean, "false"),
            field("timeoutMs", QStringLiteral("超时时间（毫秒）"), Kind::Text, "15000"),
            field("retries", QStringLiteral("失败重试次数 (0–5)"), Kind::Text, "0"),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("statusCode", QStringLiteral("HTTP 状态码"), Kind::Output),
            field("bodyOut", QStringLiteral("文本结果"), Kind::Output),
            field("imageOutput", QStringLiteral("图片结果"), Kind::Output),
            field("jsonResult", QStringLiteral("JSON 结果"), Kind::Output),
            field("responseHeaders", QStringLiteral("响应头词典"), Kind::Output),
            field("responseCookies", QStringLiteral("响应 Cookie"), Kind::Output),
            field("finalUrl", QStringLiteral("最终 URL"), Kind::Output),
            field("elapsedMs", QStringLiteral("耗时（毫秒）"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    if (type == StepType::FileTransfer) {
        return {
            choices("operation", QStringLiteral("传输方向"),
                    {{QStringLiteral("下载文件"), "download"},
                     {QStringLiteral("上传文件 (Multipart 表单)"), "uploadMultipart"},
                     {QStringLiteral("上传文件 (原始流)"), "uploadRaw"}}),
            field("url", QStringLiteral("URL 地址"), Kind::Text, {}, true),
            field("filePath", QStringLiteral("本地文件路径"), Kind::Text, {}, true),
            choices("uploadMethod", QStringLiteral("上传方法"), {{"POST", "POST"}, {"PUT", "PUT"}}),
            field("fieldName", QStringLiteral("表单文件字段名"), Kind::Text, "file"),
            field("extraFields", QStringLiteral("附加表单字段（每行 key=value）"), Kind::Multiline),
            field("headers", QStringLiteral("请求头（每行 Name: Value）"), Kind::Multiline),
            choices("overwrite", QStringLiteral("目标已存在策略"),
                    {{QStringLiteral("覆盖已有文件"), "overwrite"},
                     {QStringLiteral("跳过下载"), "skip"},
                     {QStringLiteral("报错失败"), "fail"},
                     {QStringLiteral("断点续传 (Range)"), "resume"}}),
            field("expectedSha256", QStringLiteral("期望 SHA256 校验值（可选）")),
            field("proxy", QStringLiteral("代理地址（可选）")),
            field("ignoreSslErrors", QStringLiteral("忽略 SSL 证书错误"), Kind::Boolean, "false"),
            field("showProgress", QStringLiteral("显示进度条"), Kind::Boolean, "false"),
            field("timeoutMs", QStringLiteral("超时时间（毫秒）"), Kind::Text, "60000"),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("result", QStringLiteral("保存路径 / 响应正文"), Kind::Output),
            field("statusCode", QStringLiteral("HTTP 状态码"), Kind::Output),
            field("bytesTransferred", QStringLiteral("传输字节数"), Kind::Output),
            field("sha256", QStringLiteral("SHA256 校验值"), Kind::Output),
            field("elapsedMs", QStringLiteral("耗时（毫秒）"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    if (type == StepType::WebSocketClient) {
        return {
            choices("operation", QStringLiteral("操作类型"),
                    {{QStringLiteral("发送并等待接收"), "sendAndReceive"},
                     {QStringLiteral("仅发送消息"), "sendOnly"},
                     {QStringLiteral("仅等待接收"), "receiveOnly"},
                     {QStringLiteral("客户端：连接到 WebSocket 服务"), "connect"},
                     {QStringLiteral("客户端：向 WebSocket 服务发送消息"), "send"},
                     {QStringLiteral("获取连接状态"), "status"},
                     {QStringLiteral("关闭连接"), "close"},
                     {QStringLiteral("向客户端发送 文本"), "broadcast"},
                     {QStringLiteral("向客户端发送 文件(二进制方式)"), "broadcastFile"},
                     {QStringLiteral("向客户端发送 文件(Base64方式)"), "broadcastBase64"}}),
            field("url", QStringLiteral("服务器地址")),
            field("connectionId", QStringLiteral("连接ID")),
            field("messageHandler", QStringLiteral("消息处理子程序"), Kind::Subprogram),
            field("message", QStringLiteral("消息内容"), Kind::Multiline),
            field("credentials", QStringLiteral("账号密码"), Kind::Multiline),
            field("cookies", QStringLiteral("Cookie"), Kind::Multiline),
            field("origin", QStringLiteral("Origin")),
            field("notifyClosed", QStringLiteral("服务断开时通知动作"), Kind::Boolean, "false"),
            field("headers", QStringLiteral("握手请求头"), Kind::Multiline),
            field("maxMessages", QStringLiteral("最多接收条数 (1–100)"), Kind::Text, "1"),
            field("ignoreSslErrors", QStringLiteral("忽略 SSL 证书错误"), Kind::Boolean, "false"),
            field("maxRetries", QStringLiteral("连接失败重试次数 (0–5)"), Kind::Text, "0"),
            field("retryDelayMs", QStringLiteral("重试间隔（毫秒）"), Kind::Text, "250"),
            field("timeoutMs", QStringLiteral("超时时间（毫秒）"), Kind::Text, "10000"),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("result", QStringLiteral("接收消息文本"), Kind::Output),
            field("messages", QStringLiteral("消息列表"), Kind::Output),
            field("closeCode", QStringLiteral("关闭状态码"), Kind::Output),
            field("connected", QStringLiteral("是否已连接"), Kind::Output),
            field("elapsedMs", QStringLiteral("耗时（毫秒）"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    if (type == StepType::SendEmail) {
        return {
            field("host", QStringLiteral("SMTP 服务器"), Kind::Text, {}, true),
            field("port", QStringLiteral("端口"), Kind::Text, "587", true),
            choices("security", QStringLiteral("加密方式"),
                    {{"STARTTLS", "starttls"}, {"SSL / TLS", "ssl"}, {QStringLiteral("不加密 (明文)"), "none"}}),
            field("username", QStringLiteral("用户名（可选）")),
            field("password", QStringLiteral("密码 / 授权码（可选）")),
            field("from", QStringLiteral("发件人邮箱"), Kind::Text, {}, true),
            field("to", QStringLiteral("收件人（逗号/分号分隔）"), Kind::Text, {}, true),
            field("cc", QStringLiteral("抄送（可选）")),
            field("bcc", QStringLiteral("密送（可选）")),
            field("subject", QStringLiteral("邮件主题"), Kind::Text, {}, true),
            field("isHtml", QStringLiteral("HTML 正文"), Kind::Boolean, "false"),
            field("body", QStringLiteral("邮件正文"), Kind::Multiline),
            field("attachments", QStringLiteral("附件路径（每行一个）"), Kind::Multiline),
            field("ignoreSslErrors", QStringLiteral("忽略 SSL 证书错误"), Kind::Boolean, "false"),
            field("timeoutMs", QStringLiteral("超时时间（毫秒）"), Kind::Text, "15000"),
            field("stopIfFail", QStringLiteral("失败后停止"), Kind::Boolean, "true"),
            field("serverResponse", QStringLiteral("服务器响应"), Kind::Output),
            field("elapsedMs", QStringLiteral("耗时（毫秒）"), Kind::Output),
            field("isSuccess", QStringLiteral("是否成功"), Kind::Output)};
    }
    return {};
}

QString validateNetworkModule(const Step& step)
{
    const auto isExprOrVar = [](const QString& value) {
        return value.startsWith(QStringLiteral("$=")) || value.startsWith(QStringLiteral("$$"))
            || (value.startsWith(QLatin1Char('{')) && value.endsWith(QLatin1Char('}')));
    };

    for (const auto& f : networkModuleFields(step.type)) {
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

    if (step.type == StepType::HttpRequest) {
        if (step.parameters.value("useSse", "false") != "false") {
            if (step.parameters.value("resultType", "text") != "text")
                return QStringLiteral("SSE 流式响应需要选择文本结果类型。");
            if (!validSubprogramTarget(step.parameters.value("sseHandler")))
                return QStringLiteral("请选择带有 data 输入变量的 SSE 流式响应处理子程序。");
        }
        const auto retriesText = step.parameters.value("retries", "0");
        if (!isExprOrVar(retriesText)) {
            bool ok = false;
            const int r = retriesText.toInt(&ok);
            if (!ok || r < 0 || r > 5)
                return QStringLiteral("重试次数应为 0–5 的整数。");
        }
    }
    if (step.type == StepType::WebSocketClient) {
        const auto mode = step.parameters.value("operation", "sendAndReceive");
        if (mode == "broadcast" || mode == "broadcastFile" || mode == "broadcastBase64") {
            if (step.parameters.value("message").isEmpty())
                return mode == "broadcast" ? QStringLiteral("请填写消息内容。") : QStringLiteral("请填写文件的完整路径。");
            return {};
        }
        const bool byId = mode == "send" || mode == "status" || mode == "close";
        if ((mode == "connect" || byId) && step.parameters.value("connectionId").trimmed().isEmpty())
            return QStringLiteral("请填写连接 ID。");
        if (!byId && step.parameters.value("url").trimmed().isEmpty())
            return QStringLiteral("请填写 WebSocket 服务器地址。");
        const auto credentials = step.parameters.value("credentials");
        QString username, password;
        if (mode == "connect" && !isExprOrVar(credentials) &&
            !splitWebSocketCredentials(credentials, username, password))
            return QStringLiteral("账号密码请分两行填写，第一行账号，第二行密码。");
        const auto handler = step.parameters.value("messageHandler");
        if (mode == "connect" && !handler.isEmpty() && !validSubprogramTarget(handler))
            return QStringLiteral("消息处理子程序名称无效。");
    }
    if (step.type == StepType::SendEmail) {
        const auto portText = step.parameters.value("port", "587");
        if (!isExprOrVar(portText)) {
            bool ok = false;
            const int p = portText.toInt(&ok);
            if (!ok || p < 1 || p > 65535)
                return QStringLiteral("SMTP 端口应为 1–65535 的整数。");
        }
    }
    return {};
}

bool executeNetworkModule(const Step& step, ExecutionContext& context, QString& error,
                          const ModuleServices& services)
{
    error.clear();
    NetOp op(step, context, error);
    const auto validation = validateNetworkModule(step);
    if (!validation.isEmpty())
        return op.fail(validation);

    if (services.cancelled && services.cancelled())
        return op.fail(QStringLiteral("网络操作已取消。"));

    const bool stopIfFail = op.flag("stopIfFail");
    const bool showProgress = (step.type == StepType::HttpRequest || step.type == StepType::FileTransfer)
        && op.flag("showProgress");
    if (!op.ok)
        return false;

    // 1. HttpRequest
    if (step.type == StepType::HttpRequest) {
        const auto method = op.raw("method").toUpper();
        const auto rawUrl = op.text("url").trimmed();
        const auto queryText = op.text("queryParams");
        const auto headersText = op.text("headers");
        const auto cookiesText = op.text("cookies");
        const auto contentType = op.raw("contentType");
        const auto bodyText = op.text("body");
        const auto resultType = op.raw("resultType");
        const bool fileResult = resultType == "file";
        const auto encoding = op.raw("encoding");
        const auto proxyText = op.text("proxy");
        const bool ignoreSsl = op.flag("ignoreSslErrors");
        const bool followRedirects = op.flag("followRedirects");
        const bool stream = op.flag("useSse");
        const auto handler = op.raw("sseHandler");
        const auto timeoutText = op.text("timeoutMs").trimmed();
        const auto retriesText = op.text("retries").trimmed();
        if (!op.ok)
            return false;

        bool tOk = false, rOk = false;
        const int timeoutMs = timeoutText.toInt(&tOk);
        const int retries = retriesText.toInt(&rOk);
        if (stream && !services.sseLine)
            return op.failOrRecover(QStringLiteral("当前运行环境无法调用 SSE 子程序。"), stopIfFail);
        if (!tOk || timeoutMs < 100 || timeoutMs > 300000)
            return op.failOrRecover(QStringLiteral("超时时间应为 100–300000 毫秒。"), stopIfFail);
        if (!rOk || retries < 0 || retries > 5)
            return op.failOrRecover(QStringLiteral("重试次数应为 0–5 的整数。"), stopIfFail);

        QUrl url(rawUrl);
        if (!url.isValid() || (url.scheme().compare("http", Qt::CaseInsensitive) != 0
                               && url.scheme().compare("https", Qt::CaseInsensitive) != 0)) {
            return op.failOrRecover(QStringLiteral("HTTP URL 无效：%1").arg(rawUrl), stopIfFail);
        }
        const auto queryPairs = parseKeyValueLines(queryText);
        if (!queryPairs.isEmpty()) {
            QUrlQuery query(url);
            for (const auto& pair : queryPairs)
                query.addQueryItem(pair.first, pair.second);
            url.setQuery(query);
        }

        QNetworkAccessManager manager;
        QString proxyErr;
        if (!configureProxy(manager, proxyText, proxyErr))
            return op.failOrRecover(proxyErr, stopIfFail);

        QNetworkRequest request(url);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                             followRedirects ? QNetworkRequest::NoLessSafeRedirectPolicy : QNetworkRequest::ManualRedirectPolicy);
        bool hasContentTypeHeader = false;
        for (const auto& h : parseHeaderLines(headersText)) {
            if (h.first.compare("Content-Type", Qt::CaseInsensitive) == 0)
                hasContentTypeHeader = true;
            request.setRawHeader(h.first.toUtf8(), h.second.toUtf8());
        }
        if (stream && !request.hasRawHeader("Accept"))
            request.setRawHeader("Accept", "text/event-stream");
        const auto cookiePairs = parseKeyValueLines(cookiesText);
        if (!cookiePairs.isEmpty()) {
            QStringList parts;
            for (const auto& c : cookiePairs)
                parts.append(c.first + QLatin1Char('=') + c.second);
            request.setRawHeader("Cookie", parts.join(QStringLiteral("; ")).toUtf8());
        }
        if (!hasContentTypeHeader && contentType != "none") {
            if (contentType == "json") request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json; charset=utf-8");
            else if (contentType == "form") request.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
            else if (contentType == "text") request.setHeader(QNetworkRequest::ContentTypeHeader, "text/plain; charset=utf-8");
            else if (contentType == "xml") request.setHeader(QNetworkRequest::ContentTypeHeader, "application/xml; charset=utf-8");
        }

        const QByteArray payload = bodyText.toUtf8();
        QElapsedTimer totalTimer;
        totalTimer.start();

        int statusCode = 0;
        QByteArray rawResp;
        std::unique_ptr<QTemporaryFile> responseFile;
        QVariantMap respHeaders;
        QVariantList respCookies;
        QString finalUrl = url.toString();
        QString lastErr;
        bool networkOk = false;

        for (int attempt = 0; attempt <= retries; ++attempt) {
            if (services.cancelled && services.cancelled())
                return op.fail(QStringLiteral("HTTP 请求已取消。"));

            // Each attempt owns its file. Failed attempts are removed before the next request.
            if (fileResult) {
                responseFile = std::make_unique<QTemporaryFile>(
                    QDir::temp().filePath(QStringLiteral("ActionPanel-http-XXXXXX.tmp")));
                if (!responseFile->open())
                    return op.failOrRecover(QStringLiteral("无法创建 HTTP 临时文件：%1").arg(responseFile->errorString()),
                                            stopIfFail, {{"elapsedMs", totalTimer.elapsed()}});
            }
            QNetworkReply* reply = nullptr;
            if (method == "GET") reply = manager.get(request);
            else if (method == "POST") reply = manager.post(request, payload);
            else if (method == "PUT") reply = manager.put(request, payload);
            else if (method == "DELETE") reply = manager.deleteResource(request);
            else if (method == "HEAD") reply = manager.head(request);
            else reply = manager.sendCustomRequest(request, method.toUtf8(), payload);

            if (ignoreSsl) {
                QObject::connect(reply, &QNetworkReply::sslErrors, reply,
                                 [reply](const QList<QSslError>&) { reply->ignoreSslErrors(); });
            }
            const auto drainFile = [reply, file = responseFile.get()] {
                while (reply->isOpen() && reply->bytesAvailable() > 0) {
                    const auto chunk = reply->read(64 * 1024);
                    if (chunk.isEmpty() || file->write(chunk) != chunk.size()) {
                        reply->abort();
                        return false;
                    }
                }
                return true;
            };
            bool writeFailed = false;
            QMetaObject::Connection drainConnection;
            if (fileResult) {
                reply->setReadBufferSize(256 * 1024);
                drainConnection = QObject::connect(reply, &QNetworkReply::readyRead, responseFile.get(), [&] {
                    if (!writeFailed) writeFailed = !drainFile();
                });
            }
            bool timedOut = false, wasCancelled = false;
            bool delivered = false;
            bool draining = false;
            QString handlerError;
            SseLines lines;
            QElapsedTimer attemptTimer;
            attemptTimer.start();
            const auto cancelled = [&] {
                return timedOut || wasCancelled || attemptTimer.elapsed() >= timeoutMs
                    || (services.cancelled && services.cancelled());
            };
            const auto deliver = [&](const QString& line) {
                if (cancelled()) return false;
                delivered = true;
                if (services.sseLine(handler, line, cancelled, handlerError)) return !cancelled();
                if (handlerError.isEmpty()) handlerError = QStringLiteral("SSE 子程序执行失败。");
                return false;
            };
            const bool keepBody = !op.raw("bodyOut").isEmpty() || !op.raw("jsonResult").isEmpty();
            const auto drainStream = [&](bool final) {
                // A subprogram can itself run an event loop. The outer drain owns the byte order.
                if (draining || !handlerError.isEmpty()) return;
                draining = true;
                const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                const bool success = code >= 200 && code < 300;
                while (!cancelled() && reply->isOpen() && reply->bytesAvailable() > 0) {
                    const auto chunk = reply->read(64 * 1024);
                    if (chunk.isEmpty()) break;
                    if (keepBody) rawResp.append(chunk);
                    if (success && !lines.consume(chunk, false, deliver)) break;
                }
                if (final && success && !cancelled() && handlerError.isEmpty()
                    && reply->error() == QNetworkReply::NoError)
                    lines.consume({}, true, deliver);
                if (attemptTimer.elapsed() >= timeoutMs) timedOut = true;
                if ((timedOut || !handlerError.isEmpty()) && !reply->isFinished()) reply->abort();
                draining = false;
            };
            QObject streamScope;
            if (stream) {
                rawResp.clear();
                reply->setReadBufferSize(256 * 1024);
                QObject::connect(reply, &QNetworkReply::readyRead, &streamScope,
                                 [&] { drainStream(false); }, Qt::QueuedConnection);
            }
            waitReplyWithTimeoutAndCancel(reply, timeoutMs, services, timedOut, wasCancelled,
                                          showProgress, TransferKind::Http);

            statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (stream) {
                if (!timedOut && !wasCancelled) drainStream(true);
                wasCancelled = wasCancelled || (services.cancelled && services.cancelled());
            } else if (fileResult) {
                QObject::disconnect(drainConnection);
                if (!wasCancelled && !timedOut)
                    writeFailed = writeFailed || !drainFile() || !responseFile->flush();
                responseFile->close();
            } else {
                rawResp = reply->isOpen() ? reply->readAll() : QByteArray();
            }
            finalUrl = reply->url().toString();
            respHeaders.clear();
            for (const auto& pair : reply->rawHeaderPairs())
                respHeaders.insert(QString::fromLatin1(pair.first), QString::fromUtf8(pair.second));
            respCookies.clear();
            const auto cookieVar = reply->header(QNetworkRequest::SetCookieHeader);
            if (cookieVar.isValid()) {
                for (const auto& c : cookieVar.value<QList<QNetworkCookie>>())
                    respCookies.append(QString::fromUtf8(c.toRawForm()));
            }
            const auto netErr = reply->error();
            const auto errStr = reply->errorString();
            reply->deleteLater();

            if (wasCancelled)
                return op.fail(QStringLiteral("HTTP 请求已取消。"));
            if (!timedOut && !handlerError.isEmpty())
                return op.failOrRecover(QStringLiteral("SSE 子程序 %1：%2").arg(handler, handlerError), stopIfFail,
                                        {{"statusCode", statusCode}, {"elapsedMs", totalTimer.elapsed()},
                                         {"responseHeaders", respHeaders}, {"finalUrl", finalUrl}});
            if (writeFailed)
                return op.failOrRecover(QStringLiteral("写入 HTTP 临时文件失败：%1").arg(responseFile->errorString()),
                                        stopIfFail, {{"statusCode", statusCode}, {"elapsedMs", totalTimer.elapsed()}});
            if (timedOut) {
                lastErr = QStringLiteral("HTTP 请求超时（%1 ms）。").arg(timeoutMs);
                networkOk = false;
            } else if (netErr != QNetworkReply::NoError && statusCode < 400) {
                lastErr = errStr.isEmpty() ? QStringLiteral("HTTP 网络请求失败。") : errStr;
                networkOk = false;
            } else {
                networkOk = true;
                if (statusCode >= 500 && attempt < retries) {
                    lastErr = QStringLiteral("HTTP 服务器错误 %1。").arg(statusCode);
                    continue;
                }
                break;
            }
            // Never replay a line whose handler may already have performed an action.
            if (delivered) break;
        }

        const bool httpSuccess = networkOk && statusCode >= 200 && statusCode < 400;
        QMap<QString, QVariant> outs{
            {"statusCode", statusCode},
            {"responseHeaders", respHeaders},
            {"responseCookies", respCookies},
            {"finalUrl", finalUrl},
            {"elapsedMs", totalTimer.elapsed()},
            {"isSuccess", httpSuccess}};
        if (resultType == "text") {
            // Preserve the text and JSON outputs for legacy steps, including error responses.
            outs.insert("bodyOut", stream ? QString::fromUtf8(rawResp) : decodeNetworkBytes(rawResp, encoding));
            QVariant jsonValue;
            const auto jsonDoc = QJsonDocument::fromJson(rawResp);
            if (jsonDoc.isObject())
                jsonValue = jsonDoc.object().toVariantMap();
            else if (jsonDoc.isArray())
                jsonValue = jsonDoc.array().toVariantList();
            outs.insert("jsonResult", jsonValue);
        }
        if (!httpSuccess) {
            const QString msg = !networkOk
                ? lastErr
                : QStringLiteral("HTTP 请求返回错误状态码 %1。").arg(statusCode);
            return op.failOrRecover(msg, stopIfFail, outs);
        }
        if (resultType == "image") {
            const QImage image = QImage::fromData(rawResp);
            if (image.isNull())
                return op.failOrRecover(QStringLiteral("HTTP 响应无法解码为图片。"), stopIfFail, outs);
            outs.insert("imageOutput", QVariant::fromValue(image));
        } else if (fileResult) {
            outs.insert("bodyOut", QDir::toNativeSeparators(responseFile->fileName()));
        }
        if (services.cancelled && services.cancelled())
            return op.fail(QStringLiteral("HTTP 请求已取消。"));
        if (!op.commitOutputs(outs)) return false;
        if (fileResult && !op.raw("bodyOut").isEmpty()) {
            registerAutoCleanTempPath(responseFile->fileName());
            responseFile->setAutoRemove(false);
        }
        return true;
    }

    // 2. FileTransfer
    if (step.type == StepType::FileTransfer) {
        const auto method = op.raw("operation");
        const auto rawUrl = op.text("url").trimmed();
        const auto filePath = op.text("filePath").trimmed();
        const auto headersText = op.text("headers");
        const auto proxyText = op.text("proxy");
        const bool ignoreSsl = op.flag("ignoreSslErrors");
        const auto timeoutText = op.text("timeoutMs").trimmed();
        if (!op.ok)
            return false;

        bool tOk = false;
        const int timeoutMs = timeoutText.toInt(&tOk);
        if (!tOk || timeoutMs < 100 || timeoutMs > 600000)
            return op.failOrRecover(QStringLiteral("超时时间应为 100–600000 毫秒。"), stopIfFail);

        const QUrl url(rawUrl);
        if (!url.isValid() || (url.scheme().compare("http", Qt::CaseInsensitive) != 0
                               && url.scheme().compare("https", Qt::CaseInsensitive) != 0)) {
            return op.failOrRecover(QStringLiteral("URL 地址无效：%1").arg(rawUrl), stopIfFail);
        }

        QNetworkAccessManager manager;
        QString proxyErr;
        if (!configureProxy(manager, proxyText, proxyErr))
            return op.failOrRecover(proxyErr, stopIfFail);

        QElapsedTimer timer;
        timer.start();

        if (method == "download") {
            const auto overwrite = op.raw("overwrite");
            const auto expectedSha = op.text("expectedSha256").trimmed().toLower();
            if (!op.ok)
                return false;

            const QFileInfo dstInfo(filePath);
            if (dstInfo.exists()) {
                if (overwrite == "fail")
                    return op.failOrRecover(QStringLiteral("目标文件已存在：%1").arg(filePath), stopIfFail);
                if (overwrite == "skip") {
                    QFile existing(filePath);
                    QString hashHex;
                    if (existing.open(QIODevice::ReadOnly)) {
                        QCryptographicHash h(QCryptographicHash::Sha256);
                        h.addData(&existing);
                        hashHex = QString::fromLatin1(h.result().toHex());
                    }
                    return op.commitOutputs({
                        {"result", QDir::toNativeSeparators(dstInfo.absoluteFilePath())},
                        {"statusCode", 0},
                        {"bytesTransferred", dstInfo.size()},
                        {"sha256", hashHex},
                        {"elapsedMs", timer.elapsed()},
                        {"isSuccess", true}});
                }
            }
            if (!QDir().mkpath(dstInfo.absolutePath()))
                return op.failOrRecover(QStringLiteral("无法创建目标目录：%1").arg(dstInfo.absolutePath()), stopIfFail);

            const QString partPath = dstInfo.absoluteFilePath() + QStringLiteral(".part");
            qint64 resumeOffset = 0;
            if (overwrite == "resume" && QFileInfo::exists(partPath))
                resumeOffset = QFileInfo(partPath).size();

            QNetworkRequest request(url);
            request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
            for (const auto& h : parseHeaderLines(headersText))
                request.setRawHeader(h.first.toUtf8(), h.second.toUtf8());
            if (resumeOffset > 0)
                request.setRawHeader("Range", QStringLiteral("bytes=%1-").arg(resumeOffset).toLatin1());

            QFile partFile(partPath);
            if (!partFile.open(resumeOffset > 0 ? (QIODevice::WriteOnly | QIODevice::Append) : (QIODevice::WriteOnly | QIODevice::Truncate)))
                return op.failOrRecover(QStringLiteral("无法打开临时下载文件：%1").arg(partFile.errorString()), stopIfFail);

            QNetworkReply* reply = manager.get(request);
            if (ignoreSsl) {
                QObject::connect(reply, &QNetworkReply::sslErrors, reply,
                                 [reply](const QList<QSslError>&) { reply->ignoreSslErrors(); });
            }
            bool ioFailed = false;
            bool checkedResume = false;
            QString ioErr;
            const auto writeAvailable = [&] {
                if (ioFailed || !reply->isOpen()) return;
                const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                if (code < 200 || code >= 300) return; // Never append an error page to a resumable file.
                if (!checkedResume && resumeOffset > 0) {
                    checkedResume = true;
                    if (code == 206) {
                        const auto range = reply->rawHeader("Content-Range").trimmed().toLower();
                        if (!range.startsWith("bytes " + QByteArray::number(resumeOffset) + "-")) {
                            ioFailed = true;
                            ioErr = QStringLiteral("服务器返回的续传起点不匹配。");
                            return;
                        }
                    } else if (!partFile.resize(0) || !partFile.seek(0)) {
                        ioFailed = true;
                        ioErr = partFile.errorString();
                        return;
                    }
                }
                const auto chunk = reply->readAll();
                if (!chunk.isEmpty() && partFile.write(chunk) != chunk.size()) {
                    ioFailed = true;
                    ioErr = partFile.errorString();
                }
            };
            QObject::connect(reply, &QNetworkReply::readyRead, &partFile, [&] {
                writeAvailable();
                if (ioFailed) reply->abort();
            });
            bool timedOut = false, wasCancelled = false;
            waitReplyWithTimeoutAndCancel(reply, timeoutMs, services, timedOut, wasCancelled,
                                          showProgress, TransferKind::Download, resumeOffset);
            if (!wasCancelled && !timedOut) writeAvailable();
            if (!partFile.flush()) {
                ioFailed = true;
                ioErr = partFile.errorString();
            }
            partFile.close();

            const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const auto netErr = reply->error();
            const auto netErrStr = reply->errorString();
            reply->deleteLater();

            if (wasCancelled) {
                if (overwrite != "resume") QFile::remove(partPath);
                return op.fail(QStringLiteral("文件下载已取消。"));
            }
            if (timedOut || ioFailed || netErr != QNetworkReply::NoError || statusCode < 200 || statusCode >= 300) {
                if (overwrite != "resume") QFile::remove(partPath);
                const QString msg = timedOut ? QStringLiteral("文件下载超时。")
                    : ioFailed ? QStringLiteral("写入文件失败：%1").arg(ioErr)
                    : statusCode >= 300 ? QStringLiteral("下载失败，HTTP 状态码 %1。").arg(statusCode)
                    : netErrStr;
                return op.failOrRecover(msg, stopIfFail, {{"statusCode", statusCode}, {"elapsedMs", timer.elapsed()}});
            }

            // Compute SHA256
            QFile verifyFile(partPath);
            if (!verifyFile.open(QIODevice::ReadOnly))
                return op.failOrRecover(QStringLiteral("无法校验下载文件。"), stopIfFail);
            QCryptographicHash sha(QCryptographicHash::Sha256);
            sha.addData(&verifyFile);
            const qint64 totalBytes = verifyFile.size();
            verifyFile.close();
            const QString actualSha = QString::fromLatin1(sha.result().toHex());

            if (!expectedSha.isEmpty() && actualSha.compare(expectedSha, Qt::CaseInsensitive) != 0) {
                QFile::remove(partPath);
                return op.failOrRecover(QStringLiteral("文件 SHA256 校验不匹配（实际：%1）。").arg(actualSha),
                                        stopIfFail, {{"statusCode", statusCode}, {"sha256", actualSha}, {"elapsedMs", timer.elapsed()}});
            }
            if (services.cancelled && services.cancelled()) {
                if (overwrite != "resume") QFile::remove(partPath);
                return op.fail(QStringLiteral("文件下载已取消。"));
            }
            if (QFileInfo::exists(dstInfo.absoluteFilePath()) && !QFile::remove(dstInfo.absoluteFilePath()))
                return op.failOrRecover(QStringLiteral("无法替换已有目标文件。"), stopIfFail);
            if (!QFile::rename(partPath, dstInfo.absoluteFilePath()))
                return op.failOrRecover(QStringLiteral("无法提交下载文件到目标路径。"), stopIfFail);

            return op.commitOutputs({
                {"result", QDir::toNativeSeparators(dstInfo.absoluteFilePath())},
                {"statusCode", statusCode},
                {"bytesTransferred", totalBytes},
                {"sha256", actualSha},
                {"elapsedMs", timer.elapsed()},
                {"isSuccess", true}});
        }

        // Upload (uploadMultipart / uploadRaw)
        const QFileInfo srcInfo(filePath);
        if (!srcInfo.exists() || !srcInfo.isFile())
            return op.failOrRecover(QStringLiteral("待上传文件不存在：%1").arg(filePath), stopIfFail);

        QFile hashFile(filePath);
        if (!hashFile.open(QIODevice::ReadOnly))
            return op.failOrRecover(QStringLiteral("无法读取待上传文件：%1").arg(hashFile.errorString()), stopIfFail);
        const QByteArray fileBytes = hashFile.readAll();
        hashFile.close();
        const QString fileSha = QString::fromLatin1(QCryptographicHash::hash(fileBytes, QCryptographicHash::Sha256).toHex());

        const auto uploadMethod = op.raw("uploadMethod").toUpper();
        QNetworkRequest request(url);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        for (const auto& h : parseHeaderLines(headersText))
            request.setRawHeader(h.first.toUtf8(), h.second.toUtf8());

        QNetworkReply* reply = nullptr;
        QHttpMultiPart* multiPart = nullptr;
        if (method == "uploadMultipart") {
            const auto fieldName = op.text("fieldName").trimmed();
            const auto extraFields = op.text("extraFields");
            if (!op.ok)
                return false;
            multiPart = new QHttpMultiPart(QHttpMultiPart::FormDataType);
            for (const auto& kv : parseKeyValueLines(extraFields)) {
                QHttpPart textPart;
                textPart.setHeader(QNetworkRequest::ContentDispositionHeader,
                                   QStringLiteral("form-data; name=\"%1\"").arg(kv.first));
                textPart.setBody(kv.second.toUtf8());
                multiPart->append(textPart);
            }
            QHttpPart filePart;
            QMimeDatabase mimeDb;
            const auto mimeType = mimeDb.mimeTypeForFile(srcInfo).name();
            filePart.setHeader(QNetworkRequest::ContentTypeHeader, mimeType);
            filePart.setHeader(QNetworkRequest::ContentDispositionHeader,
                               QStringLiteral("form-data; name=\"%1\"; filename=\"%2\"")
                                   .arg(fieldName.isEmpty() ? QStringLiteral("file") : fieldName, srcInfo.fileName()));
            filePart.setBody(fileBytes);
            multiPart->append(filePart);
            reply = (uploadMethod == "PUT") ? manager.put(request, multiPart) : manager.post(request, multiPart);
            multiPart->setParent(reply);
        } else {
            if (!request.hasRawHeader("Content-Type"))
                request.setHeader(QNetworkRequest::ContentTypeHeader, "application/octet-stream");
            reply = (uploadMethod == "PUT") ? manager.put(request, fileBytes) : manager.post(request, fileBytes);
        }

        if (ignoreSsl) {
            QObject::connect(reply, &QNetworkReply::sslErrors, reply,
                             [reply](const QList<QSslError>&) { reply->ignoreSslErrors(); });
        }
        bool timedOut = false, wasCancelled = false;
        waitReplyWithTimeoutAndCancel(reply, timeoutMs, services, timedOut, wasCancelled,
                                      showProgress, TransferKind::Upload);

        const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QString respBody = reply->isOpen() ? QString::fromUtf8(reply->readAll()) : QString();
        const auto netErr = reply->error();
        const auto errStr = reply->errorString();
        reply->deleteLater();

        if (wasCancelled)
            return op.fail(QStringLiteral("文件上传已取消。"));
        const bool okUpload = !timedOut && (netErr == QNetworkReply::NoError || (statusCode >= 200 && statusCode < 400)) && statusCode >= 200 && statusCode < 400;
        QMap<QString, QVariant> outs{
            {"result", respBody},
            {"statusCode", statusCode},
            {"bytesTransferred", static_cast<qint64>(fileBytes.size())},
            {"sha256", fileSha},
            {"elapsedMs", timer.elapsed()},
            {"isSuccess", okUpload}};
        if (!okUpload) {
            const QString msg = timedOut ? QStringLiteral("文件上传超时。")
                : statusCode >= 400 ? QStringLiteral("文件上传失败，HTTP 状态码 %1。").arg(statusCode)
                : errStr;
            return op.failOrRecover(msg, stopIfFail, outs);
        }
        return op.commitOutputs(outs);
    }

    // 3. WebSocketClient
    if (step.type == StepType::WebSocketClient) {
        const auto method = op.raw("operation");
        if (method == "broadcast" || method == "broadcastFile" || method == "broadcastBase64") {
            auto* service = services.webSocketService;
            if (!service || service->thread() != QThread::currentThread())
                return op.failOrRecover(QStringLiteral("WebSocket 服务不可用。"), stopIfFail);
            if (services.cancelled && services.cancelled()) return op.fail(QStringLiteral("WebSocket 操作已取消。"));
            const auto content = op.text("message");
            if (!op.ok) return false;
            using Format = WebSocketService::Format;
            const auto format = method == "broadcast" ? Format::Text
                : method == "broadcastFile" ? Format::BinaryFile : Format::Base64File;
            QString failure;
            if (!service->broadcast(format, content, failure)) return op.failOrRecover(failure,stopIfFail);
            return op.commitOutputs({{"isSuccess",true}});
        }
        if (method == "connect" || method == "send" || method == "status" || method == "close") {
            auto* pool = services.webSockets;
            if (!pool || pool->thread() != QThread::currentThread())
                return op.failOrRecover(QStringLiteral("WebSocket 长连接需要在动作主线程中运行。"), stopIfFail);
            const auto id = op.text("connectionId").trimmed();
            if (!op.ok) return false;
            if (id.isEmpty()) return op.failOrRecover(QStringLiteral("连接 ID 不能为空。"), stopIfFail);
            QElapsedTimer elapsed;
            elapsed.start();
            QString failure;
            bool success = true;
            if (method == "connect") {
                WebSocketPool::Options options;
                const QUrl url(op.text("url").trimmed());
                const auto headers = parseHeaderLines(op.text("headers"));
                const auto cookies = parseHeaderLines(op.text("cookies"));
                options.origin = op.text("origin").trimmed();
                options.handler = op.raw("messageHandler");
                options.notifyClosed = op.flag("notifyClosed");
                const auto credentials = op.text("credentials");
                options.initialMessage = op.text("message");
                options.ignoreSslErrors = op.flag("ignoreSslErrors");
                options.timeoutMs = op.text("timeoutMs").toInt();
                if (!op.ok) return false;
                if (!url.isValid() || (url.scheme() != "ws" && url.scheme() != "wss") || url.host().isEmpty())
                    return op.failOrRecover(QStringLiteral("WebSocket 服务器地址无效。"), stopIfFail);
                if (options.timeoutMs < 100 || options.timeoutMs > 120000)
                    return op.failOrRecover(QStringLiteral("连接超时时间应为 100–120000 毫秒。"), stopIfFail);
                if (!splitWebSocketCredentials(credentials, options.username, options.password))
                    return op.failOrRecover(QStringLiteral("账号密码请分两行填写，第一行账号，第二行密码。"), stopIfFail);
                options.request.setUrl(url);
                for (const auto& header : headers)
                    options.request.setRawHeader(header.first.toUtf8(), header.second.toUtf8());
                if (!options.username.isEmpty() && (options.request.hasRawHeader("Authorization") ||
                    !url.userInfo().isEmpty()))
                    return op.failOrRecover(QStringLiteral("账号密码与 URL 用户信息或 Authorization 请求头不能同时填写。"), stopIfFail);
                QStringList pairs;
                for (const auto& cookie : cookies) pairs.append(cookie.first + "=" + cookie.second);
                if (!pairs.isEmpty()) options.request.setRawHeader("Cookie", pairs.join("; ").toUtf8());
                success = pool->open(id, options, services, failure);
            } else if (method == "send") {
                const auto text = op.text("message");
                if (!op.ok) return false;
                success = pool->send(id, text, failure);
            } else if (method == "close") {
                pool->close(id);
            }
            if (services.cancelled && services.cancelled()) return op.fail(QStringLiteral("WebSocket 操作已取消。"));
            const QMap<QString,QVariant> outputs{{"connected",pool->connected(id)},
                                                 {"elapsedMs",elapsed.elapsed()},{"isSuccess",success}};
            if (!success) return op.failOrRecover(failure, stopIfFail, outputs);
            if (op.commitOutputs(outputs)) return true;
            if (method == "connect") pool->close(id);
            return false;
        }
        const auto rawUrl = op.text("url").trimmed();
        const auto headersText = op.text("headers");
        const auto message = op.text("message");
        const auto maxMsgText = op.text("maxMessages").trimmed();
        const bool ignoreSsl = op.flag("ignoreSslErrors");
        const auto maxRetriesText = op.text("maxRetries").trimmed();
        const auto retryDelayText = op.text("retryDelayMs").trimmed();
        const auto timeoutText = op.text("timeoutMs").trimmed();
        if (!op.ok)
            return false;

        bool tOk = false, mOk = false, rOk = false, dOk = false;
        const int timeoutMs = timeoutText.toInt(&tOk);
        const int maxMessages = maxMsgText.toInt(&mOk);
        const int maxRetries = maxRetriesText.toInt(&rOk);
        const int retryDelayMs = retryDelayText.toInt(&dOk);
        if (!tOk || timeoutMs < 100 || timeoutMs > 120000)
            return op.failOrRecover(QStringLiteral("超时时间应为 100–120000 毫秒。"), stopIfFail);
        if (!mOk || maxMessages < 1 || maxMessages > 100)
            return op.failOrRecover(QStringLiteral("最多接收条数应为 1–100。"), stopIfFail);
        if (!rOk || maxRetries < 0 || maxRetries > 5)
            return op.failOrRecover(QStringLiteral("重试次数应为 0–5。"), stopIfFail);
        if (!dOk || retryDelayMs < 10 || retryDelayMs > 30000)
            return op.failOrRecover(QStringLiteral("重试间隔应为 10–30000 毫秒。"), stopIfFail);

        const QUrl url(rawUrl);
        const auto scheme = url.scheme().toLower();
        if (!url.isValid() || (scheme != "ws" && scheme != "wss") || url.host().isEmpty())
            return op.failOrRecover(QStringLiteral("WebSocket URL 无效：%1").arg(rawUrl), stopIfFail);

        const bool useTls = scheme == "wss";
        const quint16 port = static_cast<quint16>(url.port(useTls ? 443 : 80));
        QElapsedTimer timer;
        timer.start();

        QSslSocket socket;
        QString sockErr;
        bool wasCancelled = false;
        bool connected = false;
        for (int attempt = 0; attempt <= maxRetries; ++attempt) {
            const qint64 remainingBudget = timeoutMs - timer.elapsed();
            if (remainingBudget <= 0) {
                if (sockErr.isEmpty())
                    sockErr = QStringLiteral("连接超时。");
                break;
            }
            socket.abort();
            const int rem = static_cast<int>(remainingBudget);
            if (connectSocketWithTls(socket, url.host(), port, useTls, ignoreSsl, rem,
                                     services.cancelled, sockErr, wasCancelled)) {
                connected = true;
                break;
            }
            if (wasCancelled)
                return op.fail(sockErr);
            if (attempt < maxRetries) {
                const qint64 sleepBudget = std::min<qint64>(retryDelayMs, std::max<qint64>(0, timeoutMs - timer.elapsed()));
                if (sleepBudget <= 0)
                    break;
                QElapsedTimer delayTimer;
                delayTimer.start();
                while (delayTimer.elapsed() < sleepBudget) {
                    if (services.cancelled && services.cancelled())
                        return op.fail(QStringLiteral("WebSocket 连接已取消。"));
                    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                    QThread::msleep(10);
                }
            }
        }
        if (!connected)
            return op.failOrRecover(sockErr, stopIfFail, {{"elapsedMs", timer.elapsed()}});

        // RFC 6455 handshake
        QByteArray nonce(16, Qt::Uninitialized);
        for (int i = 0; i < 16; ++i)
            nonce[i] = static_cast<char>(QRandomGenerator::global()->generate() & 0xFF);
        const QByteArray wsKey = nonce.toBase64();
        const QByteArray expectedAccept = QCryptographicHash::hash(
            wsKey + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", QCryptographicHash::Sha1).toBase64();

        QString resource = url.path();
        if (resource.isEmpty()) resource = QStringLiteral("/");
        if (url.hasQuery()) resource += QLatin1Char('?') + url.query(QUrl::FullyEncoded);
        const QString hostHeader = (url.port() > 0) ? QStringLiteral("%1:%2").arg(url.host()).arg(port) : url.host();

        QByteArray handshake;
        handshake += "GET " + resource.toUtf8() + " HTTP/1.1\r\n";
        handshake += "Host: " + hostHeader.toUtf8() + "\r\n";
        handshake += "Upgrade: websocket\r\n";
        handshake += "Connection: Upgrade\r\n";
        handshake += "Sec-WebSocket-Key: " + wsKey + "\r\n";
        handshake += "Sec-WebSocket-Version: 13\r\n";
        for (const auto& h : parseHeaderLines(headersText))
            handshake += h.first.toUtf8() + ": " + h.second.toUtf8() + "\r\n";
        handshake += "\r\n";

        if (!writeAllSocket(socket, handshake, timeoutMs, services.cancelled, sockErr, wasCancelled)) {
            if (wasCancelled) return op.fail(sockErr);
            return op.failOrRecover(sockErr, stopIfFail, {{"elapsedMs", timer.elapsed()}});
        }

        QByteArray readBuf;
        if (!waitSocketCondition(socket, timeoutMs, services.cancelled, [&] {
                if (socket.bytesAvailable() > 0)
                    readBuf.append(socket.readAll());
                return readBuf.contains("\r\n\r\n");
            }, sockErr, wasCancelled)) {
            if (wasCancelled) return op.fail(sockErr);
            return op.failOrRecover(sockErr, stopIfFail, {{"elapsedMs", timer.elapsed()}});
        }

        const qsizetype headerEnd = readBuf.indexOf("\r\n\r\n");
        const QByteArray headerBlock = readBuf.left(headerEnd);
        readBuf.remove(0, headerEnd + 4);
        const QString headerStr = QString::fromLatin1(headerBlock);
        const auto headerLines = headerStr.split(QStringLiteral("\r\n"));
        if (headerLines.isEmpty() || !headerLines.first().contains(QStringLiteral(" 101"))) {
            return op.failOrRecover(QStringLiteral("WebSocket 握手失败：%1").arg(headerLines.value(0)),
                                    stopIfFail, {{"elapsedMs", timer.elapsed()}});
        }
        bool acceptOk = false;
        for (int i = 1; i < headerLines.size(); ++i) {
            const auto colon = headerLines[i].indexOf(QLatin1Char(':'));
            if (colon > 0 && headerLines[i].left(colon).trimmed().compare("Sec-WebSocket-Accept", Qt::CaseInsensitive) == 0) {
                acceptOk = headerLines[i].mid(colon + 1).trimmed().toLatin1() == expectedAccept;
                break;
            }
        }
        if (!acceptOk) {
            return op.failOrRecover(QStringLiteral("WebSocket 握手校验 Sec-WebSocket-Accept 失败。"),
                                    stopIfFail, {{"elapsedMs", timer.elapsed()}});
        }

        if (method == "sendAndReceive" || method == "sendOnly") {
            const auto frame = buildWsClientFrame(0x1, message.toUtf8());
            if (!writeAllSocket(socket, frame, timeoutMs, services.cancelled, sockErr, wasCancelled)) {
                if (wasCancelled) return op.fail(sockErr);
                return op.failOrRecover(sockErr, stopIfFail, {{"elapsedMs", timer.elapsed()}});
            }
        }

        QVariantList received;
        QStringList receivedTexts;
        int closeCode = 1000;
        if (method == "sendAndReceive" || method == "receiveOnly") {
            QByteArray fragmented;
            bool peerClosed = false;
            while (received.size() < maxMessages && !peerClosed) {
                WsParsedFrame frame;
                QString frameErr;
                bool hasFrame = false;
                const int remaining = static_cast<int>(std::max<qint64>(1, timeoutMs - timer.elapsed()));
                if (!waitSocketCondition(socket, remaining, services.cancelled, [&] {
                        if (socket.bytesAvailable() > 0)
                            readBuf.append(socket.readAll());
                        hasFrame = tryConsumeWsFrame(readBuf, frame, frameErr);
                        return hasFrame || !frameErr.isEmpty();
                    }, sockErr, wasCancelled)) {
                    if (wasCancelled) return op.fail(sockErr);
                    if (!received.isEmpty())
                        break;
                    return op.failOrRecover(sockErr, stopIfFail, {{"elapsedMs", timer.elapsed()}});
                }
                if (!frameErr.isEmpty())
                    return op.failOrRecover(frameErr, stopIfFail, {{"elapsedMs", timer.elapsed()}});

                if (frame.opcode == 0x8) { // Close
                    peerClosed = true;
                    if (frame.payload.size() >= 2) {
                        quint16 rawCode = 0;
                        memcpy(&rawCode, frame.payload.constData(), 2);
                        closeCode = qFromBigEndian(rawCode);
                    }
                    break;
                }
                if (frame.opcode == 0x9) { // Ping -> Pong
                    const auto pong = buildWsClientFrame(0xA, frame.payload);
                    writeAllSocket(socket, pong, 2000, services.cancelled, sockErr, wasCancelled);
                    continue;
                }
                if (frame.opcode == 0xA) // Pong
                    continue;

                if (frame.opcode == 0x1 || frame.opcode == 0x2 || frame.opcode == 0x0) {
                    fragmented.append(frame.payload);
                    if (frame.fin) {
                        const QString msgText = QString::fromUtf8(fragmented);
                        received.append(msgText);
                        receivedTexts.append(msgText);
                        fragmented.clear();
                    }
                }
            }
        }

        // Send graceful Close frame (1000)
        QByteArray closePayload(2, Qt::Uninitialized);
        quint16 normalClose = qToBigEndian(static_cast<quint16>(1000));
        memcpy(closePayload.data(), &normalClose, 2);
        writeAllSocket(socket, buildWsClientFrame(0x8, closePayload), 1000, nullptr, sockErr, wasCancelled);
        socket.disconnectFromHost();

        return op.commitOutputs({
            {"result", receivedTexts.size() == 1 ? receivedTexts.first() : receivedTexts.join(QStringLiteral("\n"))},
            {"messages", received},
            {"closeCode", closeCode},
            {"elapsedMs", timer.elapsed()},
            {"isSuccess", true}});
    }

    // 4. SendEmail (SMTP)
    if (step.type == StepType::SendEmail) {
        const auto host = op.text("host").trimmed();
        const auto portText = op.text("port").trimmed();
        const auto security = op.raw("security");
        const auto username = op.text("username").trimmed();
        const auto password = op.text("password");
        const auto from = op.text("from").trimmed();
        const auto toList = splitAddressList(op.text("to"));
        const auto ccList = splitAddressList(op.text("cc"));
        const auto bccList = splitAddressList(op.text("bcc"));
        const auto subject = op.text("subject");
        const bool isHtml = op.flag("isHtml");
        const auto body = op.text("body");
        const auto attachmentsText = op.text("attachments");
        const bool ignoreSsl = op.flag("ignoreSslErrors");
        const auto timeoutText = op.text("timeoutMs").trimmed();
        if (!op.ok)
            return false;

        bool pOk = false, tOk = false;
        const int port = portText.toInt(&pOk);
        const int timeoutMs = timeoutText.toInt(&tOk);
        if (!pOk || port < 1 || port > 65535)
            return op.failOrRecover(QStringLiteral("SMTP 端口无效。"), stopIfFail);
        if (!tOk || timeoutMs < 100 || timeoutMs > 120000)
            return op.failOrRecover(QStringLiteral("超时时间应为 100–120000 毫秒。"), stopIfFail);
        if (toList.isEmpty())
            return op.failOrRecover(QStringLiteral("请填写至少一个收件人邮箱。"), stopIfFail);

        QStringList attachmentPaths;
        for (const auto& line : attachmentsText.split(QRegularExpression(QStringLiteral("\\r?\\n")), Qt::SkipEmptyParts)) {
            const auto p = line.trimmed();
            if (!p.isEmpty()) {
                if (!QFileInfo::exists(p) || !QFileInfo(p).isFile())
                    return op.failOrRecover(QStringLiteral("附件文件不存在：%1").arg(p), stopIfFail);
                attachmentPaths.append(p);
            }
        }

        QElapsedTimer timer;
        timer.start();
        QSslSocket socket;
        QByteArray readBuf;
        QString sockErr;
        bool wasCancelled = false;

        if (!connectSocketWithTls(socket, host, static_cast<quint16>(port), security == "ssl",
                                  ignoreSsl, timeoutMs, services.cancelled, sockErr, wasCancelled)) {
            if (wasCancelled) return op.fail(sockErr);
            return op.failOrRecover(sockErr, stopIfFail, {{"elapsedMs", timer.elapsed()}});
        }

        int code = 0;
        QString replyText;
        const auto sendCmd = [&](const QByteArray& cmd, int expectedPrefix) -> bool {
            if (!cmd.isEmpty() && !writeAllSocket(socket, cmd + "\r\n", timeoutMs, services.cancelled, sockErr, wasCancelled))
                return false;
            if (!readSmtpReply(socket, readBuf, timeoutMs, services.cancelled, code, replyText, sockErr, wasCancelled))
                return false;
            if (code / 100 != expectedPrefix) {
                sockErr = QStringLiteral("SMTP 错误 (%1): %2").arg(code).arg(replyText);
                return false;
            }
            return true;
        };

        // Greeting 220
        if (!sendCmd({}, 2)) {
            if (wasCancelled) return op.fail(sockErr);
            return op.failOrRecover(sockErr, stopIfFail, {{"serverResponse", replyText}, {"elapsedMs", timer.elapsed()}});
        }
        // EHLO
        if (!sendCmd("EHLO actionpanel.local", 2)) {
            if (wasCancelled) return op.fail(sockErr);
            return op.failOrRecover(sockErr, stopIfFail, {{"serverResponse", replyText}, {"elapsedMs", timer.elapsed()}});
        }

        if (security == "starttls") {
            if (!sendCmd("STARTTLS", 2)) {
                if (wasCancelled) return op.fail(sockErr);
                return op.failOrRecover(sockErr, stopIfFail, {{"serverResponse", replyText}, {"elapsedMs", timer.elapsed()}});
            }
            if (ignoreSsl) {
                QObject::disconnect(&socket, &QSslSocket::sslErrors, nullptr, nullptr);
                QObject::connect(&socket, &QSslSocket::sslErrors, &socket,
                                 [&socket](const QList<QSslError>&) { socket.ignoreSslErrors(); });
            }
            socket.startClientEncryption();
            while (!socket.isEncrypted()) {
                if (services.cancelled && services.cancelled()) {
                    socket.abort();
                    return op.fail(QStringLiteral("邮件发送已取消。"));
                }
                if (socket.state() == QAbstractSocket::UnconnectedState) {
                    return op.failOrRecover(QStringLiteral("STARTTLS 加密握手失败：%1").arg(socket.errorString()),
                                            stopIfFail, {{"elapsedMs", timer.elapsed()}});
                }
                const qint64 rem = timeoutMs - timer.elapsed();
                if (rem <= 0) {
                    socket.abort();
                    return op.failOrRecover(QStringLiteral("STARTTLS 加密握手超时。"),
                                            stopIfFail, {{"elapsedMs", timer.elapsed()}});
                }
                socket.waitForEncrypted(static_cast<int>(std::min<qint64>(40, rem)));
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            }
            if (!sendCmd("EHLO actionpanel.local", 2)) {
                if (wasCancelled) return op.fail(sockErr);
                return op.failOrRecover(sockErr, stopIfFail, {{"serverResponse", replyText}, {"elapsedMs", timer.elapsed()}});
            }
        }

        if (!username.isEmpty()) {
            QByteArray plainToken;
            plainToken.append('\0');
            plainToken.append(username.toUtf8());
            plainToken.append('\0');
            plainToken.append(password.toUtf8());
            if (!sendCmd("AUTH PLAIN " + plainToken.toBase64(), 2)) {
                if (wasCancelled) return op.fail(sockErr);
                // Fallback to AUTH LOGIN
                if (!sendCmd("AUTH LOGIN", 3)
                    || !sendCmd(username.toUtf8().toBase64(), 3)
                    || !sendCmd(password.toUtf8().toBase64(), 2)) {
                    if (wasCancelled) return op.fail(sockErr);
                    return op.failOrRecover(sockErr, stopIfFail, {{"serverResponse", replyText}, {"elapsedMs", timer.elapsed()}});
                }
            }
        }

        if (!sendCmd("MAIL FROM:<" + extractBareEmail(from).toUtf8() + ">", 2)) {
            if (wasCancelled) return op.fail(sockErr);
            return op.failOrRecover(sockErr, stopIfFail, {{"serverResponse", replyText}, {"elapsedMs", timer.elapsed()}});
        }
        QStringList allRcpts = toList + ccList + bccList;
        for (const auto& rcpt : allRcpts) {
            if (!sendCmd("RCPT TO:<" + extractBareEmail(rcpt).toUtf8() + ">", 2)) {
                if (wasCancelled) return op.fail(sockErr);
                return op.failOrRecover(sockErr, stopIfFail, {{"serverResponse", replyText}, {"elapsedMs", timer.elapsed()}});
            }
        }
        if (!sendCmd("DATA", 3)) {
            if (wasCancelled) return op.fail(sockErr);
            return op.failOrRecover(sockErr, stopIfFail, {{"serverResponse", replyText}, {"elapsedMs", timer.elapsed()}});
        }

        // Build RFC 5322 + MIME message
        QByteArray mime;
        mime += "From: " + from.toUtf8() + "\r\n";
        mime += "To: " + toList.join(QStringLiteral(", ")).toUtf8() + "\r\n";
        if (!ccList.isEmpty())
            mime += "Cc: " + ccList.join(QStringLiteral(", ")).toUtf8() + "\r\n";
        mime += "Subject: " + encodeRfc2047Utf8(subject).toUtf8() + "\r\n";
        mime += "MIME-Version: 1.0\r\n";

        const QByteArray bodyContentType = isHtml ? "text/html; charset=UTF-8" : "text/plain; charset=UTF-8";
        if (attachmentPaths.isEmpty()) {
            mime += "Content-Type: " + bodyContentType + "\r\n";
            mime += "Content-Transfer-Encoding: base64\r\n\r\n";
            mime += body.toUtf8().toBase64() + "\r\n";
        } else {
            const QByteArray boundary = "----ActionPanelMimeBoundary" + QByteArray::number(QRandomGenerator::global()->generate64(), 16);
            mime += "Content-Type: multipart/mixed; boundary=\"" + boundary + "\"\r\n\r\n";
            mime += "--" + boundary + "\r\n";
            mime += "Content-Type: " + bodyContentType + "\r\n";
            mime += "Content-Transfer-Encoding: base64\r\n\r\n";
            mime += body.toUtf8().toBase64() + "\r\n";
            QMimeDatabase mimeDb;
            for (const auto& path : attachmentPaths) {
                QFile att(path);
                if (!att.open(QIODevice::ReadOnly))
                    return op.failOrRecover(QStringLiteral("无法读取附件：%1").arg(path), stopIfFail);
                const QFileInfo attInfo(path);
                const auto attMime = mimeDb.mimeTypeForFile(attInfo).name();
                mime += "--" + boundary + "\r\n";
                mime += "Content-Type: " + attMime.toUtf8() + "; name=\"" + encodeRfc2047Utf8(attInfo.fileName()).toUtf8() + "\"\r\n";
                mime += "Content-Disposition: attachment; filename=\"" + encodeRfc2047Utf8(attInfo.fileName()).toUtf8() + "\"\r\n";
                mime += "Content-Transfer-Encoding: base64\r\n\r\n";
                mime += att.readAll().toBase64() + "\r\n";
            }
            mime += "--" + boundary + "--\r\n";
        }

        // SMTP dot-stuffing
        mime.replace("\r\n.", "\r\n..");
        if (mime.startsWith('.'))
            mime.prepend('.');
        mime += "\r\n.\r\n";

        if (!writeAllSocket(socket, mime, timeoutMs, services.cancelled, sockErr, wasCancelled)
            || !readSmtpReply(socket, readBuf, timeoutMs, services.cancelled, code, replyText, sockErr, wasCancelled)) {
            if (wasCancelled) return op.fail(sockErr);
            return op.failOrRecover(sockErr, stopIfFail, {{"serverResponse", replyText}, {"elapsedMs", timer.elapsed()}});
        }
        if (code / 100 != 2)
            return op.failOrRecover(QStringLiteral("SMTP 发送正文失败 (%1): %2").arg(code).arg(replyText),
                                    stopIfFail, {{"serverResponse", replyText}, {"elapsedMs", timer.elapsed()}});

        const QString finalResp = replyText;
        writeAllSocket(socket, "QUIT\r\n", 2000, nullptr, sockErr, wasCancelled);
        socket.disconnectFromHost();

        return op.commitOutputs({
            {"serverResponse", finalResp},
            {"elapsedMs", timer.elapsed()},
            {"isSuccess", true}});
    }

    return op.fail(QStringLiteral("未知网络模块类型。"));
}

} // namespace ap
