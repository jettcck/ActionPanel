#pragma once
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QVector>

namespace ap {
struct SearchTrigger {
    QString prefix;
    QString condition;
    int priority=100; // Hundredths, 100 means 1.00
    bool operator==(const SearchTrigger&) const = default;
};

struct SearchExtension {
    bool enabled=true;
    bool global=false;
    int priority=100;
    int minimum=1;
    QString condition;
    QVector<SearchTrigger> triggers;
    bool indexPath=false;
    QString programFolders;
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
bool parseProgramFolders(const QString& text,QVector<QPair<QString,int>>& roots,QString& error);
bool validSearchExtension(const QString& key,const SearchExtension& settings,QString& error);
bool searchWordConflict(const SearchExtensions& settings,const QMap<QString,QString>& words,QString& error);
QJsonObject serializeSearchExtensions(const SearchExtensions& settings);
bool deserializeSearchExtensions(const QJsonValue& json,SearchExtensions& out,QString& error);
} // namespace ap
