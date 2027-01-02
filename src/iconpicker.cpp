#include "iconpicker.h"
#include "actioncaption.h"
#include "actionicon.h"
#include "model.h"
#include <QDialog>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScreen>
#include <QShortcut>
#include <QVBoxLayout>

namespace ap {
namespace {
constexpr int Batch=42;
struct Entry {
    PickedIcon value;
    QString label;
    QString search;
};

QList<Entry> iconChoices(const Document& source)
{
    QList<Entry> entries;
    QHash<QString,int> seen;
    for(const auto& a:source.actions){
        const bool file=!a.iconFile.isEmpty();
        if(!file && a.icon.trimmed().isEmpty())continue;
        const auto key=(file?"path:":"symbol:")+(file?a.iconFile:a.icon);
        const auto title=actionCaption(a.title).simplified();
        const auto known=seen.constFind(key);
        if(known!=seen.cend()){
            entries[*known].search+=' '+title;
            continue;
        }
        const auto info=file?(embeddedActionIcon(a.iconFile)?QStringLiteral("内嵌图片"):QFileInfo(a.iconFile).fileName()):a.icon;
        const auto label=title.isEmpty()?info:title;
        seen.insert(key,int(entries.size()));
        entries.append(Entry{{file?QString():a.icon,a.iconFile},label,label+" "+info});
    }
    return entries;
}
}

bool chooseActionIcon(QWidget* owner,const Document& source,PickedIcon& choice)
{
    QDialog dialog(owner);
    dialog.setObjectName("actionIconDialog");dialog.setWindowTitle(QStringLiteral("选择图标"));
    const auto space=dialog.screen()->availableGeometry().size();
    dialog.setMinimumSize(374,254);
    dialog.resize(qMin(512,space.width()-20),qMin(496,space.height()-48));
    dialog.setStyleSheet(QStringLiteral(
        "QDialog#actionIconDialog{background:#fff;color:#222;}"
        "QDialog#actionIconDialog QLineEdit,QDialog#actionIconDialog QPushButton{"
        "background:white;color:#151515;border-radius:0;border:1px solid #62a6e9;padding:4px 10px;}"
        "QDialog#actionIconDialog QLineEdit{padding:3px;}"
        "QDialog#actionIconDialog QLineEdit:focus{border-color:#1488e8;}"
        "QDialog#actionIconDialog QPushButton:default,QDialog#actionIconDialog QPushButton:hover{background:#e9f5ff;border-color:#0076d4;}"
        "QDialog#actionIconDialog QPushButton:pressed{background:#cfeaff;}"
        "QDialog#actionIconDialog QPushButton:disabled{color:#9a9a9a;border-color:#c8c8c8;background:#fafafa;}"
        "QDialog#actionIconDialog QListWidget{border:1px solid #a6adb5;border-radius:0;background:white;padding:2px;outline:none;}"
        "QDialog#actionIconDialog QListWidget::item{border:1px solid transparent;border-radius:0;padding:0;}"
        "QDialog#actionIconDialog QListWidget::item:hover{background:#eef7ff;}"
        "QDialog#actionIconDialog QListWidget::item:selected{background:#f3f3f3;border:1px solid #cfcfcf;}"
        "QDialog#actionIconDialog QLabel{background:transparent;color:#61666d;font-size:13px;padding:0;}"));
    auto* layout=new QVBoxLayout(&dialog);
    layout->setContentsMargins(12,12,12,12);layout->setSpacing(12);
    const auto button=[](const char* key,const QString& label,int width){
        auto* b=new QPushButton(label);
        b->setObjectName(key);b->setMinimumSize(width,31);b->setAutoDefault(false);
        return b;
    };
    auto* top=new QHBoxLayout;top->setSpacing(0);
    auto* input=new QLineEdit;input->setObjectName("imageSearch");input->setMaxLength(80);
    input->setAccessibleName(QStringLiteral("按动作名、文件名或图标名搜索"));
    input->setMinimumHeight(31);input->setClearButtonEnabled(true);input->setMaximumWidth(180);
    auto* search=button("imageSearchButton",QStringLiteral("搜索"),54);
    auto* browse=button("imageBrowse",QStringLiteral("选择本地图标…"),122);
    top->addWidget(input,2);top->addWidget(search);top->addStretch(1);top->addWidget(browse);
    layout->addLayout(top);

    auto* grid=new QListWidget;grid->setObjectName("imageGrid");
    grid->setAccessibleName(QStringLiteral("当前配置的动作图标"));
    grid->setViewMode(QListView::IconMode);grid->setMovement(QListView::Static);
    grid->setResizeMode(QListView::Adjust);grid->setWrapping(true);
    grid->setSelectionMode(QAbstractItemView::SingleSelection);
    grid->setGridSize(QSize(64,59));grid->setIconSize(QSize(40,40));
    grid->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    grid->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);grid->setMouseTracking(true);
    layout->addWidget(grid,1);
    auto* status=new QLabel;status->setObjectName("imageNotice");status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);status->hide();layout->addWidget(status);
    const auto notice=[status](const QString& message){
        status->setText(message);status->setVisible(!message.isEmpty());
    };
    auto* footer=new QHBoxLayout;footer->setSpacing(10);
    auto* more=button("imageMore",QStringLiteral("加载更多…"),98);footer->addWidget(more);
    auto* links=new QLabel(QStringLiteral("<a href=\"https://icons8.com/\">icons8.com</a> <a href=\"https://www.iconfont.cn/\">iconfont</a>"));
    links->setObjectName("imageSites");links->setOpenExternalLinks(true);
    links->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);footer->addWidget(links,1);
    auto* select=button("imageSelect",QStringLiteral("选择"),66);
    select->setStyleSheet("QDialog#actionIconDialog QPushButton#imageSelect:enabled{background:#e9f5ff;border-color:#0076d4;}");
    auto* cancel=button("imageCancel",QStringLiteral("取消"),66);
    footer->addWidget(select);footer->addWidget(cancel);layout->addLayout(footer);

    auto entries=iconChoices(source);
    QList<int> filtered;
    int offset=0;
    const auto append=[&]{
        int added=0;
        while(offset<filtered.size() && added<Batch){
            const int index=filtered[offset++];
            const auto& e=entries[index];
            const auto icon=actionIcon(e.value.path,e.value.symbol,source.panel.iconColor);
            if(icon.isNull())continue;
            auto* row=new QListWidgetItem(icon,QString(),grid);
            row->setSizeHint(grid->gridSize());
            row->setData(Qt::UserRole,index);row->setToolTip(e.label.toHtmlEscaped());
            row->setData(Qt::AccessibleTextRole,e.label);
            ++added;
        }
        more->setEnabled(offset<filtered.size());
        notice(grid->count()?QString():QStringLiteral("没有匹配的图标，可选择本地图标。"));
        if(grid->currentRow()<0 && grid->count())grid->setCurrentRow(0);
        select->setEnabled(grid->currentRow()>=0);
    };
    const auto filter=[&]{
        const auto query=input->text().trimmed();
        grid->clear();filtered.clear();offset=0;
        for(int i=0;i<entries.size();++i)
            if(entries[i].search.contains(query,Qt::CaseInsensitive))filtered.append(i);
        append();
    };
    const auto confirm=[&]{
        if(!grid->currentItem())return;
        const auto& chosen=entries[grid->currentItem()->data(Qt::UserRole).toInt()].value;
        if(!chosen.path.isEmpty()){
            QString error;
            if(loadActionIcon(chosen.path,&error).isNull()){notice(error);return;}
            choice.path=chosen.path;
        }else choice=chosen;
        dialog.accept();
    };
    QObject::connect(browse,&QPushButton::clicked,&dialog,[&]{
        const auto path=QFileDialog::getOpenFileName(&dialog,QStringLiteral("选择本地图标"),
            embeddedActionIcon(choice.path)?QString():choice.path,
            QStringLiteral("图片与图标 (*.png *.jpg *.jpeg *.bmp *.gif *.ico *.svg *.exe *.dll *.icl *.lnk *.url);;全部文件 (*)"));
        if(path.isEmpty())return;
        QString error;
        if(loadActionIcon(path,&error).isNull()){notice(error);return;}
        choice.path=path;
        dialog.accept();
    });
    QObject::connect(input,&QLineEdit::textChanged,&dialog,filter);
    QObject::connect(input,&QLineEdit::returnPressed,&dialog,[&]{filter();grid->setFocus();});
    QObject::connect(search,&QPushButton::clicked,&dialog,[&]{filter();grid->setFocus();});
    QObject::connect(more,&QPushButton::clicked,&dialog,append);
    QObject::connect(select,&QPushButton::clicked,&dialog,confirm);
    QObject::connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    QObject::connect(grid,&QListWidget::currentRowChanged,&dialog,[select](int row){select->setEnabled(row>=0);});
    QObject::connect(grid,&QListWidget::itemDoubleClicked,&dialog,confirm);
    for(const auto key:{Qt::Key_Enter,Qt::Key_Return}){
        auto* enter=new QShortcut(QKeySequence(key),grid);
        enter->setContext(Qt::WidgetShortcut);QObject::connect(enter,&QShortcut::activated,&dialog,confirm);
    }
    filter();
    input->setFocus();return dialog.exec()==QDialog::Accepted;
}
} // namespace ap
