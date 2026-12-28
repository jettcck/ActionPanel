#include "pushclient.h"
#include "credentialvault.h"
#include "platform.h"

#include <QClipboard>
#include <QFile>
#include <QGuiApplication>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>
#include <QSaveFile>
#include <QWebSocket>

namespace ap {
namespace {
constexpr int maxMessage = 30 * 1024;

QString compact(const QJsonObject& data)
{
    return QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact));
}

bool writeText(const QString& content)
{
    auto* clipboard = QGuiApplication::clipboard();
    if (!clipboard || platform::selectionCaptureInProgress()) return false;
    auto* mime = new QMimeData;
    mime->setText(content);
    clipboard->setMimeData(mime);
    return clipboard->mimeData() == mime;
}
}

bool PushProfile::validate(QString& error) const
{
    error.clear();
    const bool local = QHostAddress(endpoint.host()).isLoopback() || endpoint.host()=="localhost";
    if (!endpoint.isValid() || endpoint.host().isEmpty() || endpoint.port(1)==0 ||
        (endpoint.scheme()!="wss" && !(local && endpoint.scheme()=="ws")) ||
        !endpoint.userInfo().isEmpty() || endpoint.hasQuery() || endpoint.hasFragment() ||
        endpoint.path().isEmpty() || endpoint.toEncoded().size()>2048)
        error = QStringLiteral("请填写完整的 wss 推送地址。本机测试可使用 ws，地址中不要包含账号、查询或片段。");
    else if (account.trimmed().isEmpty() || account.size()>128 || device.trimmed().isEmpty() ||
             device.size()>128 || device=="*" || device.startsWith('!') ||
             device.contains(QChar::Null) || account.contains(QChar::Null))
        error = QStringLiteral("请填写用户和设备名，最长各 128 个字符。设备名不能为 * 或以 ! 开头。");
    else if (code.trimmed().isEmpty() || code.size()>256)
        error = QStringLiteral("请填写推送验证码，最长 256 个字符。");
    return error.isEmpty();
}

QUrl PushProfile::toolUrl() const
{
    QUrl url=endpoint;
    url.setScheme(endpoint.scheme()=="wss" ? "https" : "http");
    url.setPath("/");
    url.setQuery(QString());
    url.setFragment(QString());
    url.setUserInfo(QString());
    return url;
}

bool PushProfile::save(const QString& path, QString& error) const
{
    if (!validate(error)) return false;
    const auto data=compact({{"endpoint",endpoint.toString(QUrl::FullyEncoded)},{"account",account},
                             {"device",device},{"code",code},{"allowCopy",allowCopy},{"autoConnect",autoConnect}});
    QString blob;
    if (!CredentialVault::protectString(data,blob,error)) return false;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(blob.toLatin1())!=blob.size() || !file.commit()) {
        error=QStringLiteral("推送设置保存失败。");
        return false;
    }
    return true;
}

bool PushProfile::load(const QString& path, QString& error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size()>65536) {
        error=QStringLiteral("无法读取推送设置。");
        return false;
    }
    QString raw;
    if (!CredentialVault::unprotectString(QString::fromLatin1(file.readAll()),raw,error)) return false;
    const auto data=QJsonDocument::fromJson(raw.toUtf8()).object();
    PushProfile next{QUrl(data["endpoint"].toString(),QUrl::StrictMode),data["account"].toString(),
                     data["device"].toString(),data["code"].toString(),data["allowCopy"].toBool(),
                     data["autoConnect"].toBool()};
    if (!next.validate(error)) return false;
    *this=next;
    return true;
}

PushClient::PushClient(QObject* parent) : QObject(parent)
{
    retry_.setSingleShot(true);
    deadline_.setSingleShot(true);
    connect(&retry_,&QTimer::timeout,this,&PushClient::open);
    connect(&deadline_,&QTimer::timeout,this,&PushClient::retry);
    connect(&heartbeat_,&QTimer::timeout,this,[this] {
        if (socket_ && state_==State::Online) socket_->ping();
    });
}

PushClient::~PushClient()
{
    resetSocket();
}

void PushClient::start(const PushProfile& profile)
{
    stop();
    QString error;
    if (!profile.validate(error)) return fail(error);
    profile_=profile;
    backoff_=1000;
    open();
}

void PushClient::resetSocket()
{
    deadline_.stop();
    heartbeat_.stop();
    activeDevice_.reset();
    if (socket_) {
        socket_->disconnect(this);
        socket_->abort();
        socket_->deleteLater();
        socket_=nullptr;
    }
}

void PushClient::stop()
{
    retry_.stop();
    resetSocket();
    profile_={};
    failure_.clear();
    setState(State::Offline);
}

void PushClient::setState(State state)
{
    state_=state;
    emit stateChanged();
}

QString PushClient::description() const
{
    switch(state_) {
    case State::Online:
        if (!activeDevice_.has_value()) return QStringLiteral("已连接（活动状态未知）");
        return *activeDevice_ ? QStringLiteral("已连接（活动）") : QStringLiteral("已连接（非活动）");
    case State::Connecting: return QStringLiteral("正在连接…");
    case State::Retrying: return QStringLiteral("连接中断，等待重连");
    case State::Failed: return failure_;
    default: return QStringLiteral("未连接");
    }
}

void PushClient::retry()
{
    if (!socket_) return;
    resetSocket();
    retry_.start(backoff_);
    backoff_=qMin(30000,backoff_*2);
    setState(State::Retrying);
}

void PushClient::fail(const QString& message)
{
    retry_.stop();
    resetSocket();
    failure_=message;
    setState(State::Failed);
}

void PushClient::open()
{
    auto* peer=new QWebSocket(QString(),QWebSocketProtocol::VersionLatest,this);
    socket_=peer;
    peer->setMaxAllowedIncomingFrameSize(maxMessage);
    peer->setMaxAllowedIncomingMessageSize(maxMessage);
    connect(peer,&QWebSocket::connected,this,[this,peer] {
        peer->sendTextMessage(compact({{"messageType",5},{"serial",1},{"toUser",profile_.account},
                                      {"toDevice",profile_.device},{"data",profile_.code},{"supportsActivity",true}}));
    });
    connect(peer,&QWebSocket::textMessageReceived,this,&PushClient::receive);
    connect(peer,&QWebSocket::pong,this,[this] {
        if (state_==State::Online) deadline_.start(45000);
    });
    connect(peer,&QWebSocket::disconnected,this,&PushClient::retry);
    connect(peer,&QWebSocket::errorOccurred,this,[this](QAbstractSocket::SocketError) { retry(); });
    deadline_.start(10000);
    setState(State::Connecting);
    if (socket_==peer) peer->open(profile_.endpoint);
}

void PushClient::requestActivation()
{
    if (!socket_ || state_!=State::Online || activeDevice_!=false) return;
    if (socket_->bytesToWrite()>maxMessage ||
        socket_->sendTextMessage(compact({{"messageType",8},{"operation","activate"}}))<=0)
        retry();
}

void PushClient::receive(const QString& text)
{
    const auto data=QJsonDocument::fromJson(text.toUtf8()).object();
    if (!socket_) return;
    if (state_==State::Connecting) {
        if (data["messageType"].toInt()!=6 || data["replyTo"].toInteger()!=1)
            return fail(QStringLiteral("推送验证失败"));
        if (!data["isSuccess"].toBool()) {
            if (data["reason"].toString()=="deviceInUse")
                return fail(QStringLiteral("设备名已被占用，请在用户中心更改"));
            return fail(QStringLiteral("推送验证失败"));
        }
        backoff_=1000;
        deadline_.start(45000);
        // Authentication alone does not tell us which device receives unaddressed pushes.
        if (data["active"].isBool()) activeDevice_=data["active"].toBool();
        heartbeat_.start(15000);
        setState(State::Online);
        return;
    }
    if (state_!=State::Online) return;
    if (data["messageType"].toInt()==7 && data["active"].isBool()) {
        const bool active=data["active"].toBool();
        if (active!=activeDevice_) {
            activeDevice_=active;
            emit stateChanged();
        }
        return;
    }
    if (data["messageType"].toInt()!=2) return;
    auto* peer=socket_;
    const auto serial=data["serial"].toInteger(-1);
    const auto op=data.value("operation");
    const auto value=data["data"].toString();
    QString error,reason;
    if (serial<0 || (!op.isUndefined() && op.toString()!="copy"))
        error=QStringLiteral("仅支持复制文本。");
    else if (!profile_.allowCopy) {
        reason="copyDisabled";
        error=QStringLiteral("未允许推送写入剪贴板。");
    } else if (value.isEmpty() || value.contains(QChar::Null))
        error=QStringLiteral("需要非空文本。");
    else if (!writeText(value)) {
        reason="clipboardBusy";
        error=QStringLiteral("剪贴板写入失败。");
    }
    if (socket_!=peer) return;
    if (peer->bytesToWrite()>maxMessage || peer->sendTextMessage(compact(
        {{"messageType",4},{"replyTo",serial},{"isSuccess",error.isEmpty()},{"message",error},{"reason",reason}}))<=0)
        retry();
}
} // namespace ap
