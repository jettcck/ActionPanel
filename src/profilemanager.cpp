#include "profilemanager.h"
#include "actionicon.h"
#include "actionslotdrag.h"
#include "actionclipboard.h"
#include "pageoperations.h"
#include "uipicker.h"
#include <QApplication>
#include <QClipboard>
#include <QDrag>
#include <QDropEvent>
#include <QMimeData>
#include <QPointer>
#include <QRubberBand>
#include <QFileInfo>
#include <QJsonDocument>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMenu>
#include <QToolTip>
#include <QIcon>
#include <QPixmap>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSysInfo>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <functional>

namespace ap {
namespace {
constexpr auto PageDragMime="application/x-actionpanel-page";

class DraggablePageList : public QListWidget {
public:
    using Payload = std::function<QByteArray(const QString&)>;
    explicit DraggablePageList(Payload payload):payload_(std::move(payload)){}
protected:
    QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override
    {
        if(items.size()!=1)return nullptr;
        const auto payload=payload_(items.first()->data(Qt::UserRole).toString());
        if(payload.isEmpty())return nullptr;
        auto* mime=QListWidget::mimeData(items);
        if(mime)mime->setData(PageDragMime,payload);
        return mime;
    }
    void startDrag(Qt::DropActions actions) override
    {
        if(!actions.testFlag(Qt::MoveAction))return;
        const auto indexes=selectedIndexes();
        if(indexes.size()!=1)return;
        auto* mime=model()->mimeData(indexes);
        if(!mime)return;
        QPointer<QDrag> drag=new QDrag(this);
        drag->setMimeData(mime);
        const auto row=visualRect(indexes.first()).intersected(viewport()->rect());
        if(!row.isEmpty())drag->setPixmap(viewport()->grab(row));
        // The destination commits cross-scene moves. Do not let the view remove the source row again.
        drag->exec(Qt::MoveAction,Qt::MoveAction);
        if(drag)drag->deleteLater();
    }
private:
    Payload payload_;
};

bool builtin(const QString& id){return id=="global" || id=="generic" || id=="desktop" || id=="taskbar";}
QPushButton* button(const QString& text,const char* name,QBoxLayout* layout){auto* b=new QPushButton(text);b->setObjectName(name);layout->addWidget(b);return b;}
bool attachedGenericPage(const Document& document,const Profile& profile,const QString& pageId)
{
    const auto* generic=findProfile(document,QStringLiteral("generic"));
    return generic&&profile.id!=generic->id&&generic->pageIds.contains(pageId);
}
int ownedPageCount(const Document& document,const Profile& profile)
{
    int count=0;for(const auto& id:profile.pageIds)if(!attachedGenericPage(document,profile,id))++count;return count;
}
bool protectsGlobalFallback(const Document& document,const Profile& profile,const QString& pageId)
{
    if(profile.id!=QStringLiteral("global"))return false;
    const auto* page=findPage(document,pageId);
    if(!page||!page->hostName.trimmed().isEmpty())return false;
    int unboundCount=0;
    for(const auto& id:profile.pageIds)if(const auto* candidate=findPage(document,id))
        if(candidate->hostName.trimmed().isEmpty())++unboundCount;
    return unboundCount<=1;
}

bool protectsPageDefinition(const Document& document,const QString& id)
{
    const auto* global=findProfile(document,QStringLiteral("global"));
    return global&&global->pageIds.contains(id)&&protectsGlobalFallback(document,*global,id);
}

bool loadsPage(const QVector<Step>& steps,const QString& pageId)
{
    for(const auto& step:steps){
        if(step.type==StepType::LoadPage&&step.value==pageId)return true;
        if(loadsPage(step.children,pageId)||loadsPage(step.otherwise,pageId))return true;
    }
    return false;
}

QStringList actionsLoadingPage(const Document& document,const QString& id)
{
    QStringList names;
    for(const auto& action:document.actions){
        bool used=loadsPage(action.steps,id);
        for(const auto& subprogram:action.subprograms){
            if(used)break;
            used=loadsPage(subprogram.steps,id);
        }
        if(used)names.append(action.title+QStringLiteral(" · ")+action.id);
    }
    return names;
}
}
ProfileManager::ProfileManager(QWidget* parent):QDialog(parent)
{
    setWindowTitle(QStringLiteral("ActionPanel · 场景与动作管理")); resize(900,700);
    auto* root=new QHBoxLayout(this);
    auto* left=new QVBoxLayout; left->addWidget(new QLabel(QStringLiteral("应用场景")));
    profiles_=new QListWidget;profiles_->setObjectName("profilesList");profiles_->setMinimumWidth(180);left->addWidget(profiles_);
    profiles_->setAcceptDrops(true);
    profiles_->viewport()->setAcceptDrops(true);
    profiles_->viewport()->installEventFilter(this);
    sceneDropHighlight_=new QRubberBand(QRubberBand::Rectangle,profiles_->viewport());
    sceneDropHighlight_->setObjectName("sceneDropHighlight");
    sceneDropHighlight_->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto* profileButtons=new QHBoxLayout;
    connect(button(QStringLiteral("＋"),"addProfile",profileButtons),&QPushButton::clicked,this,&ProfileManager::addProfile);
    connect(button(QStringLiteral("删除"),"deleteProfile",profileButtons),&QPushButton::clicked,this,&ProfileManager::deleteProfile);
    connect(button(QStringLiteral("轮盘动作管理"),"manageProfileCircle",left),&QPushButton::clicked,this,[this]{emit manageCircleRequested(profileId());});
    left->addLayout(profileButtons); root->addLayout(left,1);
    auto* right=new QVBoxLayout; root->addLayout(right,3);
    auto* form=new QFormLayout;
    profileTitle_=new QLineEdit; profileTitle_->setObjectName("profileTitle");form->addRow(QStringLiteral("场景名称"),profileTitle_);
    auto* processRow=new QWidget;auto* processLayout=new QHBoxLayout(processRow);processLayout->setContentsMargins(0,0,0,0);
    processes_=new QLineEdit;processes_->setObjectName("profileProcesses");processes_->setPlaceholderText("notepad;code;devenv");processLayout->addWidget(processes_,1);
    pickProcess_=button(QStringLiteral("拾取窗口进程…"),"pickProfileProcess",processLayout);
    form->addRow(QStringLiteral("关联进程"),processRow);
    urlPattern_=new QLineEdit;urlPattern_->setObjectName("profileUrlPattern");urlPattern_->setPlaceholderText("github.com;docs.qt.io");form->addRow(QStringLiteral("浏览器 URL 匹配"),urlPattern_);
    auto* hint=new QLabel(QStringLiteral("填写程序文件名（可省略 .exe），多个程序或 URL 片段用英文分号分隔；设置 URL 匹配后将在浏览器访问对应站点时自动切换场景。")); hint->setWordWrap(true);form->addRow(hint);
    returnToFirst_=new QCheckBox(QStringLiteral("每次呼出自动返回第一页"));returnToFirst_->setObjectName("returnToFirst");form->addRow(returnToFirst_);
    right->addLayout(form);
    auto* pageButtons=new QHBoxLayout;
    connect(button(QStringLiteral("添加动作页"),"addPage",pageButtons),&QPushButton::clicked,this,[this]{addPage(0);});
    connect(button(QStringLiteral("复制页…"),"copyPage",pageButtons),&QPushButton::clicked,this,&ProfileManager::copyPage);
    connect(button(QStringLiteral("链接已有页"),"linkPage",pageButtons),&QPushButton::clicked,this,[this]{addPage(2);});
    attachGenericPage_=button(QStringLiteral("附加通用页"),"attachGenericPage",pageButtons);
    connect(attachGenericPage_,&QPushButton::clicked,this,[this]{
        const auto* profile=findProfile(document_,profileId());
        const auto* generic=findProfile(document_,QStringLiteral("generic"));
        if(!profile||!generic||profile->id==generic->id)return;
        QStringList labels,pageIds;
        for(const auto& id:generic->pageIds){
            if(profile->pageIds.contains(id))continue;
            const auto* page=findPage(document_,id);if(!page)continue;
            labels.append(page->title+QStringLiteral(" · ")+id.left(8));pageIds.append(id);
        }
        if(pageIds.isEmpty())return;
        bool ok=false;const auto selected=QInputDialog::getItem(this,QStringLiteral("附加通用动作页"),QStringLiteral("选择通用场景中的动作页"),labels,0,false,&ok);
        if(ok)attachGenericPage(pageIds.value(labels.indexOf(selected)));
    });
    connect(button(QStringLiteral("↑"),"pageUp",pageButtons),&QPushButton::clicked,this,[this]{movePage(-1);});
    connect(button(QStringLiteral("↓"),"pageDown",pageButtons),&QPushButton::clicked,this,[this]{movePage(1);});
    removePage_=button(QStringLiteral("移除页"),"removePage",pageButtons);
    connect(removePage_,&QPushButton::clicked,this,[this]{unlinkPage(profileId(),pageId());});
    right->addLayout(pageButtons);
    pages_=new DraggablePageList([this](const QString& id){
        if(!findPage(document_,id))return QByteArray();
        return QJsonDocument(QJsonObject{{"revision",pageDragRevision_},{"profile",profileId()},{"page",id}}).toJson(QJsonDocument::Compact);
    });
    pages_->setObjectName("pagesList");pages_->setMaximumHeight(150);
    pages_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(pages_,&QWidget::customContextMenuRequested,this,[this](const QPoint& point){
        auto* item=pages_->itemAt(point);if(!item)return;
        pages_->setCurrentItem(item);
        const auto sourceProfileId=profileId();
        const auto id=pageId();
        QMenu menu(this);menu.setObjectName("pageContextMenu");
        auto* info=menu.addAction(QStringLiteral("信息"));info->setObjectName("pageMenuInfo");
        auto* copyId=menu.addAction(QStringLiteral("复制 ID"));copyId->setObjectName("pageMenuCopyId");
        auto* rename=menu.addAction(QStringLiteral("重命名动作页…"));rename->setObjectName("pageMenuRename");
        auto* generate=menu.addAction(QStringLiteral("生成加载动作页的动作"));generate->setObjectName("pageMenuGenerateLoadAction");
        auto* copy=menu.addAction(QStringLiteral("复制或移动动作…"));copy->setObjectName("pageMenuCopyActions");
        menu.addSeparator();
        auto* up=menu.addAction(QStringLiteral("上移"));up->setObjectName("pageMenuMoveUp");
        auto* down=menu.addAction(QStringLiteral("下移"));down->setObjectName("pageMenuMoveDown");
        auto* move=menu.addAction(QStringLiteral("移动到场景…"));move->setObjectName("pageMenuMoveScene");
        menu.addSeparator();
        auto* remove=menu.addAction(QStringLiteral("从当前场景移除"));remove->setObjectName("pageMenuRemove");
        auto* erase=menu.addAction(QStringLiteral("删除动作页…"));erase->setObjectName("pageMenuDelete");
        erase->setEnabled(!protectsPageDefinition(document_,id));
        const auto* profile=findProfile(document_,sourceProfileId);
        const bool protectedPage=profile&&protectsGlobalFallback(document_,*profile,id);
        const bool attached=profile&&attachedGenericPage(document_,*profile,id);
        const int owned=profile?ownedPageCount(document_,*profile):0;
        const int row=pages_->currentRow();
        up->setEnabled(row>0&&(!attached||row>owned));
        down->setEnabled(profile&&row+1<profile->pageIds.size()&&(attached||row+1<owned));
        remove->setEnabled(!protectedPage);
        move->setEnabled(!protectedPage&&document_.profiles.size()>1);
        connect(info,&QAction::triggered,this,[this,id,sourceProfileId]{
            const auto* page=findPage(document_,id);
            const auto* scene=findProfile(document_,sourceProfileId);
            if(!page||!scene||!scene->pageIds.contains(id))return;
            Document shell;
            shell.pages.append(*page);
            const auto serializedPage=serialize(shell).value("pages").toArray().first().toObject();
            const auto bytes=QJsonDocument(serializedPage).toJson(QJsonDocument::Compact).size();
            const int capacity=sourceProfileId==QStringLiteral("global")?GlobalSlots:PageSlots;
            int used=0;
            for(int slot=0;slot<capacity&&slot<page->actionIds.size();++slot)
                if(!page->actionIds[slot].isEmpty())++used;
            QDialog dialog(this);
            dialog.setObjectName("pageInfoDialog");
            dialog.setWindowTitle(QStringLiteral("动作页信息"));
            auto* layout=new QFormLayout(&dialog);
            const auto addValue=[layout](const QString& caption,const QString& value,const char* name){
                auto* label=new QLabel(value);
                label->setObjectName(name);
                label->setTextFormat(Qt::PlainText);
                label->setTextInteractionFlags(Qt::TextSelectableByKeyboard|Qt::TextSelectableByMouse);
                label->setWordWrap(true);
                layout->addRow(caption,label);
            };
            addValue(QStringLiteral("标题"),page->title,"pageInfoTitle");
            addValue(QStringLiteral("ID"),page->id,"pageInfoId");
            addValue(QStringLiteral("当前场景"),scene->title,"pageInfoScene");
            addValue(QStringLiteral("适用主机"),page->hostName.isEmpty()?QStringLiteral("任意主机"):page->hostName,"pageInfoHost");
            addValue(QStringLiteral("可见槽位"),QStringLiteral("%1 / %2").arg(used).arg(capacity),"pageInfoSlots");
            addValue(QStringLiteral("配置 JSON 大小"),QStringLiteral("%1 字节").arg(bytes),"pageInfoSize");
            auto* buttons=new QDialogButtonBox(QDialogButtonBox::Close);
            connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
            layout->addRow(buttons);
            dialog.exec();
        });
        connect(copyId,&QAction::triggered,this,[this,id]{
            if(findPage(document_,id))QApplication::clipboard()->setText(id);
        });
        connect(generate,&QAction::triggered,this,[this,id]{
            const auto* page=findPage(document_,id);
            if(!page)return;
            Action action;
            action.id=newId();
            action.title=QStringLiteral("加载动作页 · ")+page->title;
            Step step;
            step.type=StepType::LoadPage;
            step.value=id;
            action.steps.append(step);
            QString error;
            if(!ActionClipboard::copy(action,error))QToolTip::showText(QCursor::pos(),error,this);
        });
        connect(rename,&QAction::triggered,this,[this]{pageTitle_->setFocus();pageTitle_->selectAll();});
        connect(copy,&QAction::triggered,this,&ProfileManager::copyPage);
        connect(up,&QAction::triggered,this,[this]{movePage(-1);});
        connect(down,&QAction::triggered,this,[this]{movePage(1);});
        connect(remove,&QAction::triggered,this,[this,sourceProfileId,id]{unlinkPage(sourceProfileId,id);});
        connect(erase,&QAction::triggered,this,[this,sourceProfileId,id]{confirmPageDeletion(sourceProfileId,id);});
        connect(move,&QAction::triggered,this,[this,id,sourceProfileId]{
            QStringList labels,ids;
            for(const auto& candidate:document_.profiles)if(candidate.id!=sourceProfileId){
                labels.append(candidate.title);ids.append(candidate.id);
            }
            if(ids.isEmpty())return;
            QInputDialog dialog(this);dialog.setObjectName("movePageSceneDialog");
            dialog.setWindowTitle(QStringLiteral("移动动作页"));dialog.setLabelText(QStringLiteral("目标场景"));
            dialog.setComboBoxItems(labels);dialog.setComboBoxEditable(false);
            if(dialog.exec()!=QDialog::Accepted)return;
            const auto* choices=dialog.findChild<QComboBox*>();
            if(!choices)return;
            movePageToProfile(sourceProfileId,id,ids.value(choices->currentIndex()));
        });
        menu.exec(pages_->viewport()->mapToGlobal(point));
    });
    pages_->setDragDropMode(QAbstractItemView::InternalMove);pages_->setDefaultDropAction(Qt::MoveAction);
    pages_->viewport()->installEventFilter(this);
    right->addWidget(pages_);
    auto* pageForm=new QFormLayout;pageTitle_=new QLineEdit;pageTitle_->setObjectName("pageTitle");pageForm->addRow(QStringLiteral("动作页标题"),pageTitle_);
    auto* hostRow=new QWidget;auto* hostLayout=new QHBoxLayout(hostRow);hostLayout->setContentsMargins(0,0,0,0);
    pageHost_=new QLineEdit;pageHost_->setObjectName("pageHost");pageHost_->setMaxLength(255);pageHost_->setPlaceholderText(QStringLiteral("留空表示适用于任何主机"));hostLayout->addWidget(pageHost_,1);
    currentPageHost_=button(QStringLiteral("当前主机"),"currentPageHost",hostLayout);
    connect(currentPageHost_,&QPushButton::clicked,this,[this]{if(auto* page=findPage(document_,pageId())){pageHost_->setText(QSysInfo::machineHostName());page->hostName=pageHost_->text().trimmed();commit();}});
    pageForm->addRow(QStringLiteral("适用主机"),hostRow);right->addLayout(pageForm);
    auto* move=new QHBoxLayout;auto* destination=new QComboBox;destination->setObjectName("pageDestination");move->addWidget(destination,1);
    movePageButton_=button(QStringLiteral("移动到场景"),"movePage",move);
    connect(movePageButton_,&QPushButton::clicked,this,[this,destination]{
        movePageToProfile(profileId(),pageId(),destination->currentData().toString());
    });right->addLayout(move);
    cells_=new QGridLayout;right->addLayout(cells_);right->addStretch();
    connect(profiles_,&QListWidget::currentRowChanged,this,[this,destination]{
        if(loading_)return;
        const auto* profile=findProfile(document_,profileId());if(!profile)return;
        loading_=true;profileTitle_->setText(profile->title);processes_->setText(profile->processes);processes_->setEnabled(!builtin(profile->id));pickProcess_->setEnabled(!builtin(profile->id));
        urlPattern_->setText(profile->urlPattern);urlPattern_->setEnabled(!builtin(profile->id));
        returnToFirst_->setChecked(profile->returnToFirst);destination->clear();for(const auto& p:document_.profiles)if(p.id!=profile->id)destination->addItem(p.title,p.id);
        loading_=false;refreshPages();
    });
    connect(pages_,&QListWidget::currentRowChanged,this,[this]{if(!loading_)refreshSlots();});
    connect(profileTitle_,&QLineEdit::textEdited,this,[this](const QString& text){if(auto* p=findProfile(document_,profileId())){p->title=text;if(profiles_->currentItem())profiles_->currentItem()->setText(text);commit();}});
    connect(processes_,&QLineEdit::textEdited,this,[this](const QString& text){if(auto* p=findProfile(document_,profileId())){p->processes=text;commit();}});
    connect(pickProcess_,&QPushButton::clicked,this,[this]{
        UiElementInfo picked;
        if(!UiPickerDialog::pickElement(picked,this))return;
        if(picked.processName.isEmpty()){
            QToolTip::showText(QCursor::pos(),QStringLiteral("拾取的控件没有可读取的进程名。"),this);
            return;
        }
        addProcessName(picked.processName);
    });
    connect(urlPattern_,&QLineEdit::textEdited,this,[this](const QString& text){if(auto* p=findProfile(document_,profileId())){p->urlPattern=text.trimmed();commit();}});
    connect(returnToFirst_,&QCheckBox::toggled,this,[this](bool on){if(!loading_)if(auto* p=findProfile(document_,profileId())){p->returnToFirst=on;commit();}});
    connect(pageTitle_,&QLineEdit::textEdited,this,[this](const QString& text){if(auto* page=findPage(document_,pageId())){page->title=text;if(pages_->currentItem())pages_->currentItem()->setText(text);commit();}});
    connect(pageHost_,&QLineEdit::textEdited,this,[this](const QString& text){if(auto* page=findPage(document_,pageId())){page->hostName=text.trimmed();commit();}});
    connect(pages_->model(),&QAbstractItemModel::rowsMoved,this,[this]{
        if(loading_)return;auto* profile=findProfile(document_,profileId());if(!profile)return;
        QStringList owned,attached;
        for(int i=0;i<pages_->count();++i){const auto id=pages_->item(i)->data(Qt::UserRole).toString();
            (attachedGenericPage(document_,*profile,id)?attached:owned).append(id);}
        profile->pageIds=owned+attached;const auto selected=pageId();refreshPages(selected);commit();
    });
}
QString ProfileManager::profileId() const{return profiles_->currentItem()?profiles_->currentItem()->data(Qt::UserRole).toString():QString();}
QString ProfileManager::pageId() const{return pages_->currentItem()?pages_->currentItem()->data(Qt::UserRole).toString():QString();}
void ProfileManager::setDocument(const Document& doc)
{
    const auto id=profileId();const auto page=pageId();
    pageDragRevision_=newId();
    document_=doc;refreshProfiles(id);refreshPages(page);
}
void ProfileManager::selectProfile(const QString& id){for(int i=0;i<profiles_->count();++i)if(profiles_->item(i)->data(Qt::UserRole)==id){profiles_->setCurrentRow(i);return;}}
bool ProfileManager::addProcessName(const QString& processName)
{
    auto* profile=findProfile(document_,profileId());
    auto name=QFileInfo(processName.trimmed()).completeBaseName().trimmed();
    if(name.isEmpty()||!profile||builtin(profile->id))return false;
    auto names=profile->processes.split(QLatin1Char(';'),Qt::KeepEmptyParts);
    for(const auto& entry:names){
        const auto alias=QFileInfo(entry.trimmed()).completeBaseName();
        if(alias.compare(name,Qt::CaseInsensitive)==0)return true;
    }
    names.append(name);
    profile->processes=names.join(QLatin1Char(';'));
    processes_->setText(profile->processes);
    commit();
    return true;
}
bool ProfileManager::attachGenericPage(const QString& id)
{
    auto* profile=findProfile(document_,profileId());
    const auto* generic=findProfile(document_,QStringLiteral("generic"));
    if(!profile||!generic||profile->id==generic->id||!generic->pageIds.contains(id)||profile->pageIds.contains(id))return false;
    profile->pageIds.append(id);
    refreshPages(id);
    commit();
    return true;
}
void ProfileManager::refreshProfiles(const QString& selected)
{
    loading_=true;profiles_->clear();int row=0;
    for(const auto& profile:document_.profiles){auto* item=new QListWidgetItem(profile.title,profiles_);item->setData(Qt::UserRole,profile.id);if(profile.id==selected)row=profiles_->count()-1;}
    loading_=false;profiles_->setCurrentRow(row);
}
void ProfileManager::refreshPages(const QString& selected)
{
    loading_=true;pages_->clear();int row=0;
    if(const auto* profile=findProfile(document_,profileId()))for(const auto& id:profile->pageIds)if(const auto* page=findPage(document_,id)){
        auto* item=new QListWidgetItem(page->title,pages_);item->setData(Qt::UserRole,id);item->setToolTip(id);if(id==selected)row=pages_->count()-1;
    }
    pages_->setCurrentRow(pages_->count()?row:-1);loading_=false;refreshSlots();
    const auto* profile=findProfile(document_,profileId());const auto id=pageId();
    const bool fallback=profile&&protectsGlobalFallback(document_,*profile,id);
    removePage_->setEnabled(!fallback&& !id.isEmpty());movePageButton_->setEnabled(!fallback&& !id.isEmpty());updateGenericPageAction();
}
void ProfileManager::updateGenericPageAction()
{
    const auto* profile=findProfile(document_,profileId());
    const auto* generic=findProfile(document_,QStringLiteral("generic"));
    bool available=false;
    if(profile&&generic&&profile->id!=generic->id)
        for(const auto& id:generic->pageIds)if(!profile->pageIds.contains(id)){available=true;break;}
    attachGenericPage_->setEnabled(available);
}
void ProfileManager::refreshSlots()
{
    while(auto* item=cells_->takeAt(0)){if(item->widget()){item->widget()->hide();item->widget()->deleteLater();}delete item;}
    const auto* page=findPage(document_,pageId());const auto* profile=findProfile(document_,profileId());
    const bool fallback=page&&profile&&protectsGlobalFallback(document_,*profile,page->id);
    pageTitle_->setEnabled(page!=nullptr);pageHost_->setEnabled(page!=nullptr&&!fallback);currentPageHost_->setEnabled(page!=nullptr&&!fallback);
    removePage_->setEnabled(page!=nullptr&&!fallback);movePageButton_->setEnabled(page!=nullptr&&!fallback);
    if(fallback){pageHost_->setToolTip(QStringLiteral("全局场景至少保留一个不绑定主机的动作页。"));currentPageHost_->setToolTip(pageHost_->toolTip());}
    else{pageHost_->setToolTip({});currentPageHost_->setToolTip({});}
    pageTitle_->setText(page?page->title:QString());pageHost_->setText(page?page->hostName:QString());if(!page)return;
    const auto id=page->id;
    for(int i=0;i<(profileId()=="global"?GlobalSlots:PageSlots);++i){
        auto* cell=new QWidget;auto* box=new QVBoxLayout(cell);box->setContentsMargins(1,1,1,1);box->setSpacing(2);
        auto* choices=new QComboBox;choices->setObjectName("slotAction");choices->setProperty("slot",i);choices->setProperty("pageId",id);choices->setMaximumWidth(132);
        choices->addItem(QStringLiteral("%1 · 空槽位").arg(i+1),QString());for(const auto& action:document_.actions)choices->addItem(actionIcon(action.iconFile,action.icon,document_.panel.iconColor),action.title,action.id);
        choices->setCurrentIndex(choices->findData(page->actionIds[i]));box->addWidget(choices);
        auto* edit=new QPushButton(QStringLiteral("编辑"));edit->setEnabled(!page->actionIds[i].isEmpty());box->addWidget(edit);
        edit->setObjectName("slotDragHandle");edit->setProperty("pageId",id);edit->setProperty("slot",i);edit->setToolTip(QStringLiteral("拖动交换位置；按住 Ctrl 拖动创建副本。"));
        ActionSlotDrag::attach(edit,id,i,[this]()->const Document&{return document_;},[this,id](Document next){document_=std::move(next);refreshPages(id);commit();});
        cell->setProperty("pageId",id);cell->setProperty("slot",i);
        ActionSlotDrag::attach(cell,id,i,[this]()->const Document&{return document_;},[this,id](Document next){document_=std::move(next);refreshPages(id);commit();},false);
        ActionSlotDrag::attach(choices,id,i,[this]()->const Document&{return document_;},[this,id](Document next){document_=std::move(next);refreshPages(id);commit();},false);
        for(auto* widget:QList<QWidget*>{cell,edit,choices}){
            widget->installEventFilter(this);widget->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(widget,&QWidget::customContextMenuRequested,this,[this,id,i,widget](const QPoint& point){slotMenu(id,i,widget->mapToGlobal(point));});
        }
        connect(choices,&QComboBox::currentIndexChanged,this,[this,id,i,choices,edit]{
            if(auto* p=findPage(document_,id)){p->actionIds[i]=choices->currentData().toString();edit->setEnabled(!p->actionIds[i].isEmpty());commit();}
        });
        connect(edit,&QPushButton::clicked,this,[this,id,i]{if(const auto* p=findPage(document_,id))emit editActionRequested(p->actionIds[i]);});
        cells_->addWidget(cell,i/4,i%4);
    }
}
void ProfileManager::clipboardAction(const QString& pageId,int slot,int operation)
{
    const auto* page=findPage(document_,pageId);if(!page||slot<0||slot>=page->actionIds.size())return;QString error;
    if(operation==2){if(ActionClipboard::paste(document_,clipboardScope_,pageId,slot,error)){refreshPages(pageId);commit();}else QToolTip::showText(QCursor::pos(),error,this);}
    else if(!ActionClipboard::copy(document_,page->actionIds[slot],clipboardScope_,pageId,slot,operation==1,error))QToolTip::showText(QCursor::pos(),error,this);
}
void ProfileManager::slotMenu(const QString& pageId,int slot,const QPoint& position)
{
    const auto* page=findPage(document_,pageId);if(!page||slot<0||slot>=page->actionIds.size())return;const bool hasAction=findAction(document_,page->actionIds[slot]);QMenu menu(this);
    menu.addAction(QStringLiteral("复制"),this,[this,pageId,slot]{clipboardAction(pageId,slot,0);})->setEnabled(hasAction);
    menu.addAction(QStringLiteral("剪切"),this,[this,pageId,slot]{clipboardAction(pageId,slot,1);})->setEnabled(hasAction);
    menu.addAction(QStringLiteral("粘贴"),this,[this,pageId,slot]{clipboardAction(pageId,slot,2);})->setEnabled(ActionClipboard::available());
    menu.exec(position);
}
bool ProfileManager::eventFilter(QObject* watched,QEvent* event)
{
    const auto type=event->type();
    if(type==QEvent::DragLeave&&watched==profiles_->viewport())sceneDropHighlight_->hide();
    if(type==QEvent::DragEnter||type==QEvent::DragMove||type==QEvent::Drop){
        const bool sceneList=watched==profiles_->viewport();
        const bool pageList=pages_&&watched==pages_->viewport();
        if(!sceneList&&!pageList)return QDialog::eventFilter(watched,event);
        auto* drop=static_cast<QDropEvent*>(event);
        const auto* mime=drop->mimeData();
        if(sceneList)sceneDropHighlight_->hide();
        if(!mime||!mime->hasFormat(PageDragMime)){
            drop->ignore();
            return true;
        }
        const auto bytes=mime->data(PageDragMime);
        const auto entry=bytes.size()<=16384?QJsonDocument::fromJson(bytes).object():QJsonObject();
        const auto source=entry.value("profile").toString();
        const auto page=entry.value("page").toString();
        const auto* from=findProfile(document_,source);
        const bool valid=entry.value("revision").toString()==pageDragRevision_&&from&&from->pageIds.contains(page)
                         &&findPage(document_,page)&&drop->possibleActions().testFlag(Qt::MoveAction);
        if(pageList&&valid&&source==profileId())return QDialog::eventFilter(watched,event);
        drop->ignore();
        if(!sceneList||!valid)return true;

        const auto* item=profiles_->itemAt(drop->position().toPoint());
        const auto target=item?item->data(Qt::UserRole).toString():QString();
        // A drag can enter over blank space and continue onto a valid row.
        if(type==QEvent::DragEnter){
            drop->setDropAction(Qt::MoveAction);drop->accept();return true;
        }
        if(!canMovePageToProfile(source,page,target))return true;
        if(type==QEvent::Drop){
            if(!movePageToProfile(source,page,target))return true;
        }else{
            sceneDropHighlight_->setGeometry(profiles_->visualItemRect(item).intersected(profiles_->viewport()->rect()));
            sceneDropHighlight_->show();
        }
        drop->setDropAction(Qt::MoveAction);drop->accept();return true;
    }
    if(event->type()==QEvent::KeyPress&&watched->property("slot").isValid()){
        auto* key=static_cast<QKeyEvent*>(event);const int operation=key->matches(QKeySequence::Copy)?0:key->matches(QKeySequence::Cut)?1:key->matches(QKeySequence::Paste)?2:-1;
        if(operation>=0){clipboardAction(watched->property("pageId").toString(),watched->property("slot").toInt(),operation);return true;}
    }
    return QDialog::eventFilter(watched,event);
}
void ProfileManager::addProfile()
{
    if(document_.profiles.size()>=200 || document_.pages.size()>=1000)return;bool ok=false;const auto title=QInputDialog::getText(this,QStringLiteral("添加场景"),QStringLiteral("场景名称"),QLineEdit::Normal,{},&ok).trimmed();if(!ok||title.isEmpty())return;
    Profile profile{newId(),title,{}, {},false};Page page{newId(),QStringLiteral("第 1 页")};profile.pageIds.append(page.id);document_.pages.append(page);document_.profiles.append(profile);refreshProfiles(profile.id);commit();processes_->setFocus();
}
void ProfileManager::deleteProfile()
{
    const auto id=profileId();if(id.isEmpty()||builtin(id))return;
    if(QMessageBox::question(this,QStringLiteral("删除场景"),QStringLiteral("删除此场景及其页面关联？动作仍保留在动作库。"))!=QMessageBox::Yes)return;
    for(qsizetype i=0;i<document_.profiles.size();++i)if(document_.profiles[i].id==id){document_.profiles.removeAt(i);break;}refreshProfiles();commit();
}
void ProfileManager::addPage(int mode)
{
    auto* profile=findProfile(document_,profileId());if(!profile||document_.pages.size()>=1000)return;
    Page page{newId(),QStringLiteral("第 %1 页").arg(profile->pageIds.size()+1)};
    if(mode==2){
        QStringList labels,ids;for(const auto& p:document_.pages)if(!profile->pageIds.contains(p.id)){labels.append(p.title+" · "+p.id.left(8));ids.append(p.id);}
        if(ids.isEmpty())return;bool ok=false;const auto selected=QInputDialog::getItem(this,QStringLiteral("链接已有动作页"),QStringLiteral("来源页（修改将在所有场景生效）"),labels,0,false,&ok);if(!ok)return;
        page.id=ids[labels.indexOf(selected)];
    }else document_.pages.append(page);
    const int insertAt=mode==2&&attachedGenericPage(document_,*profile,page.id)?profile->pageIds.size():ownedPageCount(document_,*profile);
    profile->pageIds.insert(insertAt,page.id);refreshPages(page.id);commit();
}
void ProfileManager::copyPage()
{
    const auto destinationId=profileId();
    if(!findProfile(document_,destinationId)||document_.pages.isEmpty())return;
    const auto snapshot=document_;
    QDialog dialog(this);dialog.setObjectName("copyPageDialog");
    dialog.setWindowTitle(QStringLiteral("复制或移动动作"));dialog.resize(560,620);
    auto* layout=new QVBoxLayout(&dialog);auto* form=new QFormLayout;
    auto* operation=new QComboBox;operation->setObjectName("pageActionOperation");operation->addItem(QStringLiteral("复制到新动作页"),0);operation->addItem(QStringLiteral("移动到已有动作页"),1);
    auto* source=new QComboBox;source->setObjectName("copyPageSource");
    for(const auto& page:snapshot.pages)source->addItem(page.title+" · "+page.id.left(8),page.id);
    auto* target=new QComboBox;target->setObjectName("copyPageTarget");
    auto* title=new QLineEdit;title->setObjectName("copyPageTitle");
    auto* host=new QLineEdit;host->setObjectName("copyPageHost");host->setMaxLength(255);
    host->setPlaceholderText(QStringLiteral("留空表示适用于任何主机"));
    form->addRow(QStringLiteral("操作"),operation);form->addRow(QStringLiteral("来源动作页"),source);form->addRow(QStringLiteral("目标动作页"),target);form->addRow(QStringLiteral("新动作页名称"),title);
    form->addRow(QStringLiteral("适用主机"),host);layout->addLayout(form);
    auto* explanation=new QLabel(QStringLiteral("勾选要复制的动作，保留原槽位。副本可独立编辑，快捷键不随动作复制。"));
    explanation->setWordWrap(true);layout->addWidget(explanation);
    auto* list=new QListWidget;list->setObjectName("copyPageSlots");layout->addWidget(list,1);
    auto* selection=new QHBoxLayout;
    auto* all=button(QStringLiteral("全选"),"copyPageSelectAll",selection);
    auto* none=button(QStringLiteral("全不选"),"copyPageSelectNone",selection);
    selection->addStretch();layout->addLayout(selection);
    if(destinationId=="global"){
        auto* hint=new QLabel(QStringLiteral("全局区显示 12 个槽位，本次仅列出前 12 个位置。"));hint->setWordWrap(true);layout->addWidget(hint);
    }
    auto* problem=new QLabel;problem->setObjectName("copyPageError");problem->setWordWrap(true);problem->hide();layout->addWidget(problem);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("复制"));
    layout->addWidget(buttons);
    const auto populateTargets=[&]{
        const QSignalBlocker blocker(target);
        const auto previous=target->currentData().toString();target->clear();
        for(const auto& page:snapshot.pages)if(page.id!=source->currentData().toString())target->addItem(page.title+" · "+page.id.left(8),page.id);
        const auto index=target->findData(previous);if(index>=0)target->setCurrentIndex(index);
    };
    const auto updateMode=[&]{const bool moving=operation->currentData().toInt()==1;target->setVisible(moving);title->setVisible(!moving);host->setVisible(!moving);
        form->labelForField(target)->setVisible(moving);form->labelForField(title)->setVisible(!moving);form->labelForField(host)->setVisible(!moving);
        buttons->button(QDialogButtonBox::Ok)->setText(moving?QStringLiteral("移动"):QStringLiteral("复制"));};
    const auto populate=[&]{
        list->clear();const auto* page=findPage(snapshot,source->currentData().toString());if(!page)return;
        populateTargets();
        title->setText(page->title+QStringLiteral(" 副本"));host->setText(page->hostName);problem->hide();
        const auto visibleSlots=[&](const QString& id){const auto* global=findProfile(snapshot,QStringLiteral("global"));return global&&global->pageIds.contains(id)?GlobalSlots:PageSlots;};
        const bool moving=operation->currentData().toInt()==1;
        const auto* targetPage=moving?findPage(snapshot,target->currentData().toString()):nullptr;
        const int count=moving&&targetPage?qMin(visibleSlots(page->id),visibleSlots(targetPage->id)):(destinationId=="global"?GlobalSlots:PageSlots);
        for(int slot=0;slot<count;++slot){
            const auto* action=findAction(snapshot,page->actionIds.value(slot));
            const bool occupied=moving&&targetPage&&!targetPage->actionIds.value(slot).isEmpty();
            auto* item=new QListWidgetItem(QStringLiteral("%1 · %2%3").arg(slot+1).arg(action?action->title:QStringLiteral("空槽位"),occupied?QStringLiteral(" · 目标已占用"):QString()),list);
            item->setData(Qt::UserRole,slot);
            if(action&&!occupied){item->setFlags(item->flags()|Qt::ItemIsUserCheckable);item->setCheckState(Qt::Checked);
                item->setIcon(actionIcon(action->iconFile,action->icon,snapshot.panel.iconColor));item->setToolTip(action->description);}
            else item->setFlags(Qt::NoItemFlags);
        }
    };
    connect(source,&QComboBox::currentIndexChanged,&dialog,populate);
    connect(operation,&QComboBox::currentIndexChanged,&dialog,[&]{updateMode();populate();});
    connect(target,&QComboBox::currentIndexChanged,&dialog,[&]{if(operation->currentData().toInt()==1)populate();});
    connect(all,&QPushButton::clicked,&dialog,[&]{for(int i=0;i<list->count();++i)if(list->item(i)->flags()&Qt::ItemIsUserCheckable)list->item(i)->setCheckState(Qt::Checked);});
    connect(none,&QPushButton::clicked,&dialog,[&]{for(int i=0;i<list->count();++i)if(list->item(i)->flags()&Qt::ItemIsUserCheckable)list->item(i)->setCheckState(Qt::Unchecked);});
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QString created;
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{
        const auto sourceId=source->currentData().toString();
        const auto* shown=findPage(snapshot,sourceId);const auto* current=findPage(document_,sourceId);
        bool changed=!shown||!current||(shown&&current&&*shown!=*current);
        if(!changed)for(const auto& id:shown->actionIds)if(!id.isEmpty()){
            const auto* before=findAction(snapshot,id);const auto* now=findAction(document_,id);
            if(!before||!now||*before!=*now){changed=true;break;}
        }
        QString error;QVector<int> selectedSlots;
        for(int i=0;i<list->count();++i)if(list->item(i)->checkState()==Qt::Checked)selectedSlots.append(list->item(i)->data(Qt::UserRole).toInt());
        const bool moving=operation->currentData().toInt()==1;const auto targetId=target->currentData().toString();
        const auto* shownTarget=findPage(snapshot,targetId);const auto* currentTarget=findPage(document_,targetId);
        if(moving&&(!shownTarget||!currentTarget||*shownTarget!=*currentTarget))changed=true;
        if(changed)error=QStringLiteral("来源页、目标页或动作已变化，请关闭后重新打开窗口。");
        else if(moving?movePageActions(document_,sourceId,targetId,selectedSlots,error):copyActionPage(document_,sourceId,destinationId,title->text(),host->text(),selectedSlots,created,error)){
            if(moving)created=targetId;
            dialog.accept();return;
        }
        problem->setText(error);problem->show();
    });
    const auto index=source->findData(pageId());source->setCurrentIndex(index<0?0:index);populate();updateMode();
    if(dialog.exec()!=QDialog::Accepted)return;
    refreshPages(created);commit();
}
void ProfileManager::unlinkPage(const QString& sceneId,const QString& id)
{
    auto* profile=findProfile(document_,sceneId);
    if(!profile||id.isEmpty()||!profile->pageIds.contains(id))return;
    if(protectsGlobalFallback(document_,*profile,id)){QToolTip::showText(QCursor::pos(),QStringLiteral("全局场景至少保留一个不绑定主机的动作页。"),this);return;}
    profile->pageIds.removeAll(id);refreshPages();commit();
}
void ProfileManager::confirmPageDeletion(const QString& sceneId,const QString& id)
{
    const auto* source=findProfile(document_,sceneId);
    const auto* page=findPage(document_,id);
    if(!source||!source->pageIds.contains(id)||!page||protectsPageDefinition(document_,id))return;

    const auto snapshot=document_;
    QStringList scenes;
    for(const auto& profile:snapshot.profiles)
        if(profile.pageIds.contains(id))scenes.append(profile.title+QStringLiteral(" · ")+profile.id);
    const auto actions=actionsLoadingPage(snapshot,id);
    QMessageBox dialog(this);
    dialog.setOption(QMessageBox::Option::DontUseNativeDialog);
    dialog.setObjectName("deletePageDialog");
    dialog.setWindowTitle(QStringLiteral("删除动作页"));
    dialog.setIcon(QMessageBox::Warning);
    dialog.setTextFormat(Qt::PlainText);
    dialog.setText(QStringLiteral("永久删除动作页「%1」？").arg(page->title));
    dialog.setInformativeText(QStringLiteral("此页将从 %1 个场景中删除，删除后无法恢复。动作库中的动作会保留。\n"
                                             "有 %2 个动作直接引用此页，删除后将无法加载。动态引用未计入。")
                              .arg(scenes.size()).arg(actions.size()));
    dialog.setDetailedText(QStringLiteral("动作页 ID  %1\n\n关联场景\n%2\n\n直接加载此页的动作\n%3")
                           .arg(id,scenes.join('\n'),actions.isEmpty()?QStringLiteral("无"):actions.join('\n')));
    auto* cancel=dialog.addButton(QMessageBox::Cancel);
    cancel->setText(QStringLiteral("取消"));
    auto* erase=dialog.addButton(QStringLiteral("删除动作页"),QMessageBox::DestructiveRole);
    erase->setObjectName("confirmDeletePage");
    dialog.setDefaultButton(cancel);
    dialog.setEscapeButton(cancel);
    dialog.exec();
    if(dialog.clickedButton()!=erase)return;
    // A modal dialog can dispatch configuration updates. Never apply a stale confirmation.
    if(!(document_==snapshot)||protectsPageDefinition(document_,id)){
        QToolTip::showText(QCursor::pos(),QStringLiteral("配置已变化，请重新确认删除。"),this);
        return;
    }
    auto next=document_;
    for(auto& profile:next.profiles)profile.pageIds.removeAll(id);
    next.pages.removeIf([&id](const Page& candidate){return candidate.id==id;});
    Document checked;
    QString error;
    if(!deserialize(serialize(next),checked,error)){
        QToolTip::showText(QCursor::pos(),error,this);
        return;
    }
    auto selected=pageId();
    if(selected==id){
        const auto* current=findProfile(next,profileId());
        selected=current?current->pageIds.value(qMin(pages_->currentRow(),int(current->pageIds.size())-1)):QString();
    }
    document_=std::move(next);
    refreshPages(selected);
    commit();
}

void ProfileManager::movePage(int delta)
{
    auto* profile=findProfile(document_,profileId());const int row=pages_->currentRow(),next=row+delta;if(!profile||row<0||next<0||next>=profile->pageIds.size())return;
    const int ownedCount=ownedPageCount(document_,*profile);const bool attached=attachedGenericPage(document_,*profile,pageId());
    if((attached&&next<ownedCount)||(!attached&&next>=ownedCount))return;
    const auto id=pageId();profile->pageIds.move(row,next);refreshPages(id);commit();
}
bool ProfileManager::canMovePageToProfile(const QString& sourceProfileId,const QString& id,const QString& targetProfileId) const
{
    const auto* source=findProfile(document_,sourceProfileId);
    return !id.isEmpty()&&sourceProfileId!=targetProfileId&&source&&findProfile(document_,targetProfileId)
        &&source->pageIds.contains(id)&&findPage(document_,id)&&!protectsGlobalFallback(document_,*source,id);
}
bool ProfileManager::movePageToProfile(const QString& sourceProfileId,const QString& id,const QString& targetProfileId)
{
    if(!canMovePageToProfile(sourceProfileId,id,targetProfileId))return false;
    auto next=document_;
    auto* from=findProfile(next,sourceProfileId);auto* to=findProfile(next,targetProfileId);
    from->pageIds.removeAll(id);
    if(!to->pageIds.contains(id))to->pageIds.append(id);
    // Moving a page into or out of the generic scene changes which references are attached.
    for(auto& profile:next.profiles){
        QStringList owned,attached;
        for(const auto& page:profile.pageIds)
            (attachedGenericPage(next,profile,page)?attached:owned).append(page);
        profile.pageIds=owned+attached;
    }
    Document checked;QString error;
    if(!deserialize(serialize(next),checked,error)){
        QToolTip::showText(QCursor::pos(),error,this);return false;
    }
    document_=std::move(next);refreshPages();commit();return true;
}
void ProfileManager::commit()
{
    pageDragRevision_=newId();
    emit documentEdited(document_);
}
} // namespace ap
