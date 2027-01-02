#include "palettewindow.h"
#include "panelappearance.h"
#include "paneltools.h"
#include "vectoricon.h"
#include <QDesktopServices>
#include <QUrl>
#include "actionicon.h"
#include "actioncaption.h"
#include "searchicon.h"
#include "platform.h"
#include "actionslotdrag.h"
#include "actionclipboard.h"
#include "pinyinsearch.h"
#include <QKeyEvent>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QCursor>
#include <QContextMenuEvent>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QGridLayout>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPointer>
#include <QShowEvent>
#include <QStylePainter>
#include <QStyleOptionButton>
#include <QPushButton>
#include <QScreen>
#include <QSysInfo>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>
#include <functional>

namespace ap {
namespace {
void clearLayout(QLayout* layout)
{
    while (auto* item = layout->takeAt(0)) {
        if (item->widget()) { item->widget()->hide(); item->widget()->deleteLater(); }
        if (item->layout()) clearLayout(item->layout());
        delete item;
    }
}
class PageDot final : public QPushButton {
public:
    PageDot()
    {
        setObjectName("pageDot");
        setFixedSize(10,10);
        setAutoDefault(false);
        setCheckable(true);
    }
protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor(0,0,0,65),0.7));
        painter.setBrush(isChecked()?QColor(Qt::white):QColor(130,130,130,175));
        const qreal radius=underMouse()||hasFocus()?4.0:3.0;
        painter.drawEllipse(QPointF(width()/2.0,height()/2.0),radius,radius);
    }
};

class Tile : public QPushButton {
public:
    QString symbol, caption, pageId, triggerKey;
    int slot = -1;
    bool empty = false;
    PanelSettings appearance;
    QImage image;
    ActionAdornment adornment;
    bool externalDropHighlight = false;
    std::function<void(const QString&)> onExternalDrop;
    void setAdornment(const ActionAdornment& value)
    {
        adornment=value;setProperty("badgeText",value.text);setProperty("badgeIcon",value.icon);
        setAccessibleDescription(value.text.isEmpty()?QString():QStringLiteral("徽标：%1").arg(value.text));
        hideZoom();update();QTimer::singleShot(0,this,[this]{showZoom();});
    }
    explicit Tile(QWidget* parent = nullptr) : QPushButton(parent)
    {
        setFixedSize(76, 70); setAcceptDrops(true); setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
        setStyleSheet(QStringLiteral("QPushButton { background:transparent; border:0; padding:0; border-radius:0; }"));
    }
    ~Tile() override { delete zoom_.data(); }
    void dismissZoom() { hideZoom(); }
protected:
    void enterEvent(QEnterEvent* event) override
    {
        QPushButton::enterEvent(event);QTimer::singleShot(0,this,[this]{showZoom();});
    }
    void leaveEvent(QEvent* event) override { hideZoom();QPushButton::leaveEvent(event); }
    void hideEvent(QHideEvent* event) override { hideZoom();QPushButton::hideEvent(event); }
    void changeEvent(QEvent* event) override
    {
        if(event->type()==QEvent::EnabledChange){hideZoom();if(isEnabled())QTimer::singleShot(0,this,[this]{showZoom();});}QPushButton::changeEvent(event);
    }
    void resizeEvent(QResizeEvent* event) override { hideZoom();QPushButton::resizeEvent(event);QTimer::singleShot(0,this,[this]{showZoom();}); }
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
        QPainterPath shape;shape.addRoundedRect(QRectF(rect()),appearance.cornerRadius,appearance.cornerRadius);p.setClipPath(shape);
        p.fillPath(shape,QColor(empty?appearance.emptyButtonColor:appearance.buttonColor));
        if(!empty&&appearance.buttonSpacing==0&&appearance.cornerRadius==0){p.setPen(QColor(0,0,0,12));p.drawLine(width()-1,0,width()-1,height()-1);p.drawLine(0,height()-1,width()-1,height()-1);}
        if (underMouse() || isDown()) {
            QColor hover(empty?appearance.emptyHoverColor:appearance.hoverColor);if(isDown())hover=hover.darker(110);p.fillPath(shape,hover);
        }
        if(hasFocus()){QPen pen(QColor(appearance.toolbarTextColor));pen.setStyle(Qt::DotLine);p.setPen(pen);p.setBrush(Qt::NoBrush);p.drawRoundedRect(rect().adjusted(2,2,-3,-3),appearance.cornerRadius,appearance.cornerRadius);}
        if(externalDropHighlight){QPen pen(QColor("#2563eb"),2);p.setPen(pen);p.setBrush(QColor(37,99,235,34));p.drawRoundedRect(rect().adjusted(1,1,-2,-2),appearance.cornerRadius,appearance.cornerRadius);}
        if (empty && !underMouse()) return;
        p.setOpacity(isEnabled() ? 1.0 : 0.4);
        p.setPen(QColor(appearance.iconColor));
        QFont iconFont("Segoe UI Symbol", empty ? 19 : 23); p.setFont(iconFont);
        const bool hideName=appearance.hideNames&&(!symbol.isEmpty()||!image.isNull())&&!empty;
        const bool compact=height()<62 && (objectName()=="dashboardAction" || objectName()=="textFloatAction" || objectName()=="floatingAction");
        if(compact){iconFont.setPixelSize(20);p.setFont(iconFont);}
        const bool textOnly=!empty && symbol.isEmpty() && image.isNull();
        const bool multiline=!empty && actionCaption(caption).contains('\n');
        const int textSpace=multiline?qMin(40,height()/2):(compact?21:28);
        const int iconHeight=hideName?height()-8:multiline?qMax(1,height()-textSpace-5):
            compact ? height()-26 : std::max(28,height()-34);
        const QRect iconRect(0,4,width(),iconHeight);const auto glyph=empty?QStringLiteral("＋"):symbol;
        if(!empty&&!image.isNull()){
            const int side=std::max(1,std::min({32,iconRect.width()-8,iconRect.height()-4}));const QSize scaled=image.size().scaled(side,side,Qt::KeepAspectRatio);
            const QRect target(iconRect.center().x()-scaled.width()/2,iconRect.center().y()-scaled.height()/2,scaled.width(),scaled.height());
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            if(appearance.iconShadow){auto shadow=image.convertToFormat(QImage::Format_ARGB32_Premultiplied);QPainter tint(&shadow);tint.setCompositionMode(QPainter::CompositionMode_SourceIn);tint.fillRect(shadow.rect(),QColor(0,0,0,65));tint.end();p.drawImage(target.translated(1,2),shadow);}
            p.drawImage(target,image);
        }else{
            if(appearance.iconShadow&&!empty){p.setPen(QColor(0,0,0,65));p.drawText(iconRect.translated(1,2),Qt::AlignCenter,glyph);p.setPen(QColor(appearance.iconColor));}
            p.drawText(iconRect,Qt::AlignCenter,glyph);
        }
        if(!empty){
            if(!triggerKey.isEmpty()){
                QFont keyFont("Segoe UI");
                keyFont.setPixelSize(triggerKey.size()>3 ? 10 : 13);
                p.setFont(keyFont);
                p.setPen(QColor("#ff8a00"));
                const auto label=triggerKey=="Backspace" ? QStringLiteral("⌫") : triggerKey;
                p.drawText(QRect(3,1,width()-6,16),Qt::AlignLeft|Qt::AlignVCenter,label);
            }
            paintActionBadges(p,rect(),adornment,triggerKey.isEmpty()?2:18);
        }
        if(hideName)return;
        QFont textFont=QApplication::font();QStringList families;for(const auto& family:{appearance.fontFamily,appearance.fontFamily2})if(!family.trimmed().isEmpty())families.append(family);
        if(!families.isEmpty())textFont.setFamilies(families);textFont.setPixelSize(appearance.fontSize);textFont.setWeight(static_cast<QFont::Weight>(appearance.fontWeight));
        const auto label = empty ? QStringLiteral("添加动作") : caption;
        const int inset=triggerKey.isEmpty()?3:17;
        const auto area=textOnly?rect().adjusted(3,inset,-3,-3):
            QRect(3,height()-textSpace,width()-6,textSpace-1);
        const auto layout=fitCaption(label,area.size(),textFont,appearance.shrinkText);
        p.setFont(layout.font);p.setPen(QColor(appearance.textColor));
        p.drawText(area,textOnly?Qt::AlignCenter:Qt::AlignHCenter|Qt::AlignTop,layout.text);
    }
    void dragEnterEvent(QDragEnterEvent* event) override
    {
        if(!empty && isEnabled() && onExternalDrop && event->mimeData()
            && !event->mimeData()->hasFormat(QStringLiteral("application/x-actionpanel-slot"))
            && (event->mimeData()->hasUrls() || event->mimeData()->hasText())){
            externalDropHighlight=true; update(); event->acceptProposedAction(); return;
        }
        QPushButton::dragEnterEvent(event);
    }
    void dragLeaveEvent(QDragLeaveEvent* event) override
    {
        if(externalDropHighlight){externalDropHighlight=false; update();}
        QPushButton::dragLeaveEvent(event);
    }
    void dropEvent(QDropEvent* event) override
    {
        externalDropHighlight=false; update();
        if(!empty && isEnabled() && onExternalDrop && event->mimeData()
            && !event->mimeData()->hasFormat(QStringLiteral("application/x-actionpanel-slot"))){
            QString payload;
            if(event->mimeData()->hasUrls()){
                QStringList paths;
                for(const auto& url : event->mimeData()->urls()){
                    paths.append(url.isLocalFile() ? QDir::toNativeSeparators(url.toLocalFile()) : url.toString());
                }
                payload=paths.join(QLatin1Char('\n'));
            }else if(event->mimeData()->hasText()){
                payload=event->mimeData()->text();
            }
            if(!payload.isEmpty()){
                event->acceptProposedAction();
                onExternalDrop(payload);
                return;
            }
        }
        QPushButton::dropEvent(event);
    }
    void mousePressEvent(QMouseEvent* event) override { hideZoom();QPushButton::mousePressEvent(event); }
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        QPushButton::mouseReleaseEvent(event);QTimer::singleShot(0,this,[this]{showZoom();});
    }
    void mouseMoveEvent(QMouseEvent* event) override
    {
        QPushButton::mouseMoveEvent(event);
        if(event->buttons()==Qt::NoButton)showZoom();
    }
private:
    void hideZoom() { if(zoom_)zoom_->hide(); }
    void showZoom()
    {
        if(!appearance.hoverZoom||empty||!isEnabled()||!underMouse()||isDown()||!isVisible()||!parentWidget())return;
        if(!zoom_){zoom_=new QLabel(parentWidget());zoom_->setObjectName("hoverZoomPreview");zoom_->setAttribute(Qt::WA_TransparentForMouseEvents);zoom_->setFocusPolicy(Qt::NoFocus);zoom_->setScaledContents(true);}
        // A mouse-transparent preview preserves the original hit area and layout during zoom.
        const QSize enlarged=QSize(qRound(width()*1.12),qRound(height()*1.12)).boundedTo(parentWidget()->size());
        QRect target(geometry().center()-QPoint(enlarged.width()/2,enlarged.height()/2),enlarged);
        target.moveLeft(std::clamp(target.left(),0,std::max(0,parentWidget()->width()-target.width())));
        target.moveTop(std::clamp(target.top(),0,std::max(0,parentWidget()->height()-target.height())));
        zoom_->setPixmap(grab());zoom_->setGeometry(target);zoom_->raise();zoom_->show();
    }
    QPointer<QLabel> zoom_;
};
Tile* pageActionButton(QWidget* parent,const Action* action,const PanelSettings& appearance,
                       const ActionAdornment& badge,bool busy,const char* name)
{
    auto* button=new Tile(parent);
    button->setObjectName(name);
    button->setAutoDefault(false);
    button->setAcceptDrops(false);
    button->setProperty("actionId",action->id);
    button->setAccessibleName(actionCaption(action->title));
    button->setToolTip(actionCaption(action->title)+'\n'+action->description);
    button->appearance=appearance;
    button->appearance.buttonSpacing=0;
    button->appearance.cornerRadius=0;
    button->appearance.hoverZoom=false;
    button->caption=action->title;
    button->symbol=action->icon;
    button->image=actionImage(action->iconFile,action->icon,appearance.iconColor);
    button->setAdornment(badge);
    button->setEnabled(!busy);
    return button;
}

// Keep every page in the layout, but only allocate buttons and decode icons
// for pages in the viewport. Large profiles may contain hundreds of pages.
class PageDashboard final : public QDialog {
public:
    PageDashboard(QWidget* parent,const Document& doc,const QMap<QString,ActionAdornment>& badges,
                  const QStringList& global,const QStringList& local,const QRect& screen,
                  bool busy,std::function<void(QString)> run)
        : QDialog(parent,Qt::Tool|Qt::FramelessWindowHint|Qt::WindowStaysOnTopHint),
          document_(doc),badges_(badges),busy_(busy),run_(std::move(run))
    {
        setObjectName("pageDashboard");
        setWindowTitle(QStringLiteral("仪表盘视图"));
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_DeleteOnClose);
        setGeometry(screen);
        auto* layout=new QVBoxLayout(this);
        layout->setContentsMargins(0,0,0,0);
        scroll_=new QScrollArea;
        scroll_->setObjectName("dashboardScroll");
        scroll_->setFrameShape(QFrame::NoFrame);
        scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll_->setStyleSheet("QScrollArea#dashboardScroll, QWidget#dashboardSurface, QWidget#dashboardViewport { background:transparent; border:none; }");
        scroll_->viewport()->setObjectName("dashboardViewport");
        scroll_->viewport()->setAutoFillBackground(false);
        layout->addWidget(scroll_);
        surface_=new QWidget;
        surface_->setObjectName("dashboardSurface");
        scroll_->setWidget(surface_);
        surface_->setAutoFillBackground(false);
        surface_->installEventFilter(this);
        scroll_->viewport()->installEventFilter(this);
        const int width=std::max(1,screen.width()-std::clamp(screen.width()/8,48,120));
        // Four columns per page, three rows for global pages and four for context.
        const int widest=std::max(int(global.size()),int(local.size()));
        const int preferred=std::min(widest,std::max(1,(width+12)/(4*48+12)));
        const int ideal=(width-(preferred-1)*12)/(4*std::max(1,preferred));
        const int rows=(global.isEmpty() ? 0 : 3)+(local.isEmpty() ? 0 : 4);
        const int fitHeight=std::max(52,(screen.height()-96)/std::max(1,rows));
        const int side=std::clamp(ideal,48,std::min({76,fitHeight,std::max(48,document_.panel.tileWidth)}));
        const int height=std::max(48,std::min(side,document_.panel.tileHeight));
        cell_=QSize(side,height);
        const int perRow=std::max(1,(width+12)/(side*4+12));
        int y=0;
        const auto place=[&](const QStringList& ids,bool top){
            const int pageHeight=(top ? 3 : 4)*height;
            for(int i=0;i<ids.size();i+=perRow){
                const int count=std::min(perRow,int(ids.size())-i);
                const int left=(width-count*(4*side+12)+12)/2;
                for(int j=0;j<count;++j)
                    pages_.append(PageBox{ids[i+j],top,QRect(left+j*(4*side+12),y,4*side,pageHeight)});
                y+=pageHeight+12;
            }
        };
        place(global,true);
        if(!global.isEmpty() && !local.isEmpty())y+=20;
        place(local,false);
        const int total=std::max(screen.height(),y+20);
        for(auto& page:pages_)page.rect.translate(0,(total-y+12)/2);
        surface_->setFixedSize(width,total);
        scroll_->setAlignment(Qt::AlignCenter);
        connect(scroll_->verticalScrollBar(),&QScrollBar::valueChanged,this,[this]{refresh();});
        setFocusPolicy(Qt::StrongFocus);
    }

    void setRunning(bool busy)
    {
        busy_=busy;
        for(auto* button:surface_->findChildren<QPushButton*>("dashboardAction"))button->setEnabled(!busy);
    }

protected:
    void showEvent(QShowEvent* event) override
    {
        QDialog::showEvent(event);
        refresh();
    }
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.fillRect(rect(),QColor(0,0,0,143));
    }
    void mousePressEvent(QMouseEvent* event) override
    {
        event->accept();
        reject();
    }
    bool eventFilter(QObject* obj,QEvent* event) override
    {
        if(event->type()==QEvent::MouseButtonPress){
            reject();
            return true;
        }
        if(event->type()==QEvent::Resize && isVisible())
            QTimer::singleShot(0,this,[this]{refresh();});
        return QDialog::eventFilter(obj,event);
    }
    void keyPressEvent(QKeyEvent* event) override
    {
        auto* bar=scroll_->verticalScrollBar();
        if(event->key()==Qt::Key_PageDown)bar->triggerAction(QAbstractSlider::SliderPageStepAdd);
        else if(event->key()==Qt::Key_PageUp)bar->triggerAction(QAbstractSlider::SliderPageStepSub);
        else QDialog::keyPressEvent(event);
    }

private:
    struct PageBox {
        QString id;
        bool global;
        QRect rect;
        QWidget* widget=nullptr;
    };
    void refresh()
    {
        const QRect view(-surface_->pos(),scroll_->viewport()->size());
        for(auto& page:pages_){
            if(!view.intersects(page.rect)){
                if(page.widget){
                    page.widget->hide();
                    page.widget->deleteLater();
                    page.widget=nullptr;
                }
                continue;
            }
            if(page.widget)continue;
            const auto* pageData=findPage(document_,page.id);
            if(!pageData)continue;
            auto* pane=new QWidget(surface_);
            page.widget=pane;
            pane->setObjectName("dashboardPage");
            pane->setAccessibleName(pageData->title);
            pane->setProperty("pageId",page.id);
            pane->setProperty("region",page.global ? "global" : "context");
            pane->setGeometry(page.rect);
            pane->setStyleSheet("QWidget#dashboardPage { background:rgba(255,255,255,115); }");
            pane->installEventFilter(this);
            const int count=page.global ? GlobalSlots : PageSlots;
            for(int i=0;i<count;++i){
                const auto* action=findAction(document_,pageData->actionIds.value(i));
                if(!action)continue; // Empty cells dismiss the dashboard like the gaps.
                auto* button=pageActionButton(pane,action,document_.panel,badges_.value(action->id),busy_,"dashboardAction");
                button->setProperty("slot",i);
                button->setFixedSize(cell_);
                button->move(i%4*cell_.width(),i/4*cell_.height());
                connect(button,&QPushButton::clicked,this,[this,id=action->id]{
                    if(busy_ || !isVisible())return;
                    const auto run=run_;
                    accept();
                    run(id);
                });
            }
            pane->show();
        }
    }
    Document document_;
    QMap<QString,ActionAdornment> badges_;
    bool busy_;
    std::function<void(QString)> run_;
    QScrollArea* scroll_;
    QWidget* surface_;
    QVector<PageBox> pages_;
    QSize cell_;
};

enum class PanelSymbol { Settings, Phone, Guide, Menu, Sync, User, Pin, Close, Search, Lock, Tools, Back, Editor, Block };

enum class UserGlyph { Home, Phone, Connect, Disconnect, Send, State, Unknown };

void drawPhoneSymbol(QPainter& painter,const QColor& color)
{
    for (const auto& origin : {QPoint(2,2),QPoint(2,12),QPoint(12,2)}) {
        painter.drawRect(QRect(origin,QSize(6,6)));
        painter.fillRect(QRect(origin+QPoint(2,2),QSize(2,2)),color);
    }
    painter.fillRect(11,11,3,3,color);
    painter.fillRect(16,11,3,6,color);
    painter.fillRect(11,16,5,3,color);
}

QIcon userIcon(UserGlyph glyph, const QColor& color = QColor("#252525"))
{
    QPixmap icon(64,64);
    icon.fill(Qt::transparent);
    QPainter p(&icon);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(3.2,3.2);
    p.setPen(QPen(color,1.4,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    if (glyph==UserGlyph::State || glyph==UserGlyph::Unknown) {
        if (glyph==UserGlyph::State) p.setBrush(color);
        p.drawEllipse(QPointF(10,10),6.5,6.5);
    } else if (glyph==UserGlyph::Home) {
        p.drawPolyline(QPolygonF{{1,9},{10,1.5},{19,9}});
        p.drawPolyline(QPolygonF{{3,8},{3,18},{8,18},{8,12},{12,12},{12,18},{17,18},{17,8}});
    } else if (glyph==UserGlyph::Phone) {
        drawPhoneSymbol(p,color);
    } else if (glyph==UserGlyph::Send) {
        p.drawPolygon(QPolygonF{{1,10},{19,1},{14,19},{8,13},{8,17},{6,12}});
        p.drawLine(6,12,18,2);
    } else {
        p.translate(10,10);
        p.rotate(45);
        p.drawRoundedRect(QRectF(-3.2,-10,6.4,9),3,3);
        p.drawRoundedRect(QRectF(-3.2,1,6.4,9),3,3);
        if (glyph==UserGlyph::Connect) p.drawLine(0,-5,0,5);
        else p.drawLine(-10,0,10,0);
    }
    p.end();
    QIcon result;
    result.addPixmap(icon, QIcon::Normal);
    result.addPixmap(icon, QIcon::Disabled);
    return result;
}

enum class MenuGlyph { Apps, Keyboard, Text, Sync, History, Tools, Folder, Recycle, Export, ResetNotes, Guide,
                       Feedback, Update, About, Exit, Edit, Settings, Circle, Gesture };

QIcon menuIcon(MenuGlyph glyph)
{
    QPixmap image(64,64);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(3.2,3.2);
    const QColor color=glyph==MenuGlyph::Exit ? QColor("#dc8000") : QColor("#222222");
    p.setPen(QPen(color,1.4,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    switch (glyph) {
    case MenuGlyph::Apps:
        for (int y:{2,8,14}) for (int x:{2,8,14}) p.fillRect(x,y,4,4,color);
        break;
    case MenuGlyph::Keyboard:
        p.drawRoundedRect(QRectF(1,4,18,12),1,1);
        for (int y:{7,10}) for (int x:{4,7,10,13,16}) p.drawPoint(x,y);
        p.drawLine(6,13,14,13);
        break;
    case MenuGlyph::Text:
        p.drawRoundedRect(QRectF(1,3,18,14),1,1);
        p.drawPolyline(QPolygonF{{4,14},{7,6},{10,14}});
        p.drawLine(5,11,9,11);
        p.drawEllipse(QPointF(14,11.5),2,2);
        p.drawLine(16,9,16,14);
        break;
    case MenuGlyph::History:
        p.drawEllipse(QPointF(10,10),8,8);
        p.drawPolyline(QPolygonF{{10,5},{10,10},{14,12}});
        break;
    case MenuGlyph::Sync:
        p.drawArc(QRectF(2,2,16,16),15*16,150*16);
        p.drawArc(QRectF(2,2,16,16),195*16,150*16);
        p.drawPolyline(QPolygonF{{18,3},{18,8},{13,8}});
        p.drawPolyline(QPolygonF{{2,17},{2,12},{7,12}});
        break;
    case MenuGlyph::Tools:
        p.drawPolygon(QPolygonF{{2,16},{11,7},{13,9},{4,18}});
        p.drawPolyline(QPolygonF{{11,7},{8,4},{11,1},{19,9},{16,12},{13,9}});
        break;
    case MenuGlyph::Folder:
        p.drawPolyline(QPolygonF{{2,16},{2,4},{8,4},{10,6},{17,6}});
        p.drawPolygon(QPolygonF{{2,16},{5,8},{19,8},{16,16}});
        break;
    case MenuGlyph::Recycle:
        p.drawPolyline(QPolygonF{{5,6},{6,18},{14,18},{15,6}});
        p.drawPolyline(QPolygonF{{7,4},{8,2},{12,2},{13,4}});
        p.drawLine(3,5,17,5); p.drawLine(9,8,9,15); p.drawLine(11,8,11,15);
        break;
    case MenuGlyph::ResetNotes:
        p.drawArc(QRectF(2,3,16,15),-128*16,268*16);
        p.drawPolyline(QPolygonF{{2,1},{2,7},{8,7}});
        break;
    case MenuGlyph::Export:
        p.drawPolyline(QPolygonF{{13,6},{9,2},{3,2},{3,18},{13,18},{13,15}});
        p.drawLine(8,11,19,11);
        p.drawPolyline(QPolygonF{{16,8},{19,11},{16,14}});
        break;
    case MenuGlyph::Guide:
        p.drawRect(2,3,8,14); p.drawLine(6,4,6,16); p.drawLine(2,7,10,7);
        p.drawPolygon(QPolygonF{{10,4},{14,3},{18,16},{14,17}});
        break;
    case MenuGlyph::Feedback:
        p.drawPolygon(QPolygonF{{2,2},{18,2},{18,14},{9,14},{5,18},{5,14},{2,14}});
        break;
    case MenuGlyph::Update:
        p.drawPolyline(QPolygonF{{3,13},{3,18},{17,18},{17,13}});
        p.drawLine(10,2,10,13);
        p.drawPolyline(QPolygonF{{5,8},{10,13},{15,8}});
        break;
    case MenuGlyph::About:
        p.drawEllipse(QPointF(10,4),1.6,1.6);
        p.drawPolyline(QPolygonF{{8,8},{10,8},{10,17}});
        p.drawLine(7,17,13,17);
        break;
    case MenuGlyph::Exit:
        p.drawPolyline(QPolygonF{{10,3},{3,3},{3,17},{10,17}});
        p.drawLine(8,10,19,10); p.drawPolyline(QPolygonF{{15,6},{19,10},{15,14}});
        break;
    case MenuGlyph::Edit:
        p.drawPolygon(QPolygonF{{2,18},{3,14},{15,2},{18,5},{6,17}});
        p.drawLine(4,13,7,16);
        break;
    case MenuGlyph::Settings:
    case MenuGlyph::Circle:
        p.drawEllipse(QPointF(10,10),7,7);
        p.drawEllipse(QPointF(10,10),2.5,2.5);
        p.translate(10,10);
        for(int i=0;i<8;++i) {
            if (glyph==MenuGlyph::Circle) p.drawLine(0,3,0,7);
            else p.drawLine(0,7,0,9);
            p.rotate(45);
        }
        break;
    case MenuGlyph::Gesture:
        p.drawPolyline(QPolygonF{{2,4},{8,15},{13,7},{18,17}});
        p.drawEllipse(QPointF(13,7),2,2);
        break;
    }
    p.end();
    return QIcon(image);
}

class ContextTitleButton final : public QPushButton {
public:
    ContextTitleButton()
    {
        setObjectName("contextTitle");
        setProperty("panelTool",true);
        setFixedHeight(24);
        setIconSize(QSize(16,16));
        setAutoDefault(false);
    }
protected:
    void paintEvent(QPaintEvent*) override
    {
        QStyleOptionButton option;
        initStyleOption(&option);
        const int iconWidth=option.icon.isNull()?0:option.iconSize.width()+4;
        const auto title=text().replace("&&","&");
        option.text=fontMetrics().elidedText(title,Qt::ElideRight,qMax(0,width()-iconWidth-3)).replace("&","&&");
        QStylePainter painter(this);
        painter.drawControl(QStyle::CE_PushButton,option);
    }
};

class PanelBrand final : public QLabel {
public:
    PanelBrand() : QLabel("ActionPanel") {}
protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QLabel::resizeEvent(event);
        const auto title = QStringLiteral("ActionPanel");
        setText(fontMetrics().horizontalAdvance(title) <= width() ? title : QStringLiteral("AP"));
    }
};

class PanelIconButton final : public QPushButton {
public:
    explicit PanelIconButton(PanelSymbol symbol,QWidget* parent=nullptr):QPushButton(parent),symbol_(symbol)
    {
        setAutoDefault(false);
        setProperty("panelTool",true);
    }
protected:
    void paintEvent(QPaintEvent* event) override
    {
        QPushButton::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const auto color=palette().color(QPalette::ButtonText);
        const qreal side=std::min({18,width()-1,height()-1});
        painter.translate(width()/2.0,height()/2.0+(isDown()?0.7:0.0));
        painter.scale(side/20.0,side/20.0);
        if(symbol_==PanelSymbol::Pin&&!isChecked())painter.rotate(36);
        painter.translate(-10,-10);
        painter.setPen(QPen(color,1.65,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        const auto dot=[&](qreal x,qreal y,qreal radius){
            painter.save();
            painter.setPen(Qt::NoPen);
            painter.setBrush(color);
            painter.drawEllipse(QPointF(x,y),radius,radius);
            painter.restore();
        };
        QPainterPath path;
        switch(symbol_){
        case PanelSymbol::Settings:
            painter.drawEllipse(QPointF(10,10),2.6,2.6);
            painter.drawEllipse(QPointF(10,10),6.2,6.2);
            painter.save();
            painter.translate(10,10);
            painter.setPen(QPen(color,2.5,Qt::SolidLine,Qt::FlatCap));
            for(int i=0;i<8;++i){
                painter.drawLine(QPointF(0,-6.2),QPointF(0,-8.8));
                painter.rotate(45);
            }
            painter.restore();
            break;
        case PanelSymbol::Phone:
            drawPhoneSymbol(painter,color);
            break;
        case PanelSymbol::Guide:
            painter.drawEllipse(QPointF(10,10),8,8);
            path.moveTo(7.6,7.4);
            path.cubicTo(8,4.4,13.2,4.8,12.6,8);
            path.cubicTo(12.4,9.5,10,9.4,10,11.2);
            painter.drawPath(path);
            dot(10,14.3,1.0);
            break;
        case PanelSymbol::Menu:
            for(int x:{4,10,16})dot(x,10,1.55);
            break;
        case PanelSymbol::Sync: {
            using State = PaletteWindow::SyncState;
            const auto state = static_cast<State>(property("syncState").toInt());
            if (state == State::Pending) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor("#088639"));
                painter.drawEllipse(QPointF(10,10),2.6,2.6);
            } else if (state == State::Failed) {
                painter.setPen(QPen(QColor("#e32626"),1.55,Qt::SolidLine,Qt::RoundCap));
                painter.drawEllipse(QPointF(10,10),8.6,8.6);
                painter.drawLine(10,5,10,11);
                painter.drawPoint(10,14);
            } else if (state == State::Running) {
                painter.translate(10,10);
                painter.rotate(property("syncAngle").toInt());
                for (int i=0; i<2; ++i) {
                    painter.drawArc(QRectF(-8,-8,16,16),15*16,142*16);
                    painter.drawPolyline(QPolygonF{{-8,-8},{-8,-3},{-3,-3}});
                    painter.rotate(180);
                }
            }
            break;
        }
        case PanelSymbol::User:
            painter.drawEllipse(QPointF(10,10),8.7,8.7);
            painter.drawEllipse(QPointF(10,7.2),2.7,2.7);
            path.moveTo(4.5,16.1);
            path.cubicTo(5.8,10.4,14.2,10.4,15.5,16.1);
            painter.drawPath(path);
            if (property("pushActive").toBool()) {
                const bool online=property("pushOnline").toBool();
                const bool unknown=online && !property("pushActivityKnown").toBool();
                painter.setBrush(!online ? QColor("#dd9220") : unknown ? QColor(Qt::white) :
                                 property("pushActiveDevice").toBool() ? QColor("#22a146") : QColor("#888888"));
                painter.setPen(QPen(unknown ? color : QColor(Qt::white),1));
                painter.drawEllipse(QPointF(17.1,16.7),3.5,3.5);
            }
            break;
        case PanelSymbol::Pin:
            path.moveTo(5,3);path.lineTo(15,3);path.lineTo(13.4,5);
            path.lineTo(13.4,9.2);path.lineTo(16,12.4);
            path.lineTo(4,12.4);path.lineTo(6.6,9.2);path.lineTo(6.6,5);path.closeSubpath();
            if(isChecked())painter.fillPath(path,color);
            painter.drawPath(path);
            painter.drawLine(QPointF(10,12.4),QPointF(10,18));
            break;
        case PanelSymbol::Close:
            painter.drawLine(4,4,16,16);painter.drawLine(4,16,16,4);
            break;
        case PanelSymbol::Search:
            painter.drawEllipse(QPointF(8.3,8.3),5.9,5.9);
            painter.drawLine(QPointF(12.6,12.6),QPointF(17.6,17.6));
            break;
        case PanelSymbol::Lock:
            painter.drawRoundedRect(QRectF(3.5,8.5,13,9),1.7,1.7);
            path.moveTo(6,8.5);path.lineTo(6,6);
            path.cubicTo(6,0.5,14,0.5,14,6);
            if(isChecked())path.lineTo(14,8.5);
            painter.drawPath(path);
            dot(10,12.3,1.3);
            painter.drawLine(QPointF(10,12.3),QPointF(10,14.6));
            break;
        case PanelSymbol::Tools:
            painter.drawRoundedRect(QRectF(2,6,16,11),1.6,1.6);
            path.moveTo(7,6);path.lineTo(7,3);path.lineTo(13,3);path.lineTo(13,6);
            painter.drawPath(path);
            painter.drawLine(2,10,18,10);
            painter.drawLine(6,10,6,12);painter.drawLine(14,10,14,12);
            break;
        case PanelSymbol::Back:
            path.moveTo(9,3);path.lineTo(2,10);path.lineTo(9,17);
            path.moveTo(2,10);path.lineTo(18,10);
            painter.setPen(QPen(color,2.3,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            painter.drawPath(path);
            break;
        case PanelSymbol::Editor:
            path.moveTo(2,16);path.lineTo(2,5);path.lineTo(8,5);path.lineTo(10,7);
            path.lineTo(17,7);path.lineTo(17,10);
            path.moveTo(2,16);path.lineTo(5,10);path.lineTo(19,10);
            path.lineTo(16,16);path.closeSubpath();
            painter.drawPath(path);
            break;
        case PanelSymbol::Block:
            painter.setPen(QPen(QColor(isEnabled()?"#ed626a":"#999999"),1.5,Qt::SolidLine,Qt::RoundCap));
            painter.drawEllipse(QPointF(10,10),8.2,8.2);
            painter.drawLine(QPointF(4.3,4.3),QPointF(15.7,15.7));
            break;
        }
    }
private:
    PanelSymbol symbol_;
};

QPushButton* iconTool(PanelSymbol symbol,const QString& tip,const char* name,QHBoxLayout* layout)
{
    auto* button=new PanelIconButton(symbol);
    button->setObjectName(name);
    button->setFixedSize(26,24);
    button->setToolTip(tip);
    button->setAccessibleName(tip);
    layout->addWidget(button);
    return button;
}

QPushButton* tool(const QString& text, const QString& tip, const char* name, QHBoxLayout* layout)
{
    auto* b = new QPushButton(text); b->setObjectName(name); b->setProperty("panelTool", true);
    b->setFixedSize(26,24); b->setToolTip(tip); b->setAccessibleName(tip); layout->addWidget(b); return b;
}
}

PaletteWindow::PaletteWindow(QWidget* parent) : QDialog(parent, Qt::Tool | Qt::FramelessWindowHint)
{
    hostName_=QSysInfo::machineHostName();
    setObjectName("palette"); setWindowTitle(QStringLiteral("ActionPanel"));
    setAttribute(Qt::WA_TranslucentBackground);
    setFixedSize(308, 620);
    setStyleSheet(QStringLiteral(R"(
        QDialog#palette { background: #cecece; border: 1px solid #acacac; }
        QDialog#palette QPushButton[panelTool="true"] { background: transparent; border: 0; border-radius: 2px; padding: 0; color: #666666; font-size: 13px; }
        QDialog#palette QPushButton[panelTool="true"]:hover { background: #e5eff6; }
        QDialog#palette QPushButton[panelTool="true"]:checked { background: #8fb7d4; }
        QDialog#palette QPushButton#contextTitle { text-align: left; font-size: 11px; }
        QDialog#palette QPushButton#sceneHint { text-align:left; font-size:11px; }
        QDialog#palette QLabel { color: #35516b; font-size: 11px; }
        QDialog#palette QLineEdit { border: 1px solid #a3bed2; border-radius: 2px; background: #edf5fa; padding: 4px; }
        QDialog#palette QScrollArea { background: transparent; border: 0; }
        QDialog#palette QWidget#searchContent { background: transparent; }
    )"));
    baseStyle_=styleSheet();
    auto* root = new QVBoxLayout(this); root->setContentsMargins(1,1,1,1); root->setSpacing(0);
    auto* headerWidget = new QWidget; headerWidget->setObjectName("panelHeader"); headerWidget->installEventFilter(this);
    auto* header = new QHBoxLayout(headerWidget); header->setContentsMargins(0,0,0,0); header->setSpacing(1);
    headerWidget->setFixedHeight(30);
    auto* brand = new PanelBrand; brand->setAttribute(Qt::WA_TransparentForMouseEvents);
    brand->setMinimumWidth(0);
    brand->setObjectName("panelBrand");
    brand->setFixedHeight(28);
    brand->setMaximumWidth(brand->fontMetrics().horizontalAdvance("ActionPanel")+4);
    brand->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    header->addWidget(brand,1);
    connect(iconTool(PanelSymbol::Settings,QStringLiteral("设置"),"panelSettings",header), &QPushButton::clicked, this, &PaletteWindow::settingsRequested);
    phoneButton_=iconTool(PanelSymbol::Phone,QStringLiteral("连接手机APP · 扫码打开手机遥控"),"panelPhoneQr",header);
    phoneButton_->hide();
    connect(phoneButton_,&QPushButton::clicked,this,&PaletteWindow::phoneConnectionRequested);
    connect(iconTool(PanelSymbol::Guide,QStringLiteral("使用与配置教程"),"panelGuide",header), &QPushButton::clicked, this, &PaletteWindow::guideRequested);
    auto* more = iconTool(PanelSymbol::Menu,QStringLiteral("主菜单"),"panelMenu",header);
    auto* mainMenu=new QMenu(this);
    mainMenu->setObjectName("panelMainMenu");
    mainMenu->setStyleSheet(QStringLiteral(
        "QMenu {background:#f6f6f6;color:#191919;border:1px solid #a9a9a9;padding:3px 0;}"
        "QMenu::item {padding:5px 31px 5px 36px;min-width:142px;}"
        "QMenu::icon {padding-left:8px;}"
        "QMenu::separator {height:1px;background:#dcdcdc;margin:3px 5px 3px 31px;}"
        "QMenu::item:selected {background:#d8eefb;color:#142c41;}"
        "QMenu::item:disabled {color:#777;}"));
    const auto entry=[this](QMenu* menu,MenuGlyph icon,const QString& title,const char* name,auto handler) {
        auto* action = menu->addAction(menuIcon(icon),title,this,handler);
        action->setObjectName(name);
        return action;
    };
    entry(mainMenu,MenuGlyph::Apps,QStringLiteral("应用程序设置"),"panelApplications",&PaletteWindow::manageRequested);
    entry(mainMenu,MenuGlyph::Keyboard,QStringLiteral("扩展热键"),"panelHotkeys",&PaletteWindow::extendedHotkeysRequested);
    entry(mainMenu,MenuGlyph::Text,QStringLiteral("文本指令"),"panelTextCommands",&PaletteWindow::textCommandsRequested);
    mainMenu->addSeparator();
    auto* sync=mainMenu->addMenu(menuIcon(MenuGlyph::Sync),QStringLiteral("数据同步"));
    sync->setObjectName("panelDataSyncMenu");
    syncNow_ = entry(sync,MenuGlyph::Sync,QStringLiteral("立即同步"),"panelSyncNow",&PaletteWindow::syncNowRequested);
    entry(sync,MenuGlyph::History,QStringLiteral("同步历史"),"panelSyncHistory",&PaletteWindow::syncHistoryRequested);
    auto* utilities=mainMenu->addMenu(menuIcon(MenuGlyph::Tools),QStringLiteral("工具"));
    utilities->setObjectName("panelUtilitiesMenu");
    entry(utilities,MenuGlyph::Folder,QStringLiteral("应用数据文件夹"),"panelDataFolder",&PaletteWindow::dataFolderRequested);
    entry(utilities,MenuGlyph::Recycle,QStringLiteral("动作回收站"),"panelRecycleBin",&PaletteWindow::recycleBinRequested);
    entry(utilities,MenuGlyph::Export,QStringLiteral("导出动作列表(CSV)"),"panelExportCsv",&PaletteWindow::exportActionListRequested);
    entry(utilities,MenuGlyph::ResetNotes,QStringLiteral("重置文本悬浮窗位置"),"panelResetTextNotes",&PaletteWindow::resetTextNotesRequested);
    entry(utilities,MenuGlyph::Keyboard,QStringLiteral("键盘状态"),"panelKeyboardStatus",&PaletteWindow::keyboardStatusRequested);
    utilities->addSeparator();
    entry(utilities,MenuGlyph::Edit,QStringLiteral("动作编辑器"),"panelActionEditor",&PaletteWindow::editRequested);
    entry(utilities,MenuGlyph::Circle,QStringLiteral("轮盘动作管理"),"panelCircleManager",&PaletteWindow::circleManagerRequested);
    entry(utilities,MenuGlyph::Gesture,QStringLiteral("鼠标手势管理"),"panelGestureManager",&PaletteWindow::gestureManagerRequested);
    entry(utilities,MenuGlyph::Settings,QStringLiteral("设置"),"panelOpenSettings",&PaletteWindow::settingsRequested);
    utilities->addAction(userIcon(UserGlyph::Phone),QStringLiteral("连接手机APP"),this,&PaletteWindow::phoneConnectionRequested)
        ->setObjectName("panelPhoneConnection");
    mainMenu->addSeparator();
    entry(mainMenu,MenuGlyph::Guide,QStringLiteral("教程"),"panelTutorial",&PaletteWindow::guideRequested);
    entry(mainMenu,MenuGlyph::Feedback,QStringLiteral("反馈"),"panelFeedback",[this] {
        if (!QDesktopServices::openUrl(QUrl("https://github.com/jettcck/ActionPanel/issues")))
            setStatus(QStringLiteral("打开项目反馈页失败。"));
    });
    entry(mainMenu,MenuGlyph::Update,QStringLiteral("检查软件更新"),"panelCheckUpdates",&PaletteWindow::checkUpdatesRequested);
    entry(mainMenu,MenuGlyph::About,QStringLiteral("关于"),"panelAbout",&PaletteWindow::aboutRequested);
    mainMenu->addSeparator();
    entry(mainMenu,MenuGlyph::Exit,QStringLiteral("关闭"),"panelQuit",&PaletteWindow::quitRequested);
    connect(more,&QPushButton::clicked,this,[more,mainMenu] {
        mainMenu->popup(more->mapToGlobal(QPoint(0,more->height())));
    });
    header->addStretch(0);
    syncButton_=iconTool(PanelSymbol::Sync,QStringLiteral("同步历史"),"panelSyncStatus",header);
    syncAnimation_=new QTimer(this);
    syncAnimation_->setInterval(60);
    connect(syncAnimation_,&QTimer::timeout,this,[this] {
        syncButton_->setProperty("syncAngle",(syncButton_->property("syncAngle").toInt()+24)%360);
        syncButton_->update();
    });
    connect(syncButton_,&QPushButton::clicked,this,&PaletteWindow::syncHistoryRequested);
    setSyncState(SyncState::Idle);
    userButton_=iconTool(PanelSymbol::User,QStringLiteral("用户中心与推送服务"),"panelUser",header);
    auto* userMenu=new QMenu(this);
    userMenu->setObjectName("panelUserMenu");
    userMenu->setStyleSheet(QStringLiteral(
        "QMenu { background:white; color:#202020; border:1px solid #e5e5e5; padding:4px 0; }"
        "QMenu::item { padding:7px 34px 7px 35px; min-width:138px; }"
        "QMenu::icon { padding-left:9px; }"
        "QMenu::item:selected { background:#ededed; }"
        "QMenu::item:disabled { color:#777; }"));
    userCenter_=userMenu->addAction(userIcon(UserGlyph::Home),QStringLiteral("用户中心"),this,&PaletteWindow::userCenterRequested);
    userCenter_->setObjectName("panelUserCenter");
    auto* push=userMenu->addMenu(QStringLiteral("推送服务"));
    push->setObjectName("panelPushMenu");
    push->setToolTipsVisible(true);
    pushStatus_=push->addAction(QStringLiteral("未连接"));
    pushStatus_->setObjectName("panelPushStatus");
    pushStatus_->setEnabled(false);
    pushActivate_=push->addAction(userIcon(UserGlyph::State,QColor("#078317")),
                                  QStringLiteral("设为活动客户端"),this,&PaletteWindow::pushActivationRequested);
    pushActivate_->setObjectName("panelPushActivate");
    pushToggle_=push->addAction(QStringLiteral("连接到推送服务"),this,&PaletteWindow::pushToggleRequested);
    pushToggle_->setObjectName("panelPushToggle");
    auto* pushTool=push->addAction(userIcon(UserGlyph::Send),QStringLiteral("推送工具"),this,&PaletteWindow::pushToolRequested);
    pushTool->setObjectName("panelPushTool");
    pushTool->setToolTip(QStringLiteral("打开推送工具网页，从手机推送内容到电脑"));
    userMenu->addAction(userIcon(UserGlyph::Phone),QStringLiteral("连接手机APP"),this,&PaletteWindow::phoneConnectionRequested)
        ->setObjectName("panelUserPhone");
    connect(userButton_,&QPushButton::clicked,this,[this,userMenu] {
        userMenu->popup(userButton_->mapToGlobal(QPoint(0,userButton_->height())));
    });
    setPushStatus({},QStringLiteral("未连接"),false,false,std::nullopt);
    pinButton_ = iconTool(PanelSymbol::Pin,QStringLiteral("钉住面板"),"pinPanel",header);
    pinButton_->setCheckable(true);
    connect(pinButton_,&QPushButton::toggled,this,[this](bool on) {
        pinButton_->setToolTip(on ? QStringLiteral("取消钉住面板") : QStringLiteral("钉住面板"));
        pinButton_->setAccessibleName(pinButton_->toolTip());
        pinned_=on;
        const bool visible=isVisible();
        const bool active=isActiveWindow();
        const bool restoreLibrary=iconLibrary_ && iconLibrary_->isVisible();
        setWindowFlag(Qt::WindowStaysOnTopHint,on);
        if (visible) {
            show();
            if(restoreLibrary)iconLibrary_->show();
            if (active) { raise(); activateWindow(); }
        }
    });
    connect(iconTool(PanelSymbol::Close,QStringLiteral("关闭面板"),"closePanel",header),&QPushButton::clicked,this,&QWidget::hide);
    root->addWidget(headerWidget);
    search_ = new QLineEdit; search_->setObjectName("actionSearch"); search_->setPlaceholderText(QStringLiteral("搜索全部动作…"));
    search_->setClearButtonEnabled(true); search_->hide(); root->addWidget(search_);
    connect(search_,&QLineEdit::textChanged,this,&PaletteWindow::rebuild);
    auto region = [this,root](bool global) {
        auto* widget = new QWidget; widget->setObjectName(global ? "globalRegion" : "contextRegion"); widget->installEventFilter(this);
        auto* layout = new QVBoxLayout(widget); layout->setContentsMargins(0,0,0,0); layout->setSpacing(0);
        auto* grid = new QGridLayout; grid->setContentsMargins(0,0,0,0); grid->setSpacing(0);grid->setAlignment(Qt::AlignTop|Qt::AlignHCenter);layout->addLayout(grid);
        if (global) { globalRegion_=widget; globalGrid_=grid; }
        else { contextRegion_=widget; contextGrid_=grid;layout->addStretch(); }
        root->addWidget(widget,global?0:1);
    };
    region(true);
    waist_ = new QWidget; waist_->setObjectName("panelWaist"); waist_->installEventFilter(this);
    auto* waist = new QHBoxLayout(waist_); waist->setContentsMargins(0,0,0,0); waist->setSpacing(1);
    waist_->setFixedHeight(28);
    contextTitle_=new ContextTitleButton;
    waist->addWidget(contextTitle_);
    contextTitle_->setFixedWidth(190); connect(contextTitle_,&QPushButton::clicked,this,&PaletteWindow::manageRequested);
    contextTitle_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(contextTitle_,&QWidget::customContextMenuRequested,this,[this](const QPoint& point){
        pageMenu(false,contextTitle_->mapToGlobal(point));
    });
    auto* pageIndicators=new QWidget;pageIndicators->setObjectName("pageIndicators");auto* indicatorLayout=new QVBoxLayout(pageIndicators);indicatorLayout->setContentsMargins(0,1,0,1);indicatorLayout->setSpacing(0);
    globalDots_=new QHBoxLayout;globalDots_->setSpacing(1);contextDots_=new QHBoxLayout;contextDots_->setSpacing(1);indicatorLayout->addLayout(globalDots_);indicatorLayout->addLayout(contextDots_);waist->addWidget(pageIndicators,1);
    // Keep the return control outside the dot layouts cleared on every document refresh.
    returnToSceneButton_=new PanelIconButton(PanelSymbol::Back,pageIndicators);
    returnToSceneButton_->setObjectName("returnToScene");
    returnToSceneButton_->setProperty("panelTool",true);
    returnToSceneButton_->setProperty("region","context");
    returnToSceneButton_->setAutoDefault(false);
    returnToSceneButton_->setFixedSize(28,13);
    returnToSceneButton_->setToolTip(QStringLiteral("返回场景动作页"));
    returnToSceneButton_->setAccessibleName(returnToSceneButton_->toolTip());
    returnToSceneButton_->installEventFilter(this);
    returnToSceneButton_->hide();
    indicatorLayout->addWidget(returnToSceneButton_,0,Qt::AlignHCenter);
    connect(returnToSceneButton_,&QPushButton::clicked,this,&PaletteWindow::returnToScene);
    connect(iconTool(PanelSymbol::Search,QStringLiteral("搜索动作"),"searchToggle",waist),&QPushButton::clicked,this,[this] {
        search_->setVisible(!search_->isVisible()); search_->clear(); if(search_->isVisible()) search_->setFocus(); rebuild();
    });
    lock_=iconTool(PanelSymbol::Lock,QStringLiteral("锁定当前场景；右键选择场景"),"lockContext",waist); lock_->setCheckable(true);
    connect(lock_,&QPushButton::toggled,this,[this](bool on){
        locked_=on;
        lock_->setToolTip(on?QStringLiteral("解锁当前场景，右键选择场景"):QStringLiteral("锁定当前场景，右键选择场景"));
        lock_->setAccessibleName(lock_->toolTip());
        if(!on)setContext(process_,surface_,browserUrl_,executable_);
        else rebuild();
    });
    lock_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(lock_,&QPushButton::customContextMenuRequested,this,[this](const QPoint& point) {
        QMenu menu(this);menu.setObjectName("panelSceneMenu");
        for(const auto& profile:document_.profiles) if(profile.id!="global") {
            auto* a=menu.addAction(QString(profile.title).replace("&","&&"));a->setData(profile.id);
            a->setCheckable(true); a->setChecked(profile.id==contextId_);
            a->setEnabled(!availablePageIds(document_,profile,hostName_).isEmpty());
            connect(a,&QAction::triggered,this,[this,id=profile.id] {
                const auto* scene=findProfile(document_,id);
                if(!scene||availablePageIds(document_,*scene,hostName_).isEmpty())return;
                lock_->setChecked(true);
                selectContext(id);
            });
        }
        menu.exec(lock_->mapToGlobal(point));
    });
    auto* tools = iconTool(PanelSymbol::Tools, QStringLiteral("工具窗口菜单"), "panelTools", waist);
    auto* toolsMenu = new QMenu(this);
    toolsMenu->setObjectName("panelToolsMenu");
    const auto toolIcon=[](const QString& name){return actionIcon({},"fa:"+name+":#222222");};
    toolsMenu->addAction(toolIcon("Light_List"),QStringLiteral("工具箱"),this,[this]{showTools(false);})->setObjectName("showToolbox");
    toolsMenu->addAction(toolIcon("Brands_Windows"),QStringLiteral("已安装的软件"),this,[this]{showTools(true);})->setObjectName("showApplications");
    toolsMenu->addAction(toolIcon("Light_ExternalLink"),QStringLiteral("动作库"),this,[this]{
        if (!QDesktopServices::openUrl(QUrl(QStringLiteral("https://getquicker.net/Share"))))
            setStatus(QStringLiteral("打开动作库失败。"));
    })->setObjectName("openActionLibrary");
    toolsMenu->addAction(toolIcon("Light_Flag"),QStringLiteral("图标库"),this,&PaletteWindow::showVectorLibrary)->setObjectName("showVectorLibrary");
    connect(tools, &QPushButton::clicked, this, [tools, toolsMenu]{
        toolsMenu->popup(tools->mapToGlobal(QPoint(0, tools->height())));
    });
    root->addWidget(waist_); region(false);
    auto* scroll=new QScrollArea; scroll->setWidgetResizable(true); scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* searchContent=new QWidget; searchContent->setObjectName("searchContent");
    searchGrid_=new QGridLayout(searchContent); searchGrid_->setContentsMargins(0,0,0,0); searchGrid_->setSpacing(0);
    searchGrid_->setAlignment(Qt::AlignTop); scroll->setWidget(searchContent); searchScroll_=scroll; root->addWidget(scroll,1); scroll->hide();
    scroll->viewport()->installEventFilter(this);
    footer_=new QWidget;footer_->setObjectName("panelFooter");footer_->setFixedHeight(24);auto* footer=new QHBoxLayout(footer_);footer->setContentsMargins(3,0,0,0);footer->setSpacing(0);
    sceneHint_=tool({},QStringLiteral("场景与动作管理"),"sceneHint",footer);sceneHint_->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);sceneHint_->setMinimumWidth(0);sceneHint_->setMaximumWidth(QWIDGETSIZE_MAX);footer->setStretch(0,1);
    connect(sceneHint_,&QPushButton::clicked,this,&PaletteWindow::manageRequested);
    connect(iconTool(PanelSymbol::Editor,QStringLiteral("场景与动作管理"),"footerManage",footer),&QPushButton::clicked,this,&PaletteWindow::manageRequested);
    footerSettings_=iconTool(PanelSymbol::Settings,QStringLiteral("设置"),"footerSettings",footer);
    connect(footerSettings_,&QPushButton::clicked,this,&PaletteWindow::settingsRequested);
    blockApplication_=iconTool(PanelSymbol::Block,QStringLiteral("加入黑名单"),"footerBlockApplication",footer);
    blockApplication_->hide();
    connect(blockApplication_,&QPushButton::clicked,this,[this]{
        if(isVisible() && !busy_ && !blockableApplication().isEmpty())emit blockApplicationRequested();
    });
    root->addWidget(footer_);
    pageIndicators->installEventFilter(this);
    footer_->installEventFilter(this);
    for(auto* button:findChildren<QPushButton*>())
        if(button->property("panelTool").toBool())button->installEventFilter(this);
    status_=new QLabel(this); status_->setObjectName("panelStatus"); status_->setWordWrap(true); status_->hide();
    cancel_=new QPushButton(QStringLiteral("取消运行")); cancel_->setObjectName("cancelRun"); cancel_->hide(); root->addWidget(cancel_);
    connect(cancel_,&QPushButton::clicked,this,&PaletteWindow::cancelRequested);
    auto shortcut=[this](QKeyCombination key,auto function){ auto* s=new QShortcut(QKeySequence(key),this); connect(s,&QShortcut::activated,this,function); };
    shortcut(Qt::Key_Escape,[this]{ if(floatSource_){cancelFloatDrag();return;} if(search_->isVisible()){ search_->clear(); search_->hide(); rebuild(); } else hide(); });
    shortcut(Qt::Key_Up,[this]{ if(!search_->isVisible()) turnPage(true,-1); });
    shortcut(Qt::Key_Down,[this]{ if(!search_->isVisible()) turnPage(true,1); });
    shortcut(Qt::Key_Left,[this]{ if(!search_->isVisible()) turnPage(false,-1); });
    shortcut(Qt::Key_Right,[this]{ if(!search_->isVisible()) turnPage(false,1); });
    shortcut(Qt::CTRL | Qt::Key_F,[this]{ showSearch(); });
    for(int position=0;position<GlobalSlots+PageSlots;++position){
        auto* key=new QShortcut(this);
        key->setAutoRepeat(false);
        connect(key,&QShortcut::activated,this,[this,position]{triggerSlot(position);});
        triggerShortcuts_.append(key);
    }
}

void PaletteWindow::setDocument(const Document& doc)
{
    emit textPagesChanged();
    dismissDashboard();
    document_=doc; initializeLayout(document_);
    if (!document_.panel.showPinButton) pinButton_->setChecked(false);
    pinButton_->setEnabled(document_.panel.showPinButton);
    pinButton_->setVisible(document_.panel.showPinButton);
    updateContextIcon();
    refreshTools();
    for(auto i=currentPageIds_.begin();i!=currentPageIds_.end();){
        const auto* scene=findProfile(document_,i.key());
        if(!scene||!scene->pageIds.contains(i.value()))i=currentPageIds_.erase(i);
        else ++i;
    }
    applyAppearance();
    if(!temporaryPage_.isEmpty()){
        const auto* page=findPage(document_,temporaryPage_);
        if(!page||(!page->hostName.trimmed().isEmpty()&&page->hostName.compare(hostName_,Qt::CaseInsensitive)!=0))temporaryPage_.clear();
    }
    if(!findProfile(document_,contextId_)) contextId_="generic";
    if(!locked_) contextId_=profileForContext(document_,process_,surface_,browserUrl_,hostName_);
    rebuild();
}
void PaletteWindow::setHostName(const QString& hostName)
{
    emit textPagesChanged();
    dismissDashboard();
    hostName_=hostName.trimmed();
    if(!temporaryPage_.isEmpty()){
        const auto* page=findPage(document_,temporaryPage_);
        if(!page||(!page->hostName.trimmed().isEmpty()&&page->hostName.compare(hostName_,Qt::CaseInsensitive)!=0))temporaryPage_.clear();
    }
    if(!locked_)contextId_=profileForContext(document_,process_,surface_,browserUrl_,hostName_);
    rebuild();
}
void PaletteWindow::setAdornments(const QMap<QString,ActionAdornment>& adornments)
{
    adornments_=adornments;for(auto* button:findChildren<QPushButton*>("tile"))if(auto* tile=dynamic_cast<Tile*>(button))tile->setAdornment(adornments_.value(tile->property("actionId").toString()));
    emit adornmentsChanged(adornments_);
}
void PaletteWindow::setAdornment(const QString& id,const ActionAdornment& adornment)
{
    adornments_.insert(id,adornment);for(auto* button:findChildren<QPushButton*>("tile"))if(button->property("actionId").toString()==id)
        if(auto* tile=dynamic_cast<Tile*>(button))tile->setAdornment(adornment);
    emit adornmentsChanged(adornments_);
}
void PaletteWindow::applyAppearance()
{
    const auto& settings=document_.panel;
    const int gap=settings.buttonSpacing,frame=settings.frameWidth;
    footer_->setVisible(settings.showSceneHint);
    const int footerHeight=settings.showSceneHint?footer_->height():0;
    setFixedSize(settings.tileWidth*4+gap*3+frame*2,settings.tileHeight*7+gap*5+60+footerHeight+frame*2+(busy_?36:0));
    layout()->setContentsMargins(frame,frame,frame,frame);globalGrid_->setSpacing(gap);contextGrid_->setSpacing(gap);searchGrid_->setSpacing(gap);
    contextTitle_->setFixedWidth(std::max(30,(width()-110)/3));setWindowOpacity(settings.opacity/100.0);
    globalRegion_->setFixedHeight(settings.tileHeight*3+gap*2);contextRegion_->setMinimumHeight(settings.tileHeight*4+gap*3);
    const auto css=[](const QString& color){const QColor c(color);return QString("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());};
    setStyleSheet(baseStyle_+QStringLiteral("QDialog#palette { background:transparent; border:0; } QDialog#palette QLabel, QDialog#palette QPushButton[panelTool=\"true\"] { color:%1; } QDialog#palette QWidget#panelHeader,QDialog#palette QWidget#panelWaist,QDialog#palette QWidget#panelFooter { background:%2; }")
        .arg(css(settings.toolbarTextColor),css(settings.toolbarColor)));
    const QFileInfo imageFile(settings.backgroundImage);const auto modified=imageFile.lastModified();
    if(backgroundImagePath_!=settings.backgroundImage||backgroundImageModified_!=modified){
        backgroundImagePath_=settings.backgroundImage;backgroundImageModified_=modified;backgroundImage_=loadPanelBackground(settings.backgroundImage);
    }if(isVisible())applyGlass();update();
}
void PaletteWindow::applyGlass()
{
    if(QGuiApplication::platformName()!=QStringLiteral("windows")){setProperty("glassActive",false);return;}
    QString error;
    if(!document_.panel.glass||!isVisible()){platform::destroyGlassBackdrop(glassWindow_);glassWindow_=0;}
    else if(!glassWindow_)glassWindow_=platform::createGlassBackdrop(static_cast<platform::Window>(winId()),error);
    else platform::positionGlassBackdrop(glassWindow_,static_cast<platform::Window>(winId()));
    setProperty("glassActive",glassWindow_!=0);setProperty("glassWindowId",QVariant::fromValue<qulonglong>(glassWindow_));setProperty("glassError",error);
}
PaletteWindow::~PaletteWindow(){platform::destroyGlassBackdrop(glassWindow_);}
void PaletteWindow::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);applyGlass();QTimer::singleShot(0,this,[this]{applyGlass();});
}
void PaletteWindow::cancelFloatDrag()
{
    if(floatSource_)floatSource_->unsetCursor();
    if(floatPreview_)floatPreview_->hide();
    if(floatSource_ && floatButton_==Qt::RightButton)suppressFloatMenu_=true;
    floatSource_.clear();
}

void PaletteWindow::hideEvent(QHideEvent* event){
    cancelFloatDrag();
    pendingPanelPress_=0;
    if(toolbox_)toolbox_->hide();
    if(applications_)applications_->hide();
    if(iconLibrary_)iconLibrary_->hide();
    QDialog::hideEvent(event);platform::destroyGlassBackdrop(glassWindow_);glassWindow_=0;setProperty("glassActive",false);setProperty("glassWindowId",0);}
void PaletteWindow::moveEvent(QMoveEvent* event){QDialog::moveEvent(event);if(glassWindow_)platform::positionGlassBackdrop(glassWindow_,static_cast<platform::Window>(winId()));}
void PaletteWindow::resizeEvent(QResizeEvent* event){QDialog::resizeEvent(event);if(glassWindow_)platform::positionGlassBackdrop(glassWindow_,static_cast<platform::Window>(winId()));}
void PaletteWindow::paintEvent(QPaintEvent*)
{
    QPainter painter(this);painter.setCompositionMode(QPainter::CompositionMode_Source);painter.fillRect(rect(),Qt::transparent);painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    const auto& settings=document_.panel;
    if(!backgroundImage_.isNull()&&settings.backgroundImageOpacity>0){
        const QSizeF scaled=backgroundImage_.size().scaled(size(),Qt::KeepAspectRatioByExpanding);
        const QRectF target((width()-scaled.width())/2,(height()-scaled.height())/2,scaled.width(),scaled.height());
        painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.setOpacity(settings.backgroundImageOpacity/100.0);painter.drawImage(target,backgroundImage_);painter.setOpacity(1);
    }
    painter.fillRect(rect(),QColor(settings.backgroundColor));
    if(settings.frameWidth>0){painter.setPen(QPen(QColor("#acacac"),settings.frameWidth));const qreal inset=settings.frameWidth/2.0;painter.drawRect(QRectF(rect()).adjusted(inset,inset,-inset,-inset));}
}
void PaletteWindow::updateContextIcon()
{
    // Only read icons from local executable paths supplied by the foreground window.
    // Unknown or inaccessible applications must never leave the previous icon on screen.
    QIcon icon;
    if(!document_.panel.hideContextProcessIcon && !executable_.isEmpty()){
        const auto path=QDir::fromNativeSeparators(executable_);
        if(path.size()>=3 && path.at(1)==':' && path.at(2)=='/' && path.endsWith(".exe",Qt::CaseInsensitive)){
            const auto image=loadActionIcon(path);
            if(!image.isNull())icon=QIcon(QPixmap::fromImage(image));
        }
    }
    contextTitle_->setIcon(icon);
}

void PaletteWindow::setContext(const QString& process,const QString& surface,const QString& browserUrl,
                               const QString& executable)
{
    process_=process; surface_=surface; browserUrl_=browserUrl;
    executable_=executable;
    updateContextIcon();
    if(!temporaryPage_.isEmpty())return;
    if(!locked_){
        contextId_=profileForContext(document_,process,surface,browserUrl,hostName_);
        rebuild();
    }
}
void PaletteWindow::selectContext(const QString& id,bool firstPage)
{
    const auto* profile=findProfile(document_,id);
    if(id=="global" || !profile
        || (id!="desktop" && id!="taskbar" && availablePageIds(document_,*profile,hostName_).isEmpty())) return;
    temporaryPage_.clear();
    if(firstPage)currentPageIds_.remove(id);
    contextId_=id; rebuild();
}
bool PaletteWindow::loadPage(const QString& id,QString& error)
{
    const auto* page=findPage(document_,id);
    if(!page){error=QStringLiteral("动作页不存在：%1").arg(id);return false;}
    if(page->hostName.trimmed().size()>0&&page->hostName.compare(hostName_,Qt::CaseInsensitive)!=0){error=QStringLiteral("动作页仅适用于主机：%1").arg(page->hostName);return false;}
    temporaryPage_=id;present();error.clear();return true;
}
void PaletteWindow::buildRegion(bool global)
{
    auto* grid=global ? globalGrid_ : contextGrid_; auto* dots=global ? globalDots_ : contextDots_;
    clearLayout(grid); clearLayout(dots);
    const auto id=global ? QStringLiteral("global") : contextId_;
    const auto* profile=findProfile(document_,id); if(!profile) return;
    const bool temporary=!global&&!temporaryPage_.isEmpty();
    const auto ids=temporary?QStringList{temporaryPage_}:availablePageIds(document_,*profile,hostName_);
    const int count=static_cast<int>(ids.size());
    // The temporary view has a single page and must not overwrite the scene selection.
    const int index=temporary?0:std::max(0,int(ids.indexOf(currentPageIds_.value(id))));
    if(!temporary&&count)currentPageIds_.insert(id,ids[index]);
    const auto* page=count ? findPage(document_,ids[index]) : nullptr;
    (global?globalRegion_:contextRegion_)->setProperty("pageId",page?page->id:QString());
    for(int i=0;i<(global?GlobalSlots:PageSlots);++i){
        auto* tile=new Tile;tile->appearance=document_.panel;tile->setFixedSize(document_.panel.tileWidth,document_.panel.tileHeight);const auto* action=page ? findAction(document_,page->actionIds[i]) : nullptr;
        tile->setObjectName(action ? "tile" : "emptySlot"); tile->empty=!action; tile->slot=i; tile->pageId=page ? page->id : QString();
        tile->setProperty("region",global ? "global" : "context"); tile->setProperty("slot",i); tile->setProperty("pageId",tile->pageId);
        if(action){
            const int position=(global?0:GlobalSlots)+i;
            if(triggerShortcuts_.at(position)->isEnabled())
                tile->triggerKey=document_.panel.panelTriggerKeys.value(position);
            tile->setProperty("triggerKey",tile->triggerKey);
            tile->symbol=action->icon;tile->image=actionImage(action->iconFile,action->icon,document_.panel.iconColor); tile->caption=action->title; tile->setProperty("actionId",action->id);
            tile->setAccessibleName(actionCaption(action->title)); tile->setToolTip(actionCaption(action->title)+'\n'+action->description);
            tile->setAdornment(adornments_.value(action->id));
            tile->setEnabled(!busy_); connect(tile,&QPushButton::clicked,this,[this,actionId=action->id]{activateAction(actionId);});
            tile->onExternalDrop=[this,actionId=action->id](const QString& payload){
                if(!pinned_)hide();
                emit runWithParametersRequested(actionId,payload);
            };
        }else{
            tile->setAccessibleName(QStringLiteral("%1空槽位 %2").arg(profile->title).arg(i+1));
            connect(tile,&QPushButton::clicked,this,[this,pageId=tile->pageId,i,global]{
                if(!pageId.isEmpty() && (QApplication::keyboardModifiers()&Qt::ShiftModifier)){
                    const auto* current=findPage(document_,pageId);
                    if(!busy_ && current && current->actionIds.value(i).isEmpty() && document_.actions.size()<1000)
                        emit newActionRequested(pageId,i);
                }
                else if(document_.panel.emptySlotMenu){
                    if(pageId.isEmpty())pageMenu(global,QCursor::pos());
                    else slotMenu(pageId,i,QCursor::pos());
                }
            });
        }
        const auto pageId=tile->pageId;
        tile->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(tile,&QPushButton::customContextMenuRequested,this,[this,tile,pageId,i,global](const QPoint& p){
            if(pageId.isEmpty()) pageMenu(global,tile->mapToGlobal(p)); else slotMenu(pageId,i,tile->mapToGlobal(p));
        });
        ActionSlotDrag::attach(tile,pageId,i,[this]()->const Document&{return document_;},[this](Document next){document_=std::move(next);commit();},true,[this]{return !busy_;});
        tile->installEventFilter(this);
        grid->addWidget(tile,i/4,i%4);
    }
    dots->addStretch();
    // Leave room for the title, three fixed-width tools and the four waist gaps.
    const int stripWidth=width()-2*document_.panel.frameWidth-contextTitle_->width()-3*26-4;
    if(!global)returnToSceneButton_->setVisible(temporary);
    const int visible=std::min(count,std::max(1,(stripWidth+1)/11));
    const int begin=std::clamp(index-visible/2,0,count-visible);
    for(int i=begin;count>1&&i<begin+visible;++i){
        auto* dot=new PageDot;
        dot->setChecked(i==index);
        dot->setProperty("region",global?"global":"context");
        dot->setProperty("pageId",ids[i]);
        dot->installEventFilter(this);
        const auto title=findPage(document_,ids[i])->title;
        dot->setToolTip(QStringLiteral("%1 / %2 · %3").arg(i+1).arg(count).arg(title));
        dot->setAccessibleName(QStringLiteral("%1第 %2 页 · %3").arg(profile->title).arg(i+1).arg(title));
        connect(dot,&QPushButton::clicked,this,[this,id,pageId=ids[i]]{choosePage(id,pageId);});
        dots->addWidget(dot);
        dot->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(dot,&QPushButton::customContextMenuRequested,this,[this,global,dot](const QPoint& p){pageMenu(global,dot->mapToGlobal(p));});
    }
    dots->addStretch();
}
QString PaletteWindow::blockableApplication() const
{
    if(!document_.panel.showSceneHint || contextId_!="generic" || locked_ ||
       !temporaryPage_.isEmpty() || !search_->isHidden() || !surface_.isEmpty())return {};
    const auto file=QFileInfo(QDir::fromNativeSeparators(process_)).fileName().trimmed();
    const auto names=triggerProcessNames(file);
    if(names.size()!=1 || (file.compare(names.first(),Qt::CaseInsensitive)!=0 &&
        file.compare(names.first()+".exe",Qt::CaseInsensitive)!=0))return {};
    if(triggerBlocked(document_.panel,names.first(),false) ||
       profileForContext(document_,file,{},browserUrl_,hostName_)!="generic")return {};
    return names.first();
}

void PaletteWindow::updateTriggerKeys()
{
    const bool enabled=search_->isHidden() && (openSource_==OpenSource::Keyboard ||
        (openSource_==OpenSource::Mouse && document_.panel.mousePanelTriggerKeys));
    for(int i=0;i<triggerShortcuts_.size();++i){
        const auto name=document_.panel.panelTriggerKeys.value(i);
        auto* shortcut=triggerShortcuts_[i];
        shortcut->setKey(QKeySequence::fromString(name,QKeySequence::PortableText));
        shortcut->setEnabled(enabled && !name.isEmpty());
    }
}

void PaletteWindow::triggerSlot(int position)
{
    if(!isVisible() || busy_ || !search_->isHidden() || QApplication::activePopupWidget()
        || QApplication::activeModalWidget() || !triggerShortcuts_.at(position)->isEnabled())return;
    // Resolve the live slot, never a stale tile awaiting deleteLater after a page change.
    const bool global=position<GlobalSlots;
    const int slot=global ? position : position-GlobalSlots;
    auto* item=(global ? globalGrid_ : contextGrid_)->itemAtPosition(slot/4,slot%4);
    auto* tile=item ? item->widget() : nullptr;
    if(!tile || !tile->isEnabled() || tile->objectName()!="tile")return;
    pendingPanelPress_=0;
    activateAction(tile->property("actionId").toString());
}

void PaletteWindow::rebuild()
{
    pendingPanelPress_=0;
    updateTriggerKeys();
    buildRegion(true); buildRegion(false);
    if(const auto* profile=findProfile(document_,contextId_)){
        const auto available=availablePageIds(document_,*profile,hostName_);
        const auto* selected=findPage(document_,currentPageIds_.value(contextId_));
        auto title=selected&&available.contains(selected->id)?selected->title:QString();
        if(const auto* page=findPage(document_,temporaryPage_))title=page->title+QStringLiteral(" · 临时");
        contextTitle_->setText(QString(title).replace("&","&&"));
        contextTitle_->setAccessibleName(title);
        contextTitle_->setToolTip(title+QStringLiteral("\n单击管理场景，右键切换动作页"));
        const auto target=blockableApplication();
        const bool offerScene=!target.isEmpty();
        const auto name=QFileInfo(QDir::fromNativeSeparators(process_)).fileName();
        const auto tip=offerScene?QStringLiteral("将 %1 加入黑名单").arg(name):QStringLiteral("加入黑名单");
        if(blockApplication_->isDown() && blockApplication_->toolTip()!=tip)blockApplication_->setDown(false);
        blockApplication_->setToolTip(tip);
        blockApplication_->setAccessibleName(tip);
        blockApplication_->setVisible(offerScene);
        footerSettings_->setVisible(!offerScene);
        const auto hint=offerScene?QStringLiteral("为“%1”设置面板？").arg(name):profile->title;
        const auto metrics=QFontMetrics(sceneHint_->font());
        const int space=width()-2*document_.panel.frameWidth-60;
        const auto label=offerScene?QStringLiteral("为“%1”设置面板？").arg(
            metrics.elidedText(name,Qt::ElideRight,std::max(0,space-metrics.horizontalAdvance(QStringLiteral("为“”设置面板？")))))
            :metrics.elidedText(hint,Qt::ElideRight,space);
        sceneHint_->setText(QString(label).replace("&","&&"));
        sceneHint_->setToolTip(hint);
        sceneHint_->setAccessibleName(hint);
    }
    const bool searching=!search_->isHidden();
    globalRegion_->setVisible(!searching); contextRegion_->setVisible(!searching); searchScroll_->setVisible(searching);
    clearLayout(searchGrid_);
    if(searching){
        int i=0; const auto query=search_->text().trimmed();
        const auto ranked=searchActionsRanked(document_.actions,query);
        for(const auto* actionPtr:ranked){
            const auto& action=*actionPtr;
            const int searchWidth=std::min(document_.panel.tileWidth,std::max(1,(qobject_cast<QScrollArea*>(searchScroll_)->viewport()->width()-3*document_.panel.buttonSpacing)/4));
            auto* tile=new Tile;tile->appearance=document_.panel;tile->setFixedSize(searchWidth,document_.panel.tileHeight);tile->setObjectName("tile"); tile->symbol=action.icon;tile->image=actionImage(action.iconFile,action.icon,document_.panel.iconColor); tile->caption=action.title;
            tile->setProperty("actionId",action.id);tile->setAccessibleName(actionCaption(action.title));tile->setToolTip(action.description);tile->setEnabled(!busy_);
            tile->setAdornment(adornments_.value(action.id));
            tile->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(tile,&QPushButton::customContextMenuRequested,this,[this,tile,id=action.id](const QPoint& point){QMenu menu(this);actionMenu(menu,id);menu.exec(tile->mapToGlobal(point));});
            connect(tile,&QPushButton::clicked,this,[this,id=action.id]{activateAction(id);}); searchGrid_->addWidget(tile,i/4,i%4); ++i;
        }
        if(!i) searchGrid_->addWidget(new QLabel(QStringLiteral("没有匹配的动作")),0,0,1,4);
    }
}
void PaletteWindow::activateAction(const QString& id)
{
    if(busy_||!findAction(document_,id))return;
    if(platform::rightShiftPressed())emit debugRunRequested(id);
    else if(QApplication::keyboardModifiers()&Qt::ShiftModifier)emit editActionRequested(id);
    else emit runRequested(id);
}
void PaletteWindow::turnPage(bool global,int delta)
{
    if(!global&&!temporaryPage_.isEmpty()){returnToScene();return;}
    const auto id=global ? QStringLiteral("global") : contextId_; const auto* profile=findProfile(document_,id);
    if(!profile)return;
    const auto ids=availablePageIds(document_,*profile,hostName_);
    if(ids.size()<2)return;
    const int count=static_cast<int>(ids.size());
    const int index=std::max(0,int(ids.indexOf(currentPageIds_.value(id))));
    const int next=index+delta;
    if(!document_.panel.wrapPanelPages && (next<0 || next>=count))return;
    choosePage(id,ids[(next+count)%count]);
}
void PaletteWindow::returnToScene()
{
    if(temporaryPage_.isEmpty())return;
    temporaryPage_.clear();
    if(!locked_)contextId_=profileForContext(document_,process_,surface_,browserUrl_,hostName_);
    rebuild();
}
void PaletteWindow::choosePage(const QString& sceneId,const QString& pageId)
{
    const bool global=sceneId==QStringLiteral("global");
    if(!global&&sceneId!=contextId_)return;
    const auto* scene=findProfile(document_,sceneId);
    if(!scene||!availablePageIds(document_,*scene,hostName_).contains(pageId))return;
    if(!global)temporaryPage_.clear();
    currentPageIds_.insert(sceneId,pageId);
    rebuild();
}
void PaletteWindow::actionMenu(QMenu& menu,const QString& id,const ActionMenuRun& choose)
{
    const auto* action=findAction(document_,id);
    if(!action)return;
    const auto symbol=[this](const QString& name){return searchSymbol("fa:"+name+":#168ee1",document_);};
    const auto extra=extraActionMenu(id);
    const auto run=[this,id,choose,extra,definition=action->contextMenu](const QString& parameters,bool debug){
        if(choose){choose(parameters,debug);return;}
        const auto* current=findAction(document_,id);
        if(busy_ || !current)return;
        if(current->contextMenu!=definition || extraActionMenu(id)!=extra){
            setStatus(QStringLiteral("动作菜单已更新，请重新打开。"));return;
        }
        if(debug)emit debugWithParametersRequested(id,parameters);
        else emit runWithParametersRequested(id,parameters);
    };
    menu.addAction(symbol("play"),QStringLiteral("运行"),&menu,[this,id,choose]{
        if(choose)choose({},false);else if(!busy_)emit runRequested(id);
    });
    menu.addAction(symbol("bug"),QStringLiteral("调试运行"),&menu,[this,id,choose]{
        if(choose)choose({},true);else if(!busy_)emit debugRunRequested(id);
    });
    auto* autoDebug=menu.addAction(QStringLiteral("自动调试"),this,[this,id]{emit autoDebugRequested(id);});
    autoDebug->setCheckable(true);autoDebug->setChecked(autoDebugActionId_==id);
    autoDebug->setToolTip(QStringLiteral("此会话中触发该动作时自动记录调试日志；同一时间只启用一个动作。"));
    menu.addAction(symbol("pencil-square-o"),QStringLiteral("编辑动作"),this,[this,id]{if(!busy_)emit editActionRequested(id);})->setEnabled(!busy_);
    if(!action->contextMenu.trimmed().isEmpty() || !extra.trimmed().isEmpty()){
        auto* separator=menu.addSeparator();
        QString error;
        if(appendActionMenu(menu,action->contextMenu,document_,run,error,extra))menu.addSeparator();
        else menu.removeAction(separator);
    }
    const auto active=[this,id]{return findAction(document_,id)!=nullptr;};
    appendCopyAction(menu,id,active);
    appendActionInfo(menu,id,active);
}

void PaletteWindow::appendCopyAction(QMenu& menu,const QString& id,const std::function<bool()>& active)
{
    auto* copy=menu.addAction(searchSymbol("fa:files-o:#168ee1",document_),QStringLiteral("复制"),this,[this,id,active]{
        QString error;
        if(!busy_ && active() && !ActionClipboard::copy(document_,id,clipboardScope_,{},-1,false,error))setStatus(error);
    });
    copy->setObjectName("copyMenuAction");
    copy->setEnabled(!busy_);
    copy->setToolTip(QStringLiteral("复制动作到剪贴板"));
    if(!busy_ && canPasteActionIcon(QApplication::clipboard()->mimeData())){
        const auto snapshot=document_;
        auto* paste=menu.addAction(searchSymbol("fa:Light_Image:#168ee1",document_),QStringLiteral("粘贴图标"));
        connect(paste,&QAction::triggered,this,[this,id,active,snapshot,paste]{
                if(!paste->isEnabled() || busy_ || !active() || snapshot!=document_)return;
                QString error;
                const auto path=pastedActionIcon(QApplication::clipboard()->mimeData(),error);
                if(!paste->isEnabled() || busy_ || !active() || snapshot!=document_)return;
                if(path.isEmpty() || !fitsActionIcon(document_,id,path,error)){setStatus(error);return;}
                for(auto& action:document_.actions)if(action.id==id){
                    if(action.iconFile==path)return;
                    action.iconFile=path;
                    break;
                }
                commit();
            });
        paste->setObjectName("pasteActionIcon");
        connect(QApplication::clipboard(),&QClipboard::dataChanged,paste,[paste]{paste->setEnabled(false);});
    }
}

void PaletteWindow::appendActionInfo(QMenu& menu,const QString& id,const std::function<bool()>& active)
{
    auto* info=menu.addMenu(searchSymbol("fa:info-circle:#168ee1",document_),QStringLiteral("信息"));
    info->setObjectName("actionMenuInfo");
    info->addAction(QStringLiteral("复制动作 ID"),this,[id,active]{if(active())QApplication::clipboard()->setText(id);});
    info->addAction(QStringLiteral("设置快捷键(热键)"),this,[this,id,active]{
        if(!busy_ && active())emit actionHotkeyRequested(id);
    })->setEnabled(!busy_);
    auto* actionData=info->addMenu(QStringLiteral("动作数据"));
    auto* clear=actionData->addAction(QStringLiteral("删除动作数据"),this,[this,id,active]{
        if(!busy_ && active())emit actionDataRequested(id,QApplication::keyboardModifiers()&Qt::ShiftModifier);
    });
    clear->setEnabled(!busy_);clear->setToolTip(QStringLiteral("删除状态、徽标和附加菜单。按住 Shift 打开状态文件。"));
}

void PaletteWindow::appendFloatingActionMenu(QMenu& menu,const QString& id,const QString& sourcePage,
                                            const QPoint& point,const QString& process,const QString& parameters,
                                            const std::function<bool()>& active,const ActionMenuRun& run)
{
    const auto* target=findAction(document_,id);
    if(!target || !active())return;
    const auto symbol=[this](const QString& name){return searchSymbol("fa:"+name+":#159de5",document_);};
    appendCopyAction(menu,id,active);
    auto* debug=menu.addAction(symbol("bug"),QStringLiteral("调试运行"),this,[active,run,parameters]{
        if(active())run(parameters,true);
    });
    debug->setObjectName("floatingDebug");
    debug->setToolTip(QStringLiteral("使用悬浮按钮的参数调试运行"));
    const auto extra=extraActionMenu(id);
    if(!target->contextMenu.isEmpty() || !extra.isEmpty()){
        auto* separator=menu.addSeparator();
        const auto choose=[this,id,active,run,fixed=target->contextMenu,extra](const QString& input,bool trace){
            if(!active())return;
            const auto* current=findAction(document_,id);
            if(!current || current->contextMenu!=fixed || extraActionMenu(id)!=extra){
                setStatus(QStringLiteral("动作菜单已更新，请重新打开。"));return;
            }
            run(input,trace);
        };
        QString error;
        if(!appendActionMenu(menu,target->contextMenu,document_,choose,error,extra))menu.removeAction(separator);
    }
    const auto onPage=[this,id](const QString& pageId){
        const auto* page=localTextPage(pageId);
        if(!page)return false;
        const auto slot=page->actionIds.indexOf(id);
        return slot>=0 && slot<textPageSlotCount(pageId);
    };
    QStringList pages;
    if(onPage(sourcePage))pages<<sourcePage;
    else for(const auto& page:document_.pages)if(onPage(page.id))pages<<page.id;
    if(!pages.isEmpty()){
        menu.addSeparator();
        const auto addPageAction=[&](bool text){
            const auto label=text?QStringLiteral("添加动作页到文本悬浮窗"):QStringLiteral("悬浮动作页");
            const auto invoke=[this,active,onPage,text,point,process](const QString& pageId){
                if(!active() || !onPage(pageId))return;
                if(text)emit addTextPageRequested(pageId);
                else emit floatPageRequested(pageId,point,process);
            };
            const auto icon=symbol(text?"plus-square-o":"arrow-circle-o-up");
            QAction* action=nullptr;
            if(pages.size()==1){
                action=menu.addAction(icon,label,this,[invoke,page=pages.first()]{invoke(page);});
                action->setData(pages.first());
                action->setToolTip(localTextPage(pages.first())->title);
            }else{
                auto* options=menu.addMenu(icon,label);
                action=options->menuAction();
                int index=0;
                for(const auto& page:pages){
                    const auto title=QString(localTextPage(page)->title).replace("&","&&");
                    auto* entry=options->addAction(QString::number(++index)+" · "+title,this,[invoke,page]{invoke(page);});
                    entry->setData(page);
                    entry->setToolTip(page);
                }
            }
            action->setObjectName(text?"floatingAddTextPage":"floatingFloatPage");
        };
        addPageAction(false);addPageAction(true);
    }
    menu.addSeparator();
    appendActionInfo(menu,id,active);
}

QMenu* PaletteWindow::createWorkflowActionMenu(const QString& id,bool customOnly,const ActionMenuRun& choose,QString& error)
{
    error.clear();
    const auto* target=findAction(document_,id);
    if(!target){error=QStringLiteral("目标动作不存在。");return nullptr;}
    auto* menu=new QMenu(this);
    menu->setObjectName("workflowActionMenu");
    if(!customOnly)actionMenu(*menu,id,choose);
    else if(!appendActionMenu(*menu,target->contextMenu,document_,choose,error,extraActionMenu(id))){
        if(error.isEmpty())error=QStringLiteral("目标动作没有自定义菜单。");
        delete menu;
        return nullptr;
    }
    return menu;
}
void PaletteWindow::showActionMenu(const QString& id,const QPoint& position)
{
    if(!findAction(document_,id))return;
    QMenu menu(this);actionMenu(menu,id);menu.exec(position);
}
void PaletteWindow::slotMenu(const QString& pageId,int slot,const QPoint& position)
{
    const auto* page=findPage(document_,pageId); if(!page || slot<0 || slot>=page->actionIds.size()) return;
    const auto id=page->actionIds[slot]; QMenu menu(this);
    if(!id.isEmpty()){
        actionMenu(menu,id);
        auto* floating=menu.addAction(QStringLiteral("悬浮"),this,[this,id,position,pageId]{
            emit floatActionRequested(id,position,process_,pageId);
        });
        floating->setObjectName("panelFloatAction");
        floating->setEnabled(!busy_ && findAction(document_,id));
        auto* floatPage=menu.addAction(QStringLiteral("悬浮动作页"),this,[this,pageId,position]{
            emit floatPageRequested(pageId,position,process_);
        });
        floatPage->setObjectName("panelFloatPage");
        floatPage->setEnabled(!busy_ && localTextPage(pageId));
        auto* addTextPage=menu.addAction(QStringLiteral("添加动作页到文本悬浮窗"),this,[this,pageId]{emit addTextPageRequested(pageId);});
        addTextPage->setObjectName("panelAddTextPage");
        addTextPage->setEnabled(!busy_ && localTextPage(pageId));
        menu.addAction(QStringLiteral("剪切"),this,[this,pageId,slot]{clipboardAction(pageId,slot,1);})->setEnabled(!busy_);
        menu.addAction(QStringLiteral("创建副本"),this,[this,id,pageId,slot]{
            const auto* existing=findAction(document_,id); if(!existing || document_.actions.size()>=1000) return;
            auto clone=*existing; clone.id=newId(); clone.hotkey.clear(); clone.additionalHotkeys.clear(); clone.title+=QStringLiteral(" 副本"); document_.actions.append(clone);
            findPage(document_,pageId)->actionIds[slot]=clone.id; commit(); emit editActionRequested(clone.id);
        });
        menu.addAction(QStringLiteral("从此位置移除"),this,[this,pageId,slot]{findPage(document_,pageId)->actionIds[slot].clear();commit();}); menu.addSeparator();
    }
    const auto targetValid=[this,pageId,slot,id]{
        const auto* target=findPage(document_,pageId);
        return !busy_ && target && slot<target->actionIds.size() && target->actionIds[slot]==id;
    };
    const auto canCreate=[this,targetValid]{return targetValid() && document_.actions.size()<1000;};
    const auto createWorkflow=[this,pageId,slot,canCreate]{if(canCreate())emit newActionRequested(pageId,slot);};
    const auto createBasic=[this,pageId,slot,canCreate](StepType type){
        if(canCreate())emit newBasicActionRequested(pageId,slot,type);
    };
    if(id.isEmpty()){
        menu.setObjectName("panelCreateMenu");
        menu.setStyleSheet(QStringLiteral(
            "QMenu#panelCreateMenu{background:#f6f6f6;color:#161616;border:1px solid #a5a5a5;padding:3px 0;font-size:13px;}"
            "QMenu#panelCreateMenu::item{padding:3px 23px 3px 18px;min-width:123px;}"
            "QMenu#panelCreateMenu::icon{padding-left:7px;}"
            "QMenu#panelCreateMenu::separator{height:1px;background:#d1d1d1;margin:3px 4px 3px 32px;}"
            "QMenu#panelCreateMenu::item:selected{background:#d5eafa;}"
            "QMenu#panelCreateMenu::item:disabled{color:#8a8a8a;}"));
        const auto add=[&](const QString& key,const QString& title,const QString& glyph,auto handler){
            auto* entry=menu.addAction(actionIcon({},"fa:"+glyph+":#55a5f5"),title,this,handler);
            entry->setObjectName("create"+key);
            entry->setEnabled(canCreate());
        };
        add("Basic",QStringLiteral("新建基础动作"),"Light_Plus",[this,pageId,slot,canCreate]{
            if(canCreate())emit newBasicChoiceRequested(pageId,slot);
        });
        add("Workflow",QStringLiteral("新建组合动作"),"Light_Zap",createWorkflow);
        menu.addSeparator();
        const auto basic=[&](const QString& key,const QString& label,const QString& glyph,StepType type){
            add(key,label,glyph,[createBasic,type]{createBasic(type);});
        };
        basic("Program",QStringLiteral("启动软件"),"Brands_Windows",StepType::OpenProgram);
        basic("File",QStringLiteral("打开文件"),"Light_FileCheck",StepType::OpenFile);
        basic("Folder",QStringLiteral("打开文件夹"),"Light_FolderOpen",StepType::OpenFolder);
        basic("Command",QStringLiteral("运行命令"),"Light_Send",StepType::OpenProgram);
        menu.addSeparator();
        basic("Url",QStringLiteral("打开网址"),"Light_Globe",StepType::OpenUrl);
        basic("Keys",QStringLiteral("模拟按键"),"Light_Keyboard",StepType::SendKeys);
        basic("Text",QStringLiteral("发送文本"),"Light_MessageSquare",StepType::PasteText);
        basic("Script",QStringLiteral("执行脚本"),"Light_ScrollText",StepType::RunScript);
        basic("Page",QStringLiteral("加载动作页"),"Light_Layers",StepType::LoadPage);
        menu.addSeparator();
    }else{
        menu.addAction(QStringLiteral("新建组合动作"),this,createWorkflow)->setEnabled(canCreate());
        auto* basic=menu.addMenu(QStringLiteral("创建基础动作"));
        basic->setEnabled(canCreate());
        for(const auto type:{StepType::OpenProgram,StepType::OpenFile,StepType::OpenFolder,StepType::SendKeys,StepType::OpenUrl,StepType::PasteText,StepType::RunScript,StepType::LoadPage})
            basic->addAction(stepTypeLabel(type),this,[createBasic,type]{createBasic(type);});
    }
    menu.addAction(QStringLiteral("粘贴"),this,[this,pageId,slot,targetValid]{if(targetValid())clipboardAction(pageId,slot,2);})->setEnabled(targetValid()&&ActionClipboard::available());
    auto* existing=menu.addMenu(QStringLiteral("添加已有动作"));
    existing->setEnabled(targetValid() && !document_.actions.isEmpty());
    for(const auto& action:document_.actions) existing->addAction(actionIcon(action.iconFile,action.icon,document_.panel.iconColor),action.title,this,[this,pageId,slot,targetValid,id=action.id]{
        if(!targetValid() || !findAction(document_,id))return;
        findPage(document_,pageId)->actionIds[slot]=id;commit();
    });
    menu.addSeparator(); menu.addAction(QStringLiteral("场景与动作管理"),this,&PaletteWindow::manageRequested); menu.exec(position);
}
void PaletteWindow::clipboardAction(const QString& pageId,int slot,int operation)
{
    if(busy_)return;const auto* page=findPage(document_,pageId);if(!page||slot<0||slot>=page->actionIds.size())return;
    QString error;
    if(operation==2){if(ActionClipboard::paste(document_,clipboardScope_,pageId,slot,error))commit();else setStatus(error);}
    else if(!ActionClipboard::copy(document_,page->actionIds[slot],clipboardScope_,pageId,slot,operation==1,error))setStatus(error);
}
void PaletteWindow::pageMenu(bool global,const QPoint& position)
{
    const auto profileId=global?QStringLiteral("global"):contextId_;
    const auto* scene=findProfile(document_,profileId);
    if(!scene)return;
    const auto ids=availablePageIds(document_,*scene,hostName_);
    QMenu menu(this);
    menu.setObjectName("panelPageMenu");
    if(!global&&!temporaryPage_.isEmpty()){
        auto* back=menu.addAction(QStringLiteral("返回场景动作页"),this,&PaletteWindow::returnToScene);
        back->setObjectName("pageReturnToScene");
    }
    if(!ids.isEmpty()){
        auto* home=menu.addAction(QStringLiteral("返回第一页"),this,[this,profileId]{
            const auto* current=findProfile(document_,profileId);
            if(current)choosePage(profileId,availablePageIds(document_,*current,hostName_).value(0));
        });
        home->setObjectName("pageReturnToFirst");
        home->setEnabled((!global&&!temporaryPage_.isEmpty())||currentPageIds_.value(profileId)!=ids.first());
    }
    if(ids.size()>1){
        auto* pages=menu.addMenu(QStringLiteral("切换动作页"));
        pages->setObjectName("panelPageChoices");
        pages->setStyleSheet(QStringLiteral("QMenu { menu-scrollable: 1; }"));
        for(int i=0;i<ids.size();++i){
            const auto id=ids[i];
            const auto label=QString(findPage(document_,id)->title).replace("&","&&");
            auto* choice=pages->addAction(QStringLiteral("%1 · %2").arg(i+1).arg(label));
            choice->setData(id);
            choice->setCheckable(true);
            choice->setChecked((global||temporaryPage_.isEmpty())&&currentPageIds_.value(profileId)==id);
            connect(choice,&QAction::triggered,this,[this,profileId,id]{choosePage(profileId,id);});
        }
    }
    if(!menu.isEmpty())menu.addSeparator();
    auto* create=menu.addAction(QStringLiteral("新建空白动作页"),this,[this,profileId,global]{
        if(busy_||document_.pages.size()>=1000||(!global&&profileId!=contextId_))return;
        auto* profile=findProfile(document_,profileId);
        if(!profile)return;
        Page page{newId(),QStringLiteral("第 %1 页").arg(profile->pageIds.size()+1)};
        int insertAt=int(profile->pageIds.size());
        const auto* generic=findProfile(document_,QStringLiteral("generic"));
        if(generic&&profileId!=generic->id){
            for(int i=0;i<insertAt;++i)if(generic->pageIds.contains(profile->pageIds[i])){insertAt=i;break;}
        }
        document_.pages.append(page);
        profile->pageIds.insert(insertAt,page.id);
        if(!global)temporaryPage_.clear();
        currentPageIds_.insert(profileId,page.id);
        commit();
    });
    create->setObjectName("pageCreateBlank");
    create->setEnabled(!busy_&&document_.pages.size()<1000);
    menu.addAction(QStringLiteral("场景与动作管理"),this,&PaletteWindow::manageRequested); menu.exec(position);
}
void PaletteWindow::commit(){emit textPagesChanged();refreshTools();rebuild();emit documentEdited(document_);}
void PaletteWindow::setBusy(bool busy)
{
    if(busy)pendingPanelPress_=0;
    busy_=busy; blockApplication_->setEnabled(!busy); cancel_->setVisible(busy); applyAppearance();
    if(dashboard_)static_cast<PageDashboard*>(dashboard_.data())->setRunning(busy);
    if(toolbox_)toolbox_->setBusy(busy);
    if(applications_)applications_->setBusy(busy);
    refreshVectorLibrary(iconLibrary_,busy);
    for(auto* tile:findChildren<QPushButton*>("tile")) tile->setEnabled(!busy);
}
void PaletteWindow::setSyncState(SyncState state)
{
    QString title;
    switch (state) {
    case SyncState::Idle: break;
    case SyncState::Pending: title=QStringLiteral("本机有修改，等待手动同步"); break;
    case SyncState::Running: title=QStringLiteral("正在同步"); break;
    case SyncState::Failed: title=QStringLiteral("同步出错"); break;
    }
    const auto tip = title + QStringLiteral(" · 查看同步历史");
    syncButton_->setAccessibleName(tip);
    syncButton_->setToolTip(tip);
    syncButton_->setProperty("syncState",static_cast<int>(state));
    syncButton_->setVisible(state!=SyncState::Idle);
    syncNow_->setEnabled(state!=SyncState::Running);
    if (state==SyncState::Running) syncAnimation_->start();
    else syncAnimation_->stop();
    syncButton_->update();
}

void PaletteWindow::setPhoneConnectionAvailable(bool available)
{
    phoneButton_->setVisible(available);
}

void PaletteWindow::setPushStatus(const QString& account, const QString& state, bool active, bool connected,
                                  std::optional<bool> deviceActivity)
{
    const bool activeDevice=connected && deviceActivity.value_or(false);
    const bool known=connected && deviceActivity.has_value();
    const auto label=account.isEmpty()?QStringLiteral("用户中心"):QStringLiteral("用户中心：%1").arg(account);
    userCenter_->setText(fontMetrics().elidedText(label,Qt::ElideRight,205).replace("&","&&"));
    pushStatus_->setText(state);
    pushStatus_->setIcon(userIcon(connected && !known ? UserGlyph::Unknown : UserGlyph::State,
                                  activeDevice ? QColor("#078317") :
                                  active && !connected ? QColor("#dd9220") : QColor("#777777")));
    pushActivate_->setVisible(known && !activeDevice);
    userButton_->setProperty("pushActivityKnown",known);
    userButton_->setProperty("pushActiveDevice",activeDevice);
    pushToggle_->setText(active?QStringLiteral("断开推送服务连接"):QStringLiteral("连接到推送服务"));
    pushToggle_->setIcon(userIcon(active?UserGlyph::Disconnect:UserGlyph::Connect));
    userButton_->setProperty("pushOnline",connected);
    userButton_->setProperty("pushActive",active);
    userButton_->setToolTip(QStringLiteral("推送服务 · %1").arg(state));
    userButton_->setAccessibleName(QStringLiteral("用户中心与推送服务，%1").arg(state));
    userButton_->update();
}

void PaletteWindow::setStatus(const QString& message){status_->setText(message);footer_->setToolTip(message);setToolTip(message);}
void PaletteWindow::showSearch(const QString& initialQuery,bool replaceQuery)
{
    if(replaceQuery)search_->setText(initialQuery);
    search_->show();search_->setFocus();rebuild();
}
void PaletteWindow::toggleContextLock() { lock_->toggle(); }
const Page* PaletteWindow::localTextPage(const QString& id) const
{
    const auto* page=findPage(document_,id);
    if(!page || (!page->hostName.trimmed().isEmpty() && page->hostName.compare(hostName_,Qt::CaseInsensitive)!=0))
        return nullptr;
    return page;
}

QString PaletteWindow::defaultTextPage() const
{
    const auto* global=findProfile(document_,"global");
    return global ? availablePageIds(document_,*global,hostName_).value(0) : QString();
}

int PaletteWindow::textPageSlotCount(const QString& id) const
{
    const auto* global=findProfile(document_,"global");
    return global && global->pageIds.contains(id) ? GlobalSlots : PageSlots;
}

QPushButton* PaletteWindow::createTextFloatButton(QWidget* parent,const QString& actionId) const
{
    const auto* action=findAction(document_,actionId);
    if(!action)return nullptr;
    auto* tile=pageActionButton(parent,action,document_.panel,adornments_.value(actionId),busy_,"textFloatAction");
    connect(this,&PaletteWindow::adornmentsChanged,tile,[tile,actionId](const QMap<QString,ActionAdornment>& values){
        const auto next=values.value(actionId);
        if(next!=tile->adornment)tile->setAdornment(next);
    });
    tile->setFocusPolicy(Qt::NoFocus);
    return tile;
}

bool PaletteWindow::dismissDashboard()
{
    if(!dashboard_ || !dashboard_->isVisible())return false;
    dashboard_->reject();
    return true;
}

bool PaletteWindow::presentDashboard(const QString& profile,QString& error)
{
    const auto* global=findProfile(document_,"global");
    const auto* current=findProfile(document_,profile);
    if(!global || !current || profile=="global"){
        error=QStringLiteral("未找到仪表盘场景。");
        return false;
    }
    const auto top=availablePageIds(document_,*global,hostName_);
    const auto bottom=availablePageIds(document_,*current,hostName_);
    auto* screen=QGuiApplication::screenAt(QCursor::pos());
    if(!screen)screen=QGuiApplication::primaryScreen();
    if(!screen || (top.isEmpty() && bottom.isEmpty())){
        error=QStringLiteral("没有可在本机显示的动作页。");
        return false;
    }
    dismissDashboard();
    if(!pinned_)hide();
    auto* view=new PageDashboard(this,document_,adornments_,top,bottom,screen->geometry(),busy_,
                                 [this](const QString& id){activateAction(id);});
    dashboard_=view;
    view->setProperty("profile",profile);
    view->show();
    view->raise();
    view->activateWindow();
    view->setFocus();
    error.clear();
    return true;
}

bool PaletteWindow::releaseOnAction(quint64 press,const QPoint& localPoint)
{
    if(!press || press!=pendingPanelPress_)return false;
    pendingPanelPress_=0;
    if(!isVisible() || busy_ || !document_.panel.runOnPanelRelease || !rect().contains(localPoint)
        || QApplication::activePopupWidget() || QApplication::activeModalWidget())return false;
    auto* tile=qobject_cast<QPushButton*>(childAt(localPoint));
    if(!tile || !tile->isEnabled() || !tile->isVisible() || tile->objectName()!="tile"
        || !tile->property("slot").isValid())return false;
    const auto id=tile->property("actionId").toString();
    if(id.isEmpty() || !findAction(document_,id))return false;
    activateAction(id);
    return true;
}

void PaletteWindow::present(bool atCursor,quint64 press,OpenSource source)
{
    dismissDashboard();
    openSource_=source;
    const auto* screen=QGuiApplication::screenAt(QCursor::pos()); if(!screen) screen=QGuiApplication::primaryScreen();
    for(const auto& profile:document_.profiles) if(profile.returnToFirst) currentPageIds_.remove(profile.id);
    search_->clear(); search_->hide(); rebuild();
    if(!isVisible() && screen){
        const auto area=screen->availableGeometry(); auto point=atCursor ? QCursor::pos()-QPoint(width()/2,40) : area.center()-rect().center();
        point.setX(std::clamp(point.x(),area.left(),std::max(area.left(),area.right()-width()+1)));
        point.setY(std::clamp(point.y(),area.top(),std::max(area.top(),area.bottom()-height()+1))); move(point);
    }
    show(); raise(); activateWindow(); setFocus();
    pendingPanelPress_=(atCursor && !busy_ && document_.panel.runOnPanelRelease) ? press : 0;
}
void PaletteWindow::showVectorLibrary()
{
    if(!isVisible())return;
    if(toolbox_)toolbox_->hide();
    if(applications_)applications_->hide();
    if(!search_->isHidden()){
        search_->hide();search_->clear();rebuild();
    }
    if(!iconLibrary_){
        iconLibrary_=createVectorLibrary(this,[this]()->const Document&{return document_;});
        iconLibrary_->installEventFilter(this);
    }
    refreshVectorLibrary(iconLibrary_,busy_);
    if(!iconLibrary_->isVisible()){
        const auto screenArea=screen()->availableGeometry();
        const auto panel=frameGeometry();
        const int right=screenArea.right()-panel.right()-10;
        const int left=panel.left()-screenArea.left()-10;
        const bool useRight=right>=iconLibrary_->width() || right>=left;
        const int available=useRight?right:left;
        if(available>=iconLibrary_->minimumWidth())
            iconLibrary_->resize(qMin(588,available),qMin(680,screenArea.height()-48));
        const int x=useRight?panel.right()+8:panel.left()-iconLibrary_->width()-8;
        iconLibrary_->move(platform::clampWindowToScreen(QPoint(x,panel.top()),iconLibrary_->size(),screenArea));
    }
    iconLibrary_->showNormal();iconLibrary_->raise();iconLibrary_->activateWindow();
    auto* input=iconLibrary_->findChild<QLineEdit*>("vectorSearch");
    input->setFocus();input->selectAll();
}

void PaletteWindow::showTools(bool applications)
{
    if (!isVisible()) return;
    if (!search_->isHidden()) {
        search_->hide();
        search_->clear();
        rebuild();
    }
    if(iconLibrary_)iconLibrary_->hide();
    auto*& window = applications ? applications_ : toolbox_;
    if (auto* previous = applications ? toolbox_ : applications_) previous->hide();
    if (!window) {
        const auto source = applications ? PanelToolsWindow::Source::Applications : PanelToolsWindow::Source::Toolbox;
        window = new PanelToolsWindow(source, this);
        window->installEventFilter(this);
    }
    window->present(document_, busy_);
}

void PaletteWindow::refreshTools()
{
    refreshVectorLibrary(iconLibrary_,busy_);
    if (toolbox_ && toolbox_->isVisible()) toolbox_->refreshActions(document_);
    if (applications_ && applications_->isVisible()) applications_->invalidateDrags();
}

void PaletteWindow::checkPanelFocus()
{
    QTimer::singleShot(0, this, [this] {
        if (!isVisible() || pinned_ || isActiveWindow() || QApplication::activePopupWidget()
            || QApplication::activeModalWidget()) return;
        if(iconLibrary_ && iconLibrary_->isVisible() && iconLibrary_->isActiveWindow())return;
        for (auto* window : {toolbox_, applications_})
            if (window && window->isVisible() && window->isActiveWindow()) return;
        hide();
    });
}

bool PaletteWindow::toolDrop(QWidget* widget, QEvent* event)
{
    auto* tile = dynamic_cast<Tile*>(widget);
    auto* drop = static_cast<QDropEvent*>(event);
    const auto* mime = drop->mimeData();
    if (!tile || !PanelToolsWindow::isToolDrag(mime)) return false;
    drop->ignore();
    const bool final = event->type() == QEvent::Drop;
    tile->externalDropHighlight = false;
    tile->update();
    if (busy_ || !tile->isVisible() || !tile->isEnabled() || !drop->possibleActions().testFlag(Qt::CopyAction)
        || mime->hasFormat("application/x-actionpanel-slot") || mime->hasText() || mime->hasUrls()) return true;
    const auto pageId = tile->pageId;
    const int slot = tile->slot;
    const auto* page = findPage(document_, pageId);
    if (!page || slot < 0 || slot >= page->actionIds.size() ||
        page->actionIds[slot] != tile->property("actionId").toString()) return true;
    std::optional<PanelToolEntry> entry;
    if (toolbox_) entry = toolbox_->resolve(mime);
    if (!entry && applications_) entry = applications_->resolve(mime);
    if (!entry) return true;
    const bool existing = entry->kind == PanelToolEntry::Existing;
    const bool link = existing && !(drop->modifiers() & Qt::ControlModifier);
    const auto* source = existing ? findAction(document_, entry->key) : nullptr;
    if ((existing && !source) || (link && page->actionIds[slot] == entry->key)) return true;
    if (!link && document_.actions.size() >= 1000) {
        setStatus(QStringLiteral("动作数量已达 1000。"));
        return true;
    }
    if (entry->kind == PanelToolEntry::Application && !QFileInfo(entry->key).isFile()) {
        setStatus(QStringLiteral("启动项已移除，请刷新列表。"));
        return true;
    }
    if (!final) {
        tile->externalDropHighlight = true;
        drop->setDropAction(Qt::CopyAction);
        drop->accept();
        return true;
    }
    auto next = document_;
    QString id = entry->key;
    if (!link) {
        Action action;
        if (source) {
            action = *source;
            action.hotkey.clear();
            action.additionalHotkeys.clear();
        } else {
            action.title = entry->title.left(80);
            if (entry->kind != PanelToolEntry::Composite) {
                Step step;
                step.type = entry->type;
                if (entry->kind == PanelToolEntry::Application) {
                    step.value = entry->key;
                    action.iconFile = entry->key;
                } else if (step.type == StepType::RunScript) step.arguments = "powershell";
                action.steps.append(step);
            }
        }
        id = action.id = newId();
        next.actions.append(std::move(action));
    }
    findPage(next, pageId)->actionIds[slot] = id;
    const auto json = serialize(next);
    Document checked;
    QString error;
    if (!deserialize(json, checked, error)) { setStatus(error); return true; }
    if (QJsonDocument(json).toJson(QJsonDocument::Indented).size() > 8 * 1024 * 1024) {
        setStatus(QStringLiteral("配置文件超过 8 MB，未添加动作。"));
        return true;
    }
    drop->setDropAction(Qt::CopyAction);
    drop->accept();
    document_ = std::move(next);
    commit();
    if (entry->kind == PanelToolEntry::Composite || entry->kind == PanelToolEntry::Basic)
        emit editActionRequested(id);
    return true;
}

bool PaletteWindow::eventFilter(QObject* watched,QEvent* event)
{
    if ((watched == toolbox_ || watched == applications_ || watched == iconLibrary_) && event->type() == QEvent::WindowDeactivate)
        checkPanelFocus();
    if ((event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove || event->type() == QEvent::Drop)
        && toolDrop(qobject_cast<QWidget*>(watched), event)) return true;
    // The ordinary left drag still belongs to ActionSlotDrag. A floating drag
    // never starts a slot move, even if the pointer is released over another tile.
    if(watched==globalRegion_ || watched==contextRegion_ || watched->property("slot").isValid()){
        auto* source=static_cast<QWidget*>(watched);
        if(event->type()==QEvent::ContextMenu && suppressFloatMenu_ &&
           static_cast<QContextMenuEvent*>(event)->reason()==QContextMenuEvent::Mouse){
            suppressFloatMenu_=false;
            return true;
        }
        if(event->type()==QEvent::MouseButtonPress){
            auto* e=static_cast<QMouseEvent*>(event);
            cancelFloatDrag();
            suppressFloatMenu_=false;
            const bool right=e->button()==Qt::RightButton;
            const bool page=right && e->modifiers().testFlag(Qt::ControlModifier);
            const bool drag=right || (e->button()==Qt::LeftButton && e->modifiers().testFlag(Qt::AltModifier));
            if(!busy_ && drag && !source->property("pageId").toString().isEmpty() &&
               (page || source->property("actionId").isValid())){
                if(auto* tile=dynamic_cast<Tile*>(source))tile->dismissZoom();
                floatSource_=source;
                floatButton_=e->button();
                floatPageGesture_=page;
                floatStart_=e->globalPosition().toPoint();
                pendingPanelPress_=0;
                return true;
            }
        }else if(floatSource_==source && event->type()==QEvent::MouseMove){
            const auto point=static_cast<QMouseEvent*>(event)->globalPosition().toPoint();
            if(!floatPageGesture_ && (point-floatStart_).manhattanLength()>=QApplication::startDragDistance()){
                source->setCursor(Qt::DragCopyCursor);
                if(!floatPreview_){
                    floatPreview_=new QLabel(this,Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowTransparentForInput);
                    floatPreview_->setObjectName("panelFloatPreview");
                    floatPreview_->setAttribute(Qt::WA_ShowWithoutActivating);
                    floatPreview_->setScaledContents(true);
                    floatPreview_->setStyleSheet("background:white; border:1px solid #ababab;");
                }
                if(!floatPreview_->isVisible()){
                    floatPreview_->setPixmap(source->grab());
                    floatPreview_->resize(source->size()+QSize(2,2));
                }
                floatPreview_->move(point-floatPreview_->rect().center());
                floatPreview_->show();
            }
            return true;
        }else if(floatSource_==source && event->type()==QEvent::MouseButtonRelease){
            auto* e=static_cast<QMouseEvent*>(event);
            if(e->button()==floatButton_){
                cancelFloatDrag();
                const auto point=e->globalPosition().toPoint();
                const bool dragged=(point-floatStart_).manhattanLength()>=QApplication::startDragDistance();
                suppressFloatMenu_=e->button()==Qt::RightButton && (floatPageGesture_ || dragged);
                if(!busy_ && source->isVisible()){
                    if(floatPageGesture_ && !dragged)
                        emit floatPageRequested(source->property("pageId").toString(),point,process_);
                    else if(!floatPageGesture_ && dragged && !frameGeometry().contains(point))
                        emit floatActionRequested(source->property("actionId").toString(),point,process_,source->property("pageId").toString());
                }
                return true;
            }
        }else if(floatSource_==source && (event->type()==QEvent::Hide || event->type()==QEvent::EnabledChange)){
            cancelFloatDrag();
        }
    }
    if(event->type()==QEvent::MouseButtonPress&&static_cast<QMouseEvent*>(event)->button()==Qt::MiddleButton){
        // Consume the press on controls too so it cannot bubble into an empty region.
        if(auto* button=qobject_cast<QPushButton*>(watched)){
            if(button->objectName()!="emptySlot")return true;
        }else if(watched!=globalRegion_&&watched!=contextRegion_&&watched!=waist_&&watched!=footer_
                 &&watched->objectName()!="panelHeader"&&watched->objectName()!="pageIndicators"){
            return QDialog::eventFilter(watched,event);
        }
        dragging_=false;
        hide();
        return true;
    }
    if(event->type()==QEvent::KeyPress&&watched->property("slot").isValid()){
        auto* key=static_cast<QKeyEvent*>(event);const int operation=key->matches(QKeySequence::Copy)?0:key->matches(QKeySequence::Cut)?1:key->matches(QKeySequence::Paste)?2:-1;
        if(operation>=0){clipboardAction(watched->property("pageId").toString(),watched->property("slot").toInt(),operation);return true;}
    }
    if(event->type()==QEvent::Resize&&qobject_cast<QScrollArea*>(searchScroll_)->viewport()==watched){
        const int tileWidth=std::min(document_.panel.tileWidth,std::max(1,(static_cast<QWidget*>(watched)->width()-3*document_.panel.buttonSpacing)/4));
        for(auto* tile:searchScroll_->findChildren<QPushButton*>("tile"))tile->setFixedWidth(tileWidth);
    }
    if(event->type()==QEvent::Wheel){
        const auto region=watched->property("region").toString();
        if(watched==globalRegion_ || watched==contextRegion_ || !region.isEmpty()){
            auto* wheel=static_cast<QWheelEvent*>(event); const int delta=wheel->angleDelta().y();
            if(delta) turnPage(watched==globalRegion_ || region=="global",delta>0 ? -1:1); return true;
        }
    }
    if(watched->objectName()=="panelHeader" || watched==waist_){
        if(event->type()==QEvent::MouseButtonPress){auto* e=static_cast<QMouseEvent*>(event);if(e->button()==Qt::LeftButton){dragging_=true;dragOffset_=e->globalPosition().toPoint()-pos();return true;}}
        if(event->type()==QEvent::MouseMove && dragging_){move(static_cast<QMouseEvent*>(event)->globalPosition().toPoint()-dragOffset_);return true;}
        if(event->type()==QEvent::MouseButtonRelease) dragging_=false;
    }
    return QDialog::eventFilter(watched,event);
}
void PaletteWindow::changeEvent(QEvent* event)
{
    if(event->type()==QEvent::ActivationChange&&isActiveWindow()&&glassWindow_)platform::positionGlassBackdrop(glassWindow_,static_cast<platform::Window>(winId()));
    if(event->type()==QEvent::ActivationChange && !isActiveWindow() && !pinned_)
        checkPanelFocus();
    QDialog::changeEvent(event);
}
void PaletteWindow::closeEvent(QCloseEvent* event){event->ignore();hide();}
} // namespace ap
