#pragma once

#include <QDateTime>
#include <QDialog>
#include <QString>
#include <QVector>

class QLineEdit;
class QListWidget;

namespace ap {

struct ClipboardHistoryItem {
    QString id;
    QString text;
    QString sourceProcess;
    QDateTime capturedAt;
    bool pinned = false;
    bool operator==(const ClipboardHistoryItem&) const = default;
};

class ClipboardHistoryModel {
public:
    void record(const QString& text, const QString& sourceProcess = {});
    void togglePin(const QString& id);
    void remove(const QString& id);
    void clearUnpinned();
    const QVector<ClipboardHistoryItem>& items() const { return items_; }
    QVector<ClipboardHistoryItem> search(const QString& query) const;
    bool saveToFile(const QString& path) const;
    bool loadFromFile(const QString& path);

    static constexpr int MaxItems = 200;

private:
    QVector<ClipboardHistoryItem> items_;
};

class ClipboardHistoryWindow : public QDialog {
    Q_OBJECT
public:
    explicit ClipboardHistoryWindow(ClipboardHistoryModel* model, QWidget* parent = nullptr);
    void refreshList();

signals:
    void itemActivated(const QString& text);
    void modelChanged();

private:
    ClipboardHistoryModel* model_;
    QLineEdit* search_;
    QListWidget* list_;
};

} // namespace ap
