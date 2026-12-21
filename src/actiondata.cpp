#include "actiondata.h"
#include "actionadornment.h"
#include "variablestate.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLockFile>
#include <QSaveFile>
#include <QUuid>

namespace ap {
ActionDataStore::ActionDataStore(QString directory):directory_(std::move(directory)){}
QString ActionDataStore::statePath(const QString& actionId) const
{return VariableStateStore(directory_).filePath(actionId);}
bool ActionDataStore::clear(const QString& actionId,QString& error,bool* stateRemoved) const
{
    error.clear();if(stateRemoved)*stateRemoved=false;
    if(directory_.isEmpty()||actionId.isEmpty()){error=QStringLiteral("动作数据目录或动作 ID 为空。");return false;}
    if(!QDir().mkpath(directory_)){error=QStringLiteral("创建动作数据目录失败。");return false;}
    const auto state=statePath(actionId),adorn=AdornmentStore(directory_).filePath();
    QLockFile stateLock(state+".lock"),adornLock(adorn+".lock");
    if(!stateLock.tryLock(1000)||!adornLock.tryLock(1000)){error=QStringLiteral("动作数据正被其他实例使用。");return false;}
    QFile stateFile(state);if(stateFile.exists()&&!QFileInfo(state).isFile()){error=QStringLiteral("动作状态路径不是文件。");return false;}
    QJsonObject data;QFile adornFile(adorn);
    if(adornFile.exists()){
        if(!adornFile.open(QIODevice::ReadOnly)){error=adornFile.errorString();return false;}
        if(adornFile.size()>8*1024*1024){error=QStringLiteral("动作修饰文件超过 8 MB。");return false;}
        QJsonParseError parse;const auto doc=QJsonDocument::fromJson(adornFile.readAll(),&parse);adornFile.close();
        if(parse.error!=QJsonParseError::NoError||!doc.isObject()){error=QStringLiteral("动作修饰文件格式无效；动作数据保留。");return false;}
        data=doc.object();
    }
    const bool hasAdornment=data.contains(actionId);data.remove(actionId);
    QSaveFile replacement(adorn);
    if(hasAdornment){
        const auto bytes=QJsonDocument(data).toJson(QJsonDocument::Indented);
        if(!replacement.open(QIODevice::WriteOnly)||replacement.write(bytes)!=bytes.size()){error=replacement.errorString();return false;}
    }
    QString staged;
    if(stateFile.exists()){
        staged=state+".clearing-"+QUuid::createUuid().toString(QUuid::WithoutBraces);
        if(!stateFile.rename(staged)){error=stateFile.errorString();return false;}
    }
    if(hasAdornment&&!replacement.commit()){
        error=replacement.errorString();
        if(!staged.isEmpty()&&!QFile::rename(staged,state)){if(stateRemoved)*stateRemoved=true;error+=QStringLiteral("；状态还原失败，保留于 %1").arg(staged);}
        return false;
    }
    if(stateRemoved)*stateRemoved=true;
    if(!staged.isEmpty()&&!QFile::remove(staged)){
        error=QStringLiteral("动作数据已清除，但旧状态临时文件未移除：%1").arg(staged);return false;
    }
    return true;
}
}
