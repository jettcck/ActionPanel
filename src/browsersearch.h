#pragma once
#include <QLocalServer>
#include <QLocalSocket>
#include <QMap>
#include <QSet>
#include <QTimer>
#include <QJsonObject>
#include <QImage>

namespace ap {
struct BrowserHit {
    QString source, browser, title, url, folder;
    int peer=0, tab=-1;
    qint64 lastVisitMs=0;
    QImage siteIcon;
};

class BrowserSearch final : public QObject {
    Q_OBJECT
public:
    explicit BrowserSearch(QObject* parent=nullptr);
    ~BrowserSearch() override;
    bool listen(const QString& name, const QString& hostPath);
    void search(const QString& text,const QStringList& sources,const QStringList& bookmarkBrowsers,
                int historyDays=0,const QStringList& excludedDomains={});
    void cancel();
    bool pending() const {return !waiting_.isEmpty();}
    bool timedOut() const {return timedOut_;}
    bool available(const QString& source) const;
    bool activate(const BrowserHit& hit);
    const QVector<BrowserHit>& hits() const {return hits_;}
    QStringList liveBookmarks() const {return liveBookmarks_;}
    QStringList bookmarksWithLiveQuery() const;
signals:
    void changed();
    void activationFinished(bool success,const QString& message);
private:
    struct Client {
        QLocalSocket* socket=nullptr;
        QString browser;
        QStringList allowed,requested;
        bool confirmsActivation=false;
    };
    void accept();
    void receive(int id,const QJsonObject& message);
    void dispatch();
    void finishActivation(bool success,const QString& message);
    QString hostPath_;
    QLocalServer server_;
    QMap<int,Client> clients_;
    QTimer delay_, timeout_, activationTimeout_;
    bool timedOut_=false;
    int activationPeer_=0;
    quint64 activationRequest_=0;
    int serial_=0;
    quint64 generation_=0;
    QStringList sources_,bookmarkBrowsers_,liveBookmarks_;
    QString text_;
    int historyDays_=0;
    QStringList excludedDomains_;
    QVector<BrowserHit> hits_;
    QSet<int> waiting_;
};
} // namespace ap
