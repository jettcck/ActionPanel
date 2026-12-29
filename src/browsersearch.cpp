#include "browsersearch.h"
#include <QCoreApplication>
#include <utility>
#include <algorithm>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QUrl>
#include <windows.h>

namespace ap {
namespace {
constexpr int MaxPacket=512*1024;
constexpr int MaxHistory=100;
constexpr int MaxPerSource=24;
QImage siteIcon(const QJsonValue& value)
{
    // Accept only a fixed-size RGBA buffer, never an external reference
    // or image file. The copy must outlive the incoming message.
    const auto encoded=value.toString();
    if (encoded.size()!=5464) return {};
    const auto raw=QByteArray::fromBase64(encoded.toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
    if (raw.size()!=32*32*4) return {};
    for (int i=3;i<raw.size();i+=4) {
        if (raw.at(i)) return QImage(reinterpret_cast<const uchar*>(raw.constData()),
                                    32,32,128,QImage::Format_RGBA8888).copy();
    }
    return {};
}
bool sendPacket(QLocalSocket* socket,const QJsonObject& msg)
{
    if (!socket || socket->state()!=QLocalSocket::ConnectedState || socket->bytesToWrite()>MaxPacket) return false;
    const auto bytes=QJsonDocument(msg).toJson(QJsonDocument::Compact)+'\n';
    return socket->write(bytes)==bytes.size();
}
bool isHost(QLocalSocket* socket,const QString& host)
{
    ULONG pid=0;
    if (!GetNamedPipeClientProcessId(reinterpret_cast<HANDLE>(socket->socketDescriptor()),&pid)) return false;
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if (!process) return false;
    wchar_t path[32768];
    DWORD count=32768;
    const auto ok=QueryFullProcessImageNameW(process,0,path,&count);
    CloseHandle(process);
    return ok && QFileInfo(QString::fromWCharArray(path,count))==
        QFileInfo(host);
}
}

BrowserSearch::BrowserSearch(QObject* parent):QObject(parent)
{
    server_.setSocketOptions(QLocalServer::UserAccessOption);
    server_.setMaxPendingConnections(8);
    connect(&server_,&QLocalServer::newConnection,this,&BrowserSearch::accept);
    delay_.setSingleShot(true);
    timeout_.setSingleShot(true);
    activationTimeout_.setSingleShot(true);
    connect(&activationTimeout_,&QTimer::timeout,this,[this] {
        finishActivation(false,QStringLiteral("标签页切换未收到确认，请检查浏览器连接"));
    });
    connect(&delay_,&QTimer::timeout,this,&BrowserSearch::dispatch);
    connect(&timeout_,&QTimer::timeout,this,[this] {
        timedOut_=true;
        waiting_.clear();
        emit changed();
    });
}

BrowserSearch::~BrowserSearch()
{
    server_.close();
    for (const auto& client:std::as_const(clients_)) client.socket->disconnect(this);
}

bool BrowserSearch::listen(const QString& name,const QString& hostPath)
{
    if (server_.isListening()) return false;
    hostPath_=hostPath;
    return server_.listen(name);
}

void BrowserSearch::accept()
{
    while (auto* socket=server_.nextPendingConnection()) {
        if (clients_.size()>=12 || !isHost(socket,hostPath_)) {
            socket->abort();
            socket->deleteLater();
            continue;
        }
        socket->setReadBufferSize(MaxPacket+1);
        const auto id=++serial_;
        clients_.insert(id,{socket});
        connect(socket,&QLocalSocket::disconnected,this,[this,id,socket] {
            socket->deleteLater();
            clients_.remove(id);
            if (id==activationPeer_) finishActivation(false,QStringLiteral("浏览器已断开，请重新连接扩展"));
            cancel();
            emit changed();
        });
        const auto read=[this,id,socket] {
            while (socket->canReadLine()) {
                const auto bytes=socket->readLine(MaxPacket+1);
                const auto obj=QJsonDocument::fromJson(bytes).object();
                if (bytes.size()>MaxPacket || obj.isEmpty()) {socket->abort();return;}
                receive(id,obj);
            }
            if (socket->bytesAvailable()>MaxPacket) socket->abort();
        };
        connect(socket,&QLocalSocket::readyRead,this,read);
        QTimer::singleShot(5000,socket,[this,id,socket] {
            if (clients_.value(id).browser.isEmpty()) socket->abort();
        });
        read();
    }
}

void BrowserSearch::receive(int id,const QJsonObject& message)
{
    auto it=clients_.find(id);
    if (it==clients_.end()) return;
    const auto type=message["type"].toString();
    if (type=="hello") {
        const auto browser=message["browser"].toString();
        if (browser!="chrome" && browser!="msedge") return;
        it->browser=browser;
        it->confirmsActivation=message["confirmActivation"].toBool();
        it->allowed={"browserTabs"};
        if (message["history"].toBool()) it->allowed.append("browserHistory");
        if (message["bookmarks"].toBool()) it->allowed.append("bookmarks");
        sendPacket(it->socket,{{"type","connected"},{"version",QCoreApplication::applicationVersion()}});
        cancel();
        emit changed();
        return;
    }
    if (type=="tabClosed") {
        const int tab=message["tab"].toInt(-1);
        if (tab<0 || message["request"].toString()!=QString::number(generation_)) return;
        if (hits_.removeIf([&](const BrowserHit& hit) {
                return hit.source=="browserTabs" && hit.peer==id && hit.tab==tab;
            })) emit changed();
        return;
    }
    if (type=="activationResult" || type=="activationFailed") {
        if (id!=activationPeer_) return;
        if (it->confirmsActivation) {
            if (type!="activationResult" || message["request"].toString()!=QString::number(activationRequest_)) return;
        } else if (type!="activationFailed") return;
        const bool ok=message["ok"].toBool() && type=="activationResult";
        finishActivation(ok,ok ? QStringLiteral("已切换到标签页") :
            QStringLiteral("未能切换，请检查标签页是否已关闭或网址是否已更改"));
        return;
    }
    if (type!="results" || message["request"].toString()!=QString::number(generation_) ||
        !waiting_.remove(id)) return;
    const auto rows=message["items"].toArray();
    if (rows.size()<=MaxHistory+2*MaxPerSource) {
        QMap<QString,int> accepted;
        for (const auto& value:rows) {
            const auto row=value.toObject();
            const auto source=row["source"].toString();
            const auto url=row["url"].toString();
            const QUrl parsed(url,QUrl::StrictMode);
            if (!it->requested.contains(source) || url.size()>4096 || !parsed.isValid() || parsed.host().isEmpty() ||
                !parsed.userInfo().isEmpty() || (parsed.scheme()!="https" && parsed.scheme()!="http")) continue;
            // Older connectors do not apply the exclusions themselves.
            if (source=="browserHistory" && !excludedDomains_.isEmpty()) {
                const auto host=parsed.host().toLower();
                const auto ace=QString::fromLatin1(QUrl::toAce(host));
                if (std::any_of(excludedDomains_.cbegin(),excludedDomains_.cend(),
                    [&](const auto& domain){return host.contains(domain) || ace.contains(domain);})) continue;
            }
            const auto tab=row["tab"].toInt(-1);
            if (source=="browserTabs" && tab<0) continue;
            const bool history=source=="browserHistory";
            if (++accepted[source]>(history ? MaxHistory : MaxPerSource)) continue;
            const auto visited=history ? row["lastVisitTime"].toInteger() : 0;
            auto title=row["title"].toString().left(512).simplified();
            hits_.append({source,it->browser,title.isEmpty() ? url : title,url,
                          row["folder"].toString().left(512).simplified(),id,tab,
                          visited>0 && visited<253402300800000LL ? visited : 0,siteIcon(row["iconPixels"])});
        }
        if (it->requested.contains("bookmarks") && message["bookmarkSearch"].toBool())
            liveBookmarks_.append(it->browser=="chrome" ? "Chrome" : "Edge");
    }
    if (waiting_.isEmpty()) timeout_.stop();
    emit changed();
}

void BrowserSearch::cancel()
{
    ++generation_;
    timedOut_=false;
    delay_.stop();
    timeout_.stop();
    sources_.clear();
    text_.clear();
    bookmarkBrowsers_.clear();
    historyDays_=0;
    excludedDomains_.clear();
    waiting_.clear();
    hits_.clear();
    liveBookmarks_.clear();
}

bool BrowserSearch::available(const QString& source) const
{
    for (const auto& client:clients_) if (client.allowed.contains(source)) return true;
    return false;
}

void BrowserSearch::search(const QString& text,const QStringList& sources,const QStringList& bookmarkBrowsers,
                           int historyDays,const QStringList& excludedDomains)
{
    if (sources_==sources && text_==text && bookmarkBrowsers_==bookmarkBrowsers &&
        historyDays_==historyDays && excludedDomains_==excludedDomains) return;
    cancel();
    if (sources.isEmpty() || text.size()>1024) return;
    sources_=sources;
    text_=text;
    bookmarkBrowsers_=bookmarkBrowsers;
    historyDays_=historyDays;
    excludedDomains_=excludedDomains;
    for (auto it=clients_.begin();it!=clients_.end();++it) {
        it->requested.clear();
        for (const auto& source:sources) {
            if (source=="bookmarks" && !bookmarkBrowsers.contains(it->browser)) continue;
            if (it->allowed.contains(source)) it->requested.append(source);
        }
        if (!it->requested.isEmpty()) waiting_.insert(it.key());
    }
    if (!waiting_.isEmpty()) delay_.start(100);
}

QStringList BrowserSearch::bookmarksWithLiveQuery() const
{
    // A completed empty result is authoritative. A failed or timed-out
    // request releases only its own browser's local fallback.
    auto sources=liveBookmarks_;
    for (int id:waiting_) {
        const auto client=clients_.constFind(id);
        if (client==clients_.cend() || !client->requested.contains("bookmarks")) continue;
        const auto browser=client->browser=="chrome" ? QStringLiteral("Chrome") : QStringLiteral("Edge");
        if (!sources.contains(browser)) sources.append(browser);
    }
    return sources;
}

void BrowserSearch::dispatch()
{
    const auto ids=waiting_;
    for (int id:ids) {
        const auto client=clients_.value(id);
        QJsonObject packet{{"type","search"},{"request",QString::number(generation_)},
                           {"text",text_},{"siteIcons",true},{"sources",QJsonArray::fromStringList(client.requested)}};
        if (client.requested.contains("browserHistory")) {
            packet.insert("historyDays",historyDays_);
            packet.insert("historyLimit",MaxHistory);
            packet.insert("excludedDomains",QJsonArray::fromStringList(excludedDomains_));
        }
        if (!sendPacket(client.socket,packet)) waiting_.remove(id);
    }
    if (!waiting_.isEmpty()) timeout_.start(1800);
    if (waiting_.size()!=ids.size()) emit changed();
}

bool BrowserSearch::activate(const BrowserHit& hit)
{
    const auto client=clients_.value(hit.peer);
    if (hit.source!="browserTabs" || hit.tab<0 || client.browser!=hit.browser) return false;
    const auto request=activationRequest_+1;
    if (!sendPacket(client.socket,{{"type","activate"},{"tab",hit.tab},{"url",hit.url},
                                   {"request",QString::number(request)}})) return false;
    activationRequest_=request;
    activationPeer_=hit.peer;
    // Older connectors send only failure messages.
    if (client.confirmsActivation) activationTimeout_.start(2500);
    else {
        activationTimeout_.stop();
        QTimer::singleShot(2500,this,[this,request] {
            if (activationRequest_==request) activationPeer_=0;
        });
    }
    return true;
}

void BrowserSearch::finishActivation(bool success,const QString& message)
{
    activationTimeout_.stop();
    activationPeer_=0;
    emit activationFinished(success,message);
}
} // namespace ap
