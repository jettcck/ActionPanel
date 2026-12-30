#include "definitionhistory.h"
#include "actionstore.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <algorithm>

namespace ap {
namespace {
QString folderName(const QString& id)
{
    return QString::fromLatin1(QCryptographicHash::hash(id.toUtf8(),QCryptographicHash::Sha256).toHex());
}

bool writeObject(const QString& path,const QJsonObject& object,QString& error)
{
    const auto bytes=QJsonDocument(object).toJson(QJsonDocument::Compact);
    if(bytes.size()>ActionStore::MaxBytes){
        error=QStringLiteral("动作定义超过 8 MB，未保存。");
        return false;
    }
    QSaveFile file(path);
    if(!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit()){
        error=file.errorString();
        return false;
    }
    error.clear();
    return true;
}

bool readObject(const QString& path,QJsonObject& object,QString& error)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)){error=file.errorString();return false;}
    const auto bytes=file.read(ActionStore::MaxBytes+1);
    if(bytes.size()>ActionStore::MaxBytes || file.error()!=QFileDevice::NoError){
        error=QStringLiteral("动作定义读取失败或超过 8 MB。");
        return false;
    }
    QJsonParseError parse;
    const auto json=QJsonDocument::fromJson(bytes,&parse);
    if(!json.isObject()){error=QStringLiteral("动作定义文件格式错误。");return false;}
    object=json.object();
    return true;
}

bool readEntry(const QFileInfo& file,DefinitionEntry& entry,QJsonObject& definition,QString& error)
{
    static const QRegularExpression name("^[0-9]{13}-[0-9a-f-]{36}[.]version[.]json$");
    if(!file.isFile() || file.isSymLink() || !name.match(file.fileName()).hasMatch())return false;
    QJsonObject record;
    if(!readObject(file.absoluteFilePath(),record,error) ||
       record.value("format")!="ActionPanel.History.1" || !record.value("manual").isBool() ||
       !record.value("expires").isBool() || !record.value("definition").isObject() ||
       !record.value("actionId").isString() || !record.value("note").isString() ||
       folderName(record.value("actionId").toString())!=file.dir().dirName())return false;
    const auto time=QDateTime::fromString(record.value("time").toString(),Qt::ISODateWithMs);
    if(!time.isValid() || time.toMSecsSinceEpoch()!=file.fileName().left(13).toLongLong())return false;
    entry={file.absoluteFilePath(),time,record.value("note").toString(),
           record.value("manual").toBool(),record.value("expires").toBool()};
    definition=record.value("definition").toObject();
    return true;
}
}

DefinitionHistory::DefinitionHistory(QString root):root_(std::move(root)){}

QString DefinitionHistory::directory(const QString& id) const
{
    return QDir(root_).filePath(folderName(id));
}

bool DefinitionHistory::writeFile(const QString& path,const QJsonObject& definition,QString& error)
{
    Action checked;
    return applyActionDefinition(checked,definition,error) && writeObject(path,definition,error);
}

bool DefinitionHistory::readFile(const QString& path,QJsonObject& definition,QString& error)
{
    QJsonObject next;
    Action checked;
    if(!readObject(path,next,error) || !applyActionDefinition(checked,next,error))return false;
    definition=next;
    return true;
}

bool DefinitionHistory::save(const QString& id,const QJsonObject& definition,bool manual,const QString& note,
                             bool expires,QString& error,const QDateTime& now) const
{
    if(root_.isEmpty() || id.isEmpty() || !now.isValid() || !QDir().mkpath(directory(id))){
        error=QStringLiteral("无法创建动作历史目录。");
        return false;
    }
    Action checked;
    if(!applyActionDefinition(checked,definition,error))return false;
    const auto filename=QString::number(now.toMSecsSinceEpoch())+"-"+newId()+".version.json";
    return writeObject(QDir(directory(id)).filePath(filename),
        {{"format","ActionPanel.History.1"},{"actionId",id},{"definition",definition},
         {"time",now.toUTC().toString(Qt::ISODateWithMs)},{"manual",manual},
         {"note",note},{"expires",!manual || expires}},error);
}

QVector<DefinitionEntry> DefinitionHistory::entries(const QString& id) const
{
    QVector<DefinitionEntry> list;
    if(root_.isEmpty() || id.isEmpty())return list;
    const auto files=QDir(directory(id)).entryInfoList({"*.version.json"},QDir::Files|QDir::NoSymLinks,QDir::Name|QDir::Reversed);
    for(const auto& file:files){
        DefinitionEntry entry;
        QJsonObject def;
        QString error;
        if(readEntry(file,entry,def,error))list.append(entry);
    }
    return list;
}

bool DefinitionHistory::load(const QString& id,const DefinitionEntry& entry,QJsonObject& definition,QString& error) const
{
    const QFileInfo file(entry.path);
    QJsonObject next;
    DefinitionEntry actual;
    Action checked;
    if(root_.isEmpty() || id.isEmpty() || file.absolutePath()!=QDir(directory(id)).absolutePath() ||
       !readEntry(file,actual,next,error) || entry.time!=actual.time){
        error=QStringLiteral("历史版本已移除或损坏。");
        return false;
    }
    if(!applyActionDefinition(checked,next,error))return false;
    definition=next;
    return true;
}

void DefinitionHistory::removeExpired(const QDateTime& now) const
{
    if(root_.isEmpty() || !now.isValid() || QFileInfo(root_).isSymLink() || QFileInfo(root_).isJunction())return;
    const QRegularExpression folder("^[0-9a-f]{64}$");
    const auto dirs=QDir(root_).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks);
    for(const auto& dir:dirs){
        if(dir.isJunction() || !folder.match(dir.fileName()).hasMatch())continue;
        const auto files=QDir(dir.absoluteFilePath()).entryInfoList({"*.version.json"},QDir::Files|QDir::NoSymLinks);
        for(const auto& file:files){
            if(file.fileName().left(13).toLongLong()>now.addDays(-3).toMSecsSinceEpoch())continue;
            DefinitionEntry entry;
            QJsonObject def;
            QString error;
            Action checked;
            if(readEntry(file,entry,def,error) && entry.expires && entry.time.addDays(entry.manual?30:3)<=now &&
               applyActionDefinition(checked,def,error))QFile::remove(file.absoluteFilePath());
        }
    }
}
} // namespace ap
