#pragma once

#include <QAbstractNativeEventFilter>
#include <QObject>
#include <QTimer>
#include <functional>
#include <QMap>
#include <map>
#include <memory>

namespace ap {

struct HotkeySpec {
    unsigned int modifiers = 0;
    unsigned int key = 0;
    QString text;
};

bool parseHotkey(const QString& input, HotkeySpec& spec, QString& error);

struct HotkeyBinding {
    QString combination;
    QString whitelist;
    QString blacklist;
    bool waitForRelease = false;
    QString parameters;
    bool operator==(const HotkeyBinding&) const = default;
};
bool hotkeyAllowed(const HotkeyBinding& binding, const QString& process);
bool normalizeHotkeyBindings(const QMap<QString, QString>& bindings, QMap<QString, QString>& normalized, QString& error);

class HotkeyReleaseWait : public QObject {
    Q_OBJECT
public:
    explicit HotkeyReleaseWait(std::function<bool()> released, QObject* parent = nullptr);
    void request(const QString& bindingId);
    void cancel();
signals:
    void ready(const QString& bindingId);
private:
    std::function<bool()> released_;
    QTimer timer_;
    QString pending_;
};

class Hotkey : public QObject, public QAbstractNativeEventFilter {
    Q_OBJECT
public:
    explicit Hotkey(QObject* parent = nullptr);
    ~Hotkey() override;
    bool apply(const QString& text, QString& error);
    QString current() const { return current_; }
    int registrationId() const { return id_; }
    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override;
signals:
    void activated();
private:
    int id_ = 0;
    QString current_;
};

class HotkeyBindings : public QObject {
    Q_OBJECT
public:
    explicit HotkeyBindings(QObject* parent = nullptr) : QObject(parent) {}
    bool apply(const QMap<QString, QString>& bindings, QString& error);
    QMap<QString, QString> bindings() const { return bindings_; }
signals:
    void activated(const QString& bindingId);
private:
    QMap<QString, QString> bindings_;
    std::map<QString, std::unique_ptr<Hotkey>> registrations_;
};

} // namespace ap
