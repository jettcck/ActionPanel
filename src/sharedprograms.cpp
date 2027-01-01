#include "sharedprograms.h"
#include <QRegularExpression>
#include <QSet>
#include <QTextDocumentFragment>
#include <QUrlQuery>
#include <QUuid>
#include <utility>

namespace ap::shared {
namespace {
using Rx=QRegularExpression;
const QString site=QStringLiteral("https://getquicker.net");
const QString guidPattern=QStringLiteral("[a-fA-F0-9]{8}-(?:[a-fA-F0-9]{4}-){3}[a-fA-F0-9]{12}");

bool validId(const QString& id)
{
    static const Rx guid(Rx::anchoredPattern(guidPattern));
    return guid.match(id).hasMatch() && !QUuid(id).isNull();
}

QString plain(QString value,int length=512)
{
    // Strip elements before decoding text. Escaped markup remains inert text.
    static const Rx tag(QStringLiteral(R"(<[^<>]*>)"));
    value.remove(tag);
    value.replace('<',QStringLiteral("&lt;"));
    value.replace('>',QStringLiteral("&gt;"));
    if(value.contains('&'))value=QTextDocumentFragment::fromHtml(value).toPlainText();
    return value.simplified().left(length);
}

bool pageText(const QByteArray& bytes,QString& text,QString& error)
{
    error.clear();
    if(bytes.size()>maxPageBytes){
        error=QStringLiteral("共享库页面超过 2 MiB，已停止读取。");
        return false;
    }
    if(bytes.isEmpty() || !bytes.isValidUtf8() || bytes.contains('\0')){
        error=QStringLiteral("无法读取共享库页面，请稍后重试。");
        return false;
    }
    text=QString::fromUtf8(bytes);
    return true;
}

QString authorOf(const QString& row)
{
    static const Rx author(QStringLiteral(R"(<a\b[^>]*\bclass\s*=\s*['"][^'"]*\buser-link\b[^'"]*['"][^>]*>([^<]+))"),Rx::CaseInsensitiveOption);
    return plain(author.match(row).captured(1),96);
}

QString dateOf(const QString& row)
{
    static const Rx updated(QStringLiteral(R"(>\s*(\d{4}-\d\d-\d\d\s+\d\d:\d\d)\s*<)"));
    return updated.match(row).captured(1);
}

QString attribute(const QString& attributes,const QString& name)
{
    const Rx rx(QStringLiteral(R"((?:^|\s)%1\s*=\s*["']([^"']+)["'])").arg(name),Rx::CaseInsensitiveOption);
    return rx.match(attributes).captured(1);
}

bool hasNextPage(const QString& text,int page)
{
    static const Rx next(QStringLiteral(R"(<a\b([^>]*)>\s*下一页\s*</a>)"),Rx::CaseInsensitiveOption);
    const auto href=attribute(next.match(text).captured(1),"href");
    const auto url=QUrl(site).resolved(QUrl(plain(href,2048)));
    return url.host()=="getquicker.net" && url.path().compare("/Share/SubPrograms",Qt::CaseInsensitive)==0 &&
           QUrlQuery(url).queryItemValue("p").toInt()==page+1;
}
}

QUrl searchUrl(const QString& keyword,int page)
{
    const auto filter=keyword.trimmed();
    if(page<1 || page>10000 || filter.size()>maxQueryLength)return {};
    QUrl url(site+"/Share/SubPrograms");
    QUrlQuery query;
    if(!filter.isEmpty())query.addQueryItem("filter",QString::fromLatin1(QUrl::toPercentEncoding(filter)));
    if(page>1){
        query.addQueryItem("order","general");
        query.addQueryItem("p",QString::number(page));
    }
    url.setQuery(query);
    return url;
}

QUrl programUrl(const QString& id)
{
    if(!validId(id))return {};
    return QUrl(site+"/SubProgram?id="+id.toLower());
}

QString programId(const QUrl& url)
{
    if(!url.isValid() || url.scheme()!="https" || url.host()!="getquicker.net" ||
       url.port(443)!=443 || !url.userInfo().isEmpty() ||
       url.path().compare("/SubProgram",Qt::CaseInsensitive)!=0)return {};
    const auto ids=QUrlQuery(url).allQueryItemValues("id");
    return ids.size()==1 && validId(ids.first())?ids.first().toLower():QString{};
}

bool readPage(const QByteArray& content,int page,SharedProgramPage& result,QString& error)
{
    QString text;
    if(!pageText(content,text,error))return false;
    static const Rx rows(QStringLiteral(R"(<tr\b[^>]*>(.*?)</tr\s*>)"),Rx::DotMatchesEverythingOption|Rx::CaseInsensitiveOption);
    static const Rx links(QStringLiteral(R"(<a\b([^>]*)>([^<]*))"),Rx::CaseInsensitiveOption);
    static const Rx description(QStringLiteral(R"(<span\b[^>]*\bclass\s*=\s*["'][^"']*\bsubprogram-desc\b[^"']*["'][^>]*>(.*?)</span>)"),
                                Rx::CaseInsensitiveOption|Rx::DotMatchesEverythingOption);
    SharedProgramPage parsed;
    QSet<QString> seen;
    auto matches=rows.globalMatch(text);
    while(matches.hasNext() && parsed.entries.size()<100){
        const auto row=matches.next().captured(1);
        if(!row.contains("subprogram-title"))continue;
        auto anchors=links.globalMatch(row);
        while(anchors.hasNext()){
            const auto anchor=anchors.next();
            const auto attributes=anchor.captured(1);
            if(!attribute(attributes,"class").simplified().split(' ').contains("subprogram-title"))continue;
            const auto href=plain(attribute(attributes,"href"),2048);
            const auto id=programId(QUrl(site).resolved(QUrl(href)));
            const auto title=plain(anchor.captured(2),256);
            if(id.isEmpty() || seen.contains(id) || title.isEmpty())break;
            seen.insert(id);
            SharedProgram item;
            item.id=id;
            item.title=title;
            item.author=authorOf(row);
            item.updated=dateOf(row);
            item.description=plain(description.match(row).captured(1));
            parsed.entries.append(std::move(item));
            break;
        }
    }
    if(parsed.entries.isEmpty() && (!text.contains(QStringLiteral("暂无符合条件的条目")) ||
                                       !text.contains("name=\"filter\""))){
        error=QStringLiteral("未识别共享库的查询结果，请检查网络或打开网站查看。");
        return false;
    }
    parsed.hasNext=!parsed.entries.isEmpty() && hasNextPage(text,page);
    result=std::move(parsed);
    return true;
}

bool readProgram(const QByteArray& content,const QString& id,SharedProgram& result,QString& error)
{
    QString text;
    if(!pageText(content,text,error))return false;
    static const Rx identity(QStringLiteral(R"(\bdata-copy\s*=\s*["']([^"']+/subprogram\?id=[^"']+)["'])"),Rx::CaseInsensitiveOption);
    static const Rx heading(QStringLiteral(R"(<h4\b[^>]*>([^<]+))"),Rx::CaseInsensitiveOption);
    static const Rx description(QStringLiteral(R"(<div\b[^>]*title=["']说明["'][^>]*>(.*?)</div>)"),
                                Rx::CaseInsensitiveOption|Rx::DotMatchesEverythingOption);
    const auto identityMatch=identity.match(text);
    const auto title=plain(heading.match(text,identityMatch.capturedEnd()).captured(1),256);
    const auto begin=text.indexOf(QStringLiteral("子程序的参数"),identityMatch.capturedEnd());
    const auto end=text.indexOf("</section>",begin,Qt::CaseInsensitive);
    if(!validId(id) || !identityMatch.hasMatch() || programId(QUrl(identityMatch.captured(1)))!=id.toLower() ||
       title.isEmpty() || begin<0 || end<0){
        error=QStringLiteral("未找到对应的公开子程序或参数信息。");
        return false;
    }
    SharedProgram item;
    item.id=id.toLower();
    item.title=title;
    item.description=plain(description.match(text).captured(1),2048);
    const auto profile=text.mid(identityMatch.capturedEnd(),begin-identityMatch.capturedEnd());
    item.author=authorOf(profile);
    item.updated=dateOf(profile);
    const auto section=text.mid(begin,end-begin);
    static const Rx parameters(QStringLiteral(R"(<i\b[^>]*\bfa-arrow-(to|from)-right\b[^>]*></i>\s*([^<]*)<span\b[^>]*>(.*?)</span>\s*<span\b[^>]*>([^<]+)</span>)"),
                               Rx::CaseInsensitiveOption|Rx::DotMatchesEverythingOption);
    auto matches=parameters.globalMatch(section);
    while(matches.hasNext() && item.parameters.size()<200){
        const auto match=matches.next();
        const auto name=plain(match.captured(2),160);
        if(name.isEmpty())continue;
        item.parameters.append({name,plain(match.captured(4),64),plain(match.captured(3),1024),
                                match.captured(1).compare("from",Qt::CaseInsensitive)==0});
    }
    if(section.count("fa-arrow-")!=item.parameters.size() ||
       (!section.contains(QStringLiteral("输入")) && !section.contains(QStringLiteral("输出")))){
        error=QStringLiteral("未能完整读取参数，请打开子程序网页查看。");
        return false;
    }
    item.hasDetails=true;
    result=std::move(item);
    return true;
}
}
