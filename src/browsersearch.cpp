#include "browsersearch.h"
#include <QCoreApplication>
#include <utility>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QUrl>
#include <windows.h>

namespace ap {
namespace {
constexpr int MaxPacket=512*1024;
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
    connect(&delay_,&QTimer::timeout,this,&BrowserSearch::dispatch);
    connect(&timeout_,&QTimer::timeout,this,[this] {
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
        it->allowed={"browserTabs"};
        if (message["history"].toBool()) it->allowed.append("browserHistory");
        if (message["bookmarks"].toBool()) it->allowed.append("bookmarks");
        sendPacket(it->socket,{{"type","connected"},{"version",QCoreApplication::applicationVersion()}});
        cancel();
        emit changed();
        return;
    }
    if (type=="activationFailed") { emit activationFailed(); return; }
    if (type!="results" || message["request"].toString()!=QString::number(generation_) ||
        !waiting_.remove(id)) return;
    const auto rows=message["items"].toArray();
    if (rows.size()<=96) {
        for (const auto& value:rows) {
            const auto row=value.toObject();
            const auto source=row["source"].toString();
            const auto url=row["url"].toString();
            const QUrl parsed(url,QUrl::StrictMode);
            if (!it->requested.contains(source) || url.size()>4096 || !parsed.isValid() || parsed.host().isEmpty() ||
                !parsed.userInfo().isEmpty() || (parsed.scheme()!="https" && parsed.scheme()!="http")) continue;
            const auto tab=row["tab"].toInt(-1);
            if (source=="browserTabs" && tab<0) continue;
            auto title=row["title"].toString().left(512).simplified();
            hits_.append({source,it->browser,title.isEmpty() ? url : title,url,
                          row["folder"].toString().left(512).simplified(),id,tab});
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
    delay_.stop();
    timeout_.stop();
    sources_.clear();
    text_.clear();
    bookmarkBrowsers_.clear();
    waiting_.clear();
    hits_.clear();
    liveBookmarks_.clear();
}

bool BrowserSearch::available(const QString& source) const
{
    for (const auto& client:clients_) if (client.allowed.contains(source)) return true;
    return false;
}

void BrowserSearch::search(const QString& text,const QStringList& sources,const QStringList& bookmarkBrowsers)
{
    if (sources_==sources && text_==text && bookmarkBrowsers_==bookmarkBrowsers) return;
    cancel();
    if (sources.isEmpty() || text.size()>1024) return;
    sources_=sources;
    text_=text;
    bookmarkBrowsers_=bookmarkBrowsers;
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

void BrowserSearch::dispatch()
{
    const auto ids=waiting_;
    for (int id:ids) {
        const auto client=clients_.value(id);
        if (!sendPacket(client.socket,{{"type","search"},{"request",QString::number(generation_)},
                {"text",text_},{"sources",QJsonArray::fromStringList(client.requested)}})) waiting_.remove(id);
    }
    if (waiting_.isEmpty()) emit changed();
    else timeout_.start(1800);
}

bool BrowserSearch::activate(const BrowserHit& hit)
{
    const auto client=clients_.value(hit.peer);
    return hit.source=="browserTabs" && hit.tab>=0 && client.browser==hit.browser &&
           sendPacket(client.socket,{{"type","activate"},{"tab",hit.tab},{"url",hit.url}});
}
} // namespace ap
