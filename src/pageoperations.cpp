#include "pageoperations.h"
#include <QJsonDocument>
#include <QSet>

namespace ap {
bool copyActionPage(Document& document, const QString& sourcePageId, const QString& targetProfileId,
                    const QString& title, const QString& hostName, const QVector<int>& selectedSlots,
                    QString& createdPageId, QString& error)
{
    error.clear();createdPageId.clear();
    const auto fail=[&](const QString& message){error=message;return false;};
    const auto* source=findPage(document,sourcePageId);
    const auto* target=findProfile(document,targetProfileId);
    if(!source||!target)return fail(QStringLiteral("来源动作页或目标场景不存在。"));
    if(title.trimmed().isEmpty())return fail(QStringLiteral("请填写新动作页名称。"));
    if(hostName.trimmed().size()>255)return fail(QStringLiteral("适用主机名超过 255 个字符。"));
    if(document.pages.size()>=1000)return fail(QStringLiteral("动作页数量超过 1000。"));
    const int visibleSlots=targetProfileId=="global"?GlobalSlots:PageSlots;
    QSet<int> positions;QSet<QString> actions;
    for(const auto slot:selectedSlots){
        if(slot<0||slot>=visibleSlots||slot>=source->actionIds.size())
            return fail(QStringLiteral("选中位置不在目标场景的可见槽位内。"));
        positions.insert(slot);
        const auto id=source->actionIds[slot];
        if(id.isEmpty())continue;
        if(!findAction(document,id))return fail(QStringLiteral("来源动作页引用的动作不存在。"));
        actions.insert(id);
    }
    if(document.actions.size()+actions.size()>1000)return fail(QStringLiteral("复制后动作数量超过 1000。"));
    auto next=document;
    Page page{newId(),title.trimmed()};page.hostName=hostName.trimmed();
    QMap<QString,QString> copied;
    for(int slot=0;slot<visibleSlots;++slot){
        if(!positions.contains(slot))continue;
        const auto id=source->actionIds[slot];if(id.isEmpty())continue;
        if(!copied.contains(id)){
            auto action=*findAction(document,id);action.id=newId();
            action.hotkey.clear();action.additionalHotkeys.clear();
            copied.insert(id,action.id);next.actions.append(std::move(action));
        }
        page.actionIds[slot]=copied.value(id);
    }
    next.pages.append(page);
    auto* destination=findProfile(next,targetProfileId);
    const auto* generic=findProfile(next,QStringLiteral("generic"));
    int insertAt=destination->pageIds.size();
    if(generic&&destination->id!=generic->id){
        insertAt=0;
        for(const auto& id:destination->pageIds)if(!generic->pageIds.contains(id))++insertAt;
    }
    destination->pageIds.insert(insertAt,page.id);
    const auto json=serialize(next);Document checked;
    if(!deserialize(json,checked,error))return false;
    if(QJsonDocument(json).toJson(QJsonDocument::Indented).size()>8*1024*1024)
        return fail(QStringLiteral("复制后配置超过 8 MB。"));
    document=std::move(next);createdPageId=page.id;return true;
}
}
