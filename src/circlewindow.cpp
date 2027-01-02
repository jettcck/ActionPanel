#include "circlewindow.h"
#include "actionicon.h"
#include "actioncaption.h"
#include "actionslotdrag.h"
#include <QApplication>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace ap {
namespace {
QPainterPath sector(QPointF center, qreal inner, qreal outer, int direction, int count)
{
    const qreal sweep = 360.0 / count;
    const qreal start = 90 - direction * sweep + sweep / 2;
    QPainterPath path;
    path.arcMoveTo(QRectF(center.x()-outer,center.y()-outer,outer*2,outer*2),start);
    path.arcTo(QRectF(center.x()-outer,center.y()-outer,outer*2,outer*2),start,-sweep);
    path.arcTo(QRectF(center.x()-inner,center.y()-inner,inner*2,inner*2),start-sweep,sweep);
    path.closeSubpath();
    return path;
}
}

CircleWindow::CircleWindow(bool editing, QWidget* parent) : QWidget(parent), editing_(editing)
{
    setObjectName(editing ? "circleEditor" : "circleWindow");
    setMouseTracking(true);
    if (editing) {
        setMinimumSize(360,360);
        setAcceptDrops(true);
    } else {
        setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setFocusPolicy(Qt::NoFocus);
    }
    timeout_.setSingleShot(true);
    connect(&timeout_,&QTimer::timeout,this,&CircleWindow::cancel);
}

void CircleWindow::setDocument(const Document& document)
{
    if (document.circle.backgroundImage != document_.circle.backgroundImage)
        background_=QImage(document.circle.backgroundImage);
    document_=document;
    if (!editing_ && isVisible()) cancel();
    update();
}

void CircleWindow::setProfile(const QString& profileId)
{
    profileId_=profileId;
    selected_=-1;
    update();
}

void CircleWindow::setDisplay(CircleDisplay display)
{
    display_=display;
    update();
}

qreal CircleWindow::radius() const
{
    return std::min(width(),height()) / (editing_ ? 2.7 : 2.1);
}

int CircleWindow::hit(QPointF point) const
{
    return circleHitTest(point-QPointF(width()/2.0,height()/2.0),radius(),document_.circle.outer16,editing_);
}

QPointF CircleWindow::positionCenter(int position) const
{
    const bool expanded=position>=24;
    const bool inner=position<8;
    const int count=!inner&&!expanded&&document_.circle.outer16 ? 16 : 8;
    const int index=position-(expanded ? 24 : inner ? 0 : 8);
    const qreal angle=index*2*std::numbers::pi/count;
    const qreal distance=radius()*(expanded ? 1.16 : inner ? 0.36 : 0.77);
    return QPointF(width()/2.0,height()/2.0)+QPointF(std::sin(angle)*distance,-std::cos(angle)*distance);
}

bool CircleWindow::presentAt(QPoint point,const QString& profileId,bool clickToSelect)
{
    if (editing_ || !circleEnabled(document_,profileId)) return false;
    setProfile(profileId);
    display_=CircleDisplay::Merged;
    repeated_=false;
    clickToSelect_=clickToSelect;
    resize(qRound(document_.circle.size*1.05),qRound(document_.circle.size*1.05));
    auto topLeft=point-QPoint(width()/2,height()/2);
    if (document_.circle.constrainToScreen) {
        const auto* screen=QGuiApplication::screenAt(point);
        if (!screen) screen=QGuiApplication::primaryScreen();
        if (screen) {
            const auto area=screen->availableGeometry();
            topLeft.setX(std::clamp(topLeft.x(),area.left(),std::max(area.left(),area.right()-width()+1)));
            topLeft.setY(std::clamp(topLeft.y(),area.top(),std::max(area.top(),area.bottom()-height()+1)));
        }
    }
    move(topLeft);
    show();
    raise();
    if (document_.circle.constrainToScreen && document_.circle.moveCursor && point!=mapToGlobal(rect().center()))
        QCursor::setPos(mapToGlobal(rect().center()));
    if (document_.circle.timeoutMs) timeout_.start(document_.circle.timeoutMs);
    return true;
}

void CircleWindow::choose(int position)
{
    if (position==selected_) return;
    selected_=position;
    repeated_=false;
    update();
}

void CircleWindow::track(QPoint point)
{
    if (isVisible()) choose(hit(mapFromGlobal(point)));
}

const CirclePosition* CircleWindow::selection() const
{
    return circlePosition(document_,profileId_,selected_,display_);
}

void CircleWindow::cancel()
{
    if (editing_ || !isVisible()) return;
    timeout_.stop();
    hide();
    selected_=-1;
    emit dismissed();
}

void CircleWindow::release(bool actionMenu,bool debug)
{
    if (!isVisible() || editing_) return;
    const auto* selected=selection();
    const auto value=selected ? *selected : CirclePosition{};
    const auto operation=resolvedOperation(circleQuickAction(value));
    const bool execute=!repeated_&&operation.type!=QuickActionType::None;
    const auto point=QCursor::pos();
    cancel();
    if (!execute) return;
    if (actionMenu && operation.type==QuickActionType::Action) emit actionMenuRequested(operation.content,point);
    else invoke(operation,debug);
}

QuickAction CircleWindow::resolvedOperation(QuickAction operation,const QString& input) const
{
    if(operation.type!=QuickActionType::InheritGlobal)return operation;
    const auto* global=findProfile(document_,"global");
    if(!global||selected_<0)return {};
    const auto& position=global->circle.positions[selected_];
    operation=circleQuickAction(position);
    if(!input.isEmpty()){
        const CircleKeyRule* match=nullptr;
        for(const auto& rule:position.rules){
            if(rule.trigger==input){match=&rule;break;}
            if(rule.trigger=="Any")match=&rule;
        }
        if(match){operation=circleQuickAction(*match);if(match->trigger=="Any"&&operation.type==QuickActionType::Action)operation.parameters=input;}
    }
    return operation.type==QuickActionType::InheritGlobal?QuickAction{}:operation;
}

void CircleWindow::invoke(const QuickAction& operation,bool debug)
{
    if(operation.type==QuickActionType::Action)emit runRequested(operation.content,operation.parameters,debug);
    else if(operation.type!=QuickActionType::None&&operation.type!=QuickActionType::InheritGlobal)emit quickActionRequested(operation);
}

bool CircleWindow::trigger(const QString& input)
{
    if (!isVisible() || editing_) return false;
    const auto name=normalizeCircleTrigger(input);
    if (name.isEmpty()) return false;
    if (name=="ESCAPE") { cancel(); return true; }
    const auto* selected=selection();
    if (selected) {
        const CircleKeyRule* rule=nullptr;
        for (const auto& candidate:selected->rules) {
            if (candidate.trigger==name) { rule=&candidate; break; }
            if (candidate.trigger=="Any") rule=&candidate;
        }
        if (rule) {
            const auto copy=*rule;
            repeated_=true;
            auto operation=resolvedOperation(circleQuickAction(copy),name);
            if(copy.trigger=="Any"&&operation.type==QuickActionType::Action)operation.parameters=input;
            invoke(operation);
            return true;
        }
        if (name==normalizeCircleTrigger(document_.circle.repeatKey)) {
            const auto copy=*selected;
            repeated_=true;
            invoke(resolvedOperation(circleQuickAction(copy)));
            return true;
        }
    }
    if (name=="LeftButton") { cancel(); return true; }
    if (name=="WheelUp" || name=="WheelDown") {
        const int index=static_cast<int>(display_)+(name=="WheelUp" ? -1 : 1);
        setDisplay(static_cast<CircleDisplay>(std::clamp(index,0,2)));
        repeated_=false;
        return true;
    }
    return false;
}

void CircleWindow::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto& s=document_.circle;
    const QPointF center(width()/2.0,height()/2.0);
    const auto r=radius();
    if (s.shadow) {
        painter.setPen(Qt::NoPen);
        for (int spread=7;spread>0;--spread) {
            painter.setBrush(QColor(0,0,0,5));
            painter.drawEllipse(center+QPointF(0,3),r+spread,r+spread);
        }
    }
    QPainterPath clip; clip.addEllipse(center,r,r);
    painter.save(); painter.setClipPath(clip);
    painter.setOpacity(s.backgroundOpacity/100.0);
    painter.fillPath(clip,QColor(s.backgroundColor));
    if (!background_.isNull()) painter.drawImage(QRectF(center.x()-r,center.y()-r,2*r,2*r),background_);
    painter.setOpacity(s.overlayOpacity/100.0);
    painter.fillPath(clip,QColor(s.overlayColor));
    painter.restore();
    const int outer=s.outer16 ? 16 : 8;
    const auto* current=findProfile(document_,profileId_);
    for (int position=0;position<CirclePositions;++position) {
        if (position>=8+outer && position<24) continue;
        if (position>=24 && !editing_) continue;
        const bool expanded=position>=24;
        const bool inner=position<8;
        const int count=!inner&&!expanded ? outer : 8;
        const int index=position-(expanded ? 24 : inner ? 0 : 8);
        const auto path=sector(center,r*(expanded ? 1.02 : inner ? 0.16 : 0.55),r*(expanded ? 1.3 : inner ? 0.55 : 1.0),index,count);
        const auto* entry=circlePosition(document_,profileId_,position,display_);
        const bool configured=entry&&circlePositionConfigured(*entry);
        auto fill=editing_ ? QColor(expanded ? "#e0e0ff" : "#ffffff") : QColor(s.buttonColor);
        if (editing_ && configured && profileId_!="global") {
            const bool own=profileId_!="global"&&position<24&&current&&circlePositionConfigured(current->circle.positions[position]);
            fill=own ? QColor("#c9e9ff") : QColor(expanded ? "#fff5d5" : "#fff0bb");
        }
        if (position==selected_) fill=QColor(s.hoverColor);
        painter.fillPath(path,fill);
        painter.setPen(QPen(QColor(s.separatorColor),1)); painter.drawPath(path);
        auto operation=entry?circleQuickAction(*entry):QuickAction{};
        if(operation.type==QuickActionType::None&&entry&&!entry->rules.isEmpty())operation=circleQuickAction(entry->rules.first());
        if(operation.type==QuickActionType::None&&!configured)continue;
        const auto* entryAction=operation.type==QuickActionType::Action?findAction(document_,operation.content):nullptr;
        Action displayAction;
        displayAction.title=quickActionLabel(operation,document_);displayAction.icon=QStringLiteral("◆");
        const auto& action=entryAction?*entryAction:displayAction;
        const QPointF at=positionCenter(position);
        const bool hasIcon=!action.iconFile.isEmpty()||!action.icon.isEmpty();
        const bool label=!s.hideLabels||!hasIcon;
        const int iconSize=qRound(std::clamp(r*(count==16 ? 0.105 : 0.14),18.0,34.0));
        if (hasIcon) {
            QRectF box(at.x()-iconSize/2.0,at.y()-iconSize/2.0-(label ? 9 : 0),iconSize,iconSize);
            if (action.iconFile.isEmpty() && !isVectorIcon(action.icon)) {
                auto font=painter.font(); font.setPixelSize(iconSize); painter.setFont(font); painter.setPen(QColor(s.iconColor));
                painter.drawText(box,Qt::AlignCenter,action.icon);
            } else actionIcon(action.iconFile,action.icon,document_.panel.iconColor).paint(&painter,box.toRect());
        }
        if (label) {
            auto font=painter.font(); font.setPixelSize(qRound(std::clamp(r/17,9.0,13.0))); painter.setFont(font); painter.setPen(QColor(s.labelColor));
            const int labelWidth=qRound(r*(count==16 ? 0.34 : 0.52));
            painter.drawText(QRectF(at.x()-labelWidth/2.0,at.y()+(hasIcon ? 8 : -14),labelWidth,30),
                Qt::AlignHCenter|Qt::AlignTop|Qt::TextWordWrap,entryAction?actionCaption(action.title):action.title);
        }
    }
    if (selected_>=0 && !editing_) {
        painter.setPen(QPen(QColor(s.indicatorColor),1));
        auto end=positionCenter(selected_);
        if (selected_>=24) end=center+(end-center)*0.86;
        painter.drawLine(center,end);
        if (selected_>=24) {
            const auto* entry=selection();
            if (entry) {
                painter.setPen(QColor(s.labelColor));
                auto font=painter.font();font.setPixelSize(11);painter.setFont(font);
                painter.drawText(QRectF(center.x()-r*0.22,center.y()-22,r*0.44,44),Qt::AlignCenter|Qt::TextWordWrap,
                    quickActionLabel(resolvedOperation(circleQuickAction(*entry)),document_));
            }
        }
    }
}

void CircleWindow::mouseMoveEvent(QMouseEvent* event) { choose(hit(event->position())); }
void CircleWindow::mousePressEvent(QMouseEvent* event)
{
    if (!editing_) {
        if(clickToSelect_){
            pressed_=hit(event->position());
            if(event->button()==Qt::LeftButton)choose(pressed_);
            else if(event->button()==Qt::RightButton)cancel();
        }else if (event->button()==Qt::LeftButton)trigger("LeftButton");
        return;
    }
    pressed_=hit(event->position()); pressPoint_=event->position().toPoint();
    if (event->button()==Qt::RightButton && pressed_>=0) {
        emit positionRequested(pressed_,event->globalPosition().toPoint(),true); pressed_=-1;
    }
}
void CircleWindow::mouseReleaseEvent(QMouseEvent* event)
{
    if(!editing_&&clickToSelect_&&event->button()==Qt::LeftButton){
        const int destination=hit(event->position());
        if(destination>=0){choose(destination);release();}
        else cancel();
        pressed_=-1;
        return;
    }
    if (!editing_ || event->button()!=Qt::LeftButton) return;
    const int destination=hit(event->position());
    if (pressed_>=0 && destination>=0) {
        if (pressed_!=destination && (event->position().toPoint()-pressPoint_).manhattanLength()>=QApplication::startDragDistance())
            emit positionMoved(pressed_,destination,event->modifiers().testFlag(Qt::ControlModifier));
        else emit positionRequested(destination,event->globalPosition().toPoint(),false);
    }
    pressed_=-1;
}

void CircleWindow::dragEnterEvent(QDragEnterEvent* event)
{
    if (editing_&&!ActionSlotDrag::referencedAction(document_,event->mimeData()).isEmpty()) event->acceptProposedAction();
}
void CircleWindow::dragMoveEvent(QDragMoveEvent* event)
{
    choose(hit(event->position()));
    if (selected_>=0&&!ActionSlotDrag::referencedAction(document_,event->mimeData()).isEmpty()) event->acceptProposedAction();
}
void CircleWindow::dropEvent(QDropEvent* event)
{
    const int position=hit(event->position()); const auto id=ActionSlotDrag::referencedAction(document_,event->mimeData());
    if (position<0||id.isEmpty()) return;
    event->setDropAction(Qt::CopyAction);event->accept();emit actionDropped(position,id);
}
void CircleWindow::wheelEvent(QWheelEvent* event)
{
    if (editing_) { event->ignore();return; }
    trigger(event->angleDelta().y()>0 ? "WheelUp" : "WheelDown");event->accept();
}
void CircleWindow::keyPressEvent(QKeyEvent* event)
{
    if (event->key()==Qt::Key_Escape) cancel(); else QWidget::keyPressEvent(event);
}
}
