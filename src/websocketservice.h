#pragma once

#include <QObject>
#include <QSet>
#include <functional>
#include <memory>

class QImage;

class QWebSocket;
class QWebSocketServer;

namespace ap {

class WebSocketService final : public QObject {
    Q_OBJECT
public:
    enum class ClipboardMode { Disabled, Copy, CopyAndPaste };
    using ClipboardWriter = std::function<bool(const QString&, const QImage&, bool paste, QString& error)>;
    explicit WebSocketService(ClipboardWriter writer = {});
    ~WebSocketService() override;

    // Port zero selects an ephemeral port for local tests.
    bool start(quint16 port, bool lan, const QString& code, QString& error,
               const QString& identityPath = {}, const QString& receiveFolder = {},
               ClipboardMode clipboard = ClipboardMode::Disabled);
    static QString defaultReceiveFolder();
    QByteArray publicCertificate() const;
    bool secure() const { return !identityPath_.isEmpty(); }
    void stop();
    quint16 port() const;
    qsizetype clientCount() const { return ready_.size(); }

    enum class Format { Text, BinaryFile, Base64File };
    bool broadcast(Format format, const QString& content, QString& error);

signals:
    void clientsChanged();
    void fileReceived(const QString& path);

private:
    void acceptClient(QWebSocket* peer);
    void authenticate(QWebSocket* peer, const QString& message);
    std::unique_ptr<QWebSocketServer> server_;
    QSet<QWebSocket*> peers_, ready_;
    QString code_;
    QString identityPath_;
    QString receiveFolder_;
    ClipboardMode clipboard_ = ClipboardMode::Disabled;
    ClipboardWriter writer_;
    QSet<QWebSocket*> uploads_;
    bool lan_ = false;
    qint64 serial_ = 0;
};

} // namespace ap
