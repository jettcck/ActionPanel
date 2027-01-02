#include "workflowwindow.h"
#include "actionmenu.h"
#include "stepdescription.h"
#include "moduletoolbox.h"
#include "sharedprogrampane.h"
#include "definitionhistory.h"
#include "actionstore.h"
#include <QDateTime>
#include <QDir>
#include <QRegularExpression>
#include <QShowEvent>
#include "launchoptions.h"
#include "browseroptions.h"
#include "sendtextoptions.h"
#include "hotkey.h"
#include "iconeditor.h"
#include "actionicon.h"
#include "executioncontext.h"
#include "datamodules.h"
#include "uipicker.h"
#include "workflowrefactor.h"
#include "subprogramusage.h"
#include "conditionhelper.h"
#include "modulecombo.h"
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QFileDialog>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QHash>
#include <QHelpEvent>
#include <QToolTip>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScreen>
#include <QToolButton>
#include <QStyleOptionButton>
#include <QStyleOptionComboBox>
#include <QStyledItemDelegate>
#include <QKeyEvent>
#include <QFrame>
#include <QStyle>
#include <QPainter>
#include <QPainterPath>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QPersistentModelIndex>
#include <QSplitter>
#include <QStatusBar>
#include <QSysInfo>
#include <QTableWidget>
#include <QTabWidget>
#include <QTabBar>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <functional>
#include <memory>
#include <utility>
#include <algorithm>
#include <cmath>

namespace ap {
namespace {
constexpr int StepRole=Qt::UserRole+1;
constexpr int BranchRole=Qt::UserRole+2;
constexpr auto ModuleMime="application/x-actionpanel-module";
constexpr auto WorkflowMime="application/x-actionpanel-step";
constexpr auto SubprogramMime="application/x-actionpanel-subprograms";
constexpr auto SubprogramCallMime="application/x-actionpanel-subprogram-call";
constexpr auto VariableMime="application/x-actionpanel-variable";
QJsonObject clipboardSubprogramBundle()
{
    const auto* mime=QApplication::clipboard()->mimeData();if(!mime)return {};
    const auto bytes=mime->hasFormat(SubprogramMime)?mime->data(SubprogramMime):mime->text().toUtf8();
    if(bytes.size()>8*1024*1024)return {};
    const auto json=QJsonDocument::fromJson(bytes);if(!json.isObject()||json.object().value("format")!="actionpanel-subprograms")return {};
    return json.object();
}
QPushButton* button(const QString& text,const char* name,QBoxLayout* layout){auto* result=new QPushButton(text);result->setObjectName(name);layout->addWidget(result);return result;}
QVector<Step> readItems(QTreeWidgetItem* root);
Step itemStep(QTreeWidgetItem* item)
{
    auto step=item->data(0,StepRole).value<Step>();
    step.enabled=item->checkState(0)==Qt::Checked;step.children.clear();step.otherwise.clear();
    for(int i=0;i<item->childCount();++i){auto* branch=item->child(i);
        if(branch->data(0,BranchRole).toString()=="children")step.children=readItems(branch);
        else if(branch->data(0,BranchRole).toString()=="otherwise")step.otherwise=readItems(branch);
    }
    return step;
}
QVector<QTreeWidgetItem*> selectedRoots(QTreeWidget* tree)
{
    QVector<QTreeWidgetItem*> result;
    std::function<void(QTreeWidgetItem*,bool)> visit=[&](QTreeWidgetItem* item,bool selectedParent){
        const bool selected=item->isSelected()&&!item->data(0,BranchRole).isValid();
        if(selected&&!selectedParent)result.append(item);
        for(int i=0;i<item->childCount();++i)visit(item->child(i),selectedParent||selected);
    };
    for(int i=0;i<tree->topLevelItemCount();++i)visit(tree->topLevelItem(i),false);return result;
}
QVector<Step> clipboardSteps()
{
    const auto* mime=QApplication::clipboard()->mimeData();if(!mime)return {};
    const auto bytes=mime->hasFormat(WorkflowMime)?mime->data(WorkflowMime):mime->text().toUtf8();
    if(bytes.size()>8*1024*1024)return {};
    const auto json=QJsonDocument::fromJson(bytes);if(!json.isArray())return {};
    QVector<Step> steps;QString error;if(!deserializeSteps(json.array(),steps,error))return {};return steps;
}
QVector<Step> readItems(QTreeWidgetItem* root)
{
    QVector<Step> steps;
    for(int i=0;i<root->childCount();++i){
        auto* item=root->child(i);if(item->data(0,BranchRole).isValid())continue;
        steps.append(itemStep(item));
    }return steps;
}
void appendItems(QTreeWidgetItem* root,const QVector<Step>& steps)
{
    for(const auto& step:steps){
        auto* item=new QTreeWidgetItem(root);item->setData(0,StepRole,QVariant::fromValue(step));
        item->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable|Qt::ItemIsUserCheckable|Qt::ItemIsDragEnabled);
        item->setIcon(0,step.type==StepType::CallSubprogram && isPublicTarget(step.value)
            ?ModuleToolbox::publicProgramIcon():ModuleToolbox::moduleIcon(step.type));
        item->setCheckState(0,step.enabled?Qt::Checked:Qt::Unchecked);
        const auto [output,detail]=describeStep(step);
        const auto delay=step.postDelayMs?QStringLiteral("  · 后续延迟 %1 ms").arg(step.postDelayMs):QString();
        item->setText(0,stepTypeLabel(step.type)+output);item->setText(1,detail.simplified().left(140)+delay);
        item->setToolTip(1,detail);if(!step.enabled){item->setForeground(0,QColor("#9299a3"));item->setForeground(1,QColor("#9299a3"));}
        if(isContainer(step.type)){
            auto* children=new QTreeWidgetItem(item);children->setData(0,BranchRole,"children");children->setText(0,isConditional(step.type)?QStringLiteral("如果成立"):QStringLiteral("执行步骤"));
            children->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable|Qt::ItemIsDropEnabled);appendItems(children,step.children);
            if(step.type==StepType::If){auto* otherwise=new QTreeWidgetItem(item);otherwise->setData(0,BranchRole,"otherwise");otherwise->setText(0,QStringLiteral("否则"));otherwise->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable|Qt::ItemIsDropEnabled);appendItems(otherwise,step.otherwise);}
        }
    }
}
constexpr int openAreaWidth=28;

QRect openProgramRect(const QRect& row)
{
    if(row.width()<openAreaWidth)return {};
    return QRect(row.right()-openAreaWidth+1,row.top(),openAreaWidth,row.height());
}

void drawOpenProgram(QPainter* painter,const QRect& row,bool enabled)
{
    const auto rect=openProgramRect(row);
    if(rect.isEmpty())return;
    painter->save();
    if(!enabled)painter->setOpacity(0.35);
    painter->setRenderHint(QPainter::Antialiasing);
    painter->translate(rect.center());
    painter->setPen(QPen(QColor("#4084d9"),1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    painter->drawPolyline(QPolygonF{{-1,-5},{-6,-5},{-6,6},{5,6},{5,1}});
    painter->drawPolyline(QPolygonF{{1,-6},{6,-6},{6,-1}});
    painter->drawLine(-2,2,6,-6);
    painter->restore();
}

class SubprogramDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    bool website=false;
    QSize sizeHint(const QStyleOptionViewItem& opt,const QModelIndex&)const override
    {
        return {120,qMax(website?28:32,opt.fontMetrics.height()+8)};
    }
    void paint(QPainter* painter,const QStyleOptionViewItem& opt,const QModelIndex& index)const override
    {
        auto label=opt;
        if(website && !(opt.state & (QStyle::State_MouseOver|QStyle::State_Selected|QStyle::State_HasFocus))){
            QStyledItemDelegate::paint(painter,label,index);
            return;
        }
        label.rect.adjust(0,0,-openAreaWidth,0);
        QStyledItemDelegate::paint(painter,label,index);
        painter->fillRect(openProgramRect(opt.rect),opt.state.testFlag(QStyle::State_Selected)?QColor("#deeeff"):QColor("#f5f9ff"));
        drawOpenProgram(painter,opt.rect,opt.state.testFlag(QStyle::State_Enabled));
    }
    bool helpEvent(QHelpEvent* event,QAbstractItemView* view,const QStyleOptionViewItem& option,
                   const QModelIndex& index)override
    {
        const auto rect=openProgramRect(option.rect);
        if(event->type()==QEvent::ToolTip && rect.contains(event->pos())){
            QToolTip::showText(event->globalPos(),(website?QStringLiteral("打开子程序网页 %1"):QStringLiteral("打开子程序 %1")).arg(index.data().toString()),
                               view->viewport(),rect);
            return true;
        }
        return QStyledItemDelegate::helpEvent(event,view,option,index);
    }
};

class SubprogramList:public QListWidget {
public:
    using QListWidget::QListWidget;
    QString actionId;
    std::function<void()> open;
protected:
    void mousePressEvent(QMouseEvent* event)override{
        pressed_=QPersistentModelIndex();
        const auto point=event->position().toPoint();
        if(event->button()==Qt::LeftButton && event->modifiers()==Qt::NoModifier && onOpen(point)){
            pressed_=indexAt(point);
            event->accept();
            return;
        }
        QListWidget::mousePressEvent(event);
    }
    void mouseMoveEvent(QMouseEvent* event)override{
        if(pressed_.isValid()){event->accept();return;}
        if(onOpen(event->position().toPoint()))viewport()->setCursor(Qt::PointingHandCursor);
        else viewport()->unsetCursor();
        QListWidget::mouseMoveEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent* event)override{
        if(event->button()!=Qt::LeftButton || !pressed_.isValid()){
            QListWidget::mouseReleaseEvent(event);
            return;
        }
        const auto original=pressed_;
        pressed_=QPersistentModelIndex();
        event->accept();
        const auto point=event->position().toPoint();
        if(event->modifiers()!=Qt::NoModifier || !onOpen(point) || indexAt(point)!=original)return;
        setCurrentIndex(original);
        if(open)open();
    }
    void mouseDoubleClickEvent(QMouseEvent* event)override{
        if(onOpen(event->position().toPoint())){event->accept();return;}
        QListWidget::mouseDoubleClickEvent(event);
    }
    QMimeData* mimeData(const QList<QListWidgetItem*>& items)const override{
        auto* mime=new QMimeData;if(items.size()!=1||actionId.isEmpty())return mime;
        mime->setData(SubprogramCallMime,QJsonDocument(QJsonObject{{"actionId",actionId},{"name",items[0]->data(Qt::UserRole).toString()}}).toJson(QJsonDocument::Compact));return mime;
    }
    void startDrag(Qt::DropActions)override{
        if(!isEnabled()||!currentItem())return;QDrag drag(this);drag.setMimeData(mimeData({currentItem()}));drag.exec(Qt::CopyAction);
    }
private:
    QPersistentModelIndex pressed_;
    bool onOpen(const QPoint& point)const{
        const auto index=indexAt(point);
        return isEnabled() && index.isValid() && openProgramRect(visualRect(index)).contains(point);
    }
};
constexpr int toolWidth=30;
constexpr int variableToolsColumn=3;

void drawRowTools(QPainter* painter,const QStyleOptionViewItem& option)
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->translate(option.rect.right()-toolWidth*3/2+1,option.rect.center().y());
    painter->setPen(QPen(QColor("#438fe2"),1.1,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    painter->setBrush(QColor("#b0daff"));
    painter->drawPolygon(QPolygonF{{-7,7},{-6,3},{4,-7},{7,-4},{-3,6}});
    painter->drawLine(2,-5,5,-2);
    painter->drawLine(-6,3,-3,6);
    painter->translate(toolWidth,0);
    painter->setPen(QPen(QColor("#ed493d"),1.95,Qt::SolidLine,Qt::RoundCap));
    painter->drawLine(-5,-5,5,5);
    painter->drawLine(-5,5,5,-5);
    painter->restore();
}

QIcon variableRoleIcon(const Variable& variable)
{
    const int flags=(variable.input?1:0)|(variable.output?2:0)|(variable.state?4:0);
    if(!flags)return {};
    static QHash<int,QIcon> cache;
    if(cache.contains(flags))return cache.value(flags);
    QPixmap image(40,40);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(2,2);
    if(variable.state){
        p.setPen(QPen(QColor("#ad7814"),1.4,Qt::SolidLine,Qt::RoundCap));
        p.setBrush(QColor("#fff7d2"));
        p.drawRoundedRect(QRectF(3,3,14,14),3,3);
        p.drawEllipse(QRectF(3,3,14,5));
        p.drawArc(QRectF(3,7,14,5),180*16,180*16);
    }
    const auto arrow=[&p](int y,bool input){
        p.save();
        p.translate(10,y);
        if(!input)p.scale(-1,1);
        p.setPen(QPen(QColor(input?"#198647":"#276acd"),1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.drawLine(-7,0,7,0);
        p.drawPolyline(QPolygonF{{3,-3},{7,0},{3,3}});
        p.restore();
    };
    if(variable.input)arrow(variable.output?5:10,true);
    if(variable.output)arrow(variable.input?15:10,false);
    p.end();
    cache.insert(flags,QIcon(image));
    return cache.value(flags);
}

class VariableToolsDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter* painter,const QStyleOptionViewItem& option,const QModelIndex& index)const override
    {
        QStyledItemDelegate::paint(painter,option,index);
        painter->save();
        if(!(index.flags()&Qt::ItemIsEnabled))painter->setOpacity(0.35);
        drawRowTools(painter,option);
        painter->restore();
    }
    bool helpEvent(QHelpEvent* event,QAbstractItemView* view,const QStyleOptionViewItem& option,
                   const QModelIndex& index)override
    {
        if(event->type()!=QEvent::ToolTip)
            return QStyledItemDelegate::helpEvent(event,view,option,index);
        if(!(index.flags()&Qt::ItemIsEnabled))return false;
        const bool erase=event->pos().x()>option.rect.right()-toolWidth;
        auto hit=option.rect;
        hit.setLeft(hit.right()-toolWidth+1);
        if(!erase)hit.translate(-toolWidth,0);
        const auto text=erase?QStringLiteral("删除变量 %1"):QStringLiteral("编辑变量 %1");
        QToolTip::showText(event->globalPos(),text.arg(index.siblingAtColumn(0).data().toString()),view->viewport(),hit);
        return true;
    }
};

class VariableTable:public QTableWidget {
public:
    using QTableWidget::QTableWidget;
    QString actionId,scope;
    std::function<bool(const QString&,const QString&,bool)> moveVariable;
    std::function<void(bool)> rowTool;
protected:
    void mousePressEvent(QMouseEvent* event)override{
        pressedIndex_=QPersistentModelIndex();
        const auto point=event->position().toPoint();
        if(event->button()==Qt::LeftButton && event->modifiers()==Qt::NoModifier && onTool(point)){
            pressedIndex_=indexAt(point);
            erase_=point.x()>visualRect(pressedIndex_).right()-toolWidth;
            event->accept();
            return;
        }
        QTableWidget::mousePressEvent(event);
    }
    void mouseMoveEvent(QMouseEvent* event)override{
        if(pressedIndex_.isValid()){event->accept();return;}
        if(onTool(event->position().toPoint()))viewport()->setCursor(Qt::PointingHandCursor);
        else viewport()->unsetCursor();
        QTableWidget::mouseMoveEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent* event)override{
        if(event->button()!=Qt::LeftButton || !pressedIndex_.isValid()){
            QTableWidget::mouseReleaseEvent(event);
            return;
        }
        const auto original=pressedIndex_;
        pressedIndex_=QPersistentModelIndex();
        event->accept();
        const auto point=event->position().toPoint();
        if(event->modifiers()!=Qt::NoModifier || !onTool(point) || indexAt(point)!=original ||
           erase_!=(point.x()>visualRect(original).right()-toolWidth))return;
        setCurrentCell(original.row(),0);
        if(rowTool)rowTool(erase_);
    }
    void mouseDoubleClickEvent(QMouseEvent* event)override{
        if(columnAt(event->position().toPoint().x())==variableToolsColumn){event->accept();return;}
        QTableWidget::mouseDoubleClickEvent(event);
    }
    QStringList mimeTypes()const override{return {VariableMime};}
    QMimeData* mimeData(const QList<QTableWidgetItem*>& items)const override{
        auto* mime=new QMimeData;if(!dragEnabled()||actionId.isEmpty()||items.isEmpty())return mime;
        const int row=items[0]->row();for(auto* cell:items)if(cell->row()!=row)return mime;
        const auto* nameItem=item(row,0);if(!nameItem)return mime;
        const auto name=nameItem->data(Qt::UserRole).toString();if(name.isEmpty())return mime;
        mime->setData(VariableMime,QJsonDocument(QJsonObject{{"actionId",actionId},{"scope",scope},{"name",name}}).toJson(QJsonDocument::Compact));return mime;
    }
    void startDrag(Qt::DropActions)override{
        if(!dragEnabled()||selectedItems().isEmpty())return;
        auto* mime=mimeData(selectedItems());if(!mime->hasFormat(VariableMime)){delete mime;return;}
        QDrag drag(this);drag.setMimeData(mime);drag.exec(Qt::CopyAction|Qt::MoveAction,Qt::CopyAction);
    }
    void dragEnterEvent(QDragEnterEvent* event)override{
        if(acceptsMove(event->mimeData())){event->setDropAction(Qt::MoveAction);event->accept();}else event->ignore();
    }
    void dragMoveEvent(QDragMoveEvent* event)override{
        if(acceptsMove(event->mimeData())){event->setDropAction(Qt::MoveAction);event->accept();}else event->ignore();
    }
    void dropEvent(QDropEvent* event)override{
        QString name;if(!acceptsMove(event->mimeData(),&name)||!moveVariable){event->ignore();return;}
        const auto* target=itemAt(event->position().toPoint());
        const auto targetName=target?item(target->row(),0)->data(Qt::UserRole).toString():QString();
        const bool before=target&&event->position().y()<visualItemRect(target).center().y();
        if(moveVariable(name,targetName,before)){event->setDropAction(Qt::MoveAction);event->accept();}else event->ignore();
    }
private:
    QPersistentModelIndex pressedIndex_;
    bool erase_=false;
    bool onTool(const QPoint& point)const{
        const auto index=indexAt(point);
        return index.column()==variableToolsColumn && index.flags().testFlag(Qt::ItemIsEnabled);
    }
    bool acceptsMove(const QMimeData* mime,QString* name=nullptr)const{
        if(!dragEnabled()||!mime->hasFormat(VariableMime))return false;
        const auto bytes=mime->data(VariableMime);if(bytes.size()>4096)return false;
        const auto value=QJsonDocument::fromJson(bytes).object();
        if(!value.value("actionId").isString()||!value.value("scope").isString()||!value.value("name").isString()||
            value.value("actionId").toString()!=actionId||value.value("scope").toString()!=scope)return false;
        const auto selected=value.value("name").toString();if(selected.isEmpty())return false;
        for(int row=0;row<rowCount();++row)if(item(row,0)&&item(row,0)->data(Qt::UserRole).toString()==selected){if(name)*name=selected;return true;}
        return false;
    }
};
class WorkflowSaveButton final : public QPushButton {
public:
    using QPushButton::QPushButton;
    bool keepOpen() const {
        return mouseModifiers_.value_or(QApplication::keyboardModifiers()).testFlag(Qt::ControlModifier);
    }
protected:
    void mouseReleaseEvent(QMouseEvent* event) override {
        mouseModifiers_=event->modifiers();
        QPushButton::mouseReleaseEvent(event);
        mouseModifiers_.reset();
    }
private:
    std::optional<Qt::KeyboardModifiers> mouseModifiers_;
};

class VariableCopyButton:public QPushButton {
public:
    using QPushButton::QPushButton;
    std::function<bool(const QMimeData*,bool)> receive;
protected:
    void dragEnterEvent(QDragEnterEvent* event)override{
        if(isEnabled()&&receive&&receive(event->mimeData(),false)){event->setDropAction(Qt::CopyAction);event->accept();}else event->ignore();
    }
    void dragMoveEvent(QDragMoveEvent* event)override{
        if(isEnabled()&&receive&&receive(event->mimeData(),false)){event->setDropAction(Qt::CopyAction);event->accept();}else event->ignore();
    }
    void dropEvent(QDropEvent* event)override{
        if(isEnabled()&&receive&&receive(event->mimeData(),true)){event->setDropAction(Qt::CopyAction);event->accept();}else event->ignore();
    }
};
enum class StepTool { None, Open, Edit, Delete };
constexpr int toolColumn=2;

QRect stepOpenRect(const QRect& cell)
{
    return openProgramRect(cell.adjusted(0,0,-2*toolWidth,0));
}

StepTool stepToolAt(const QModelIndex& index,const QRect& rect,const QPoint& point)
{
    if(!rect.contains(point))return StepTool::None;
    if(point.x()>rect.right()-toolWidth)return StepTool::Delete;
    if(point.x()>rect.right()-2*toolWidth)return StepTool::Edit;
    if(stepOpenRect(rect).contains(point) &&
       !referencedSubprogram(index.siblingAtColumn(0).data(StepRole).value<Step>()).isEmpty())return StepTool::Open;
    return StepTool::None;
}

class StepDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void initStyleOption(QStyleOptionViewItem* opt,const QModelIndex& index)const override
    {
        QStyledItemDelegate::initStyleOption(opt,index);
        const auto first=index.siblingAtColumn(0);
        // Keep breakpoint, pause and match colors visible even in the selected row.
        const auto marked=first.data(Qt::BackgroundRole).value<QBrush>();
        const bool selected=opt->state.testFlag(QStyle::State_Selected);
        if(selected)opt->state&=~QStyle::State_Selected;
        if(marked.style()!=Qt::NoBrush)opt->backgroundBrush=marked;
        else if(selected)opt->backgroundBrush=QColor("#deeeff");
        else if(!first.data(BranchRole).isValid() &&
                first.data(StepRole).value<Step>().type==StepType::Comment){
            opt->backgroundBrush=QColor("#faf5e9");
        }
    }
    void paint(QPainter* painter,const QStyleOptionViewItem& option,const QModelIndex& index)const override
    {
        QStyledItemDelegate::paint(painter,option,index);
        if(index.column()!=toolColumn || index.siblingAtColumn(0).data(BranchRole).isValid())return;
        painter->save();
        if(!(option.state&QStyle::State_Enabled))painter->setOpacity(0.35);
        painter->setRenderHint(QPainter::Antialiasing);
        if(!referencedSubprogram(index.siblingAtColumn(0).data(StepRole).value<Step>()).isEmpty())
            drawOpenProgram(painter,stepOpenRect(option.rect),true);
        drawRowTools(painter,option);
        painter->restore();
    }
    bool helpEvent(QHelpEvent* event,QAbstractItemView* view,const QStyleOptionViewItem& option,
                   const QModelIndex& index)override
    {
        if(event->type()!=QEvent::ToolTip || index.column()!=toolColumn ||
           index.siblingAtColumn(0).data(BranchRole).isValid())
            return QStyledItemDelegate::helpEvent(event,view,option,index);
        const auto tool=stepToolAt(index,option.rect,event->pos());
        if(tool==StepTool::None)return false;
        auto hit=option.rect;
        hit.setLeft(hit.right()-toolWidth+1);
        if(tool==StepTool::Edit)hit.translate(-toolWidth,0);
        else if(tool==StepTool::Open)hit=stepOpenRect(option.rect);
        const auto label=tool==StepTool::Open?QStringLiteral("打开子程序 (F2)"):
                         tool==StepTool::Edit?QStringLiteral("编辑此步骤 (E)"):QStringLiteral("删除此步骤 (Delete)");
        QToolTip::showText(event->globalPos(),label,view->viewport(),hit);
        return true;
    }
};

class StepTree:public QTreeWidget {
public:
    using QTreeWidget::QTreeWidget;
    std::function<void(QVector<Step>,QTreeWidgetItem*,bool)> insert;
    std::function<void(QTreeWidgetItem*)> altClick;
    std::function<void(QTreeWidgetItem*,int,bool)> adjustDelay;
    std::function<bool(const QString&,const QString&)> acceptsSubprogram;
    std::function<bool(const QString&,const QString&,const QString&,bool,Step&)> createVariableStep;
    std::function<void()> openRow,editRow,deleteRow;
protected:
    void drawRow(QPainter* painter,const QStyleOptionViewItem& option,const QModelIndex& index)const override{
        auto rowOption=option;
        rowOption.palette.setColor(QPalette::Highlight,QColor("#deeeff"));
        QTreeWidget::drawRow(painter,rowOption,index);
        const auto rect=option.rect;
        painter->fillRect(rect.left(),rect.bottom(),rect.width(),1,QColor("#d4d5d7"));
        if(selectionModel()->isSelected(index) && !index.data(BranchRole).isValid())
            painter->fillRect(rect.left(),rect.top(),4,rect.height()-1,QColor("#2d84e6"));
    }
    void mouseMoveEvent(QMouseEvent* event)override{
        if(pressedTool_!=StepTool::None){event->accept();return;}
        const auto tool=toolAt(event->position().toPoint());
        if(tool==StepTool::None)viewport()->unsetCursor();
        else viewport()->setCursor(Qt::PointingHandCursor);
        QTreeWidget::mouseMoveEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent* event)override{
        if(pressedTool_==StepTool::None || event->button()!=Qt::LeftButton){
            QTreeWidget::mouseReleaseEvent(event);
            return;
        }
        const auto tool=pressedTool_;
        const auto index=pressedIndex_;
        pressedTool_=StepTool::None;
        pressedIndex_=QPersistentModelIndex();
        event->accept();
        const auto point=event->position().toPoint();
        if(event->modifiers()!=Qt::NoModifier || !index.isValid() || index!=indexAt(point) || tool!=toolAt(point))return;
        auto* item=itemFromIndex(index);
        setCurrentItem(item,0,QItemSelectionModel::ClearAndSelect|QItemSelectionModel::Rows);
        if(tool==StepTool::Open && openRow)openRow();
        else if(tool==StepTool::Edit && editRow)editRow();
        else if(tool==StepTool::Delete && deleteRow)deleteRow();
    }
    void mouseDoubleClickEvent(QMouseEvent* event)override{
        if(event->button()==Qt::LeftButton && columnAt(event->position().toPoint().x())==toolColumn){
            event->accept();
            return;
        }
        QTreeWidget::mouseDoubleClickEvent(event);
    }
    void wheelEvent(QWheelEvent* event)override{
        const auto modifiers=event->modifiers();
        if(isEnabled()&&(modifiers==Qt::ControlModifier||modifiers==(Qt::ControlModifier|Qt::ShiftModifier))&&event->angleDelta().y()!=0){
            auto* item=itemAt(event->position().toPoint());
            if(item&&!item->data(0,BranchRole).isValid()&&adjustDelay){
                const QPersistentModelIndex target=indexFromItem(item);const bool coarse=modifiers.testFlag(Qt::ShiftModifier);
                if(target!=wheelTarget_||coarse!=wheelCoarse_){wheelRemainder_=0;wheelTarget_=target;wheelCoarse_=coarse;}
                wheelRemainder_+=event->angleDelta().y();const int ticks=wheelRemainder_/120;wheelRemainder_%=120;
                if(ticks)adjustDelay(item,ticks,coarse);event->accept();return;
            }
        }
        wheelRemainder_=0;wheelTarget_=QPersistentModelIndex();QTreeWidget::wheelEvent(event);
    }
    void mousePressEvent(QMouseEvent* event)override{
        pressedTool_=StepTool::None;
        pressedIndex_=QPersistentModelIndex();
        if(event->button()==Qt::LeftButton && event->modifiers()==Qt::NoModifier){
            const auto point=event->position().toPoint();
            pressedTool_=toolAt(point);
            if(pressedTool_!=StepTool::None){
                pressedIndex_=indexAt(point);
                event->accept();
                return;
            }
        }
        if(isEnabled()&&event->button()==Qt::LeftButton&&event->modifiers().testFlag(Qt::AltModifier)){
            auto* item=itemAt(event->position().toPoint());if(item&&!item->data(0,BranchRole).isValid()&&altClick){altClick(item);event->accept();return;}
        }QTreeWidget::mousePressEvent(event);
    }
    void startDrag(Qt::DropActions)override{
        dragging_=selectedRoots(this);if(dragging_.isEmpty())return;
        QVector<Step> steps;for(auto* item:dragging_)steps.append(itemStep(item));
        auto* drag=new QDrag(this);auto* mime=new QMimeData;mime->setData(WorkflowMime,QJsonDocument(serializeSteps(steps)).toJson(QJsonDocument::Compact));drag->setMimeData(mime);
        drag->exec(Qt::MoveAction|Qt::CopyAction,Qt::MoveAction);dragging_.clear();
    }
    void dragEnterEvent(QDragEnterEvent* event)override{
        Step call;if(isEnabled()&&(event->mimeData()->hasFormat(ModuleMime)||event->mimeData()->hasFormat(WorkflowMime)||subprogramCall(event->mimeData(),call)||variableStep(event->mimeData(),event->modifiers(),call))){if(event->source()!=this)event->setDropAction(Qt::CopyAction);event->accept();}
    }
    void dragMoveEvent(QDragMoveEvent* event)override{
        if(!isEnabled()){event->ignore();return;}
        Step variable;if(event->mimeData()->hasFormat(VariableMime)&&!variableStep(event->mimeData(),event->modifiers(),variable)){event->ignore();return;}
        auto* target=itemAt(event->position().toPoint());if(event->source()==this){for(auto* p=target;p;p=p->parent())if(dragging_.contains(p)){event->ignore();return;}}
        if(event->source()!=this)event->setDropAction(Qt::CopyAction);event->accept();
    }
    void dropEvent(QDropEvent* event)override{
        if(!isEnabled()){event->ignore();return;}auto* target=itemAt(event->position().toPoint());
        if(event->source()==this){for(auto* p=target;p;p=p->parent())if(dragging_.contains(p)){event->ignore();return;}}
        QVector<Step> steps;
        if(event->mimeData()->hasFormat(VariableMime)){
            Step step;if(!variableStep(event->mimeData(),event->modifiers(),step))return;steps.append(step);
        }else if(event->mimeData()->hasFormat(SubprogramCallMime)){
            Step call;if(!subprogramCall(event->mimeData(),call))return;steps.append(call);
        }else if(event->mimeData()->hasFormat(ModuleMime)){
            Step step;
            bool found=false;for(auto type:stepTypes())if(stepTypeKey(type).toUtf8()==event->mimeData()->data(ModuleMime)){step.type=type;found=true;break;}if(!found)return;
            if(step.type==StepType::Repeat)step.value="3";if(isConditional(step.type))step.value="true";if(step.type==StepType::RunScript)step.arguments="powershell";
            if(step.type==StepType::PasteText)step.parameters.insert("textMode","type");
            steps.append(step);
        }else{
            QString error;if(!deserializeSteps(QJsonDocument::fromJson(event->mimeData()->data(WorkflowMime)).array(),steps,error)||steps.isEmpty())return;
        }
        const bool before=target&&!target->data(0,BranchRole).isValid()&&event->position().y()<visualItemRect(target).center().y();
        if(event->source()==this && event->proposedAction()==Qt::MoveAction){for(auto* item:dragging_)delete item;dragging_.clear();}
        if(insert)insert(steps,target,before);if(event->source()!=this)event->setDropAction(Qt::CopyAction);event->accept();
    }
private:
    bool variableStep(const QMimeData* mime,Qt::KeyboardModifiers modifiers,Step& step)const{
        if(!mime->hasFormat(VariableMime)||!createVariableStep)return false;
        const auto bytes=mime->data(VariableMime);if(bytes.size()>4096)return false;
        const auto value=QJsonDocument::fromJson(bytes).object();
        if(!value.value("actionId").isString()||!value.value("scope").isString()||!value.value("name").isString())return false;
        return createVariableStep(value.value("actionId").toString(),value.value("scope").toString(),value.value("name").toString(),modifiers.testFlag(Qt::ControlModifier),step);
    }
    bool subprogramCall(const QMimeData* mime,Step& step)const{
        if(!mime->hasFormat(SubprogramCallMime))return false;const auto bytes=mime->data(SubprogramCallMime);if(bytes.size()>4096)return false;
        const auto value=QJsonDocument::fromJson(bytes).object();const auto actionId=value.value("actionId").toString(),name=value.value("name").toString();
        if(actionId.isEmpty()||name.isEmpty()||!acceptsSubprogram||!acceptsSubprogram(actionId,name))return false;
        step.type=StepType::CallSubprogram;step.value=name;return true;
    }
    StepTool pressedTool_=StepTool::None;
    QPersistentModelIndex pressedIndex_;
    StepTool toolAt(const QPoint& point)const{
        const auto index=indexAt(point);
        if(!isEnabled() || index.column()!=toolColumn || index.siblingAtColumn(0).data(BranchRole).isValid())
            return StepTool::None;
        return stepToolAt(index,visualRect(index),point);
    }
    QVector<QTreeWidgetItem*> dragging_;
    QPersistentModelIndex wheelTarget_;
    int wheelRemainder_=0;
    bool wheelCoarse_=false;
};
QString moduleWidgetValue(QWidget* widget)
{
    if (auto* combo = qobject_cast<QComboBox*>(widget)) return combo->currentData().toString();
    if (auto* check = qobject_cast<QCheckBox*>(widget)) return check->isChecked() ? "true" : "false";
    if (auto* text = qobject_cast<QPlainTextEdit*>(widget)) return text->toPlainText();
    return qobject_cast<QLineEdit*>(widget)->text();
}

QVector<Variable>* variablesInScope(Action& action,const QString& scope)
{
    if(scope.isEmpty())return &action.variables;
    for(auto& sub:action.subprograms)if(sub.name==scope)return &sub.variables;
    return nullptr;
}

bool editVariableDialog(QWidget* parent,Action& target,const QString& scope,int row,const Variable* prototype=nullptr)
{
    const auto* vars=variablesInScope(target,scope);
    const bool create=row<0;
    if(!vars || row>=vars->size() || (create && vars->size()>=500))return false;
    const auto existing=create?(prototype?*prototype:Variable{}):(*vars)[row];QDialog dialog(parent);dialog.setWindowTitle(create?QStringLiteral("创建变量"):QStringLiteral("编辑变量"));dialog.resize(460,350);auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;
    auto* name=new QLineEdit(existing.name);name->setObjectName("variableName");form->addRow(QStringLiteral("变量名"),name);auto* type=new QComboBox;type->setObjectName("variableType");for(auto t:variableTypes())type->addItem(variableTypeLabel(t),static_cast<int>(t));type->setCurrentIndex(type->findData(static_cast<int>(existing.type)));form->addRow(QStringLiteral("类型"),type);
    if(!create){auto* hint=new QLabel(QStringLiteral("改名会同步更新当前范围内的引用及子程序参数映射。"));hint->setWordWrap(true);layout->addWidget(hint);}
    auto* initial=new QPlainTextEdit(existing.initial);initial->setObjectName("variableInitial");initial->setPlaceholderText(QStringLiteral("支持 $= 表达式、$$ 插值，可引用排在前面的变量"));form->addRow(QStringLiteral("默认值"),initial);auto* description=new QLineEdit(existing.description);description->setObjectName("variableDescription");form->addRow(QStringLiteral("说明"),description);layout->addLayout(form);
    auto* input=new QCheckBox(QStringLiteral("子程序输入参数"));input->setObjectName("variableInput");input->setChecked(existing.input);auto* output=new QCheckBox(QStringLiteral("子程序输出参数"));output->setObjectName("variableOutput");output->setChecked(existing.output);
    if(!scope.isEmpty()){layout->addWidget(input);layout->addWidget(output);}else{input->setParent(&dialog);output->setParent(&dialog);input->hide();output->hide();}
    auto* state=new QCheckBox(QStringLiteral("作为状态使用"),&dialog);state->setObjectName("variableState");state->setChecked(existing.state);state->setToolTip(QStringLiteral("模块输出时更新状态，正常结束时再保存；下次运行恢复，改名后使用新的状态键。"));
    if(scope.isEmpty())layout->addWidget(state);else state->hide();
    auto* error=new QLabel;error->setWordWrap(true);layout->addWidget(error);auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{
        const auto value=name->text().trimmed();if(!validVariableName(value)){error->setText(QStringLiteral("变量名需以字母、中文或下划线开始，只含字母、数字或下划线。"));return;}
        for(int i=0;i<vars->size();++i)if((create||i!=row)&&(*vars)[i].name==value){error->setText(QStringLiteral("变量名已存在。"));return;}
        Variable next{value,static_cast<VariableType>(type->currentData().toInt()),initial->toPlainText(),description->text()};
        next.input=input->isChecked();next.output=output->isChecked();next.state=state->isChecked();auto proposed=target;QString message;
        if(next.state&&(next.type==VariableType::Object||value=="quicker_in_param")){error->setText(QStringLiteral("此变量不能作为状态使用。"));return;}
        if(!create&&value!=existing.name&&!renameWorkflowVariable(proposed,scope,existing.name,value,message)){error->setText(message);return;}
        auto* proposedVariables=variablesInScope(proposed,scope);
        if(!proposedVariables)return;
        if(!create&&value!=existing.name&&(next.initial.startsWith("$=")||next.initial.startsWith("$$")))next.initial=renamedVariableReference(next.initial,existing.name,value);
        if(create)proposedVariables->append(next);else (*proposedVariables)[row]=next;
        ExecutionContext check;if(!check.initialize(*proposedVariables,message)){error->setText(message);return;}
        target=std::move(proposed);dialog.accept();
    });
    return dialog.exec()==QDialog::Accepted;
}

void paintOperation(QPainter& painter,const QRect& area,const QString& label,const QString& code)
{
    const auto metrics=painter.fontMetrics();
    painter.setPen(QColor("#222629"));
    painter.drawText(area,Qt::AlignVCenter|Qt::AlignLeft,metrics.elidedText(label,Qt::ElideRight,area.width()));
    const int used=metrics.horizontalAdvance(label)+10;
    if(used>=area.width())return;
    painter.setPen(QColor("#92979e"));
    painter.drawText(area.adjusted(used,0,0,0),Qt::AlignVCenter|Qt::AlignLeft,
                     metrics.elidedText(code,Qt::ElideRight,area.width()-used));
}

class OperationRow final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter* painter,const QStyleOptionViewItem& option,const QModelIndex& index) const override
    {
        painter->save();
        painter->setFont(option.font);
        if(option.state & (QStyle::State_Selected|QStyle::State_MouseOver))
            painter->fillRect(option.rect.adjusted(2,1,-2,-1),QColor("#f2f4f7"));
        const auto icon=index.data(Qt::DecorationRole).value<QIcon>();
        if(!icon.isNull())icon.paint(painter,QRect(option.rect.left()+8,option.rect.center().y()-8,16,16));
        paintOperation(*painter,option.rect.adjusted(icon.isNull()?10:30,0,-8,0),index.data().toString(),
                       index.data(Qt::UserRole+1).toString());
        painter->restore();
    }
    QSize sizeHint(const QStyleOptionViewItem& option,const QModelIndex&) const override
    {
        return {100,std::max(28,option.fontMetrics.height()+8)};
    }
};

QIcon moduleHelpIcon(QFont type,bool information=false)
{
    QPixmap badge(36,36);
    badge.setDevicePixelRatio(2);
    badge.fill(Qt::transparent);
    QPainter painter(&badge);
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor gray("#9c9c9c");
    painter.setPen(information?QPen(gray,1.25):QPen(Qt::NoPen));
    painter.setBrush(information?QBrush(Qt::NoBrush):QBrush(QColor("#487aff")));
    painter.drawEllipse(QRectF(1,1,16,16));
    type.setBold(true);
    type.setPixelSize(13);
    painter.setFont(type);
    painter.setPen(information?gray:QColor(Qt::white));
    painter.drawText(QRect(1,0,16,17),Qt::AlignCenter,information?"i":"?");
    painter.end();
    return QIcon(badge);
}

enum class ProgramTool { Create, Online, Import, Clean, Edit, Remove, Usage, Highlight, Copy };
QIcon programToolIcon(ProgramTool kind)
{
    QPixmap image(48,48);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(2.,2.);
    const bool red=kind==ProgramTool::Remove || kind==ProgramTool::Clean || kind==ProgramTool::Highlight;
    p.setPen(QPen(QColor(red?"#ee3f39":"#4b8af5"),1.5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    switch(kind){
    case ProgramTool::Create:
        p.drawLine(4,12,20,12);p.drawLine(12,4,12,20);break;
    case ProgramTool::Online:{
        QPainterPath path;
        path.moveTo(6,20);path.cubicTo(0,20,0,11,5,11);path.cubicTo(5,2,17,2,18,10);
        path.cubicTo(24,10,24,20,18,20);path.closeSubpath();
        p.drawPath(path);
        p.drawLine(12,9,12,17);p.drawPolyline(QPolygonF{{9,14},{12,17},{15,14}});
        break;
    }
    case ProgramTool::Import:
        p.drawPolyline(QPolygonF{{3,19},{3,5},{9,5},{11,8},{19,8},{19,11}});
        p.drawPolygon(QPolygonF{{3,19},{7,11},{22,11},{18,19}});break;
    case ProgramTool::Clean:
        p.drawLine(3,5,21,5);p.drawPolyline(QPolygonF{{8,5},{9,2},{15,2},{16,5}});
        p.drawPolyline(QPolygonF{{5,5},{7,21},{17,21},{19,5}});break;
    case ProgramTool::Edit:case ProgramTool::Highlight:
        if(kind==ProgramTool::Edit)p.drawPolyline(QPolygonF{{19,13},{19,21},{3,21},{3,5},{12,5}});
        p.drawPolygon(QPolygonF{{7,17},{8,13},{18,3},{21,6},{11,16}});
        p.drawLine(16,5,19,8);break;
    case ProgramTool::Remove:
        p.drawLine(5,5,19,19);p.drawLine(19,5,5,19);break;
    case ProgramTool::Usage:
        p.drawPolyline(QPolygonF{{9,20},{3,20},{3,2},{12,2},{17,7},{17,9}});
        p.drawPolyline(QPolygonF{{12,2},{12,7},{17,7}});
        p.drawEllipse(QPointF(14,15),4,4);p.drawLine(17,18,21,22);break;
    case ProgramTool::Copy:
        p.drawPolyline(QPolygonF{{8,17},{3,17},{3,3},{13,3},{13,7}});
        p.drawRect(QRectF(8,7,11,14));break;
    }
    p.end();
    return QIcon(image);
}

class OperationCombo final : public QComboBox {
public:
    explicit OperationCombo(bool output=false,QLineEdit* editor=nullptr)
        : output_(output || editor), editor_(editor)
    {
        if(editor_){
            setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
            setFixedSize(25,26);
            setStyleSheet("QComboBox { background:white; border:0; padding:0; } QComboBox:hover { background:#eef6ff; }");
            editor_->installEventFilter(this);
        }
        popup_=new QFrame(this,Qt::Popup);
        popup_->setObjectName(output_ ? "outputPopup" : "operationPopup");
        popup_->setStyleSheet(QStringLiteral(R"(
            QFrame#operationPopup, QFrame#outputPopup, QFrame#inputVariablePopup { background:white; border:1px solid #3976ff; border-radius:4px; }
            QFrame#operationChoices { background:white; border:1px solid #dedede; border-radius:4px; }
            QListWidget { background:white; border:none; padding:2px; }
            QPushButton#operationInput { text-align:left; color:#92979e; background:white; border:none; }
            QPushButton#operationCreate, QPushButton#outputCreate, QPushButton#inputVariableCreate { background:white; color:#222629; }
            QPushButton#operationInput:hover, QPushButton#operationCreate:hover, QPushButton#outputCreate:hover, QPushButton#inputVariableCreate:hover { background:#f2f4f7; }
            QLabel#operationInvalid { color:#b42318; }
            QPushButton#operationHelp, QPushButton#outputHelp, QPushButton#inputVariableHelp { color:#356bfa; background:white; border:none; }
            QLineEdit#operationFilter:focus, QLineEdit#outputFilter:focus, QLineEdit#inputVariableFilter:focus { border:1px solid #356bfa; }
        )"));
        auto* layout=new QGridLayout(popup_);
        layout->setContentsMargins(10,10,10,10);
        layout->setSpacing(5);
        auto* left=new QFrame;
        left->setObjectName("operationChoices");
        auto* stack=new QVBoxLayout(left);
        stack->setContentsMargins(2,2,2,2);
        stack->setSpacing(0);
        input_=new QPushButton(QStringLiteral("↦  --输入内容(值或表达式)--"));
        input_->setObjectName(output_ ? "outputInput" : "operationInput");
        input_->setAutoDefault(false);
        input_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        stack->addWidget(input_);
        value_=new QLineEdit;
        value_->setObjectName(output_ ? "outputValue" : "operationValue");
        value_->setPlaceholderText(QStringLiteral("操作代码、{变量}、$= 表达式或 $$ 插值"));
        value_->setAccessibleName(QStringLiteral("输入内容(值或表达式)"));
        stack->addWidget(value_);
        invalid_=new QLabel(QStringLiteral("请填写列表中的代码、变量或表达式。"));
        invalid_->setObjectName(output_ ? "outputInvalid" : "operationInvalid");
        invalid_->setWordWrap(true);
        stack->addWidget(invalid_);
        list_=new QListWidget;
        list_->setObjectName(output_ ? "outputList" : "operationList");
        list_->setAccessibleName(output_ ? QStringLiteral("输出到变量") : QStringLiteral("操作类型"));
        list_->setItemDelegate(new OperationRow(list_));
        list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        list_->setMouseTracking(true);
        stack->addWidget(list_,1);
        layout->addWidget(left,0,0);
        auto* side=new QVBoxLayout;
        create_=new QPushButton(QStringLiteral("创建变量(C)"));
        create_->setObjectName(output_ ? "outputCreate" : "operationCreate");
        create_->setAutoDefault(false);
        create_->setShortcut(QKeySequence("Alt+C"));
        QPixmap plus(32,32);
        plus.setDevicePixelRatio(2);
        plus.fill(Qt::transparent);
        {
            QPainter painter(&plus);
            painter.setPen(QPen(QColor("#00a000"),1.5));
            painter.drawLine(2,8,14,8);
            painter.drawLine(8,2,8,14);
        }
        create_->setIcon(QIcon(plus));
        side->addWidget(create_);
        vars_=new QListWidget;
        vars_->setObjectName(output_ ? "outputVariables" : "operationVariables");
        vars_->setAccessibleName(QStringLiteral("当前范围变量"));
        vars_->setItemDelegate(new OperationRow(vars_));
        vars_->setMouseTracking(true);
        vars_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        side->addWidget(vars_,1);
        if(output_){
            vars_->hide();
            side->addStretch();
        }
        layout->addLayout(side,0,1);
        layout->setColumnStretch(0,10);
        layout->setColumnStretch(1,3);
        layout->setRowStretch(0,1);
        filter_=new QLineEdit;
        filter_->setObjectName(output_ ? "outputFilter" : "operationFilter");
        filter_->setPlaceholderText(QStringLiteral("筛选变量(Ctrl+F)"));
        filter_->setAccessibleName(output_ ? QStringLiteral("筛选输出变量") : QStringLiteral("筛选操作和变量"));
        filter_->setClearButtonEnabled(true);
        QPixmap lens(36,36);
        lens.setDevicePixelRatio(2);
        lens.fill(Qt::transparent);
        {
            QPainter painter(&lens);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(QPen(QColor("#386fff"),1.5,Qt::SolidLine,Qt::RoundCap));
            painter.drawEllipse(QRectF(2,2,10.5,10.5));
            painter.drawLine(QPointF(11,11),QPointF(15.5,15.5));
        }
        auto* find=filter_->addAction(QIcon(lens),QLineEdit::TrailingPosition);
        find->setObjectName(output_ ? "outputFind" : "operationFind");
        find->setToolTip(filter_->accessibleName()+" (Ctrl+F)");
        connect(find,&QAction::triggered,this,[this]{filter_->setFocus();filter_->selectAll();});
        layout->addWidget(filter_,1,0);
        auto* help=new QPushButton(QStringLiteral("帮助"));
        help->setMinimumWidth(84);
        help->setIcon(moduleHelpIcon(font()));
        help->setObjectName(output_ ? "outputHelp" : "operationHelp");
        help->setAutoDefault(false);
        layout->addWidget(help,1,1);
        if(editor_){
            popup_->setObjectName("inputVariablePopup");
            list_->setObjectName("inputVariableList");
            list_->setAccessibleName(QStringLiteral("输入变量"));
            filter_->setObjectName("inputVariableFilter");
            filter_->setAccessibleName(QStringLiteral("筛选输入变量"));
            find->setObjectName("inputVariableFind");
            find->setToolTip(QStringLiteral("筛选输入变量 (Ctrl+F)"));
            create_->setObjectName("inputVariableCreate");
            help->setObjectName("inputVariableHelp");
        }
        connect(input_,&QPushButton::clicked,this,[this]{
            input_->hide();
            value_->setText(currentData().toString());
            value_->show();
            value_->setFocus();
            value_->selectAll();
        });
        connect(value_,&QLineEdit::textChanged,invalid_,&QLabel::hide);
        connect(create_,&QPushButton::clicked,this,[this]{
            hidePopup();
            if(!createVariable)return;
            const auto name=createVariable();
            if(name.isEmpty())return;
            if(editor_)bindInput(name);
            else if(output_)setCurrentIndex(findData(name));
            else setOperation("{"+name+"}");
        });
        connect(vars_,&QListWidget::itemClicked,this,[this](QListWidgetItem* item){chooseVariable(item);});
        connect(help,&QPushButton::clicked,this,[this]{
            hidePopup();
            QDesktopServices::openUrl(QUrl(output_ ? "https://getquicker.net/KC/Help/Doc/variables" :
                                                   "https://getquicker.net/KC/Help/Doc/quickeroperations"));
        });
        connect(list_,&QListWidget::itemClicked,this,[this](QListWidgetItem* item){choose(item);});
        connect(filter_,&QLineEdit::textChanged,this,[this]{populate(false);});
        for(auto* widget:QList<QWidget*>{list_,filter_,help,input_,value_,create_,vars_})
            widget->installEventFilter(this);
    }

    std::function<QString()> createVariable;

    void setVariables(const QStringList& names,bool canCreate)
    {
        names_=names;
        create_->setEnabled(canCreate);
        if(!canCreate)create_->setToolTip(QStringLiteral("最多可创建 500 个变量。"));
    }

    void setOutputVariables(const QVector<Variable>& variables)
    {
        setVariables({},variables.size()<500);
        for(const auto& v:variables){
            int index=findData(v.name);
            if(index<0){
                index=count();
                addItem(v.name,v.name);
            }
            setItemData(index,variableTypeLabel(v.type),Qt::UserRole+1);
            setItemData(index,v.description,Qt::UserRole+2);
        }
    }

    void setInputVariables(const QVector<Variable>& variables,bool includeParameter)
    {
        clear();
        setOutputVariables(variables);
        if(includeParameter){
            addItem("quicker_in_param","quicker_in_param");
            setItemData(count()-1,variableTypeLabel(VariableType::Text),Qt::UserRole+1);
            setItemData(count()-1,QStringLiteral("动作输入参数"),Qt::UserRole+2);
        }
        setCurrentIndex(-1);
    }

    void setOperation(const QString& value)
    {
        const auto key=applicationOperationKey(value);
        int index=findData(key);
        if(index<0){
            // Keep only the current custom value outside the fixed choices.
            if(custom_>=0)removeItem(custom_);
            custom_=count();
            addItem(key,key);
            index=custom_;
        }
        setCurrentIndex(index);
    }

    void showPopup() override
    {
        if(popup_->isVisible())return;
        const QSignalBlocker blocker(filter_);
        if(editor_){
            const auto text=editor_->text();
            start_=editor_->hasSelectedText() ? editor_->selectionStart() : editor_->cursorPosition();
            length_=int(editor_->selectedText().size());
            const auto token=editor_->hasSelectedText() ? editor_->selectedText() : text;
            setCurrentIndex(findData(token.startsWith('{') && token.endsWith('}') ? token.mid(1,token.size()-2) : token));
        }
        input_->setVisible(!output_);
        value_->hide();
        invalid_->hide();
        filter_->clear();
        populate(true);
        const auto area=screen()->availableGeometry().adjusted(4,4,-4,-4);
        const auto left=editor_ ? editor_->mapToGlobal(QPoint()).x() : mapToGlobal(QPoint()).x();
        const QPoint anchor(left,mapToGlobal(QPoint(0,height())).y());
        const int above=anchor.y()-height()-area.top();
        const int below=area.bottom()-anchor.y()+1;
        const int ideal=std::clamp(68+count()*std::max(28,fontMetrics().height()+8),190,400);
        const bool up=below<ideal && above>below;
        const int h=std::min(area.height(),std::max(190,std::min(ideal,up ? above : below)));
        const int w=std::min(area.width(),std::max(mapToGlobal(QPoint(width(),0)).x()-left,420));
        const int x=std::clamp(anchor.x(),area.left(),area.right()-w+1);
        const int y=std::clamp(up ? anchor.y()-height()-h : anchor.y(),area.top(),area.bottom()-h+1);
        popup_->setGeometry(x,y,w,h);
        popup_->show();
        if(auto* item=list_->currentItem())list_->scrollToItem(item);
        filter_->setFocus(Qt::PopupFocusReason);
        update();
    }

    void hidePopup() override
    {
        popup_->hide();
        QComboBox::hidePopup();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QStyleOptionComboBox option;
        initStyleOption(&option);
        option.currentText.clear();
        QPainter painter(this);
        if(editor_){
            if(underMouse() || hasFocus() || popup_->isVisible())painter.fillRect(rect(),QColor("#eef6ff"));
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(QPen(QColor("#68717c"),1.2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            const auto c=rect().center();
            painter.drawLine(c+QPoint(-4,-2),c+QPoint(0,2));
            painter.drawLine(c+QPoint(0,2),c+QPoint(4,-2));
            return;
        }
        style()->drawComplexControl(QStyle::CC_ComboBox,&option,&painter,this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor("#686868"));
        if(!output_)painter.drawEllipse(QPoint(14,height()/2),4,4);
        const auto code=property("compactOutput").toBool() ? QString() : output_ ? currentData(Qt::UserRole+1).toString()
            : currentIndex()==custom_ ? QString() : applicationOperationCode(currentData().toString());
        const auto icon=itemIcon(currentIndex());
        if(!icon.isNull())icon.paint(&painter,QRect(9,(height()-16)/2,16,16));
        paintOperation(painter,rect().adjusted(!icon.isNull()?31:output_?10:25,0,-28,0),currentText(),code);
        painter.setPen(QPen(QColor("#68717c"),1.1,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        const QPoint c(width()-14,height()/2);
        painter.drawLine(c+QPoint(-4,-2),c+QPoint(0,2));
        painter.drawLine(c+QPoint(0,2),c+QPoint(4,-2));
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        if(editor_ && (event->key()==Qt::Key_Return || event->key()==Qt::Key_Enter ||
                       event->key()==Qt::Key_Space || event->key()==Qt::Key_Down)){
            showPopup();
            return;
        }
        if(editor_ && !event->matches(QKeySequence::Find)){QWidget::keyPressEvent(event);return;}
        if(event->matches(QKeySequence::Find)){
            showPopup();
            return;
        }
        QComboBox::keyPressEvent(event);
    }

    bool eventFilter(QObject* watched,QEvent* event) override
    {
        if(editor_ && watched==editor_ && event->type()==QEvent::KeyPress){
            auto* key=static_cast<QKeyEvent*>(event);
            if(key->matches(QKeySequence::Find) || (key->key()==Qt::Key_Down && key->modifiers()==Qt::AltModifier)){
                showPopup();
                return true;
            }
        }
        if(event->type()!=QEvent::KeyPress || !popup_->isVisible())
            return QComboBox::eventFilter(watched,event);
        auto* key=static_cast<QKeyEvent*>(event);
        if(key->matches(QKeySequence::Find)){
            filter_->setFocus();
            filter_->selectAll();
            return true;
        }
        if(key->key()==Qt::Key_Escape){
            hidePopup();
            return true;
        }
        const bool enter=key->key()==Qt::Key_Enter || key->key()==Qt::Key_Return;
        if(enter && watched==value_){
            const auto value=applicationOperationKey(value_->text().trimmed());
            const int index=findData(value);
            if(!isDynamicOperation(value) && (index<0 || index==custom_)){
                invalid_->show();
                return true;
            }
            hidePopup();
            setOperation(value);
            emit activated(currentIndex());
            return true;
        }
        if(enter && watched==vars_){
            chooseVariable(vars_->currentItem());
            return true;
        }
        if(enter && (watched==input_ || watched==create_)){
            static_cast<QPushButton*>(watched)->click();
            return true;
        }
        if(watched==filter_ || watched==list_){
            if(enter && !list_->currentItem() && vars_->currentItem()){
                chooseVariable(vars_->currentItem());
                return true;
            }
            if(key->key()==Qt::Key_Enter || key->key()==Qt::Key_Return){
                choose(list_->currentItem());
                return true;
            }
            const int code=key->key();
            const bool jump=key->modifiers().testFlag(Qt::ControlModifier) &&
                            (code==Qt::Key_Home || code==Qt::Key_End);
            if(jump || code==Qt::Key_PageDown || code==Qt::Key_PageUp ||
               code==Qt::Key_Down || code==Qt::Key_Up){
                if(!list_->count() || !list_->item(0)->data(Qt::UserRole).isValid())return true;
                int target=list_->currentRow();
                if(jump)target=code==Qt::Key_Home ? 0 : list_->count()-1;
                else {
                    const int page=std::max(1,list_->viewport()->height()/std::max(1,list_->sizeHintForRow(0))-1);
                    const int distance=(code==Qt::Key_PageDown || code==Qt::Key_PageUp) ? page : 1;
                    target+=(code==Qt::Key_Down || code==Qt::Key_PageDown) ? distance : -distance;
                }
                list_->setCurrentRow(std::clamp(target,0,list_->count()-1));
                list_->scrollToItem(list_->currentItem());
                return true;
            }
        }
        return QComboBox::eventFilter(watched,event);
    }

private:
    void populate(bool restore)
    {
        list_->clear();
        const auto text=filter_->text().trimmed();
        vars_->clear();
        for(const auto& name:names_){
            if(!name.contains(text,Qt::CaseInsensitive))continue;
            auto* row=new QListWidgetItem(name,vars_);
            row->setToolTip("{"+name+"}");
            if(restore && currentData().toString()==row->toolTip())vars_->setCurrentItem(row);
        }
        int selected=0;
        for(int i=0;i<count();++i){
            if(i==custom_)continue;
            const auto key=itemData(i).toString();
            const auto code=output_ ? itemData(i,Qt::UserRole+1).toString() : applicationOperationCode(key);
            const auto note=itemData(i,Qt::UserRole+2).toString();
            const auto name=itemText(i);
            if(!name.contains(text,Qt::CaseInsensitive) && !code.contains(text,Qt::CaseInsensitive) &&
               !key.contains(text,Qt::CaseInsensitive) && !note.contains(text,Qt::CaseInsensitive))continue;
            if(restore && i==currentIndex())selected=list_->count();
            auto* row=new QListWidgetItem(itemIcon(i),name,list_);
            row->setData(Qt::UserRole,i);
            row->setData(Qt::UserRole+1,code);
            row->setToolTip((name+"  "+code+"\n"+note).trimmed());
        }
        if(list_->count())list_->setCurrentRow(selected);
        else {
            auto* empty=new QListWidgetItem(output_ ? QStringLiteral("没有匹配的变量") : QStringLiteral("没有匹配的操作"),list_);
            empty->setFlags(Qt::NoItemFlags);
            if(vars_->count())vars_->setCurrentRow(0);
        }
    }

    void chooseVariable(QListWidgetItem* item)
    {
        if(!item)return;
        const auto value="{"+item->text()+"}";
        hidePopup();
        setOperation(value);
        emit activated(currentIndex());
    }

    void choose(QListWidgetItem* item)
    {
        if(!item || !item->data(Qt::UserRole).isValid())return;
        const int index=item->data(Qt::UserRole).toInt();
        hidePopup();
        setCurrentIndex(index);
        if(editor_)bindInput(itemData(index).toString());
        emit activated(index);
    }

    void bindInput(const QString& name)
    {
        if(name.isEmpty())return;
        const auto text=editor_->text();
        if(start_>=2 && (text.startsWith("$=") || text.startsWith("$$"))){
            editor_->setSelection(start_,length_);
        }else editor_->selectAll();
        editor_->insert("{"+name+"}");
        editor_->setFocus();
    }
    void mousePressEvent(QMouseEvent* event) override
    {
        if(editor_ && event->button()==Qt::LeftButton){showPopup();event->accept();return;}
        QComboBox::mousePressEvent(event);
    }
    void wheelEvent(QWheelEvent* event) override
    {
        if(editor_){event->ignore();return;}
        QComboBox::wheelEvent(event);
    }
    const bool output_;
    QLineEdit* editor_=nullptr;
    int start_=0, length_=0;
    QStringList names_;
    int custom_=-1;
    QPushButton* input_=nullptr;
    QPushButton* create_=nullptr;
    QLineEdit* value_=nullptr;
    QLabel* invalid_=nullptr;
    QListWidget* vars_=nullptr;
    QFrame* popup_=nullptr;
    QListWidget* list_=nullptr;
    QLineEdit* filter_=nullptr;
};

// The application theme paints checked indicators solid. Draw the check on top for this dialog.
class ModuleCheckBox final : public QCheckBox {
    void paintEvent(QPaintEvent* event) override
    {
        QCheckBox::paintEvent(event);
        if (!isChecked()) return;
        QStyleOptionButton option;
        initStyleOption(&option);
        const auto box = style()->subElementRect(QStyle::SE_CheckBoxIndicator, &option, this);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(Qt::white, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QPoint c = box.center();
        painter.drawLine(c + QPoint(-4,0), c + QPoint(-1,3));
        painter.drawLine(c + QPoint(-1,3), c + QPoint(5,-3));
    }
};

QVBoxLayout* moduleHeader(QDialog* dialog,QVBoxLayout* layout,const QString& title,const QUrl& helpUrl,
                          QWidget* selection=nullptr)
{
    dialog->setStyleSheet(QStringLiteral(R"(
        QDialog#stateStorageDialog, QDialog#runActionDialog, QDialog#callDialog, QDialog#groupDialog, QDialog#assignmentDialog, QDialog#conditionDialog, QDialog#repeatDialog, QDialog#eachDialog, QDialog#flowControlDialog, QDialog#applicationOperationDialog, QDialog#webSocketDialog, QWidget#wsContent, QWidget#wsFields, QScrollArea { background: white; }
        QScrollArea { border: none; border-top: 1px solid #ededed; }
        QToolButton { border:none; background: transparent; color:#515964; font-weight:600; padding:4px; }
        QToolButton:hover { color:#3369d9; }
        QLabel { color:#151a22; }
        QLabel#wsHint, QLabel#operationPointHint { color:#767e89; font-size:12px; }
        QLabel#wsHeading { color:#525b66; }
        QLabel#wsError { color:#b42318; }
        QLineEdit, QComboBox, QPlainTextEdit, QSpinBox {
            border:1px solid #dedede; border-radius:3px; padding:3px 8px; background:white; }
        QLineEdit:focus, QComboBox:focus, QPlainTextEdit:focus { border-color:#386fff; }
        QComboBox { padding-right:24px; }
        QComboBox::down-arrow { image:none; }
        QToolButton#wsPick, QToolButton#wsExpand { color:#2487ed; font-weight:600; padding:1px; }
        QToolButton#wsPick:hover, QToolButton#wsExpand:hover { background:#eef6ff; }
        QToolButton#wsPick::menu-indicator { image:none; }
        QToolButton[operationTool="true"] { color:#338ceb; padding:1px; }
        QToolButton[operationTool="true"]:hover { background:#eef6ff; }
        QCheckBox { spacing:6px; }
        QCheckBox::indicator { width:14px; height:14px; border:1px solid #bfc8d4; border-radius:2px; background:white; }
        QCheckBox::indicator:checked { background:#376cfa; border-color:#376cfa; }
        QWidget#wsFooter { background:#fafafa; border-top:1px solid #dedede; }
        QPushButton { border-radius:3px; padding:5px 11px; border:1px solid #d8d8d8; }
        QPushButton#wsSave { background:#356bfa; border:1px solid #356bfa; color:white; }
        QPushButton#wsSave:hover { background:#2553d1; }
        QPushButton#wsHelp { border:none; color:#4077de; background:white; }
    )"));
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    auto* top = new QHBoxLayout;
    top->setContentsMargins(12,3,4,3);
    auto* heading = new QLabel(title);
    heading->setObjectName("wsHeading");
    top->addWidget(heading);
    if(selection)top->addWidget(selection,2);
    top->addStretch();
    auto* help = new QPushButton(moduleHelpIcon(dialog->font()),QStringLiteral("查看帮助"));
    help->setObjectName("wsHelp");
    help->setAutoDefault(false);
    QObject::connect(help,&QPushButton::clicked,dialog,[helpUrl]{
        QDesktopServices::openUrl(helpUrl);
    });
    top->addWidget(help);
    layout->addLayout(top);

    auto* scroll = new QScrollArea;
    auto* content = new QWidget;
    content->setObjectName("wsContent");
    auto* stack = new QVBoxLayout(content);
    stack->setContentsMargins(16,12,18,16);
    stack->setSpacing(8);
    scroll->setWidgetResizable(true);
    scroll->setWidget(content);
    layout->addWidget(scroll,1);
    return stack;
}

QFormLayout* moduleSection(QVBoxLayout* stack,const QString& label,const QString& id,bool expanded=true)
{
    auto* toggle = new QToolButton;
    toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toggle->setText(label);
    toggle->setObjectName(id);
    toggle->setCheckable(true);
    toggle->setChecked(expanded);
    toggle->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
    stack->addWidget(toggle,0,Qt::AlignLeft);
    auto* pane = new QWidget;
    pane->setObjectName("wsFields");
    pane->setVisible(expanded);
    stack->addWidget(pane);
    QObject::connect(toggle,&QToolButton::toggled,pane,[toggle,pane](bool show){
        pane->setVisible(show);
        toggle->setArrowType(show ? Qt::DownArrow : Qt::RightArrow);
    });
    auto* form = new QFormLayout(pane);
    form->setContentsMargins(8,0,14,5);
    form->setLabelAlignment(Qt::AlignRight|Qt::AlignVCenter);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setHorizontalSpacing(14);
    form->setVerticalSpacing(8);
    return form;
}

struct ModuleFooter {
    QLineEdit* note;
    QLabel* error;
    QCheckBox* disabled;
    QDialogButtonBox* buttons;
};

ModuleFooter moduleFooter(QDialog* dialog,QVBoxLayout* layout,QFormLayout* other,QSpinBox* delay,const Step& result,bool groupedOptions=false)
{
    auto* note = new QLineEdit(result.parameters.value("note"));
    note->setObjectName("parameter_note");
    auto* noteLabel = new QLabel(groupedOptions?QStringLiteral("注释"):QStringLiteral("步骤注释"));
    noteLabel->setMinimumWidth(result.type==StepType::StateStorage?124:112);
    noteLabel->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
    other->addRow(noteLabel,note);
    auto* error = new QLabel;
    error->setObjectName("wsError");
    error->setWordWrap(true);
    error->setContentsMargins(16,4,16,4);
    error->hide();
    layout->addWidget(error);
    auto* footer = new QWidget;
    footer->setObjectName("wsFooter");
    auto* bottom = new QHBoxLayout(footer);
    bottom->setContentsMargins(15,12,15,12);
    auto* disabled = new ModuleCheckBox;
    disabled->setObjectName("wsDisabled");
    disabled->setText(QStringLiteral("停用此步骤"));
    disabled->setChecked(!result.enabled);
    if(groupedOptions)other->addRow(QString(),disabled);
    else bottom->addWidget(disabled);
    bottom->addWidget(new QLabel(result.type==StepType::Group || result.type==StepType::CallSubprogram || result.type==StepType::RunAction
                                  ?QStringLiteral("运行后延迟:"):QStringLiteral("运行延迟")));
    delay->setMaximumWidth(105);
    bottom->addWidget(delay);
    bottom->addStretch();
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    auto* save = buttons->button(QDialogButtonBox::Ok);
    save->setObjectName("wsSave");
    save->setText(QStringLiteral("保存(&S)"));
    save->setDefault(true);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    if(groupedOptions)buttons->button(QDialogButtonBox::Cancel)->setObjectName("flowCancel");
    bottom->addWidget(buttons);
    layout->addWidget(footer);
    QObject::connect(buttons,&QDialogButtonBox::rejected,dialog,&QDialog::reject);
    return {note,error,disabled,buttons};
}

void setupStateStorageDialog(QDialog* dialog,QVBoxLayout* layout,QSpinBox* delay,const QMap<QString,QWidget*>& fields,
                             Action& action,const QString& scope,Step& result,const Document& document)
{
    dialog->setObjectName("stateStorageDialog");
    dialog->setWindowIcon(ModuleToolbox::moduleIcon(result.type));
    auto* stack=moduleHeader(dialog,layout,QStringLiteral("存取状态数据，设置动作徽标和附加的右键菜单项"),
                             QUrl("https://getquicker.net/KC/Help/Doc/statestorage"));
    auto* inputs=moduleSection(stack,QStringLiteral("参数"),"stateInputs");
    auto* outputs=moduleSection(stack,QStringLiteral("输出"),"stateOutputs");
    auto* other=moduleSection(stack,QStringLiteral("其他"),"stateOther");
    stack->addStretch();
    const auto footer=moduleFooter(dialog,layout,other,delay,result,true);
    const auto definitions=dataModuleFields(result.type);
    auto* operation=qobject_cast<QComboBox*>(fields.value("operation"));
    auto* prompt=qobject_cast<QCheckBox*>(fields.value("prompt"));
    auto* editor=qobject_cast<QPlainTextEdit*>(fields.value("extraMenu"));
    auto* source=new ModuleCombo;
    source->setObjectName("stateMenuSource");
    source->setAccessibleName(QStringLiteral("右键菜单数据来源"));
    const auto placeCombo=[](QHBoxLayout* line,QComboBox* combo){
        combo->setMaximumWidth(262);
        line->addWidget(combo,1);
        line->addStretch();
    };
    source->addItem(QStringLiteral("--固定值或使用插值、表达式--"),QString());
    QStringList variables;
    for(const auto& variable:*variablesInScope(action,scope))variables<<variable.name;
    if(scope.isEmpty() && !variables.contains("quicker_in_param"))variables<<"quicker_in_param";
    for(const auto& name:variables)source->addItem(name,"{"+name+"}");
    source->setCurrentIndex(qMax(0,source->findData(editor->toPlainText())));
    const QMap<QString,QString> hints{
        {"extraMenu",QStringLiteral("显示在固定菜单下方。每行填写“标题|参数”，留空清除附加菜单。")},
        {"badgeText",QStringLiteral("显示在动作右上角，留空清除文字。")},
        {"badgeIcon",QStringLiteral("例如 fa:check:#00aa66，留空清除图标。")},
        {"badgeBackground",QStringLiteral("使用 #RRGGBB 格式，默认红色。")},
        {"badgeForeground",QStringLiteral("使用 #RRGGBB 格式，默认白色。")},
        {"key",QStringLiteral("状态名称支持变量、插值和表达式。")},
        {"success",QStringLiteral("操作是否成功")},{"empty",QStringLiteral("读取的值是否为空")}
    };
    QMap<QString,QWidget*> rows;
    for(const auto& field:definitions){
        auto* widget=fields.value(field.key);
        widget->setAccessibleName(field.label);
        auto* row=new QWidget;
        rows.insert(field.key,row);
        auto* box=new QVBoxLayout(row);
        box->setContentsMargins(0,0,0,0);box->setSpacing(3);
        auto* label=new QLabel(field.label);
        label->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        label->setMinimumWidth(124);label->setBuddy(widget);
        auto* line=new QHBoxLayout;
        line->setSpacing(3);
        if(widget==editor){
            auto* sourceLine=new QHBoxLayout;
            placeCombo(sourceLine,source);
            box->addLayout(sourceLine);
            editor->setMaximumHeight(108);editor->setMinimumHeight(76);
            editor->setLineWrapMode(QPlainTextEdit::NoWrap);
            editor->setTabStopDistance(4*editor->fontMetrics().horizontalAdvance(' '));
            editor->setPlaceholderText(QStringLiteral("[fa:Light_Flag]标记(提示)|_flag\n设置\n    颜色|_color"));
            line->addWidget(editor,1);
            auto* expand=new QToolButton;
            expand->setObjectName("stateMenuExpand");expand->setText(QStringLiteral("↗"));
            enableMenuIconInsertion(editor);
            expand->setProperty("operationTool",true);expand->setToolTip(QStringLiteral("展开编辑和预览"));
            expand->setAccessibleName(expand->toolTip());expand->setFixedSize(25,26);
            line->addWidget(expand,0,Qt::AlignVCenter);
            QObject::connect(expand,&QToolButton::clicked,dialog,[dialog,editor,&document]{
                auto raw=editor->toPlainText();
                if(editActionMenu(dialog,raw,document))editor->setPlainText(raw);
            });
        }else if(auto* combo=qobject_cast<QComboBox*>(widget)){
            placeCombo(line,combo);
        }else{
            if(auto* check=qobject_cast<QCheckBox*>(widget)){label->clear();check->setText(field.label);}
            line->addWidget(widget,1);
        }
        box->addLayout(line);
        if(hints.contains(field.key)){
            auto* hint=new QLabel(hints[field.key]);hint->setWordWrap(true);hint->setObjectName("wsHint");box->addWidget(hint);
        }
        (field.kind==ModuleFieldKind::Output?outputs:inputs)->addRow(label,row);
    }
    const auto refresh=[=]{
        const auto method=operation->currentData().toString();
        for(const auto& field:definitions){
            auto* form=field.kind==ModuleFieldKind::Output?outputs:inputs;
            form->setRowVisible(rows.value(field.key),stateStorageFieldActive(method,field.key,prompt->isChecked()));
        }
        footer.error->hide();
    };
    auto draft=std::make_shared<QString>(source->currentIndex()==0?editor->toPlainText():QString());
    const auto sync=[=]{
        const bool fixed=source->currentIndex()==0;
        editor->setReadOnly(!fixed);
        dialog->findChild<QToolButton*>("stateMenuExpand")->setEnabled(fixed);
    };
    QObject::connect(source,&QComboBox::currentIndexChanged,dialog,[=]{
        const QSignalBlocker block(editor);
        editor->setPlainText(source->currentIndex()==0?*draft:source->currentData().toString());sync();
        footer.error->hide();
    });
    QObject::connect(editor,&QPlainTextEdit::textChanged,dialog,[=]{
        if(!source->currentIndex())*draft=editor->toPlainText();
        footer.error->hide();
    });
    QObject::connect(operation,&QComboBox::currentIndexChanged,dialog,refresh);
    QObject::connect(prompt,&QCheckBox::toggled,dialog,refresh);
    sync();refresh();
    QObject::connect(footer.buttons,&QDialogButtonBox::accepted,dialog,[=,&result]{
        auto next=result;
        next.enabled=!footer.disabled->isChecked();next.postDelayMs=delay->value();
        next.parameters.remove("note");
        if(!footer.note->text().isEmpty())next.parameters["note"]=footer.note->text();
        for(const auto& field:definitions){
            next.parameters.remove(field.key);
            if(rows.value(field.key)->isHidden())continue;
            const auto value=moduleWidgetValue(fields.value(field.key));
            if(field.kind==ModuleFieldKind::Output && value.isEmpty())continue;
            next.parameters[field.key]=value;
        }
        auto error=validateDataModule(next);
        const auto menu=next.parameters.value("extraMenu");
        if(error.isEmpty() && !menu.isEmpty() && !isDynamicOperation(menu) && !variables.contains(menu))
            parseActionMenu(menu,&error);
        if(!error.isEmpty()){
            dialog->findChild<QToolButton*>("stateInputs")->setChecked(true);
            footer.error->setText(error);footer.error->show();
            fields.value(operation->currentData()=="setExtraMenu"?"extraMenu":"key")->setFocus();return;
        }
        result=std::move(next);dialog->accept();
    });
    const auto area=dialog->screen()->availableGeometry().size();
    dialog->resize(qMin(830,area.width()-36),qMin(590,area.height()-72));
}

void setupWebSocketDialog(QDialog* dialog, QVBoxLayout* layout, QSpinBox* delay,
                          const QMap<QString,QWidget*>& fields, const Action& action, Step& result)
{
    dialog->setWindowTitle(QStringLiteral("Websocket"));
    dialog->setObjectName("webSocketDialog");
    auto* stack=moduleHeader(dialog,layout,QStringLiteral("Websocket相关操作"),
                             QUrl("https://getquicker.net/KC/Help/Doc/websocket"));
    auto* content=stack->parentWidget();
    auto* general = moduleSection(stack,QStringLiteral("常规"),"wsGeneral",true);
    auto* outputs = moduleSection(stack,QStringLiteral("输出到变量"),"wsOutputs",true);
    auto* more = new QToolButton;
    more->setObjectName("wsMoreOutputs");
    more->setText(QStringLiteral("更多输出"));
    more->setCheckable(true);
    more->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    more->setArrowType(Qt::RightArrow);
    outputs->addRow(QString(),more);
    auto* other = moduleSection(stack,QStringLiteral("其它"),"wsOther",true);
    auto* extra = moduleSection(stack,QStringLiteral("高级网络选项"),"wsAdvanced",false);
    auto* advanced = content->findChild<QToolButton*>("wsAdvanced");
    stack->addStretch(1);
    auto* mode = qobject_cast<QComboBox*>(fields.value("operation"));
    const QMap<QString,QString> hints{
        {"connectionId",QStringLiteral("用于区分不同的客户端连接。使用相同 ID 连接时，前一个连接会自动关闭。")},
        {"messageHandler",QStringLiteral("子程序用 Data 接收文本消息，Response 非空时回复服务器。")},
        {"message",QStringLiteral("可选。连接成功后立即发送此消息。")},
        {"credentials",QStringLiteral("支持 Basic 和 Digest。第一行账号，第二行密码。直接填写会保存到动作中，也可引用 {vault:名称}。")},
        {"cookies",QStringLiteral("每行填写一个 name:value。")},
        {"origin",QStringLiteral("仅在服务端要求时填写。")},
        {"notifyClosed",QStringLiteral("动作通过 {quicker_in_param} 接收断开通知。")},
        {"stopIfFail",QStringLiteral("失败后是否停止动作。")}
    };
    QMap<QString,QWidget*> rows;
    QMap<QString,QFormLayout*> forms;
    for (const auto& field : dataModuleFields(StepType::WebSocketClient)) {
        const auto key = field.key;
        auto* widget = fields.value(key);
        const bool isExtra = key=="headers" || key=="ignoreSslErrors" || key=="timeoutMs" ||
                             key=="maxRetries" || key=="retryDelayMs";
        auto* form = field.kind==ModuleFieldKind::Output ? outputs : isExtra ? extra : general;
        auto* row = new QWidget;
        auto* box = new QVBoxLayout(row);
        box->setContentsMargins(0,0,0,0);
        box->setSpacing(3);
        if (field.kind==ModuleFieldKind::Text || field.kind==ModuleFieldKind::Multiline) {
            auto* line = new QHBoxLayout;
            line->setSpacing(1);
            line->addWidget(widget,1);
            const auto setValue = [widget](const QString& value){
                if (auto* edit=qobject_cast<QLineEdit*>(widget)) edit->setText(value);
                else qobject_cast<QPlainTextEdit*>(widget)->setPlainText(value);
            };
            auto* expand = new QToolButton;
            expand->setObjectName("wsExpand");
            expand->setProperty("key",key);
            expand->setText(QStringLiteral("•••"));
            expand->setToolTip(QStringLiteral("编辑%1").arg(field.label));
            expand->setFixedSize(26,26);
            QObject::connect(expand,&QToolButton::clicked,dialog,[dialog,widget,setValue,field]{
                bool accepted=false;
                const auto value=field.kind==ModuleFieldKind::Multiline
                    ? QInputDialog::getMultiLineText(dialog,field.label,field.label,moduleWidgetValue(widget),&accepted)
                    : QInputDialog::getText(dialog,field.label,field.label,QLineEdit::Normal,moduleWidgetValue(widget),&accepted);
                if (accepted) setValue(value);
            });
            line->addWidget(expand,0,Qt::AlignTop);
            auto* pick = new QToolButton;
            pick->setObjectName("wsPick");
            pick->setProperty("key",key);
            pick->setToolTip(QStringLiteral("选择变量"));
            pick->setArrowType(Qt::DownArrow);
            pick->setFixedSize(22,26);
            auto* menu = new QMenu(pick);
            const auto addVariable = [menu,setValue](const QString& name) {
                menu->addAction(name,menu,[setValue,name]{setValue("{"+name+"}");});
            };
            for (const auto& variable : action.variables) addVariable(variable.name);
            if (!menu->actions().isEmpty()) menu->addSeparator();
            addVariable("quicker_in_param");
            pick->setMenu(menu);
            pick->setPopupMode(QToolButton::InstantPopup);
            line->addWidget(pick,0,Qt::AlignTop);
            box->addLayout(line);
        } else box->addWidget(widget);
        auto* label = new QLabel(field.label);
        label->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        label->setMinimumWidth(112);
        label->setBuddy(widget);
        if (auto* check = qobject_cast<QCheckBox*>(widget)) {
            label->clear();
            check->setText(key=="notifyClosed"
                ? QStringLiteral("服务断开时通知动作（调用动作并传入参数 websocketclosed）") : field.label);
        } else if (auto* text = qobject_cast<QPlainTextEdit*>(widget)) {
            text->setFixedHeight(text->fontMetrics().lineSpacing()*(key=="cookies" ? 1 : 2)+14);
            if (key=="credentials") text->setPlaceholderText(QStringLiteral("账号\n密码"));
        } else if (auto* combo = qobject_cast<QComboBox*>(widget)) {
            if (key=="operation") {
                int width = 270;
                for (int i = 0; i < combo->count(); ++i)
                    width = std::max(width, combo->fontMetrics().horizontalAdvance(combo->itemText(i)) + 64);
                combo->setFixedWidth(width);
            }
            if (field.kind==ModuleFieldKind::Output) combo->setMaximumWidth(195);
        }
        if (hints.contains(key)) {
            auto* hint = new QLabel(hints.value(key));
            hint->setObjectName("wsHint");
            hint->setWordWrap(true);
            box->addWidget(hint);
        }
        form->addRow(label,row);
        rows.insert(key,row);
        forms.insert(key,form);
    }
    const auto footer=moduleFooter(dialog,layout,other,delay,result);
    auto* note=footer.note;
    auto* error=footer.error;
    auto* disabled=footer.disabled;
    auto* buttons=footer.buttons;
    const auto refresh = [=] {
        const auto op = mode->currentData().toString();
        const bool opening = op=="connect";
        const bool byId = op=="send" || op=="close" || op=="status";
        const bool broadcast = op=="broadcast" || op=="broadcastFile" || op=="broadcastBase64";
        const bool single = !opening && !byId && !broadcast;
        const auto show = [&](const QString& key, bool visible) {
            forms.value(key)->setRowVisible(rows.value(key),visible);
        };
        show("url",!byId && !broadcast);
        show("connectionId",opening || byId);
        // Keep optional outputs available on upgraded steps without crowding the common case.
        const bool expanded=more->isChecked();
        more->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
        more->setVisible(opening || byId);
        show("connected",op=="status" || (!single && !broadcast && (expanded || !moduleWidgetValue(fields.value("connected")).isEmpty())));
        show("elapsedMs",!broadcast && (single || expanded || !moduleWidgetValue(fields.value("elapsedMs")).isEmpty()));
        show("message",broadcast || opening || op=="send" || (single && op!="receiveOnly"));
        auto* messageHint = rows.value("message")->findChild<QLabel*>("wsHint");
        messageHint->setText(broadcast
            ? (op=="broadcast" ? QStringLiteral("向所有已验证客户端发送文本。词典变量将转换为 JSON。")
                               : QStringLiteral("填写文件的完整路径，最大 32 MiB。"))
            : hints.value("message"));
        messageHint->setVisible(opening || broadcast);
        for (const auto* key:{"messageHandler","credentials","cookies","origin","notifyClosed"}) show(key,opening);
        for (const auto* key:{"headers","timeoutMs","ignoreSslErrors"}) show(key,!byId && !broadcast);
        for (const auto* key:{"maxRetries","retryDelayMs","result","messages","closeCode"}) show(key,single);
        show("maxMessages",single && op!="sendOnly");
        advanced->setVisible(!byId && !broadcast);
        extra->parentWidget()->setVisible(!byId && !broadcast && advanced->isChecked());
        error->hide();
    };
    QObject::connect(mode,&QComboBox::currentIndexChanged,dialog,refresh);
    QObject::connect(more,&QToolButton::toggled,dialog,refresh);
    refresh();
    QObject::connect(buttons,&QDialogButtonBox::accepted,dialog,[=,&result] {
        auto next = result;
        next.enabled = !disabled->isChecked();
        next.postDelayMs = delay->value();
        for (auto it=fields.cbegin(); it!=fields.cend(); ++it)
            next.parameters[it.key()] = moduleWidgetValue(it.value());
        next.parameters["note"] = note->text();
        if (next.parameters.value("operation")!="connect") {
            for (const auto* key:{"messageHandler","notifyClosed","credentials","cookies","origin"})
                next.parameters.remove(key);
        }
        if (next.parameters.value("operation").startsWith("broadcast")) {
            for (const auto* key:{"url","connectionId","headers","timeoutMs","ignoreSslErrors","maxRetries",
                                  "retryDelayMs","maxMessages","connected","elapsedMs","result","messages","closeCode"})
                next.parameters.remove(key);
        }
        const auto issue = validateDataModule(next);
        if (!issue.isEmpty()) {
            error->setText(issue);
            error->show();
            return;
        }
        result = std::move(next);
        dialog->accept();
    });
    for(auto* line : content->findChildren<QLineEdit*>())
        QObject::connect(line,&QLineEdit::textChanged,error,&QLabel::hide);
    for(auto* text : content->findChildren<QPlainTextEdit*>())
        QObject::connect(text,&QPlainTextEdit::textChanged,error,&QLabel::hide);
    const auto available = dialog->screen()->availableGeometry().size();
    dialog->resize(std::min(838,available.width()-40),std::min(905,available.height()-75));
}

// Use Qt global coordinates, just like Controller::floatAction. A normal mouse press
// keeps receiving drag events outside the button without a screen capture or a hook.
class OperationPointButton final : public QToolButton {
public:
    OperationPointButton(QLineEdit* edit,QLabel* hint)
        : edit_(edit),hint_(hint),originalHint_(hint->text())
    {
        setObjectName("operationPoint");
        setAccessibleName(QStringLiteral("选取屏幕坐标"));
        setToolTip(QStringLiteral("拖到目标位置后松开，或用方向键微调，回车确认。Esc 取消。"));
        setFixedSize(26,26);
        setFocusPolicy(Qt::StrongFocus);
        QPixmap icon(40,40);
        icon.setDevicePixelRatio(2);
        icon.fill(Qt::transparent);
        QPainter p(&icon);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor("#338ceb"),1.25,Qt::SolidLine,Qt::RoundCap));
        p.drawEllipse(QPointF(10,10),6,6);
        p.drawEllipse(QPointF(10,10),2,2);
        p.drawLine(10,1,10,5);
        p.drawLine(10,15,10,19);
        p.drawLine(1,10,5,10);
        p.drawLine(15,10,19,10);
        p.end();
        setIcon(QIcon(icon));
        setIconSize(QSize(18,18));
        connect(this,&QToolButton::clicked,this,[this]{beginKeyboard();});
    }

protected:
    void mousePressEvent(QMouseEvent* event) override
    {
        if(event->button()!=Qt::LeftButton){cancel();return;}
        setFocus(Qt::MouseFocusReason);
        start_=event->globalPosition().toPoint();
        dragging_=true;
        setDown(true);
        setCursor(Qt::CrossCursor);
        preview(start_);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if(!dragging_)return;
        if(!event->buttons().testFlag(Qt::LeftButton)){cancel();return;}
        preview(event->globalPosition().toPoint());
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if(!dragging_ || event->button()!=Qt::LeftButton)return;
        const auto end=event->globalPosition().toPoint();
        if((end-start_).manhattanLength()<QApplication::startDragDistance()){
            cancel();
            beginKeyboard();
            return;
        }
        commitPoint(end);
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        const auto key=event->key();
        if(key==Qt::Key_Escape && picking_){cancel();return;}
        if(dragging_)return;
        if(key==Qt::Key_Return || key==Qt::Key_Enter || key==Qt::Key_Space){
            if(picking_)commitPoint(point_);
            else beginKeyboard();
            return;
        }
        QPoint delta;
        switch(key){
        case Qt::Key_Left: delta.setX(-1);break;
        case Qt::Key_Right: delta.setX(1);break;
        case Qt::Key_Up: delta.setY(-1);break;
        case Qt::Key_Down: delta.setY(1);break;
        default: QToolButton::keyPressEvent(event);return;
        }
        if(!picking_)beginKeyboard();
        const auto next=point_+delta*(event->modifiers().testFlag(Qt::ShiftModifier) ? 10 : 1);
        if(QGuiApplication::screenAt(next))preview(next);
    }

    bool event(QEvent* event) override
    {
        if(picking_ && (event->type()==QEvent::Hide || event->type()==QEvent::FocusOut ||
                        event->type()==QEvent::WindowDeactivate || event->type()==QEvent::UngrabMouse))
            cancel();
        return QToolButton::event(event);
    }

private:
    static QString coordinates(QPoint p)
    {
        return QString::number(p.x())+","+QString::number(p.y());
    }

    void beginKeyboard()
    {
        setFocus(Qt::OtherFocusReason);
        const auto parts=edit_->text().split(',');
        bool xOk=false,yOk=false;
        const QPoint saved(parts.value(0).toInt(&xOk),parts.value(1).toInt(&yOk));
        preview(parts.size()==2 && xOk && yOk && QGuiApplication::screenAt(saved)
                ? saved : screen()->availableGeometry().center());
    }

    void preview(QPoint p)
    {
        point_=p;
        picking_=true;
        hint_->setText(!QGuiApplication::screenAt(p) ? QStringLiteral("位置不在屏幕内，松开取消") :
                       dragging_ ? QStringLiteral("%1 · 松开确认，Esc 取消").arg(coordinates(p)) :
                       QStringLiteral("%1 · 方向键微调，Shift 加速，回车确认，Esc 取消").arg(coordinates(p)));
    }

    void commitPoint(QPoint p)
    {
        cancel();
        if(!QGuiApplication::screenAt(p))return;
        edit_->setText(coordinates(p));
        edit_->setFocus();
    }

    void cancel()
    {
        dragging_=false;
        picking_=false;
        setDown(false);
        unsetCursor();
        hint_->setText(originalHint_);
    }

    QLineEdit* edit_;
    QLabel* hint_;
    QString originalHint_;
    QPoint point_,start_;
    bool picking_=false;
    bool dragging_=false;
};

void editOperationParameter(QDialog* parent,QLineEdit* edit,const ModuleField& field,
                            const QString& method,const Document& document,bool browse)
{
    QDialog dialog(parent);
    dialog.setObjectName("operationParameterDialog");
    dialog.setWindowTitle((browse ? QStringLiteral("选择") : QStringLiteral("编辑"))+field.label);
    auto* layout=new QVBoxLayout(&dialog);
    QString result=edit->text();
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setDefault(true);
    ok->setText(browse ? QStringLiteral("选择") : QStringLiteral("确定"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if(browse){
        auto* filter=new QLineEdit;
        filter->setObjectName("operationTargetFilter");
        filter->setPlaceholderText(QStringLiteral("按名称或 ID 筛选 (Ctrl+F)"));
        filter->setClearButtonEnabled(true);
        auto* find=new QShortcut(QKeySequence::Find,&dialog);
        QObject::connect(find,&QShortcut::activated,filter,[filter]{filter->setFocus();filter->selectAll();});
        layout->addWidget(filter);
        auto* list=new QListWidget;
        list->setObjectName("operationTargets");
        list->setAccessibleName(field.label);
        list->setItemDelegate(new OperationRow(list));
        list->setMouseTracking(true);
        list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        layout->addWidget(list,1);
        auto* info=new QLabel;
        info->setObjectName("wsHint");
        info->setWordWrap(true);
        info->setTextFormat(Qt::PlainText);
        layout->addWidget(info);
        const auto add=[&](const QString& title,const QString& id){
            auto* row=new QListWidgetItem(title,list);
            row->setData(Qt::UserRole,id);
            row->setData(Qt::UserRole+1,id);
            row->setToolTip(id);
        };
        const auto host=QSysInfo::machineHostName();
        if(field.key=="selector"){
            for(const auto& action:document.actions)
                if(method!="specified" || action.supportsRealtimeSearch)add(action.title,action.id);
        }else if(field.key=="pageId"){
            for(const auto& page:document.pages)
                if(page.hostName.trimmed().isEmpty() || page.hostName.compare(host,Qt::CaseInsensitive)==0)
                    add(page.title,page.id);
        }else{
            for(const auto& profile:document.profiles){
                if(method!="manager" && !isDynamicOperation(method)){
                    if(profile.id=="global")continue;
                    if(availablePageIds(document,profile,host).isEmpty() &&
                       !((method=="circle" || method=="showDashboardWindow") && (profile.id=="desktop" || profile.id=="taskbar")))continue;
                }
                add(profile.title,profile.id);
            }
        }
        const auto update=[=]{
            const auto* row=list->currentItem();
            const bool valid=row && !row->isHidden();
            ok->setEnabled(valid);
            info->setText(valid ? row->data(Qt::UserRole).toString() :
                method=="specified" ? QStringLiteral("没有匹配的实时搜索动作。") : QStringLiteral("没有匹配项。"));
        };
        const auto apply=[=]{
            const auto query=filter->text().trimmed();
            int first=-1,selected=-1;
            const auto current=list->currentItem() ? list->currentItem()->data(Qt::UserRole).toString() : edit->text();
            for(int i=0;i<list->count();++i){
                auto* row=list->item(i);
                const auto id=row->data(Qt::UserRole).toString();
                const bool match=row->text().contains(query,Qt::CaseInsensitive) || id.contains(query,Qt::CaseInsensitive);
                row->setHidden(!match);
                if(!match)continue;
                if(first<0)first=i;
                if(id==current)selected=i;
            }
            list->setCurrentRow(selected>=0 ? selected : first);
            if(list->currentItem())list->scrollToItem(list->currentItem());
            update();
        };
        QObject::connect(filter,&QLineEdit::textChanged,&dialog,apply);
        QObject::connect(list,&QListWidget::currentRowChanged,&dialog,update);
        QObject::connect(list,&QListWidget::itemActivated,ok,[ok]{ok->click();});
        QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[list,&result,&dialog]{
            const auto* row=list->currentItem();
            if(!row || row->isHidden())return;
            result=row->data(Qt::UserRole).toString();
            dialog.accept();
        });
        apply();
        filter->setFocus();
    }else if(field.kind==ModuleFieldKind::Multiline){
        auto* value=new QPlainTextEdit(result);
        value->setObjectName("operationParameterText");
        value->setAccessibleName(field.label);
        value->setTabChangesFocus(true);
        layout->addWidget(new QLabel(field.label));
        layout->addWidget(value);
        QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[value,&result,&dialog]{
            result=value->toPlainText();
            dialog.accept();
        });
        value->setFocus();
    }else{
        auto* value=new QLineEdit(result);
        value->setObjectName("operationParameterValue");
        value->setMaxLength(edit->maxLength());
        value->setAccessibleName(field.label);
        value->setClearButtonEnabled(true);
        layout->addWidget(new QLabel(field.label));
        layout->addWidget(value);
        auto* hint=new QLabel(QStringLiteral("支持 {变量}、$= 表达式和 $$ 插值。"));
        hint->setObjectName("wsHint");
        layout->addWidget(hint);
        QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[value,&result,&dialog]{
            result=value->text();
            dialog.accept();
        });
        value->setFocus();
        value->selectAll();
    }
    layout->addWidget(buttons);
    const auto area=parent->screen()->availableGeometry().size();
    dialog.resize(std::min(620,area.width()-36),std::min(browse ? 420 : field.kind==ModuleFieldKind::Multiline ? 320 : 148,area.height()-50));
    if(dialog.exec()==QDialog::Accepted)edit->setText(result);
    edit->setFocus();
}

void setupApplicationDialog(QDialog* dialog,QVBoxLayout* layout,QSpinBox* delay,
                            const QMap<QString,QWidget*>& fields,Action& action,const QString& scope,Step& result,
                            const Document& document)
{
    const auto type=result.type;
    const bool invoke=type==StepType::RunAction;
    dialog->setObjectName(invoke?"runActionDialog":"applicationOperationDialog");
    if(invoke){
        dialog->setWindowTitle(stepTypeLabel(type)+QStringLiteral(" - 编辑步骤"));
        dialog->setWindowIcon(ModuleToolbox::moduleIcon(type));
    }
    auto* stack=moduleHeader(dialog,layout,invoke?QStringLiteral("执行指定的其他动作"):QStringLiteral("调用 ActionPanel 的某个功能"),
                             QUrl(invoke?"https://getquicker.net/KC/Help/Doc/runaction":"https://getquicker.net/KC/Help/Doc/quickeroperations"));
    auto* general=moduleSection(stack,QStringLiteral("常规"),"operationGeneral");
    auto* outputs=moduleSection(stack,QStringLiteral("输出到变量"),"operationOutputs");
    auto* other=moduleSection(stack,QStringLiteral("其它"),"operationOther");
    stack->addStretch();
    const auto footer=moduleFooter(dialog,layout,other,delay,result);
    auto* mode=qobject_cast<QComboBox*>(fields.value("operation"));
    if(invoke){
        mode->setMaximumWidth(360);
        delay->setMaximumWidth(84);
        if(dialog->screen()->availableGeometry().width()>700)
            footer.disabled->parentWidget()->layout()->setContentsMargins(150,13,18,13);
    }
    const auto syncVariables=[=,&action]{
        const auto* variables=variablesInScope(action,scope);
        QStringList names;
        for(const auto& variable:*variables)names.append(variable.name);
        const bool addInput=scope.isEmpty() && !names.contains("quicker_in_param");
        if(addInput)names.append("quicker_in_param");
        if(!invoke)static_cast<OperationCombo*>(mode)->setVariables(names,variables->size()<500);
        for(const auto& field:dataModuleFields(type)){
            auto* widget=fields.value(field.key);
            if(field.kind==ModuleFieldKind::Output){
                static_cast<OperationCombo*>(widget)->setOutputVariables(*variables);
            }else if(qobject_cast<QLineEdit*>(widget)){
                auto* picker=dialog->findChild<QComboBox*>("operationPick_"+field.key);
                static_cast<OperationCombo*>(picker)->setInputVariables(*variables,addInput);
            }
        }
    };
    const auto createVariable=[=,&action](VariableType type) -> QString {
        Variable prototype;
        prototype.type=type;
        if(!editVariableDialog(dialog,action,scope,-1,&prototype))return {};
        syncVariables();
        return variablesInScope(action,scope)->last().name;
    };
    if(!invoke)static_cast<OperationCombo*>(mode)->createVariable=[createVariable]{return createVariable(VariableType::Text);};
    const auto hint=[](const QString& text) {
        auto* label=new QLabel(text);
        label->setObjectName("wsHint");
        label->setWordWrap(true);
        return label;
    };
    QMap<QString,QWidget*> rows;
    auto* selectorHint=hint(QString());
    for(const auto& field:dataModuleFields(result.type)){
        const auto key=field.key;
        auto* widget=fields.value(key);
        widget->setAccessibleName(field.label);
        auto* label=new QLabel(key=="operation" ? QStringLiteral("类型") : field.label);
        label->setMinimumWidth(112);
        label->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        label->setBuddy(widget);
        auto* row=new QWidget;
        rows.insert(key,row);
        auto* box=new QVBoxLayout(row);
        box->setContentsMargins(0,0,0,0);
        box->setSpacing(3);
        auto* line=new QHBoxLayout;
        line->setSpacing(5);
        if(invoke && key=="operation"){
            line->addWidget(widget);
            line->addStretch();
        }else line->addWidget(widget,1);
        box->addLayout(line);
        if(field.kind==ModuleFieldKind::Output){
            widget->setMaximumWidth(260);
            static_cast<OperationCombo*>(widget)->createVariable=[createVariable,key]{
                return createVariable(key=="isSuccess" ? VariableType::Boolean :
                                      key=="count" ? VariableType::Integer : VariableType::Text);
            };
            const auto description=key=="isSuccess" ? QStringLiteral("步骤是否成功完成") :
                                   key=="count" ? QStringLiteral("正在运行的实例数") :
                                   key=="actionName" ? QStringLiteral("运行的动作名称") :
                                   key=="result" ? QStringLiteral("被调用动作的输出") :
                                   key=="actionTitle" ? QStringLiteral("指定动作的标题") :
                                   key=="actionIcon" ? QStringLiteral("图标文件路径或图标文本") :
                                   QStringLiteral("步骤执行出错时的消息");
            line->addWidget(hint(description),1);
            outputs->addRow(label,row);
            QObject::connect(static_cast<QComboBox*>(widget),&QComboBox::currentIndexChanged,footer.error,&QLabel::hide);
            continue;
        }
        if(auto* check=qobject_cast<QCheckBox*>(widget)){
            label->clear();
            check->setText(field.label);
            if(key=="wait")box->addWidget(hint(QStringLiteral("等待目标动作执行结束后再继续。需要读取动作输出时请勾选。")));
            if(key=="debug")box->addWidget(hint(QStringLiteral("以调试模式运行目标动作并保存调试日志。")));
            if(key=="silent")box->addWidget(hint(QStringLiteral("停止目标动作时隐藏提示。")));
            if(key=="customOnly")box->addWidget(hint(QStringLiteral("不显示编辑、复制等菜单。")));
            if(key=="stopIfFail")box->addWidget(hint(invoke?QStringLiteral("操作失败时停止当前动作的后续步骤。"):QStringLiteral("失败后是否停止动作")));
        } else if(auto* edit=qobject_cast<QLineEdit*>(widget)){
            line->setSpacing(1);
            const auto tool=[&](bool browse){
                auto* button=new QToolButton;
                button->setObjectName((browse ? "operationBrowse_" : "operationExpand_")+key);
                button->setProperty("operationTool",true);
                button->setFixedSize(25,26);
                QPixmap icon(36,36);
                icon.setDevicePixelRatio(2);
                icon.fill(Qt::transparent);
                QPainter painter(&icon);
                painter.setRenderHint(QPainter::Antialiasing);
                const QColor tint("#438fe2");
                if(browse){
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(tint);
                    for(const int x:{3,9,15})painter.drawEllipse(QPointF(x,9),1.55,1.55);
                }else{
                    painter.setPen(QPen(tint,1.2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
                    painter.drawRoundedRect(QRectF(2,2,14,14),1,1);
                    painter.drawLine(5,13,12,6);
                    painter.drawLine(8,6,12,6);
                    painter.drawLine(12,6,12,10);
                }
                painter.end();
                button->setIcon(QIcon(icon));
                button->setToolTip((browse ? QStringLiteral("从列表选择") : QStringLiteral("展开编辑"))+field.label);
                button->setAccessibleName(button->toolTip());
                QObject::connect(button,&QToolButton::clicked,dialog,[=,&document]{
                    editOperationParameter(dialog,edit,field,mode->currentData().toString(),document,browse);
                });
                line->addWidget(button);
            };
            tool(false);
            if(key=="selector" || key=="profile" || key=="pageId")tool(true);
            auto* picker=new OperationCombo(false,edit);
            picker->setObjectName("operationPick_"+key);
            picker->setToolTip(QStringLiteral("选择或创建变量 (Ctrl+F)"));
            picker->setAccessibleName(field.label+QStringLiteral("，选择变量"));
            picker->createVariable=[createVariable]{return createVariable(VariableType::Text);};
            line->addWidget(picker);
            if(key=="selector")box->addWidget(selectorHint);
            if(key=="arguments")box->addWidget(hint(QStringLiteral("传给目标动作的参数，保存在其 quicker_in_param 变量中。")));
            if(key=="position"){
                edit->setPlaceholderText("200,200");
                auto* guide=hint(QStringLiteral("坐标，格式为：left,top"));
                guide->setObjectName("operationPointHint");
                line->insertWidget(1,new OperationPointButton(edit,guide));
                box->addWidget(guide);
            }
            QObject::connect(edit,&QLineEdit::textChanged,footer.error,&QLabel::hide);
        } else if(key=="visibility")widget->setMaximumWidth(250);
        else if(key=="operation")box->addWidget(hint(QStringLiteral("操作类型")));
        general->addRow(label,row);
    }
    syncVariables();
    const auto refresh=[=] {
        const auto method=mode->currentData().toString();
        if(invoke){
            const bool waiting=static_cast<QCheckBox*>(fields.value("wait"))->isChecked();
            for(const auto& field:dataModuleFields(type)){
                auto* section=field.kind==ModuleFieldKind::Output?outputs:general;
                section->setRowVisible(rows.value(field.key),runActionFieldActive(method,field.key,waiting));
            }
            selectorHint->setText(QStringLiteral("填写动作 ID 或唯一名称。名称必须完全匹配，同名时请使用 ID。"));
            footer.error->hide();
            return;
        }
        const bool dynamic=isDynamicOperation(method);
        const bool scene=method=="scene" || method=="lockedScene";
        const auto show=[&](const QString& key,bool on) { general->setRowVisible(rows.value(key),dynamic || on); };
        const bool info=method=="GetActionInfo";
        show("selector",method=="specified" || method=="editAction" || method=="FloatAction" || info);
        show("position",method=="FloatAction");
        selectorHint->setText(info ? QStringLiteral("获取动作信息时只能填写动作 ID。")
                                  : QStringLiteral("填写动作 ID 或唯一名称。同名动作请使用 ID。"));
        outputs->setRowVisible(rows.value("actionTitle"),dynamic || info);
        outputs->setRowVisible(rows.value("actionIcon"),dynamic || info);
        show("input",method=="show" || method=="specified" || method=="current");
        show("visibility",method=="ToggleFloatButtons");
        show("atCursor",method=="panel");
        show("activateWindow",method=="panel");
        show("pageId",method=="page");
        show("profile",scene || method=="circle" || method=="manager" || method=="showDashboardWindow");
        qobject_cast<QLineEdit*>(fields.value("profile"))->setPlaceholderText(scene
            ? QStringLiteral("场景 ID、名称或程序名") : QStringLiteral("留空使用当前场景，也可填写场景 ID、名称或程序名"));
        footer.error->hide();
    };
    QObject::connect(mode,&QComboBox::currentIndexChanged,dialog,refresh);
    if(invoke)QObject::connect(static_cast<QCheckBox*>(fields.value("wait")),&QCheckBox::toggled,dialog,refresh);
    refresh();
    QObject::connect(footer.buttons,&QDialogButtonBox::accepted,dialog,[=,&result,&action] {
        auto next=result;
        next.enabled=!footer.disabled->isChecked();
        next.postDelayMs=delay->value();
        if(invoke){
            for(auto it=fields.cbegin();it!=fields.cend();++it)next.parameters.remove(it.key());
            next.parameters.remove("note");
        }else next.parameters.clear();
        for(auto it=fields.cbegin();it!=fields.cend();++it){
            // A collapsed section does not disable its active fields.
            if(rows.value(it.key())->isHidden())continue;
            const auto value=moduleWidgetValue(it.value());
            if((it.key()=="stopIfFail" && value=="true") ||
               (it.key()!="operation" && qobject_cast<QComboBox*>(it.value()) && value.isEmpty()))continue;
            next.parameters.insert(it.key(),value);
        }
        if(!footer.note->text().isEmpty())next.parameters["note"]=footer.note->text();
        auto issue=validateDataModule(next);
        if(invoke){
            const auto* variables=variablesInScope(action,scope);
            for(const auto& field:dataModuleFields(type)){
                const auto binding=next.parameters.value(field.key);
                if(field.kind!=ModuleFieldKind::Output || binding.isEmpty())continue;
                if(std::none_of(variables->cbegin(),variables->cend(),[&](const auto& var){return var.name==binding;})){
                    issue=QStringLiteral("输出变量未定义：%1").arg(binding);
                    break;
                }
            }
            if(!issue.isEmpty()){
                const bool missing=!rows.value("selector")->isHidden() && next.parameters.value("selector").trimmed().isEmpty();
                dialog->findChild<QToolButton*>(missing?"operationGeneral":"operationOutputs")->setChecked(true);
                fields.value(missing?"selector":"isSuccess")->setFocus();
            }
        }
        if(!issue.isEmpty()){
            footer.error->setText(issue);
            footer.error->show();
            return;
        }
        result=std::move(next);
        dialog->accept();
    });
    const auto area=dialog->screen()->availableGeometry().size();
    dialog->resize(std::min(850,area.width()-36),std::min(invoke?720:563,area.height()-72));
}

void setupConditionDialog(QDialog* dialog,QVBoxLayout* layout,QSpinBox* delay,
                          const Action& action,Step& result,const QString& scope)
{
    dialog->setObjectName("conditionDialog");
    auto* stack=moduleHeader(dialog,layout,QStringLiteral("依据条件执行操作"),
                             QUrl("https://getquicker.net/KC/Help/Doc/if"));
    auto* general=moduleSection(stack,QStringLiteral("常规"),"conditionGeneral");
    auto* other=moduleSection(stack,QStringLiteral("其他"),"conditionOther");
    stack->addStretch();
    auto* source=new ModuleCombo;
    source->setObjectName("conditionSource");
    source->addItem(QStringLiteral("输入条件或表达式"),QString());
    for(const auto& var:action.variables){
        if(var.type!=VariableType::Boolean)continue;
        const auto name=var.name+(var.description.isEmpty()?QString():"   "+var.description);
        source->addItem(name,"{"+var.name+"}");
    }
    source->setCurrentIndex(qMax(0,source->findData(result.value)));
    auto* label=new QLabel(QStringLiteral("如果"));
    label->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
    label->setMinimumWidth(112);
    label->setBuddy(source);
    auto* expression=new QPlainTextEdit(result.value);
    expression->setObjectName("workflowValue");
    expression->setAccessibleName(QStringLiteral("判断条件"));
    expression->setPlaceholderText(QStringLiteral("输入 true、false、{布尔变量} 或 $= {数量} > 0"));
    expression->setFixedHeight(62);
    general->addRow(label,formulaInput(expression,source,action.variables,scope.isEmpty()));
    auto* hint=new QLabel(QStringLiteral("是否符合指定的条件"));
    hint->setObjectName("wsHint");
    general->addRow(QString(),hint);
    const auto footer=moduleFooter(dialog,layout,other,delay,result);
    QObject::connect(source,&QComboBox::currentIndexChanged,footer.error,&QWidget::hide);
    QObject::connect(expression,&QPlainTextEdit::textChanged,footer.error,&QWidget::hide);
    footer.error->hide();
    QObject::connect(footer.buttons,&QDialogButtonBox::accepted,dialog,[=,&result]{
        auto next=result;
        next.value=source->currentIndex()>0?source->currentData().toString():expression->toPlainText().trimmed();
        next.enabled=!footer.disabled->isChecked();
        next.postDelayMs=delay->value();
        if(footer.note->text().isEmpty())next.parameters.remove("note");
        else next.parameters["note"]=footer.note->text();
        const auto message=validateStep(next);
        if(!message.isEmpty()){
            footer.error->setText(message);
            footer.error->show();
            expression->setFocus();
            return;
        }
        result=std::move(next);
        dialog->accept();
    });
    const auto area=dialog->screen()->availableGeometry().size();
    dialog->resize(qMin(820,area.width()-36),qMin(414,area.height()-64));
}

QLabel* flowLabel(const QString& text,QWidget* field,bool output=false)
{
    auto* caption=new QLabel(text+QStringLiteral(" &nbsp;<span style='color:#53bcf5'>")+
                             (output?QStringLiteral("→"):QStringLiteral("←"))+"</span>");
    caption->setTextFormat(Qt::RichText);
    caption->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
    caption->setMinimumWidth(112);
    caption->setBuddy(field);
    return caption;
}

QLabel* flowHint(const QString& text)
{
    auto* widget=new QLabel(text);
    widget->setObjectName("wsHint");
    widget->setWordWrap(true);
    return widget;
}

QComboBox* loopOutput(QFormLayout* outputs,const QVector<Variable>& variables,const QString& binding,
                      const QString& id,const QString& field,const QString& description,bool counter,QLabel* error)
{
    auto* output=new ModuleCombo;
    output->setObjectName(id);
    output->setAccessibleName(field);
    output->addItem(QStringLiteral("不输出"),QString());
    for(const auto& v:variables){
        if(!counter || v.type==VariableType::Integer || v.type==VariableType::Number ||
           v.type==VariableType::Text || v.type==VariableType::Object || v.name==binding){
            output->addItem(formulaVariableIcon(v.type),v.name+"   "+variableTypeLabel(v.type),v.name);
            output->setItemData(output->count()-1,v.description,Qt::ToolTipRole);
        }
    }
    // Preserve stale bindings until the user explicitly chooses a replacement.
    if(!binding.isEmpty() && output->findData(binding)<0){
        output->addItem(binding+QStringLiteral("（未定义）"),binding);
        output->setItemData(output->count()-1,true,Qt::UserRole+1);
    }
    output->setCurrentIndex(qMax(0,output->findData(binding)));
    output->setMaximumWidth(240);
    auto* line=new QHBoxLayout;
    line->setSpacing(8);
    line->addWidget(output,1);
    line->addWidget(flowHint(description),1);
    outputs->addRow(flowLabel(field,output,true),line);
    QObject::connect(output,&QComboBox::currentIndexChanged,error,&QWidget::hide);
    return output;
}

void applyFlowOptions(Step& next,const ModuleFooter& footer,QSpinBox* delay)
{
    next.enabled=!footer.disabled->isChecked();
    next.postDelayMs=delay->value();
    if(footer.note->text().isEmpty())next.parameters.remove("note");
    else next.parameters["note"]=footer.note->text();
}

void setupRepeatDialog(QDialog* dialog,QVBoxLayout* layout,QSpinBox* delay,
                       const Action& action,Step& result,const QString& scope)
{
    dialog->setObjectName("repeatDialog");
    auto* stack=moduleHeader(dialog,layout,QStringLiteral("循环指定的次数，或符合某个条件时中止"),
                             QUrl("https://getquicker.net/KC/Help/Doc/repeat"));
    auto* inputs=moduleSection(stack,QStringLiteral("参数"),"repeatInputs");
    auto* outputs=moduleSection(stack,QStringLiteral("输出"),"repeatOutputs");
    auto* other=moduleSection(stack,QStringLiteral("其他"),"repeatOther");
    stack->addStretch();
    const auto footer=moduleFooter(dialog,layout,other,delay,result);
    struct Parameter {
        QComboBox* selector;
        QPlainTextEdit* editor;
        QString value() const {
            return selector->currentIndex()>0?selector->currentData().toString():editor->toPlainText().trimmed();
        }
    };
    const auto parameter=[&](const QString& title,const QString& name,const QString& initial,
                              const QString& description,bool condition=false){
        auto* selector=new ModuleCombo;
        selector->setObjectName(name+"Source");
        selector->addItem(QStringLiteral("--不使用变量--"),QString());
        for(const auto& var:action.variables){
            if(condition?var.type!=VariableType::Boolean:
                         (var.type!=VariableType::Number && var.type!=VariableType::Integer))continue;
            selector->addItem(var.name+(var.description.isEmpty()?QString():"   "+var.description.simplified()),
                              "{"+var.name+"}");
        }
        selector->setCurrentIndex(qMax(0,selector->findData(initial)));
        auto* edit=new QPlainTextEdit(initial);
        edit->setObjectName(name);
        edit->setAccessibleName(title);
        edit->setFixedHeight(40);
        edit->setTabChangesFocus(true);
        auto* row=new QWidget;
        auto* column=new QVBoxLayout(row);
        column->setSpacing(3);
        column->setContentsMargins(0,0,0,4);
        column->addWidget(formulaInput(edit,selector,action.variables,scope.isEmpty(),
                                     condition?FormulaLayout::StackedCondition:FormulaLayout::StackedNumber));
        column->addWidget(flowHint(description));
        inputs->addRow(flowLabel(title,selector),row);
        QObject::connect(selector,&QComboBox::currentIndexChanged,footer.error,&QWidget::hide);
        QObject::connect(edit,&QPlainTextEdit::textChanged,footer.error,&QWidget::hide);
        return Parameter{selector,edit};
    };
    const auto count=parameter(QStringLiteral("次数"),"workflowValue",result.value,
                               QStringLiteral("重复次数，除非符合条件提前中止。-1 表示无限循环。"));
    const auto stop=parameter(QStringLiteral("中止条件"),"workflowArguments",result.arguments,
                              QStringLiteral("选填。条件满足时停止循环（每次循环开始时检查）。"),true);
    const auto start=parameter(QStringLiteral("计数开始值"),"workflowDirectory",result.workingDirectory,
                               QStringLiteral("计数序号的开始值，通常为 0。"));
    count.editor->setPlaceholderText(QStringLiteral("输入 -1、非负整数或表达式"));
    stop.editor->setPlaceholderText(QStringLiteral("输入布尔值或 $= 表达式"));
    start.editor->setPlaceholderText("0");
    auto* output=loopOutput(outputs,action.variables,result.output,"workflowOutput",QStringLiteral("计数"),
                            QStringLiteral("计数序号，表示第几次循环。"),true,footer.error);
    QObject::connect(footer.buttons,&QDialogButtonBox::accepted,dialog,[=,&result,&action]{
        auto next=result;
        next.value=count.value();
        next.arguments=stop.value();
        next.workingDirectory=start.value();
        next.output=output->currentData().toString();
        applyFlowOptions(next,footer,delay);
        const auto reject=[&](QWidget* field,const QString& message){
            footer.error->setText(message);
            footer.error->show();
            field->setFocus();
        };
        const auto dynamic=[&](const QString& text){
            if(text.startsWith("$=") || text.startsWith("$$") ||
               (text.startsWith('{') && text.endsWith('}')))return true;
            if(scope.isEmpty() && text=="quicker_in_param")return true;
            return std::any_of(action.variables.cbegin(),action.variables.cend(),
                               [&](const Variable& v){return v.name==text;});
        };
        const auto integer=[&](const QString& text,double minimum){
            if(dynamic(text))return true;
            bool ok=false;
            const double n=text.toDouble(&ok);
            return ok && n>=minimum && n<=9007199254740991.0 && std::floor(n)==n;
        };
        if(!integer(next.value,-1))
            return reject(count.editor,QStringLiteral("循环次数需要 -1 或非负整数。"));
        if(!next.workingDirectory.isEmpty() && !integer(next.workingDirectory,-9007199254740991.0))
            return reject(start.editor,QStringLiteral("计数开始值需要整数。"));
        bool ignored=false;
        if(!next.arguments.isEmpty() && !dynamic(next.arguments) && !ExecutionContext::boolean(next.arguments,ignored))
            return reject(stop.editor,QStringLiteral("中止条件需要布尔值、变量或表达式。"));
        if(output->currentData(Qt::UserRole+1).toBool())
            return reject(output,QStringLiteral("计数输出变量已不存在，请重新选择。"));
        const auto message=validateStep(next);
        if(!message.isEmpty())return reject(count.editor,message);
        result=std::move(next);
        dialog->accept();
    });
    const auto area=dialog->screen()->availableGeometry().size();
    dialog->resize(qMin(850,area.width()-36),qMin(650,area.height()-64));
}

void setupEachDialog(QDialog* dialog,QVBoxLayout* layout,QSpinBox* delay,
                     const Action& action,Step& result,const QString& scope)
{
    dialog->setObjectName("eachDialog");
    auto* stack=moduleHeader(dialog,layout,QStringLiteral("对列表的每项执行处理"),
                             QUrl("https://getquicker.net/KC/Help/Doc/each"));
    auto* inputs=moduleSection(stack,QStringLiteral("参数"),"eachInputs");
    auto* outputs=moduleSection(stack,QStringLiteral("输出"),"eachOutputs");
    auto* other=moduleSection(stack,QStringLiteral("其他"),"eachOther");
    stack->addStretch();
    const auto footer=moduleFooter(dialog,layout,other,delay,result,true);
    auto* source=new ModuleCombo;
    source->setObjectName("workflowValueSource");
    source->addItem(QStringLiteral("输入列表表达式或 JSON 数组"),QString());
    for(const auto& v:action.variables){
        if(v.type!=VariableType::List)continue;
        // A bare variable name is also valid. Opening and saving must preserve it.
        const auto value=result.value==v.name?v.name:"{"+v.name+"}";
        source->addItem(formulaVariableIcon(v.type),v.name+(v.description.isEmpty()?QString():"   "+v.description.simplified()),value);
        source->setItemData(source->count()-1,v.description,Qt::ToolTipRole);
    }
    source->setCurrentIndex(qMax(0,source->findData(result.value)));
    auto* edit=new QPlainTextEdit(result.value);
    edit->setObjectName("workflowValue");
    edit->setAccessibleName(QStringLiteral("列表"));
    edit->setPlaceholderText(QStringLiteral("例如 $= [1,2,3] 或 json:[\"甲\",\"乙\"]"));
    edit->setFixedHeight(58);
    edit->setTabChangesFocus(true);
    auto* input=formulaInput(edit,source,action.variables,scope.isEmpty(),FormulaLayout::StackedList);
    inputs->addRow(flowLabel(QStringLiteral("列表"),source),input);
    inputs->addRow(QString(),flowHint(QStringLiteral("要处理的列表")));
    auto* threaded=new ModuleCheckBox;
    threaded->setObjectName("parameter_useThreads");
    threaded->setText(QStringLiteral("使用多线程"));
    threaded->setChecked(result.parameters.value("useThreads")=="true");
    inputs->addRow(QString(),threaded);
    auto* isolated=new ModuleCheckBox;
    isolated->setObjectName("parameter_independentContext");
    isolated->setText(QStringLiteral("为线程创建独立上下文"));
    isolated->setChecked(result.parameters.value("independentContext")=="true");
    auto* hint=flowHint({});
    hint->setAccessibleName(QStringLiteral("多线程说明"));
    inputs->addRow(QString(),isolated);
    inputs->addRow(QString(),hint);
    const auto refresh=[=]{
        inputs->setRowVisible(isolated,threaded->isChecked());
        if(!threaded->isChecked())hint->setText(QStringLiteral("通常无需勾选。请先阅读帮助，了解并发执行的影响。"));
        else if(isolated->isChecked())hint->setText(QStringLiteral("每隔 50 毫秒启动一项。各线程独立读写项、计数和普通变量，修改原列表和词典的内容仍会共享。"));
        else hint->setText(QStringLiteral("每隔 50 毫秒启动一项。下一项会覆盖共享的项和计数，需要保留时请使用独立上下文。"));
        footer.error->hide();
    };
    QObject::connect(threaded,&QCheckBox::toggled,dialog,refresh);
    QObject::connect(isolated,&QCheckBox::toggled,dialog,refresh);
    refresh();
    QObject::connect(source,&QComboBox::currentIndexChanged,footer.error,&QWidget::hide);
    QObject::connect(edit,&QPlainTextEdit::textChanged,footer.error,&QWidget::hide);
    auto* item=loopOutput(outputs,action.variables,result.output,"workflowOutput",QStringLiteral("项"),
                          QStringLiteral("本次循环的列表元素。可在子步骤中读取或处理。"),false,footer.error);
    auto* index=loopOutput(outputs,action.variables,result.secondaryOutput,"workflowIndexOutput",QStringLiteral("计数"),
                           QStringLiteral("当前项在列表中的序号，从 0 开始。"),true,footer.error);
    QObject::connect(footer.buttons,&QDialogButtonBox::accepted,dialog,[=,&result,&action]{
        auto next=result;
        next.value=source->currentIndex()>0?source->currentData().toString():edit->toPlainText().trimmed();
        next.output=item->currentData().toString();
        next.secondaryOutput=index->currentData().toString();
        if(threaded->isChecked())next.parameters["useThreads"]="true";
        else next.parameters.remove("useThreads");
        if(threaded->isChecked() && isolated->isChecked())next.parameters["independentContext"]="true";
        else next.parameters.remove("independentContext");
        applyFlowOptions(next,footer,delay);
        const auto reject=[&](QWidget* field,const QString& message){
            footer.error->setText(message);
            footer.error->show();
            field->setFocus();
        };
        if(next.value.isEmpty())return reject(edit,QStringLiteral("请选择列表变量或填写列表表达式。"));
        if(next.value.startsWith("json:")){
            const auto json=QJsonDocument::fromJson(next.value.mid(5).toUtf8());
            if(!json.isArray())return reject(edit,QStringLiteral("json: 后需要有效的 JSON 数组。"));
        }else if(!next.value.startsWith("$=") && !next.value.startsWith("$$") &&
                 !(next.value.startsWith('{') && next.value.endsWith('}'))){
            const auto match=std::find_if(action.variables.cbegin(),action.variables.cend(),
                                          [&](const auto& v){return v.name==next.value;});
            if(match==action.variables.cend() || (match->type!=VariableType::List && match->type!=VariableType::Object))
                return reject(edit,QStringLiteral("需要列表变量、表达式或 JSON 数组。"));
        }
        for(auto* output:{item,index}){
            if(output->currentData(Qt::UserRole+1).toBool())
                return reject(output,output->accessibleName()+QStringLiteral("输出变量已不存在，请重新选择。"));
        }
        const auto message=validateStep(next);
        if(!message.isEmpty())return reject(index,message);
        result=std::move(next);
        dialog->accept();
    });
    const auto area=dialog->screen()->availableGeometry().size();
    dialog->resize(qMin(850,area.width()-36),qMin(585,area.height()-64));
}

void setupGroupDialog(QDialog* dialog,QVBoxLayout* layout,QSpinBox* delay,
                      Action& action,Step& result,const QString& scope)
{
    dialog->setObjectName("groupDialog");
    dialog->setWindowIcon(ModuleToolbox::moduleIcon(result.type));
    auto* stack=moduleHeader(dialog,layout,QStringLiteral("一组有关的模块（方便整体禁用、删除等）"),
                            QUrl("https://getquicker.net/KC/Help/Doc/group"));
    const auto area=dialog->screen()->availableGeometry().size();
    const bool compact=area.height()<650;
    if(compact){
        stack->setSpacing(4);
        stack->setContentsMargins(12,4,8,4);
    }
    auto* general=moduleSection(stack,QStringLiteral("常规"),"groupGeneral");
    general->setVerticalSpacing(compact?5:10);
    stack->addSpacing(compact?3:20);
    auto* outputs=moduleSection(stack,QStringLiteral("输出到变量"),"groupOutputs");
    outputs->setVerticalSpacing(compact?4:6);
    stack->addSpacing(compact?3:16);
    auto* other=moduleSection(stack,QStringLiteral("其它"),"groupOther");
    stack->addStretch();
    const auto footer=moduleFooter(dialog,layout,other,delay,result);
    footer.note->setMinimumHeight(28);
    delay->setMaximumWidth(84);
    if(area.width()>700)footer.disabled->parentWidget()->layout()->setContentsMargins(150,13,18,13);
    else footer.disabled->parentWidget()->layout()->setContentsMargins(12,8,12,8);

    const auto option=[general,compact](const QString& id,const QString& title,const QString& hint,bool checked){
        auto* check=new ModuleCheckBox;
        check->setObjectName(id);
        check->setText(title);
        check->setAccessibleName(title);
        check->setAccessibleDescription(hint);
        check->setChecked(checked);
        auto* column=new QVBoxLayout;
        column->setSpacing(compact?1:3);
        column->addWidget(check,0,Qt::AlignLeft);
        column->addWidget(flowHint(hint));
        auto* indent=new QLabel;
        indent->setMinimumWidth(112);
        general->addRow(indent,column);
        return check;
    };
    auto* ignore=option("groupIgnoreErrors",QStringLiteral("忽略错误"),
        QStringLiteral("忽略内部步骤的错误，继续执行后续代码"),result.parameters.value("ignoreErrors")=="true");
    auto* skip=option("groupSkipDebugOutput",QStringLiteral("调试运行时不输出调试内容"),
        QStringLiteral("用以减少不必要的调试输出"),result.parameters.value("skipDebugOutput")=="true");
    const auto mode=result.parameters.value("executionMode","sequential");
    auto* threads=option("parameter_useThreads",QStringLiteral("使用多线程"),
        QStringLiteral("⚠ 通常不要选择！请阅读文档详细了解后再使用。"),mode=="parallel" || mode=="waitAny");
    auto* any=option("parameter_waitAny",QStringLiteral("多线程使用WaitAny模式"),
        QStringLiteral("任意一个线程结束即可。"),mode=="waitAny");
    QObject::connect(any,&QCheckBox::toggled,dialog,[threads](bool on){if(on)threads->setChecked(true);});
    QObject::connect(threads,&QCheckBox::toggled,dialog,[any](bool on){if(!on)any->setChecked(false);});

    const auto successHint=QStringLiteral("内部步骤是否运行成功");
    const auto output=[&](const QString& key,const QString& title,const QString& hint){
        auto* box=new OperationCombo(true);
        box->setObjectName("parameter_"+key);
        box->setAccessibleName(title);
        box->setMaximumWidth(260);
        box->setMinimumHeight(28);
        box->addItem("-",QString());
        const auto binding=result.parameters.value(key);
        box->setOutputVariables(*variablesInScope(action,scope));
        if(!binding.isEmpty() && box->findData(binding)<0)
            box->addItem(binding+QStringLiteral("（未定义）"),binding);
        box->setCurrentIndex(qMax(0,box->findData(binding)));
        auto* label=new QLabel(title);
        label->setMinimumWidth(112);
        label->setBuddy(box);
        label->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        auto* row=new QHBoxLayout;
        row->setSpacing(13);
        row->addWidget(box,2);
        auto* description=flowHint(hint);
        if(area.width()>=520)description->setMinimumWidth(description->fontMetrics().horizontalAdvance(successHint)+4);
        row->addWidget(description,1);
        outputs->addRow(label,row);
        QObject::connect(box,&QComboBox::currentIndexChanged,footer.error,&QWidget::hide);
        return box;
    };
    auto* success=output("isSuccess",QStringLiteral("是否成功"),successHint);
    auto* message=output("errorMessage",QStringLiteral("错误消息"),{});
    const auto refresh=[success,message,scope,&action]{
        const auto& variables=*variablesInScope(action,scope);
        for(auto* box:{success,message}){
            box->setOutputVariables(variables);
            for(const auto& var:variables)box->setItemIcon(box->findData(var.name),formulaVariableIcon(var.type));
        }
    };
    refresh();
    for(auto* box:{success,message})box->createVariable=[=,&action]()->QString{
        Variable prototype;
        prototype.type=box==success?VariableType::Boolean:VariableType::Text;
        if(!editVariableDialog(dialog,action,scope,-1,&prototype))return {};
        refresh();
        return variablesInScope(action,scope)->last().name;
    };
    QObject::connect(footer.buttons,&QDialogButtonBox::accepted,dialog,[=,&action,&result]{
        auto next=result;
        applyFlowOptions(next,footer,delay);
        next.parameters["ignoreErrors"]=ignore->isChecked()?"true":"false";
        next.parameters["skipDebugOutput"]=skip->isChecked()?"true":"false";
        if(threads->isChecked())next.parameters["executionMode"]=any->isChecked()?"waitAny":"parallel";
        else next.parameters.remove("executionMode");
        const auto* vars=variablesInScope(action,scope);
        QString error;
        OperationCombo* focus=message;
        for(auto* box:{success,message}){
            const auto key=box==success?"isSuccess":"errorMessage";
            const auto name=box->currentData().toString();
            if(name.isEmpty())next.parameters.remove(key);
            else if(std::none_of(vars->cbegin(),vars->cend(),[&](const auto& var){return var.name==name;})){
                error=QStringLiteral("输出变量未定义：%1").arg(name);
                focus=box;
                break;
            }else next.parameters[key]=name;
        }
        auto checked=next;
        checked.enabled=true;
        if(error.isEmpty())error=validateStep(checked);
        if(!error.isEmpty()){
            dialog->findChild<QToolButton*>("groupOutputs")->setChecked(true);
            footer.error->setText(error);
            footer.error->show();
            focus->setFocus();
            return;
        }
        result=std::move(next);
        dialog->accept();
    });
    dialog->resize(qMin(850,area.width()-36),qMin(585,area.height()-48));
}

void setupAssignmentDialog(QDialog* dialog,QVBoxLayout* layout,QSpinBox* delay,
                           Action& action,Step& result,const QString& scope)
{
    dialog->setObjectName("assignmentDialog");
    dialog->setWindowIcon(ModuleToolbox::moduleIcon(result.type));
    auto* stack=moduleHeader(dialog,layout,QStringLiteral("为变量赋值。"),
                             QUrl("https://getquicker.net/KC/Help/Doc/assign"));
    auto* general=moduleSection(stack,QStringLiteral("常规"),"assignmentGeneral");
    stack->addSpacing(9);
    auto* outputs=moduleSection(stack,QStringLiteral("输出到变量"),"assignmentOutputs");
    stack->addSpacing(9);
    auto* other=moduleSection(stack,QStringLiteral("其它"),"assignmentOther");
    stack->addStretch();
    const auto footer=moduleFooter(dialog,layout,other,delay,result);
    if(dialog->screen()->availableSize().width()>620)
        footer.disabled->parentWidget()->layout()->setContentsMargins(150,12,15,12);
    const auto addField=[dialog](QFormLayout* section,const QString& title,QWidget* field,const QString& description){
        auto* label=new QLabel(title);
        label->setMinimumWidth(112);
        label->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        label->setBuddy(field);
        auto* row=new QHBoxLayout;
        row->setSpacing(10);
        row->addWidget(field,1);
        auto* help=new QToolButton;
        help->setObjectName(field->objectName()+"Help");
        help->setText("?");
        help->setAutoRaise(true);
        help->setFixedSize(17,17);
        help->setStyleSheet("QToolButton {border:1px solid #999; border-radius:8px; padding:0; color:#888;} "
                            "QToolButton:hover {color:#356bfa; border-color:#356bfa;}");
        help->setAccessibleName((title.isEmpty()?field->accessibleName():title)+QStringLiteral("帮助"));
        help->setToolTip(description);
        QObject::connect(help,&QToolButton::clicked,dialog,[help,description]{
            QToolTip::showText(help->mapToGlobal(QPoint(0,help->height())),description,help);
        });
        row->addWidget(help);
        if(field->maximumWidth()<QWIDGETSIZE_MAX)row->addStretch();
        section->addRow(label,row);
    };
    auto* value=new QPlainTextEdit(result.value);
    value->setObjectName("workflowValue");
    value->setAccessibleName(QStringLiteral("输入"));
    value->setPlaceholderText(QStringLiteral("文本、{变量}、$= 表达式、$$ 插值或 json: 数据"));
    value->setFixedHeight(51);
    auto* source=new ModuleCombo;
    source->setObjectName("assignSource");
    source->addItem(QStringLiteral("输入内容（值或表达式）"),QString());
    const auto addSource=[source](const Variable& var,const QString& original){
        const auto token=original==var.name?var.name:"{"+var.name+"}";
        const auto title=var.name+(var.description.isEmpty()?QString():"   "+var.description.simplified());
        source->addItem(formulaVariableIcon(var.type),title,token);
        source->setItemData(source->count()-1,variableTypeLabel(var.type)+"  "+title,Qt::ToolTipRole);
    };
    const auto variables=*variablesInScope(action,scope);
    for(const auto& var:variables)addSource(var,result.value);
    if(scope.isEmpty() && std::none_of(variables.cbegin(),variables.cend(),[](const auto& v){return v.name=="quicker_in_param";}))
        addSource({"quicker_in_param",VariableType::Text,{},QStringLiteral("动作参数")},result.value);
    source->setCurrentIndex(qMax(0,source->findData(result.value)));
    auto* input=formulaInput(value,source,variables,scope.isEmpty(),FormulaLayout::InlineText);
    input->setObjectName("assignmentInput");
    input->setAttribute(Qt::WA_StyledBackground);
    const auto updateInput=[input,source,value]{
        input->setFocusProxy(source->currentIndex()>0?static_cast<QWidget*>(source):value);
        const auto border=value->hasFocus() || source->hasFocus()?"#356bfa":"#dedede";
        input->setStyleSheet(QStringLiteral("QWidget#assignmentInput { border:1px solid %1; border-radius:4px; background:white; }").arg(border));
    };
    updateInput();
    QObject::connect(source,&QComboBox::currentIndexChanged,input,updateInput);
    QObject::connect(qApp,&QApplication::focusChanged,input,[=](QWidget* old,QWidget* now){
        if(old==value || old==source || now==value || now==source)updateInput();
    });
    addField(general,QStringLiteral("输入"),input,
             QStringLiteral("选择变量或输入文本、插值、表达式。列表每行一项，词典每行使用 key:value。"));
    auto* stop=new ModuleCheckBox;
    stop->setObjectName("parameter_stopIfFail");
    stop->setText(QStringLiteral("失败后停止"));
    stop->setAccessibleName(stop->text());
    stop->setChecked(result.parameters.value("stopIfFail","true")=="true");
    addField(general,{},stop,QStringLiteral("关闭后，输入求值或类型转换失败会保留原值并继续。"));

    const auto output=[&](const QString& id,const QString& title,const QString& binding,const QString& description){
        auto* box=new OperationCombo(true);
        box->setObjectName(id);
        box->setAccessibleName(title);
        box->setMaximumWidth(266);
        box->setMinimumHeight(28);
        box->addItem("-",QString());
        box->setOutputVariables(variables);
        if(!binding.isEmpty() && box->findData(binding)<0)
            box->addItem(binding+QStringLiteral("（未定义）"),binding);
        box->setCurrentIndex(qMax(0,box->findData(binding)));
        addField(outputs,title,box,description);
        QObject::connect(box,&QComboBox::currentIndexChanged,footer.error,&QWidget::hide);
        return box;
    };
    auto* success=output("parameter_isSuccess",QStringLiteral("是否成功"),result.parameters.value("isSuccess"),
                         QStringLiteral("赋值成功时输出 true，失败后继续时输出 false。"));
    auto* target=output("workflowOutput",QStringLiteral("输出"),result.output,
                        QStringLiteral("按目标变量类型转换并写入值。列表和词典赋值后可独立修改。"));
    auto* message=output("parameter_errorMessage",QStringLiteral("错误消息"),result.parameters.value("errorMessage"),
                         QStringLiteral("失败后继续时输出错误原因，成功时清空。"));
    const QList<OperationCombo*> boxes{success,target,message};
    const auto decorate=[boxes](const Variable& var){
        for(auto* box:boxes){
            const auto index=box->findData(var.name);
            box->setItemText(index,var.name);
            box->setItemIcon(index,formulaVariableIcon(var.type));
        }
    };
    for(const auto& var:variables)decorate(var);
    for(auto* box:boxes)box->createVariable=[=,&action]()->QString{
        Variable prototype;
        prototype.type=box==success?VariableType::Boolean:VariableType::Text;
        if(!editVariableDialog(dialog,action,scope,-1,&prototype))return {};
        const auto* current=variablesInScope(action,scope);
        const auto& added=current->last();
        for(auto* output:boxes)output->setOutputVariables(*current);
        decorate(added);
        if(added.name!="quicker_in_param" || !scope.isEmpty()){
            addSource(added,{});
            auto* more=input->findChild<QToolButton*>("workflowValueMore");
            appendFormulaVariable(more->menu(),value,added,true);
            more->setEnabled(true);
        }
        return added.name;
    };
    QObject::connect(footer.buttons,&QDialogButtonBox::accepted,dialog,[=,&action,&result]{
        auto next=result;
        next.value=source->currentIndex()>0?source->currentData().toString():value->toPlainText();
        next.output=target->currentData().toString();
        next.parameters["stopIfFail"]=stop->isChecked()?"true":"false";
        for(const auto* box:{success,message}){
            const auto key=box==success?"isSuccess":"errorMessage";
            const auto name=box->currentData().toString();
            if(name.isEmpty())next.parameters.remove(key);
            else next.parameters[key]=name;
        }
        applyFlowOptions(next,footer,delay);
        auto error=validateStep(next);
        const auto* vars=variablesInScope(action,scope);
        for(auto* box:boxes){
            const auto name=box->currentData().toString();
            if(name.isEmpty() || !error.isEmpty())continue;
            if(std::none_of(vars->cbegin(),vars->cend(),[&](const auto& v){return v.name==name;}))
                error=QStringLiteral("输出变量未定义：%1").arg(name);
        }
        if(!error.isEmpty()){
            dialog->findChild<QToolButton*>("assignmentOutputs")->setChecked(true);
            footer.error->setText(error);
            footer.error->show();
            target->setFocus();
            return;
        }
        result=std::move(next);
        dialog->accept();
    });
    const auto area=dialog->screen()->availableGeometry().size();
    dialog->resize(qMin(865,area.width()-36),qMin(520,area.height()-64));
}

void styleFlowDialog(QDialog* dialog)
{
    dialog->setProperty("flowSections",true);
    dialog->setStyleSheet(dialog->styleSheet()+QStringLiteral(R"(
        QDialog[flowSections="true"] QGroupBox { border:1px solid #d5e0ea; border-radius:4px; margin-top:9px; color:#798491; font-weight:600; }
        QDialog[flowSections="true"] QGroupBox::title { subcontrol-origin:margin; left:8px; padding:0 5px; background:white; }
        QDialog[flowSections="true"] QScrollArea { border:none; }
        QDialog[flowSections="true"] QWidget#wsFooter { background:white; border:none; }
        QDialog[flowSections="true"] QPushButton#wsSave { color:#183653; border:1px solid #3796ee; background:#e9f5ff; min-width:74px; }
        QDialog[flowSections="true"] QPushButton#wsSave:hover { background:#d7edff; }
        QDialog[flowSections="true"] QPushButton#flowCancel { border:1px solid #3796ee; min-width:60px; background:white; }
        QDialog[flowSections="true"] QPushButton#flowCancel:hover { background:#edf7ff; }
        QDialog[flowSections="true"] QComboBox { background:#f6f7f8; padding:4px 24px 4px 8px; border-color:#bac3ce; }
    )"));
}

QFormLayout* flowSection(QVBoxLayout* stack,const QString& name,const QString& title)
{
    auto* group=new QGroupBox(title);
    group->setObjectName(name);
    auto* form=new QFormLayout(group);
    form->setContentsMargins(12,19,16,10);
    form->setLabelAlignment(Qt::AlignRight|Qt::AlignVCenter);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setHorizontalSpacing(8);
    form->setVerticalSpacing(6);
    stack->addWidget(group);
    return form;
}

void setupFlowControlDialog(QDialog* dialog,QVBoxLayout* layout,QSpinBox* delay,
                            const Action& action,Step& result,const QString& scope)
{
    const bool stop=result.type==StepType::Return;
    const bool leave=result.type==StepType::Break;
    dialog->setObjectName("flowControlDialog");
    dialog->setWindowIcon(ModuleToolbox::moduleIcon(result.type));
    const auto description=stop?QStringLiteral("停止动作或从子程序中返回"):
                           leave?QStringLiteral("跳出循环（“每个”或“重复”模块）"):
                                 QStringLiteral("跳过后续步骤（循环内部），开始下一次循环。在循环内部使用。");
    const auto id=stop?"stop":leave?"break":"continue";
    auto* stack=moduleHeader(dialog,layout,description,
                             QUrl(QStringLiteral("https://getquicker.net/KC/Help/Doc/")+id));
    styleFlowDialog(dialog);
    auto* general=stop?flowSection(stack,"flowParameters",QStringLiteral("参数")):nullptr;
    auto* other=flowSection(stack,"flowOther",QStringLiteral("其他"));
    stack->addStretch();
    const auto footer=moduleFooter(dialog,layout,other,delay,result,true);
    std::function<void(Step&)> collect;
    if(stop){
        auto* operation=new ModuleCombo;
        operation->setObjectName("returnOperation");
        operation->setMaximumWidth(350);
        operation->addItem(QStringLiteral("默认：停止动作或从子程序返回"),"default");
        operation->addItem(QStringLiteral("停止动作（包括整个调用链）"),"action");
        operation->setCurrentIndex(qMax(0,operation->findData(result.parameters.value("operation","default"))));
        general->addRow(flowLabel(QStringLiteral("操作类型"),operation),operation);
        auto* mark=new ModuleCheckBox;
        mark->setText(QStringLiteral("标记为出错"));
        mark->setObjectName("returnMarkError");
        mark->setChecked(result.parameters.value("markError")=="true");
        general->addRow(QString(),mark);
        general->addRow(QString(),flowHint(QStringLiteral("用作子程序或被其他动作调用时，返回错误状态。")));
        auto* selector=new ModuleCombo;
        selector->setObjectName("returnSource");
        selector->addItem(QStringLiteral("--不使用变量--"),QString());
        auto variables=action.variables;
        if(scope.isEmpty() && std::none_of(variables.cbegin(),variables.cend(),[](const auto& v){return v.name=="quicker_in_param";}))
            variables.append({"quicker_in_param",VariableType::Text,{},QStringLiteral("动作参数")});
        for(const auto& v:variables){
            const auto value=result.value==v.name?v.name:"{"+v.name+"}";
            selector->addItem(v.name+(v.description.isEmpty()?QString():"   "+v.description.simplified()),value);
        }
        selector->setCurrentIndex(qMax(0,selector->findData(result.value)));
        auto* value=new QPlainTextEdit(result.value);
        value->setObjectName("workflowValue");
        value->setAccessibleName(QStringLiteral("返回值"));
        value->setFixedHeight(78);
        value->setPlaceholderText(QStringLiteral("文本、{变量}、$$ 插值或 $= 表达式"));
        auto* input=formulaInput(value,selector,variables,scope.isEmpty(),FormulaLayout::StackedText);
        general->addRow(flowLabel(QStringLiteral("返回值"),selector),input);
        auto* hint=flowHint({});
        general->addRow(QString(),hint);
        const auto refresh=[=]{
            if(mark->isChecked())hint->setText(QStringLiteral("使用返回值作为错误消息。"));
            else if(!scope.isEmpty() && operation->currentData()=="default")
                hint->setText(QStringLiteral("返回当前子程序的调用方。使用子程序输出变量传回数据。"));
            else hint->setText(QStringLiteral("被其他动作调用时，返回的动作结果。"));
        };
        QObject::connect(mark,&QCheckBox::toggled,dialog,refresh);
        QObject::connect(operation,&QComboBox::currentIndexChanged,dialog,refresh);
        refresh();
        collect=[=](Step& next){
            next.parameters["operation"]=operation->currentData().toString();
            next.parameters["markError"]=mark->isChecked()?"true":"false";
            next.value=selector->currentIndex()>0?selector->currentData().toString():value->toPlainText();
        };
    }
    QObject::connect(footer.buttons,&QDialogButtonBox::accepted,dialog,[=,&result]{
        auto next=result;
        if(collect)collect(next);
        applyFlowOptions(next,footer,delay);
        const auto error=validateStep(next);
        if(!error.isEmpty()){
            footer.error->setText(error);
            footer.error->show();
            return;
        }
        result=std::move(next);
        dialog->accept();
    });
    const auto area=dialog->screen()->availableGeometry().size();
    dialog->resize(qMin(850,area.width()-36),qMin(stop?478:202,area.height()-64));
}

class CallParameters final : public QObject {
public:
    CallParameters(QDialog* dialog,QVBoxLayout* layout,QSpinBox* delay,Action& action,
                   Step& result,const QString& scope)
        : QObject(dialog),dialog_(dialog),delay_(delay),action_(action),result_(result),scope_(scope)
    {
        dialog->setObjectName("callDialog");
        dialog->setWindowIcon(ModuleToolbox::moduleIcon(result.type));
        choice_=new ModuleCombo;
        choice_->setObjectName("workflowChoice");
        choice_->setAccessibleName(QStringLiteral("运行子程序"));
        choice_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        choice_->setMinimumContentsLength(10);
        choice_->setMaximumWidth(365);
        choice_->addItem(QStringLiteral("请选择子程序"),QString());
        for(const auto& sub:action.subprograms){
            if(isPublicTarget(sub.name))choice_->addItem(ModuleToolbox::publicProgramIcon(),sub.name,sub.name);
            else choice_->addItem(sub.name,sub.name);
        }
        if(!result.value.isEmpty() && choice_->findData(result.value)<0)
            choice_->addItem(result.value+QStringLiteral("（未定义）"),result.value);
        choice_->setCurrentIndex(qMax(0,choice_->findData(result.value)));
        auto* stack=moduleHeader(dialog,layout,QStringLiteral("运行子程序："),
                                 QUrl("https://getquicker.net/KC/Help/Doc/subprogram"),choice_);
        inputs_=moduleSection(stack,QStringLiteral("常规"),"callParameters");
        auto* advanced=moduleSection(stack,QStringLiteral("高级"),"callAdvanced");
        skipDebug_=new ModuleCombo;
        skipDebug_->setObjectName("callSkipDebugOutput");
        skipDebug_->setAccessibleName(QStringLiteral("跳过调试输出"));
        skipDebug_->setMinimumHeight(28);
        skipDebug_->addItem(QStringLiteral("●  否   false"),"false");
        skipDebug_->addItem(QStringLiteral("●  是   true"),"true");
        skipDebug_->setCurrentIndex(result.parameters.value("skipDebugOutput")=="true"?1:0);
        const auto hint=QStringLiteral("调试运行动作时，不输出子程序内部调试信息");
        skipDebug_->setAccessibleDescription(hint);
        auto* debugOptions=new QVBoxLayout;
        debugOptions->setSpacing(2);
        debugOptions->addWidget(skipDebug_);
        debugOptions->addWidget(flowHint(hint));
        auto* debugLabel=new QLabel(skipDebug_->accessibleName());
        debugLabel->setMinimumWidth(112);
        debugLabel->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        debugLabel->setFixedHeight(skipDebug_->minimumHeight());
        debugLabel->setBuddy(skipDebug_);
        advanced->addRow(debugLabel,debugOptions);
        advanced->setAlignment(debugLabel,Qt::AlignTop);
        outputs_=moduleSection(stack,QStringLiteral("输出到变量"),"callOutputs");
        auto* other=moduleSection(stack,QStringLiteral("其它"),"callOther");
        stack->addStretch();
        footer_=moduleFooter(dialog,layout,other,delay,result);
        footer_.note->setMinimumHeight(28);
        delay->setMaximumWidth(84);
        stop_=new ModuleCheckBox;
        stop_->setObjectName("callStopOnError");
        stop_->setText(QStringLiteral("失败后停止"));
        stop_->setChecked(result.parameters.value("stopOnError","true")=="true");
        stop_->setToolTip(QStringLiteral("取消后，失败的子程序不复制普通输出，调用方继续执行。"));
        auto* option=new QVBoxLayout;
        option->setSpacing(1);
        option->addWidget(stop_,0,Qt::AlignLeft);
        option->addWidget(flowHint(QStringLiteral("子程序运行失败后是否停止动作")));
        auto* indent=new QLabel;
        indent->setMinimumWidth(112);
        inputs_->addRow(indent,option);
        stale_=new ModuleCheckBox;
        stale_->setObjectName("callDiscardStale");
        stale_->hide();
        connect(stale_,&QCheckBox::toggled,footer_.error,&QWidget::hide);
        inputs_->addRow(QString(),stale_);
        success_=addOutput("parameter_isSuccess",QStringLiteral("是否成功"),VariableType::Boolean,
                           QStringLiteral("子程序是否运行成功"),result.parameters.value("isSuccess"));
        drafts_.insert(result.value,{result.inputs,result.outputs});
        connect(choice_,&QComboBox::currentIndexChanged,this,[this]{changeTarget();});
        connect(footer_.buttons,&QDialogButtonBox::accepted,this,[this]{save();});
        changeTarget();
        const auto area=dialog->screen()->availableGeometry().size();
        if(area.height()<600){
            stack->setContentsMargins(10,3,10,3);
            stack->setSpacing(3);
            for(auto* section:{inputs_,advanced,outputs_,other}){
                section->setContentsMargins(8,0,8,4);
                section->setVerticalSpacing(4);
            }
            footer_.disabled->parentWidget()->layout()->setContentsMargins(10,8,10,8);
        }
        dialog->resize(qMin(850,area.width()-36),qMin(615,area.height()-48));
    }

private:
    struct Input {
        ModuleCombo* source;
        QPlainTextEdit* text;
        QToolButton* more;
    };
    struct Draft {
        QMap<QString,QString> inputs,outputs;
        QMap<QString,QString> manual;
        bool discard=false;
    };
    const QVector<Variable>& variables() const {return *variablesInScope(action_,scope_);}

    static void addSource(ModuleCombo* combo,const Variable& variable,const QString& original)
    {
        const auto name=variable.name;
        const auto token=original==name?name:"{"+name+"}";
        const auto title=name+(variable.description.isEmpty()?QString():"   "+variable.description.simplified());
        combo->addItem(formulaVariableIcon(variable.type),title,token);
        combo->setItemData(combo->count()-1,variableTypeLabel(variable.type)+"  "+title,Qt::ToolTipRole);
    }

    static QLabel* label(const QString& name,QWidget* field,bool output)
    {
        const auto title=field->fontMetrics().elidedText(name,Qt::ElideMiddle,92);
        auto* caption=flowLabel(title.toHtmlEscaped(),field,output);
        caption->setToolTip(name);
        if(!output)caption->setAlignment(Qt::AlignRight|Qt::AlignTop);
        return caption;
    }

    void addInput(const Variable& variable,const Draft& draft)
    {
        const auto name=variable.name;
        const auto binding=draft.inputs.value(name);
        auto* source=new ModuleCombo;
        source->setObjectName("subSource_"+name);
        source->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        source->addItem(QStringLiteral("--不使用变量--"),QString());
        auto candidates=variables();
        if(scope_.isEmpty() && std::none_of(candidates.cbegin(),candidates.cend(),[](const auto& v){return v.name=="quicker_in_param";}))
            candidates.append({"quicker_in_param",VariableType::Text,{},QStringLiteral("动作参数")});
        for(const auto& candidate:candidates)addSource(source,candidate,binding);
        source->setCurrentIndex(qMax(0,source->findData(binding)));
        auto* text=new QPlainTextEdit(draft.manual.value(name,source->currentIndex()>0?QString():binding));
        text->setObjectName("subInput_"+name);
        text->setAccessibleName(name);
        text->setFixedHeight(70);
        text->setPlaceholderText(variable.initial);
        auto* row=formulaInput(text,source,candidates,scope_.isEmpty(),FormulaLayout::CallText);
        source->setMaximumWidth(220);
        if(variable.type==VariableType::List || variable.type==VariableType::Dictionary ||
           variable.type==VariableType::Object){
            const auto hint=QStringLiteral("直接传入列表或词典时，修改内容也会影响调用方。需要独立副本时，请先用“赋值”复制到列表或词典变量。");
            for(QWidget* field:QList<QWidget*>{source,text}){
                field->setToolTip(name+QStringLiteral("（")+variableTypeLabel(variable.type)+QStringLiteral("）\n")+hint);
                field->setAccessibleDescription(hint);
            }
        }
        auto* more=row->findChild<QToolButton*>(text->objectName()+"More");
        auto* column=new QVBoxLayout;
        column->setSpacing(2);
        column->addWidget(row);
        if(!variable.description.isEmpty()){
            auto* hint=flowHint(variable.description);
            hint->setTextFormat(Qt::PlainText);
            column->addWidget(hint);
        }
        inputs_->addRow(label(name,source,false),column);
        fields_.insert(name,{source,text,more});
    }

    void refreshOutput(OperationCombo* box)
    {
        box->setOutputVariables(variables());
        for(const auto& var:variables()){
            const auto index=box->findData(var.name);
            box->setItemText(index,var.name);
            box->setItemIcon(index,formulaVariableIcon(var.type));
        }
    }

    OperationCombo* addOutput(const QString& id,const QString& title,VariableType type,
                              const QString& description,const QString& binding)
    {
        auto* box=new OperationCombo(true);
        box->setObjectName(id);
        box->setAccessibleName(title);
        box->setProperty("compactOutput",true);
        box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        box->setFixedWidth(qBound(148,dialog_->screen()->availableGeometry().width()/4,168));
        box->setMinimumHeight(28);
        box->addItem(QStringLiteral("不输出"),QString());
        refreshOutput(box);
        if(!binding.isEmpty() && box->findData(binding)<0)
            box->addItem(binding+QStringLiteral("（未定义）"),binding);
        box->setCurrentIndex(qMax(0,box->findData(binding)));
        auto* line=new QHBoxLayout;
        line->setSpacing(6);
        line->addWidget(box);
        auto* hint=flowHint(description);
        hint->setTextFormat(Qt::PlainText);
        hint->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        line->addWidget(hint,1);
        outputs_->addRow(label(title,box,true),line);
        connect(box,&QComboBox::currentIndexChanged,footer_.error,&QWidget::hide);
        box->createVariable=[this,type]()->QString{
            Variable prototype;
            prototype.type=type;
            if(!editVariableDialog(dialog_,action_,scope_,-1,&prototype))return {};
            const auto added=variables().last();
            refreshOutput(success_);
            for(auto* output:bindings_)refreshOutput(output);
            if(!scope_.isEmpty() || added.name!="quicker_in_param"){
                for(const auto& input:fields_){
                    addSource(input.source,added,{});
                    appendFormulaVariable(input.more->menu(),input.text,added,true);
                    input.more->setEnabled(true);
                }
            }
            return added.name;
        };
        return box;
    }

    void remember()
    {
        auto& draft=drafts_[current_];
        draft.discard=stale_->isChecked();
        for(auto it=fields_.cbegin();it!=fields_.cend();++it){
            const auto& field=it.value();
            const auto name=it.key();
            draft.manual[name]=field.text->toPlainText();
            const auto value=field.source->currentIndex()>0?field.source->currentData().toString():draft.manual[name];
            // An explicit empty string in a saved definition overrides the callee default.
            if(!value.isEmpty() || (result_.value==current_ && result_.inputs.contains(name) && result_.inputs.value(name).isEmpty()))
                draft.inputs.insert(name,value);
            else draft.inputs.remove(name);
        }
        for(auto it=bindings_.cbegin();it!=bindings_.cend();++it){
            const auto value=it.value()->currentData().toString();
            if(value.isEmpty())draft.outputs.remove(it.key());
            else draft.outputs.insert(it.key(),value);
        }
    }

    void changeTarget()
    {
        if(!current_.isEmpty())remember();
        fields_.clear();
        bindings_.clear();
        while(inputs_->rowCount()>2)inputs_->removeRow(2);
        while(outputs_->rowCount()>1)outputs_->removeRow(1);
        footer_.error->hide();
        current_=choice_->currentData().toString();
        choice_->setToolTip(current_);
        const auto& draft=drafts_[current_];
        bool found=false;
        for(const auto& sub:action_.subprograms)if(sub.name==current_){
            found=true;
            for(const auto& variable:sub.variables){
                const auto name=variable.name;
                if(variable.input)addInput(variable,draft);
                if(variable.output)bindings_.insert(name,addOutput("subOutput_"+name,name,variable.type,
                                                                  variable.description,draft.outputs.value(name)));
            }
            break;
        }
        QStringList missing;
        for(auto it=draft.inputs.cbegin();it!=draft.inputs.cend();++it)
            if(!fields_.contains(it.key()))missing<<QStringLiteral("输入 ")+it.key();
        for(auto it=draft.outputs.cbegin();it!=draft.outputs.cend();++it)
            if(!bindings_.contains(it.key()))missing<<QStringLiteral("输出 ")+it.key();
        stale_->setVisible(found && !missing.isEmpty());
        stale_->setText(QStringLiteral("移除已失效的参数映射（%1 项）").arg(missing.size()));
        stale_->setToolTip(missing.join("\n"));
        stale_->setChecked(draft.discard);
    }

    void save()
    {
        const auto invalid=[this](const QString& message,QWidget* field){
            footer_.error->setText(message);
            footer_.error->show();
            if(field!=choice_){
                const auto section=field==stale_?"callParameters":"callOutputs";
                dialog_->findChild<QToolButton*>(section)->setChecked(true);
                dialog_->findChild<QScrollArea*>()->ensureWidgetVisible(field);
            }
            field->setFocus();
        };
        if(current_.isEmpty() || std::none_of(action_.subprograms.cbegin(),action_.subprograms.cend(),
              [this](const auto& sub){return sub.name==current_;}))
            return invalid(QStringLiteral("请选择已定义的子程序。"),choice_);
        if(!stale_->isHidden() && !stale_->isChecked())
            return invalid(QStringLiteral("子程序参数已更改，请确认移除失效的映射。"),stale_);
        remember();
        auto next=result_;
        applyFlowOptions(next,footer_,delay_);
        next.value=current_;
        next.parameters["stopOnError"]=stop_->isChecked()?"true":"false";
        if(skipDebug_->currentIndex()>0 || result_.parameters.contains("skipDebugOutput"))
            next.parameters["skipDebugOutput"]=skipDebug_->currentData().toString();
        const auto status=success_->currentData().toString();
        if(status.isEmpty())next.parameters.remove("isSuccess");
        else next.parameters["isSuccess"]=status;
        const auto& draft=drafts_[current_];
        next.inputs.clear();
        next.outputs.clear();
        for(auto it=draft.inputs.cbegin();it!=draft.inputs.cend();++it)
            if(fields_.contains(it.key()))next.inputs.insert(it.key(),it.value());
        for(auto it=draft.outputs.cbegin();it!=draft.outputs.cend();++it)
            if(bindings_.contains(it.key()))next.outputs.insert(it.key(),it.value());
        auto boxes=bindings_.values();
        boxes.prepend(success_);
        for(auto* box:boxes){
            const auto name=box->currentData().toString();
            if(!name.isEmpty() && std::none_of(variables().cbegin(),variables().cend(),[&](const auto& v){return v.name==name;}))
                return invalid(QStringLiteral("输出变量未定义：%1").arg(name),box);
        }
        auto checked=next;
        checked.enabled=true;
        const auto error=validateStep(checked);
        if(!error.isEmpty())return invalid(error,success_);
        result_=std::move(next);
        dialog_->accept();
    }

    QDialog* dialog_;
    QSpinBox* delay_;
    Action& action_;
    Step& result_;
    QString scope_,current_;
    ModuleCombo *choice_,*skipDebug_;
    ModuleCheckBox *stop_,*stale_;
    OperationCombo* success_;
    QFormLayout *inputs_,*outputs_;
    ModuleFooter footer_;
    QMap<QString,Input> fields_;
    QMap<QString,OperationCombo*> bindings_;
    QMap<QString,Draft> drafts_;
};

class StepDialog:public QDialog {
public:
    Step result;
    StepDialog(const Step& source,Action& action,const Document& document,QWidget* parent,const QString& scope):QDialog(parent),result(source)
    {
        setWindowTitle(stepTypeLabel(source.type));resize(590,430);auto* layout=new QVBoxLayout(this);auto* form=new QFormLayout;
        auto* postDelay=new QSpinBox;postDelay->setObjectName("stepPostDelay");postDelay->setRange(0,60000);postDelay->setSingleStep(50);postDelay->setSuffix(QStringLiteral(" ms"));postDelay->setValue(source.postDelayMs);
        if(source.type==StepType::CallSubprogram){
            delete form;
            new CallParameters(this,layout,postDelay,action,result,scope);
            return;
        }
        if(source.type==StepType::Group){
            delete form;
            setupGroupDialog(this,layout,postDelay,action,result,scope);
            return;
        }
        if(source.type==StepType::Assign){
            delete form;
            setupAssignmentDialog(this,layout,postDelay,action,result,scope);
            return;
        }
        if(isConditional(source.type)){
            delete form;
            setupConditionDialog(this,layout,postDelay,action,result,scope);
            return;
        }
        if(source.type==StepType::Repeat){
            delete form;
            setupRepeatDialog(this,layout,postDelay,action,result,scope);
            return;
        }
        if(source.type==StepType::Each){
            delete form;
            setupEachDialog(this,layout,postDelay,action,result,scope);
            return;
        }
        if(source.type==StepType::Return || source.type==StepType::Break || source.type==StepType::Continue){
            delete form;
            setupFlowControlDialog(this,layout,postDelay,action,result,scope);
            return;
        }
        const bool socketDialog = source.type == StepType::WebSocketClient;
        const bool invoke=source.type==StepType::RunAction;
        const bool state=source.type==StepType::StateStorage;
        const bool grouped=socketDialog || source.type==StepType::SearchControl || invoke || state;
        if (!grouped) form->addRow(QStringLiteral("后续延迟"),postDelay);
        if(isDataModule(source.type)){
            QCheckBox* enabled = nullptr;
            if (!grouped) {
                enabled=new QCheckBox(QStringLiteral("启用此步骤"));enabled->setChecked(source.enabled);form->addRow(enabled);
            }
            QMap<QString,QWidget*> fields;const auto definitions=dataModuleFields(source.type);
            for(const auto& f:definitions){
                auto initial=source.parameters.value(f.key,f.initial);QWidget* widget=nullptr;
                if(source.type==StepType::SelectFile&&!source.parameters.contains("operation")&&source.parameters.value("multiple")=="true"){
                    if(f.key=="operation")initial="openMultiple";
                    if(f.key=="outputList")initial=source.parameters.value("output");
                    if(f.key=="output")initial.clear();
                }
                if(f.kind==ModuleFieldKind::Subprogram){
                    auto* choice=grouped?new ModuleCombo:new QComboBox;
                    const bool ws=source.type==StepType::WebSocketClient;
                    choice->addItem(ws?QStringLiteral("不处理接收消息"):QStringLiteral("请选择含 data 输入的子程序"),QString());
                    for(const auto& sub:action.subprograms)
                        if(ws?acceptsWebSocketMessage(sub):acceptsSseLine(sub))choice->addItem(sub.name,sub.name);
                    if(!ws && choice->count()==1)
                        choice->setItemText(0,QStringLiteral("请先创建含 data 输入的子程序"));
                    if(!initial.isEmpty() && choice->findData(initial)<0)
                        choice->setItemText(0,QStringLiteral("%1 不可用，请重新选择").arg(initial));
                    choice->setCurrentIndex(std::max(0,choice->findData(initial)));
                    choice->setToolTip(ws?QStringLiteral("通过 Data 输入接收文本消息，非空 Response 输出将发回服务器。")
                                         :QStringLiteral("每收到一行就调用一次子程序。data 须为文本或对象输入变量，包含原始行前缀。"));
                    widget=choice;
                }else if(f.kind==ModuleFieldKind::Choice||f.kind==ModuleFieldKind::Variable||f.kind==ModuleFieldKind::Output){
                    QComboBox* choice=nullptr;
                    if((source.type==StepType::SearchControl && f.key=="operation") ||
                       ((invoke || source.type==StepType::SearchControl) && f.kind==ModuleFieldKind::Output))
                        choice=new OperationCombo(f.kind==ModuleFieldKind::Output);
                    else choice=grouped ? new ModuleCombo : new QComboBox;
                    if(f.kind==ModuleFieldKind::Choice){for(const auto& entry:f.choices)choice->addItem(entry.first,entry.second);}
                    else {
                        choice->addItem((invoke || source.type==StepType::SearchControl) ? QStringLiteral("-") : QStringLiteral("不选择"),QString());
                        for (const auto& v : ((invoke || state) ? *variablesInScope(action,scope) : action.variables)) {
                            if (source.type==StepType::HttpRequest && f.key=="imageOutput" && v.type!=VariableType::Object)
                                continue;
                            choice->addItem(v.name,v.name);
                        }
                        if((invoke || state) && !initial.isEmpty() && choice->findData(initial)<0)
                            choice->addItem(initial+QStringLiteral("（未定义）"),initial);
                    }
                    if(source.type==StepType::SearchControl && f.key=="operation")
                        static_cast<OperationCombo*>(choice)->setOperation(initial);
                    else choice->setCurrentIndex(std::max(0,choice->findData(initial)));
                    widget=choice;
                }else if(f.kind==ModuleFieldKind::Boolean){auto* check=grouped?new ModuleCheckBox:new QCheckBox;check->setChecked(initial=="true");widget=check;}
                else if(invoke && f.kind==ModuleFieldKind::Multiline){
                    auto* text=new QLineEdit;text->setMaxLength(65536);text->setText(initial);widget=text;
                }
                else if(f.kind==ModuleFieldKind::Multiline){auto* text=new QPlainTextEdit(initial);text->setMaximumHeight(90);widget=text;}
                else widget=new QLineEdit(initial);
                widget->setObjectName("parameter_"+f.key);fields.insert(f.key,widget);if(!grouped)form->addRow(f.label,widget);
            }
            if(state){
                delete form;
                setupStateStorageDialog(this,layout,postDelay,fields,action,scope,result,document);
                return;
            }
            if(socketDialog){
                delete form;
                setupWebSocketDialog(this,layout,postDelay,fields,action,result);
                return;
            }
            if(source.type==StepType::SearchControl || invoke){
                delete form;
                setupApplicationDialog(this,layout,postDelay,fields,action,scope,result,document);
                return;
            }
            const auto refreshFields=[fields,form,type=source.type]{
                const auto operationKey=type==StepType::ImageProcess?QStringLiteral("type"):QStringLiteral("operation");
                auto* operation=qobject_cast<QComboBox*>(fields.value(operationKey));const auto method=operation?operation->currentData().toString():QString();
                const auto visible=[&](const QString& key,bool show){if(auto* widget=fields.value(key)){widget->setVisible(show);if(auto* label=form->labelForField(widget))label->setVisible(show);}};
                if(type==StepType::ReplaceText){visible("find",method=="single");visible("replacement",method=="single");visible("pairs",method=="batch");
                    const bool regex=qobject_cast<QCheckBox*>(fields.value("regex"))->isChecked();visible("multiline",regex);visible("singleline",regex);}
                if(type==StepType::ProcessText){
                    visible("index",method=="substring"||method=="insert"||method=="remove");visible("length",method=="substring"||method=="remove"||method=="padLeft"||method=="padRight");
                    visible("content",method=="insert"||method=="append"||method=="padLeft"||method=="padRight");
                }
                if(type==StepType::ListOperation){
                    visible("index",method=="get"||method=="insert"||method=="set"||method=="removeAt"||method=="slice");visible("length",method=="slice");
                    visible("value",method=="add"||method=="insert"||method=="set"||method=="removeValue"||method=="indexOf"||method=="filter");
                    visible("list2",method=="concat");visible("pattern",method=="removeRegex"||method=="keepRegex"||method=="filterRegex");
                }
                if(type==StepType::DictionaryOperation){visible("dictionary",method!="fromQuery");visible("key",method=="get"||method=="set"||method=="setText"||method=="remove");
                    visible("value",method=="set"||method=="setText"||method=="fromQuery");visible("ignoreCase",method=="get"||method=="set"||method=="setText"||method=="remove");}
                if(type==StepType::GetDateTime){
                    const auto timeSource=qobject_cast<QComboBox*>(fields.value("source"))->currentData().toString();
                    visible("input",timeSource!="now"&&timeSource!="variable");visible("variable",timeSource=="variable");visible("parseFormat",timeSource=="text");visible("parseCulture",timeSource=="text");
                }
                if(type==StepType::ScreenCapture){
                    const auto source=qobject_cast<QComboBox*>(fields.value("source"));
                    const bool region=source&&source->currentData().toString()=="region";
                    visible("x",region);visible("y",region);visible("width",region);visible("height",region);
                }
                if(type==StepType::ImageBase64){
                    visible("img",method=="imgToBase64");visible("addHeader",method=="imgToBase64");visible("code",method=="imgToBase64");
                    visible("base64",method=="base64ToImg");visible("imgOutput",method=="base64ToImg");
                }
                if(type==StepType::ImageProcess){
                    visible("rotation",method=="Rotate");visible("resizePercent",method=="resize_percent");
                    visible("maxWidth",method=="resize_pixel");visible("maxHeight",method=="resize_pixel");
                    visible("adjustment",method=="Brightness"||method=="Contrast"||method=="Saturation");
                    visible("alpha",method=="Alpha");visible("filterIndex",method=="Filter");
                    visible("flipHorizontal",method=="Flip");visible("filterParams",method=="Filters");
                    visible("iconSize",method=="GenerateIco");visible("iconFilePath",method=="GenerateIco");
                    visible("result",method!="GenerateIco");
                }
                if(type==StepType::ZipArchive){
                    const bool create=method=="create";
                    visible("source",create);visible("zipPath",true);visible("targetPath",!create);
                    visible("includeFolder",create);visible("password",true);visible("comment",create);visible("level",create);
                    visible("overwrite",!create);visible("ignoreOverwriteFailure",!create);visible("showProgress",true);
                    visible("stopIfFail",true);visible("isSuccess",true);visible("result",true);
                }
                if(type==StepType::SelectFileInExplorer){
                    visible("path",true);visible("selectFile",true);visible("isSuccess",true);
                }
                if(type==StepType::SelectFile)visible("outputList",method=="openMultiple");
                if(type==StepType::GetSelectedFiles){
                    const bool setting=method=="set";
                    visible("paths",setting);visible("hWnd",setting);
                    for(const auto* key:{"waitClipboardMs","sortBy","stopIfFail","isSuccess","elapsedMs","output","firstPath","names","firstName"})visible(key,!setting);
                }
                if(type==StepType::TempPath){
                    const auto kind=qobject_cast<QComboBox*>(fields.value("kind"))->currentData().toString();
                    visible("extension",kind=="file");
                }
                if(type==StepType::BuildPath){
                    const auto base=qobject_cast<QComboBox*>(fields.value("base"))->currentData().toString();
                    visible("basePath",base=="custom");
                }
                if(type==StepType::SystemPath){
                    const auto folder=qobject_cast<QComboBox*>(fields.value("folder"))->currentData().toString();
                    visible("envName",folder=="envVar");
                }
                if(type==StepType::RandomValue){
                    const auto mode=qobject_cast<QComboBox*>(fields.value("mode"))->currentData().toString();
                    const auto charset=qobject_cast<QComboBox*>(fields.value("charset"))->currentData().toString();
                    visible("min",mode=="integer"||mode=="decimal");visible("max",mode=="integer"||mode=="decimal");
                    visible("decimals",mode=="decimal");
                    visible("length",mode=="text");visible("charset",mode=="text");
                    visible("customChars",mode=="text"&&charset=="custom");
                    visible("list",mode=="listItem");
                    visible("unique",mode=="integer"||mode=="listItem");
                }
                if(type==StepType::NumberCompare){
                    const bool range=method=="betweenInclusive"||method=="betweenExclusive"||method=="outsideRange";
                    visible("right",!range);visible("min",range);visible("max",range);
                }
                if(type==StepType::NumberConvert){
                    const bool baseConv=method=="baseConvert",chinese=method=="chineseAmount";
                    visible("fromBase",baseConv);visible("toBase",baseConv);visible("uppercase",baseConv);
                    visible("decimals",!baseConv&&!chinese&&method!="integer");
                    visible("roundingMode",!baseConv&&!chinese);
                    const bool fmtNum=method=="format"||method=="integer"||method=="decimal"||method=="percent"||method=="currency";
                    visible("thousands",fmtNum);visible("culture",fmtNum);
                    visible("currencySymbol",method=="currency");
                }
                if(type==StepType::ColorOperation){
                    visible("color2",method=="mix");visible("ratio",method=="mix");
                    visible("amount",method=="lighten"||method=="darken");
                    visible("alpha",method=="setAlpha");
                }
                if(type==StepType::FileOperation){
                    const bool needsDest=method=="copy"||method=="move"||method=="rename";
                    const bool isList=method=="list";
                    const bool isAttrs=method=="setAttributes";
                    const bool isWatch=method=="watch";
                    visible("destination",needsDest);
                    visible("overwrite",needsDest||method=="createFile");
                    visible("recursive",method=="copy"||method=="delete"||isList||isWatch);
                    visible("entryFilter",isList);visible("filter",isList);visible("useRegex",isList);
                    visible("sortBy",isList);visible("descending",isList);
                    visible("attrHidden",isAttrs);visible("attrReadonly",isAttrs);visible("attrSystem",isAttrs);
                    visible("watchTimeoutMs",isWatch);
                    visible("listResult",isList);visible("count",isList||isWatch);
                    visible("lnkArguments",method=="resolveShortcut");visible("lnkWorkDir",method=="resolveShortcut");
                }
                if(type==StepType::WindowOperation){
                    const auto target=qobject_cast<QComboBox*>(fields.value("targetMode"))->currentData().toString();
                    visible("hWnd",target=="handle");
                    visible("windowName",target=="find");visible("classFilter",target=="find");
                    visible("procIdOrName",target=="find");visible("useRegex",target=="find");visible("onlyVisible",target=="find");
                    const bool moveResize=method=="moveResize";
                    visible("x",moveResize);visible("y",moveResize);visible("width",moveResize);visible("height",moveResize);
                    visible("alpha",method=="setAlpha");
                    visible("newTitle",method=="setTitle");
                    const bool msg=method=="sendMessage"||method=="postMessage";
                    visible("message",msg);visible("wParam",msg);visible("lParam",msg);
                    visible("timeoutMs",method=="sendMessage");
                    visible("messageResult",msg);
                    visible("listResult",method=="getChildWindows");
                }
                if(type==StepType::SystemInfo){
                    visible("envName",method=="envGet");
                    const bool isReg=method=="regRead"||method=="regWrite"||method=="regDelete";
                    visible("regRoot",isReg);visible("regPath",isReg);visible("regName",isReg);
                    visible("regType",method=="regWrite");visible("regValue",method=="regWrite");
                    visible("volumeLevel",method=="volumeSet");visible("muteMode",method=="volumeSet");
                }
                if(type==StepType::ClipboardWait){
                    visible("customFormat",method=="getFormat");
                    visible("timeoutMs",method=="waitChange");
                    visible("pollIntervalMs",method=="waitChange");
                }
                if(type==StepType::HttpRequest){
                    const auto httpMethod=qobject_cast<QComboBox*>(fields.value("method"))->currentData().toString();
                    const bool hasBody=httpMethod!="GET"&&httpMethod!="HEAD";
                    visible("contentType",hasBody);visible("body",hasBody);
                    const auto resultType=qobject_cast<QComboBox*>(fields.value("resultType"))->currentData().toString();
                    const bool stream=resultType=="text" && qobject_cast<QCheckBox*>(fields.value("useSse"))->isChecked();
                    visible("useSse",resultType=="text");
                    visible("sseHandler",stream);
                    visible("encoding",resultType=="text" && !stream);
                    visible("jsonResult",resultType=="text");
                    visible("bodyOut",resultType!="image");
                    visible("imageOutput",resultType=="image");
                    if (auto* label=qobject_cast<QLabel*>(form->labelForField(fields.value("bodyOut")))) {
                        label->setObjectName("httpBodyResultLabel");
                        label->setText(resultType=="file" ? QStringLiteral("文本结果（临时文件路径）") : QStringLiteral("文本结果"));
                        label->setMinimumWidth(label->sizeHint().width());
                    }
                    form->invalidate();
                    form->activate();
                    fields.value("imageOutput")->setToolTip(QStringLiteral("选择对象变量，用于后续图片步骤。"));
                    fields.value("bodyOut")->setToolTip(resultType=="file"
                        ? QStringLiteral("临时文件在程序正常退出时清理。需要长期保留时请复制到其他位置。") : QString());
                }
                if(type==StepType::FileTransfer){
                    const bool isDownload=method=="download";
                    visible("overwrite",isDownload);visible("expectedSha256",isDownload);
                    visible("uploadMethod",!isDownload);
                    visible("fieldName",method=="uploadMultipart");visible("extraFields",method=="uploadMultipart");
                }
                if(type==StepType::QrCode){
                    const bool gen=method=="generate";
                    const auto srcType=qobject_cast<QComboBox*>(fields.value("sourceType"))->currentData().toString();
                    visible("text",gen);visible("ecLevel",gen);visible("size",gen);visible("margin",gen);
                    visible("foreground",gen);visible("background",gen);visible("savePath",gen);
                    visible("copyToClipboard",gen);visible("imageOutput",gen);
                    visible("sourceType",!gen);
                    visible("imageSource",!gen&&(srcType=="variable"||srcType=="file"));
                    visible("region",!gen&&srcType=="region");
                }
                if(type==StepType::OcrRecognize){
                    const auto srcType=qobject_cast<QComboBox*>(fields.value("sourceType"))->currentData().toString();
                    visible("imageSource",srcType=="variable"||srcType=="file");
                    visible("region",srcType=="region");
                }
                if(type==StepType::ScreenFind){
                    const auto srcType=qobject_cast<QComboBox*>(fields.value("sourceType"))->currentData().toString();
                    visible("imageSource",srcType=="variable"||srcType=="file");
                    visible("region",srcType=="region");
                    const bool colorOp=method=="findColor"||method=="findMultiColor";
                    visible("color",colorOp);visible("tolerance",colorOp);
                    visible("colorOffsets",method=="findMultiColor");
                    visible("templateSource",method=="findImage");visible("similarity",method=="findImage");
                    visible("scaleMin",method=="findImage");visible("scaleMax",method=="findImage");visible("scaleStep",method=="findImage");
                    const bool textOp=method=="findText";
                    visible("searchText",textOp);visible("useRegex",textOp);visible("ignoreCase",textOp);visible("language",textOp);
                }
                if(type==StepType::ScriptExecute){
                    const auto eng=qobject_cast<QComboBox*>(fields.value("engine"))->currentData().toString();
                    visible("references",eng=="csharp");
                }
                if(type==StepType::BrowserControl){
                    visible("tabMatch",method!="listTabs"&&method!="newTab");
                    visible("url",method=="newTab"||method=="navigate");
                    visible("script",method=="evalJs");
                    visible("savePath",method=="screenshot");
                    visible("imageOutput",method=="screenshot");
                }
                if(type==StepType::OfficeAutomation){
                    const bool isCom=method=="comInvoke";
                    visible("filePath",!isCom);visible("delimiter",!isCom);
                    visible("cellRef",method=="csvGetCell"||method=="csvSetCell");
                    visible("cellValue",method=="csvWrite"||method=="csvSetCell");
                    visible("progId",isCom);visible("comAction",isCom);visible("memberName",isCom);visible("comArgs",isCom);
                }
            };
            for(const auto* comboKey:{"operation","type","source","sourceType","kind","base","folder","mode","charset","targetMode","method","engine","resultType"}){
                if(auto* combo=qobject_cast<QComboBox*>(fields.value(QLatin1String(comboKey))))connect(combo,&QComboBox::currentIndexChanged,this,refreshFields);
            }
            if(auto* stream=qobject_cast<QCheckBox*>(fields.value("useSse")))connect(stream,&QCheckBox::toggled,this,refreshFields);
            if(auto* prompt=qobject_cast<QCheckBox*>(fields.value("prompt")))connect(prompt,&QCheckBox::toggled,this,refreshFields);
            if(auto* regex=qobject_cast<QCheckBox*>(fields.value("regex")))connect(regex,&QCheckBox::toggled,this,refreshFields);refreshFields();
            if(source.type==StepType::UiAutomation){
                auto* pickBtn=new QPushButton(QStringLiteral("🎯 拾取屏幕控件 (UIA)…"));
                pickBtn->setObjectName(QStringLiteral("uiaPickElementButton"));
                pickBtn->setToolTip(QStringLiteral("打开靶心拾取器，鼠标指向目标控件后按 Ctrl+左键 或 F2 自动填充定位参数"));
                form->insertRow(0,QStringLiteral("可视拾取"),pickBtn);
                connect(pickBtn,&QPushButton::clicked,this,[this,fields]{
                    UiElementInfo info;
                    if(UiPickerDialog::pickElement(info,this)){
                        const auto setText=[&](const QString& key,const QString& val){
                            if(auto* le=qobject_cast<QLineEdit*>(fields.value(key)))le->setText(val);
                        };
                        if(!info.windowTitle.isEmpty())setText(QStringLiteral("windowTitle"),info.windowTitle);
                        if(!info.name.isEmpty())setText(QStringLiteral("name"),info.name);
                        if(!info.automationId.isEmpty())setText(QStringLiteral("automationId"),info.automationId);
                        if(!info.className.isEmpty())setText(QStringLiteral("className"),info.className);
                        if(!info.controlType.isEmpty())setText(QStringLiteral("controlType"),info.controlType);
                    }
                });
            }
            auto* content=new QWidget;content->setLayout(form);auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setWidget(content);layout->addWidget(scroll,1);
            auto* hint=new QLabel(QStringLiteral("文本参数支持 {变量}、$$ 插值及 $= 表达式。"));hint->setWordWrap(true);layout->addWidget(hint);
            auto* error=new QLabel;error->setWordWrap(true);layout->addWidget(error);
            auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
            if (source.type==StepType::HttpRequest) {
                auto* handler=qobject_cast<QComboBox*>(fields.value("sseHandler"));
                connect(handler,&QComboBox::currentIndexChanged,error,&QLabel::clear);
                connect(qobject_cast<QCheckBox*>(fields.value("useSse")),&QCheckBox::toggled,error,&QLabel::clear);
                connect(qobject_cast<QComboBox*>(fields.value("resultType")),&QComboBox::currentIndexChanged,error,&QLabel::clear);
                error->setObjectName("httpValidationError");
                buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));
                buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
            }
            connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
            connect(buttons,&QDialogButtonBox::accepted,this,[=,this]{
                auto next=result;next.parameters.clear();next.enabled=enabled->isChecked();next.postDelayMs=postDelay->value();
                for(const auto& f:definitions)next.parameters.insert(f.key,moduleWidgetValue(fields.value(f.key)));
                if(next.type==StepType::HttpRequest){
                    if(next.parameters.value("resultType")!="text")next.parameters["useSse"]="false";
                    if(next.parameters.value("useSse")=="false")next.parameters.remove("sseHandler");
                }
                const auto message=validateDataModule(next);if(!message.isEmpty()){error->setText(message);return;}result=next;accept();
            });resize(650,680);return;
        }
        auto* enabled=new QCheckBox(QStringLiteral("启用此步骤"));enabled->setObjectName("stepEnabled");enabled->setChecked(source.enabled);form->addRow(enabled);
        auto* value=new QPlainTextEdit(source.value);value->setObjectName("workflowValue");value->setMinimumHeight(95);form->addRow(QStringLiteral("输入"),value);
        auto* args=new QLineEdit(source.arguments);args->setObjectName("workflowArguments");form->addRow(QStringLiteral("参数"),args);
        const auto type=source.type;
        auto* directory=new QLineEdit(source.workingDirectory);directory->setObjectName("workflowDirectory");form->addRow(QStringLiteral("工作目录"),directory);
        if (type == StepType::OpenProgram)
            directory->setPlaceholderText(QStringLiteral("留空或填写目录，0 为当前资源管理器目录，1 为程序所在目录"));
        WindowStyleOptions* style=nullptr;
        if(type==StepType::OpenProgram){
            style=new WindowStyleOptions(form);
            style->load(source);
        }
        const auto initialInput=value->toPlainText();
        SendTextOptions* sendText=nullptr;
        if(type==StepType::PasteText){
            sendText=new SendTextOptions;
            sendText->load(source);
            form->addRow(new QLabel,sendText);
            if(auto* label=qobject_cast<QLabel*>(form->labelForField(value)))label->setText(QStringLiteral("要发送的文本"));
            const auto updateHint=[sendText,value]{
                value->setPlaceholderText(sendText->usesClipboard()?QStringLiteral("留空时粘贴剪贴板内容"):
                                                                   QStringLiteral("在这里输入要发送的内容"));
            };
            connect(sendText,&SendTextOptions::changed,this,updateHint);
            updateHint();
        }
        BrowserOptions* browser=nullptr;
        if(type==StepType::OpenUrl){
            browser=new BrowserOptions(form);
            browser->load(source);
        }
        LaunchOptions* activation = nullptr;
        if (type == StepType::OpenProgram || type == StepType::OpenFile) {
            activation = new LaunchOptions;
            activation->load(source);
            form->addRow(activation);
        }
        QPlainTextEdit* fallbackPath = nullptr;
        if (type == StepType::OpenProgram || type == StepType::OpenFile || type == StepType::OpenFolder) {
            fallbackPath=fallbackEditor("workflowFallbackPath",source.parameters.value("fallbackPath"));
            fallbackPath->setPlaceholderText(QStringLiteral("每行一个路径，支持变量"));
            form->addRow(QStringLiteral("备用路径"), fallbackPath);
        }
        auto* output=new QComboBox;output->setObjectName("workflowOutput");output->addItem(QStringLiteral("不输出"),QString());
        for(const auto& variable:action.variables)output->addItem(variable.name,variable.name);
        output->setCurrentIndex(output->findData(source.output));
        form->addRow(QStringLiteral("输出变量"),output);
        auto* choice=new QComboBox;choice->setObjectName("workflowChoice");form->addRow(QStringLiteral("选择"),choice);
        const bool hasOutput=type==StepType::GetClipboard;
        output->setVisible(hasOutput);form->labelForField(output)->setVisible(hasOutput);
        args->setVisible(type==StepType::OpenProgram);form->labelForField(args)->setVisible(args->isVisibleTo(this));
        directory->setVisible(type==StepType::OpenProgram||type==StepType::RunScript);form->labelForField(directory)->setVisible(directory->isVisibleTo(this));
        choice->hide();form->labelForField(choice)->hide();
        if(type==StepType::RunScript){
            for(const auto& pair:{qMakePair(QString("PowerShell"),QString("powershell")),qMakePair(QString("CMD"),QString("cmd")),qMakePair(QString("Python"),QString("python")),qMakePair(QString("JavaScript"),QString("javascript")),qMakePair(QString("VBScript"),QString("vbscript"))})choice->addItem(pair.first,pair.second);
            choice->setCurrentIndex(choice->findData(source.arguments));choice->show();form->labelForField(choice)->show();
        }
        if(type==StepType::LoadPage){
            choice->addItem(QStringLiteral("请选择"),QString());
            for(const auto& page:document.pages)choice->addItem(page.title+" · "+page.id.left(8),page.id);
            choice->setCurrentIndex(choice->findData(source.value));choice->show();form->labelForField(choice)->show();value->hide();form->labelForField(value)->hide();
        }
        const bool noInput=type==StepType::GetClipboard;
        if(noInput){value->hide();form->labelForField(value)->hide();}
        layout->addLayout(form);auto* hint=new QLabel(QStringLiteral("变量输入可写 {变量名}；$$ 开头插入变量；$= 开头计算表达式。"));hint->setWordWrap(true);layout->addWidget(hint);
        auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
        connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
        connect(buttons,&QDialogButtonBox::accepted,this,[=,this]{
            result.postDelayMs=postDelay->value();
            result.value=type==StepType::LoadPage?choice->currentData().toString():value->toPlainText();
            if(sendText){
                if(value->toPlainText()==initialInput)result.value=source.value;
                sendText->save(result);
            }
            result.arguments=type==StepType::RunScript?choice->currentData().toString():args->text();result.workingDirectory=directory->text();
            if (activation) activation->save(result);
            if (browser) browser->save(result);
            if (style) style->save(result);
            if(fallbackPath && fallbackPath->toPlainText()!=QString(result.parameters.value("fallbackPath")).replace("\r\n","\n").replace('\r','\n')){
                const auto paths=fallbackPath->toPlainText();
                if(paths.trimmed().isEmpty())result.parameters.remove("fallbackPath");
                else result.parameters.insert("fallbackPath",paths);
            }
            result.output=hasOutput?output->currentData().toString():QString();result.secondaryOutput.clear();result.enabled=enabled->isChecked();
            accept();
        });
    }
};
}

WorkflowWindow::WorkflowWindow(QWidget* parent):QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("ActionPanel · 组合动作"));resize(1220,800);setMinimumSize(980,650);setObjectName("workflowDesigner");
    setStyleSheet(QStringLiteral("QMainWindow#workflowDesigner { background:#f3f3f3; } QTreeWidget#workflowTree { background:white; border:1px solid #d6d6d6; selection-background-color:#deeeff; selection-color:#1a2433; } QTreeWidget#workflowTree::item { padding:9px 4px; }"));
    auto* root=new QWidget;setCentralWidget(root);auto* layout=new QVBoxLayout(root);layout->setContentsMargins(8,8,8,5);layout->setSpacing(7);
    auto* toolbar=new QHBoxLayout;
    run_=button(QStringLiteral("▶ 运行"),"workflowRun",toolbar);debug_=button(QStringLiteral("调试"),"workflowDebug",toolbar);resume_=button(QStringLiteral("继续"),"workflowContinue",toolbar);step_=button(QStringLiteral("单步"),"workflowStep",toolbar);
    stepOver_=button(QStringLiteral("步过"),"workflowStepOver",toolbar);stepOver_->setToolTip(QStringLiteral("单步跳过当前子程序/块 (F10)"));
    stepOut_=button(QStringLiteral("步出"),"workflowStepOut",toolbar);stepOut_->setToolTip(QStringLiteral("跳出当前子程序/块 (Shift+F11)"));
    runToCursor_=button(QStringLiteral("运行到此"),"workflowRunToCursor",toolbar);runToCursor_->setToolTip(QStringLiteral("继续运行直到选中的步骤"));
    breakpointBtn_=button(QStringLiteral("● 断点"),"workflowToggleBreakpoint",toolbar);breakpointBtn_->setToolTip(QStringLiteral("切换选中步骤的调试断点 (F9)"));
    stop_=button(QStringLiteral("停止"),"workflowStop",toolbar);
    undo_=button(QStringLiteral("撤销"),"workflowUndo",toolbar);redo_=button(QStringLiteral("重做"),"workflowRedo",toolbar);
    debugLogButton_=button(QStringLiteral("调试日志"),"workflowDebugLog",toolbar);debugLogButton_->setEnabled(false);
    connect(debugLogButton_,&QPushButton::clicked,this,[this]{if(!debugLogPath_.isEmpty())QDesktopServices::openUrl(QUrl::fromLocalFile(debugLogPath_));});
    connect(undo_,&QPushButton::clicked,this,&WorkflowWindow::historyBack);connect(redo_,&QPushButton::clicked,this,&WorkflowWindow::historyForward);
    toolbar->addStretch();auto* expand=button(QStringLiteral("全部展开"),"expandWorkflow",toolbar);auto* collapse=button(QStringLiteral("全部折叠"),"collapseWorkflow",toolbar);layout->addLayout(toolbar);
    auto* split=new QSplitter;layout->addWidget(split,1);
    toolbox_=new ModuleToolbox;
    auto* tabs=new QTabWidget;toolTabs_=tabs;tabs->setObjectName("workflowToolTabs");
    tabs->setDocumentMode(true);
    tabs->setIconSize(QSize(22,22));
    tabs->tabBar()->setExpanding(true);
    tabs->tabBar()->setStyleSheet(QStringLiteral(
        "QTabBar::tab{background:white;border-bottom:1px solid #d3d3d3;padding:5px 8px;}"
        "QTabBar::tab:hover{background:#f1f6fc;}"
        "QTabBar::tab:selected{background:#f5f5f5;border-bottom:3px solid #246eb4;padding-bottom:3px;}"));
    const auto addToolPage=[tabs](QWidget* page,const QIcon& icon,const QString& label){
        const auto index=tabs->addTab(page,icon,QString());
        tabs->setTabToolTip(index,label);
        tabs->tabBar()->setAccessibleTabName(index,label);
    };
    addToolPage(toolbox_,ModuleToolbox::toolboxIcon(),QStringLiteral("模块"));
    connect(toolbox_,&ModuleToolbox::moduleActivated,this,[this](StepType type){
        // Rebuilding the list during its double-click signal would invalidate the clicked item.
        QTimer::singleShot(0,this,[this,type,id=actionId_,scope=scope_->currentData()]{
            if(isVisible() && !busy_ && actionId_==id && action() && scope_->currentData()==scope)addModule(type);
        });
    });
    connect(toolbox_,&ModuleToolbox::preferencesError,this,[this](const QString& error){
        statusBar()->showMessage(error);
    });
    auto* subprogramPane=new QWidget;
    subprogramPane->setObjectName("workflowLocalPane");
    subprogramPane->setStyleSheet(QStringLiteral(
        "QWidget#workflowLocalPane{background:white;}"
        "QLabel#localProgramTitle{color:#929292;font-weight:600;font-size:15px;}"
        "QLabel#workflowSubprogramCount{color:#708095;font-size:11px;}"
        "QLineEdit#workflowSubprogramSearch{border:1px solid #aaaeb5;background:white;border-radius:0;padding:4px 6px;}"
        "QLineEdit#workflowSubprogramSearch:focus{border-color:#4389de;}"
        "QListWidget#workflowSubprogramList{border:1px solid #aaaeb5;background:white;outline:none;}"
        "QListWidget#workflowSubprogramList::item{margin:0;padding:0 0 0 4px;border:1px solid transparent;border-radius:0;color:#111;}"
        "QListWidget#workflowSubprogramList::item:hover{background:#f5f6f8;border-color:#d8d8d8;}"
        "QListWidget#workflowSubprogramList::item:selected{background:#e5f2ff;color:#152131;border-color:#c7def6;}"
        "QWidget#workflowLocalPane QPushButton{padding:0;background:white;border:1px solid #669bff;border-radius:0;}"
        "QWidget#workflowLocalPane QPushButton:hover{background:#eef5ff;}"
        "QWidget#workflowLocalPane QPushButton:disabled{border-color:#d3dce6;}"));
    auto* subprogramLayout=new QVBoxLayout(subprogramPane);
    subprogramLayout->setContentsMargins(3,6,4,4);
    subprogramLayout->setSpacing(6);
    auto* localHeading=new QHBoxLayout;
    auto* localTitle=new QLabel(QStringLiteral("动作内子程序"));
    localTitle->setObjectName("localProgramTitle");
    localHeading->addWidget(localTitle);
    auto* localHelp=new QToolButton;
    localHelp->setObjectName("workflowLocalHelp");
    localHelp->setIcon(moduleHelpIcon(font(),true));
    localHelp->setIconSize(QSize(18,18));
    localHelp->setAutoRaise(true);
    localHelp->setToolTip(QStringLiteral("查看动作内子程序使用说明"));
    localHelp->setAccessibleName(localHelp->toolTip());
    localHeading->addWidget(localHelp);
    localHeading->addStretch();
    subprogramCount_=new QLabel;
    subprogramCount_->setObjectName("workflowSubprogramCount");
    subprogramCount_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    localHeading->addWidget(subprogramCount_,1,Qt::AlignRight);
    subprogramLayout->addLayout(localHeading);
    subprogramSearch_=new QLineEdit;
    subprogramSearch_->setObjectName("workflowSubprogramSearch");
    subprogramSearch_->setPlaceholderText(QStringLiteral("筛选子程序…"));
    subprogramSearch_->setAccessibleName(QStringLiteral("筛选动作内子程序"));
    subprogramSearch_->setClearButtonEnabled(true);
    subprogramSearch_->setMinimumHeight(30);
    subprogramLayout->addWidget(subprogramSearch_);
    auto* programs=new SubprogramList;
    subprograms_=programs;
    programs->setObjectName("workflowSubprogramList");
    programs->setAccessibleName(QStringLiteral("动作内子程序"));
    programs->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    programs->setEditTriggers(QAbstractItemView::NoEditTriggers);
    programs->setDragEnabled(true);
    programs->setContextMenuPolicy(Qt::CustomContextMenu);
    programs->setItemDelegate(new SubprogramDelegate(programs));
    programs->setMouseTracking(true);
    programs->setIconSize(QSize(19,19));
    programs->open=[this]{openListedSubprogram();};
    subprogramLayout->addWidget(programs,1);
    auto* subprogramTools=new QHBoxLayout;
    subprogramTools->setSpacing(5);
    const auto tool=[subprogramTools](ProgramTool kind,const char* name,const QString& tip){
        auto* b=button({},name,subprogramTools);
        b->setToolTip(tip);
        b->setAccessibleName(tip);
        b->setIcon(programToolIcon(kind));
        b->setIconSize(QSize(21,21));
        b->setMinimumWidth(26);
        b->setMaximumWidth(46);
        b->setFixedHeight(34);
        b->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        return b;
    };
    createListed_=tool(ProgramTool::Create,"createListedSubprogram",QStringLiteral("创建动作内子程序"));
    browseShared_=tool(ProgramTool::Online,"browseSharedSubprogram",QStringLiteral("查询网络共享子程序（可先复制子程序网址）"));
    importListed_=tool(ProgramTool::Import,"importListedSubprogram",QStringLiteral("从文件导入子程序"));
    cleanListed_=tool(ProgramTool::Clean,"cleanListedSubprogram",QStringLiteral("清理未使用子程序"));
    subprogramTools->addSpacing(4);
    editListed_=tool(ProgramTool::Edit,"openListedSubprogram",QStringLiteral("编辑选中的子程序 (Enter)"));
    deleteListed_=tool(ProgramTool::Remove,"deleteListedSubprogram",QStringLiteral("删除选中的子程序 (Delete)"));
    subprogramLayout->addLayout(subprogramTools);
    addToolPage(subprogramPane,ModuleToolbox::moduleIcon(StepType::CallSubprogram),QStringLiteral("动作内子程序"));
    auto* publicPane=new QWidget;
    publicPane->setObjectName("workflowPublicPane");
    publicPane->setStyleSheet(QStringLiteral(
        "QWidget#workflowPublicPane{background:white;}"
        "QLabel#publicHeading{color:#929292;font-weight:600;font-size:15px;}"
        "QLineEdit#workflowPublicSearch{border:1px solid #aaaeb5;background:white;padding:4px 8px;}"
        "QListWidget#workflowPublicList{border:1px solid #aaaeb5;background:white;outline:none;}"
        "QListWidget#workflowPublicList::item{padding-left:4px;border-bottom:1px solid #f1f1f1;}"
        "QListWidget#workflowPublicList::item:hover{background:#f4f7fa;}"
        "QListWidget#workflowPublicList::item:selected{background:#deeeff;color:#152131;}"
        "QPushButton#createPublicSubprogram{background:white;color:#548aff;border:1px solid #669bff;font-size:21px;}"
        "QPushButton#createPublicSubprogram:hover{background:#eef5ff;}"
        "QPushButton#createPublicSubprogram:disabled{color:#b8bec5;border-color:#b8bec5;}"));
    auto* publicLayout=new QVBoxLayout(publicPane);
    publicLayout->setContentsMargins(3,6,4,4);
    publicLayout->setSpacing(6);
    auto* heading=new QHBoxLayout;
    auto* publicTitle=new QLabel(QStringLiteral("公共子程序"));
    publicTitle->setObjectName("publicHeading");
    heading->addWidget(publicTitle);
    auto* publicHelp=new QToolButton;
    publicHelp->setObjectName("workflowPublicHelp");
    publicHelp->setIcon(moduleHelpIcon(font(),true));
    publicHelp->setIconSize(QSize(18,18));
    publicHelp->setAutoRaise(true);
    publicHelp->setToolTip(QStringLiteral("公共子程序可在当前配置的所有动作中调用。查看子程序使用说明"));
    publicHelp->setAccessibleName(QStringLiteral("公共子程序帮助"));
    heading->addWidget(publicHelp);heading->addStretch();
    publicLayout->addLayout(heading);
    publicSearch_=new QLineEdit;
    publicSearch_->setObjectName("workflowPublicSearch");
    publicSearch_->setAccessibleName(QStringLiteral("筛选公共子程序"));
    publicSearch_->setPlaceholderText(QStringLiteral("筛选…"));
    publicSearch_->setClearButtonEnabled(true);
    publicSearch_->setMinimumHeight(29);
    publicLayout->addWidget(publicSearch_);
    auto* library=new SubprogramList;
    publicList_=library;
    library->setObjectName("workflowPublicList");
    library->setAccessibleName(QStringLiteral("公共子程序"));
    library->setEditTriggers(QAbstractItemView::NoEditTriggers);
    library->setDragEnabled(true);
    library->setContextMenuPolicy(Qt::CustomContextMenu);
    library->setItemDelegate(new SubprogramDelegate(library));
    library->setMouseTracking(true);
    library->setIconSize(QSize(19,19));
    library->open=[this]{
        const auto* item=publicList_->currentItem();
        if(busy_ || !item || !item->isSelected())return;
        const auto index=scope_->findData(item->data(Qt::UserRole));
        if(index>0){scope_->setCurrentIndex(index);tree_->setFocus();}
    };
    publicLayout->addWidget(library,1);
    createPublic_=new QPushButton(QStringLiteral("＋"));
    createPublic_->setFixedSize(47,34);
    createPublic_->setObjectName("createPublicSubprogram");
    createPublic_->setToolTip(QStringLiteral("创建公共子程序"));
    createPublic_->setAccessibleName(createPublic_->toolTip());
    publicLayout->addWidget(createPublic_,0,Qt::AlignLeft);
    addToolPage(publicPane,ModuleToolbox::publicProgramIcon(),QStringLiteral("公共子程序"));
    auto* online=new SubprogramList;
    auto* sharedPane=new SharedProgramPane(online,ModuleToolbox::sharedProgramIcon(),moduleHelpIcon(font(),true));
    auto* webDelegate=new SubprogramDelegate(online);
    webDelegate->website=true;
    online->setItemDelegate(webDelegate);
    online->open=[sharedPane]{sharedPane->openCurrent();};
    addToolPage(sharedPane,ModuleToolbox::sharedProgramIcon(),QStringLiteral("网络共享子程序"));
    split->addWidget(tabs);
    connect(browseShared_,&QPushButton::clicked,this,[tabs,sharedPane]{
        tabs->setCurrentWidget(sharedPane);
        sharedPane->focusSearchFromClipboard();
    });
    for(auto* help:{localHelp,publicHelp})connect(help,&QToolButton::clicked,this,[]{
        QDesktopServices::openUrl(QUrl("https://getquicker.net/KC/Help/Doc/subprogram"));
    });
    connect(publicSearch_,&QLineEdit::textChanged,this,&WorkflowWindow::refreshSubprograms);
    connect(library,&QListWidget::itemDoubleClicked,this,library->open);
    connect(createPublic_,&QPushButton::clicked,this,&WorkflowWindow::addPublicSubprogram);
    connect(library,&QWidget::customContextMenuRequested,this,[this](const QPoint& point){
        auto* item=publicList_->itemAt(point);
        publicList_->setCurrentItem(item);
        showPublicMenu(item?item->data(Qt::UserRole).toString():QString(),publicList_->viewport()->mapToGlobal(point));
    });
    for(const auto key:{Qt::Key_Return,Qt::Key_Enter}){
        auto* open=new QShortcut(QKeySequence(key),library);
        open->setContext(Qt::WidgetWithChildrenShortcut);
        connect(open,&QShortcut::activated,this,library->open);
    }
    auto* removePublic=new QShortcut(QKeySequence::Delete,library);
    removePublic->setContext(Qt::WidgetWithChildrenShortcut);
    connect(removePublic,&QShortcut::activated,this,[this]{
        const auto* item=publicList_->currentItem();
        if(item && item->isSelected())deletePublicSubprogram(item->data(Qt::UserRole).toString());
    });
    connect(subprogramSearch_,&QLineEdit::textChanged,this,&WorkflowWindow::refreshSubprograms);
    connect(subprograms_,&QListWidget::itemDoubleClicked,this,[this]{openListedSubprogram();});
    connect(programs,&QListWidget::itemSelectionChanged,this,&WorkflowWindow::updateSubprogramTools);
    connect(editListed_,&QPushButton::clicked,this,&WorkflowWindow::openListedSubprogram);
    connect(createListed_,&QPushButton::clicked,this,&WorkflowWindow::addSubprogram);
    connect(importListed_,&QPushButton::clicked,this,&WorkflowWindow::importSubprogram);
    connect(cleanListed_,&QPushButton::clicked,this,&WorkflowWindow::cleanSubprograms);
    connect(deleteListed_,&QPushButton::clicked,this,[this]{
        const auto* item=subprograms_->currentItem();
        if(item && item->isSelected())deleteSubprogram(item->data(Qt::UserRole).toString());
    });
    auto* removeListed=new QShortcut(QKeySequence::Delete,programs);
    removeListed->setContext(Qt::WidgetWithChildrenShortcut);
    connect(removeListed,&QShortcut::activated,deleteListed_,&QPushButton::click);
    connect(subprograms_,&QWidget::customContextMenuRequested,this,[this](const QPoint& point){
        const auto* item=subprograms_->itemAt(point);subprograms_->setCurrentRow(item?subprograms_->row(item):-1);
        showSubprogramMenu(item?item->data(Qt::UserRole).toString():QString(),subprograms_->viewport()->mapToGlobal(point));
    });
    auto* middle=new QWidget;auto* center=new QVBoxLayout(middle);center->setContentsMargins(0,0,0,0);
    auto* scopeBar=new QHBoxLayout;scope_=new QComboBox;scope_->setObjectName("workflowScope");scopeBar->addWidget(scope_,1);
    auto* addSub=button(QStringLiteral("＋ 子程序"),"addSubprogram",scopeBar);
    auto* subMenu=button(QStringLiteral("⋯"),"workflowSubprogramMenu",scopeBar);subMenu->setToolTip(QStringLiteral("子程序操作"));
    connect(subMenu,&QPushButton::clicked,this,[this]{showSubprogramMenu();});
    scope_->setContextMenuPolicy(Qt::CustomContextMenu);connect(scope_,&QWidget::customContextMenuRequested,this,[this]{showSubprogramMenu();});center->addLayout(scopeBar);
    auto* versions=new QHBoxLayout;
    versions->setSpacing(2);
    versions->addWidget(new QLabel(QStringLiteral("步骤定义")));
    versions->addStretch();
    const auto control=[this,versions](const char* name,const QString& tip,int kind){
        auto* b=new QPushButton;
        b->setObjectName(name);
        b->setToolTip(tip);
        b->setAccessibleName(tip);
        b->setFixedSize(29,27);
        b->setStyleSheet("QPushButton { border:none; background:transparent; padding:0; }"
                         "QPushButton:hover { background:#e5f1ff; }");
        QPixmap image(48,48);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.scale(2.,2.);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor("#4a80ee"),1.5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        if(kind==0){
            p.drawPolyline(QPolygonF{{3,3},{17,3},{21,7},{21,21},{3,21},{3,3}});
            p.drawRect(QRectF(7,3,9,6));
            p.drawEllipse(QPointF(12,15),3,3);
        }else if(kind==1){
            p.drawArc(QRectF(3,3,18,18),176*16,315*16);
            p.drawPolyline(QPolygonF{{3,5},{3,12},{9,12}});
            p.drawPolyline(QPolygonF{{12,7},{12,12},{16,14}});
        }else{
            p.drawPolyline(QPolygonF{{5,2},{14,2},{20,8},{20,22},{5,22},{5,2}});
            p.drawPolyline(QPolygonF{{14,2},{14,8},{20,8}});
            p.drawLine(12,10,12,19);
            const int head=kind==2?19:10;
            const int tail=kind==2?15:14;
            p.drawLine(8,tail,12,head);
            p.drawLine(16,tail,12,head);
        }
        p.end();
        b->setIcon(QIcon(image));
        b->setIconSize(QSize(21,21));
        versions->addWidget(b);
        definitionButtons_.append(b);
        return b;
    };
    connect(control("workflowBackup",QStringLiteral("保存历史版本 (Ctrl+S)"),0),&QPushButton::clicked,this,&WorkflowWindow::backupDefinition);
    connect(control("workflowVersions",QStringLiteral("动作历史版本"),1),&QPushButton::clicked,this,&WorkflowWindow::showDefinitionHistory);
    connect(control("workflowExportDefinition",QStringLiteral("导出动作定义"),2),&QPushButton::clicked,this,[this]{
        if(busy_ || !action())return;
        const auto id=actionId_;
        const auto path=QFileDialog::getSaveFileName(this,QStringLiteral("导出动作定义"),"action.apdef.json",QStringLiteral("ActionPanel 动作定义 (*.apdef.json)"));
        if(path.isEmpty() || busy_ || actionId_!=id || !action())return;
        QString error;
        auto portable=*action();
        if(!localizePublicCalls(document_,portable,error)){statusBar()->showMessage(error);return;}
        statusBar()->showMessage(DefinitionHistory::writeFile(path,actionDefinition(portable),error)
            ? QStringLiteral("已导出动作定义到 %1").arg(path):error);
    });
    connect(control("workflowImportDefinition",QStringLiteral("导入动作定义"),3),&QPushButton::clicked,this,[this]{
        if(busy_ || !action())return;
        const auto id=actionId_;
        const auto path=QFileDialog::getOpenFileName(this,QStringLiteral("导入动作定义"),{},QStringLiteral("ActionPanel 动作定义 (*.apdef.json);;JSON 文件 (*.json)"));
        if(path.isEmpty() || busy_ || actionId_!=id || !action())return;
        QString error;
        QJsonObject definition;
        if(!DefinitionHistory::readFile(path,definition,error)){statusBar()->showMessage(error);return;}
        loadDefinition(definition);
    });
    definitionMenu_=button(QStringLiteral("⋯"),"workflowDefinitionMenuButton",versions);
    definitionMenu_->setAccessibleName(QStringLiteral("动作定义菜单"));
    definitionMenu_->setToolTip(QStringLiteral("更多操作"));
    definitionMenu_->setFixedSize(30,27);
    definitionMenu_->setStyleSheet("QPushButton { color:#4a80ee; background:transparent; border:none; font-size:19px; padding:0; }"
                                   "QPushButton:hover { background:#e5f1ff; }");
    connect(definitionMenu_,&QPushButton::clicked,this,&WorkflowWindow::showDefinitionMenu);
    center->addLayout(versions);
    definitionTimer_.setObjectName("workflowDefinitionTimer");
    definitionTimer_.setParent(this);
    definitionTimer_.setInterval(60000);
    connect(&definitionTimer_,&QTimer::timeout,this,[this]{saveSessionDefinition(false);});
    auto* tree=new StepTree;
    tree_=tree;
    tree_->setObjectName("workflowTree");
    tree_->setHeaderLabels({QStringLiteral("动作步骤"),QStringLiteral("输入 / 说明"),QStringLiteral("操作")});
    tree_->header()->setStretchLastSection(false);
    tree_->header()->setSectionResizeMode(1,QHeaderView::Stretch);
    tree_->header()->setSectionResizeMode(toolColumn,QHeaderView::Fixed);
    tree_->setColumnWidth(0,210);
    tree_->setColumnWidth(toolColumn,2*toolWidth+openAreaWidth);
    tree_->setIconSize(QSize(20,20));
    tree_->setMouseTracking(true);
    tree_->setItemDelegate(new StepDelegate(tree));
    tree->openRow=[this]{openSelected();};
    tree->editRow=[this]{editStep();};
    tree->deleteRow=[this]{deleteStep();};
    tree_->setDragEnabled(true);
    tree_->setAcceptDrops(true);
    tree_->setDropIndicatorShown(true);
    tree_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    center->addWidget(tree_,1);
    auto* stepTools=new QHBoxLayout;
    connect(button(QStringLiteral("编辑"),"editWorkflowStep",stepTools),&QPushButton::clicked,this,&WorkflowWindow::editStep);
    connect(button(QStringLiteral("删除"),"deleteWorkflowStep",stepTools),&QPushButton::clicked,this,&WorkflowWindow::deleteStep);
    connect(button(QStringLiteral("↑"),"workflowUp",stepTools),&QPushButton::clicked,this,[this]{moveStep(-1);});
    connect(button(QStringLiteral("↓"),"workflowDown",stepTools),&QPushButton::clicked,this,[this]{moveStep(1);});
    connect(button(QStringLiteral("复制"),"copyWorkflowStep",stepTools),&QPushButton::clicked,this,&WorkflowWindow::copyStep);
    connect(button(QStringLiteral("粘贴"),"pasteWorkflowStep",stepTools),&QPushButton::clicked,this,&WorkflowWindow::pasteStep);center->addLayout(stepTools);split->addWidget(middle);
    auto* right=new QWidget;auto* side=new QVBoxLayout(right);side->setContentsMargins(5,0,0,0);
    auto* properties=new QTabWidget;properties->setObjectName("workflowActionProperties");
    properties->setStyleSheet(QStringLiteral(
        "QTabWidget#workflowActionProperties::pane{border:1px solid #c5cad1;background:white;}"
        "QTabBar::tab{background:#eee;color:#242424;border:1px solid #c5cad1;border-radius:0;padding:4px 8px;}"
        "QTabBar::tab:selected{background:white;color:#242424;border-bottom:1px solid white;font-weight:normal;}"));
    auto* appearance=new QWidget;
    auto* options=new QWidget;
    properties->addTab(appearance,QStringLiteral("外观"));
    properties->addTab(options,QStringLiteral("选项"));
    properties->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Maximum);
    side->addWidget(properties);
    auto* form=new QFormLayout;title_=new QLineEdit;title_->setObjectName("workflowTitle");icon_=new IconEditor("workflow");description_=new QLineEdit;description_->setObjectName("workflowDescription");
    form->addRow(icon_);
    form->addRow(QStringLiteral("标题"),title_);
    form->addRow(QStringLiteral("功能/用途说明"),description_);
    connect(title_,&QLineEdit::textChanged,icon_,&IconEditor::setTitle);
    icon_->setDocumentReader([this]() -> const Document& {return document_;});
    icon_->setPasteCheck([this](const QString& path,QString& error){
        return !busy_ && action() && fitsActionIcon(document_,action()->id,path,error);
    });
    connect(icon_,&IconEditor::iconError,this,[this](const QString& message){statusBar()->showMessage(message);});
    realtimeSearch_=new QCheckBox(QStringLiteral("支持实时搜索（输入时传入 search: 查询词）"));
    realtimeSearch_->setObjectName("workflowRealtimeSearch");
    realtimeSearch_->setToolTip(QStringLiteral("动作需要返回多行结果或 CustomSearchResult JSON。"));
    form->addRow(QStringLiteral("搜索"),realtimeSearch_);
    auto* hotkeyRow=new QWidget;auto* hotkeyLayout=new QHBoxLayout(hotkeyRow);hotkeyLayout->setContentsMargins(0,0,0,0);
    actionHotkey_=new QLineEdit;actionHotkey_->setObjectName("workflowHotkey");actionHotkey_->setMaxLength(128);actionHotkey_->setPlaceholderText(QStringLiteral("Ctrl+Alt+F8；留空取消"));hotkeyLayout->addWidget(actionHotkey_);
    applyActionHotkey_=button(QStringLiteral("应用"),"applyWorkflowHotkey",hotkeyLayout);form->addRow(QStringLiteral("快捷键"),hotkeyRow);
    appearance->setLayout(form);form->setContentsMargins(6,5,6,5);
    auto* menuOptions=new QVBoxLayout(options);
    menuOptions->setContentsMargins(6,5,6,5);
    auto* menuRow=new QHBoxLayout;
    auto* menuLabel=new QLabel(QStringLiteral("右键菜单定义"));
    menuRow->addWidget(menuLabel);menuRow->addStretch();
    expandMenu_=button(QStringLiteral("在编辑器中修改"),"workflowEditActionMenu",menuRow);
    menuOptions->addLayout(menuRow);
    contextMenuEditor_=new QPlainTextEdit;
    contextMenuEditor_->setObjectName("workflowActionMenu");
    menuLabel->setBuddy(contextMenuEditor_);
    contextMenuEditor_->setLineWrapMode(QPlainTextEdit::NoWrap);
    contextMenuEditor_->setTabStopDistance(4*contextMenuEditor_->fontMetrics().horizontalAdvance(' '));
    contextMenuEditor_->setMinimumHeight(72);
    contextMenuEditor_->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Ignored);
    contextMenuEditor_->setPlaceholderText(QStringLiteral("每行填写 标题|参数\n例如 设置|_settings"));
    enableMenuIconInsertion(contextMenuEditor_,expandMenu_);
    menuOptions->addWidget(contextMenuEditor_,1);
    auto* menuError=new QLabel;
    menuError->setObjectName("workflowActionMenuError");menuError->setWordWrap(true);
    menuError->setStyleSheet(QStringLiteral("color:#cb3535"));
    menuError->hide();menuOptions->addWidget(menuError);
    connect(contextMenuEditor_,&QPlainTextEdit::textChanged,this,[this,menuError]{
        QString error;
        parseActionMenu(contextMenuEditor_->toPlainText(),&error);
        menuError->setText(error);menuError->setVisible(!error.isEmpty());
    });
    connect(contextMenuEditor_,&QPlainTextEdit::textChanged,this,[this]{
        if(loading_ || busy_ || !action())return;
        const auto value=contextMenuEditor_->toPlainText();
        if(value.size()>65536){
            contextMenuEditor_->setPlainText(action()->contextMenu);
            statusBar()->showMessage(QStringLiteral("右键菜单定义最多 65536 个字符。"));return;
        }
        action()->contextMenu=value;commit();
    });
    connect(expandMenu_,&QPushButton::clicked,this,[this]{
        if(loading_ || busy_ || !action())return;
        const auto id=action()->id;
        auto text=action()->contextMenu;
        if(editActionMenu(this,text,document_) && !busy_ && action() && action()->id==id &&
           text!=action()->contextMenu)contextMenuEditor_->setPlainText(text);
    });
    connect(applyActionHotkey_,&QPushButton::clicked,this,&WorkflowWindow::applyHotkey);
    auto* varsBar=new QHBoxLayout;varsBar->addWidget(new QLabel(QStringLiteral("变量")));varsBar->addStretch();
    auto* addVariable=new VariableCopyButton(QStringLiteral("＋"));addVariable_=addVariable;addVariable->setObjectName("addVariable");addVariable->setAcceptDrops(true);addVariable->setToolTip(QStringLiteral("创建变量；拖入变量创建类似变量"));varsBar->addWidget(addVariable);
    auto* editVariableButton=button(QStringLiteral("编辑"),"editVariable",varsBar);auto* deleteVariable=button(QStringLiteral("删除"),"deleteVariable",varsBar);side->addLayout(varsBar);
    variableSearch_=new QLineEdit;variableSearch_->setObjectName("workflowVariableSearch");variableSearch_->setPlaceholderText(QStringLiteral("筛选变量名称或说明…"));variableSearch_->setClearButtonEnabled(true);variableSearch_->hide();side->addWidget(variableSearch_);
    auto* variableTools=new QHBoxLayout;sortVariables_=button(QStringLiteral("按名称排序"),"workflowSortVariables",variableTools);cleanVariables_=button(QStringLiteral("清理未使用"),"workflowCleanVariables",variableTools);variableTools->addStretch();side->addLayout(variableTools);
    auto* variableList=new VariableTable;
    variables_=variableList;
    variables_->setObjectName("workflowVariables");
    variables_->setColumnCount(4);
    variables_->setHorizontalHeaderLabels({QStringLiteral("变量"),QStringLiteral("类型"),QStringLiteral("值"),QStringLiteral("操作")});
    variables_->horizontalHeaderItem(2)->setToolTip(QStringLiteral("运行时显示当前值，其他时候显示默认值"));
    auto* header=variables_->horizontalHeader();
    header->setStretchLastSection(false);
    header->setSectionResizeMode(2,QHeaderView::Stretch);
    header->setSectionResizeMode(variableToolsColumn,QHeaderView::Fixed);
    variables_->setColumnWidth(0,92);
    variables_->setColumnWidth(1,55);
    variables_->setColumnWidth(variableToolsColumn,2*toolWidth+1);
    variables_->setMouseTracking(true);
    variables_->setIconSize(QSize(18,18));
    variables_->setItemDelegateForColumn(variableToolsColumn,new VariableToolsDelegate(variables_));
    variables_->setSelectionBehavior(QAbstractItemView::SelectRows);
    variables_->setSelectionMode(QAbstractItemView::SingleSelection);
    variables_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    variables_->setDragEnabled(true);
    variables_->setToolTip(QStringLiteral("拖入步骤创建赋值，按 Ctrl 拖入列表变量创建“每个”循环。"));
    variableList->rowTool=[editVariableButton,deleteVariable](bool erase){
        (erase?deleteVariable:editVariableButton)->click();
    };
    side->addWidget(variables_,1);
    variables_->setDragDropMode(QAbstractItemView::DragDrop);variables_->setAcceptDrops(true);variables_->setDropIndicatorShown(true);
    connect(variableSearch_,&QLineEdit::textChanged,this,&WorkflowWindow::filterVariables);connect(sortVariables_,&QPushButton::clicked,this,&WorkflowWindow::sortVariables);
    connect(cleanVariables_,&QPushButton::clicked,this,&WorkflowWindow::cleanVariables);
    addVariable->receive=[this](const QMimeData* mime,bool create){
        const auto* a=action();const auto* vars=activeVariables();if(busy_||!a||!vars||!mime->hasFormat(VariableMime))return false;
        const auto bytes=mime->data(VariableMime);if(bytes.size()>4096)return false;const auto value=QJsonDocument::fromJson(bytes).object();
        if(!value.value("actionId").isString()||!value.value("scope").isString()||!value.value("name").isString()||
            value.value("actionId").toString()!=a->id||value.value("scope").toString()!=scope_->currentData().toString())return false;
        const auto name=value.value("name").toString();
        for(const auto& variable:*vars)if(!name.isEmpty()&&variable.name==name){
            if(create)QTimer::singleShot(0,this,[this,id=a->id,scope=scope_->currentData().toString(),name]{
                if(action()&&action()->id==id&&scope_->currentData().toString()==scope)duplicateVariable(name);
            });return true;
        }return false;
    };
    static_cast<VariableTable*>(variables_)->moveVariable=[this](const QString& name,const QString& target,bool before){
        if(busy_)return false;auto* vars=activeVariables();if(!vars)return false;
        int from=-1,to=static_cast<int>(vars->size());
        for(int i=0;i<vars->size();++i){if((*vars)[i].name==name)from=i;if(!target.isEmpty()&&(*vars)[i].name==target)to=i+(before?0:1);}
        if(from<0)return false;if(to>from)--to;
        if(to!=from){vars->move(from,to);refreshVariables();variables_->selectRow(to);commit();}return true;
    };
    variables_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(variables_,&QWidget::customContextMenuRequested,this,[this](const QPoint& point){
        if(auto* item=variables_->itemAt(point))variables_->setCurrentCell(item->row(),0);else return;
        QMenu menu(this);menu.addAction(QStringLiteral("高亮使用此变量的步骤"),this,&WorkflowWindow::highlightVariable);
        menu.addAction(QStringLiteral("清除高亮"),this,&WorkflowWindow::clearHighlights);menu.exec(variables_->viewport()->mapToGlobal(point));
    });
    auto* variableHighlight=new QShortcut(QKeySequence("H"),variables_);variableHighlight->setContext(Qt::WidgetWithChildrenShortcut);
    connect(variableHighlight,&QShortcut::activated,this,&WorkflowWindow::highlightVariable);
    debugStatus_=new QLabel(QStringLiteral("准备就绪"));debugStatus_->setWordWrap(true);debugStatus_->setObjectName("workflowDebugStatus");side->addWidget(debugStatus_);
    side->addWidget(new QLabel(QStringLiteral("调试调用栈")));
    callStack_=new QListWidget;callStack_->setObjectName("workflowCallStack");callStack_->setMaximumHeight(92);side->addWidget(callStack_);
    auto* controls=new QHBoxLayout;
    controls->addStretch();
    auto* saveButton=new WorkflowSaveButton(QStringLiteral("保存(&S)"));
    saveAction_=saveButton;
    saveAction_->setObjectName("workflowSaveAction");
    saveAction_->setMinimumSize(112,34);
    saveAction_->setToolTip(QStringLiteral("保存并关闭，按住 Ctrl 保存后继续编辑"));
    saveAction_->setStyleSheet("QPushButton:enabled { background:#eaf5ff; border:1px solid #438fef; color:#17447d; border-radius:2px; }"
                               "QPushButton:hover { background:#d6edff; }");
    controls->addWidget(saveAction_);
    cancelEdits_=button(QStringLiteral("取消"),"workflowCancelEdits",controls);
    cancelEdits_->setMinimumSize(75,34);
    side->addLayout(controls);
    connect(saveButton,&QPushButton::clicked,this,[this,saveButton]{saveAction(saveButton->keepOpen());});
    connect(cancelEdits_,&QPushButton::clicked,this,&WorkflowWindow::cancelEdits);
    split->addWidget(right);split->setSizes({265,620,310});
    tree->insert=[this](QVector<Step> steps,QTreeWidgetItem* target,bool before){insertSteps(steps,target,before);};
    tree->acceptsSubprogram=[this](const QString& id,const QString& name){
        const auto* a=action();
        if(busy_ || !a || scope_->findData(name)<=0)return false;
        if(isPublicTarget(name))return findAction(document_,id)!=nullptr;
        return !isPublicTarget(scope_->currentData().toString()) && a->id==id;
    };
    tree->createVariableStep=[this](const QString& id,const QString& scope,const QString& name,bool loop,Step& step){
        const auto* a=action();const auto* vars=activeVariables();if(busy_||!a||a->id!=id||scope!=scope_->currentData().toString()||!vars)return false;
        for(const auto& variable:*vars)if(variable.name==name){
            step=Step{};
            if(loop&&variable.type==VariableType::List){step.type=StepType::Each;step.value='{'+name+'}';}
            else {step.type=StepType::Assign;step.output=name;}
            return true;
        }return false;
    };
    tree->altClick=[this](QTreeWidgetItem* item){tree_->clearSelection();tree_->setCurrentItem(item);toggleSteps();};
    tree->adjustDelay=[this](QTreeWidgetItem* item,int ticks,bool coarse){adjustDelay(item,ticks,coarse);};
    tree_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(tree_,&QWidget::customContextMenuRequested,this,[this](const QPoint& point){
        if(busy_)return;auto* item=tree_->itemAt(point);if(!item){tree_->clearSelection();tree_->setCurrentItem(nullptr);}else if(!item->isSelected())tree_->setCurrentItem(item);else tree_->setCurrentItem(item,0,QItemSelectionModel::NoUpdate);
        QMenu menu(this);const bool selected=!selectedRoots(tree_).isEmpty();
        menu.addAction(QStringLiteral("编辑"),this,&WorkflowWindow::editStep)->setEnabled(selected);
        menu.addAction(QStringLiteral("剪切"),this,&WorkflowWindow::cutSteps)->setEnabled(selected);
        menu.addAction(QStringLiteral("复制"),this,&WorkflowWindow::copyStep)->setEnabled(selected);
        menu.addAction(QStringLiteral("运行选中步骤"),this,[this]{runSelected(QApplication::keyboardModifiers().testFlag(Qt::ShiftModifier),QApplication::keyboardModifiers().testFlag(Qt::ControlModifier)?3000:0);})->setEnabled(selected);
        menu.addAction(QStringLiteral("调试选中步骤"),this,[this]{runSelected(true,QApplication::keyboardModifiers().testFlag(Qt::ControlModifier)?3000:0);})->setEnabled(selected);
        menu.addAction(QStringLiteral("切换断点 (F9)"),this,&WorkflowWindow::toggleBreakpoint)->setEnabled(selected);
        menu.addAction(QStringLiteral("运行到此步骤"),this,&WorkflowWindow::runToCursor)->setEnabled(selected);
        menu.addAction(QStringLiteral("高亮相同模块"),this,&WorkflowWindow::highlightModule)->setEnabled(selected);
        menu.addAction(QStringLiteral("清除高亮"),this,&WorkflowWindow::clearHighlights);
        menu.addAction(QStringLiteral("在后面粘贴"),this,&WorkflowWindow::pasteStep)->setEnabled(!clipboardSteps().isEmpty());
        menu.addAction(QStringLiteral("在前面粘贴"),this,&WorkflowWindow::pasteBefore)->setEnabled(!clipboardSteps().isEmpty());
        menu.addSeparator();menu.addAction(QStringLiteral("停用 / 启用"),this,&WorkflowWindow::toggleSteps)->setEnabled(selected);
        auto* group=menu.addMenu(QStringLiteral("放入…"));group->setEnabled(selected);
        for(const auto type:{StepType::Group,StepType::IfOnly,StepType::If,StepType::Repeat})group->addAction(stepTypeLabel(type),this,[this,type]{groupSteps(type);});
        if(item && !item->data(0,BranchRole).isValid() && selectedRoots(tree_).size()==1){
            const auto type=item->data(0,StepRole).value<Step>().type;
            const auto target=referencedSubprogram(itemStep(item));
            if(isPublicTarget(target) && !isPublicTarget(scope_->currentData().toString()))
                menu.addAction(QStringLiteral("转换为动作内子程序"),this,[this,target]{copyPublicToLocal(target,true);});
            if(isConditional(type))menu.addAction(type==StepType::If?QStringLiteral("转换为“如果”"):QStringLiteral("转换为“如果/否则”"),
                                                 this,&WorkflowWindow::convertCondition);
        }
        menu.addAction(QStringLiteral("解散步骤组"),this,&WorkflowWindow::ungroupSteps)->setEnabled(selected);
        menu.addAction(QStringLiteral("展开"),this,[this]{expandSelected(true);})->setEnabled(selected);
        menu.addAction(QStringLiteral("折叠"),this,[this]{expandSelected(false);})->setEnabled(selected);
        menu.addAction(QStringLiteral("插入等待时间"),this,&WorkflowWindow::insertWaits);
        menu.addSeparator();menu.addAction(QStringLiteral("删除"),this,&WorkflowWindow::deleteStep)->setEnabled(selected);
        menu.exec(tree_->viewport()->mapToGlobal(point));
    });
    connect(tree_,&QTreeWidget::itemDoubleClicked,this,[this](QTreeWidgetItem* item){if(!item->data(0,BranchRole).isValid())editStep();});
    connect(tree_,&QTreeWidget::itemChanged,this,[this]{if(!loading_){readTree();commit();}});
    connect(scope_,&QComboBox::currentIndexChanged,this,[this]{if(!loading_){highlightedModule_.clear();highlightedVariable_.clear();highlightedSubprogram_.clear();variableSearch_->clear();runtimeValues_.clear();refreshTree();refreshVariables();refreshSubprograms();
        for(auto* list:{subprograms_,publicList_})for(int row=0;row<list->count();++row)
            if(list->item(row)->data(Qt::UserRole)==scope_->currentData()){list->setCurrentRow(row);break;}
    }});
    connect(addSub,&QPushButton::clicked,this,[this]{
        if(toolTabs_->currentIndex()==2)addPublicSubprogram();else addSubprogram();
    });
    connect(addVariable,&QPushButton::clicked,this,[this]{editVariable(true);});connect(editVariableButton,&QPushButton::clicked,this,[this]{editVariable(false);});
    connect(variables_,&QTableWidget::cellDoubleClicked,this,[this](int,int column){if(column!=variableToolsColumn)editVariable(false);});
    connect(deleteVariable,&QPushButton::clicked,this,[this]{if(busy_)return;if(auto* vars=activeVariables()){const int row=variables_->currentRow();if(row>=0&&row<vars->size()){vars->removeAt(row);refreshVariables();commit();}}});
    const auto metadata=[this]{if(!loading_&&!busy_)if(auto* a=action()){a->title=title_->text();a->icon=icon_->symbol();a->iconFile=icon_->file();a->description=description_->text();commit();}};
    connect(title_,&QLineEdit::textEdited,this,metadata);connect(icon_,&IconEditor::changed,this,metadata);connect(description_,&QLineEdit::textEdited,this,metadata);
    connect(realtimeSearch_,&QCheckBox::toggled,this,[this](bool enabled){if(!loading_&&!busy_)if(auto* a=action()){a->supportsRealtimeSearch=enabled;commit();}});
    preparationTimer_.setSingleShot(true);preparationTimer_.setTimerType(Qt::PreciseTimer);
    connect(run_,&QPushButton::clicked,this,[this]{const auto modifiers=QApplication::keyboardModifiers();prepareRun(modifiers.testFlag(Qt::ShiftModifier),modifiers.testFlag(Qt::ControlModifier)?0:3000);});
    run_->setToolTip(QStringLiteral("运行：最小化并等待 3 秒；Shift：调试；Ctrl：立即执行"));
    debug_->setToolTip(QStringLiteral("立即调试（F6）；F5 最小化并等待 2 秒"));
    connect(debug_,&QPushButton::clicked,this,[this]{prepareRun(true,0);});
    run_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(run_,&QWidget::customContextMenuRequested,this,[this](const QPoint& point){
        if(busy_)return;if(QApplication::keyboardModifiers().testFlag(Qt::ControlModifier)){prepareRun(true,0);return;}
        QMenu menu(this);const bool selected=!selectedRoots(tree_).isEmpty();
        menu.addAction(QStringLiteral("立即运行"),this,[this]{prepareRun(false,0);})->setEnabled(action()!=nullptr);
        menu.addAction(QStringLiteral("立即调试"),this,[this]{prepareRun(true,0);})->setEnabled(action()!=nullptr);
        menu.addAction(QStringLiteral("延迟 3 秒运行"),this,[this]{prepareRun(false,3000);})->setEnabled(action()!=nullptr);
        menu.addAction(QStringLiteral("延迟 3 秒调试"),this,[this]{prepareRun(true,3000);})->setEnabled(action()!=nullptr);
        auto* autoDebug=menu.addAction(QStringLiteral("自动调试"),this,[this]{emit autoDebugRequested(actionId_);});
        autoDebug->setCheckable(true);autoDebug->setChecked(autoDebugActionId_==actionId_&&!actionId_.isEmpty());autoDebug->setEnabled(action()!=nullptr);
        menu.addSeparator();
        menu.addAction(QStringLiteral("运行选中步骤"),this,[this]{runSelected(QApplication::keyboardModifiers().testFlag(Qt::ShiftModifier),QApplication::keyboardModifiers().testFlag(Qt::ControlModifier)?3000:0);})->setEnabled(selected);
        menu.addAction(QStringLiteral("调试选中步骤"),this,[this]{runSelected(true,QApplication::keyboardModifiers().testFlag(Qt::ControlModifier)?3000:0);})->setEnabled(selected);
        menu.addAction(QStringLiteral("切换断点 (F9)"),this,&WorkflowWindow::toggleBreakpoint)->setEnabled(selected);
        menu.addAction(QStringLiteral("运行到此步骤"),this,&WorkflowWindow::runToCursor)->setEnabled(selected);
        menu.exec(run_->mapToGlobal(point));
    });
    connect(resume_,&QPushButton::clicked,this,[this]{resume_->setEnabled(false);step_->setEnabled(false);stepOver_->setEnabled(false);stepOut_->setEnabled(false);runToCursor_->setEnabled(false);emit continueRequested();});
    connect(step_,&QPushButton::clicked,this,[this]{resume_->setEnabled(false);step_->setEnabled(false);stepOver_->setEnabled(false);stepOut_->setEnabled(false);runToCursor_->setEnabled(false);emit stepRequested();});
    connect(stepOver_,&QPushButton::clicked,this,[this]{resume_->setEnabled(false);step_->setEnabled(false);stepOver_->setEnabled(false);stepOut_->setEnabled(false);runToCursor_->setEnabled(false);emit stepOverRequested();});
    connect(stepOut_,&QPushButton::clicked,this,[this]{resume_->setEnabled(false);step_->setEnabled(false);stepOver_->setEnabled(false);stepOut_->setEnabled(false);runToCursor_->setEnabled(false);emit stepOutRequested();});
    connect(runToCursor_,&QPushButton::clicked,this,&WorkflowWindow::runToCursor);
    connect(breakpointBtn_,&QPushButton::clicked,this,&WorkflowWindow::toggleBreakpoint);
    connect(stop_,&QPushButton::clicked,this,&WorkflowWindow::stopRun);
    connect(expand,&QPushButton::clicked,tree_,&QTreeWidget::expandAll);connect(collapse,&QPushButton::clicked,tree_,&QTreeWidget::collapseAll);
    const auto updateVisibleCalls=[this]{
        if(!loading_ && !highlightedSubprogram_.isEmpty())updateHighlights();
    };
    connect(tree_,&QTreeWidget::itemExpanded,this,updateVisibleCalls);
    connect(tree_,&QTreeWidget::itemCollapsed,this,updateVisibleCalls);
    auto* search=new QShortcut(QKeySequence::Find,this);connect(search,&QShortcut::activated,this,[this,tabs]{tabs->setCurrentIndex(0);toolbox_->focusSearch();});
    for(const auto key:{Qt::Key_Return,Qt::Key_Enter}){auto* subprogramOpen=new QShortcut(QKeySequence(key),subprograms_);subprogramOpen->setContext(Qt::WidgetWithChildrenShortcut);connect(subprogramOpen,&QShortcut::activated,this,&WorkflowWindow::openListedSubprogram);}
    auto* save=new QShortcut(QKeySequence::Save,this);connect(save,&QShortcut::activated,this,&WorkflowWindow::backupDefinition);
    auto* remove=new QShortcut(QKeySequence::Delete,tree_);remove->setContext(Qt::WidgetWithChildrenShortcut);connect(remove,&QShortcut::activated,this,&WorkflowWindow::deleteStep);
    const auto shortcut=[this](const QKeySequence& keys,const std::function<void()>& callback){auto* action=new QShortcut(keys,tree_);action->setContext(Qt::WidgetWithChildrenShortcut);connect(action,&QShortcut::activated,this,callback);};
    shortcut(QKeySequence::Copy,[this]{copyStep();});shortcut(QKeySequence::Cut,[this]{cutSteps();});shortcut(QKeySequence::Paste,[this]{pasteStep();});
    shortcut(QKeySequence("Ctrl+G"),[this]{groupSteps(StepType::Group);});shortcut(QKeySequence("Ctrl+Shift+G"),[this]{ungroupSteps();});
    shortcut(QKeySequence("Ctrl+Shift+I"),[this]{groupSteps(StepType::IfOnly);});
    shortcut(QKeySequence("Ctrl+I"),[this]{groupSteps(StepType::If);});shortcut(QKeySequence("Ctrl+R"),[this]{groupSteps(StepType::Repeat);});
    shortcut(QKeySequence("Alt+Up"),[this]{moveStep(-1);});shortcut(QKeySequence("Alt+Down"),[this]{moveStep(1);});
    shortcut(QKeySequence("T"),[this]{toggleSteps();});shortcut(QKeySequence("E"),[this]{editStep();});
    shortcut(QKeySequence("H"),[this]{highlightModule();});
    shortcut(QKeySequence("D"),[this]{deleteStep();});shortcut(QKeySequence("F2"),[this]{openSelected();});
    shortcut(QKeySequence("R"),[this]{runSelected(false);});shortcut(QKeySequence("Shift+R"),[this]{runSelected(true);});
    shortcut(QKeySequence("/"),[this]{if(busy_)return;insertSteps({Step{StepType::Comment,{},{},{}}},tree_->currentItem(),true);editStep();});
    auto* debugKey=new QShortcut(QKeySequence("F6"),this);connect(debugKey,&QShortcut::activated,this,[this]{if(!busy_&&action())emit runRequested(actionId_,true);});
    auto* bpKey=new QShortcut(QKeySequence("F9"),this);connect(bpKey,&QShortcut::activated,this,&WorkflowWindow::toggleBreakpoint);
    auto* stepOverKey=new QShortcut(QKeySequence("F10"),this);connect(stepOverKey,&QShortcut::activated,this,[this]{if(stepOver_->isEnabled())stepOver_->click();});
    auto* stepOutKey=new QShortcut(QKeySequence("Shift+F11"),this);connect(stepOutKey,&QShortcut::activated,this,[this]{if(stepOut_->isEnabled())stepOut_->click();});
    auto* delayedDebugKey=new QShortcut(QKeySequence("F5"),this);connect(delayedDebugKey,&QShortcut::activated,this,[this]{prepareRun(true,2000);});
    auto* delayedRunKey=new QShortcut(QKeySequence("Ctrl+F5"),this);connect(delayedRunKey,&QShortcut::activated,this,[this]{prepareRun(false,2000);});
    auto* runKey=new QShortcut(QKeySequence("Ctrl+F6"),this);connect(runKey,&QShortcut::activated,this,[this]{if(!busy_&&action())emit runRequested(actionId_,false);});
    auto* undoKey=new QShortcut(QKeySequence::Undo,this);connect(undoKey,&QShortcut::activated,this,&WorkflowWindow::historyBack);
    auto* redoKey=new QShortcut(QKeySequence::Redo,this);connect(redoKey,&QShortcut::activated,this,&WorkflowWindow::historyForward);
    setBusy(false);
}
Action* WorkflowWindow::action(){for(auto& a:document_.actions)if(a.id==actionId_)return &a;return nullptr;}
QVector<Step>* WorkflowWindow::activeSteps()
{
    auto* a=action();
    if(!a)return nullptr;
    const auto scope=scope_->currentData().toString();
    if(scope.isEmpty())return &a->steps;
    auto& programs=isPublicTarget(scope)?document_.publicSubprograms:a->subprograms;
    for(auto& sub:programs)if(sub.name==subprogramName(scope))return &sub.steps;
    return nullptr;
}
QVector<Variable>* WorkflowWindow::activeVariables()
{
    auto* target=action();
    if(!target)return nullptr;
    const auto scope=scope_->currentData().toString();
    if(!isPublicTarget(scope))return variablesInScope(*target,scope);
    for(auto& sub:document_.publicSubprograms)if(sub.name==subprogramName(scope))return &sub.variables;
    return nullptr;
}
Action WorkflowWindow::variableScopeSnapshot(const QString& scope)
{
    if(!isPublicTarget(scope))return *action();
    auto snapshot=withPublicSubprograms(document_,{},true);
    // Include all incoming mappings for unused-variable checks, including
    // disabled calls and callers in other actions.
    for(const auto& entry:std::as_const(document_.actions)){
        snapshot.steps+=entry.steps;
        for(const auto& local:entry.subprograms)snapshot.steps+=local.steps;
    }
    return snapshot;
}
void WorkflowWindow::setSaveHandler(std::function<bool(const Document&,QString&)> handler)
{
    saveHandler_=std::move(handler);
    updateHistoryButtons();
}

bool WorkflowWindow::applyHotkey()
{
    auto* a=action();
    if(loading_ || busy_ || !a)return false;
    QString value=actionHotkey_->text().trimmed(),error;
    HotkeySpec spec;
    if(!value.isEmpty()){
        if(!parseHotkey(value,spec,error)){
            statusBar()->showMessage(error);
            actionHotkey_->setFocus();
            return false;
        }
        value=spec.text;
    }
    actionHotkey_->setText(value);
    if(a->hotkey!=value){
        a->hotkey=value;
        commit();
    }
    return true;
}

bool WorkflowWindow::flushAction()
{
    if(!saveHandler_ || !action() || busy_)return false;
    QString error;
    if(!saveHandler_(document_,error)){
        statusBar()->showMessage(error);
        return false;
    }
    savedDocument_=document_;
    return true;
}

void WorkflowWindow::saveAction(bool keepOpen)
{
    if(!applyHotkey() || !flushAction())return;
    statusBar()->showMessage(QStringLiteral("动作已保存。"));
    if(!keepOpen)close();
}

void WorkflowWindow::cancelEdits()
{
    if(busy_ || !action() || !savedDocument_ || !findAction(*savedDocument_,actionId_))return;
    const auto current=document_;
    if(current!=*savedDocument_){
        const auto baseline=*savedDocument_;
        QMessageBox ask(QMessageBox::Question,QStringLiteral("取消编辑"),
            current.publicSubprograms!=baseline.publicSubprograms
                ?QStringLiteral("放弃本次编辑？公共子程序及其他动作中同步更新的调用也会撤回。")
                :QStringLiteral("放弃本次编辑中尚未手动保存的修改？已自动保存的修改也会撤回。"),
            QMessageBox::Yes|QMessageBox::No,this);
        ask.setObjectName("workflowDiscardConfirm");
        ask.setDefaultButton(QMessageBox::No);
        ask.button(QMessageBox::Yes)->setText(QStringLiteral("放弃修改"));
        ask.button(QMessageBox::No)->setText(QStringLiteral("继续编辑"));
        if(ask.exec()!=QMessageBox::Yes || busy_ || !action() || document_!=current ||
           !savedDocument_ || *savedDocument_!=baseline)return;
        document_=baseline;
        emit documentEdited(document_);
        if(!flushAction()){
            document_=current;
            emit documentEdited(document_);
            return;
        }
        committed_=document_;
        undoHistory_.clear();
        redoHistory_.clear();
        breakpoints_.clear();
        emit breakpointsChanged(breakpoints_);
        runtimeValues_.clear();
        refresh();
        updateHistoryButtons();
    }
    close();
}

void WorkflowWindow::showDefinitionMenu()
{
    if(busy_ || !action())return;
    const auto id=actionId_;
    QMenu menu(this);
    menu.setObjectName("workflowDefinitionMenu");
    for(int i=2;i<4;++i){
        auto* button=definitionButtons_.at(i);
        menu.addAction(button->icon(),button->toolTip(),this,[this,id,button]{
            if(actionId_==id)button->click();
        });
    }
    auto* clear=menu.addAction(QStringLiteral("清空动作"),this,[this,id]{
        if(actionId_==id)clearDefinition();
    });
    clear->setToolTip(QStringLiteral("清空主程序步骤和变量，保留子程序与动作外观"));
    clear->setEnabled(!action()->steps.isEmpty() || !action()->variables.isEmpty());
    menu.addAction(QStringLiteral("悬浮动作"),this,[this,id]{
        if(actionId_==id && !busy_ && action())emit floatActionRequested(id,definitionMenu_->mapToGlobal(definitionMenu_->rect().center()));
    });
    menu.addAction(QStringLiteral("展开所有"),tree_,&QTreeWidget::expandAll);
    menu.addAction(QStringLiteral("折叠所有"),tree_,&QTreeWidget::collapseAll);
    menu.exec(definitionMenu_->mapToGlobal(QPoint(0,definitionMenu_->height())));
}

void WorkflowWindow::clearDefinition()
{
    if(busy_ || !action())return;
    const auto before=*action();
    QMessageBox confirm(QMessageBox::Question,QStringLiteral("清空动作"),
        QStringLiteral("清空主程序的 %1 个顶层步骤和 %2 个变量？子程序、动作外观和快捷键会保留。可按 Ctrl+Z 撤销。")
            .arg(before.steps.size()).arg(before.variables.size()),
        QMessageBox::Yes|QMessageBox::No,this);
    confirm.setObjectName("workflowClearConfirm");
    confirm.setDefaultButton(QMessageBox::No);
    confirm.button(QMessageBox::Yes)->setText(QStringLiteral("清空"));
    confirm.button(QMessageBox::No)->setText(QStringLiteral("取消"));
    if(confirm.exec()!=QMessageBox::Yes || busy_ || !action() || *action()!=before)return;
    action()->steps.clear();
    action()->variables.clear();
    breakpoints_.removeIf([](const QString& path){return path.startsWith(QStringLiteral("主程序/"));});
    emit breakpointsChanged(breakpoints_);
    runtimeValues_.clear();
    clearHighlights();
    scope_->setCurrentIndex(0);
    refresh();
    commit();
    statusBar()->showMessage(QStringLiteral("已清空主程序，按 Ctrl+Z 可撤销。"));
}

void WorkflowWindow::setDefinitionDirectories(const QString& history,const QString& backups)
{
    finishDefinitionSession();
    historyRoot_=history;
    backupRoot_=backups;
    DefinitionHistory(historyRoot_).removeExpired();
    if(isVisible())beginDefinitionSession();
    updateHistoryButtons();
}

void WorkflowWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
    if(!event->spontaneous()){
        toolbox_->resetFilter();
        if(!savedDocument_ && action())savedDocument_=document_;
    }
    beginDefinitionSession();
}

void WorkflowWindow::beginDefinitionSession()
{
    if(!action() || backupRoot_.isEmpty())return;
    if(sessionDirectory_.isEmpty()){
        auto title=action()->title.simplified().left(40);
        title.replace(QRegularExpression(QStringLiteral(R"([<>:"/\\|?*\x00-\x1f])")),"_");
        if(title.isEmpty())title=QStringLiteral("未命名动作");
        const auto now=QDateTime::currentDateTime();
        sessionDirectory_=QDir(backupRoot_).filePath(now.toString("yyyy/MM/dd/")+title+"_"+now.toString("HHmmss_zzz")+"_"+newId().left(8));
        lastSnapshot_=workflowDefinitionSnapshot(document_,*action());
    }
    if(document_.panel.timedDefinitionBackup){
        if(!definitionTimer_.isActive())definitionTimer_.start();
    }else definitionTimer_.stop();
}

void WorkflowWindow::saveSessionDefinition(bool closing)
{
    if(sessionDirectory_.isEmpty() || !action() || (!closing && !document_.panel.timedDefinitionBackup))return;
    const auto definition=workflowDefinitionSnapshot(document_,*action());
    if(!closing && definition==lastSnapshot_)return;
    const auto name=QDateTime::currentDateTime().toString("HHmmss_zzz")+(closing?"-close":"-timer")+".apdef.json";
    QString error;
    if(!QDir().mkpath(sessionDirectory_))error=QStringLiteral("无法创建备份目录。");
    else if(DefinitionHistory::writeFile(QDir(sessionDirectory_).filePath(name),definition,error)){
        lastSnapshot_=definition;
        return;
    }
    statusBar()->showMessage(QStringLiteral("动作定义备份失败：%1").arg(error));
    emit definitionBackupFailed(error);
}

void WorkflowWindow::finishDefinitionSession()
{
    definitionTimer_.stop();
    saveSessionDefinition(true);
    sessionDirectory_.clear();
    lastSnapshot_={};
}

void WorkflowWindow::backupDefinition()
{
    if(busy_ || !action() || historyRoot_.isEmpty())return;
    const auto id=actionId_;
    const auto definition=workflowDefinitionSnapshot(document_,*action());
    QDialog dialog(this);
    dialog.setObjectName("workflowBackupDialog");
    dialog.setWindowTitle(QStringLiteral("备份动作"));
    dialog.setMinimumWidth(440);
    auto* layout=new QFormLayout(&dialog);
    layout->setContentsMargins(20,20,20,16);
    layout->setVerticalSpacing(14);
    auto* note=new QLineEdit;
    note->setObjectName("workflowBackupNote");
    note->setMaxLength(500);
    layout->addRow(QStringLiteral("备注"),note);
    auto* expires=new QCheckBox(QStringLiteral("30天后自动清理备份"));
    expires->setObjectName("workflowBackupExpires");
    layout->addRow(QStringLiteral("自动清理"),expires);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
    buttons->setCenterButtons(true);
    buttons->button(QDialogButtonBox::Save)->setText(QStringLiteral("保存(&S)"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消(&C)"));
    layout->addRow(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if(dialog.exec()!=QDialog::Accepted || busy_ || id!=actionId_ || !action())return;
    QString error;
    if(!DefinitionHistory(historyRoot_).save(id,definition,true,note->text(),expires->isChecked(),error)){
        statusBar()->showMessage(QStringLiteral("历史版本保存失败：%1").arg(error));
        emit definitionBackupFailed(error);
        return;
    }
    statusBar()->showMessage(QStringLiteral("已保存动作历史版本。"));
}

void WorkflowWindow::showDefinitionHistory()
{
    if(busy_ || !action() || historyRoot_.isEmpty())return;
    const auto id=actionId_;
    DefinitionHistory history(historyRoot_);
    const auto versions=history.entries(id);
    QDialog dialog(this);
    dialog.setObjectName("workflowVersionsDialog");
    dialog.setWindowTitle(QStringLiteral("动作历史版本"));
    dialog.resize(710,500);
    auto* layout=new QVBoxLayout(&dialog);
    layout->setContentsMargins(18,18,18,16);
    layout->addWidget(new QLabel(QStringLiteral("共有 %1 个历史版本").arg(versions.size())));
    auto* table=new QTableWidget(int(versions.size()),3);
    table->setObjectName("workflowVersionsTable");
    table->setHorizontalHeaderLabels({QStringLiteral("保存时间"),QStringLiteral("类型"),QStringLiteral("备注")});
    table->setColumnWidth(0,180);
    table->setColumnWidth(1,145);
    table->horizontalHeader()->setStretchLastSection(true);
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(25);
    table->setShowGrid(false);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setStyleSheet("QTableWidget { background:white; border:1px solid #a9c5dd; selection-background-color:#d7efff; selection-color:#124060; }");
    for(int row=0;row<versions.size();++row){
        const auto& v=versions.at(row);
        const auto local=v.time.toLocalTime();
        const auto stamp=local.date()==QDate::currentDate()?QStringLiteral("今天 ")+local.toString("HH:mm:ss"):local.toString("yyyy-MM-dd HH:mm:ss");
        table->setItem(row,0,new QTableWidgetItem(stamp));
        table->setItem(row,1,new QTableWidgetItem(v.manual?QStringLiteral("手动"):QStringLiteral("自动(编辑动作)")));
        table->setItem(row,2,new QTableWidgetItem(v.note));
        table->item(row,1)->setToolTip(v.expires?QStringLiteral("自动清理日期 %1").arg(local.addDays(v.manual?30:3).date().toString(Qt::ISODate)):QStringLiteral("永久保留"));
    }
    layout->addWidget(table,1);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    buttons->setCenterButtons(true);
    auto* load=buttons->button(QDialogButtonBox::Ok);
    load->setObjectName("workflowLoadVersion");
    load->setText(QStringLiteral("加载此版本(&S)"));
    load->setMinimumWidth(150);
    load->setEnabled(!versions.isEmpty());
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消(&C)"));
    layout->addWidget(buttons);
    if(!versions.isEmpty())table->setCurrentCell(0,0);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(table,&QTableWidget::cellDoubleClicked,&dialog,&QDialog::accept);
    if(dialog.exec()!=QDialog::Accepted || busy_ || id!=actionId_ || !action())return;
    const int row=table->currentRow();
    if(row<0 || row>=versions.size())return;
    QString error;
    QJsonObject definition;
    if(!history.load(id,versions.at(row),definition,error)){statusBar()->showMessage(error);return;}
    loadDefinition(definition);
}

void WorkflowWindow::loadDefinition(const QJsonObject& definition)
{
    if(!action() || busy_)return;
    auto next=document_;
    QString error;
    for(auto& item:next.actions){
        if(item.id!=actionId_)continue;
        if(!restoreWorkflowDefinition(next,item,definition,error)){
            statusBar()->showMessage(error);
            return;
        }
        break;
    }
    if(next==document_){statusBar()->showMessage(QStringLiteral("当前动作已是该版本。"));return;}
    if(QJsonDocument(serialize(next)).toJson(QJsonDocument::Indented).size()>ActionStore::MaxBytes){
        statusBar()->showMessage(QStringLiteral("加载后配置将超过 8 MB，未修改当前动作。"));
        return;
    }
    document_=std::move(next);
    breakpoints_.clear();
    emit breakpointsChanged(breakpoints_);
    runtimeValues_.clear();
    pausedLocation_.clear();
    highlightedModule_.clear();
    highlightedVariable_.clear();
    highlightedSubprogram_.clear();
    scope_->setCurrentIndex(0);
    refresh();
    commit();
    statusBar()->showMessage(QStringLiteral("已加载动作定义，可以按 Ctrl+Z 撤销。"));
}

void WorkflowWindow::setDocument(const Document& document,const QString& id){
    const bool changedAction=!id.isEmpty()&&actionId_!=id;
    if(changedAction || !findAction(document,actionId_))finishDefinitionSession();
    if(preparingRun_&&(changedAction||!(document==document_)))stopRun();
    if(changedAction||!(document==document_)){undoHistory_.clear();redoHistory_.clear();}
    const auto* incoming=findAction(document,changedAction?id:actionId_);
    if(!incoming)savedDocument_.reset();
    else if(changedAction || !savedDocument_ || !action() || *action()!=*incoming ||
            document.publicSubprograms!=document_.publicSubprograms)savedDocument_=document;
    else if(document!=document_){
        // Rebase discard on external edits (placements, settings, titles, etc.).
        // A newly edited caller may depend on the new public signature. Treat
        // that external workflow change as a save boundary in that case.
        auto baseline=document;
        baseline.publicSubprograms=savedDocument_->publicSubprograms;
        bool conflict=false;
        for(auto& entry:baseline.actions){
            const auto* current=findAction(document_,entry.id);
            const auto* saved=findAction(*savedDocument_,entry.id);
            if(entry.id==actionId_ && saved)entry=*saved;
            else if(current && saved && current->steps==entry.steps && current->subprograms==entry.subprograms){
                entry.steps=saved->steps;
                entry.subprograms=saved->subprograms;
            }else if(baseline.publicSubprograms!=document.publicSubprograms &&
                     (!referencedPublicSubprograms(document,entry).isEmpty() ||
                      !referencedPublicSubprograms(baseline,entry).isEmpty()))conflict=true;
        }
        savedDocument_=conflict?document:baseline;
    }
    document_=document;committed_=document;
    toolbox_->setActions(document_.actions,changedAction);
    if(changedAction){highlightedModule_.clear();highlightedVariable_.clear();highlightedSubprogram_.clear();breakpoints_.clear();pausedLocation_.clear();actionId_=id;runtimeValues_.clear();subprogramSearch_->clear();publicSearch_->clear();variableSearch_->clear();scope_->setCurrentIndex(0);emit breakpointsChanged(breakpoints_);}refresh();updateHistoryButtons();
    if(isVisible())beginDefinitionSession();
}
void WorkflowWindow::refresh()
{
    loading_=true;const auto selected=scope_->currentData().toString();scope_->clear();scope_->addItem(QStringLiteral("主程序"),QString());
    icon_->setAppearance(document_.panel.iconColor,action()?action()->title:QString());
    if(const auto* a=action()){title_->setText(a->title);icon_->setIcon(a->icon,a->iconFile);icon_->setIconSource(a);description_->setText(a->description);for(const auto& sub:a->subprograms)scope_->addItem(sub.name,sub.name);}
    if(action())for(const auto& sub:std::as_const(document_.publicSubprograms)){
        const auto target=publicTarget(sub.name);
        scope_->addItem(ModuleToolbox::publicProgramIcon(),target,target);
    }
    realtimeSearch_->setEnabled(!busy_ && action());
    realtimeSearch_->setChecked(action() && action()->supportsRealtimeSearch);
    contextMenuEditor_->setPlainText(action()?action()->contextMenu:QString());
    contextMenuEditor_->setReadOnly(busy_ || !action());
    expandMenu_->setEnabled(!busy_ && action());
    actionHotkey_->setText(action()?action()->hotkey:QString());
    scope_->setCurrentIndex(std::max(0,scope_->findData(selected)));loading_=false;refreshSubprograms();refreshTree();refreshVariables();
}
void WorkflowWindow::refreshSubprograms()
{
    const auto selected=subprograms_->currentItem()?subprograms_->currentItem()->data(Qt::UserRole).toString():QString();
    const QSignalBlocker blocker(subprograms_);subprograms_->clear();const auto* a=action();
    static_cast<SubprogramList*>(subprograms_)->actionId=a?a->id:QString();
    const auto query=subprogramSearch_->text().trimmed();int total=0,shown=0;
    if(a)for(const auto& sub:a->subprograms){++total;if(!sub.name.contains(query,Qt::CaseInsensitive))continue;
        auto* item=new QListWidgetItem(ModuleToolbox::moduleIcon(StepType::CallSubprogram),sub.name,subprograms_);
        item->setData(Qt::UserRole,sub.name);
        item->setToolTip(QStringLiteral("%1 个顶层步骤 · %2 个变量\n拖入步骤添加调用，双击编辑，右键查看调用位置。").arg(sub.steps.size()).arg(sub.variables.size()));
        if(sub.name==scope_->currentData().toString()){auto font=item->font();font.setBold(true);item->setFont(font);}
        if(sub.name==selected)subprograms_->setCurrentItem(item);++shown;
    }
    if(!subprograms_->currentItem())for(int row=0;row<subprograms_->count();++row)
        if(subprograms_->item(row)->data(Qt::UserRole)==scope_->currentData()){subprograms_->setCurrentRow(row);break;}
    subprogramCount_->setText(QStringLiteral("显示 %1 / %2 个子程序").arg(shown).arg(total));
    const auto chosen=publicList_->currentItem()?publicList_->currentItem()->data(Qt::UserRole).toString():QString();
    const QSignalBlocker publicBlock(publicList_);
    publicList_->clear();
    static_cast<SubprogramList*>(publicList_)->actionId=a?a->id:QString();
    const auto filter=publicSearch_->text().trimmed();
    if(a)for(const auto& sub:std::as_const(document_.publicSubprograms)){
        if(!sub.name.contains(filter,Qt::CaseInsensitive))continue;
        const auto target=publicTarget(sub.name);
        auto* item=new QListWidgetItem(ModuleToolbox::publicProgramIcon(),sub.name,publicList_);
        item->setData(Qt::UserRole,target);
        item->setToolTip(QStringLiteral("公共子程序 · %1 个顶层步骤 · %2 个变量\n拖入步骤添加调用，双击编辑，右键管理。")
            .arg(sub.steps.size()).arg(sub.variables.size()));
        if(scope_->currentData()==target){
            auto font=item->font();font.setBold(true);item->setFont(font);
            if(!publicList_->currentItem())publicList_->setCurrentItem(item);
        }
        if(chosen==target)publicList_->setCurrentItem(item);
    }
    updateSubprogramTools();
    if(!highlightedSubprogram_.isEmpty() && scope_->findData(highlightedSubprogram_)<1)highlightedSubprogram_.clear();
}
void WorkflowWindow::openListedSubprogram()
{
    const auto* item=subprograms_->currentItem();if(busy_ || !item || !item->isSelected())return;const int index=scope_->findData(item->data(Qt::UserRole));
    if(index>0){scope_->setCurrentIndex(index);tree_->setFocus();}
}
void WorkflowWindow::setModulePreferencesPath(const QString& path)
{
    toolbox_->setPreferencesPath(path);
}
void WorkflowWindow::refreshTree(){loading_=true;tree_->clear();if(const auto* steps=activeSteps())appendItems(tree_->invisibleRootItem(),*steps);tree_->expandAll();loading_=false;updateHighlights();refreshBreakpointMarkers();}
void WorkflowWindow::readTree(){if(auto* steps=activeSteps())*steps=readItems(tree_->invisibleRootItem());updateHighlights();}
void WorkflowWindow::insertStep(Step step,QTreeWidgetItem* target)
{insertSteps({step},target);}
void WorkflowWindow::insertSteps(const QVector<Step>& steps,QTreeWidgetItem* target,bool before)
{
    if(isPublicTarget(scope_->currentData().toString())){
        const auto compatible=[&](const auto& self,const QVector<Step>& sequence)->bool{
            for(const auto& step:sequence){
                const auto callee=referencedSubprogram(step);
                if(!callee.isEmpty() && !isPublicTarget(callee))return false;
                if(!self(self,step.children) || !self(self,step.otherwise))return false;
            }
            return true;
        };
        if(!compatible(compatible,steps)){
            statusBar()->showMessage(QStringLiteral("请先将被调用的动作内子程序转换为公共子程序。"));
            return;
        }
    }
    if(busy_||!action())return;loading_=true;auto* parent=tree_->invisibleRootItem();int index=parent->childCount();
    if(target){if(target->data(0,BranchRole).isValid()){parent=target;index=before?0:parent->childCount();}else{parent=target->parent()?target->parent():tree_->invisibleRootItem();index=parent->indexOfChild(target)+(before?0:1);}}
    tree_->clearSelection();QTreeWidgetItem* first=nullptr;for(const auto& step:steps){auto* temporary=new QTreeWidgetItem;appendItems(temporary,{step});auto* inserted=temporary->takeChild(0);delete temporary;parent->insertChild(index++,inserted);inserted->setSelected(true);if(!first)first=inserted;}
    if(first)tree_->setCurrentItem(first,0,QItemSelectionModel::NoUpdate);
    tree_->expandAll();loading_=false;readTree();commit();
}
void WorkflowWindow::addModule(StepType type,bool edit)
{
    Step step;step.type=type;if(isConditional(type))step.value="true";if(type==StepType::Repeat)step.value="3";if(type==StepType::RunScript)step.arguments="powershell";
    if(type==StepType::PasteText)step.parameters.insert("textMode","type");
    insertStep(step,nullptr);if(edit)editStep();
}
void WorkflowWindow::editStep()
{
    if(busy_)return;auto* item=tree_->currentItem();auto* a=action();if(!item||!a||item->data(0,BranchRole).isValid())return;
    const auto scope=scope_->currentData().toString();
    auto* vars=activeVariables();
    if(!vars)return;
    auto scoped=withPublicSubprograms(document_,isPublicTarget(scope)?Action{}:*a,true);
    scoped.variables=*vars;
    const auto before=document_;
    StepDialog dialog(itemStep(item),scoped,document_,this,scope);
    if(dialog.exec()!=QDialog::Accepted || busy_ || before!=document_ ||
       scope_->currentData().toString()!=scope || tree_->currentItem()!=item)return;
    vars=activeVariables();
    if(!vars)return;
    // Variable creation belongs to the same undo record as the edited step.
    const auto& pending=*variablesInScope(scoped,scope);
    if(*vars!=pending){
        *vars=pending;
        runtimeValues_.clear();
        refreshVariables();
    }
    // Editing parameters leaves the branch structure intact. Refresh just the row
    // so the selection, nested expansion state and scroll position survive a save.
    auto display=dialog.result;
    display.children.clear();
    display.otherwise.clear();
    QTreeWidgetItem temporary;
    appendItems(&temporary,{display});
    const auto* row=temporary.child(0);
    loading_=true;
    item->setData(0,StepRole,QVariant::fromValue(dialog.result));
    item->setCheckState(0,dialog.result.enabled?Qt::Checked:Qt::Unchecked);
    item->setIcon(0,row->icon(0));
    for(int column=0;column<2;++column){
        item->setText(column,row->text(column));
        item->setToolTip(column,row->toolTip(column));
        item->setForeground(column,row->foreground(column));
    }
    loading_=false;
    readTree();
    refreshBreakpointMarkers();
    commit();
}
void WorkflowWindow::deleteStep()
{
    if(busy_)return;const auto items=selectedRoots(tree_);if(items.isEmpty())return;
    loading_=true;for(auto* item:items)delete item;loading_=false;readTree();commit();
}
void WorkflowWindow::moveStep(int delta)
{
    if(busy_)return;auto items=selectedRoots(tree_);if(items.isEmpty())return;auto* current=tree_->currentItem();
    if(delta>0)std::reverse(items.begin(),items.end());loading_=true;
    for(auto* item:items){auto* parent=item->parent()?item->parent():tree_->invisibleRootItem();const int index=parent->indexOfChild(item),next=index+delta;
        if(next<0||next>=parent->childCount()||items.contains(parent->child(next)))continue;
        parent->takeChild(index);parent->insertChild(next,item);
    }
    tree_->clearSelection();for(auto* item:items)item->setSelected(true);if(current)tree_->setCurrentItem(current,0,QItemSelectionModel::NoUpdate);
    loading_=false;readTree();commit();
}
void WorkflowWindow::copyStep()
{
    QVector<Step> steps;for(auto* item:selectedRoots(tree_))steps.append(itemStep(item));if(steps.isEmpty())return;
    auto* mime=new QMimeData;const auto bytes=QJsonDocument(serializeSteps(steps)).toJson(QJsonDocument::Indented);
    mime->setData(WorkflowMime,bytes);mime->setText(QString::fromUtf8(bytes));QApplication::clipboard()->setMimeData(mime);
}
void WorkflowWindow::cutSteps(){if(busy_||selectedRoots(tree_).isEmpty())return;copyStep();deleteStep();}
void WorkflowWindow::pasteStep(){const auto steps=clipboardSteps();if(!steps.isEmpty())insertSteps(steps,tree_->currentItem());}
void WorkflowWindow::pasteBefore(){const auto steps=clipboardSteps();if(!steps.isEmpty())insertSteps(steps,tree_->currentItem(),true);}
void WorkflowWindow::toggleSteps()
{
    if(busy_)return;const auto items=selectedRoots(tree_);if(items.isEmpty())return;
    const bool enable=std::none_of(items.cbegin(),items.cend(),[](auto* item){return item->checkState(0)==Qt::Checked;});
    loading_=true;for(auto* item:items){item->setCheckState(0,enable?Qt::Checked:Qt::Unchecked);
        for(int column=0;column<2;++column)item->setForeground(column,enable?QBrush():QBrush(QColor("#9299a3")));}
    loading_=false;readTree();commit();
}
void WorkflowWindow::convertCondition()
{
    if(busy_ || !action())return;
    const auto items=selectedRoots(tree_);
    if(items.size()!=1)return;
    auto* item=items.first();
    auto step=itemStep(item);
    if(!isConditional(step.type))return;
    if(!step.otherwise.isEmpty()){
        statusBar()->showMessage(QStringLiteral("请先移走“否则”分支中的步骤，再转换为“如果”。"));
        return;
    }
    step.type=step.type==StepType::If?StepType::IfOnly:StepType::If;
    const bool expanded=item->isExpanded();
    auto* parent=item->parent()?item->parent():tree_->invisibleRootItem();
    const int index=parent->indexOfChild(item);
    loading_=true;
    QTreeWidgetItem temporary;
    appendItems(&temporary,{step});
    auto* next=temporary.takeChild(0);
    delete parent->takeChild(index);
    parent->insertChild(index,next);
    tree_->setCurrentItem(next);
    next->setExpanded(expanded);
    for(int i=0;i<next->childCount();++i)next->child(i)->setExpanded(true);
    loading_=false;
    readTree();
    refreshBreakpointMarkers();
    commit();
}

void WorkflowWindow::groupSteps(StepType type)
{
    if(busy_||(type!=StepType::Group&&!isConditional(type)&&type!=StepType::Repeat))return;
    const auto items=selectedRoots(tree_);if(items.isEmpty())return;auto* parent=items.first()->parent()?items.first()->parent():tree_->invisibleRootItem();
    const int index=parent->indexOfChild(items.first());
    for(int i=0;i<items.size();++i)if(parent->indexOfChild(items[i])!=index+i){statusBar()->showMessage(QStringLiteral("请选择同一分支内连续的步骤。"));return;}
    Step group;group.type=type;if(isConditional(type))group.value="true";if(type==StepType::Repeat)group.value="3";
    for(auto* item:items)group.children.append(itemStep(item));loading_=true;
    for(auto* item:items)delete item;auto* temporary=new QTreeWidgetItem;appendItems(temporary,{group});auto* inserted=temporary->takeChild(0);delete temporary;
    parent->insertChild(index,inserted);tree_->clearSelection();tree_->setCurrentItem(inserted);tree_->expandAll();loading_=false;readTree();commit();
}
void WorkflowWindow::ungroupSteps()
{
    if(busy_)return;const auto items=selectedRoots(tree_);loading_=true;QVector<QTreeWidgetItem*> unwrapped;
    for(auto* item:items){auto group=itemStep(item);if(group.type!=StepType::Group)continue;
        auto* parent=item->parent()?item->parent():tree_->invisibleRootItem();int index=parent->indexOfChild(item);delete item;
        if(!group.enabled)for(auto& step:group.children)step.enabled=false;
        auto* temporary=new QTreeWidgetItem;appendItems(temporary,group.children);
        while(temporary->childCount()){auto* child=temporary->takeChild(0);parent->insertChild(index++,child);unwrapped.append(child);}delete temporary;
    }
    tree_->clearSelection();for(auto* item:unwrapped)item->setSelected(true);if(!unwrapped.isEmpty())tree_->setCurrentItem(unwrapped.first(),0,QItemSelectionModel::NoUpdate);
    tree_->expandAll();loading_=false;readTree();commit();
}
void WorkflowWindow::historyBack()
{
    if(busy_||undoHistory_.isEmpty())return;redoHistory_.append(committed_);document_=undoHistory_.takeLast();committed_=document_;
    runtimeValues_.clear();refresh();updateHistoryButtons();emit documentEdited(document_);
}
void WorkflowWindow::runSelected(bool debug,int delayMs)
{
    if(busy_||!action())return;
    QVector<Step> steps;QStringList locations;
    for(auto* item:selectedRoots(tree_)){
        steps.append(itemStep(item));
        locations.append(itemLocation(item));
    }
    if(steps.isEmpty())return;
    const auto scope=scope_->currentData().toString();const auto values=runtimeValues_;
    if(delayMs==0){emit selectionRunRequested(actionId_,steps,scope,values,debug,locations);return;}
    beginRunPreparation(debug,delayMs,[this,id=actionId_,steps,scope,values,debug,locations]{
        emit preparedSelectionRunRequested(id,steps,scope,values,debug,locations);
    });
}
void WorkflowWindow::prepareRun(bool debug,int delayMs)
{
    if(busy_||!action())return;
    if(delayMs==0){emit runRequested(actionId_,debug);return;}
    beginRunPreparation(debug,delayMs,[this,id=actionId_,debug]{emit preparedRunRequested(id,debug);});
}
void WorkflowWindow::beginRunPreparation(bool debug,int delayMs,std::function<void()> request)
{
    if(busy_||!action())return;
    const auto values=runtimeValues_;const auto scope=scope_->currentData().toString();
    setBusy(true);setRuntimeValues(values,scope);preparingRun_=true;
    debugStatus_->setText(QStringLiteral("等待 %1 秒后%2；可还原窗口点击停止取消").arg(delayMs/1000).arg(debug?QStringLiteral("调试"):QStringLiteral("运行")));
    preparationTimer_.disconnect(this);
    QElapsedTimer elapsed;elapsed.start();
    connect(&preparationTimer_,&QTimer::timeout,this,[this,id=actionId_,request=std::move(request),elapsed,delayMs]{
        if(!preparingRun_)return;
        const auto remaining=delayMs-elapsed.elapsed();if(remaining>0){preparationTimer_.start(static_cast<int>(remaining));return;}
        preparingRun_=false;setBusy(false);
        if(id==actionId_&&action())request();
    });
    preparationTimer_.start(delayMs);showMinimized();
}
void WorkflowWindow::stopRun()
{
    if(preparingRun_){preparingRun_=false;preparationTimer_.stop();setBusy(false);debugStatus_->setText(QStringLiteral("已取消等待"));return;}
    emit cancelRequested();
}
void WorkflowWindow::expandSelected(bool expand)
{
    std::function<void(QTreeWidgetItem*)> visit=[&](QTreeWidgetItem* item){item->setExpanded(expand);for(int i=0;i<item->childCount();++i)visit(item->child(i));};
    for(auto* item:selectedRoots(tree_))visit(item);
}
void WorkflowWindow::openSelected()
{
    auto* item=tree_->currentItem();if(!item||item->data(0,BranchRole).isValid())return;const auto step=itemStep(item);
    if(const auto callee=referencedSubprogram(step);!callee.isEmpty()){
        const int index=scope_->findData(callee);
        if(index>0)scope_->setCurrentIndex(index);
        else statusBar()->showMessage(QStringLiteral("子程序不存在：%1").arg(callee));
    }
    else if(isContainer(step.type))item->setExpanded(!item->isExpanded());
}
void WorkflowWindow::insertWaits()
{
    if(busy_||!action())return;const auto items=selectedRoots(tree_);
    if(items.size()<2){insertStep(Step{StepType::Wait,"500",{},{}},tree_->currentItem());return;}
    loading_=true;
    for(int i=0;i<items.size()-1;++i){auto* item=items[i];auto* parent=item->parent()?item->parent():tree_->invisibleRootItem();const int index=parent->indexOfChild(item)+1;
        if(itemStep(item).type==StepType::Wait)continue;
        if(index<parent->childCount()&&itemStep(parent->child(index)).type==StepType::Wait)continue;
        // Only insert between selected steps that belong to this same branch.
        if(std::none_of(items.cbegin()+i+1,items.cend(),[item](auto* next){return next->parent()==item->parent();}))continue;
        auto* temporary=new QTreeWidgetItem;appendItems(temporary,{Step{StepType::Wait,"500",{},{}}});auto* wait=temporary->takeChild(0);delete temporary;parent->insertChild(index,wait);
    }loading_=false;readTree();commit();
}
void WorkflowWindow::adjustDelay(QTreeWidgetItem* item,int ticks,bool coarse)
{
    if(busy_||!item||item->data(0,BranchRole).isValid())return;auto next=itemStep(item);
    const bool wait=next.type==StepType::Wait;int initial=next.postDelayMs;
    if(wait){bool ok=false;initial=next.value.toInt(&ok);
        if(!ok||initial<0||initial>60000){statusBar()->showMessage(QStringLiteral("等待时间包含变量或表达式，请在参数窗口编辑。"));return;}}
    const auto value=static_cast<int>(std::clamp<qint64>(static_cast<qint64>(initial)+static_cast<qint64>(ticks)*(coarse?500:50),0,60000));
    if(value==initial)return;if(wait)next.value=QString::number(value);else next.postDelayMs=value;
    {QSignalBlocker blocker(tree_);item->setData(0,StepRole,QVariant::fromValue(next));
        const auto delay=next.postDelayMs?QStringLiteral("  · 后续延迟 %1 ms").arg(next.postDelayMs):QString();
        if(wait)item->setToolTip(1,next.value);
        const auto detail=wait?next.value:item->toolTip(1);item->setText(1,detail.simplified().left(140)+delay);}
    readTree();commit();statusBar()->showMessage((wait?QStringLiteral("等待时间：%1 ms"):QStringLiteral("后续延迟：%1 ms")).arg(value));
}
void WorkflowWindow::historyForward()
{
    if(busy_||redoHistory_.isEmpty())return;undoHistory_.append(committed_);document_=redoHistory_.takeLast();committed_=document_;
    runtimeValues_.clear();refresh();updateHistoryButtons();emit documentEdited(document_);
}
void WorkflowWindow::updateHistoryButtons()
{
    toolbox_->setActions(document_.actions);
    undo_->setEnabled(!busy_&&!undoHistory_.isEmpty());
    redo_->setEnabled(!busy_&&!redoHistory_.isEmpty());
    const bool editable=!busy_ && action();
    definitionMenu_->setEnabled(editable);
    saveAction_->setEnabled(editable && bool(saveHandler_));
    cancelEdits_->setEnabled(editable && bool(saveHandler_));
    for(int i=0;i<definitionButtons_.size();++i)
        definitionButtons_.at(i)->setEnabled(editable && (i>=2 || !historyRoot_.isEmpty()));
}
void WorkflowWindow::refreshVariables()
{
    const auto selected=variables_->currentRow()>=0&&variables_->item(variables_->currentRow(),0)?variables_->item(variables_->currentRow(),0)->data(Qt::UserRole).toString():QString();
    auto* table=static_cast<VariableTable*>(variables_);table->actionId=action()?action()->id:QString();table->scope=scope_->currentData().toString();table->setDragEnabled(!busy_);
    variables_->setRowCount(0);const auto* vars=activeVariables();addVariable_->setEnabled(!busy_&&vars);cleanVariables_->setEnabled(!busy_&&vars&&!vars->isEmpty());if(!vars){filterVariables();sortVariables_->setEnabled(false);return;}
    for(const auto& variable:*vars){const int row=variables_->rowCount();variables_->insertRow(row);variables_->setItem(row,0,new QTableWidgetItem(variable.name));variables_->setItem(row,1,new QTableWidgetItem(variableTypeLabel(variable.type)));
        variables_->item(row,0)->setData(Qt::UserRole,variable.name);
        variables_->item(row,0)->setIcon(variableRoleIcon(variable));
        auto* tools=new QTableWidgetItem;
        tools->setFlags(busy_?Qt::NoItemFlags:Qt::ItemIsEnabled|Qt::ItemIsSelectable);
        variables_->setItem(row,variableToolsColumn,tools);
        QStringList details;if(!variable.description.isEmpty())details.append(variable.description);if(variable.input)details.append(QStringLiteral("子程序输入参数"));if(variable.output)details.append(QStringLiteral("子程序输出参数"));if(variable.state)details.append(QStringLiteral("作为状态使用"));variables_->item(row,0)->setToolTip(details.join('\n'));
        variables_->setItem(row,2,new QTableWidgetItem(runtimeValues_.contains(variable.name)?ExecutionContext::text(runtimeValues_.value(variable.name)):variable.initial));
        for(int column=0;column<variables_->columnCount();++column)variables_->item(row,column)->setFlags(variables_->item(row,column)->flags()&~Qt::ItemIsEditable);}
    for(int row=0;row<vars->size();++row)if((*vars)[row].name==selected){variables_->selectRow(row);break;}
    filterVariables();sortVariables_->setEnabled(!busy_&&vars->size()>1);
    if(!highlightedVariable_.isEmpty()&&std::none_of(vars->cbegin(),vars->cend(),[this](const auto& v){return v.name==highlightedVariable_;}))clearHighlights();
}
void WorkflowWindow::filterVariables()
{
    const auto* vars=activeVariables();const auto query=variableSearch_->text().trimmed();
    variableSearch_->setVisible((vars&&vars->size()>10)||!query.isEmpty());
    for(int row=0;row<variables_->rowCount();++row){
        const auto* name=variables_->item(row,0);const bool match=name&&(name->text()+' '+name->toolTip()).contains(query,Qt::CaseInsensitive);
        variables_->setRowHidden(row,!match);
        if(!match&&variables_->currentRow()==row){variables_->clearSelection();variables_->setCurrentCell(-1,-1);}
    }
}
void WorkflowWindow::sortVariables()
{
    if(busy_)return;auto* vars=activeVariables();if(!vars||vars->size()<2)return;const auto previous=*vars;
    std::stable_sort(vars->begin(),vars->end(),[](const Variable& left,const Variable& right){return QString::compare(left.name,right.name,Qt::CaseInsensitive)<0;});
    if(*vars==previous)return;refreshVariables();commit();
}
void WorkflowWindow::cleanVariables()
{
    if(busy_||!action())return;const auto id=action()->id;const auto scope=scope_->currentData().toString();
    const auto unused=unusedWorkflowVariables(variableScopeSnapshot(scope),scope);
    if(unused.isEmpty()){statusBar()->showMessage(QStringLiteral("没有未使用的变量。"));return;}
    QMessageBox confirm(QMessageBox::Question,QStringLiteral("清理未使用变量"),
        QStringLiteral("移除当前程序中 %1 个未使用变量？可通过撤销恢复。").arg(unused.size()),QMessageBox::Yes|QMessageBox::No,this);
    confirm.setObjectName("workflowCleanVariablesConfirm");confirm.setDetailedText(unused.join('\n'));confirm.setDefaultButton(QMessageBox::No);
    if(confirm.exec()!=QMessageBox::Yes||busy_||!action()||action()->id!=id||scope_->currentData().toString()!=scope||
       unusedWorkflowVariables(variableScopeSnapshot(scope),scope)!=unused)return;
    if(auto* vars=activeVariables())vars->removeIf([&](const Variable& v){return unused.contains(v.name);});
    for(const auto& name:unused)runtimeValues_.remove(name);
    refreshVariables();commit();
}
void WorkflowWindow::duplicateVariable(const QString& name)
{
    if(busy_)return;const auto* vars=activeVariables();if(!vars)return;
    for(const auto& variable:*vars)if(variable.name==name){
        auto copy=variable;const auto base=name.left(68)+QStringLiteral("_副本");copy.name=base;int suffix=2;
        const auto exists=[&](const QString& candidate){for(const auto& value:*vars)if(value.name==candidate)return true;return false;};
        while(exists(copy.name))copy.name=base+QString::number(suffix++);
        editVariable(true,&copy);return;
    }
}
void WorkflowWindow::highlightModule()
{
    auto* item=tree_->currentItem();if(!item||item->data(0,BranchRole).isValid())return;
    const auto key=stepTypeKey(item->data(0,StepRole).value<Step>().type);
    if(highlightedModule_==key&&highlightedVariable_.isEmpty()&&highlightedSubprogram_.isEmpty()){clearHighlights();return;}
    highlightedModule_=key;highlightedVariable_.clear();highlightedSubprogram_.clear();updateHighlights();
}
void WorkflowWindow::highlightVariable()
{
    const auto* vars=activeVariables();const int row=variables_->currentRow();if(!vars||row<0||row>=vars->size())return;
    const auto name=(*vars)[row].name;if(highlightedVariable_==name){clearHighlights();return;}
    highlightedVariable_=name;highlightedModule_.clear();highlightedSubprogram_.clear();updateHighlights();
}
void WorkflowWindow::highlightSubprogram(const QString& name)
{
    if(name.isEmpty())return;if(highlightedSubprogram_==name){clearHighlights();return;}
    highlightedSubprogram_=name;highlightedModule_.clear();highlightedVariable_.clear();updateHighlights();
}
void WorkflowWindow::clearHighlights(){highlightedModule_.clear();highlightedVariable_.clear();highlightedSubprogram_.clear();updateHighlights();}
void WorkflowWindow::updateHighlights()
{
    const QSignalBlocker blocker(tree_);int count=0;
    std::function<void(QTreeWidgetItem*,bool)> visit=[&](QTreeWidgetItem* item,bool visible){
        bool match=false;if(!item->data(0,BranchRole).isValid()){
            const auto step=item->data(0,StepRole).value<Step>();
            match=(!highlightedModule_.isEmpty()&&stepTypeKey(step.type)==highlightedModule_)||
                (!highlightedVariable_.isEmpty()&&stepUsesVariable(step,highlightedVariable_))||
                (visible && !highlightedSubprogram_.isEmpty()&&referencedSubprogram(step)==highlightedSubprogram_);
            if(match)++count;
        }
        for(int column=0;column<tree_->columnCount();++column)item->setBackground(column,match?QBrush(QColor("#ffe7a0")):QBrush());
        for(int i=0;i<item->childCount();++i)visit(item->child(i),visible && item->isExpanded());
    };
    for(int i=0;i<tree_->topLevelItemCount();++i)visit(tree_->topLevelItem(i),true);
    QString message;
    if(!highlightedSubprogram_.isEmpty())message=QStringLiteral("子程序 %1：%2 个调用步骤").arg(highlightedSubprogram_).arg(count);
    else if(!highlightedVariable_.isEmpty())message=QStringLiteral("变量 %1：%2 个步骤；再次按 H 清除").arg(highlightedVariable_).arg(count);
    else if(!highlightedModule_.isEmpty())message=QStringLiteral("相同模块：%1 个步骤；再次按 H 清除").arg(count);
    if(!message.isEmpty())statusBar()->showMessage(message);
    else if(!highlightMessage_.isEmpty()&&statusBar()->currentMessage()==highlightMessage_)statusBar()->clearMessage();
    highlightMessage_=message;
}
void WorkflowWindow::editVariable(bool create,const Variable* prototype)
{
    auto* target=action();
    if(busy_ || !target)return;
    const int row=variables_->currentRow();
    if(!create && row<0)return;
    const auto scope=scope_->currentData().toString();
    const auto before=document_;
    auto draft=variableScopeSnapshot(scope);
    if(editVariableDialog(this,draft,scope,create ? -1 : row,prototype)){
        if(busy_ || document_!=before || scope_->currentData()!=scope || !action())return;
        if(isPublicTarget(scope)){
            const auto variables=*variablesInScope(draft,scope);
            if(!create){
                const auto oldName=activeVariables()->at(row).name;
                const auto nextName=variables.at(row).name;
                QString error;
                if(oldName!=nextName && !renamePublicVariable(document_,scope,oldName,nextName,error)){
                    statusBar()->showMessage(error);return;
                }
            }
            *activeVariables()=variables;
        }else *action()=std::move(draft);
        runtimeValues_.clear();
        refreshTree();
        refreshVariables();
        variables_->selectRow(create ? activeVariables()->size()-1 : row);
        commit();
    }
}
void WorkflowWindow::selectPublicSubprogram(const QString& target)
{
    runtimeValues_.clear();
    clearHighlights();
    publicSearch_->clear();
    toolTabs_->setCurrentIndex(2);
    refresh();
    scope_->setCurrentIndex(qMax(0,scope_->findData(target)));
    commit();
}

void WorkflowWindow::addPublicSubprogram()
{
    if(busy_ || !action() || document_.publicSubprograms.size()>=100)return;
    const auto id=actionId_;
    bool ok=false;
    const auto name=QInputDialog::getText(this,QStringLiteral("创建公共子程序"),
        QStringLiteral("名称"),QLineEdit::Normal,{},&ok).trimmed();
    if(!ok || busy_ || !action() || actionId_!=id || document_.publicSubprograms.size()>=100)return;
    if(!validVariableName(name)){
        statusBar()->showMessage(QStringLiteral("子程序名需以字母、中文或下划线开始，最多 80 字符。"));return;
    }
    const auto target=publicTarget(name);
    if(scope_->findData(target)>0){statusBar()->showMessage(QStringLiteral("公共子程序名已存在。"));return;}
    document_.publicSubprograms.append({name,{},{}});
    selectPublicSubprogram(target);
}

void WorkflowWindow::convertToPublic(const QString& name)
{
    if(busy_ || !action() || name.isEmpty())return;
    QString target,error;
    if(!publishLocalSubprogram(document_,actionId_,name,target,error)){statusBar()->showMessage(error);return;}
    selectPublicSubprogram(target);
    statusBar()->showMessage(QStringLiteral("已转换为公共子程序“%1”，可在其他动作中调用。").arg(subprogramName(target)));
}

void WorkflowWindow::copyPublicToLocal(const QString& target,bool replaceStep)
{
    if(busy_ || !action() || !isPublicTarget(target))return;
    auto* item=tree_->currentItem();
    if(replaceStep && (isPublicTarget(scope_->currentData().toString()) || !item ||
                       referencedSubprogram(itemStep(item))!=target))return;
    QString name,error;
    const auto bundle=workflowSubprogramBundle(withPublicSubprograms(document_,{},true),target,error);
    if(bundle.isEmpty() || !importWorkflowSubprogramBundle(*action(),bundle,name,error)){
        statusBar()->showMessage(error);return;
    }
    if(!replaceStep){
        toolTabs_->setCurrentIndex(1);
        selectImportedSubprogram(name);
    }else{
        auto step=itemStep(item);
        setCallTarget(step,name);
        {
            const QSignalBlocker blocker(tree_);
            item->setData(0,StepRole,QVariant::fromValue(step));
        }
        readTree();
        subprogramSearch_->clear();
        refresh();
        commit();
    }
    statusBar()->showMessage(QStringLiteral("已创建独立的动作内子程序“%1”。").arg(name));
}

bool WorkflowWindow::revealDebugStep(const Document& document,const QString& id,const QString& scope,
                                     const QString& location,QString& error)
{
    error.clear();
    if(busy_ || preparingRun_){error=QStringLiteral("编辑器正在运行或等待执行。");return false;}
    if(id==actionId_ && document_!=document){
        error=QStringLiteral("编辑器内容已变化，请重新调试。");
        statusBar()->showMessage(error);
        return false;
    }
    if(id!=actionId_ && savedDocument_ && *savedDocument_!=document_){
        error=QStringLiteral("请先保存或取消当前动作的修改。");
        statusBar()->showMessage(error);
        return false;
    }
    // Reuse an open editor so navigating within an action preserves undo,
    // breakpoints, runtime values and in-progress edits.
    if(id!=actionId_)setDocument(document,id);
    if(!selectStepLocation(scope,location)){
        error=QStringLiteral("未找到日志对应的步骤。");
        return false;
    }
    if(isMinimized())showNormal();else show();
    raise();activateWindow();
    tree_->scrollToItem(tree_->currentItem(),QAbstractItemView::PositionAtCenter);
    tree_->setFocus(Qt::ShortcutFocusReason);
    statusBar()->showMessage(QStringLiteral("已定位调试步骤 %1").arg(location));
    return true;
}

bool WorkflowWindow::selectStepLocation(const QString& scope,const QString& location)
{
    const int index=scope_->findData(scope);
    if(index<0 || location.isEmpty())return false;
    scope_->setCurrentIndex(index);
    for(QTreeWidgetItemIterator it(tree_);*it;++it){
        auto* item=*it;
        if(itemLocation(item)!=location)continue;
        for(auto* parent=item->parent();parent;parent=parent->parent())parent->setExpanded(true);
        tree_->setCurrentItem(item,0,QItemSelectionModel::ClearAndSelect|QItemSelectionModel::Rows);
        tree_->scrollToItem(item,QAbstractItemView::PositionAtCenter);
        tree_->setFocus(Qt::ShortcutFocusReason);
        return true;
    }
    return false;
}

void WorkflowWindow::findSubprogramUsages(const QString& name)
{
    if(busy_ || !action() || scope_->findData(name)<=0 || isPublicTarget(name))return;
    const auto snapshot=*action();
    const auto usage=chooseSubprogramUsage(this,name,localSubprogramUsages(snapshot,name));
    if(!usage || busy_)return;
    if(!action() || *action()!=snapshot || !selectStepLocation(usage->scope,usage->location)){
        statusBar()->showMessage(QStringLiteral("动作已变更，请重新查找使用情况。"));
        return;
    }
    clearHighlights();
    highlightSubprogram(name);
    refreshBreakpointMarkers();
    statusBar()->showMessage(QStringLiteral("已定位 %1 · %2").arg(name,usage->location));
}

void WorkflowWindow::findPublicUsers(const QString& target)
{
    if(!action() || busy_ || !isPublicTarget(target))return;
    const auto users=publicSubprogramUsers(document_,target);
    QDialog dialog(this);
    dialog.setObjectName("publicSubprogramUsers");
    dialog.setWindowTitle(QStringLiteral("查找使用此子程序的动作"));
    dialog.resize(430,330);
    auto* layout=new QVBoxLayout(&dialog);
    auto* title=new QLabel(QStringLiteral("“%1”被 %2 个动作直接或间接引用（含停用步骤）")
        .arg(subprogramName(target)).arg(users.size()));
    title->setWordWrap(true);
    layout->addWidget(title);
    auto* list=new QListWidget;
    list->setObjectName("publicUserActions");
    for(const auto& id:users)if(const auto* entry=findAction(document_,id)){
        auto* item=new QListWidgetItem(entry->title,list);
        item->setToolTip(id+QStringLiteral("\n")+entry->description);
        item->setData(Qt::UserRole,id);
        if(id==actionId_){auto font=item->font();font.setBold(true);item->setFont(font);}
    }
    layout->addWidget(list,1);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Open|QDialogButtonBox::Close);
    buttons->button(QDialogButtonBox::Open)->setText(QStringLiteral("打开动作"));
    buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("关闭"));
    buttons->button(QDialogButtonBox::Open)->setEnabled(!users.isEmpty());
    if(!users.isEmpty())list->setCurrentRow(0);
    layout->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(list,&QListWidget::itemDoubleClicked,&dialog,&QDialog::accept);
    if(dialog.exec()!=QDialog::Accepted || busy_ || !list->currentItem())return;
    const auto id=list->currentItem()->data(Qt::UserRole).toString();
    if(!findAction(document_,id))return;
    if(id!=actionId_){
        if(saveHandler_ && (!applyHotkey() || !flushAction()))return;
        const auto snapshot=document_;
        setDocument(snapshot,id);
    }
    scope_->setCurrentIndex(0);
    clearHighlights();
    highlightSubprogram(target);
}

void WorkflowWindow::deletePublicSubprogram(const QString& target)
{
    if(busy_ || !action() || !isPublicTarget(target))return;
    const auto before=document_;
    auto next=before;
    QString error;
    if(!removePublicSubprogram(next,target,error)){statusBar()->showMessage(error);return;}
    QMessageBox message(QMessageBox::Question,QStringLiteral("删除公共子程序"),
        QStringLiteral("删除公共子程序“%1”及其步骤和变量？可通过撤销恢复。").arg(subprogramName(target)),
        QMessageBox::Yes|QMessageBox::No,this);
    message.setDefaultButton(QMessageBox::No);
    message.setObjectName("deletePublicSubprogramConfirm");
    if(message.exec()!=QMessageBox::Yes || busy_ || before!=document_ || !action())return;
    document_=std::move(next);
    runtimeValues_.clear();
    clearHighlights();
    refresh();
    commit();
}

void WorkflowWindow::showPublicMenu(const QString& target,const QPoint& position)
{
    if(busy_ || !action())return;
    QMenu menu(this);
    menu.setObjectName("workflowPublicMenu");
    if(target.isEmpty()){
        menu.addAction(QStringLiteral("创建公共子程序"),this,&WorkflowWindow::addPublicSubprogram)
            ->setEnabled(createPublic_->isEnabled());
    }else if(isPublicTarget(target) && scope_->findData(target)>0){
        menu.addAction(ModuleToolbox::moduleIcon(StepType::Group),QStringLiteral("查找使用此子程序的动作"),
            this,[this,target]{findPublicUsers(target);});
        menu.addAction(ModuleToolbox::moduleIcon(StepType::CallSubprogram),QStringLiteral("复制为动作内子程序"),
            this,[this,target]{copyPublicToLocal(target,false);});
        menu.addAction(QStringLiteral("高亮步骤"),this,[this,target]{highlightSubprogram(target);});
        menu.addSeparator();
        menu.addAction(QStringLiteral("重命名子程序"),this,[this,target]{
            const int index=scope_->findData(target);
            if(index>0){scope_->setCurrentIndex(index);nameSubprogram(false);}
        });
        menu.addAction(QStringLiteral("复制名称"),this,[target]{QApplication::clipboard()->setText(subprogramName(target));});
        menu.addAction(QStringLiteral("导出子程序…"),this,[this,target]{
            const int index=scope_->findData(target);
            if(index>0){scope_->setCurrentIndex(index);exportSubprogram();}
        });
        menu.addSeparator();
        menu.addAction(QStringLiteral("删除"),this,[this,target]{deletePublicSubprogram(target);});
    }else return;
    menu.exec(position);
}

void WorkflowWindow::addSubprogram()
{
    if(busy_)return;auto* a=action();if(!a)return;
    if(a->subprograms.size()>=100){statusBar()->showMessage(QStringLiteral("子程序数量超过 100。"));return;}
    bool ok=false;const auto name=QInputDialog::getText(this,QStringLiteral("创建子程序"),QStringLiteral("名称"),QLineEdit::Normal,{},&ok).trimmed();if(!ok||!validVariableName(name))return;
    for(const auto& sub:a->subprograms)if(sub.name==name)return;a->subprograms.append({name,{}});subprogramSearch_->clear();refresh();scope_->setCurrentIndex(scope_->findData(name));commit();
}
void WorkflowWindow::showSubprogramMenu()
{
    showSubprogramMenu(scope_->currentData().toString(),scope_->mapToGlobal(QPoint(0,scope_->height())));
}
void WorkflowWindow::showSubprogramMenu(const QString& name,const QPoint& position)
{
    if(isPublicTarget(name)){showPublicMenu(name,position);return;}
    if(busy_||!action())return;const bool selected=!name.isEmpty()&&scope_->findData(name)>0;
    const auto inScope=[this,name](const std::function<void()>& callback){const int index=scope_->findData(name);if(index>0){scope_->setCurrentIndex(index);callback();}};
    QMenu menu(this);
    menu.setObjectName("workflowLocalMenu");
    menu.addAction(programToolIcon(ProgramTool::Highlight),QStringLiteral("高亮调用步骤"),this,[this,name]{highlightSubprogram(name);})->setEnabled(selected);
    menu.addAction(programToolIcon(ProgramTool::Usage),QStringLiteral("查找使用情况(&U)"),this,
        [this,name]{findSubprogramUsages(name);})->setEnabled(selected);
    menu.addSeparator();
    menu.addAction(programToolIcon(ProgramTool::Edit),QStringLiteral("重命名子程序"),this,[this,inScope]{inScope([this]{nameSubprogram(false);});})->setEnabled(selected);
    menu.addAction(ModuleToolbox::publicProgramIcon(),QStringLiteral("转换为公共子程序"),this,
        [this,name]{convertToPublic(name);})->setEnabled(selected && document_.publicSubprograms.size()<100);
    menu.addAction(programToolIcon(ProgramTool::Copy),QStringLiteral("创建副本"),this,[this,inScope]{inScope([this]{nameSubprogram(true);});})->setEnabled(selected);
    menu.addAction(programToolIcon(ProgramTool::Copy),QStringLiteral("复制子程序"),this,[this,inScope]{inScope([this]{copySubprogram();});})->setEnabled(selected);
    menu.addAction(programToolIcon(ProgramTool::Copy),QStringLiteral("复制名称"),this,[name]{QApplication::clipboard()->setText(name);})->setEnabled(selected);
    menu.addAction(QStringLiteral("粘贴子程序"),this,&WorkflowWindow::pasteSubprogram)->setEnabled(!clipboardSubprogramBundle().isEmpty());
    menu.addSeparator();menu.addAction(QStringLiteral("导出子程序…"),this,[this,inScope]{inScope([this]{exportSubprogram();});})->setEnabled(selected);
    menu.addAction(programToolIcon(ProgramTool::Import),QStringLiteral("从文件导入…"),this,&WorkflowWindow::importSubprogram);
    menu.addAction(programToolIcon(ProgramTool::Clean),QStringLiteral("清理未使用子程序…"),this,&WorkflowWindow::cleanSubprograms)->setEnabled(!action()->subprograms.isEmpty());
    menu.addSeparator();menu.addAction(programToolIcon(ProgramTool::Remove),QStringLiteral("删除子程序"),this,[this,name]{deleteSubprogram(name);})->setEnabled(selected);
    menu.exec(position);
}
void WorkflowWindow::copySubprogram()
{
    if(busy_||!action())return;const auto name=scope_->currentData().toString();if(name.isEmpty())return;
    QString error;const auto bundle=workflowSubprogramBundle(withPublicSubprograms(document_,*action(),true),name,error);
    if(bundle.isEmpty()){statusBar()->showMessage(error);return;}
    const auto bytes=QJsonDocument(bundle).toJson(QJsonDocument::Indented);
    if(bytes.size()>8*1024*1024){statusBar()->showMessage(QStringLiteral("子程序剪贴板数据超过 8 MiB。"));return;}
    auto* mime=new QMimeData;mime->setData(SubprogramMime,bytes);mime->setText(QString::fromUtf8(bytes));QApplication::clipboard()->setMimeData(mime);
    statusBar()->showMessage(QStringLiteral("已复制子程序及 %1 个依赖，可粘贴到其他动作。").arg(bundle.value("subprograms").toArray().size()-1));
}
void WorkflowWindow::pasteSubprogram()
{
    if(busy_||!action())return;QString selected,error;
    if(!importWorkflowSubprogramBundle(*action(),clipboardSubprogramBundle(),selected,error)){statusBar()->showMessage(error);return;}
    selectImportedSubprogram(selected);
}
void WorkflowWindow::selectImportedSubprogram(const QString& name)
{
    runtimeValues_.clear();highlightedModule_.clear();highlightedVariable_.clear();highlightedSubprogram_.clear();subprogramSearch_->clear();refresh();scope_->setCurrentIndex(std::max(0,scope_->findData(name)));commit();
}
void WorkflowWindow::exportSubprogram()
{
    if(busy_||!action())return;const auto name=scope_->currentData().toString();if(name.isEmpty())return;
    QString error;const auto bundle=workflowSubprogramBundle(withPublicSubprograms(document_,*action(),true),name,error);
    if(bundle.isEmpty()){statusBar()->showMessage(error);return;}
    const auto path=QFileDialog::getSaveFileName(this,QStringLiteral("导出子程序"),name+".apsub.json",QStringLiteral("ActionPanel 子程序 (*.apsub.json);;JSON 文件 (*.json)"));
    if(path.isEmpty())return;
    if(!saveWorkflowSubprogramBundle(path,bundle,error)){statusBar()->showMessage(error);return;}
    statusBar()->showMessage(QStringLiteral("已导出子程序及依赖：%1").arg(path));
}
void WorkflowWindow::importSubprogram()
{
    if(busy_||!action())return;
    const auto path=QFileDialog::getOpenFileName(this,QStringLiteral("导入子程序"),{},QStringLiteral("ActionPanel 子程序 (*.apsub.json);;JSON 文件 (*.json)"));
    if(path.isEmpty())return;QJsonObject bundle;QString selected,error;
    if(!loadWorkflowSubprogramBundle(path,bundle,error)||!importWorkflowSubprogramBundle(*action(),bundle,selected,error)){
        statusBar()->showMessage(error);return;
    }
    selectImportedSubprogram(selected);
}
void WorkflowWindow::cleanSubprograms()
{
    if(busy_||!action())return;const auto unused=unusedWorkflowSubprograms(*action());
    if(unused.isEmpty()){statusBar()->showMessage(QStringLiteral("没有未使用的子程序（含停用调用）。"));return;}
    QMessageBox confirm(QMessageBox::Question,QStringLiteral("清理未使用子程序"),
        QStringLiteral("移除 %1 个从主程序不可达的子程序？可通过撤销恢复。").arg(unused.size()),QMessageBox::Yes|QMessageBox::No,this);
    confirm.setInformativeText(QStringLiteral("停用步骤引用的子程序也会保留。"));confirm.setDetailedText(unused.join('\n'));confirm.setDefaultButton(QMessageBox::No);
    if(confirm.exec()!=QMessageBox::Yes)return;
    removeUnusedWorkflowSubprograms(*action());selectImportedSubprogram(scope_->currentData().toString());
}
void WorkflowWindow::nameSubprogram(bool duplicate)
{
    if(busy_||!action())return;const auto oldName=scope_->currentData().toString();if(oldName.isEmpty())return;
    QDialog dialog(this);dialog.setWindowTitle(duplicate?QStringLiteral("创建子程序副本"):QStringLiteral("重命名子程序"));dialog.resize(440,180);
    const bool shared=isPublicTarget(oldName);
    if(shared && duplicate)return;
    const auto before=document_;
    auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;auto* name=new QLineEdit(subprogramName(oldName));name->setObjectName("subprogramName");
    if(duplicate){auto base=oldName.left(70)+QStringLiteral("_副本");auto candidate=base;int number=2;
        const auto exists=[this](const QString& value){for(const auto& sub:action()->subprograms)if(sub.name==value)return true;return false;};
        while(exists(candidate))candidate=base+QString::number(number++);name->setText(candidate);}
    name->setMaxLength(80);form->addRow(QStringLiteral("名称"),name);layout->addLayout(form);
    auto* error=new QLabel;error->setObjectName("subprogramNameError");error->setWordWrap(true);layout->addWidget(error);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QString selected=oldName;connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{
        selected=name->text().trimmed();QString message;
        if(busy_ || before!=document_ || scope_->currentData()!=oldName || !action()){dialog.reject();return;}
        if(shared){
            if(!renamePublicSubprogram(document_,oldName,selected,message)){error->setText(message);return;}
            selected=publicTarget(selected);
            dialog.accept();
            return;
        }
        if(!(duplicate?duplicateWorkflowSubprogram(*action(),oldName,selected,message):renameWorkflowSubprogram(*action(),oldName,selected,message))){error->setText(message);return;}
        dialog.accept();});
    name->selectAll();name->setFocus();if(dialog.exec()!=QDialog::Accepted)return;
    if(shared){selectPublicSubprogram(selected);return;}
    runtimeValues_.clear();highlightedModule_.clear();highlightedVariable_.clear();highlightedSubprogram_.clear();subprogramSearch_->clear();refresh();scope_->setCurrentIndex(scope_->findData(selected));commit();
}
void WorkflowWindow::updateSubprogramTools()
{
    const auto* current=subprograms_->currentItem();
    const bool editable=!busy_ && action();
    const bool selected=editable && current && current->isSelected();
    createPublic_->setEnabled(editable && document_.publicSubprograms.size()<100);
    browseShared_->setEnabled(editable);
    editListed_->setEnabled(selected);
    deleteListed_->setEnabled(selected);
    createListed_->setEnabled(editable && action()->subprograms.size()<100);
    importListed_->setEnabled(editable && action()->subprograms.size()<100);
    cleanListed_->setEnabled(editable && !action()->subprograms.isEmpty());
}
void WorkflowWindow::deleteSubprogram(const QString& name)
{
    if(busy_ || !action() || name.isEmpty())return;
    const auto before=*action();
    auto next=before;
    QString error;
    if(!removeWorkflowSubprogram(next,name,error)){
        statusBar()->showMessage(error);
        return;
    }
    QMessageBox message(QMessageBox::Question,QStringLiteral("删除子程序"),
        QStringLiteral("删除“%1”及其步骤和变量？可通过撤销恢复。").arg(name),
        QMessageBox::Yes|QMessageBox::No,this);
    message.setDefaultButton(QMessageBox::No);
    message.setObjectName("deleteSubprogramConfirm");
    if(message.exec()!=QMessageBox::Yes || busy_ || !action() || *action()!=before)return;
    *action()=std::move(next);
    runtimeValues_.clear();
    highlightedModule_.clear();
    highlightedVariable_.clear();
    highlightedSubprogram_.clear();
    refresh();
    commit();
}
void WorkflowWindow::commit()
{
    if(loading_||busy_||document_==committed_)return;
    icon_->setIconSource(action());
    undoHistory_.append(committed_);if(undoHistory_.size()>100)undoHistory_.removeFirst();redoHistory_.clear();committed_=document_;
    updateHistoryButtons();statusBar()->showMessage(QStringLiteral("修改已提交自动保存"));emit documentEdited(document_);
}
void WorkflowWindow::setBusy(bool busy)
{
    // A runner starting elsewhere or completing supersedes a pending editor run.
    if(preparingRun_){preparingRun_=false;preparationTimer_.stop();}
    const bool wasBusy=busy_;if(busy&&!wasBusy)restoreTreeFocus_=tree_->hasFocus();
    busy_=busy;
    subprograms_->setEnabled(!busy);
    publicList_->setEnabled(!busy);
    updateSubprogramTools();
    tree_->setEnabled(!busy);toolbox_->setEnabled(!busy);title_->setReadOnly(busy);icon_->setEnabled(!busy);description_->setReadOnly(busy);
    realtimeSearch_->setEnabled(!busy && action());
    contextMenuEditor_->setReadOnly(busy || !action());
    expandMenu_->setEnabled(!busy && action());
    variables_->setDragEnabled(!busy);
    for(int row=0;row<variables_->rowCount();++row){
        auto* tools=variables_->item(row,variableToolsColumn);
        tools->setFlags(busy?Qt::NoItemFlags:Qt::ItemIsEnabled|Qt::ItemIsSelectable);
    }
    sortVariables_->setEnabled(!busy&&activeVariables()&&activeVariables()->size()>1);
    addVariable_->setEnabled(!busy&&activeVariables());cleanVariables_->setEnabled(!busy&&activeVariables()&&!activeVariables()->isEmpty());
    actionHotkey_->setReadOnly(busy);applyActionHotkey_->setEnabled(!busy);
    run_->setEnabled(!busy);debug_->setEnabled(!busy);resume_->setEnabled(false);step_->setEnabled(false);stepOver_->setEnabled(false);stepOut_->setEnabled(false);runToCursor_->setEnabled(false);stop_->setEnabled(busy);updateHistoryButtons();
    if(busy){runtimeValues_.clear();callStack_->clear();pausedLocation_.clear();refreshVariables();}else{pausedLocation_.clear();callStack_->clear();refreshBreakpointMarkers();if(wasBusy&&restoreTreeFocus_&&isActiveWindow())tree_->setFocus();}
    debugStatus_->setText(busy?QStringLiteral("运行中"):QStringLiteral("准备就绪"));
}
void WorkflowWindow::setDebugState(const QString& location,const QVariantMap& values,const QString& scope,const QStringList& callStack)
{
    setRuntimeValues(values,scope);
    pausedLocation_=location;
    debugStatus_->setText(QStringLiteral("已暂停：")+location);
    callStack_->clear();
    if(callStack.isEmpty())callStack_->addItem(location);
    else callStack_->addItems(callStack);
    resume_->setEnabled(true);step_->setEnabled(true);stepOver_->setEnabled(true);stepOut_->setEnabled(true);runToCursor_->setEnabled(true);
    refreshBreakpointMarkers();
    if(isMinimized()){showNormal();raise();activateWindow();}
}
QString WorkflowWindow::itemLocation(QTreeWidgetItem* item) const
{
    if(!item||item->data(0,BranchRole).isValid())return {};
    QStringList segments;
    QTreeWidgetItem* cur=item;
    while(cur){
        if(cur->data(0,BranchRole).isValid()){
            const QString branch=cur->data(0,BranchRole).toString();
            if(auto* owner=cur->parent(); owner && isConditional(owner->data(0,StepRole).value<Step>().type)){
                segments.prepend(branch==QStringLiteral("otherwise")?QStringLiteral("否则"):QStringLiteral("如果"));
            }
            cur=cur->parent();
            continue;
        }
        QTreeWidgetItem* parent=cur->parent()?cur->parent():tree_->invisibleRootItem();
        const int idx=parent->indexOfChild(cur);
        if(idx<0)return {};
        segments.prepend(QString::number(idx+1));
        cur=cur->parent();
    }
    const QString scope=scope_->currentData().toString();
    const QString root=scope.isEmpty()?QStringLiteral("主程序"):(QStringLiteral("子程序/")+scope);
    return root+QLatin1Char('/')+segments.join(QLatin1Char('/'));
}
void WorkflowWindow::toggleBreakpoint()
{
    auto* item=tree_->currentItem();
    if(!item||item->data(0,BranchRole).isValid())return;
    const QString loc=itemLocation(item);
    if(loc.isEmpty())return;
    if(breakpoints_.contains(loc))breakpoints_.remove(loc);
    else breakpoints_.insert(loc);
    refreshBreakpointMarkers();
    emit breakpointsChanged(breakpoints_);
    statusBar()->showMessage(breakpoints_.contains(loc)?QStringLiteral("已设置断点：%1").arg(loc):QStringLiteral("已取消断点：%1").arg(loc));
}
void WorkflowWindow::runToCursor()
{
    auto* item=tree_->currentItem();
    if(!item||item->data(0,BranchRole).isValid())return;
    const QString loc=itemLocation(item);
    if(loc.isEmpty())return;
    if(busy_){
        resume_->setEnabled(false);step_->setEnabled(false);stepOver_->setEnabled(false);stepOut_->setEnabled(false);runToCursor_->setEnabled(false);
    }
    emit runToCursorRequested(loc);
}
void WorkflowWindow::refreshBreakpointMarkers()
{
    const QSignalBlocker blocker(tree_);
    std::function<void(QTreeWidgetItem*)> visit=[&](QTreeWidgetItem* parent){
        for(int i=0;i<parent->childCount();++i){
            auto* child=parent->child(i);
            if(!child->data(0,BranchRole).isValid()){
                const QString loc=itemLocation(child);
                const bool hasBp=breakpoints_.contains(loc);
                const bool isPaused=!pausedLocation_.isEmpty()&&loc==pausedLocation_;
                QString text=child->text(0);
                if(text.startsWith(QStringLiteral("● ")))text=text.mid(2);
                if(text.startsWith(QStringLiteral("▶ ")))text=text.mid(2);
                if(isPaused)child->setText(0,QStringLiteral("▶ ")+text);
                else if(hasBp)child->setText(0,QStringLiteral("● ")+text);
                else child->setText(0,text);
                if(isPaused){
                    child->setBackground(0,QColor("#fef08a"));child->setBackground(1,QColor("#fef08a"));
                }else if(hasBp){
                    child->setBackground(0,QColor("#fee2e2"));child->setBackground(1,QColor("#fee2e2"));
                }else if(highlightedModule_.isEmpty()&&highlightedVariable_.isEmpty()&&highlightedSubprogram_.isEmpty()){
                    child->setBackground(0,QBrush());child->setBackground(1,QBrush());
                }
            }
            visit(child);
        }
    };
    visit(tree_->invisibleRootItem());
}
void WorkflowWindow::setRuntimeValues(const QVariantMap& values,const QString& scope){const int index=scope_->findData(scope);if(index>=0&&index!=scope_->currentIndex())scope_->setCurrentIndex(index);runtimeValues_=values;refreshVariables();}
void WorkflowWindow::setDebugLogPath(const QString& path){debugLogPath_=path;debugLogButton_->setEnabled(!path.isEmpty());debugLogButton_->setToolTip(path);}
void WorkflowWindow::closeEvent(QCloseEvent* event){if(preparingRun_)stopRun();finishDefinitionSession();savedDocument_.reset();event->ignore();hide();}
} // namespace ap
