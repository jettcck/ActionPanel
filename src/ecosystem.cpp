#include "ecosystem.h"
#include "maintenance.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTcpSocket>
#include <QUrl>
#include <QUrlQuery>

namespace ap {

namespace {
constexpr auto SharePrefix = "apshare://v1/";
}

// ============================================================================
// 1. ActionShareCodec
// ============================================================================

QString ActionShareCodec::encodeAction(const Action& action, QString& error)
{
    Document temp;
    temp.actions = {action};
    QJsonObject payload;
    payload.insert(QStringLiteral("format"), QStringLiteral("ActionPanelShare"));
    payload.insert(QStringLiteral("version"), 1);
    payload.insert(QStringLiteral("action"), serialize(temp).value(QStringLiteral("actions")).toArray().first());

    const QByteArray raw = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    const QByteArray compressed = qCompress(raw, 9);
    if (compressed.isEmpty()) {
        error = QStringLiteral("压缩动作数据失败。");
        return {};
    }
    const QByteArray encoded = compressed.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    error.clear();
    return QString::fromLatin1(SharePrefix) + QString::fromLatin1(encoded);
}

bool ActionShareCodec::decodeAction(const QString& shareCode, Action& outAction, QString& error)
{
    const QString trimmed = shareCode.trimmed();
    if (!trimmed.startsWith(QLatin1String(SharePrefix), Qt::CaseInsensitive)) {
        error = QStringLiteral("分享码格式无效，需以 apshare://v1/ 开头。");
        return false;
    }
    const QByteArray b64 = trimmed.mid(static_cast<int>(strlen(SharePrefix))).toLatin1();
    const QByteArray compressed = QByteArray::fromBase64(b64, QByteArray::Base64UrlEncoding);
    const QByteArray raw = qUncompress(compressed);
    if (raw.isEmpty()) {
        error = QStringLiteral("分享码解码或解压失败，可能已损坏或截断。");
        return false;
    }
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        error = QStringLiteral("分享码 JSON 解析失败：%1").arg(parseErr.errorString());
        return false;
    }
    const QJsonObject obj = doc.object();
    if (obj.value(QStringLiteral("format")).toString() != QStringLiteral("ActionPanelShare")
        || !obj.value(QStringLiteral("action")).isObject()) {
        error = QStringLiteral("分享码结构无效。");
        return false;
    }
    Document base;
    initializeLayout(base);
    QJsonObject synthetic = serialize(base);
    synthetic.insert(QStringLiteral("actions"), QJsonArray{obj.value(QStringLiteral("action")).toObject()});
    Document parsed;
    if (!deserialize(synthetic, parsed, error) || parsed.actions.isEmpty()) {
        if (error.isEmpty())
            error = QStringLiteral("分享码中未包含有效动作。");
        return false;
    }
    outAction = parsed.actions.first();
    error.clear();
    return true;
}

// ============================================================================
// 2. FolderSyncManager
// ============================================================================

SyncResult FolderSyncManager::syncBidirectional(const QString& localConfigPath, const QString& syncFolder, QString& error)
{
    SyncResult res;
    if (syncFolder.trimmed().isEmpty()) {
        error = QStringLiteral("同步目录不能为空。");
        return res;
    }
    QDir dir(syncFolder);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        error = QStringLiteral("无法创建同步目录：%1").arg(syncFolder);
        return res;
    }
    const QString remoteConfig = dir.filePath(QStringLiteral("actions.sync.json"));
    const QFileInfo localInfo(localConfigPath);
    const QFileInfo remoteInfo(remoteConfig);

    auto copyAtomic = [](const QString& src, const QString& dst, QString& err) -> bool {
        QFile in(src);
        if (!in.open(QIODevice::ReadOnly)) {
            err = QStringLiteral("读取失败：%1").arg(in.errorString());
            return false;
        }
        const QByteArray data = in.readAll();
        QSaveFile out(dst);
        if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit()) {
            err = QStringLiteral("写入失败：%1").arg(out.errorString());
            return false;
        }
        return true;
    };

    if (!localInfo.exists() && !remoteInfo.exists()) {
        error = QStringLiteral("本地和同步目录均不存在配置文件。");
        return res;
    }
    if (localInfo.exists() && !remoteInfo.exists()) {
        if (!copyAtomic(localConfigPath, remoteConfig, error))
            return res;
        res.ok = true;
        res.direction = QStringLiteral("pushed");
        res.message = QStringLiteral("已首次推送本地配置至同步目录。");
        return res;
    }
    if (!localInfo.exists() && remoteInfo.exists()) {
        if (!copyAtomic(remoteConfig, localConfigPath, error))
            return res;
        res.ok = true;
        res.direction = QStringLiteral("pulled");
        res.message = QStringLiteral("已从同步目录拉取配置。");
        return res;
    }

    // Both exist: compare content first, then lastModified timestamp
    QFile lf(localConfigPath), rf(remoteConfig);
    if (lf.open(QIODevice::ReadOnly) && rf.open(QIODevice::ReadOnly)) {
        if (lf.readAll() == rf.readAll()) {
            res.ok = true;
            res.direction = QStringLiteral("upToDate");
            res.message = QStringLiteral("本地与同步目录内容完全一致，无需同步。");
            return res;
        }
    }

    if (remoteInfo.lastModified() > localInfo.lastModified()) {
        // Backup local before overwriting
        QString ignoredPath, ignoredErr;
        BackupManager::createBackup(localConfigPath, localInfo.absolutePath() + QStringLiteral("/backups"),
                                    QStringLiteral("pre-sync"), ignoredPath, ignoredErr);
        if (!copyAtomic(remoteConfig, localConfigPath, error))
            return res;
        res.ok = true;
        res.direction = QStringLiteral("pulled");
        res.message = QStringLiteral("已从同步目录拉取较新配置（旧配置已自动备份）。");
    } else {
        if (!copyAtomic(localConfigPath, remoteConfig, error))
            return res;
        res.ok = true;
        res.direction = QStringLiteral("pushed");
        res.message = QStringLiteral("已推送本地较新配置至同步目录。");
    }
    return res;
}

// ============================================================================
// 3. UpdateChecker
// ============================================================================

UpdateChecker::UpdateChecker(QObject* parent) : QObject(parent) {}

int UpdateChecker::compareSemVer(const QString& a, const QString& b)
{
    auto parse = [](QString s) -> QVector<int> {
        s = s.trimmed();
        if (s.startsWith(QLatin1Char('v'), Qt::CaseInsensitive))
            s.remove(0, 1);
        const int dash = s.indexOf(QLatin1Char('-'));
        if (dash >= 0) s = s.left(dash);
        QVector<int> parts;
        for (const auto& p : s.split(QLatin1Char('.')))
            parts.append(p.toInt());
        while (parts.size() < 3) parts.append(0);
        return parts;
    };
    const auto pa = parse(a);
    const auto pb = parse(b);
    for (int i = 0; i < 3; ++i) {
        if (pa[i] < pb[i]) return -1;
        if (pa[i] > pb[i]) return 1;
    }
    return 0;
}

bool UpdateChecker::parseGitHubReleaseJson(const QByteArray& jsonBytes, const QString& currentVersion,
                                           UpdateInfo& outInfo, QString& error)
{
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        error = QStringLiteral("解析更新信息失败：%1").arg(pe.errorString());
        return false;
    }
    const QJsonObject obj = doc.object();
    const QString tag = obj.value(QStringLiteral("tag_name")).toString().trimmed();
    if (tag.isEmpty()) {
        error = QStringLiteral("未找到有效版本号。");
        return false;
    }
    outInfo.currentVersion = currentVersion;
    outInfo.latestVersion = tag;
    outInfo.releaseUrl = obj.value(QStringLiteral("html_url")).toString();
    outInfo.releaseNotes = obj.value(QStringLiteral("body")).toString().left(600);
    outInfo.downloadUrl = outInfo.releaseUrl;
    for (const auto& v : obj.value(QStringLiteral("assets")).toArray()) {
        const auto a = v.toObject();
        if (a.value(QStringLiteral("name")).toString().endsWith(QStringLiteral(".zip"), Qt::CaseInsensitive)) {
            outInfo.downloadUrl = a.value(QStringLiteral("browser_download_url")).toString();
            break;
        }
    }
    outInfo.updateAvailable = compareSemVer(currentVersion, tag) < 0;
    error.clear();
    return true;
}

void UpdateChecker::checkLatestAsync(const QString& repoSlug, const QString& currentVersion)
{
    const QUrl url(QStringLiteral("https://api.github.com/repos/%1/releases/latest").arg(repoSlug));
    QNetworkRequest req(url);
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setRawHeader("User-Agent", "ActionPanel-Updater");
    req.setTransferTimeout(10000);
    auto* reply = nam_.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, currentVersion] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit checkFinished(false, {}, QStringLiteral("网络请求失败：%1").arg(reply->errorString()));
            return;
        }
        UpdateInfo info;
        QString err;
        if (!parseGitHubReleaseJson(reply->readAll(), currentVersion, info, err)) {
            emit checkFinished(false, {}, err);
            return;
        }
        emit checkFinished(true, info, {});
    });
}

// ============================================================================
// 4. RemoteDashboardServer
// ============================================================================

RemoteDashboardServer::RemoteDashboardServer(QObject* parent) : QObject(parent)
{
    connect(&server_, &QTcpServer::newConnection, this, &RemoteDashboardServer::onNewConnection);
}

RemoteDashboardServer::~RemoteDashboardServer()
{
    stop();
}

bool RemoteDashboardServer::start(quint16 port, const QString& authToken, QString& error,
                                  const QHostAddress& bindAddress)
{
    stop();
    authToken_ = authToken.trimmed();
    if (!server_.listen(bindAddress, port)) {
        error = QStringLiteral("启动局域网仪表盘失败：%1").arg(server_.errorString());
        return false;
    }
    error.clear();
    return true;
}

void RemoteDashboardServer::stop()
{
    if (server_.isListening())
        server_.close();
}

QString RemoteDashboardServer::accessUrl() const
{
    if (!server_.isListening())
        return {};
    QString host = QStringLiteral("127.0.0.1");
    for (const auto& iface : QNetworkInterface::allInterfaces()) {
        if (!(iface.flags() & QNetworkInterface::IsUp) || (iface.flags() & QNetworkInterface::IsLoopBack))
            continue;
        for (const auto& entry : iface.addressEntries()) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol) {
                host = entry.ip().toString();
                break;
            }
        }
        if (host != QStringLiteral("127.0.0.1")) break;
    }
    QString url = QStringLiteral("http://%1:%2/").arg(host).arg(server_.serverPort());
    if (!authToken_.isEmpty())
        url += QStringLiteral("?token=%1").arg(QString::fromLatin1(QUrl::toPercentEncoding(authToken_)));
    return url;
}

void RemoteDashboardServer::onNewConnection()
{
    while (auto* sock = server_.nextPendingConnection()) {
        auto* buf = new QByteArray;
        connect(sock, &QTcpSocket::readyRead, this, [this, sock, buf] {
            buf->append(sock->readAll());
            const qsizetype hdrEnd = buf->indexOf("\r\n\r\n");
            if (hdrEnd < 0)
                return;
            // Check Content-Length for POST bodies
            int contentLen = 0;
            const QByteArray hdrs = buf->left(hdrEnd);
            for (const auto& line : hdrs.split('\n')) {
                if (line.toLower().startsWith("content-length:"))
                    contentLen = line.mid(15).trimmed().toInt();
            }
            if (buf->size() < hdrEnd + 4 + contentLen)
                return;
            const QByteArray full = *buf;
            buf->clear();
            handleHttpRequest(sock, full);
        });
        connect(sock, &QTcpSocket::disconnected, sock, [sock, buf] {
            delete buf;
            sock->deleteLater();
        });
    }
}

QByteArray RemoteDashboardServer::httpResponse(int statusCode, const QByteArray& statusText,
                                               const QByteArray& contentType, const QByteArray& body)
{
    QByteArray out;
    out += "HTTP/1.1 " + QByteArray::number(statusCode) + " " + statusText + "\r\n";
    out += "Content-Type: " + contentType + "\r\n";
    out += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    out += "Access-Control-Allow-Origin: *\r\n";
    out += "Connection: close\r\n\r\n";
    out += body;
    return out;
}

void RemoteDashboardServer::handleHttpRequest(QTcpSocket* socket, const QByteArray& rawRequest)
{
    const qsizetype hdrEnd = rawRequest.indexOf("\r\n\r\n");
    const QByteArray hdrBlock = hdrEnd >= 0 ? rawRequest.left(hdrEnd) : rawRequest;
    const QByteArray body = hdrEnd >= 0 ? rawRequest.mid(hdrEnd + 4) : QByteArray();
    const auto lines = hdrBlock.split('\n');
    if (lines.isEmpty()) {
        socket->write(httpResponse(400, "Bad Request", "text/plain", "Bad Request"));
        socket->disconnectFromHost();
        return;
    }
    const auto reqLine = lines.first().trimmed().split(' ');
    if (reqLine.size() < 2) {
        socket->write(httpResponse(400, "Bad Request", "text/plain", "Bad Request"));
        socket->disconnectFromHost();
        return;
    }
    const QByteArray method = reqLine[0].toUpper();
    const QUrl url(QString::fromUtf8(reqLine[1]));
    const QString path = url.path();
    const QUrlQuery query(url);

    // Token check if configured
    if (!authToken_.isEmpty()) {
        QString provided = query.queryItemValue(QStringLiteral("token"));
        if (provided.isEmpty()) {
            for (const auto& line : lines) {
                if (line.toLower().startsWith("x-auth-token:")) {
                    provided = QString::fromUtf8(line.mid(13).trimmed());
                    break;
                }
            }
        }
        if (provided != authToken_) {
            socket->write(httpResponse(401, "Unauthorized", "application/json; charset=utf-8",
                                       R"({"ok":false,"error":"Unauthorized"})"));
            socket->disconnectFromHost();
            return;
        }
    }

    if (method == "GET" && (path == "/" || path == "/index.html")) {
        socket->write(httpResponse(200, "OK", "text/html; charset=utf-8", renderDashboardHtml()));
    } else if (method == "GET" && path == "/api/actions") {
        QJsonArray arr;
        if (actionsProvider_) {
            for (const auto& a : actionsProvider_()) {
                arr.append(QJsonObject{
                    {"id", a.id},
                    {"title", a.title},
                    {"icon", a.icon},
                    {"description", a.description}
                });
            }
        }
        const QByteArray json = QJsonDocument(QJsonObject{{"ok", true}, {"actions", arr}}).toJson(QJsonDocument::Compact);
        socket->write(httpResponse(200, "OK", "application/json; charset=utf-8", json));
    } else if (method == "POST" && path == "/api/trigger") {
        const auto obj = QJsonDocument::fromJson(body).object();
        const QString id = obj.value(QStringLiteral("actionId")).toString();
        const QString params = obj.value(QStringLiteral("parameters")).toString();
        QString err;
        const bool ok = triggerCallback_ ? triggerCallback_(id, params, err) : false;
        const QByteArray json = QJsonDocument(QJsonObject{
            {"ok", ok}, {"actionId", id}, {"error", err}
        }).toJson(QJsonDocument::Compact);
        socket->write(httpResponse(ok ? 200 : 400, ok ? "OK" : "Bad Request",
                                   "application/json; charset=utf-8", json));
    } else {
        socket->write(httpResponse(404, "Not Found", "application/json; charset=utf-8",
                                   R"({"ok":false,"error":"Not Found"})"));
    }
    socket->flush();
    socket->disconnectFromHost();
}

QByteArray RemoteDashboardServer::renderDashboardHtml() const
{
    return QByteArrayLiteral(R"HTML(<!doctype html>
<html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>ActionPanel 手机遥控仪表盘</title>
<style>
body{margin:0;font-family:-apple-system,"Segoe UI","Microsoft YaHei",sans-serif;background:linear-gradient(135deg,#0f172a,#1e1b4b);color:#f8fafc;min-height:100vh;padding:16px}
h1{font-size:20px;margin:0 0 6px;display:flex;align-items:center;gap:8px}
.sub{color:#94a3b8;font-size:13px;margin-bottom:16px}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(130px,1fr));gap:12px}
.card{background:rgba(255,255,255,.08);border:1px solid rgba(148,163,184,.25);border-radius:14px;padding:16px 10px;text-align:center;cursor:pointer;transition:.15s}
.card:active{transform:scale(.96);background:rgba(99,102,241,.45)}
.ico{font-size:24px;margin-bottom:6px}
.ttl{font-size:14px;font-weight:600;word-break:break-word}
#toast{position:fixed;bottom:18px;left:50%;transform:translateX(-50%);background:#4f46e5;color:#fff;padding:8px 16px;border-radius:999px;font-size:13px;display:none}
</style></head><body>
<h1>✦ ActionPanel 遥控面板</h1><div class="sub">局域网手机 / 平板实时触发桌面动作</div>
<div class="grid" id="grid"></div><div id="toast"></div>
<script>
const tok=new URLSearchParams(location.search).get('token')||'';
const qs=tok?('?token='+encodeURIComponent(tok)):'';
function toast(m){const t=document.getElementById('toast');t.textContent=m;t.style.display='block';setTimeout(()=>t.style.display='none',1800);}
fetch('/api/actions'+qs).then(r=>r.json()).then(d=>{
  const g=document.getElementById('grid');
  (d.actions||[]).forEach(a=>{
    const c=document.createElement('div');c.className='card';
    c.innerHTML='<div class="ico">'+(a.icon||'✦')+'</div><div class="ttl"></div>';
    c.querySelector('.ttl').textContent=a.title;
    c.onclick=()=>fetch('/api/trigger'+qs,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({actionId:a.id})})
      .then(r=>r.json()).then(x=>toast(x.ok?('已触发：'+a.title):('失败：'+x.error)));
    g.appendChild(c);
  });
});
</script></body></html>)HTML");
}

} // namespace ap
