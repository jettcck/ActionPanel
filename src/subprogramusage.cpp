#include "subprogramusage.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace ap {
std::optional<SubprogramUsage> chooseSubprogramUsage(QWidget* parent,const QString& name,
                                                     const QVector<SubprogramUsage>& usages)
{
    QDialog dialog(parent);
    dialog.setObjectName("subprogramUsageDialog");
    dialog.setWindowTitle(QStringLiteral("查找使用情况 · ")+name);
    dialog.resize(654,414);
    dialog.setStyleSheet(QStringLiteral(
        "QDialog#subprogramUsageDialog{background:white;}"
        "QLabel#usageTitle{font-size:16px;font-weight:600;}"
        "QLabel#usageCount{color:#677385;}"
        "QLineEdit#usageFilter{background:white;border:1px solid #a9b4c2;border-radius:0;padding:5px 7px;}"
        "QLineEdit#usageFilter:focus{border-color:#478fff;}"
        "QTreeWidget#usageResults{background:white;border:1px solid #c6ced9;outline:none;}"
        "QTreeWidget#usageResults::item{height:31px;padding:0 3px;}"
        "QTreeWidget#usageResults::item:selected{background:#dceeff;color:#103762;}"
        "QTreeWidget#usageResults::item:hover:!selected{background:#f1f6fc;}"
        "QHeaderView::section{background:#f6f7fa;color:#344356;font-weight:normal;padding:5px 7px;border:0;border-bottom:1px solid #ccd5de;}"
        "QPushButton{padding:6px 16px;background:white;border:1px solid #699cee;border-radius:1px;color:#1c4c91;}"
        "QPushButton:disabled{color:#a5b1c2;border-color:#c6ced9;}"
        "QPushButton:hover{background:#eaf4ff;}"));
    auto* layout=new QVBoxLayout(&dialog);
    layout->setContentsMargins(16,14,16,14);
    layout->setSpacing(9);
    auto* heading=new QHBoxLayout;
    auto* title=new QLabel(name);
    title->setObjectName("usageTitle");
    title->setTextFormat(Qt::PlainText);
    title->setToolTip(name);
    title->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    heading->addWidget(title,1);
    auto* count=new QLabel;
    count->setObjectName("usageCount");
    heading->addWidget(count);
    layout->addLayout(heading);
    auto* filter=new QLineEdit;
    filter->setObjectName("usageFilter");
    filter->setClearButtonEnabled(true);
    filter->setPlaceholderText(QStringLiteral("筛选调用位置、类型、状态或注释"));
    filter->setAccessibleName(filter->placeholderText());
    layout->addWidget(filter);
    auto* results=new QTreeWidget;
    results->setObjectName("usageResults");
    results->setAccessibleName(QStringLiteral("调用步骤"));
    results->setHeaderLabels({QStringLiteral("调用位置"),QStringLiteral("类型"),QStringLiteral("状态"),QStringLiteral("注释")});
    results->setRootIsDecorated(false);
    results->setUniformRowHeights(true);
    results->setSelectionMode(QAbstractItemView::SingleSelection);
    results->setEditTriggers(QAbstractItemView::NoEditTriggers);
    results->header()->setDefaultAlignment(Qt::AlignLeft|Qt::AlignVCenter);
    results->header()->setSectionsMovable(false);
    results->setColumnWidth(0,231);
    results->setColumnWidth(1,134);
    results->setColumnWidth(2,62);
    for(const auto& usage:usages){
        const auto kind=usage.type==StepType::HttpRequest?QStringLiteral("SSE 回调"):
            usage.type==StepType::WebSocketClient?QStringLiteral("WebSocket 回调"):
            usage.scope==name?QStringLiteral("递归调用"):QStringLiteral("运行子程序");
        auto* row=new QTreeWidgetItem(results,{usage.location,kind,
            usage.enabled?QStringLiteral("启用"):QStringLiteral("停用"),usage.note.simplified()});
        row->setSizeHint(0,QSize(0,qMax(31,results->fontMetrics().height()+10)));
        row->setToolTip(0,usage.location);
        row->setToolTip(3,QStringLiteral("<qt>")+usage.note.toHtmlEscaped().replace('\n',"<br>")+"</qt>");
        if(!usage.enabled)row->setForeground(2,QColor("#b44536"));
    }
    layout->addWidget(results,1);
    auto* footer=new QHBoxLayout;
    auto* hint=new QLabel;
    hint->setObjectName("usageHint");
    hint->setWordWrap(true);
    footer->addWidget(hint,1);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Open|QDialogButtonBox::Close);
    auto* open=buttons->button(QDialogButtonBox::Open);
    open->setObjectName("openUsage");
    open->setText(QStringLiteral("定位步骤"));
    open->setDefault(true);
    buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("关闭"));
    footer->addWidget(buttons);
    layout->addLayout(footer);
    const auto selected=[results]{
        auto* item=results->currentItem();
        return item && item->isSelected() && !item->isHidden()?results->indexOfTopLevelItem(item):-1;
    };
    const auto applyFilter=[filter,results,open,count,hint,selected,total=usages.size()]{
        const auto query=filter->text().trimmed();
        QTreeWidgetItem* first=nullptr;
        int found=0;
        for(int i=0;i<results->topLevelItemCount();++i){
            auto* row=results->topLevelItem(i);
            bool match=query.isEmpty();
            for(int column=0;!match && column<results->columnCount();++column)
                match=row->text(column).contains(query,Qt::CaseInsensitive);
            row->setHidden(!match);
            if(match){if(!first)first=row;++found;}
        }
        results->setCurrentItem(first,0,QItemSelectionModel::ClearAndSelect|QItemSelectionModel::Rows);
        if(first)results->scrollToItem(first);
        open->setEnabled(selected()>=0);
        count->setText(QStringLiteral("%1 / %2 处引用").arg(found).arg(total));
        hint->setText(!total?QStringLiteral("此动作中没有调用该子程序的步骤。"):
                      found?QStringLiteral("双击或按回车定位步骤。"):QStringLiteral("没有符合筛选条件的调用。"));
    };
    QObject::connect(filter,&QLineEdit::textChanged,&dialog,applyFilter);
    QObject::connect(results,&QTreeWidget::itemSelectionChanged,open,[open,selected]{open->setEnabled(selected()>=0);});
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(results,&QTreeWidget::itemActivated,&dialog,&QDialog::accept);
    applyFilter();
    if(!usages.isEmpty())results->setFocus();
    if(dialog.exec()!=QDialog::Accepted)return std::nullopt;
    const int index=selected();
    if(index<0 || index>=usages.size())return std::nullopt;
    return usages.at(index);
}
}
