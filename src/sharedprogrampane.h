#pragma once
#include "sharedprograms.h"
#include <QIcon>
#include <QPointer>
#include <QWidget>
class QLabel;
class QLineEdit;
class QListWidget;
class QNetworkAccessManager;
class QNetworkReply;
class QPushButton;

namespace ap {
class SharedProgramPane final : public QWidget {
    Q_OBJECT
public:
    SharedProgramPane(QListWidget* list, const QIcon& icon, const QIcon& helpIcon,
                      QNetworkAccessManager* network=nullptr, QWidget* parent=nullptr);
    void openCurrent();
    void focusSearchFromClipboard();
protected:
    void hideEvent(QHideEvent* event) override;
private:
    void search(int page);
    void request(const QUrl& url, int page, const QString& id, bool showDetails);
    void cancel();
    void setMessage(const QString& text,bool error=false);
    void updateControls();
    void fill();
    void showMenu(const QPoint& point);
    void showParameters(const SharedProgram& program);
    void details(const QString& id);
    QPointer<QNetworkAccessManager> network_;
    QPointer<QNetworkReply> active_;
    QLineEdit* query_;
    QPushButton* submit_;
    QListWidget* list_;
    QLabel* status_;
    QPushButton* previous_;
    QPushButton* next_;
    QIcon icon_;
    QString keyword_;
    int page_ = 0;
    SharedProgramPage results_;
};
}
