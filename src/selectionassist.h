#pragma once

#include <QPoint>
#include <QString>
#include <QWidget>

namespace ap {

class SelectionAssistPopup : public QWidget {
    Q_OBJECT
public:
    explicit SelectionAssistPopup(QWidget* parent = nullptr);

    void showForSelection(const QString& text, const QPoint& globalPos);
    QString currentText() const { return text_; }

signals:
    void copyRequested(const QString& text);
    void searchRequested(const QString& text);
    void translateRequested(const QString& text);
    void openTargetRequested(const QString& text);
    void runPanelRequested();

protected:
    bool event(QEvent* event) override;

private:
    QString text_;
};

} // namespace ap
