#pragma once

#include <QDialog>
#include <QVector>
#include <functional>

class QLabel;
class QPlainTextEdit;

namespace ap {
class KeyboardStatusDialog final : public QDialog {
    Q_OBJECT
public:
    using ReadKeys = std::function<QVector<quint16>()>;
    using ReleaseKeys = std::function<bool(const QVector<quint16>&)>;
    KeyboardStatusDialog(QWidget* parent, ReadKeys read, ReleaseKeys release);
signals:
    void resetRequested();
protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
private:
    void refresh();
    ReadKeys read_;
    ReleaseKeys release_;
    QVector<quint16> detected_;
    QLabel *summary_, *result_;
    QPlainTextEdit* keys_;
};
}
