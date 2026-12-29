#pragma once
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QVector>
#include <QSet>
#include <QStringList>

namespace ap {
struct SearchTrigger {
    QString prefix;
    QString condition;
    int priority=100; // Hundredths, 100 means 1.00
    bool operator==(const SearchTrigger&) const = default;
};

struct WebEngine {
    QString name, keyword, pattern;
    QString suggestUrl, suggestPath;
    bool operator==(const WebEngine&) const = default;
};
const QVector<WebEngine>& webEngineCatalog();
bool validWebEngine(const WebEngine& engine,QString& error);

struct SearchExtension {
    bool enabled=true;
    bool global=false;
    int priority=100;
    int minimum=1;
    QString condition;
    QVector<SearchTrigger> triggers;
    bool indexPath=false;
    QString programFolders;
    QString indexFolders;
    QString excludedFolders = QStringLiteral(".git;.svn;node_modules;tmp;obj");
    bool includeFolders=true;
    QString fileTypes = QStringLiteral("*");
    QString snippetFile;
    QStringList additionalSnippetFiles;
    QStringList snippetPaths() const {
        auto paths=additionalSnippetFiles;
        if (!snippetFile.isEmpty()) paths.prepend(snippetFile);
        return paths;
    }
    bool runCommand=true;
    bool openWebsite=false;
    QString extraCommands;
    QVector<WebEngine> engines;
    QString everythingExclusions=QStringLiteral("\\WinSxS\\\n\\$Recycle.Bin\\\nC:\\Windows\\Prefetch\\");
    bool everythingNewest=false;
    bool readBookmarkFiles=true;
    QString bookmarkBrowsers=QStringLiteral("chrome\nmsedge\nbrave");
    QString historyExclusions;
    bool operator==(const SearchExtension&) const = default;
};

struct SearchSource {
    QString key, title, description;
    SearchExtension defaults;
};

using SearchExtensions=QMap<QString,SearchExtension>;
const QVector<SearchSource>& searchSources();
SearchExtensions defaultSearchExtensions();
QString visibleTrigger(QString value);
struct FileIndexFilter {
    QStringList roots;
    QSet<QString> excluded;
    QSet<QString> suffixes;
    bool allFiles=false;
    bool folders=false;
};
struct SearchOperation {
    QString icon, title, target;
};
struct BookmarkFile {
    QString path,source;
};
bool parseBookmarkFiles(const QString& text,const QString& localAppData,QVector<BookmarkFile>& files,QString& error);
bool parseSearchOperations(const QString& text,QVector<SearchOperation>& out,QString& error);
bool parseFileIndex(const SearchExtension& settings,FileIndexFilter& filter,QString& error);
bool parseProgramFolders(const QString& text,QVector<QPair<QString,int>>& roots,QString& error);
// Zero means recent fuzzy matching, -1 means invalid.
int historySearchDays(const QString& condition);
QStringList historyDomainFilters(const QString& text);
bool validSearchExtension(const QString& key,const SearchExtension& settings,QString& error);
bool searchWordConflict(const SearchExtensions& settings,const QMap<QString,QString>& words,QString& error);
QJsonObject serializeSearchExtensions(const SearchExtensions& settings);
bool deserializeSearchExtensions(const QJsonValue& json,SearchExtensions& out,QString& error);
} // namespace ap
