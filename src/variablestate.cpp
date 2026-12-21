#include "variablestate.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLockFile>
#include <QSaveFile>
#include <QDebug>
#include <algorithm>
#include <functional>

namespace ap {
namespace {
constexpr qint64 MaximumStateBytes=8*1024*1024;
constexpr qint64 MaximumCacheBytes=64*1024*1024;
constexpr qsizetype MaximumCacheEntries=128;
constexpr int FlushDelayMs=2000;
void applyChanges(QJsonObject& state,const QJsonObject& changes)
{for(auto it=changes.constBegin();it!=changes.constEnd();++it){if(it.value().isNull())state.remove(it.key());else state.insert(it.key(),it.value());}}
bool hasState(const Action& action)
{return std::any_of(action.variables.cbegin(),action.variables.cend(),[](const Variable& variable){return variable.state;});}
bool readState(const QString& path,QJsonObject& state,QString& error)
{
    if(path.isEmpty()){error=QStringLiteral("状态存储目录未配置。");return false;}
    QFile file(path);if(!file.exists())return true;
    if(!file.open(QIODevice::ReadOnly)){error=file.errorString();return false;}
    if(file.size()>MaximumStateBytes){error=QStringLiteral("状态文件超过 8 MB。");return false;}
    QJsonParseError parse;const auto doc=QJsonDocument::fromJson(file.readAll(),&parse);
    if(parse.error!=QJsonParseError::NoError||!doc.isObject()){error=QStringLiteral("状态文件格式无效：%1").arg(parse.errorString());return false;}
    state=doc.object();for(auto it=state.begin();it!=state.end();++it)if(!it.value().isString()){
        error=QStringLiteral("状态文件的值必须为文本。");return false;
    }return true;
}
bool decodeState(const Variable& variable,const QString& text,QVariant& value,QString& error)
{
    value=text;
    if(variable.type==VariableType::List||variable.type==VariableType::Dictionary){
        QJsonParseError parse;const auto doc=QJsonDocument::fromJson(text.toUtf8(),&parse);
        if(parse.error!=QJsonParseError::NoError||(variable.type==VariableType::List?!doc.isArray():!doc.isObject())){
            error=QStringLiteral("变量 %1 的状态集合格式无效。").arg(variable.name);return false;
        }
        value=doc.toVariant();
    }
    if(variable.type==VariableType::Object){error=QStringLiteral("动态对象不支持作为状态使用。");return false;}
    return true;
}
QString encodeState(const Variable& variable,const QVariant& value)
{
    if(variable.type==VariableType::DateTime)return value.toDateTime().toString(Qt::ISODateWithMs);
    if(variable.type==VariableType::List||variable.type==VariableType::Dictionary)
        return QString::fromUtf8(QJsonDocument::fromVariant(value).toJson(QJsonDocument::Compact));
    if(variable.type==VariableType::Boolean)return value.toBool()?QStringLiteral("true"):QStringLiteral("false");
    return ExecutionContext::text(value);
}
bool updateState(const QString& path,const std::function<bool(QJsonObject&,QString&)>& update,QString& error)
{
    if(path.isEmpty()){error=QStringLiteral("状态存储目录未配置。");return false;}
    if(!QDir().mkpath(QFileInfo(path).absolutePath())){error=QStringLiteral("创建状态目录失败。");return false;}
    QLockFile lock(path+".lock");if(!lock.tryLock(1000)){error=QStringLiteral("状态文件正被其他实例使用。");return false;}
    QJsonObject state;if(!readState(path,state,error)||!update(state,error))return false;
    const auto bytes=QJsonDocument(state).toJson(QJsonDocument::Indented);
    if(bytes.size()>MaximumStateBytes){error=QStringLiteral("状态文件超过 8 MB。");return false;}
    QSaveFile file(path);if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit()){
        error=file.errorString();return false;
    }return true;
}
}
VariableStateStore::VariableStateStore(QString directory,WriteMode mode):directory_(std::move(directory)),mode_(mode)
{
    timer_.setSingleShot(true);timer_.setTimerType(Qt::PreciseTimer);
    connect(&timer_,&QTimer::timeout,this,[this]{QString error;if(!flush(error))emit flushFailed(error);});
}
VariableStateStore::~VariableStateStore()
{QString error;if(!flush(error))qWarning().noquote()<<QStringLiteral("状态退出刷新失败：%1").arg(error);}
bool VariableStateStore::hasPendingWrites() const
{for(const auto& entry:cache_)if(!entry.changes.isEmpty())return true;return false;}
bool VariableStateStore::reserve(const QString& path,qint64 bytes,QString& error) const
{
    qint64 total=bytes;for(auto it=cache_.cbegin();it!=cache_.cend();++it)if(it.key()!=path)total+=it->bytes;
    while(total>MaximumCacheBytes||cache_.size()+(!cache_.contains(path)?1:0)>MaximumCacheEntries){
        auto oldest=cache_.end();
        for(auto it=cache_.begin();it!=cache_.end();++it)if(it.key()!=path&&it->changes.isEmpty()&&(oldest==cache_.end()||it->accessed<oldest->accessed))oldest=it;
        if(oldest==cache_.end()){error=QStringLiteral("状态缓存已满，请等待保存或清除不需要的动作数据。");return false;}
        total-=oldest->bytes;cache_.erase(oldest);
    }return true;
}
bool VariableStateStore::readObject(const QString& path,QJsonObject& state,QString& error) const
{
    if(mode_==WriteMode::Immediate)return readState(path,state,error);
    auto it=cache_.find(path);if(it!=cache_.end()){it->accessed=++access_;state=it->state;return true;}
    if(!readState(path,state,error))return false;
    const auto bytes=QJsonDocument(state).toJson(QJsonDocument::Indented).size();
    if(!reserve(path,bytes,error))return false;
    cache_.insert(path,Entry{state,{},bytes,++access_});return true;
}
bool VariableStateStore::updateObject(const QString& path,const QJsonObject& changes,QString& error) const
{
    if(mode_==WriteMode::Immediate)return updateState(path,[&](QJsonObject& state,QString&){applyChanges(state,changes);return true;},error);
    if(path.isEmpty()){error=QStringLiteral("状态存储目录未配置。");return false;}
    if(!QDir().mkpath(QFileInfo(path).absolutePath())){error=QStringLiteral("创建状态目录失败。");return false;}
    QJsonObject state;if(!readObject(path,state,error))return false;applyChanges(state,changes);
    const auto bytes=QJsonDocument(state).toJson(QJsonDocument::Indented).size();
    if(bytes>MaximumStateBytes){error=QStringLiteral("状态文件超过 8 MB。");return false;}
    auto pending=cache_.value(path).changes;for(auto it=changes.constBegin();it!=changes.constEnd();++it)pending.insert(it.key(),it.value());
    const qint64 cachedBytes=bytes+QJsonDocument(pending).toJson(QJsonDocument::Compact).size();
    if(!reserve(path,cachedBytes,error))return false;
    cache_[path]=Entry{state,pending,cachedBytes,++access_};timer_.start(FlushDelayMs);return true;
}
bool VariableStateStore::flushPath(const QString& path,QString& error) const
{
    auto it=cache_.find(path);if(it==cache_.end()||it->changes.isEmpty())return true;
    QJsonObject merged;
    if(!updateState(path,[&](QJsonObject& state,QString&){applyChanges(state,it->changes);merged=state;return true;},error))return false;
    it->state=merged;it->changes={};it->bytes=QJsonDocument(merged).toJson(QJsonDocument::Indented).size();
    QString ignored;if(!reserve(path,it->bytes,ignored))cache_.remove(path);return true;
}
bool VariableStateStore::flush(QString& error) const
{
    error.clear();timer_.stop();
    const auto paths=cache_.keys();for(const auto& path:paths){QString failure;if(!flushPath(path,failure)){
        if(!error.isEmpty())error+='\n';error+=QStringLiteral("%1：%2").arg(path,failure);
    }}
    if(hasPendingWrites())timer_.start(FlushDelayMs);return error.isEmpty();
}
bool VariableStateStore::flushAction(const QString& actionId,QString& error) const
{
    error.clear();const bool result=flushPath(filePath(actionId),error);
    if(!hasPendingWrites())timer_.stop();else if(!timer_.isActive())timer_.start(FlushDelayMs);return result;
}
void VariableStateStore::invalidateAction(const QString& actionId) const
{cache_.remove(filePath(actionId));if(!hasPendingWrites())timer_.stop();}
QString VariableStateStore::filePath(const QString& actionId) const
{
    if(directory_.isEmpty())return {};
    return QDir(directory_).filePath("state_"+QString::fromLatin1(QCryptographicHash::hash(actionId.toUtf8(),QCryptographicHash::Sha256).toHex())+".json");
}
QString VariableStateStore::globalFilePath() const
{return directory_.isEmpty()?QString():QDir(directory_).filePath("global.json");}
bool VariableStateStore::read(const QString& actionId,bool global,const QString& key,QString& value,bool& found,QString& error) const
{
    error.clear();value.clear();found=false;
    if(key.isEmpty()||key.contains(QChar::Null)){error=QStringLiteral("状态名称 / 键不能为空或包含空字符。");return false;}
    QJsonObject state;if(!readObject(global?globalFilePath():filePath(actionId),state,error))return false;
    found=state.contains(key);value=state.value(key).toString();return true;
}
bool VariableStateStore::write(const QString& actionId,bool global,const QString& key,const QString& value,QString& error) const
{
    error.clear();
    if(key.isEmpty()||key.contains(QChar::Null)){error=QStringLiteral("状态名称 / 键不能为空或包含空字符。");return false;}
    return updateObject(global?globalFilePath():filePath(actionId),QJsonObject{{key,value=="*NULL*"?QJsonValue(QJsonValue::Null):QJsonValue(value)}},error);
}
bool VariableStateStore::load(const Action& action,ExecutionContext& context,QString& error) const
{
    error.clear();if(!hasState(action))return true;
    const auto path=filePath(action.id);if(path.isEmpty()){error=QStringLiteral("状态存储目录未配置。");return false;}
    QJsonObject state;if(!readObject(path,state,error))return false;auto next=context;
    for(const auto& variable:action.variables)if(variable.state){
        const auto key="$var:"+variable.name;if(!state.contains(key))continue;QVariant value;
        if(!decodeState(variable,state.value(key).toString(),value,error)||!next.assign(variable.name,value,error))return false;
    }
    context=std::move(next);return true;
}
bool VariableStateStore::save(const Action& action,const ExecutionContext& context,QString& error) const
{
    error.clear();if(!hasState(action))return true;
    const auto path=filePath(action.id);if(path.isEmpty()){error=QStringLiteral("状态存储目录未配置。");return false;}
    QJsonObject changes;for(const auto& variable:action.variables)if(variable.state){
        if(variable.type==VariableType::Object||!context.values().contains(variable.name)){
            error=QStringLiteral("变量 %1 不支持保存状态。").arg(variable.name);return false;
        }
        changes.insert("$var:"+variable.name,encodeState(variable,context.values().value(variable.name)));
    }return updateObject(path,changes,error);
}
bool VariableStateStore::saveAssigned(const Action& action,const ExecutionContext& context,QString& error) const
{
    Action selected;selected.id=action.id;
    for(const auto& variable:action.variables)if(variable.state&&context.assignedVariables().contains(variable.name))selected.variables.append(variable);
    return save(selected,context,error);
}
}
