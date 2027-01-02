#include "iconcrop.h"
#include "actionicon.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSlider>
#include <QWheelEvent>
#include <functional>

namespace ap {
namespace {
class CropView final : public QWidget {
public:
    explicit CropView(QImage source):image_(std::move(source))
    {
        setObjectName("iconCropView");setAccessibleName(QStringLiteral("拖动图片，滚轮缩放，方向键微调"));
        setMinimumSize(216,216);setFocusPolicy(Qt::StrongFocus);setCursor(Qt::OpenHandCursor);
        reset();
    }
    std::function<void()> changed;
    std::function<void(int)> zoomBy;
    void reset()
    {
        zoom_=100;center_=QPointF(image_.width()/2.,image_.height()/2.);refresh();
    }
    void setZoom(int value){zoom_=value;refresh();}
    QRect sourceRect() const
    {
        const int edge=qMax(1,qRound(100.*qMin(image_.width(),image_.height())/zoom_));
        return {qBound(0,qRound(center_.x()-edge/2.),image_.width()-edge),
                qBound(0,qRound(center_.y()-edge/2.),image_.height()-edge),edge,edge};
    }
    QImage cropped() const{return image_.copy(sourceRect());}
protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);p.fillRect(rect(),QColor("#e3e7eb"));
        const auto region=frame();
        p.setClipRect(region);
        for(int y=region.top();y<=region.bottom();y+=10)
            for(int x=region.left();x<=region.right();x+=10)
                p.fillRect(x,y,10,10,((x-region.left())/10+(y-region.top())/10)%2?QColor("#f2f4f6"):QColor("#ffffff"));
        p.setRenderHint(QPainter::SmoothPixmapTransform);p.drawImage(region,image_,sourceRect());
        p.setClipping(false);
        p.setPen(QPen(hasFocus()?QColor("#2588d9"):QColor("#7c8994"),1));
        p.drawRect(region.adjusted(-1,-1,0,0));
        if(dragging_){
            p.setPen(QColor(255,255,255,165));
            for(int n=1;n<=2;++n){
                const int x=region.left()+n*region.width()/3,y=region.top()+n*region.height()/3;
                p.drawLine(x,region.top(),x,region.bottom());p.drawLine(region.left(),y,region.right(),y);
            }
        }
    }
    void mousePressEvent(QMouseEvent* event) override
    {
        if(event->button()!=Qt::LeftButton || !frame().contains(event->pos()))return;
        dragging_=true;last_=event->position();setCursor(Qt::ClosedHandCursor);update();
    }
    void mouseMoveEvent(QMouseEvent* event) override
    {
        if(!dragging_)return;
        shift(event->position());
    }
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if(event->button()==Qt::LeftButton && dragging_){
            shift(event->position());dragging_=false;setCursor(Qt::OpenHandCursor);update();
        }
    }
    void wheelEvent(QWheelEvent* event) override
    {
        if(zoomBy && event->angleDelta().y())zoomBy(event->angleDelta().y()>0?10:-10);
        event->accept();
    }
    void keyPressEvent(QKeyEvent* event) override
    {
        const int step=event->modifiers().testFlag(Qt::ShiftModifier)?10:1;
        switch(event->key()){
        case Qt::Key_Left:center_.rx()-=step;break;
        case Qt::Key_Right:center_.rx()+=step;break;
        case Qt::Key_Up:center_.ry()-=step;break;
        case Qt::Key_Down:center_.ry()+=step;break;
        default:QWidget::keyPressEvent(event);return;
        }
        refresh();
    }
private:
    QRect frame() const
    {
        const int side=qMax(1,qMin(width(),height())-20);
        return {(width()-side)/2,(height()-side)/2,side,side};
    }
    void shift(const QPointF& position)
    {
        center_-=(position-last_)*(qreal(sourceRect().width())/frame().width());
        last_=position;refresh();
    }
    void refresh()
    {
        const auto half=sourceRect().width()/2.;
        center_.setX(qBound(half,center_.x(),image_.width()-half));
        center_.setY(qBound(half,center_.y(),image_.height()-half));
        update();if(changed)changed();
    }
    QImage image_;
    QPointF center_,last_;
    int zoom_=100;
    bool dragging_=false;
};
}

bool cropActionIcon(QWidget* owner,const QImage& source,QString& result)
{
    if(source.isNull())return false;
    QDialog dialog(owner);
    dialog.setWindowTitle(QStringLiteral("裁剪图标"));dialog.setObjectName("iconCropDialog");
    dialog.setStyleSheet(QStringLiteral(
        "QDialog#iconCropDialog{background:white;color:#333;}"
        "QDialog#iconCropDialog QPushButton{padding:5px 14px;background:white;color:#222;border:1px solid #6eace4;border-radius:0;}"
        "QDialog#iconCropDialog QPushButton:hover,QDialog#iconCropDialog QPushButton:default{background:#e9f5ff;}"
        "QDialog#iconCropDialog QLabel{color:#495560;font-size:13px;padding:0;}"));
    auto* layout=new QGridLayout(&dialog);
    layout->setContentsMargins(14,14,14,14);layout->setSpacing(12);
    auto* view=new CropView(source);layout->addWidget(view,0,0,1,3);
    auto* preview=new QLabel;preview->setFixedSize(72,72);preview->setAlignment(Qt::AlignCenter);
    preview->setObjectName("iconCropPreview");preview->setAccessibleName(QStringLiteral("裁剪预览"));
    preview->setStyleSheet("QLabel#iconCropPreview{background:#e9f5f8;border:1px solid #757575;}");
    auto* reset=new QPushButton(QStringLiteral("重置"));reset->setObjectName("iconCropReset");reset->setAutoDefault(false);
    auto* side=new QVBoxLayout;side->addStretch();side->addWidget(preview,0,Qt::AlignCenter);
    auto* caption=new QLabel(QStringLiteral("图标预览"));caption->setAlignment(Qt::AlignCenter);
    side->addWidget(caption);side->addSpacing(12);side->addWidget(reset);side->addStretch();
    layout->addLayout(side,0,3);
    auto* zoom=new QSlider(Qt::Horizontal);zoom->setRange(100,800);zoom->setValue(100);
    zoom->setObjectName("iconCropZoom");zoom->setAccessibleName(QStringLiteral("缩放图片"));
    auto* size=new QLabel;size->setObjectName("iconCropSize");
    layout->addWidget(new QLabel(QStringLiteral("缩放")),1,0);
    layout->addWidget(zoom,1,1,1,2);layout->addWidget(size,1,3,Qt::AlignCenter);
    auto* help=new QLabel(QStringLiteral("拖动图片调整位置，滚轮缩放。方向键可微调。"));
    help->setObjectName("iconCropStatus");help->setWordWrap(true);layout->addWidget(help,2,0,1,4);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    auto* ok=buttons->button(QDialogButtonBox::Ok);ok->setText(QStringLiteral("确定"));ok->setDefault(true);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    layout->addWidget(buttons,3,0,1,4);
    layout->setColumnStretch(1,1);layout->setRowStretch(0,1);
    view->changed=[&]{
        const auto ratio=preview->devicePixelRatioF();const int edge=qRound(48*ratio);
        auto pix=QPixmap::fromImage(view->cropped().scaled(edge,edge,Qt::IgnoreAspectRatio,Qt::SmoothTransformation));
        pix.setDevicePixelRatio(ratio);preview->setPixmap(pix);
        size->setText(QString::number(zoom->value())+"%");
        help->setText(QStringLiteral("拖动图片调整位置，滚轮缩放。方向键可微调。"));
    };
    view->zoomBy=[zoom](int delta){zoom->setValue(zoom->value()+delta);};
    QObject::connect(reset,&QPushButton::clicked,&dialog,[&]{zoom->setValue(100);view->reset();});
    QObject::connect(zoom,&QSlider::valueChanged,view,&CropView::setZoom);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{
        const auto packed=packIconBitmap(view->cropped());
        if(packed.isEmpty()){help->setText(QStringLiteral("选区没有可见内容，请调整位置或缩放。"));return;}
        result=packed;dialog.accept();
    });
    view->reset();view->setFocus();
    dialog.resize(430,438);return dialog.exec()==QDialog::Accepted;
}
} // namespace ap
