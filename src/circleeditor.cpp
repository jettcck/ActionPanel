#include "circleeditor.h"
#include "actionicon.h"
#include "quickactioneditor.h"
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

namespace ap {
CircleSettingsEditor::CircleSettingsEditor(QWidget* parent) : QWidget(parent)
{
    auto* form=new QFormLayout(this);
    button_=new QComboBox;button_->setObjectName("settingsCircleButton");
    for (const auto& entry:QList<QPair<QString,QString>>{{"none",QStringLiteral("- 无 -")},{"middle",QStringLiteral("鼠标中键")},
        {"right",QStringLiteral("鼠标右键")},{"x1",QStringLiteral("鼠标侧键 X1")},{"x2",QStringLiteral("鼠标侧键 X2")}})
        button_->addItem(entry.second,entry.first);
    form->addRow(QStringLiteral("触发按键"),button_);
    auto* hint=new QLabel(QStringLiteral("按住触发键并立即移动鼠标，移到目标后松开执行。"));hint->setWordWrap(true);form->addRow(hint);
    repeat_=new QLineEdit;repeat_->setObjectName("settingsCircleRepeat");form->addRow(QStringLiteral("重复触发键"),repeat_);
    const auto number=[&](const QString& key,const QString& label,int low,int high){
        auto* field=new QSpinBox;field->setObjectName("circle_"+key);field->setRange(low,high);numbers_.insert(key,field);form->addRow(label,field);
    };
    number("size",QStringLiteral("轮盘尺寸"),160,1000);
    number("timeoutMs",QStringLiteral("超时取消（毫秒，0 为关闭）"),0,600000);
    const auto flag=[&](const QString& key,const QString& label){
        auto* field=new QCheckBox(label);field->setObjectName("circle_"+key);flags_.insert(key,field);form->addRow(field);
    };
    flag("outer16",QStringLiteral("允许第二圈使用 16 个动作"));
    flag("hideLabels",QStringLiteral("动作有图标时隐藏文字标签"));
    flag("constrainToScreen",QStringLiteral("显示限定在屏幕范围内"));
    flag("moveCursor",QStringLiteral("在屏幕边缘自动移动指针到轮盘中心"));
    flag("defaultDisabled",QStringLiteral("默认禁用轮盘功能"));
    auto* manage=new QPushButton(QStringLiteral("轮盘动作管理"));manage->setObjectName("settingsManageCircle");form->addRow(manage);
    connect(manage,&QPushButton::clicked,this,&CircleSettingsEditor::manageRequested);
    const auto color=[&](const QString& key,const QString& label){
        auto* row=new QWidget;auto* layout=new QHBoxLayout(row);layout->setContentsMargins(0,0,0,0);
        auto* field=new QLineEdit;field->setObjectName("circle_"+key);text_.insert(key,field);layout->addWidget(field,1);
        auto* choose=new QPushButton(QStringLiteral("选择…"));layout->addWidget(choose);form->addRow(label,row);
        connect(choose,&QPushButton::clicked,this,[this,field]{
            const auto chosen=QColorDialog::getColor(QColor(field->text()),this,QStringLiteral("轮盘颜色"),QColorDialog::ShowAlphaChannel);
            if(chosen.isValid())field->setText(chosen.name(QColor::HexArgb));
        });
    };
    color("labelColor",QStringLiteral("文字颜色"));color("buttonColor",QStringLiteral("按钮背景"));
    color("hoverColor",QStringLiteral("按钮悬停"));color("separatorColor",QStringLiteral("分隔线"));
    color("indicatorColor",QStringLiteral("指示线"));color("iconColor",QStringLiteral("默认图标颜色"));
    color("backgroundColor",QStringLiteral("背景填充"));number("backgroundOpacity",QStringLiteral("背景不透明度（%）"),0,100);
    auto* imageRow=new QWidget;auto* imageLayout=new QHBoxLayout(imageRow);imageLayout->setContentsMargins(0,0,0,0);
    auto* image=new QLineEdit;image->setObjectName("circle_backgroundImage");text_.insert("backgroundImage",image);imageLayout->addWidget(image,1);
    auto* chooseImage=new QPushButton(QStringLiteral("选择…"));imageLayout->addWidget(chooseImage);form->addRow(QStringLiteral("背景图片"),imageRow);
    connect(chooseImage,&QPushButton::clicked,this,[this,image]{
        const auto path=QFileDialog::getOpenFileName(this,QStringLiteral("轮盘背景图片"),image->text(),QStringLiteral("图片 (*.png *.jpg *.jpeg *.bmp *.webp)"));
        if(!path.isEmpty())image->setText(path);
    });
    color("overlayColor",QStringLiteral("背景覆盖层"));number("overlayOpacity",QStringLiteral("覆盖层不透明度（%）"),0,100);
    flag("shadow",QStringLiteral("显示阴影"));
    auto* reset=new QPushButton(QStringLiteral("恢复轮盘默认设置"));reset->setObjectName("settingsResetCircle");form->addRow(reset);
    connect(reset,&QPushButton::clicked,this,[this]{setSettings({});});
    setSettings({});
}

void CircleSettingsEditor::setSettings(const CircleSettings& settings)
{
    const auto object=serializeCircleSettings(settings);
    button_->setCurrentIndex(button_->findData(settings.mouseButton));repeat_->setText(settings.repeatKey);
    for(auto it=numbers_.begin();it!=numbers_.end();++it)it.value()->setValue(object.value(it.key()).toInt());
    for(auto it=flags_.begin();it!=flags_.end();++it)it.value()->setChecked(object.value(it.key()).toBool());
    for(auto it=text_.begin();it!=text_.end();++it)it.value()->setText(object.value(it.key()).toString());
}

void CircleSettingsEditor::refreshSettings(const CircleSettings& previous, const CircleSettings& settings)
{
    const auto before=serializeCircleSettings(previous);
    const auto incoming=serializeCircleSettings(settings);
    if(button_->currentData().toString()==previous.mouseButton)
        button_->setCurrentIndex(button_->findData(settings.mouseButton));
    if(repeat_->text().trimmed()==previous.repeatKey)repeat_->setText(settings.repeatKey);
    for(auto it=numbers_.begin();it!=numbers_.end();++it)
        if(it.value()->value()==before.value(it.key()).toInt())it.value()->setValue(incoming.value(it.key()).toInt());
    for(auto it=flags_.begin();it!=flags_.end();++it)
        if(it.value()->isChecked()==before.value(it.key()).toBool())it.value()->setChecked(incoming.value(it.key()).toBool());
    for(auto it=text_.begin();it!=text_.end();++it)
        if(it.value()->text().trimmed()==before.value(it.key()).toString())it.value()->setText(incoming.value(it.key()).toString());
}

CircleSettings CircleSettingsEditor::settings() const
{
    auto object=serializeCircleSettings({});
    object.insert("mouseButton",button_->currentData().toString());object.insert("repeatKey",repeat_->text().trimmed());
    for(auto it=numbers_.cbegin();it!=numbers_.cend();++it)object.insert(it.key(),it.value()->value());
    for(auto it=flags_.cbegin();it!=flags_.cend();++it)object.insert(it.key(),it.value()->isChecked());
    for(auto it=text_.cbegin();it!=text_.cend();++it)object.insert(it.key(),it.value()->text().trimmed());
    // Keep invalid drafts available to the settings window's validation and error feedback.
    CircleSettings result;
    result.mouseButton=object.value("mouseButton").toString();result.repeatKey=object.value("repeatKey").toString();
    result.size=object.value("size").toInt();result.timeoutMs=object.value("timeoutMs").toInt();
    result.outer16=object.value("outer16").toBool();result.hideLabels=object.value("hideLabels").toBool();
    result.constrainToScreen=object.value("constrainToScreen").toBool();result.moveCursor=object.value("moveCursor").toBool();
    result.defaultDisabled=object.value("defaultDisabled").toBool();result.shadow=object.value("shadow").toBool();
    result.labelColor=object.value("labelColor").toString();result.buttonColor=object.value("buttonColor").toString();
    result.hoverColor=object.value("hoverColor").toString();result.separatorColor=object.value("separatorColor").toString();
    result.indicatorColor=object.value("indicatorColor").toString();result.iconColor=object.value("iconColor").toString();
    result.backgroundColor=object.value("backgroundColor").toString();result.backgroundOpacity=object.value("backgroundOpacity").toInt();
    result.backgroundImage=object.value("backgroundImage").toString();result.overlayColor=object.value("overlayColor").toString();
    result.overlayOpacity=object.value("overlayOpacity").toInt();
    return result;
}

CircleManager::CircleManager(QWidget* parent) : QDialog(parent)
{
    setWindowTitle(QStringLiteral("ActionPanel · 轮盘动作管理"));setObjectName("circleManager");resize(940,720);
    auto* root=new QHBoxLayout(this);auto* left=new QVBoxLayout;
    profiles_=new QListWidget;profiles_->setObjectName("circleProfiles");profiles_->setMinimumWidth(180);left->addWidget(profiles_,1);
    auto* manage=new QPushButton(QStringLiteral("场景与动作管理"));manage->setObjectName("circleManageProfiles");left->addWidget(manage);root->addLayout(left,1);
    connect(manage,&QPushButton::clicked,this,[this]{emit manageProfilesRequested(profileId());});
    auto* right=new QVBoxLayout;root->addLayout(right,3);
    defaultDisabled_=new QCheckBox(QStringLiteral("默认禁用轮盘功能"));defaultDisabled_->setObjectName("circleDefaultDisabled");right->addWidget(defaultDisabled_);
    availability_=new QComboBox;availability_->setObjectName("circleAvailability");
    availability_->addItem(QStringLiteral("跟随全局设置"),-1);availability_->addItem(QStringLiteral("在此软件下禁用轮盘菜单"),0);availability_->addItem(QStringLiteral("在此软件下启用轮盘菜单"),1);right->addWidget(availability_);
    wheel_=new CircleWindow(true);right->addWidget(wheel_,1);
    auto* hint=new QLabel(QStringLiteral("点击位置编辑，右键清除或编辑原动作，拖动交换位置。扩展圈使用全局配置。"));hint->setWordWrap(true);right->addWidget(hint);
    auto* close=new QPushButton(QStringLiteral("关闭"));right->addWidget(close);connect(close,&QPushButton::clicked,this,&QDialog::close);
    connect(profiles_,&QListWidget::currentRowChanged,this,[this]{if(!loading_)refresh();});
    connect(defaultDisabled_,&QCheckBox::toggled,this,[this](bool checked){if(loading_)return;document_.circle.defaultDisabled=checked;commit();});
    connect(availability_,&QComboBox::currentIndexChanged,this,[this]{
        if(loading_)return;
        if(auto* profile=findProfile(document_,profileId())){profile->circle.availability=availability_->currentData().toInt();commit();}
    });
    connect(wheel_,&CircleWindow::positionRequested,this,[this](int position,const QPoint& point,bool menu){
        if(menu)positionMenu(position,point);else editPosition(position);
    });
    connect(wheel_,&CircleWindow::positionMoved,this,[this](int from,int to,bool copy){
        auto* source=findProfile(document_,editableProfile(from));auto* destination=findProfile(document_,editableProfile(to));
        if(!source||!destination)return;
        if(copy)destination->circle.positions[to]=source->circle.positions[from];
        else std::swap(source->circle.positions[from],destination->circle.positions[to]);
        commit();
    });
    connect(wheel_,&CircleWindow::actionDropped,this,[this](int position,const QString& actionId){
        if(auto* profile=findProfile(document_,editableProfile(position))){
            auto& value=profile->circle.positions[position];value.actionId=actionId;value.operation.reset();commit();
        }
    });
}

QString CircleManager::profileId() const
{
    return profiles_->currentItem()?profiles_->currentItem()->data(Qt::UserRole).toString():QString();
}
QString CircleManager::editableProfile(int position) const { return position>=24 ? QStringLiteral("global") : profileId(); }
void CircleManager::setDocument(const Document& document)
{
    const auto selected=profileId();loading_=true;document_=document;profiles_->clear();
    for(const auto& profile:document_.profiles){auto* item=new QListWidgetItem(profile.title,profiles_);item->setData(Qt::UserRole,profile.id);}
    loading_=false;selectProfile(selected.isEmpty()?QStringLiteral("global"):selected);refresh();
}
void CircleManager::selectProfile(const QString& id)
{
    for(int row=0;row<profiles_->count();++row)if(profiles_->item(row)->data(Qt::UserRole)==id){profiles_->setCurrentRow(row);return;}
    if(profiles_->count())profiles_->setCurrentRow(0);
}
void CircleManager::refresh()
{
    loading_=true;
    defaultDisabled_->setChecked(document_.circle.defaultDisabled);defaultDisabled_->setVisible(profileId()=="global");
    const auto* profile=findProfile(document_,profileId());availability_->setVisible(profileId()!="global");
    availability_->setCurrentIndex(availability_->findData(profile?profile->circle.availability:-1));
    wheel_->setDocument(document_);wheel_->setProfile(profileId());loading_=false;
}
void CircleManager::commit() { refresh();emit documentEdited(document_); }

void CircleManager::positionMenu(int position,const QPoint& point)
{
    QMenu menu(this);const auto id=editableProfile(position);
    menu.addAction(QStringLiteral("编辑"),this,[this,position]{editPosition(position);});
    const auto* profile=findProfile(document_,id);if(!profile)return;
    const auto operation=circleQuickAction(profile->circle.positions[position]);
    const auto actionId=operation.type==QuickActionType::Action?operation.content:QString();
    auto* original=menu.addAction(QStringLiteral("编辑原动作"),this,[this,actionId]{emit editActionRequested(actionId);});original->setEnabled(!actionId.isEmpty());
    menu.addAction(QStringLiteral("清除"),this,[this,id,position]{if(auto* target=findProfile(document_,id)){target->circle.positions[position]={};commit();}});
    menu.exec(point);
}

void CircleManager::editPosition(int position)
{
    const auto id=editableProfile(position);const auto* profile=findProfile(document_,id);if(!profile)return;
    const auto old=profile->circle.positions[position];
    QDialog dialog(this);dialog.setWindowTitle(QStringLiteral("轮盘操作"));dialog.setObjectName("circlePositionDialog");dialog.resize(720,500);
    auto* root=new QVBoxLayout(&dialog);
    const auto choices=[this](bool empty){
        auto* combo=new QComboBox;if(empty)combo->addItem(QStringLiteral("- 无 -"),QString());
        for(const auto& action:document_.actions)combo->addItem(actionIcon(action.iconFile,action.icon,document_.panel.iconColor),action.title,action.id);
        return combo;
    };
    auto* direct=new QuickActionEditor(document_);direct->setObjectName("circleDirectOperation");
    auto initial=circleQuickAction(old);
    if(!old.operation&&old.actionId.isEmpty())initial.type=QuickActionType::Action;
    direct->setAction(initial);root->addWidget(direct);
    auto* table=new QTableWidget(0,4);table->setObjectName("circleKeyRules");table->setHorizontalHeaderLabels({QStringLiteral("按键"),QStringLiteral("动作"),QStringLiteral("参数"),QStringLiteral("操作设置")});table->horizontalHeader()->setStretchLastSection(true);root->addWidget(table,1);
    const auto addRule=[&](const CircleKeyRule& rule){
        const int row=table->rowCount();table->insertRow(row);auto* trigger=new QComboBox;trigger->setEditable(true);
        trigger->addItems({"F1","F2","F3","LeftButton","RightButton","MiddleButton","X1","X2","WheelUp","WheelDown","WheelLeft","WheelRight","Any"});
        trigger->setCurrentText(rule.trigger.isEmpty()?QStringLiteral("F1"):rule.trigger);table->setCellWidget(row,0,trigger);
        auto* target=choices(false);target->setCurrentIndex(target->findData(rule.actionId));table->setCellWidget(row,1,target);table->setItem(row,2,new QTableWidgetItem(rule.parameters));
        auto* edit=new QPushButton(rule.operation?quickActionLabel(*rule.operation,document_):QStringLiteral("设置…"));table->setCellWidget(row,3,edit);
        if(rule.operation)edit->setProperty("quickAction",QVariant::fromValue(*rule.operation));
        target->setEnabled(!rule.operation.has_value());
        if(rule.operation)table->item(row,2)->setFlags(table->item(row,2)->flags()&~Qt::ItemIsEditable);
        connect(edit,&QPushButton::clicked,&dialog,[&,edit,target]{
            int currentRow=-1;
            for(int index=0;index<table->rowCount();++index)if(table->cellWidget(index,3)==edit)currentRow=index;
            if(currentRow<0)return;
            QDialog operationDialog(&dialog);operationDialog.setWindowTitle(QStringLiteral("按键触发操作"));operationDialog.setObjectName("circleRuleOperationDialog");operationDialog.resize(600,360);
            auto* layout=new QVBoxLayout(&operationDialog);auto* editor=new QuickActionEditor(document_);layout->addWidget(editor);
            const auto stored=edit->property("quickAction");
            editor->setAction(stored.isValid()?stored.value<QuickAction>():QuickAction{QuickActionType::Action,target->currentData().toString(),table->item(currentRow,2)->text()});
            auto* operationStatus=new QLabel;operationStatus->setObjectName("circleRuleOperationStatus");layout->addWidget(operationStatus);
            auto* footer=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(footer);
            connect(footer,&QDialogButtonBox::accepted,&operationDialog,[&]{
                QSet<QString> ids;for(const auto& action:document_.actions)ids.insert(action.id);
                const auto error=validateQuickAction(editor->action(),ids);
                operationStatus->setText(error);if(error.isEmpty())operationDialog.accept();
            });
            connect(footer,&QDialogButtonBox::rejected,&operationDialog,&QDialog::reject);
            if(operationDialog.exec()!=QDialog::Accepted)return;
            const auto result=editor->action();
            const bool link=result.type==QuickActionType::Action;
            edit->setProperty("quickAction",link?QVariant{}:QVariant::fromValue(result));
            edit->setText(link?QStringLiteral("设置…"):quickActionLabel(result,document_));target->setEnabled(link);
            if(link){target->setCurrentIndex(target->findData(result.content));table->item(currentRow,2)->setText(result.parameters);}
            auto flags=table->item(currentRow,2)->flags();
            table->item(currentRow,2)->setFlags(link?flags|Qt::ItemIsEditable:flags&~Qt::ItemIsEditable);
        });
    };
    for(const auto& rule:old.rules)addRule(rule);
    auto* buttons=new QHBoxLayout;auto* add=new QPushButton(QStringLiteral("添加按键触发"));add->setObjectName("circleAddRule");buttons->addWidget(add);
    auto* remove=new QPushButton(QStringLiteral("移除所选规则"));remove->setObjectName("circleRemoveRule");buttons->addWidget(remove);root->addLayout(buttons);
    connect(add,&QPushButton::clicked,&dialog,[&]{if(table->rowCount()<256)addRule({});});
    connect(remove,&QPushButton::clicked,&dialog,[&]{if(table->currentRow()>=0)table->removeRow(table->currentRow());});
    auto* hint=new QLabel(QStringLiteral("按键可填写 F1、Ctrl+A、WheelUp 等。Any 将实际按键名称作为动作参数。"));hint->setWordWrap(true);root->addWidget(hint);
    auto* status=new QLabel;status->setObjectName("circlePositionStatus");status->setWordWrap(true);root->addWidget(status);
    auto* footer=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);root->addWidget(footer);
    connect(footer,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    CirclePosition result;
    connect(footer,&QDialogButtonBox::accepted,&dialog,[&]{
        result={};const auto operation=direct->action();
        if(operation.type==QuickActionType::Action){result.actionId=operation.content;result.parameters=operation.parameters;}
        else result.operation=operation;
        for(int row=0;row<table->rowCount();++row){
            const auto input=qobject_cast<QComboBox*>(table->cellWidget(row,0))->currentText();
            const auto target=qobject_cast<QComboBox*>(table->cellWidget(row,1))->currentData().toString();
            const auto stored=table->cellWidget(row,3)->property("quickAction");
            if(stored.isValid())result.rules.append({input,{},{},stored.value<QuickAction>()});
            else result.rules.append({input,target,table->item(row,2)->text()});
        }
        const auto* current=findProfile(document_,id);
        if(!current||current->circle.positions[position]!=old){status->setText(QStringLiteral("此轮盘位置已被修改，请关闭后重新编辑。"));return;}
        auto next=current->circle;next.positions[position]=result;CircleLayout normalized;QString error;QSet<QString> ids;
        for(const auto& entry:document_.actions)ids.insert(entry.id);
        if(!deserializeCircleLayout(serializeCircleLayout(next),ids,normalized,error)){status->setText(error);return;}
        result=normalized.positions[position];dialog.accept();
    });
    if(dialog.exec()==QDialog::Accepted)if(auto* target=findProfile(document_,id)){target->circle.positions[position]=result;commit();}
}
}
