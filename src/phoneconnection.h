#pragma once

#include <QDialog>
#include <QStringList>

class QLabel;
class QListWidget;
class QPushButton;

namespace ap {
class PhoneConnectionDialog final : public QDialog {
    Q_OBJECT
public:
    explicit PhoneConnectionDialog(QWidget* parent = nullptr);
    void setAddresses(const QStringList& addresses, const QString& current, bool choose = false);
    void showConnection(const QString& address, quint16 port, const QString& link, bool hasToken);
    QString displayedAddress() const { return displayedAddress_; }
signals:
    void addressChosen(const QString& address);
    void refreshRequested();
    void copyRequested();
private:
    void chooseRow(int row);
    void fitPage(const QSize& minimum, const QSize& preferred);
    bool eventFilter(QObject* watched, QEvent* event) override;
    QWidget *pickerPage_, *detailsPage_;
    QListWidget* addresses_;
    QLabel *addressHint_, *ip_, *port_, *token_, *code_, *hint_;
    QPushButton *confirm_, *copy_;
    QString displayedAddress_;
};
} // namespace ap
