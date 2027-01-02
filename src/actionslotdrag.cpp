#include "actionslotdrag.h"
#include "vectoricon.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QJsonDocument>
#include <QMimeData>
#include <QMouseEvent>
#include <QPushButton>
#include <QPointer>
#include <QUuid>
#include <QWidget>
#include <cmath>

namespace ap {
namespace {
constexpr auto SlotMime="application/x-actionpanel-slot";
const QString& processToken(){static const auto token=QUuid::createUuid().toString();return token;}
QString fingerprint(const Document& document)
{return QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(serialize(document)).toJson(QJsonDocument::Compact),QCryptographicHash::Sha256).toHex());}
bool source(const Document& document,const QMimeData* mime,QString& pageId,int& slot,QString& actionId)
{
    if(!mime||!mime->hasFormat(SlotMime))return false;
    const auto bytes=mime->data(SlotMime);if(bytes.size()>1024)return false;
    QJsonParseError error;const auto data=QJsonDocument::fromJson(bytes,&error);
    if(error.error!=QJsonParseError::NoError||!data.isObject())return false;const auto object=data.object();
    if(!object.value("page").isString()||!object.value("slot").isDouble())return false;
    const double number=object.value("slot").toDouble();if(!std::isfinite(number)||number!=std::floor(number)||number<0||number>=PageSlots)return false;
    pageId=object.value("page").toString();slot=static_cast<int>(number);const auto* page=findPage(document,pageId);
    if(!page||slot>=page->actionIds.size())return false;actionId=page->actionIds[slot];
    if(!findAction(document,actionId))return false;
    // Only a current drag created by this process may change a document.
    return object.value("process").toString()==processToken()&&object.value("action").toString()==actionId&&object.value("document").toString()==fingerprint(document);
}
Qt::DropAction operation(Qt::DropActions possible,Qt::KeyboardModifiers modifiers)
{
    const auto action=(modifiers&Qt::ControlModifier)?Qt::CopyAction:Qt::MoveAction;
    return possible.testFlag(action)?action:Qt::IgnoreAction;
}
}
ActionSlotDrag::ActionSlotDrag(QWidget* widget,QString pageId,int slot,Read read,Commit commit,bool draggable,Allowed allowed)
    :QObject(widget),pageId_(std::move(pageId)),slot_(slot),read_(std::move(read)),commit_(std::move(commit)),allowed_(std::move(allowed)),draggable_(draggable)
{widget->setAcceptDrops(true);widget->installEventFilter(this);}
void ActionSlotDrag::attach(QWidget* widget,QString pageId,int slot,Read read,Commit commit,bool draggable,Allowed allowed)
{new ActionSlotDrag(widget,std::move(pageId),slot,std::move(read),std::move(commit),draggable,std::move(allowed));}
QMimeData* ActionSlotDrag::mimeData(const Document& document,const QString& pageId,int slot)
{
    const auto* page=findPage(document,pageId);if(!page||slot<0||slot>=page->actionIds.size()||!findAction(document,page->actionIds[slot]))return nullptr;
    auto* mime=new QMimeData;mime->setData(SlotMime,QJsonDocument(QJsonObject{{"page",pageId},{"slot",slot},{"action",page->actionIds[slot]},{"process",processToken()},{"document",fingerprint(document)}}).toJson(QJsonDocument::Compact));return mime;
}
QString ActionSlotDrag::referencedAction(const Document& document,const QMimeData* mime)
{
    QString pageId,actionId;
    int slot=-1;
    return source(document,mime,pageId,slot,actionId) ? actionId : QString();
}
bool ActionSlotDrag::eventFilter(QObject* watched,QEvent* event)
{
    auto* widget=qobject_cast<QWidget*>(watched);if(!widget)return false;
    if(event->type()==QEvent::MouseButtonPress){auto* mouse=static_cast<QMouseEvent*>(event);pressed_=mouse->button()==Qt::LeftButton;press_=mouse->position().toPoint();}
    if(event->type()==QEvent::MouseButtonRelease||event->type()==QEvent::Hide||event->type()==QEvent::EnabledChange)pressed_=false;
    if(event->type()==QEvent::MouseMove&&pressed_&&draggable_&&widget->isEnabled()&&(!allowed_||allowed_())){
        auto* mouse=static_cast<QMouseEvent*>(event);
        if((mouse->buttons()&Qt::LeftButton)&&(mouse->position().toPoint()-press_).manhattanLength()>=QApplication::startDragDistance()){
            pressed_=false;auto* mime=mimeData(read_(),pageId_,slot_);if(!mime)return false;
            QPointer<QDrag> drag=new QDrag(widget);
            drag->setMimeData(mime);drag->setPixmap(widget->grab());if(auto* button=qobject_cast<QPushButton*>(widget))button->setDown(false);
            drag->exec(Qt::MoveAction|Qt::CopyAction,Qt::MoveAction);if(drag)drag->deleteLater();return true;
        }
    }
    if(event->type()!=QEvent::DragEnter&&event->type()!=QEvent::DragMove&&event->type()!=QEvent::Drop)return false;
    auto* drop=static_cast<QDropEvent*>(event);
    if(isVectorIconDrag(drop->mimeData())){
        drop->ignore();
        if(!widget->isVisible() || !widget->isEnabled() || (allowed_ && !allowed_()) ||
           !(drop->possibleActions() & Qt::CopyAction))return true;
        const auto& document=read_();
        const auto* page=findPage(document,pageId_);
        if(!page || slot_<0 || slot_>=page->actionIds.size())return true;
        const auto id=page->actionIds.at(slot_);
        const auto* current=findAction(document,id);
        if(!current || id.isEmpty())return true;
        const bool final=event->type()==QEvent::Drop;
        const auto spec=vectorIconDrop(drop->mimeData(),document,final);
        if(spec.isEmpty() || (current->icon==spec && current->iconFile.isEmpty()))return true;
        drop->setDropAction(Qt::CopyAction);
        drop->accept();
        if(final){
            auto next=document;
            for(auto& action:next.actions)if(action.id==id){
                action.icon=spec;
                action.iconFile.clear();
                break;
            }
            commit_(std::move(next));
        }
        return true;
    }
    // Let external file/text drops pass through to the target widget (e.g. PaletteWindow drop-to-run).
    if(!drop->mimeData()||!drop->mimeData()->hasFormat(SlotMime))return false;
    drop->ignore();
    if(!widget->isEnabled()||(allowed_&&!allowed_()))return true;
    const auto& document=read_();QString fromPage,actionId;int from=-1;
    const auto* target=findPage(document,pageId_);const auto mode=operation(drop->possibleActions(),drop->modifiers());
    if(!target||slot_<0||slot_>=target->actionIds.size()||mode==Qt::IgnoreAction||!source(document,drop->mimeData(),fromPage,from,actionId))return true;
    if(fromPage==pageId_&&from==slot_)return true;
    if(mode==Qt::CopyAction&&document.actions.size()>=1000)return true;
    if(event->type()==QEvent::Drop){
        auto next=document;auto* destination=findPage(next,pageId_);
        if(mode==Qt::CopyAction){
            auto clone=*findAction(next,actionId);clone.id=newId();clone.hotkey.clear();clone.additionalHotkeys.clear();
            destination->actionIds[slot_]=clone.id;next.actions.append(std::move(clone));
        }else{
            auto* original=findPage(next,fromPage);std::swap(original->actionIds[from],destination->actionIds[slot_]);
        }
        drop->setDropAction(mode);drop->accept();commit_(std::move(next));return true;
    }
    drop->setDropAction(mode);drop->accept();return true;
}
}
