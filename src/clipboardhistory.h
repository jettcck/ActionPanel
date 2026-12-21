#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QDialog>
#include <QImage>
#include <QString>
#include <QStringList>
#include <QVector>

class QComboBox;
class QLineEdit;
class QListWidget;
class QMimeData;

namespace ap {

enum class ClipboardItemKind {
    Text = 0,
    Image = 1,
    Files = 2
};

struct ClipboardHistoryItem {
    QString id;
    ClipboardItemKind kind = ClipboardItemKind::Text;
    QString text;
    QByteArray imagePng;
    QString imageHash;
    QStringList files;
    QString sourceProcess;
    QDateTime capturedAt;
    bool pinned = false;
    bool operator==(const ClipboardHistoryItem&) const = default;
};

class ClipboardHistoryModel {
public:
    void setExcludedProcesses(const QString& semicolonList);
    QString excludedProcessesString() const;
    bool isProcessExcluded(const QString& sourceProcess) const;
    static bool isMimeDataSensitive(const QMimeData* mime);

    void record(const QString& text, const QString& sourceProcess = {});
    void recordImage(const QImage& image, const QString& sourceProcess = {});
    void recordFiles(const QStringList& files, const QString& sourceProcess = {});
    bool recordFromMime(const QMimeData* mime, const QString& sourceProcess = {});

    void togglePin(const QString& id);
    void remove(const QString& id);
    void clearUnpinned();
    const QVector<ClipboardHistoryItem>& items() const { return items_; }
    QVector<ClipboardHistoryItem> search(const QString& query, int kindFilter = -1) const;
    bool saveToFile(const QString& path) const;
    bool loadFromFile(const QString& path);

    static constexpr int MaxItems = 200;
    static constexpr int MaxImageBytes = 4 * 1024 * 1024; // 4 MB cap per PNG entry

private:
    void trimOverflow();
    QVector<ClipboardHistoryItem> items_;
    QStringList excludedProcesses_{
        QStringLiteral("keepass"),
        QStringLiteral("keepassxc"),
        QStringLiteral("1password"),
        QStringLiteral("bitwarden"),
        QStringLiteral("enpass"),
        QStringLiteral("lastpass")
    };
};

class ClipboardHistoryWindow : public QDialog {
    Q_OBJECT
public:
    explicit ClipboardHistoryWindow(ClipboardHistoryModel* model, QWidget* parent = nullptr);
    void refreshList();
    static void restoreItemToClipboard(const ClipboardHistoryItem& item);

signals:
    void itemActivated(const QString& text);
    void itemRestored(const ap::ClipboardHistoryItem& item);
    void modelChanged();

private:
    ClipboardHistoryModel* model_;
    QLineEdit* search_;
    QComboBox* kindFilter_;
    QListWidget* list_;
};

} // namespace ap
