#include "quickactioneditor.h"
#include "actionicon.h"
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>

namespace ap {
QuickActionEditor::QuickActionEditor(const Document& document,QWidget* parent):QWidget(parent)
{
    form_=new QFormLayout(this);form_->setContentsMargins(0,0,0,0);
    type_=new QComboBox;type_->setObjectName("quickActionType");
    for(const auto type:quickActionTypes())type_->addItem(quickActionTypeLabel(type),static_cast<int>(type));
    form_->addRow(QStringLiteral("操作类型"),type_);
    action_=new QComboBox;action_->setObjectName("circleDirectAction");
    form_->addRow(QStringLiteral("动作"),action_);
    parameters_=new QLineEdit;parameters_->setObjectName("circleDirectParameters");form_->addRow(QStringLiteral("动作参数"),parameters_);
    if(auto* label=qobject_cast<QLabel*>(form_->labelForField(parameters_)))label->setObjectName("quickActionParametersLabel");
    operation_=new QComboBox;operation_->setObjectName("quickOperation");
    for(const auto& operation:quickOperations())operation_->addItem(operation.second,operation.first);
    form_->addRow(QStringLiteral("常用功能"),operation_);
    content_=new QPlainTextEdit;content_->setObjectName("quickActionContent");content_->setMinimumHeight(100);
    form_->addRow(QStringLiteral("内容"),content_);
    connect(type_,&QComboBox::currentIndexChanged,this,&QuickActionEditor::refresh);
    connect(operation_,&QComboBox::currentIndexChanged,this,&QuickActionEditor::refresh);
    setDocument(document);
    setAction({QuickActionType::Action,{},{}});
}

void QuickActionEditor::setDocument(const Document& document)
{
    const auto current = action();
    QSignalBlocker blocker(action_);
    action_->clear();
    action_->addItem(QStringLiteral("- 无 -"),QString());
    for(const auto& action:document.actions)action_->addItem(actionIcon(action.iconFile,action.icon,document.panel.iconColor),action.title,action.id);
    if(current.type==QuickActionType::Action)action_->setCurrentIndex(action_->findData(current.content));
    refresh();
}

void QuickActionEditor::refresh()
{
    const auto type=static_cast<QuickActionType>(type_->currentData().toInt());
    form_->setRowVisible(action_,type==QuickActionType::Action);
    form_->setRowVisible(operation_,type==QuickActionType::Operation);
    const auto operation=operation_->currentData().toString();
    form_->setRowVisible(parameters_,type==QuickActionType::Action
        ||(type==QuickActionType::Operation&&quickOperationSupportsParameters(operation)));
    auto* parameterLabel=qobject_cast<QLabel*>(form_->labelForField(parameters_));
    if(type==QuickActionType::Operation&&operation=="quicker_show_search"){
        if(parameterLabel)parameterLabel->setText(QStringLiteral("预置搜索词"));
        parameters_->setPlaceholderText(QStringLiteral("直接以某个触发词开始搜索"));
    }else if(type==QuickActionType::Operation&&(operation=="quicker_show_main_win"||operation=="showCircleMenu")){
        if(parameterLabel)parameterLabel->setText(QStringLiteral("场景标识"));
        parameters_->setPlaceholderText(QStringLiteral("选择场景标识，留空为前台程序场景"));
    }else{
        if(parameterLabel)parameterLabel->setText(QStringLiteral("动作参数"));
        parameters_->setPlaceholderText(QString());
    }
    const bool content=type!=QuickActionType::Action&&type!=QuickActionType::Operation&&type!=QuickActionType::None
        &&type!=QuickActionType::InheritGlobal&&type!=QuickActionType::ShowPanel;
    form_->setRowVisible(content_,content);
    if (auto* label = qobject_cast<QLabel*>(form_->labelForField(content_)))
        label->setText(type == QuickActionType::InputRecord ? QStringLiteral("录制数据") : QStringLiteral("内容"));
    QString hint;
    if(type==QuickActionType::Keystroke)hint=QStringLiteral("Ctrl+C 或 Ctrl+K, Ctrl+D");
    else if(type==QuickActionType::InputRecord)hint=inputRecordHint();
    else if(type==QuickActionType::SendKeys)hint=QStringLiteral("^(kc){ENTER}  ·  FILE:D:\\文本.txt");
    else if(type==QuickActionType::InputScript)hint=QStringLiteral("input:你好\ndelay:100\nhotkey:Ctrl+S");
    else if(type==QuickActionType::RunOrOpen)hint=QStringLiteral("程序、文件、文件夹或网址，可使用 %LOCALAPPDATA%");
    else hint=QStringLiteral("支持 FILE:文件路径、{cliptext}、{selection}、{0:yyyy-MM-dd}");
    content_->setPlaceholderText(hint);
}

QuickAction QuickActionEditor::action() const
{
    QuickAction result;result.type=static_cast<QuickActionType>(type_->currentData().toInt());
    if(result.type==QuickActionType::Action){result.content=action_->currentData().toString();result.parameters=parameters_->text();}
    else if(result.type==QuickActionType::Operation){result.content=operation_->currentData().toString();result.parameters=parameters_->text();}
    else if(result.type!=QuickActionType::None&&result.type!=QuickActionType::InheritGlobal&&result.type!=QuickActionType::ShowPanel)result.content=content_->toPlainText();
    return result;
}

void QuickActionEditor::setAction(const QuickAction& action)
{
    type_->setCurrentIndex(type_->findData(static_cast<int>(action.type)));
    action_->setCurrentIndex(action_->findData(action.type==QuickActionType::Action?action.content:QString()));
    parameters_->setText(action.parameters);content_->setPlainText(action.content);
    const auto operation=operation_->findData(action.content);if(operation>=0)operation_->setCurrentIndex(operation);
    refresh();
}

}
