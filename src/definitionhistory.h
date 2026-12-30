#pragma once
#include <QDateTime>
#include <QJsonObject>
#include <QString>
#include <QVector>

namespace ap {

struct DefinitionEntry {
    QString path;
    QDateTime time;
    QString note;
    bool manual=false;
    bool expires=false;
};

class DefinitionHistory {
public:
    explicit DefinitionHistory(QString root);
    bool save(const QString& actionId,const QJsonObject& definition,bool manual,const QString& note,
              bool expires,QString& error,const QDateTime& now=QDateTime::currentDateTimeUtc()) const;
    QVector<DefinitionEntry> entries(const QString& actionId) const;
    bool load(const QString& actionId,const DefinitionEntry& entry,QJsonObject& definition,QString& error) const;
    void removeExpired(const QDateTime& now=QDateTime::currentDateTimeUtc()) const;
    static bool writeFile(const QString& path,const QJsonObject& definition,QString& error);
    static bool readFile(const QString& path,QJsonObject& definition,QString& error);
private:
    QString root_;
    QString directory(const QString& id) const;
};

} // namespace ap
