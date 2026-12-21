#pragma once

#include "model.h"
#include <QDateTime>
#include <QHostAddress>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QTcpServer>
#include <QVector>
#include <functional>

namespace ap {

// 1. Action Share Code (apshare://v1/<base64url(zlib(json))>)
class ActionShareCodec {
public:
    static QString encodeAction(const Action& action, QString& error);
    static bool decodeAction(const QString& shareCode, Action& outAction, QString& error);
};

// 2. Folder-based Sync (OneDrive / Dropbox / NAS / LAN shared folder)
struct SyncResult {
    bool ok = false;
    QString direction; // "pushed" | "pulled" | "upToDate"
    QString message;
};

class FolderSyncManager {
public:
    static SyncResult syncBidirectional(const QString& localConfigPath, const QString& syncFolder, QString& error);
};

// 3. GitHub Release Update Checker
struct UpdateInfo {
    bool updateAvailable = false;
    QString currentVersion;
    QString latestVersion;
    QString releaseUrl;
    QString downloadUrl;
    QString releaseNotes;
};

class UpdateChecker : public QObject {
    Q_OBJECT
public:
    explicit UpdateChecker(QObject* parent = nullptr);

    static int compareSemVer(const QString& a, const QString& b);
    static bool parseGitHubReleaseJson(const QByteArray& jsonBytes, const QString& currentVersion,
                                       UpdateInfo& outInfo, QString& error);

    void checkLatestAsync(const QString& repoSlug, const QString& currentVersion);

signals:
    void checkFinished(bool ok, const UpdateInfo& info, const QString& error);

private:
    QNetworkAccessManager nam_;
};

// 4. Built-in LAN Mobile/Web Remote Control Dashboard (HTTP + JSON API)
class RemoteDashboardServer : public QObject {
    Q_OBJECT
public:
    explicit RemoteDashboardServer(QObject* parent = nullptr);
    ~RemoteDashboardServer() override;

    bool start(quint16 port, const QString& authToken, QString& error,
               const QHostAddress& bindAddress = QHostAddress::AnyIPv4);
    void stop();
    bool isRunning() const { return server_.isListening(); }
    quint16 port() const { return server_.serverPort(); }
    QString authToken() const { return authToken_; }
    QString accessUrl() const;

    void setActionsProvider(std::function<QVector<Action>()> provider) { actionsProvider_ = std::move(provider); }
    void setTriggerCallback(std::function<bool(const QString&, const QString&, QString&)> callback) { triggerCallback_ = std::move(callback); }

private slots:
    void onNewConnection();

private:
    void handleHttpRequest(QTcpSocket* socket, const QByteArray& rawRequest);
    static QByteArray httpResponse(int statusCode, const QByteArray& statusText,
                                   const QByteArray& contentType, const QByteArray& body);
    QByteArray renderDashboardHtml() const;

    QTcpServer server_;
    QString authToken_;
    std::function<QVector<Action>()> actionsProvider_;
    std::function<bool(const QString&, const QString&, QString&)> triggerCallback_;
};

} // namespace ap
