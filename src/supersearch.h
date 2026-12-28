#pragma once

#include "model.h"
#include <QDialog>
#include <QString>
#include <QStringList>
#include <QVector>

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QMenu;

namespace ap {

enum class SearchResultKind {
    Action,
    Calculator,
    Bookmark,
    LocalFile,
    SystemCommand,
    WebSearch,
    Url
};

struct SearchResultItem {
    SearchResultKind kind = SearchResultKind::Action;
    QString title;
    QString subtitle;
    QString payload;
    QString badge;
    int score = 0;
};

struct BookmarkEntry {
    QString name;
    QString url;
    QString source; // Chrome / Edge / Custom
};

struct LocalFileEntry {
    QString name;
    QString path;
    bool isDir = false;
};

class SuperSearchEngine {
public:
    static bool evaluateQuickCalc(const QString& input, QString& outFormatted, QString& outCopyValue);

    void reloadBookmarks(const QStringList& customPaths = {});
    void reloadLocalFiles(const QStringList& customRoots = {}, int maxEntries = 1200);

    const QVector<BookmarkEntry>& bookmarks() const { return bookmarks_; }
    const QVector<LocalFileEntry>& localFiles() const { return localFiles_; }

    QVector<SearchResultItem> search(const Document& doc, const QString& rawQuery, int maxResults = 16) const;

private:
    QVector<BookmarkEntry> bookmarks_;
    QVector<LocalFileEntry> localFiles_;
};

class SuperSearchWindow : public QDialog {
    Q_OBJECT
public:
    explicit SuperSearchWindow(QWidget* parent = nullptr);

    void setDocument(const Document& doc);
    void refreshIndexes();
    void presentCentered();
    SuperSearchEngine& engine() { return engine_; }

signals:
    void actionActivated(const QString& actionId);
    void actionParametersRequested(const QString& actionId, const QString& parameters);
    void floatActionRequested(const QString& actionId, const QPoint& globalPoint);
    void commandActivated(const QString& commandKey);
    void copyResultRequested(const QString& value);
    void openTargetRequested(const QString& target);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void changeEvent(QEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    void updateResults();
    void activateCurrent(bool keepOpen = false);
    void showResultMenu(int row, const QPoint& globalPoint);
    void selectNextGroup(bool backwards);
    QMenu* resultMenu_ = nullptr;
    QPushButton* pin_ = nullptr;
    bool keepAfterMiddleClick_ = false;
    int middleRow_ = -1;
    void cancelActionDrag();
    void rememberQuery(const QString& query);
    void browseHistory(int direction);
    void copySelection(bool file);
    void showHints(bool show);
    QStringList history_;
    QString historyDraft_;
    int historyIndex_ = -1;
    bool showingHints_ = false;
    void beginParameters(int row);
    void leaveParameters();
    QPushButton* parameterTag_ = nullptr;
    QString parameterAction_;
    QString previousQuery_;
    QString defaultPlaceholder_;
    QString defaultFooter_;
    int actionPressRow_ = -1;
    QPoint actionPressPoint_;
    QLabel* dragPreview_ = nullptr;

    Document document_;
    SuperSearchEngine engine_;
    QLineEdit* input_ = nullptr;
    QListWidget* results_ = nullptr;
    QLabel* footer_ = nullptr;
    QVector<SearchResultItem> currentResults_;
    bool indexed_ = false;
};

} // namespace ap
