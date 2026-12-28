#include "websocketservice.h"
#include "websocketidentity.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <QWebSocket>
#include <QWebSocketServer>

namespace ap {
namespace {
constexpr qint64 maxPayload = 32 * 1024 * 1024;
constexpr qint64 queueLimit = 64 * 1024 * 1024;
constexpr int maxClients = 32;

QString jsonText(const QJsonObject& object)
{
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

constexpr quint64 controlLimit = 8192;
constexpr quint64 uploadLimit = 200000000;
constexpr int maxUploads = 2;

bool validUploadName(const QString& name)
{
    // Only a single Windows file name is accepted, including when a client uses Unix separators.
    static const QRegularExpression invalid(QStringLiteral(R"([<>:"/\\|?*\x00-\x1f\x7f\x{202a}-\x{202e}\x{2066}-\x{2069}])"));
    static const QRegularExpression device(QStringLiteral(R"(^(CON|PRN|AUX|NUL|CONIN\$|CONOUT\$|COM[0-9¹²³]|LPT[0-9¹²³])$)"),
                                           QRegularExpression::CaseInsensitiveOption);
    return !name.isEmpty() && name.size() <= 220 && name == name.trimmed() && !name.endsWith('.') &&
           !invalid.match(name).hasMatch() && !device.match(name.section('.',0,0).trimmed()).hasMatch();
}

QString saveUpload(const QString& folder, const QString& name, const QByteArray& data)
{
    QDir directory(folder);
    if (!directory.mkpath(".")) return {};
    QTemporaryFile temp(directory.filePath(".actionpanel-XXXXXX.part"));
    if (!temp.open() || temp.write(data) != data.size() || !temp.flush()) return {};
    temp.close();
    const auto stamp = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmsszzz_");
    for (int n = 0; n < 100; ++n) {
        const auto suffix = n ? QString::number(n) + "_" : QString();
        const auto path = directory.absoluteFilePath(stamp + suffix + name);
        // QTemporaryFile::rename never replaces an existing destination.
        if (temp.rename(path)) {
            temp.setAutoRemove(false);
            return QDir::toNativeSeparators(path);
        }
        if (!QFileInfo::exists(path)) break;
    }
    return {};
}

// The text envelope and the next binary message belong to exactly one authenticated peer.
class UploadReceiver final : public QObject {
public:
    UploadReceiver(QWebSocket* peer, WebSocketService* service, QSet<QWebSocket*>& uploads,
                   const QString& folder)
        : QObject(peer), peer_(peer), service_(service), uploads_(uploads), folder_(folder)
    {
        timer_.setSingleShot(true);
        connect(&timer_,&QTimer::timeout,this,[this] {
            cancel(QStringLiteral("等待文件内容超时。"));
        });
        connect(peer,&QWebSocket::textMessageReceived,this,&UploadReceiver::request);
        connect(peer,&QWebSocket::binaryMessageReceived,this,&UploadReceiver::receive);
        connect(peer,&QWebSocket::disconnected,this,[this] { timer_.stop(); uploads_.remove(peer_); });
    }
private:
    void reply(qint64 serial, const QString& message, const QString& path = {})
    {
        const auto text = jsonText({{"MessageType",4},{"ReplyTo",serial},{"IsSuccess",!path.isEmpty()},
                                    {"Data",path},{"Message",message}});
        if (peer_->bytesToWrite() > queueLimit || peer_->sendTextMessage(text) <= 0) peer_->abort();
    }
    void cancel(const QString& message)
    {
        timer_.stop();
        uploads_.remove(peer_);
        reply(serial_,message);
        peer_->close(QWebSocketProtocol::CloseCodePolicyViolated);
    }
    void request(const QString& text)
    {
        if (peer_->state() != QAbstractSocket::ConnectedState) return;
        if (timer_.isActive()) {
            cancel(QStringLiteral("文件名之后应紧接二进制内容。"));
            return;
        }
        const auto object = QJsonDocument::fromJson(text.toUtf8()).object();
        const auto get = [&](const QString& key, const QString& alternate) {
            return object.contains(key) ? object.value(key) : object.value(alternate);
        };
        if (get("messageType","MessageType").toInt() != 2 ||
            get("operation","Operation").toString() != "sendfile") return;
        const auto serial = get("serial","Serial").toInteger();
        const auto name = get("data","Data").toString();
        if (folder_.isEmpty()) return reply(serial,QStringLiteral("未启用文件接收。"));
        if (!validUploadName(name)) return reply(serial,QStringLiteral("文件名无效。"));
        if (uploads_.size() >= maxUploads) return reply(serial,QStringLiteral("正在接收其他文件，请稍后重试。"));
        if (object.contains("extData") || object.contains("ExtData"))
            return reply(serial,QStringLiteral("请使用二进制消息上传文件。"));
        serial_ = serial;
        name_ = name;
        uploads_.insert(peer_);
        peer_->setMaxAllowedIncomingFrameSize(uploadLimit);
        peer_->setMaxAllowedIncomingMessageSize(uploadLimit);
        timer_.start(60000);
    }
    void receive(const QByteArray& data)
    {
        if (peer_->state() != QAbstractSocket::ConnectedState || !timer_.isActive()) return;
        timer_.stop();
        uploads_.remove(peer_);
        peer_->setMaxAllowedIncomingFrameSize(controlLimit);
        peer_->setMaxAllowedIncomingMessageSize(controlLimit);
        const auto path = saveUpload(folder_,name_,data);
        if (path.isEmpty()) return reply(serial_,QStringLiteral("保存失败，请检查接收目录和可用空间。"));
        reply(serial_,QStringLiteral("ok"),path);
        emit service_->fileReceived(path);
    }
    QWebSocket* peer_;
    WebSocketService* service_;
    QSet<QWebSocket*>& uploads_;
    QString folder_, name_;
    qint64 serial_ = 0;
    QTimer timer_;
};
}

WebSocketService::WebSocketService() = default;
WebSocketService::~WebSocketService() { stop(); }

quint16 WebSocketService::port() const
{
    return server_ ? server_->serverPort() : 0;
}

QByteArray WebSocketService::publicCertificate() const
{
    return secure() ? server_->sslConfiguration().localCertificate().toPem() : QByteArray();
}

QString WebSocketService::defaultReceiveFolder()
{
    const auto docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return docs.isEmpty() ? QString() : QDir(docs).filePath("ActionPanel/_recv");
}

bool WebSocketService::start(quint16 requested, bool lan, const QString& code, QString& error,
                             const QString& identityPath, const QString& receiveFolder)
{
    if (server_ && requested == port() && lan == lan_ && code == code_ &&
        identityPath == identityPath_ && receiveFolder == receiveFolder_)
        return true;
    stop();
    if (lan && code.trimmed().isEmpty()) {
        error = QStringLiteral("局域网连接需要设置验证码。");
        return false;
    }
    auto server = std::make_unique<QWebSocketServer>("ActionPanel", identityPath.isEmpty()
        ? QWebSocketServer::NonSecureMode : QWebSocketServer::SecureMode);
    if (!identityPath.isEmpty()) {
        QSslConfiguration tls;
        if (!loadWebSocketIdentity(identityPath,lan,tls,error)) return false;
        server->setSslConfiguration(tls);
    }
    server->setHandshakeTimeout(10000);
    server->setMaxPendingConnections(maxClients);
    if (!server->listen(lan ? QHostAddress::AnyIPv4 : QHostAddress::LocalHost, requested)) {
        error = QStringLiteral("WebSocket 端口 %1 监听失败，%2").arg(requested).arg(server->errorString());
        return false;
    }
    identityPath_ = identityPath;
    receiveFolder_ = receiveFolder;
    code_ = code;
    lan_ = lan;
    server_ = std::move(server);
    connect(server_.get(), &QWebSocketServer::newConnection, this, [this] {
        while (server_ && server_->hasPendingConnections())
            acceptClient(server_->nextPendingConnection());
    });
    emit clientsChanged();
    return true;
}

void WebSocketService::stop()
{
    if (!server_) return;
    server_->close();
    // Destroy the listener as well as accepted peers, including handshakes in flight.
    for (auto* socket : std::as_const(peers_)) {
        socket->disconnect(this);
        socket->abort();
    }
    ready_.clear();
    peers_.clear();
    server_.reset();
    code_.clear();
    identityPath_.clear();
    uploads_.clear();
    receiveFolder_.clear();
    emit clientsChanged();
}

void WebSocketService::acceptClient(QWebSocket* peer)
{
    peer->setParent(server_.get());
    connect(peer, &QWebSocket::disconnected, peer, &QObject::deleteLater);
    if (peers_.size() >= maxClients || peer->requestUrl().path() != "/ws" ||
        (code_.isEmpty() && !peer->origin().isEmpty())) {
        peer->close(QWebSocketProtocol::CloseCodePolicyViolated);
        return;
    }
    peers_.insert(peer);
    peer->setMaxAllowedIncomingFrameSize(controlLimit);
    peer->setMaxAllowedIncomingMessageSize(controlLimit);
    connect(peer, &QWebSocket::disconnected, this, [this, peer] {
        peers_.remove(peer);
        if (ready_.remove(peer)) emit clientsChanged();
    });
    if (code_.isEmpty()) {
        authenticate(peer, {});
        return;
    }
    connect(peer, &QWebSocket::textMessageReceived, this, [this, peer](const QString& text) {
        if (!ready_.contains(peer) && peer->state() == QAbstractSocket::ConnectedState)
            authenticate(peer, text);
    });
    QTimer::singleShot(10000, peer, [this, peer] {
        if (!ready_.contains(peer)) peer->close(QWebSocketProtocol::CloseCodePolicyViolated);
    });
}

void WebSocketService::authenticate(QWebSocket* peer, const QString& message)
{
    const auto request = QJsonDocument::fromJson(message.toUtf8()).object();
    const bool ok = code_.isEmpty() || (request.value("messageType").toInt() == 5 &&
                                        request.value("data").toString() == code_);
    QJsonObject reply{{"messageType",6}, {"replyTo",request.value("serial").toInteger()}, {"isSuccess",ok}};
    if (!ok) reply.insert("message",QStringLiteral("验证码不正确"));
    if (peer->sendTextMessage(jsonText(reply)) <= 0 || !ok) {
        peer->close(QWebSocketProtocol::CloseCodePolicyViolated);
        return;
    }
    new UploadReceiver(peer,this,uploads_,receiveFolder_);
    ready_.insert(peer);
    emit clientsChanged();
}

bool WebSocketService::broadcast(Format format, const QString& content, QString& error)
{
    if (!server_ || ready_.isEmpty()) {
        error = server_ ? QStringLiteral("没有已验证的 WebSocket 客户端。")
                        : QStringLiteral("请在手机APP/WebSocket 设置中启用服务。");
        return false;
    }
    const bool binary = format == Format::BinaryFile;
    QString text;
    QByteArray payload;
    if (format == Format::Text) {
        if (content.isEmpty() || content.toUtf8().size() > maxPayload) {
            error = QStringLiteral("消息不能为空且最多为 32 MiB。");
            return false;
        }
        text = content;
    } else {
        const QFileInfo info(content);
        QFile file(content);
        if (!info.isAbsolute() || !info.isFile() || !file.open(QIODevice::ReadOnly)) {
            error = QStringLiteral("请指定可读取的文件完整路径。");
            return false;
        }
        const auto size = file.size();
        if (size > maxPayload) {
            error = QStringLiteral("广播文件最大为 32 MiB。");
            return false;
        }
        payload = file.read(maxPayload + 1);
        if (file.error() != QFileDevice::NoError || payload.size() != size) {
            error = QStringLiteral("文件读取失败或大小发生变化。");
            return false;
        }
        QJsonObject header{{"messageType",2}, {"operation","sendfile"},
                           {"serial",++serial_}, {"data",info.fileName()}};
        if (!binary) header.insert("extData", QString::fromLatin1(payload.toBase64()));
        text = jsonText(header);
    }
    const qint64 bytes = text.toUtf8().size();
    const qint64 required = bytes + (binary ? payload.size() : 0);
    const auto clients = ready_;
    qint64 queued = 0;
    for (auto* peer : clients) {
        queued += peer->bytesToWrite() + required;
        if (peer->state() != QAbstractSocket::ConnectedState || queued > 4 * queueLimit ||
            peer->bytesToWrite() + required > queueLimit) {
            error = QStringLiteral("连接已断开或发送队列过大，请稍后重试。");
            return false;
        }
    }
    bool success = true;
    for (auto* peer : clients) {
        if (peer->sendTextMessage(text) != bytes ||
            (binary && peer->sendBinaryMessage(payload) != payload.size()) ||
            peer->state() != QAbstractSocket::ConnectedState) {
            // A client that missed the binary body must not pair the header with a later file.
            peer->abort();
            success = false;
        }
    }
    if (!success) error = QStringLiteral("部分 WebSocket 客户端发送失败。");
    return success;
}

} // namespace ap
