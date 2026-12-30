#include "textfloatwindow.h"
#include "palettewindow.h"
#include <QApplication>
#include <QFile>
#include <QJsonDocument>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSaveFile>
#include <QScreen>
#include <QWheelEvent>
#include <algorithm>

namespace ap {
namespace {
constexpr int header=30;
constexpr int marker=22;
constexpr QPoint defaultOffset{12,-30};
QIcon controlIcon(int index)
{
    QPixmap pixmap(36,36);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(2,2);
    p.setPen(QPen(QColor("#535353"),1.25,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    if(index==3){
        p.drawLine(4,5,14,5);p.drawLine(7,3,11,3);
        p.drawRoundedRect(QRectF(5,5,8,10),1,1);
        p.drawLine(8,8,8,12);p.drawLine(10,8,10,12);
    }else if(index==4){
        p.drawLine(4,4,14,14);p.drawLine(14,4,4,14);
    }else{
        if(index==2)p.setBrush(p.pen().color());
        p.drawEllipse(QPointF(9,9),6,6);
        if(index==1){p.setBrush(p.pen().color());p.drawEllipse(QPointF(9,9),2,2);}
    }
    return QIcon(pixmap);
}
}

TextFloatWindow::TextFloatWindow(PaletteWindow& palette)
    :QWidget(nullptr,Qt::Tool|Qt::FramelessWindowHint|Qt::WindowStaysOnTopHint|Qt::WindowDoesNotAcceptFocus),
     palette_(palette)
{
    setObjectName("textFloatWindow");
    setWindowTitle(QStringLiteral("文本悬浮窗"));
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_QuitOnClose,false);
    setFocusPolicy(Qt::NoFocus);
    expandTimer_.setSingleShot(true);
    dismissTimer_.setSingleShot(true);
    connect(&expandTimer_,&QTimer::timeout,this,&TextFloatWindow::expand);
    connect(&dismissTimer_,&QTimer::timeout,this,&QWidget::hide);
}

void TextFloatWindow::load(const QString& path)
{
    hide();
    file_=path;
    pages_.clear();
    current_.clear();
    QFile f(path);
    QJsonObject obj;
    if(f.open(QIODevice::ReadOnly) && f.size()<=1024*1024)obj=QJsonDocument::fromJson(f.readAll()).object();
    for(const auto& entry:obj.value("pages").toArray()){
        const auto id=entry.toString();
        if(!id.isEmpty() && !pages_.contains(id) && palette_.localTextPage(id))pages_.append(id);
    }
    const auto value=obj.value("mode").toInt();
    mode_=value>=0 && value<=2 ? TextFloatMode(value) : TextFloatMode::Selection;
    offset_={std::clamp(obj.value("x").toInt(defaultOffset.x()),-65535,65535),
             std::clamp(obj.value("y").toInt(defaultOffset.y()),-65535,65535)};
    emit modeChanged(mode_);
}

bool TextFloatWindow::save(const QStringList& ids,TextFloatMode mode,const QPoint& offset)
{
    const QJsonObject obj{{"pages",QJsonArray::fromStringList(ids)},{"mode",int(mode)},
                          {"x",offset.x()},{"y",offset.y()}};
    const auto bytes=QJsonDocument(obj).toJson(QJsonDocument::Compact);
    QSaveFile file(file_);
    if(!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit()){
        emit saveFailed(QStringLiteral("文本悬浮窗设置未保存：%1").arg(file.errorString()));
        return false;
    }
    pages_=ids;
    offset_=offset;
    if(mode_!=mode){mode_=mode;emit modeChanged(mode_);}
    return true;
}

QStringList TextFloatWindow::visiblePages() const
{
    QStringList ids;
    for(const auto& id:pages_)if(palette_.localTextPage(id))ids.append(id);
    if(ids.isEmpty()){
        const auto id=palette_.defaultTextPage();
        if(!id.isEmpty())ids.append(id);
    }
    return ids;
}

bool TextFloatWindow::addPage(const QString& id)
{
    if(!palette_.localTextPage(id))return false;
    auto ids=pages_;
    if(!ids.contains(id))ids.append(id);
    if(ids!=pages_ && !save(ids,mode_,offset_))return false;
    current_=id;
    if(isVisible())hide();
    return true;
}

bool TextFloatWindow::resetPosition()
{
    if(!save(pages_,mode_,defaultOffset))return false;
    if(isVisible())present(anchor_);
    return true;
}

void TextFloatWindow::place(const QPoint& point)
{
    move(std::clamp(point.x(),area_.left(),std::max(area_.left(),area_.right()-width()+1)),
         std::clamp(point.y(),area_.top(),std::max(area_.top(),area_.bottom()-height()+1)));
}

void TextFloatWindow::present(const QPoint& anchor)
{
    hide();
    auto* screen=QGuiApplication::screenAt(anchor);
    if(!screen)screen=QGuiApplication::primaryScreen();
    if(!screen || visiblePages().isEmpty())return;
    area_=screen->availableGeometry();
    anchor_=anchor;
    const auto preferred=anchor+offset_;
    setFixedSize(marker,marker);
    place(preferred);
    // Clamping at an edge must not expand the marker under the pointer.
    if(geometry().contains(anchor)){
        const int dx=anchor.x()>area_.center().x() ? -marker-8 : 8;
        place(anchor+QPoint(dx,0));
    }
    setProperty("expanded",false);
    setAccessibleName(QStringLiteral("移入展开动作页，按住拖动调整位置"));
    dismissTimer_.start(3500);
    show();
}

void TextFloatWindow::expand()
{
    if(!isVisible() || pressed_ || content_)return;
    expandTimer_.stop();
    dismissTimer_.stop();
    displayPage(current_);
}

void TextFloatWindow::displayPage(const QString& id)
{
    const auto ids=visiblePages();
    if(ids.isEmpty()){hide();return;}
    current_=ids.contains(id) ? id : ids.first();
    const auto* page=palette_.localTextPage(current_);
    if(!page){hide();return;}
    const auto oldPosition=pos();
    if(content_){content_->hide();content_->deleteLater();}
    content_=new QWidget(this);
    content_->setObjectName("textFloatContent");
    const int count=palette_.textPageSlotCount(current_);
    const int side=std::max(1,std::min({66,area_.width()/4,(area_.height()-header)/4}));
    setFixedSize(side*4,header+side*(count/4));
    place(oldPosition);
    content_->setGeometry(rect());
    setProperty("expanded",true);
    setProperty("pageId",current_);
    setAccessibleName(page->title);
    content_->setStyleSheet(QStringLiteral(
        "#textFloatContent { background:#cecece; }"
        "#textFloatContent QLabel { background:transparent; color:#505050; font-size:12px; padding:0; }"
        "#textFloatContent QPushButton { background:transparent; border:0; padding:0; border-radius:0; color:#666; }"
        "#textFloatContent QPushButton:hover { background:#b9e5ff; }"
        "#textFloatContent QPushButton:checked { color:#222; }"));
    const auto control=[&](int n,const char* name,const QString& tip,int icon){
        auto* b=new QPushButton(content_);
        b->setObjectName(name);
        b->setFocusPolicy(Qt::NoFocus);
        b->setGeometry(width()-n*25-2,2,25,26);
        b->setIcon(controlIcon(icon));
        b->setIconSize(QSize(18,18));
        b->setAccessibleName(tip);
        b->setToolTip(tip);
        return b;
    };
    auto* closeButton=control(1,"textFloatClose",QStringLiteral("关闭文本悬浮窗"),4);
    connect(closeButton,&QPushButton::clicked,this,[this]{hide();emit disabled();});
    const QStringList tips{QStringLiteral("文本选择模式"),QStringLiteral("文本选择或输入模式"),QStringLiteral("总是显示模式")};
    auto* modeButton=control(2,"textFloatMode",tips[int(mode_)]+QStringLiteral("，点击切换弹出模式"),int(mode_));
    modeButton->setProperty("mode",int(mode_));
    connect(modeButton,&QPushButton::clicked,this,[this]{
        if(save(pages_,TextFloatMode((int(mode_)+1)%3),offset_))displayPage(current_);
    });
    auto* remove=control(3,"textFloatRemove",QStringLiteral("从文本悬浮窗移除当前页"),3);
    remove->setEnabled(pages_.contains(current_));
    connect(remove,&QPushButton::clicked,this,[this]{
        auto next=pages_;
        const int index=int(visiblePages().indexOf(current_));
        if(!next.removeAll(current_) || !save(next,mode_,offset_))return;
        const auto available=visiblePages();
        displayPage(available.value(std::min(index,int(available.size())-1)));
    });
    const int index=int(ids.indexOf(current_));
    const int dots=std::min(7,int(ids.size()));
    const int start=std::clamp(index-dots/2,0,int(ids.size())-dots);
    const int left=std::min((width()-10*dots)/2,width()-80-10*dots);
    auto* title=new QLabel(content_);
    title->setAttribute(Qt::WA_TransparentForMouseEvents);
    title->setTextFormat(Qt::PlainText);
    title->setGeometry(6,0,std::max(0,left-8),header);
    for(int i=0;i<dots;++i){
        const auto pageId=ids[start+i];
        auto* dot=new QPushButton(content_);
        dot->setObjectName("textFloatDot");
        dot->setFocusPolicy(Qt::NoFocus);
        dot->setGeometry(left+10*i,4,10,22);
        dot->setProperty("pageId",pageId);
        dot->setCheckable(true);
        dot->setChecked(pageId==current_);
        dot->setStyleSheet("QPushButton#textFloatDot { font-size:9px; color:#999; } QPushButton#textFloatDot:checked { color:#333; }");
        dot->setText(QStringLiteral("●"));
        dot->setToolTip(palette_.localTextPage(pageId)->title);
        dot->setAccessibleName(dot->toolTip());
        connect(dot,&QPushButton::clicked,this,[this,pageId]{displayPage(pageId);});
    }
    for(int i=0;i<count;++i){
        const auto action=page->actionIds.value(i);
        auto* tile=palette_.createTextFloatButton(content_,action);
        if(!tile)continue;
        tile->setProperty("slot",i);
        tile->setFixedSize(side,side);
        tile->move(i%4*side,header+i/4*side);
        connect(tile,&QPushButton::clicked,this,[this,action]{
            if(!isVisible())return;
            hide();
            emit runRequested(action);
        });
    }
    title->ensurePolished();
    title->setText(title->fontMetrics().elidedText(page->title,Qt::ElideRight,title->width()));
    content_->show();
    update();
}

void TextFloatWindow::wheelEvent(QWheelEvent* e)
{
    if(!content_ || !e->angleDelta().y()){e->ignore();return;}
    const auto ids=visiblePages();
    if(ids.size()>1){
        const auto next=ids.indexOf(current_)+(e->angleDelta().y()>0 ? -1 : 1);
        displayPage(ids[(next+ids.size())%ids.size()]);
    }
    e->accept();
}
void TextFloatWindow::enterEvent(QEnterEvent*)
{
    dismissTimer_.stop();
    if(!content_ && !pressed_)expandTimer_.start(160);
}
void TextFloatWindow::leaveEvent(QEvent*)
{
    expandTimer_.stop();
    if(!pressed_)dismissTimer_.start(500);
}
void TextFloatWindow::mousePressEvent(QMouseEvent* e)
{
    if(e->button()!=Qt::LeftButton || (content_ && e->position().y()>=header)){e->ignore();return;}
    expandTimer_.stop();
    dismissTimer_.stop();
    pressed_=true;
    press_=e->globalPosition().toPoint();
    origin_=pos();
}
void TextFloatWindow::mouseMoveEvent(QMouseEvent* e)
{
    if(!pressed_)return;
    const auto delta=e->globalPosition().toPoint()-press_;
    if(!dragging_ && delta.manhattanLength()<QApplication::startDragDistance())return;
    dragging_=true;
    place(origin_+delta);
}
void TextFloatWindow::mouseReleaseEvent(QMouseEvent* e)
{
    if(!pressed_ || e->button()!=Qt::LeftButton)return;
    pressed_=false;
    if(dragging_){
        dragging_=false;
        if(!save(pages_,mode_,pos()-anchor_))place(origin_);
        if(!rect().contains(e->position().toPoint()))dismissTimer_.start(500);
    }else expand();
}
void TextFloatWindow::hideEvent(QHideEvent*)
{
    expandTimer_.stop();
    dismissTimer_.stop();
    dragging_=pressed_=false;
    if(content_){content_->hide();content_->deleteLater();content_=nullptr;}
}
void TextFloatWindow::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(255,255,255,230),1.4));
    p.setBrush(QColor(98,98,98,195));
    if(!content_)p.drawEllipse(rect().adjusted(1,1,-1,-1));
    else p.fillRect(rect(),QColor("#cecece"));
}
}
