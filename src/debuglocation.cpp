#include "debuglocation.h"
#include <QCryptographicHash>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>

namespace ap {
namespace {
QString digest(const QByteArray& data)
{
    return QString::fromLatin1(QCryptographicHash::hash(data,QCryptographicHash::Sha256).toHex().left(32));
}

QString hex(const QString& text)
{
    return QString::fromLatin1(text.toUtf8().toHex());
}

QString root(const QString& scope)
{
    return scope.isEmpty()?QStringLiteral("主程序/"):QStringLiteral("子程序/")+scope+'/';
}
}

QString commandProfileKey(const QString& configPath)
{
    return digest(QFileInfo(configPath).absoluteFilePath().toLower().toUtf8());
}

QString debugScopeRevision(const QVector<Step>& steps)
{
    return digest(QJsonDocument(serializeSteps(steps)).toJson(QJsonDocument::Compact));
}

QString debugStepUri(const DebugLocation& target)
{
    if(target.profile.isEmpty() || target.revision.isEmpty() || target.actionId.isEmpty() ||
       !target.location.startsWith(root(target.scope)))return {};
    const auto uri="actionpanel://debugstep/"+target.profile+'/'+hex(target.actionId)+'/'+target.revision+'/'+hex(target.location);
    return uri.size()<=4000?uri:QString();
}

bool decodeDebugStep(const QString& uri, DebugLocation& target)
{
    static const QRegularExpression format(QStringLiteral(
        R"(^actionpanel://debugstep/([0-9a-f]{32})/([0-9a-f]+)/([0-9a-f]{32})/([0-9a-f]+)\z)"));
    if(uri.size()>4000)return false;
    const auto match=format.match(uri);
    if(!match.hasMatch())return false;
    DebugLocation next;
    next.profile=match.captured(1);
    next.actionId=QString::fromUtf8(QByteArray::fromHex(match.captured(2).toLatin1()));
    next.revision=match.captured(3);
    next.location=QString::fromUtf8(QByteArray::fromHex(match.captured(4).toLatin1()));
    if(next.actionId.trimmed().isEmpty() || next.actionId.contains(QChar::Null))return false;
    if(next.location.startsWith(QStringLiteral("子程序/"))){
        next.scope=next.location.section('/',1,1);
        if(!validSubprogramTarget(next.scope))return false;
    }
    if(debugStepUri(next)!=uri)return false;
    static const QRegularExpression path(QStringLiteral(
        R"(^[1-9][0-9]{0,8}(?:/(?:如果/|否则/)?[1-9][0-9]{0,8})*\z)"));
    if(!path.match(next.location.mid(root(next.scope).size())).hasMatch())return false;
    target=std::move(next);
    return true;
}

const QVector<Step>* debugScopeSteps(const Action& action,const QString& scope)
{
    if(scope.isEmpty())return &action.steps;
    for(const auto& sub:action.subprograms)if(sub.name==scope)return &sub.steps;
    return nullptr;
}

const Step* debugStepAt(const QVector<Step>& steps,const QString& location)
{
    const auto parts=location.split('/');
    qsizetype i=parts.first()==QStringLiteral("子程序")?2:1;
    auto* list=&steps;
    while(i<parts.size()){
        bool ok=false;
        const int index=parts[i++].toInt(&ok);
        if(!ok || index<1 || index>list->size())return nullptr;
        const auto& step=list->at(index-1);
        if(i==parts.size())return &step;
        if(!isContainer(step.type))return nullptr;
        list=&step.children;
        if(isConditional(step.type)){
            const auto& branch=parts[i++];
            if(branch==QStringLiteral("否则") && step.type==StepType::If)list=&step.otherwise;
            else if(branch!=QStringLiteral("如果"))return nullptr;
        }
    }
    return nullptr;
}
} // namespace ap
