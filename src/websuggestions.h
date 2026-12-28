#pragma once

#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;

namespace ap {
bool validSuggestionPath(const QString& path);
QStringList extractSuggestions(QByteArray data,const QString& path,const QString& original);

class WebSuggestions final : public QObject {
    Q_OBJECT
public:
    explicit WebSuggestions(QObject* parent);
    void cancel();
    void schedule(const QUrl& url,const QString& path,const QString& term);
    const QStringList& values() const { return values_; }

signals:
    void ready();

private:
    void fetch();
    QNetworkAccessManager* network_=nullptr;
    QNetworkReply* pending_=nullptr;
    QTimer debounce_;
    QUrl url_;
    QString path_,term_;
    QStringList values_;
};
} // namespace ap
