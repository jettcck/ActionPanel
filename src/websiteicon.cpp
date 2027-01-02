#include "websiteicon.h"
#include "actionicon.h"
#include <QMimeData>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QStringConverter>
#include <QTextDocumentFragment>
#include <QTimer>

namespace ap {
namespace {
constexpr int PageLimit=512*1024;
constexpr int IconLimit=512*1024;
constexpr int TimeoutMs=12000;

bool webAddress(const QUrl& url)
{
    return url.isValid() && !url.host().isEmpty() && url.userInfo().isEmpty() &&
           (url.scheme()=="http" || url.scheme()=="https") && url.port(1)>0 &&
           url.toEncoded().size()<=4096;
}

bool related(const QUrl& from,const QUrl& to)
{
    if(!webAddress(to))return false;
    const auto root=[](QString host){
        if(host.startsWith("www."))host.remove(0,4);
        return host;
    };
    if(root(from.host())!=root(to.host()))return false;
    if(from.scheme()==to.scheme())return from.port(from.scheme()=="http"?80:443)==to.port(to.scheme()=="http"?80:443);
    return from.scheme()=="http" && to.scheme()=="https" && from.port(80)==80 && to.port(443)==443;
}

QString plain(QString text)
{
    // Only decode character entities. Never interpret tags as a document.
    text.replace('<',"&lt;");text.replace('>',"&gt;");
    return QTextDocumentFragment::fromHtml(text).toPlainText().simplified();
}

QString pageText(const QByteArray& data,const QByteArray& type)
{
    static const QRegularExpression charset(QStringLiteral(R"(charset\s*=\s*["']?([a-z0-9_-]+))"),
        QRegularExpression::CaseInsensitiveOption);
    const auto hint=charset.match(QString::fromLatin1(type)+" "+QString::fromLatin1(data.left(2048))).captured(1).toLatin1();
    if(!hint.isEmpty()){
        QStringDecoder decoder(hint.constData());
        if(decoder.isValid())return decoder.decode(data);
    }
    return QString::fromUtf8(data);
}

QString tagValue(const QString& input,const QString& key)
{
    static const QRegularExpression attrs(QStringLiteral(R"re(([\w-]+)\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s"'<>]+)))re"));
    auto it=attrs.globalMatch(input);
    while(it.hasNext()){
        const auto attr=it.next();
        if(attr.captured(1).compare(key,Qt::CaseInsensitive))continue;
        for(int i=2;i<=4;++i)if(attr.hasCaptured(i))return attr.captured(i).replace("&amp;","&").trimmed();
    }
    return {};
}
} // namespace

WebsiteIcon::WebsiteIcon(QObject* parent):QObject(parent),network_(new QNetworkAccessManager(this))
{
    network_->setAutoDeleteReplies(true);
}

bool WebsiteIcon::accepts(const QString& address)
{
    const auto value=address.trimmed();
    return !value.isEmpty() && value.size()<=4096 && !value.contains(QChar::Null) &&
           !value.contains('{') && !value.contains('}') && webAddress(QUrl(value,QUrl::StrictMode));
}

void WebsiteIcon::cancel()
{
    ++generation_;
    candidates_.clear();title_.clear();
    if(auto* old=reply_){
        reply_=nullptr;
        old->disconnect(this);old->abort();
    }
}

void WebsiteIcon::complete(const QString& icon,const QString& error)
{
    const auto title=title_;
    cancel();
    emit finished(icon,title,error);
}

void WebsiteIcon::fetch(const QString& address)
{
    cancel();
    if(!accepts(address)){
        complete({},QStringLiteral("请输入完整的 HTTP 或 HTTPS 网址。"));
        return;
    }
    QTimer::singleShot(TimeoutMs,this,[this,serial=generation_]{
        if(serial==generation_)complete({},QStringLiteral("获取网站图标超时。"));
    });
    request(QUrl(address.trimmed(),QUrl::StrictMode).adjusted(QUrl::RemoveFragment),true);
}

void WebsiteIcon::request(const QUrl& url,bool page,int redirects)
{
    QNetworkRequest query(url);
    query.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    query.setAttribute(QNetworkRequest::CookieLoadControlAttribute,QNetworkRequest::Manual);
    query.setAttribute(QNetworkRequest::CookieSaveControlAttribute,QNetworkRequest::Manual);
    query.setAttribute(QNetworkRequest::AuthenticationReuseAttribute,QNetworkRequest::Manual);
    query.setRawHeader("Accept",page?"text/html, application/xhtml+xml":"image/png, image/x-icon, image/svg+xml, image/*");
    query.setRawHeader("Accept-Encoding","identity");
    query.setTransferTimeout(6000);
    auto* reply=network_->get(query);
    reply_=reply;
    const int limit=page?PageLimit:IconLimit;
    reply->setReadBufferSize(limit+1);
    connect(reply,&QNetworkReply::readyRead,this,[reply,limit,page]{
        if(reply->bytesAvailable()>limit){
            if(page)reply->setProperty("pageHead",reply->read(limit));
            reply->abort();
        }
    });
    connect(reply,&QNetworkReply::finished,this,[this,url,page,redirects,reply,limit,serial=generation_]{
        if(serial!=generation_ || reply_!=reply)return;
        reply_=nullptr;
        const int status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if(300<=status && status<400 && redirects<3){
            const auto target=reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
            const auto redirected=url.resolved(target).adjusted(QUrl::RemoveFragment);
            if(!target.isEmpty() && related(url,redirected) && url!=redirected){
                request(redirected,page,redirects+1);
                return;
            }
        }
        const bool okay=reply->error()==QNetworkReply::NoError && status>=200 && status<300 && reply->bytesAvailable()<=limit;
        const auto bytes=okay?reply->read(limit+1):QByteArray();
        const auto type=reply->rawHeader("Content-Type").toLower();
        if(page){
            parse(url,okay?bytes:reply->property("pageHead").toByteArray(),type);
            return;
        }
        if(!bytes.isEmpty() && bytes.size()<=limit){
            const auto head=bytes.trimmed().left(100);
            const bool svg=type.startsWith("image/svg+xml") || head.startsWith("<svg") || head.startsWith("<?xml");
            QMimeData data;
            data.setData(svg?"image/svg+xml":"image/png",bytes);
            QString error;
            const auto icon=pastedActionIcon(&data,error);
            if(!icon.isEmpty()){complete(icon,{});return;}
        }
        next();
    });
}

void WebsiteIcon::parse(const QUrl& url,const QByteArray& body,const QByteArray& contentType)
{
    auto text=pageText(body,contentType);
    static const QRegularExpression ignore(QStringLiteral(R"(<!--.*?-->|<(script|style)\b[^>]*>.*?</\1\s*>)"),
        QRegularExpression::CaseInsensitiveOption|QRegularExpression::DotMatchesEverythingOption);
    text.remove(ignore);
    const auto end=text.indexOf("</head",0,Qt::CaseInsensitive);
    if(end!=-1)text.truncate(end);
    static const QRegularExpression title(QStringLiteral(R"(<title\b[^>]*>([^<]{1,2048})</title\s*>)"),QRegularExpression::CaseInsensitiveOption);
    title_=plain(title.match(text).captured(1)).left(80);
    if(!title_.isEmpty() && title_.back().isHighSurrogate())title_.chop(1);
    static const QRegularExpression links(QStringLiteral(R"(<link\s+([^>]{1,4096})>)"),QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression spaces(QStringLiteral(R"(\s+)"));
    auto it=links.globalMatch(text);
    while(it.hasNext() && candidates_.size()<3){
        const auto entry=it.next().captured(1);
        const auto rel=tagValue(entry,"rel").toLower().split(spaces,Qt::SkipEmptyParts);
        if(!rel.contains("icon") && !rel.contains("apple-touch-icon"))continue;
        const auto href=tagValue(entry,"href");
        if(href.isEmpty())continue;
        const auto link=url.resolved(QUrl(href,QUrl::StrictMode)).adjusted(QUrl::RemoveFragment);
        if(related(url,link) && !candidates_.contains(link))candidates_.append(link);
    }
    const auto fallback=url.resolved(QUrl("/favicon.ico"));
    if(!candidates_.contains(fallback))candidates_.append(fallback);
    next();
}

void WebsiteIcon::next()
{
    if(candidates_.isEmpty()){complete({},QStringLiteral("未获取到可用的网站图标，已保留原设置。"));return;}
    request(candidates_.takeFirst(),false);
}
} // namespace ap
