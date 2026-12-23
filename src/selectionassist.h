#pragma once

#include <QPoint>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QWidget>
#include "platform.h"

class QPushButton;

namespace ap {

enum class SelectionContentKind {
    Text,
    Url,
    Email,
    FilePath,
    FileList,
    RichText,
    Image,
};

SelectionContentKind classifySelectionContent(const QString& text);
SelectionContentKind classifySelectionContent(const platform::SelectionCaptureResult& content);
QString selectionContentText(const platform::SelectionCaptureResult& content);
QString selectionContentKindKey(SelectionContentKind kind);
QStringList selectionAssistActionIds(SelectionContentKind kind);

class SelectionAssistPopup : public QWidget {
    Q_OBJECT
public:
    explicit SelectionAssistPopup(QWidget* parent = nullptr);

    void showForSelection(const QString& text, const QPoint& globalPos);
    void showForSelection(const platform::SelectionCaptureResult& content, const QPoint& globalPos);
    QString currentText() const { return text_; }
    QString currentHtml() const { return content_.html; }
    QList<QUrl> currentUrls() const { return content_.urls; }
    QImage currentImage() const { return content_.image; }
    SelectionContentKind currentKind() const { return kind_; }

signals:
    void copyRequested(const QString& text);
    void searchRequested(const QString& text);
    void translateRequested(const QString& text);
    void openTargetRequested(const QString& text);
    void revealRequested(const QString& text);
    void openFilesRequested(const QStringList& paths);
    void revealFilesRequested(const QStringList& paths);
    void emailRequested(const QString& text);
    void runPanelRequested();

protected:
    bool event(QEvent* event) override;

private:
    QString text_;
    platform::SelectionCaptureResult content_;
    SelectionContentKind kind_ = SelectionContentKind::Text;
    QHash<QString, QPushButton*> buttons_;
};

} // namespace ap
