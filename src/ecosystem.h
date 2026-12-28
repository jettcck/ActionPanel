#pragma once

#include "model.h"
#include <QDateTime>
#include <QHostAddress>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTcpServer>
#include <QVector>
#include <functional>

class QNetworkReply;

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

// Remote I/O may run on a worker. Only the owner of the live document can
// authorize a pull after checking for edits made while waiting for the folder.
struct FolderSyncPlan {
    SyncResult result;
    bool hadLocal = false;
    QByteArray original;
    QByteArray incoming;
};

struct SyncRecord {
    QDateTime time;
    QString direction;
    QString message;
    bool failed() const { return direction == QStringLiteral("failed"); }
};

class FolderSyncManager {
public:
    static constexpr int HistoryLimit = 100;
    static QVector<SyncRecord> history(const QString& config, QString& error);
    static bool saveHistory(const QString& config, const QVector<SyncRecord>& records, QString& error);
    static FolderSyncPlan prepare(const QString& localConfigPath, const QString& syncFolder);
    static SyncResult finish(const QString& localConfigPath, const FolderSyncPlan& plan, QString& error);
    static SyncResult syncBidirectional(const QString& localConfigPath, const QString& syncFolder, QString& error);
};

// 3. GitHub Release Update Checker & Mirror Auto-Updater
struct UpdateInfo {
    bool updateAvailable = false;
    QString currentVersion;
    QString latestVersion;
    QString releaseUrl;
    QString downloadUrl;
    QString checksumUrl;
    QString assetName;
    qint64 assetSize = 0;
    QString releaseNotes;
    QString usedMirror;
};

class UpdateChecker : public QObject {
    Q_OBJECT
public:
    explicit UpdateChecker(QObject* parent = nullptr);

    static int compareSemVer(const QString& a, const QString& b);
    static bool parseGitHubReleaseJson(const QByteArray& jsonBytes, const QString& currentVersion,
                                       UpdateInfo& outInfo, QString& error);
    static QStringList buildMirrorCandidates(const QString& originalUrl,
                                             const QString& mirrorMode = QStringLiteral("auto"),
                                             const QString& customMirrorPrefix = {});
    static QString parseExpectedSha256(const QString& checksumsText, const QString& assetName);
    static QString computeFileSha256(const QString& filePath);
    static QString buildUpdaterScriptContent(const QString& zipPath, const QString& installDir,
                                             const QString& exePath, qint64 pid);
    static bool createAndLaunchUpdaterScript(const QString& zipPath, const QString& installDir,
                                             const QString& exePath, qint64 pid,
                                             QString& outScriptPath, QString& error);

    void checkLatestAsync(const QString& repoSlug, const QString& currentVersion,
                          const QString& mirrorMode = QStringLiteral("auto"),
                          const QString& customMirrorPrefix = {});
    void downloadAndVerifyAsync(const UpdateInfo& info, const QString& mirrorMode,
                                const QString& customMirrorPrefix, const QString& stagingDir);
    void cancelDownload();

signals:
    void checkFinished(bool ok, const UpdateInfo& info, const QString& error);
    void downloadProgress(qint64 receivedBytes, qint64 totalBytes, const QString& sourceLabel);
    void downloadFinished(bool ok, const QString& zipPath, const QString& usedUrl, const QString& error);

private:
    void tryCheckCandidate(const QStringList& candidates, int index, const QString& currentVersion);
    void tryDownloadZipCandidate(const UpdateInfo& info, const QStringList& zipCandidates, int index,
                                 const QString& stagingDir, const QString& mirrorMode,
                                 const QString& customMirrorPrefix);
    void tryVerifyChecksumCandidate(const UpdateInfo& info, const QString& zipPath, const QString& usedZipUrl,
                                    const QStringList& sumCandidates, int index);

    QNetworkAccessManager nam_;
    QPointer<QNetworkReply> activeDownload_;
    bool downloadCancelled_ = false;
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
    QStringList phoneAddresses() const;
    bool selectPhoneAddress(const QString& address);
    QString selectedPhoneAddress() const { return phoneAddress_; }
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
    QString phoneAddress_;
    std::function<QVector<Action>()> actionsProvider_;
    std::function<bool(const QString&, const QString&, QString&)> triggerCallback_;
};

} // namespace ap
