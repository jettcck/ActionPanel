#pragma once

#include "datamodules.h"
#include <QHash>
#include <QNetworkRequest>
#include <QObject>
#include <QPointer>

namespace ap {

// Owned by a top-level runner. Child runners borrow the same pool on its Qt thread.
class WebSocketPool : public QObject {
    Q_OBJECT
public:
    ~WebSocketPool() override { clear(); }
    struct Options {
        QNetworkRequest request;
        QString origin;
        QString handler;
        QString initialMessage;
        QString username;
        QString password;
        bool notifyClosed = false;
        int timeoutMs = 10000;
        bool ignoreSslErrors = false;
    };
    bool open(const QString& id, const Options& options, const ModuleServices& services, QString& error);
    bool send(const QString& id, const QString& text, QString& error);
    bool connected(const QString& id) const;
    void close(const QString& id);
    void clear();
signals:
    void serverClosed(const QString& actionId);
    void handlerFailed(const QString& id, const QString& message);
private:
    class Channel;
    QHash<QString, Channel*> channels_;
};

} // namespace ap
