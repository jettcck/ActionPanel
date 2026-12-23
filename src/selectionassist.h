#pragma once

#include <QPoint>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QWidget>

class QPushButton;

namespace ap {

enum class SelectionContentKind {
    Text,
    Url,
    Email,
    FilePath,
};

SelectionContentKind classifySelectionContent(const QString& text);
QString selectionContentKindKey(SelectionContentKind kind);
QStringList selectionAssistActionIds(SelectionContentKind kind);

class SelectionAssistPopup : public QWidget {
    Q_OBJECT
public:
    explicit SelectionAssistPopup(QWidget* parent = nullptr);

    void showForSelection(const QString& text, const QPoint& globalPos);
    QString currentText() const { return text_; }
    SelectionContentKind currentKind() const { return kind_; }

signals:
    void copyRequested(const QString& text);
    void searchRequested(const QString& text);
    void translateRequested(const QString& text);
    void openTargetRequested(const QString& text);
    void revealRequested(const QString& text);
    void emailRequested(const QString& text);
    void runPanelRequested();

protected:
    bool event(QEvent* event) override;

private:
    QString text_;
    SelectionContentKind kind_ = SelectionContentKind::Text;
    QHash<QString, QPushButton*> buttons_;
};

} // namespace ap
