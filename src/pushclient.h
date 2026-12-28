#pragma once

#include <QObject>
#include <QTimer>
#include <QUrl>
#include <optional>

class QWebSocket;

namespace ap {

struct PushProfile {
    QUrl endpoint;
    QString account;
    QString device;
    QString code;
    bool allowCopy = false;
    bool autoConnect = false;

    bool validate(QString& error) const;
    bool save(const QString& path, QString& error) const;
    bool load(const QString& path, QString& error);
    QUrl toolUrl() const;
    bool operator==(const PushProfile&) const = default;
};

class PushClient final : public QObject {
    Q_OBJECT
public:
    enum class State { Offline, Connecting, Online, Retrying, Failed };
    Q_ENUM(State)
    explicit PushClient(QObject* parent = nullptr);
    ~PushClient() override;
    void start(const PushProfile& profile);
    void stop();
    State state() const { return state_; }
    bool active() const { return socket_ || retry_.isActive(); }
    std::optional<bool> deviceActivity() const { return activeDevice_; }
    bool isActiveDevice() const { return activeDevice_.value_or(false); }
    void requestActivation();
    QString description() const;
signals:
    void stateChanged();
private:
    void setState(State state);
    void open();
    void resetSocket();
    void retry();
    void receive(const QString& text);
    void fail(const QString& message);
    PushProfile profile_;
    QTimer retry_, deadline_, heartbeat_;
    QWebSocket* socket_ = nullptr;
    State state_ = State::Offline;
    int backoff_ = 1000;
    std::optional<bool> activeDevice_;
    QString failure_;
};

} // namespace ap
