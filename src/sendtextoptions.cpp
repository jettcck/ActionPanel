#include "sendtextoptions.h"
#include "optioncheckbox.h"
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace ap {
SendTextOptions::SendTextOptions(QWidget* parent):QWidget(parent)
{
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);layout->setSpacing(4);
    clipboard_=new OptionCheckBox(QStringLiteral("使用复制粘贴方式"));
    clipboard_->setObjectName("sendTextClipboard");
    clipboard_->setToolTip(QStringLiteral("勾选后先复制文本，再按 Ctrl+V。取消勾选时直接模拟键入。"));
    enter_=new OptionCheckBox(QStringLiteral("在末尾添加回车"));
    enter_->setObjectName("sendTextEnter");
    enter_->setToolTip(QStringLiteral("发送完文本后单独按一次 Enter。"));
    for(auto* item:{clipboard_,enter_}){
        layout->addWidget(item);
        connect(item,&QCheckBox::toggled,this,&SendTextOptions::changed);
    }
}

void SendTextOptions::load(const Step& step)
{
    const QSignalBlocker block(this);
    clipboard_->setChecked(step.parameters.value("textMode","paste")=="paste");
    enter_->setChecked(step.parameters.value("appendEnter")=="true");
}

bool SendTextOptions::usesClipboard() const
{
    return clipboard_->isChecked();
}

void SendTextOptions::save(Step& step) const
{
    if(step.type!=StepType::PasteText)return;
    if(!usesClipboard())step.parameters.insert("textMode","type");
    else if(step.parameters.value("textMode")!="paste")step.parameters.remove("textMode");
    if(enter_->isChecked())step.parameters.insert("appendEnter","true");
    else if(step.parameters.value("appendEnter")!="false")step.parameters.remove("appendEnter");
}
} // namespace ap
