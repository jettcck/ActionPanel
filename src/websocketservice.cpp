#include "websocketservice.h"
#include "websocketidentity.h"

#include <QFile>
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

bool WebSocketService::start(quint16 requested, bool lan, const QString& code, QString& error,
                             const QString& identityPath)
{
    if (server_ && requested == port() && lan == lan_ && code == code_ && identityPath == identityPath_)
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
    peer->setMaxAllowedIncomingFrameSize(8192);
    peer->setMaxAllowedIncomingMessageSize(8192);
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
