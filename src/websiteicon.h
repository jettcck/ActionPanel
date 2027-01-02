#pragma once
#include <QObject>
#include <QUrl>
#include <QStringList>

class QNetworkAccessManager;
class QNetworkReply;

namespace ap {
class WebsiteIcon final : public QObject {
    Q_OBJECT
public:
    explicit WebsiteIcon(QObject* parent=nullptr);
    static bool accepts(const QString& address);
    void fetch(const QString& address);
    void cancel();
signals:
    void finished(const QString& icon,const QString& title,const QString& error);
private:
    void request(const QUrl& url,bool page,int redirects=0);
    void parse(const QUrl& url,const QByteArray& body,const QByteArray& contentType);
    void next();
    void complete(const QString& icon,const QString& error);
    QNetworkAccessManager* network_;
    QNetworkReply* reply_=nullptr;
    QList<QUrl> candidates_;
    QString title_;
    quint64 generation_=0;
};
}
