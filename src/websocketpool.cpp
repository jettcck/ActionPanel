#include "websocketpool.h"

#include <QAuthenticator>
#include <QEventLoop>
#include <QQueue>
#include <QTimer>
#include <QWebSocket>

namespace ap {

class WebSocketPool::Channel final : public QObject {
public:
    Channel(WebSocketPool* owner, const QString& key, const Options& options,
            const ModuleServices::MessageHandler& callback)
        : QObject(owner), pool(owner), id(key), socket(options.origin),
          handler(options.handler), dispatch(callback)
    {
        socket.setMaxAllowedIncomingMessageSize(32ULL * 1024 * 1024);
        if (options.ignoreSslErrors)
            connect(&socket, &QWebSocket::sslErrors, this, [this] { socket.ignoreSslErrors(); });
        connect(&socket, &QWebSocket::textMessageReceived, this, [this](const QString& message) {
            if (handler.isEmpty() || retired) return;
            if (queue.size() >= 256 || pendingChars + message.size() > 32 * 1024 * 1024) {
                fail(QStringLiteral("消息处理队列已满，连接已关闭。"));
                return;
            }
            pendingChars += message.size();
            queue.enqueue(message);
            schedule();
        });
        connect(&socket, &QWebSocket::disconnected, this, [this] {
            // Local close, same-ID replacement, errors and shutdown all retire before closing.
            if (opening || retired) return;
            const auto actionId = notifyAction;
            retire();
            if (!actionId.isEmpty()) emit pool->serverClosed(actionId);
        });
    }

    void retire()
    {
        if (retired) return;
        retired = true;
        if (pool->channels_.value(id) == this) pool->channels_.remove(id);
        queue.clear();
        if (socket.state() == QAbstractSocket::ConnectedState) socket.close();
        else socket.abort();
        deleteLater();
    }

    void fail(const QString& reason)
    {
        retire();
        emit pool->handlerFailed(id, reason);
    }

    void schedule()
    {
        if (opening || retired || processing || queue.isEmpty()) return;
        processing = true;
        QTimer::singleShot(0, this, [this] {
            if (retired) return;
            const auto message = queue.dequeue();
            pendingChars -= message.size();
            dispatch(this, handler, message, [self = QPointer<Channel>(this)](bool ok, const QString& response) {
                if (!self || self->retired) return;
                if (!ok) {
                    self->fail(response);
                    return;
                }
                if (!response.isEmpty() && self->socket.sendTextMessage(response) < 0) {
                    self->fail(QStringLiteral("发送子程序回复失败。"));
                    return;
                }
                self->processing = false;
                self->schedule();
            });
        });
    }

    WebSocketPool* pool;
    QString id;
    QString notifyAction;
    QWebSocket socket;
    QString handler;
    ModuleServices::MessageHandler dispatch;
    QQueue<QString> queue;
    qsizetype pendingChars = 0;
    bool processing = false;
    bool retired = false;
    bool opening = true;
};

bool WebSocketPool::open(const QString& id, const Options& options,
                         const ModuleServices& services, QString& error)
{
    if (!options.handler.isEmpty() && !services.webSocketMessage) {
        error = QStringLiteral("当前环境不支持消息处理子程序。");
        return false;
    }
    // Quicker replaces the previous client when a connection ID is reused.
    close(id);
    QPointer<Channel> channel = new Channel(this, id, options, services.webSocketMessage);
    if (options.notifyClosed) channel->notifyAction = services.actionId;
    channels_.insert(id, channel);
    auto& socket = channel->socket;
    QEventLoop loop;
    // Qt handles the server's Basic/Digest challenge. Never send credentials preemptively.
    bool answered = false;
    if (!options.username.isEmpty()) {
        connect(&socket, &QWebSocket::authenticationRequired, &loop, [&](QAuthenticator* auth) {
            if (answered || !channel || channel->retired || (services.cancelled && services.cancelled())) return;
            answered = true;
            auth->setUser(options.username);
            auth->setPassword(options.password);
        });
    }
    connect(&socket, &QWebSocket::connected, &loop, &QEventLoop::quit);
    connect(&socket, &QWebSocket::errorOccurred, &loop, &QEventLoop::quit);
    connect(&socket, &QWebSocket::disconnected, &loop, &QEventLoop::quit);
    connect(channel, &QObject::destroyed, &loop, &QEventLoop::quit);
    QTimer deadline;
    deadline.setSingleShot(true);
    connect(&deadline, &QTimer::timeout, &loop, &QEventLoop::quit);
    deadline.start(options.timeoutMs);
    QTimer poll;
    connect(&poll, &QTimer::timeout, &loop, [&] {
        if (services.cancelled && services.cancelled()) loop.quit();
    });
    if (services.cancelled) poll.start(20);
    socket.open(options.request);
    if (socket.state() != QAbstractSocket::ConnectedState &&
        socket.state() != QAbstractSocket::UnconnectedState) loop.exec();
    if (!channel || channel->retired || (services.cancelled && services.cancelled()))
        error = QStringLiteral("WebSocket 连接已取消。");
    else if (!deadline.isActive()) error = QStringLiteral("WebSocket 连接超时。");
    else if (socket.state() != QAbstractSocket::ConnectedState) error = socket.errorString();
    else if (!options.initialMessage.isEmpty() && socket.sendTextMessage(options.initialMessage) < 0)
        error = QStringLiteral("发送初始消息失败。");
    else {
        channel->opening = false;
        channel->schedule();
        return true;
    }
    if (channel) channel->retire();
    return false;
}

bool WebSocketPool::connected(const QString& id) const
{
    const auto* channel = channels_.value(id);
    return channel && !channel->opening && channel->socket.state() == QAbstractSocket::ConnectedState;
}

bool WebSocketPool::send(const QString& id, const QString& text, QString& error)
{
    if (!connected(id)) {
        error = QStringLiteral("WebSocket 尚未连接：%1").arg(id);
        return false;
    }
    if (channels_.value(id)->socket.sendTextMessage(text) >= 0) return true;
    error = QStringLiteral("WebSocket 消息发送失败。");
    return false;
}

void WebSocketPool::close(const QString& id)
{
    if (auto* channel = channels_.value(id)) channel->retire();
}

void WebSocketPool::clear()
{
    const auto keys = channels_.keys();
    for (const auto& id : keys) close(id);
}

} // namespace ap
