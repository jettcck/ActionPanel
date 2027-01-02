#include "floatingwindow.h"
#include "actioncaption.h"
#include "model.h"
#include "platform.h"
#include <QApplication>
#include <QHideEvent>
#include <QLabel>
#include <QPushButton>
#include <QScreen>

#include <QContextMenuEvent>
#include <QJsonArray>
#include <QLinearGradient>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

namespace ap {

namespace {
QString kindToString(FloatingKind k)
{
    switch (k) {
    case FloatingKind::ActionButton: return QStringLiteral("actionButton");
    case FloatingKind::TextNote: return QStringLiteral("textNote");
    case FloatingKind::TriggerOrb: return QStringLiteral("triggerOrb");
    case FloatingKind::ActionGrid: return QStringLiteral("actionGrid");
    }
    return QStringLiteral("actionButton");
}

bool kindFromString(const QString& s, FloatingKind& out)
{
    if (s == "actionButton") { out = FloatingKind::ActionButton; return true; }
    if (s == "textNote") { out = FloatingKind::TextNote; return true; }
    if (s == "triggerOrb") { out = FloatingKind::TriggerOrb; return true; }
    if (s == "actionGrid") { out = FloatingKind::ActionGrid; return true; }
    return false;
}
} // namespace

QJsonObject serializeFloatingConfig(const FloatingWidgetConfig& c)
{
    QJsonArray ids;
    for (const auto& aid : c.actionIds) ids.append(aid);
    return QJsonObject{
        {"id", c.id},
        {"kind", kindToString(c.kind)},
        {"title", c.title},
        {"text", c.text},
        {"actionId", c.actionId},
        {"actionIds", ids},
        {"pageId", c.pageId},
        {"sourcePageId", c.sourcePageId},
        {"pinned", c.pinned},
        {"panelButton", c.panelButton},
        {"attachedTo", c.attachedTo},
        {"columns", c.columns},
        {"parameters", c.parameters},
        {"boundProcess", c.boundProcess},
        {"x", c.position.x()},
        {"y", c.position.y()},
        {"width", c.size.width()},
        {"height", c.size.height()},
        {"opacity", c.opacity},
        {"topmost", c.topmost},
        {"backgroundColor", c.backgroundColor},
        {"textColor", c.textColor}};
}

bool deserializeFloatingConfig(const QJsonObject& obj, FloatingWidgetConfig& c, QString& error)
{
    FloatingWidgetConfig next;
    next.id = obj.value("id").toString();
    if (next.id.isEmpty()) {
        error = QStringLiteral("悬浮窗配置缺少 id。");
        return false;
    }
    if (!kindFromString(obj.value("kind").toString(QStringLiteral("actionButton")), next.kind)) {
        error = QStringLiteral("悬浮窗类型无效。");
        return false;
    }
    next.title = obj.value("title").toString();
    next.text = obj.value("text").toString();
    next.actionId = obj.value("actionId").toString();
    for (const auto& v : obj.value("actionIds").toArray()) {
        const auto s = v.toString().trimmed();
        if (!s.isEmpty()) next.actionIds.append(s);
    }
    if(next.kind==FloatingKind::ActionGrid)next.pageId=obj.value("pageId").toString();
    next.pinned=!next.pageId.isEmpty() && obj.value("pinned").toBool();
    next.panelButton=next.kind==FloatingKind::ActionButton && obj.value("panelButton").toBool();
    if(next.panelButton)next.sourcePageId=obj.value("sourcePageId").toString();
    if(next.kind==FloatingKind::ActionButton)next.attachedTo=obj.value("attachedTo").toString();
    next.columns = std::clamp(obj.value("columns").toInt(3), 1, 6);
    next.parameters = obj.value("parameters").toString();
    next.boundProcess = obj.value("boundProcess").toString();
    next.position = QPoint(obj.value("x").toInt(120), obj.value("y").toInt(120));
    next.size = QSize(std::clamp(obj.value("width").toInt(96), 28, 1200),
                      std::clamp(obj.value("height").toInt(42), 28, 900));
    if(!next.pageId.isEmpty())next.size=next.size.expandedTo(QSize(180,206));
    next.opacity = std::clamp(obj.value("opacity").toInt(92), 20, 100);
    next.topmost = obj.value("topmost").toBool(true);
    next.backgroundColor = obj.value("backgroundColor").toString(QStringLiteral("#2b3240"));
    next.textColor = obj.value("textColor").toString(QStringLiteral("#ffffff"));
    c = std::move(next);
    return true;
}

FloatingWindow::FloatingWindow(const FloatingWidgetConfig& config, QWidget* parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setObjectName(QStringLiteral("floatingWindow_") + config.id);
    setAttribute(Qt::WA_QuitOnClose,false);
    collapseTimer_.setSingleShot(true);
    collapseTimer_.setInterval(220);
    connect(&collapseTimer_,&QTimer::timeout,this,[this]{
        if(!openMenu_ && !dragging_ && !config_.pinned && !underMouse())expandPage(false);
    });
    applyConfig(config);
}

void FloatingWindow::applyConfig(const FloatingWidgetConfig& config)
{
    dismissMenu();
    config_ = config;
    Qt::WindowFlags flags = Qt::FramelessWindowHint | Qt::Tool;
    if (config_.topmost)
        flags |= Qt::WindowStaysOnTopHint;
    if(config_.kind==FloatingKind::ActionButton || config_.kind==FloatingKind::ActionGrid)
        flags |= Qt::WindowDoesNotAcceptFocus;
    setWindowFlags(flags);
    setWindowOpacity(std::clamp(config_.opacity, 20, 100) / 100.0);
    if(!config_.pageId.isEmpty()){
        if(pin_)pin_->setChecked(config_.pinned);
        expandPage(config_.pinned || (expanded_ && underMouse()));
    }else{
        resize(config_.size);
        move(config_.position);
    }
    refreshBinding();
    setToolTip(config_.title.isEmpty() ? config_.text : config_.title);
    update();
}

namespace {
class PageControl final : public QPushButton {
public:
    enum Glyph { Bind, Pin, Close };
    PageControl(QWidget* parent,Glyph glyph,const char* name,const QString& title)
        : QPushButton(parent),glyph_(glyph)
    {
        setObjectName(name);
        setAccessibleName(title);
        setToolTip(title);
        setCheckable(glyph!=Close);
        setFocusPolicy(Qt::NoFocus);
        setStyleSheet("QPushButton { border:none; background:transparent; }"
                      "QPushButton:hover { background:#e7f5ff; }"
                      "QPushButton:checked { background:#bed6e7; }");
    }
protected:
    void paintEvent(QPaintEvent* event) override
    {
        QPushButton::paintEvent(event);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.translate(width()/2.,height()/2.);
        const QColor ink(!isEnabled()?"#999999":isChecked()?"#23465c":"#666666");
        p.setPen(QPen(ink,1.5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        if(glyph_==Close){
            p.drawLine(-5,-5,5,5);
            p.drawLine(-5,5,5,-5);
        }else if(glyph_==Pin){
            if(!isChecked())p.rotate(40);
            if(isChecked())p.setBrush(ink);
            p.drawPolygon(QPolygonF{{-5,-7},{5,-7},{3,-5},{3,-1},{6,2},{-6,2},{-3,-1},{-3,-5}});
            p.drawLine(0,2,0,8);
        }else{
            QPainterPath eye;
            eye.moveTo(-8,0);
            eye.quadTo(0,-10,8,0);
            eye.quadTo(0,10,-8,0);
            p.drawPath(eye);
            p.setBrush(ink);
            p.drawEllipse(QPointF(),2.5,2.5);
            if(isChecked())p.drawLine(-6,-7,6,7);
        }
    }
private:
    Glyph glyph_;
};
}

void FloatingWindow::setPanelContent(const QString& title,const QStringList& ids,const TileFactory& createTile)
{
    dismissMenu();
    if(content_){
        dragging_=false;
        content_->hide();
        content_->deleteLater();
    }
    content_=new QWidget(this);
    content_->setObjectName("floatingContent");
    content_->setGeometry(QRect(QPoint(),config_.size));
    content_->installEventFilter(this);
    setToolTip(title);
    setAccessibleName(title);
    const bool page=!config_.pageId.isEmpty();
    const int header=page?29:1;
    if(page){
        auto* label=new QLabel(content_);
        label->setObjectName("floatingPageTitle");
        label->setTextFormat(Qt::PlainText);
        label->setGeometry(9,1,qMax(0,config_.size.width()-98),header-2);
        label->setStyleSheet("color:#555555; background:transparent;");
        label->setText(label->fontMetrics().elidedText(title,Qt::ElideRight,label->width()));
        label->setAttribute(Qt::WA_TransparentForMouseEvents);
        auto* close=new PageControl(content_,PageControl::Close,"floatingClose",QStringLiteral("关闭悬浮动作页"));
        pin_=new PageControl(content_,PageControl::Pin,"floatingPin",QStringLiteral("钉住（停止自动收缩）"));
        binding_=new PageControl(content_,PageControl::Bind,"floatingBind",QStringLiteral("关联到当前进程"));
        int x=config_.size.width()-4;
        for(auto* button:{static_cast<QPushButton*>(close),pin_,binding_}){
            button->setGeometry(x-=27,1,27,header-2);
            button->installEventFilter(this);
        }
        pin_->setChecked(config_.pinned);
        connect(pin_,&QPushButton::clicked,this,[this](bool checked){
            config_.pinned=checked;
            if(checked)collapseTimer_.stop();
            else if(!underMouse())collapseTimer_.start();
            emit configChanged(config_);
        });
        connect(close,&QPushButton::clicked,this,&FloatingWindow::requestClose);
        connect(binding_,&QPushButton::clicked,this,&FloatingWindow::toggleBinding);
        refreshBinding();
    }
    const int columns=page?4:1;
    const int rows=qMax(1,(int(ids.size())+columns-1)/columns);
    const int w=config_.size.width()-2;
    const int h=config_.size.height()-header-1;
    for(int i=0;i<ids.size();++i){
        if(ids.at(i).isEmpty())continue;
        auto* tile=createTile(content_,ids.at(i));
        if(!tile)continue;
        tile->setObjectName("floatingAction");
        tile->setProperty("actionId",ids.at(i));
        tile->setProperty("slot",i);
        const int col=i%columns,row=i/columns;
        tile->setFixedSize((col+1)*w/columns-col*w/columns,(row+1)*h/rows-row*h/rows);
        tile->move(1+col*w/columns,header+row*h/rows);
        tile->installEventFilter(this);
        connect(tile,&QPushButton::clicked,this,[this,id=ids.at(i)]{activate(id,QApplication::keyboardModifiers());});
    }
    content_->setVisible(!isCollapsed());
}

void FloatingWindow::setActionsEnabled(bool enabled)
{
    actionsEnabled_=enabled;
    if(!enabled)dismissMenu();
    if(content_)for(auto* tile:content_->findChildren<QPushButton*>("floatingAction"))
        tile->setEnabled(enabled);
}

void FloatingWindow::setAdornments(const QMap<QString,ActionAdornment>& values)
{
    // Panel-backed buttons receive updates directly from their tile factory.
    if(config_.panelButton || !config_.pageId.isEmpty())return;
    if(config_.kind!=FloatingKind::ActionButton && config_.kind!=FloatingKind::ActionGrid)return;
    adornments_=values;
    update();
}

void FloatingWindow::setActiveProcess(const QString& name)
{
    const auto names=triggerProcessNames(name);
    activeProcess_=names.size()==1 ? names.first() : QString();
    refreshBinding();
}

void FloatingWindow::refreshBinding()
{
    if(!binding_)return;
    const bool linked=!config_.boundProcess.isEmpty();
    binding_->setEnabled(linked || !activeProcess_.isEmpty());
    binding_->setChecked(linked);
    const auto tip=linked?QStringLiteral("取消关联到进程：%1").arg(config_.boundProcess)
                         :activeProcess_.isEmpty()?QStringLiteral("暂无可关联的进程")
                         :QStringLiteral("关联到进程：%1").arg(activeProcess_);
    binding_->setToolTip(tip);
    binding_->setAccessibleName(tip);
}

void FloatingWindow::toggleBinding()
{
    config_.boundProcess=config_.boundProcess.isEmpty()?activeProcess_:QString();
    refreshBinding();
    emit configChanged(config_);
}

void FloatingWindow::requestClose()
{
    hide();
    emit closeRequested(config_.id);
}

void FloatingWindow::expandPage(bool expand)
{
    if(config_.pageId.isEmpty())return;
    expanded_=expand;
    const QSize target=expand?config_.size:QSize(44,44);
    auto* screen=QGuiApplication::screenAt(config_.position);
    if(!screen)screen=QGuiApplication::primaryScreen();
    const auto point=screen?platform::clampWindowToScreen(config_.position,target,screen->availableGeometry()):config_.position;
    setWindowOpacity(expand?config_.opacity/100.:0.86);
    setGeometry(QRect(point,target));
    if(content_)content_->setVisible(expand);
    update();
}

void FloatingWindow::enterEvent(QEnterEvent* event)
{
    collapseTimer_.stop();
    if(isCollapsed() && !dragging_)expandPage(true);
    QWidget::enterEvent(event);
}

void FloatingWindow::leaveEvent(QEvent* event)
{
    if(!openMenu_ && expanded_ && !config_.pinned && !dragging_)collapseTimer_.start();
    QWidget::leaveEvent(event);
}

void FloatingWindow::hideEvent(QHideEvent* event)
{
    dismissMenu();
    if(dragging_ && moved_ && config_.kind==FloatingKind::ActionButton)emit moveCancelled();
    if(dragging_ && content_)for(auto* tile:content_->findChildren<QPushButton*>("floatingAction"))tile->setDown(false);
    dragging_=false;
    collapseTimer_.stop();
    if(expanded_ && !config_.pinned)expandPage(false);
    QWidget::hideEvent(event);
}

void FloatingWindow::activate(const QString& id,Qt::KeyboardModifiers modifiers)
{
    if(id.isEmpty() || !actionsEnabled_)return;
    if((config_.kind==FloatingKind::ActionButton || config_.kind==FloatingKind::ActionGrid) &&
       platform::rightShiftPressed())emit debugRequested(id,config_.parameters);
    else if(modifiers & Qt::ShiftModifier)emit editRequested(id);
    else emit actionTriggered(id,config_.parameters);
}

void FloatingWindow::beginMove(const QPoint& global)
{
    dragging_=true;
    moved_=false;
    pressGlobal_=global;
    dragOffset_=global-frameGeometry().topLeft();
}

void FloatingWindow::dragTo(const QPoint& global)
{
    if((global-pressGlobal_).manhattanLength()>=4)moved_=true;
    if(moved_){
        auto desired=global-dragOffset_;
        if(auto* screen=QGuiApplication::screenAt(global))
            desired=platform::clampWindowToScreen(desired,size(),screen->availableGeometry());
        move(desired);
        if(config_.kind==FloatingKind::ActionButton)emit movePreview(config_.id,desired);
    }
}

void FloatingWindow::endMove()
{
    dragging_=false;
    if(moved_){
        config_.position=pos();
        emit configChanged(config_);
    }
    if(expanded_ && !config_.pinned && !underMouse())collapseTimer_.start();
}

bool FloatingWindow::eventFilter(QObject* watched,QEvent* event)
{
    const auto type=event->type();
    if(type!=QEvent::MouseButtonPress && type!=QEvent::MouseMove && type!=QEvent::MouseButtonRelease)
        return false;
    auto* e=static_cast<QMouseEvent*>(event);
    if(type==QEvent::MouseButtonPress && e->button()==Qt::MiddleButton){
        requestClose();
        return true;
    }
    if(watched==content_)return false;
    auto* button=qobject_cast<QPushButton*>(watched);
    if(!button || !button->property("slot").isValid())return false;
    if(type==QEvent::MouseButtonPress && e->button()==Qt::LeftButton){
        beginMove(e->globalPosition().toPoint());
        button->setDown(true);
        return true;
    }
    if(dragging_ && type==QEvent::MouseMove && (e->buttons()&Qt::LeftButton)){
        dragTo(e->globalPosition().toPoint());
        if(moved_)button->setDown(false);
        return true;
    }
    if(dragging_ && type==QEvent::MouseButtonRelease && e->button()==Qt::LeftButton){
        button->setDown(false);
        endMove();
        if(!moved_ && button->rect().contains(e->position().toPoint()))
            activate(button->property("actionId").toString(),e->modifiers());
        return true;
    }
    return false;
}

void FloatingWindow::setTextContent(const QString& text)
{
    config_.text = text;
    update();
}

void FloatingWindow::setActionTitles(const QMap<QString,QString>& titles,const QMap<QString,QImage>& images)
{
    actionTitles_ = titles;
    actionImages_ = images;
    update();
}

QRectF FloatingWindow::gridCellRect(int index) const
{
    const int cols = std::clamp(config_.columns, 1, 6);
    const int count = std::max(1, static_cast<int>(config_.actionIds.size()));
    const int rows = (count + cols - 1) / cols;
    const QRectF inner = QRectF(rect()).adjusted(8, 26, -8, -8);
    const qreal gap = 6.0;
    const qreal cellW = (inner.width() - gap * (cols - 1)) / cols;
    const qreal cellH = (inner.height() - gap * (rows - 1)) / rows;
    const int r = index / cols;
    const int c = index % cols;
    return QRectF(inner.left() + c * (cellW + gap), inner.top() + r * (cellH + gap), cellW, cellH);
}

int FloatingWindow::hitTestGridCell(const QPoint& localPos) const
{
    if (config_.kind != FloatingKind::ActionGrid)
        return -1;
    for (int i = 0; i < config_.actionIds.size(); ++i) {
        if (gridCellRect(i).contains(localPos))
            return i;
    }
    return -1;
}

QPoint FloatingWindow::defaultNotePosition(const QRect& available, const QSize& size, int index)
{
    const QPoint start = FloatingWidgetConfig{}.position;
    const auto offset = [index](int initial, int room) {
        if (room <= 0) return 0;
        const int first = room >= initial + 28 ? initial : room / 2;
        return first + (index % ((room - first) / 28 + 1)) * 28;
    };
    return available.topLeft() + QPoint(offset(start.x(), available.width() - size.width()),
                                        offset(start.y(), available.height() - size.height()));
}

void FloatingWindow::setPlacement(const QPoint& position,const QString& attachedTo)
{
    config_.position=position;
    config_.attachedTo=attachedTo;
    move(position);
}

void FloatingWindow::setPanelBackground(const QColor& color,const QImage& image,int opacity)
{
    panelColor_=color;
    panelImage_=image;
    imageOpacity_=opacity;
    update();
}

void FloatingWindow::moveToPosition(const QPoint& pos)
{
    move(pos);
    config_.position = pos;
    emit configChanged(config_);
}

bool FloatingWindow::matchesProcess(const QString& processName) const
{
    const auto bound = config_.boundProcess.trimmed();
    if (bound.isEmpty())
        return true;
    const auto current=triggerProcessNames(processName);
    return current.size()==1 && triggerProcessNames(bound).contains(current.first());
}

void FloatingWindow::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if(isCollapsed()){
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0,0,0,22));
        p.drawEllipse(rect().adjusted(3,4,-1,0));
        p.setBrush(QColor::fromHsv(qHash(config_.id)%360,112,252,160));
        p.drawEllipse(rect().adjusted(1,1,-3,-3));
        return;
    }
    if(content_){
        if(!panelImage_.isNull() && imageOpacity_>0){
            p.save();
            const auto scaled=panelImage_.size().scaled(size(),Qt::KeepAspectRatioByExpanding);
            p.setOpacity(imageOpacity_/100.0);
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.drawImage(QRect(QPoint((width()-scaled.width())/2,(height()-scaled.height())/2),scaled),panelImage_);
            p.restore();
        }
        p.fillRect(rect(),panelColor_);
        p.setPen(QColor("#adadad"));
        p.drawRect(rect().adjusted(0,0,-1,-1));
        return;
    }
    const QColor bg = QColor(config_.backgroundColor).isValid() ? QColor(config_.backgroundColor) : QColor("#2b3240");
    const QColor fg = QColor(config_.textColor).isValid() ? QColor(config_.textColor) : QColor("#ffffff");

    QPainterPath path;
    const QRectF r = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);
    if (config_.kind == FloatingKind::TriggerOrb) {
        path.addEllipse(r);
    } else {
        path.addRoundedRect(r, 10.0, 10.0);
    }
    QLinearGradient grad(r.topLeft(), r.bottomRight());
    grad.setColorAt(0.0, bg.lighter(118));
    grad.setColorAt(1.0, bg);
    p.fillPath(path, grad);
    p.setPen(QPen(QColor(255, 255, 255, 95), 1.4));
    p.drawPath(path);

    p.setPen(fg);
    const auto drawAction=[&](QRectF area,const QString& id,const QString& caption){
        const auto image=actionImages_.value(id);
        const bool multiline=actionCaption(caption).contains('\n');
        const int reserve=multiline && area.height()>=62?34:18;
        if(!image.isNull() && area.width()>=32 && area.height()>=26){
            const bool above=area.height()>=46;
            const int side=qMin(32,int(qMin(area.width()-4,area.height()-(above?reserve+3:4))));
            const auto size=image.size().scaled(side,side,Qt::KeepAspectRatio);
            const QPointF center=above?QPointF(area.center().x(),area.top()+(area.height()-reserve)/2)
                :QPointF(area.left()+side/2.,area.center().y());
            QRectF target(QPointF(),size);
            target.moveCenter(center);
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.drawImage(target,image);
            if(above)area.setTop(area.bottom()-reserve);
            else area.setLeft(area.left()+side+4);
        }else if(!multiline){
            p.drawText(area,Qt::AlignCenter|Qt::TextWordWrap,actionCaption(caption));return;
        }
        p.save();
        const auto layout=fitCaption(caption,area.size().toSize(),p.font(),multiline);
        p.setFont(layout.font);p.drawText(area,Qt::AlignCenter,layout.text);
        p.restore();
    };
    const QString label = !config_.text.isEmpty() ? config_.text
        : (!config_.title.isEmpty() ? config_.title : QStringLiteral("✦"));
    if (config_.kind == FloatingKind::ActionGrid) {
        QFont hdrFont = p.font();
        hdrFont.setBold(true);
        hdrFont.setPointSize(9);
        p.setFont(hdrFont);
        p.drawText(QRectF(r.left() + 10, r.top() + 4, r.width() - 20, 18), Qt::AlignLeft | Qt::AlignVCenter, label);
        QFont cellFont = p.font();
        cellFont.setBold(false);
        p.setFont(cellFont);
        for (int i = 0; i < config_.actionIds.size(); ++i) {
            const QRectF cell = gridCellRect(i);
            QPainterPath cp;
            cp.addRoundedRect(cell, 7.0, 7.0);
            p.fillPath(cp, QColor(255, 255, 255, 34));
            p.setPen(QPen(QColor(255, 255, 255, 70), 1.0));
            p.drawPath(cp);
            p.setPen(fg);
            const QString aid = config_.actionIds[i];
            const QString caption = actionTitles_.value(aid, aid.left(8));
            drawAction(cell.adjusted(4,2,-4,-2),aid,caption);
            paintActionBadges(p,cell.toAlignedRect(),adornments_.value(aid));
        }
    } else if (config_.kind == FloatingKind::TextNote) {
        p.drawText(r.adjusted(10, 8, -10, -8), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, label);
    } else {
        if(config_.kind==FloatingKind::ActionButton)drawAction(r.adjusted(6,4,-6,-4),config_.actionId,label);
        else p.drawText(r.adjusted(6,4,-6,-4),Qt::AlignCenter|Qt::TextWordWrap,label);
        if(config_.kind==FloatingKind::ActionButton)
            paintActionBadges(p,rect(),adornments_.value(config_.actionId));
    }
}

void FloatingWindow::mousePressEvent(QMouseEvent* event)
{
    if(event->button()==Qt::MiddleButton &&
       (config_.kind==FloatingKind::ActionButton || config_.kind==FloatingKind::ActionGrid)){
        requestClose();
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton) {
        beginMove(event->globalPosition().toPoint());
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void FloatingWindow::mouseMoveEvent(QMouseEvent* event)
{
    if (dragging_ && ((event->buttons() & Qt::LeftButton) || event->button() == Qt::LeftButton)) {
        dragTo(event->globalPosition().toPoint());
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void FloatingWindow::mouseReleaseEvent(QMouseEvent* event)
{
    if (dragging_ && event->button() == Qt::LeftButton) {
        endMove();
        if(moved_ || content_){event->accept();return;}
        if (config_.kind == FloatingKind::ActionGrid) {
            const int idx = hitTestGridCell(event->position().toPoint());
            if (idx >= 0 && idx < config_.actionIds.size())
                activate(config_.actionIds[idx],event->modifiers());
        } else if (!config_.actionId.isEmpty()) {
            activate(config_.actionId,config_.kind==FloatingKind::ActionButton?event->modifiers():Qt::NoModifier);
        }
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

QString FloatingWindow::actionAt(const QPoint& point) const
{
    if(config_.kind==FloatingKind::ActionButton)return config_.actionId;
    if(config_.kind!=FloatingKind::ActionGrid || isCollapsed())return {};
    if(config_.pageId.isEmpty())return config_.actionIds.value(hitTestGridCell(point));
    if(!content_)return {};
    auto* tile=content_->childAt(content_->mapFrom(this,point));
    return tile && tile->property("slot").isValid()?tile->property("actionId").toString():QString();
}

bool FloatingWindow::acceptsMenuChoice(const QMenu* menu) const
{
    return actionsEnabled_ && isVisible() && menu && openMenu_==menu;
}

void FloatingWindow::dismissMenu()
{
    auto popup=openMenu_;
    openMenu_=nullptr;
    if(popup)popup->close();
}

void FloatingWindow::contextMenuEvent(QContextMenuEvent* event)
{
    event->accept();
    if(openMenu_ || dragging_)return;
    collapseTimer_.stop();
    QPointer<FloatingWindow> self(this);
    QPointer<QMenu> popup=new QMenu(this);
    openMenu_=popup;
    auto& menu=*popup;
    menu.setObjectName("floatingContextMenu");
    const bool actions=config_.kind==FloatingKind::ActionButton || config_.kind==FloatingKind::ActionGrid;
    if(actions){
        menu.setStyleSheet(QStringLiteral(R"(
            QMenu { background:#f6f6f6; color:#171717; border:1px solid #a6a6a6; padding:3px; }
            QMenu::item { border:1px solid transparent; padding:3px 23px 3px 15px; }
            QMenu::item:selected { background:#c4e3f4; border-color:#19a4ed; }
            QMenu::item:disabled { color:#919191; }
            QMenu::icon { left:4px; }
            QMenu::separator { height:1px; margin:2px 1px 2px 28px; background:#d7d7d7; }
        )"));
        menu.setToolTipsVisible(true);
        menu.setMinimumWidth(213);
    }
    const auto symbol=[](const QString& name,const QString& color="#159de5"){
        return QIcon(QPixmap::fromImage(badgeIcon("fa:"+name+":"+color,32)));
    };
    auto* close=menu.addAction(actions?symbol("times","#222222"):QIcon(),
                               actions?QStringLiteral("关闭"):QStringLiteral("关闭悬浮窗"),this,&FloatingWindow::requestClose);
    close->setObjectName("floatingCloseMenu");
    if(actions){
        const auto id=actionAt(event->pos());
        const bool bound=!config_.boundProcess.isEmpty();
        const QString process=bound?config_.boundProcess:activeProcess_;
        auto* bind=menu.addAction(process.isEmpty()?QStringLiteral("关联到当前进程"):
            (bound?QStringLiteral("取消关联到进程：%1"):QStringLiteral("关联到进程：%1")).arg(QString(process).replace("&","&&")),
            this,[this,process,bound]{
                if(bound || process==activeProcess_)toggleBinding();
            });
        bind->setObjectName("floatingBindProcess");
        bind->setToolTip(QStringLiteral("根据进程是否激活自动显示或隐藏悬浮按钮"));
        bind->setEnabled(!process.isEmpty());
        if(!id.isEmpty()){
            menu.addSeparator();
            auto* edit=menu.addAction(symbol("pencil"),QStringLiteral("编辑"),this,[this,id,popup]{
                if(acceptsMenuChoice(popup))emit editRequested(id);
            });
            edit->setToolTip(QStringLiteral("编辑动作"));
            edit->setObjectName("floatingEdit");
            edit->setEnabled(actionsEnabled_);
            if(actionsEnabled_)emit populateActionMenu(popup,id);
            if(!self || !popup)return;
            if(popup!=openMenu_){popup->deleteLater();return;}
        }
        menu.addSeparator();
    }
    auto* topAct = menu.addAction(QStringLiteral("窗口置顶"));
    if(!actions){menu.removeAction(close);menu.addAction(close);}
    topAct->setCheckable(true);
    topAct->setChecked(config_.topmost);
    connect(topAct, &QAction::toggled, this, [this](bool checked) {
        config_.topmost = checked;
        applyConfig(config_);
        show();
        emit configChanged(config_);
    });
    menu.exec(event->globalPos());
    if(popup)popup->deleteLater();
    if(!self)return;
    if(openMenu_==popup)openMenu_=nullptr;
    if(!openMenu_ && expanded_ && !config_.pinned && !underMouse())collapseTimer_.start();
}

} // namespace ap
