#pragma once

#include "model.h"
#include "browsersearch.h"
#include "platform.h"
#include "automationtriggers.h"
#include <QPointer>
#include <QDialog>
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVector>
#include <atomic>
#include <climits>
#include <memory>

class QActionGroup;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QMenu;
class QTabBar;

namespace ap {
class WebSuggestions;
class SearchHintOverlay;

enum class SearchResultKind {
    Action,
    Calculator,
    Snippet,
    TextCommand,
    Bookmark,
    BrowserTab,
    BrowserHistory,
    LocalFile,
    SystemCommand,
    WindowsSetting,
    OpenWindow,
    DefaultCommand,
    DefaultOperation,
    DefaultAction,
    WebSearch,
    Url,
    Realtime,
    ManualTopic,
    DictionaryEntry
};

struct SearchMenuItem {
    QString title;
    QString description;
    QString data;
    QString icon;
    bool separator = false;
    QVector<SearchMenuItem> children;
};

struct SearchFileDetails {
    qint64 bytes = -1;
    QDateTime modified;
    bool folder = false;
};

struct SearchResultItem {
    SearchResultKind kind = SearchResultKind::Action;
    QString title;
    QString subtitle;
    QString payload;
    QString badge;
    int score = 0;
    QString operation;
    QString dataType;
    QString icon;
    QString secondaryIcon;
    bool noHide = false;
    QVector<SearchMenuItem> contextMenu;
    platform::Window window = 0;
    quint32 processId = 0;
    SearchFileDetails file;
    bool program = false;
    int recentRank = 0;
    qsizetype commandIndex = -1;
    quint64 commandRevision = 0;
    QString webKeyword;
    QString bookmarkFolder;
    bool everything=false;
    BrowserHit browserHit;
    QString browserGroup() const {
        switch (kind) {
        case SearchResultKind::BrowserTab: return QStringLiteral("浏览器标签");
        case SearchResultKind::BrowserHistory: return QStringLiteral("浏览器历史");
        case SearchResultKind::Bookmark: return QStringLiteral("浏览器书签");
        default: return {};
        }
    }
    // Score before integer rounding. Non-plugin rows use their original score.
    int weightedHundredths = -1;
    int baseHundredths() const { return weightedHundredths<0 ? score*100 : weightedHundredths; }
    qint64 rankingValue = 0;
    bool isDefaultOperation() const { return kind==SearchResultKind::DefaultOperation ||
        (kind==SearchResultKind::DefaultCommand && operation=="run"); }
    bool isPath() const { return kind == SearchResultKind::LocalFile ||
        (kind == SearchResultKind::Realtime && dataType == "path"); }
};

struct BookmarkEntry {
    BookmarkEntry() = default;
    BookmarkEntry(QString name,QString url,QString source,QString folder={});
    QString name;
    QString url;
    QString source; // Chrome / Edge / Custom
    QString folder;
    QString nameInitials, folderInitials;
};

struct SearchSettingsEntry {
    QString title;
    QString identifier;
    QString description;
};

struct LocalFileEntry {
    QString name;
    QString path;
    bool isDir = false;
    QString initials;
    SearchFileDetails details;
};

struct SearchSnippet {
    QString title;
    QString body;
    QString initials;
    QString description;
    QString sourceName;
};

class SuperSearchEngine {
public:
    static bool evaluateQuickCalc(const QString& input, QString& outFormatted, QString& outCopyValue);

    static QVector<SearchResultItem> parseRealtimeResults(const QString& result, QString& error);
    void setTextCommandSource(AutomationTriggerEngine* source,const QString& process);
    bool resolveTextCommand(const SearchResultItem& item,const QString& term,TextCommandMatch& match) const;
    void setUsageFile(const QString& path);
    bool recordUse(SearchResultKind kind,const QString& payload);
    bool clearUsage();
    void setRecentActions(const QStringList& edited, const QStringList& added)
    { editedIds_ = edited; addedIds_ = added; }
    void setSettingsPages(const QVector<SearchSettingsEntry>& pages) { settingsPages_ = pages; }
    void setSnippets(QVector<SearchSnippet> rows) { snippets_=std::move(rows); }
    static QVector<BookmarkEntry> scanBookmarks(const QVector<BookmarkFile>& files);
    void setBrowserHits(const QVector<BrowserHit>& hits,const QStringList& liveBookmarks)
    { browserHits_=hits; liveBookmarks_=liveBookmarks; }
    void setBookmarks(QVector<BookmarkEntry> rows) { bookmarks_=std::move(rows); }
    void reloadBookmarks(const QStringList& customPaths = {});
    void reloadLocalFiles(const QStringList& customRoots = {}, int maxEntries = 1200);

    static QVector<LocalFileEntry> scanFileIndex(const FileIndexFilter& filter,
                                                  const std::shared_ptr<std::atomic_bool>& cancelled={});
    void setIndexedFiles(QVector<LocalFileEntry> files) { indexedFiles_=std::move(files); }
    static QVector<LocalFileEntry> scanPrograms(const SearchExtension& config,const QStringList& startMenus,
                                                const QString& pathVariable);
    void setPrograms(QVector<LocalFileEntry> programs) { programs_=std::move(programs); }
    const QVector<BookmarkEntry>& bookmarks() const { return bookmarks_; }
    const QVector<LocalFileEntry>& localFiles() const { return localFiles_; }

    // The UI's visible row count is independent of the query result set.
    static constexpr int DefaultLimit=INT_MAX;
    QVector<SearchResultItem> search(const Document& doc, const QString& rawQuery, int maxResults = DefaultLimit,
                                     const QVector<LocalFileEntry>& everythingFiles = {},QString* lookupError=nullptr) const;

private:
    QPointer<AutomationTriggerEngine> textSource_;
    QString textProcess_;
    bool saveUsage() const;
    QString usageFile_;
    struct UsageEntry {
        QByteArray key;
        qint64 lastUsed = 0; // Unix seconds. Unknown for legacy records.
    };
    QList<UsageEntry> usage_;
    QStringList editedIds_;
    QStringList addedIds_;
    QVector<SearchSettingsEntry> settingsPages_;
    QVector<BookmarkEntry> bookmarks_;
    QVector<BrowserHit> browserHits_;
    QStringList liveBookmarks_;
    QVector<SearchSnippet> snippets_;
    QVector<LocalFileEntry> localFiles_, programs_;
    std::optional<QVector<LocalFileEntry>> indexedFiles_;
};

class SuperSearchWindow : public QDialog {
    Q_OBJECT
public:
    explicit SuperSearchWindow(QWidget* parent = nullptr);

    void setDocument(const Document& doc);
    void refreshIndexes();
    void presentCentered(const QString& preset = {});
    bool presentFromWorkflow(const QString& providerId,const QString& query,QString& error);
    void setPlacementFile(const QString& fileName);
    void resetPlacement();
    void setSnippetTargetAvailable(bool available) { snippetTargetAvailable_=available; }
    bool listenForBrowsers(const QString& name,const QString& hostPath) {return browsers_.listen(name,hostPath);}
    void setExplorerTarget(platform::Window target);
    void setEverythingInstance(const QString& instance);
    void setFileDialogTarget(const ap::platform::FileDialogTarget& target) { fileDialog_ = target; }
    void setRealtimeResults(quint64 generation, const QString& value, const QString& error = {});
    SuperSearchEngine& engine() { return engine_; }

signals:
    void searchSettingsRequested();
    void settingsPageRequested(const QString& identifier);
    void placementSaveFailed(const QString& reason);
    void actionActivated(const QString& actionId);
    void realtimeSearchRequested(const QString& actionId, const QString& query, quint64 generation);
    void realtimeSearchCancelled();
    void realtimeCallbackRequested(const QString& actionId, const QString& data);
    void realtimeInputRequested(ap::QuickActionType type, const QString& data);
    void actionParametersRequested(const QString& actionId, const QString& parameters);
    void floatActionRequested(const QString& actionId, const QPoint& globalPoint);
    void commandActivated(const QString& commandKey);
    void textCommandRequested(const ap::TextCommandMatch& match);
    void snippetPasteRequested(const QString& text);
    void copyResultRequested(const QString& value);
    void openTargetRequested(const QString& target);
    void revealFileRequested(const QString& path);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void changeEvent(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    enum class DragMode { None, Move, Resize };
    bool handleWindowDrag(QObject* watched, QEvent* event);
    void cancelWindowDrag();
    void presentSearch(const QString& preset,const Action* provider,bool preservePinned);
    void applyPlacement();
    bool storePlacement(int width, std::optional<QPoint> position);
    platform::FileDialogTarget fileDialog_;
    QString placementFile_;
    std::optional<QPoint> savedPosition_;
    int savedWidth_ = 640;
    DragMode windowDrag_ = DragMode::None;
    QRect startRect_;
    QPoint startPointer_;
    QMenu* windowMenu_ = nullptr;
    QMenu* scopeMenu_ = nullptr;
    QActionGroup* globalSearchEntries_ = nullptr;
    void refreshSearchScopes();
    void updateResults();
    void activateCurrent(bool keepOpen = false);
    void showResultMenu(int row, const QPoint& globalPoint);
    void addFileMenu(const SearchResultItem& item);
    void copyFileToClipboard(const QString& path, const QString& text = {});
    void selectNextGroup(bool backwards);
    QMenu* resultMenu_ = nullptr;
    QString deferredBrowserSource_;
    QPushButton* pin_ = nullptr;
    bool keepAfterMiddleClick_ = false;
    int resultPressRow_ = -1;
    Qt::MouseButton resultPressButton_ = Qt::NoButton;
    void cancelResultPress();
    void scheduleDeferredResults();
    void rememberQuery(const QString& query);
    void rememberResult(SearchResultKind kind,const QString& payload);
    void browseHistory(int direction);
    bool copySnippet(const QString& text);
    void copySelection(bool file);
    void showHints(bool show);
    void renderResults();
    void updateSuggestions();
    void showReadySuggestions();
    bool suggestionsReady_=false;
    WebSuggestions* suggestions_ = nullptr;
    void invalidateRealtime();
    void setSearchStatus(const QString& text);
    void showRealtimeMenu(const SearchResultItem& item, const QPoint& point);
    void activateRealtime(const SearchResultItem& item, bool keepOpen);
    QStringList history_;
    QString historyDraft_;
    int historyIndex_ = -1;
    bool showingHints_ = false;
    SearchHintOverlay* hints_ = nullptr;
    QPoint beforeHints_;
    void refreshPlaceholder();
    int hintKey() const;
    void fitResultRows();
    bool realtime_ = false;
    quint64 generation_ = 0;
    QTimer debounce_;
    QTimer deadline_;
    QString searchStatus_;
    QString rowStatus_;
    void beginParameters(int row);
    void selectParameterAction(const Action& action, const QString& previous, const QString& initial);
    bool selectActionWord(const QString& query);
    void leaveParameters();
    QPushButton* parameterTag_ = nullptr;
    QString parameterAction_;
    QString previousQuery_;
    QString defaultPlaceholder_;
    QString defaultFooter_;
    QPoint actionPressPoint_;
    QLabel* dragPreview_ = nullptr;

    Document document_;
    SuperSearchEngine engine_;
    QLineEdit* input_ = nullptr;
    QListWidget* results_ = nullptr;
    QLabel* footer_ = nullptr;
    using ResultGroup = QPair<SearchResultKind,bool>;
    static ResultGroup groupOf(const SearchResultItem& item);
    QTabBar* groups_ = nullptr;
    QVector<ResultGroup> groupKeys_;
    std::optional<ResultGroup> activeGroup_;
    QVector<SearchResultItem> allResults_;
    void selectGroup(int index);
    void displayGroup();
    bool displayingGroup_=false;
    bool resultChosen_=false;
    QVector<SearchResultItem> currentResults_;
    void applyOpeningIme();
    void restoreOpeningIme();
    bool addedLatinHint_=false;
    std::optional<bool> pendingIme_;
    std::optional<bool> previousIme_;
    quintptr imeContext_=0;
    quintptr imeLayout_=0;
    void refreshSnippets();
    quint64 snippetGeneration_=0;
    bool snippetTargetAvailable_=false;
    bool loadingSnippets_=false;
    QString snippetError_;
    BrowserSearch browsers_;
    std::optional<QString> activationInput_;
    void cancelBrowserSearch();
    void cancelEverything();
    void startEverything(const QString& term,const QString& condition,const SearchExtension& config);
    platform::Window explorerTarget_=0;
    QString everythingInstance_;
    QString everythingInput_, everythingError_;
    QVector<LocalFileEntry> everythingFiles_;
    std::shared_ptr<std::atomic_bool> everythingRequest_;
    void refreshFileIndex();
    void updateIndexedResults(const QString& source);
    std::shared_ptr<std::atomic_bool> fileScan_;
    void refreshBookmarks();
    quint64 bookmarkGeneration_=0;
    bool loadingBookmarks_=false;
    void refreshPrograms();
    quint64 programGeneration_=0;
    bool indexed_ = false;
};

} // namespace ap
