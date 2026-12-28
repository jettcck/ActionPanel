#pragma once
#include <QLocalServer>
#include <QLocalSocket>
#include <QMap>
#include <QSet>
#include <QTimer>
#include <QJsonObject>

namespace ap {
struct BrowserHit {
    QString source, browser, title, url, folder;
    int peer=0, tab=-1;
};

class BrowserSearch final : public QObject {
    Q_OBJECT
public:
    explicit BrowserSearch(QObject* parent=nullptr);
    ~BrowserSearch() override;
    bool listen(const QString& name, const QString& hostPath);
    void search(const QString& text,const QStringList& sources,const QStringList& bookmarkBrowsers);
    void cancel();
    bool pending() const {return !waiting_.isEmpty();}
    bool available(const QString& source) const;
    bool activate(const BrowserHit& hit);
    const QVector<BrowserHit>& hits() const {return hits_;}
    QStringList liveBookmarks() const {return liveBookmarks_;}
signals:
    void changed();
    void activationFailed();
private:
    struct Client {
        QLocalSocket* socket=nullptr;
        QString browser;
        QStringList allowed,requested;
    };
    void accept();
    void receive(int id,const QJsonObject& message);
    void dispatch();
    QString hostPath_;
    QLocalServer server_;
    QMap<int,Client> clients_;
    QTimer delay_, timeout_;
    int serial_=0;
    quint64 generation_=0;
    QStringList sources_,bookmarkBrowsers_,liveBookmarks_;
    QString text_;
    QVector<BrowserHit> hits_;
    QSet<int> waiting_;
};
} // namespace ap
