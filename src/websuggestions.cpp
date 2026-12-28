#include "websuggestions.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSet>
#include <optional>

namespace ap {
namespace {
constexpr int MaxBytes=256*1024;
struct Step {
    QString key;
    int index=-1; // Empty key with index -1 expands an array.
};

std::optional<QList<Step>> parsePath(const QString& path)
{
    if (path.size()>512) return {};
    static const QRegularExpression component(QStringLiteral(
        R"re((?:\.([\p{L}\p{N}_$-]+)|\[(?:([0-9]{1,7}|\*)|'([^'\x00-\x1f]+)'|"([^"\x00-\x1f]+)")\]))re"));
    qsizetype offset=path.startsWith('$') ? 1 : 0;
    QList<Step> steps;
    while (offset<path.size()) {
        auto m=component.match(path,offset,QRegularExpression::NormalMatch,QRegularExpression::AnchorAtOffsetMatchOption);
        if (!m.hasMatch() || steps.size()>=32) return {};
        const auto subscript=m.captured(2);
        steps.append(Step{m.captured(1)+m.captured(3)+m.captured(4),
                          subscript.isEmpty() || subscript=="*" ? -1 : subscript.toInt()});
        offset=m.capturedEnd();
    }
    return steps;
}

QJsonDocument decode(QByteArray data)
{
    if (data.startsWith("\xef\xbb\xbf")) data.remove(0,3);
    data=data.trimmed();
    if (!data.startsWith('[') && !data.startsWith('{')) {
        // Accept only a callback around a JSON value. Never evaluate script.
        const auto open=data.indexOf('(');
        if (open<=0 || open>128) return {};
        static const QRegularExpression callback(QStringLiteral(R"(^[a-zA-Z_$][\w$]*(?:\.[a-zA-Z_$][\w$]*)*\z)"));
        if (!callback.match(QString::fromLatin1(data.left(open).trimmed())).hasMatch()) return {};
        if (data.endsWith(';')) { data.chop(1); data=data.trimmed(); }
        if (!data.endsWith(')')) return {};
        data=data.mid(open+1,data.size()-open-2);
    }
    return QJsonDocument::fromJson(data);
}
} // namespace

bool validSuggestionPath(const QString& path)
{
    return parsePath(path).has_value();
}

QStringList extractSuggestions(QByteArray data,const QString& path,const QString& original)
{
    if (data.size()>MaxBytes) return {};
    const auto steps=parsePath(path);
    if (!steps) return {};
    const auto doc=decode(std::move(data));
    if (doc.isNull()) return {};
    QList<QJsonValue> nodes{doc.isArray() ? QJsonValue(doc.array()) : QJsonValue(doc.object())};
    for (const auto& step:*steps) {
        QList<QJsonValue> next;
        for (const auto& node:std::as_const(nodes)) {
            if (next.size()>=1024) break;
            if (!step.key.isEmpty()) next.append(node[step.key]);
            else if (step.index>=0) next.append(node[step.index]);
            else {
                const auto array=node.toArray();
                for (const auto& item:array) {
                    next.append(item);
                    if (next.size()>=1024) break;
                }
            }
        }
        nodes=std::move(next);
    }

    QStringList values;
    QSet<QString> seen{original.trimmed().toCaseFolded()};
    static const QRegularExpression controls(QStringLiteral(R"([\x00-\x1f\x7f])"));
    const auto add=[&](const QJsonValue& value) {
        if (!value.isString()) return;
        const auto text=value.toString().trimmed();
        if (text.isEmpty() || text.size()>512 || text.contains(controls)) return;
        const auto key=text.toCaseFolded();
        if (seen.contains(key)) return;
        seen.insert(key);
        values.append(text);
    };
    for (const auto& node:std::as_const(nodes)) {
        if (node.isArray()) {
            const auto items=node.toArray();
            for (const auto& item:items) {
                add(item);
                if (values.size()==10) break;
            }
        } else add(node);
        if (values.size()==10) break;
    }
    return values;
}

WebSuggestions::WebSuggestions(QObject* parent) : QObject(parent)
{
    debounce_.setSingleShot(true);
    debounce_.setInterval(180);
    connect(&debounce_,&QTimer::timeout,this,&WebSuggestions::fetch);
}

void WebSuggestions::cancel()
{
    debounce_.stop();
    url_.clear();
    path_.clear();
    term_.clear();
    values_.clear();
    if (pending_) {
        auto* old=pending_;
        pending_=nullptr; // abort() can emit finished synchronously.
        old->abort();
    }
}

void WebSuggestions::schedule(const QUrl& url,const QString& path,const QString& term)
{
    // A local index refresh can repeat the same query while a reply is pending.
    if (url_==url && path_==path && term_==term) return;
    cancel();
    if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() ||
        (url.scheme()!="http" && url.scheme()!="https") || term.isEmpty()) return;
    url_=url;
    path_=path;
    term_=term;
    debounce_.start();
}

void WebSuggestions::fetch()
{
    if (!network_) network_=new QNetworkAccessManager(this);
    QNetworkRequest request(url_);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::SameOriginRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute,QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute,QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute,QNetworkRequest::Manual);
    auto* reply=network_->get(request);
    pending_=reply;
    reply->setReadBufferSize(MaxBytes+1);
    connect(reply,&QNetworkReply::readyRead,reply,[reply] {
        if (reply->bytesAvailable()>MaxBytes) reply->abort();
    });
    QTimer::singleShot(3000,reply,[reply] { if (reply->isRunning()) reply->abort(); });
    connect(reply,&QNetworkReply::finished,this,[this,reply] {
        reply->deleteLater();
        if (pending_!=reply) return;
        pending_=nullptr;
        if (reply->error()!=QNetworkReply::NoError || reply->bytesAvailable()>MaxBytes ||
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()!=200) return;
        values_=extractSuggestions(reply->readAll(),path_,term_);
        if (!values_.isEmpty()) emit ready();
    });
}
} // namespace ap
