#include "basicactiondialog.h"
#include "actionicon.h"
#include "iconeditor.h"
#include "launchoptions.h"
#include "browseroptions.h"
#include "sendtextoptions.h"
#include "paneltools.h"
#include "websiteicon.h"

#include <QAbstractTextDocumentLayout>
#include <QKeyEvent>
#include <QTimer>
#include <QComboBox>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QHideEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QShortcut>
#include <QVBoxLayout>
#include <algorithm>

namespace ap {
namespace {
class DraftPath final : public QPlainTextEdit {
public:
    DraftPath()
    {
        setObjectName("draftPath");
        setTabChangesFocus(true);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setWordWrapMode(QTextOption::WrapAnywhere);
        document()->setDocumentMargin(3);
        connect(document()->documentLayout(),&QAbstractTextDocumentLayout::documentSizeChanged,
                this,[this]{adjustRows();},Qt::QueuedConnection);
        adjustRows();
    }
protected:
    void keyPressEvent(QKeyEvent* event) override
    {
        if(event->key()==Qt::Key_Return || event->key()==Qt::Key_Enter){
            event->ignore();
            return;
        }
        QPlainTextEdit::keyPressEvent(event);
    }
    void resizeEvent(QResizeEvent* event) override
    {
        QPlainTextEdit::resizeEvent(event);
        QTimer::singleShot(0,this,[this]{adjustRows();});
    }
private:
    void adjustRows()
    {
        const int rows=std::clamp(document()->lineCount(),1,4);
        // Let Qt finish the current layout before changing the viewport height.
        const int height=qMax(29,rows*fontMetrics().lineSpacing()+18);
        if(minimumHeight()!=height)setFixedHeight(height);
    }
};

bool hasLineBreak(const QString& value)
{
    return value.contains('\r') || value.contains('\n') ||
        value.contains(QChar::LineSeparator) || value.contains(QChar::ParagraphSeparator);
}

class DraftCombo final : public QComboBox {
protected:
    void paintEvent(QPaintEvent* event) override
    {
        QComboBox::paintEvent(event);
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(isEnabled()?QColor("#485869"):QColor("#bcc2c9"),1.25,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.translate(width()-13,height()/2);
        p.drawPolyline(QPolygonF{{-4,-2},{0,2},{4,-2}});
    }
};

struct Kind {
    StepType type;
    QString title;
    QString glyph;
};

const QList<Kind>& kinds()
{
    static const QList<Kind> entries{
        {StepType::SendKeys,QStringLiteral("模拟按键"),"Keyboard"},
        {StepType::OpenProgram,QStringLiteral("运行程序或打开文件"),"Rocket"},
        {StepType::OpenFile,QStringLiteral("打开文件"),"FileCheck"},
        {StepType::OpenFolder,QStringLiteral("打开文件夹"),"FolderOpen"},
        {StepType::OpenUrl,QStringLiteral("打开网址"),"Link"},
        {StepType::PasteText,QStringLiteral("发送文本"),"MessageSquare"},
        {StepType::LoadPage,QStringLiteral("加载动作页"),"Layers"},
        {StepType::RunScript,QStringLiteral("执行脚本"),"ScrollText"},
        {StepType::CopyText,QStringLiteral("复制文本"),"ClipboardCopy"},
        {StepType::Wait,QStringLiteral("等待"),"Clock"}
    };
    return entries;
}

QPushButton* button(const QString& label,const char* name)
{
    auto* item=new QPushButton(label);
    item->setObjectName(name);item->setAutoDefault(false);
    return item;
}
}

bool BasicActionDialog::supports(StepType type)
{
    const auto& all=kinds();
    return std::any_of(all.cbegin(),all.cend(),[type](const auto& e){return e.type==type;});
}

BasicActionDialog::BasicActionDialog(const Document& document,std::optional<StepType> type,QWidget* owner)
    :QDialog(owner),snapshot_(document)
{
    setWindowTitle(QStringLiteral("新建基础动作"));setObjectName("basicActionDialog");
    setMinimumSize(610,340);
    setStyleSheet(QStringLiteral(
        "QDialog#basicActionDialog{background:white;color:#121a26;font-size:13px;}"
        "QWidget#draftFields,QWidget#draftBody,QScrollArea#draftScroll{background:white;border:none;}"
        "QDialog#basicActionDialog QLabel{color:#202730;background:transparent;padding:0;font-size:13px;}"
        "QDialog#basicActionDialog QLineEdit,QDialog#basicActionDialog QPlainTextEdit,QDialog#basicActionDialog QComboBox{"
        "background:white;color:#16222f;border:1px solid #c5cfda;border-radius:4px;padding:4px 6px;font-size:13px;min-height:17px;}"
        "QDialog#basicActionDialog QComboBox{background:#fafbfc;padding-right:22px;}"
        "QDialog#basicActionDialog QComboBox::down-arrow{image:none;}"
        "QDialog#basicActionDialog QCheckBox::indicator{width:15px;height:15px;border:1px solid #b9c5d2;border-radius:2px;}"
        "QDialog#basicActionDialog QCheckBox::indicator:checked{border-color:#326af9;background:#326af9;}"
        "QDialog#basicActionDialog QComboBox QAbstractItemView{background:white;color:#16222f;selection-background-color:#ddecfc;selection-color:#16222f;}"
        "QDialog#basicActionDialog QLineEdit:focus,QDialog#basicActionDialog QPlainTextEdit:focus,QDialog#basicActionDialog QComboBox:focus{border-color:#428afa;}"
        "QDialog#basicActionDialog QPushButton{background:white;color:#16222f;border:1px solid #c5cfda;border-radius:4px;padding:6px 10px;}"
        "QDialog#basicActionDialog QPushButton#draftExpandUrl,QDialog#basicActionDialog QPushButton#draftExpandArgs{padding:0;font-size:18px;}"
        "QDialog#draftExpanded{background:white;}"
        "QDialog#basicActionDialog QLabel#draftExpandedHint{color:#59697a;}"
        "QDialog#basicActionDialog QPushButton:hover,QDialog#basicActionDialog QPushButton:focus{background:#edf6ff;border-color:#5696fc;}"
        "QDialog#basicActionDialog QPushButton#draftSave{background:#326af9;color:white;border:1px solid #326af9;}"
        "QDialog#basicActionDialog QPushButton#draftSave:hover{background:#2159e8;}"
        "QDialog#basicActionDialog QPushButton#draftHelp{border:none;color:#1685ed;padding-left:0;}"
        "QDialog#basicActionDialog QPushButton:disabled,QDialog#basicActionDialog QLineEdit:disabled,"
        "QDialog#basicActionDialog QPushButton#draftSave:disabled{color:#929cac;background:#f6f7f8;border-color:#d9dfe6;}"
        "QDialog#basicActionDialog QCheckBox{color:#18222e;font-size:13px;padding:1px;}"
        "QDialog#basicActionDialog QLabel#draftError{color:#a03426;}"
        "QDialog#basicActionDialog QLabel#launchStyleHint,QDialog#basicActionDialog QLabel#draftDirectoryHint{color:#77818d;}"
        "QDialog#basicActionDialog QLabel#draftShortcutHint,QDialog#basicActionDialog QLabel#draftFallbackHint{color:#77818d;}"
        "QFrame#draftSeparator{background:#d2d2d2;border:0;}"));
    draft_.id=newId();draft_.icon.clear();
    auto* outer=new QVBoxLayout(this);outer->setContentsMargins(12,12,12,14);outer->setSpacing(8);
    body_=new QWidget;body_->setObjectName("draftBody");
    auto* columns=new QHBoxLayout(body_);columns->setContentsMargins(0,0,0,0);columns->setSpacing(10);
    outer->addWidget(body_,1);
    area_=new QScrollArea;area_->setObjectName("draftScroll");area_->setWidgetResizable(true);
    auto* fields=new QWidget;fields->setObjectName("draftFields");
    form_=new QFormLayout(fields);form_->setLabelAlignment(Qt::AlignRight|Qt::AlignVCenter);
    form_->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form_->setContentsMargins(5,1,3,1);form_->setVerticalSpacing(7);form_->setHorizontalSpacing(7);
    form_->setFormAlignment(Qt::AlignTop);form_->setSizeConstraint(QLayout::SetMinimumSize);
    area_->setWidget(fields);columns->addWidget(area_,1);
    type_=new DraftCombo;type_->setObjectName("draftType");
    type_->setPlaceholderText(QStringLiteral("选择动作类型"));
    for(const auto& entry:kinds())
        type_->addItem(actionIcon({},"fa:Light_"+entry.glyph+":#529fe9"),entry.title,int(entry.type));
    type_->setCurrentIndex(type?type_->findData(int(*type)):-1);
    auto* typeLabel=new QLabel(QStringLiteral("动作类型"));typeLabel->setMinimumWidth(100);
    typeLabel->setAlignment(Qt::AlignRight|Qt::AlignVCenter);typeLabel->setBuddy(type_);
    form_->addRow(typeLabel,type_);
    language_=new DraftCombo;language_->setObjectName("draftLanguage");
    language_->addItem("PowerShell","powershell");language_->addItem("CMD","cmd");
    language_->addItem("Python","python");language_->addItem("JavaScript (WSH)","javascript");
    language_->addItem("VBScript","vbscript");
    form_->addRow(QStringLiteral("脚本类型"),language_);
    page_=new DraftCombo;page_->setObjectName("draftPage");page_->addItem(QStringLiteral("选择动作页"),QString());
    for(const auto& p:snapshot_.pages)page_->addItem(p.title+" · "+p.id.left(8),p.id);
    page_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    form_->addRow(QStringLiteral("动作页"),page_);
    targetRow_=new QWidget;
    targetRow_->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    auto* path=new QHBoxLayout(targetRow_);path->setSpacing(0);path->setContentsMargins(0,0,0,0);
    target_=new QLineEdit;target_->setObjectName("draftTarget");target_->setClearButtonEnabled(true);
    path_=new DraftPath;
    const auto expand=[this](const char* name,const QString& tip){
        auto* item=button(QStringLiteral("…"),name);
        item->setAccessibleName(tip);item->setToolTip(tip);item->setFixedWidth(36);
        item->setSizePolicy(QSizePolicy::Fixed,QSizePolicy::Expanding);
        connect(item,&QPushButton::clicked,this,&BasicActionDialog::expandField);
        return item;
    };
    expandUrl_=expand("draftExpandUrl",QStringLiteral("展开编辑网址"));
    targetLabel_=new QLabel;targetLabel_->setBuddy(target_);
    browse_=button(QStringLiteral("选择…"),"draftBrowse");
    browse_->setSizePolicy(QSizePolicy::Fixed,QSizePolicy::Expanding);
    path->addWidget(target_,1);path->addWidget(path_,1);path->addWidget(browse_);path->addWidget(expandUrl_);
    form_->addRow(targetLabel_,targetRow_);
    content_=new QPlainTextEdit;content_->setObjectName("draftContent");content_->setTabChangesFocus(true);
    content_->setMinimumHeight(130);contentLabel_=new QLabel;contentLabel_->setBuddy(content_);
    form_->addRow(contentLabel_,content_);
    sendText_=new SendTextOptions;
    form_->addRow(new QLabel,sendText_);
    connect(sendText_,&SendTextOptions::changed,this,[this]{
        content_->setPlaceholderText(sendText_->usesClipboard()?QStringLiteral("留空时粘贴剪贴板内容"):
                                                              QStringLiteral("在这里输入要发送的内容"));
        edited();
    });
    getIcon_=button(QStringLiteral("获取网站图标"),"draftWebsiteIcon");
    getIcon_->setSizePolicy(QSizePolicy::Fixed,QSizePolicy::Fixed);
    form_->addRow(new QLabel,getIcon_);
    browser_=new BrowserOptions(form_,new DraftCombo);
    connect(browser_,&BrowserOptions::changed,this,&BasicActionDialog::edited);
    arguments_=new QLineEdit;arguments_->setObjectName("draftArguments");
    argumentRow_=new QWidget;argumentRow_->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    auto* args=new QHBoxLayout(argumentRow_);args->setSpacing(0);args->setContentsMargins(0,0,0,0);
    auto* argLabel=new QLabel(QStringLiteral("参数(可选)"));argLabel->setBuddy(arguments_);
    args->addWidget(arguments_,1);args->addWidget(expand("draftExpandArgs",QStringLiteral("展开编辑程序参数")));
    form_->addRow(argLabel,argumentRow_);
    directory_=new QLineEdit;directory_->setObjectName("draftDirectory");
    form_->addRow(QStringLiteral("工作目录"),directory_);
    directoryHint_=new QLabel(QStringLiteral("选填。具体路径，或 0 表示资源管理器当前路径，1 表示程序所在目录。"));
    directoryHint_->setObjectName("draftDirectoryHint");directoryHint_->setWordWrap(true);
    directoryHint_->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
    form_->addRow(new QLabel,directoryHint_);
    style_=new WindowStyleOptions(form_,new DraftCombo);
    connect(style_,&WindowStyleOptions::changed,this,&BasicActionDialog::edited);
    options_=new LaunchOptions;form_->addRow(QStringLiteral("选项"),options_);
    options_->placeShortcut(form_);
    fallback_=fallbackEditor("draftFallback");
    form_->addRow(QStringLiteral("备用路径"),fallback_);
    fallbackHint_=new QLabel(QStringLiteral("设定备选路径，每行一个。用于多个设备路径不一致的情况。"));
    fallbackHint_->setObjectName("draftFallbackHint");
    fallbackHint_->setWordWrap(true);
    fallbackHint_->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
    form_->addRow(new QLabel,fallbackHint_);
    const auto rule=[](bool vertical){
        auto* frame=new QFrame;frame->setObjectName("draftSeparator");
        if(vertical)frame->setFixedWidth(1);else frame->setFixedHeight(1);
        return frame;
    };
    columns->addWidget(rule(true));
    auto* right=new QWidget;right->setFixedWidth(210);right->setObjectName("draftAppearance");
    auto* side=new QVBoxLayout(right);side->setSpacing(7);side->setContentsMargins(0,1,0,1);
    icon_=new IconEditor("draft");icon_->setAppearance(document.panel.iconColor,{});
    icon_->setIcon({},{});side->addWidget(icon_);side->addSpacing(1);
    title_=new QLineEdit;title_->setObjectName("draftTitle");title_->setMaxLength(80);
    description_=new QLineEdit;description_->setObjectName("draftDescription");description_->setMaxLength(180);
    auto* heading=new QLabel(QStringLiteral("标题"));heading->setBuddy(title_);side->addWidget(heading);side->addWidget(title_);
    auto* detail=new QLabel(QStringLiteral("功能/用途说明"));detail->setBuddy(description_);side->addWidget(detail);
    side->addWidget(description_);side->addStretch();columns->addWidget(right);
    error_=new QLabel;error_->setObjectName("draftError");error_->setWordWrap(true);
    error_->setTextFormat(Qt::PlainText);error_->hide();outer->addWidget(error_);
    outer->addWidget(rule(false));
    auto* footer=new QGridLayout;footer->setContentsMargins(4,3,4,1);footer->setHorizontalSpacing(10);
    auto* help=button(QStringLiteral("查看帮助"),"draftHelp");
    help->setIcon(actionIcon({},"fa:Solid_CircleQuestion:#1685ed"));
    save_=button(QStringLiteral("保存(&S)"),"draftSave");save_->setFixedSize(92,34);
    auto* cancel=button(QStringLiteral("取消(&C)"),"draftCancel");cancel->setFixedSize(92,34);
    footer->addWidget(help,0,0,Qt::AlignLeft);footer->addWidget(save_,0,1);footer->addWidget(cancel,0,2);
    footer->setColumnStretch(0,1);footer->setColumnStretch(3,1);footer->setColumnMinimumWidth(3,help->sizeHint().width());
    outer->addLayout(footer);
    icon_->setDocumentReader([this]()->const Document&{return snapshot_;});
    icon_->setPasteCheck([this](const QString& path,QString& message){
        return fitsIcon(path,message);
    });
    connect(icon_,&IconEditor::iconError,this,&BasicActionDialog::showError);
    connect(icon_,&IconEditor::changed,this,&BasicActionDialog::edited);
    connect(title_,&QLineEdit::textChanged,icon_,&IconEditor::setTitle);
    for(auto* field:{title_,description_,target_,arguments_,directory_})
        connect(field,&QLineEdit::textChanged,this,&BasicActionDialog::edited);
    connect(path_,&QPlainTextEdit::textChanged,this,&BasicActionDialog::edited);
    connect(content_,&QPlainTextEdit::textChanged,this,&BasicActionDialog::edited);
    connect(fallback_,&QPlainTextEdit::textChanged,this,&BasicActionDialog::edited);
    connect(options_,&LaunchOptions::changed,this,&BasicActionDialog::edited);
    for(auto* combo:{page_,language_})connect(combo,&QComboBox::currentIndexChanged,this,&BasicActionDialog::edited);
    connect(type_,&QComboBox::currentIndexChanged,this,&BasicActionDialog::selectType);
    connect(save_,&QPushButton::clicked,this,&BasicActionDialog::accept);
    connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
    connect(new QShortcut(QKeySequence::Save,this),&QShortcut::activated,save_,&QPushButton::click);
    connect(getIcon_,&QPushButton::clicked,this,&BasicActionDialog::fetchWebsite);
    connect(help,&QPushButton::clicked,this,[this]{
        const auto slug=current_==StepType::OpenUrl?"open-url":
            current_==StepType::PasteText?"send-text":
            current_==StepType::OpenProgram || current_==StepType::OpenFile || current_==StepType::OpenFolder?
                "run-or-open":"simple-actions";
        if(!QDesktopServices::openUrl(QUrl(QStringLiteral("https://getquicker.net/KC/Manual/Doc/")+slug)))
            showError(QStringLiteral("无法打开帮助，请检查默认浏览器。"));
    });
    auto* paths=new QMenu(browse_);paths->setObjectName("draftPaths");
    paths->addAction(QStringLiteral("已安装的软件…"),this,[this]{choosePath(true);})->setObjectName("draftInstalled");
    paths->addAction(QStringLiteral("浏览…"),this,[this]{choosePath(false);})->setObjectName("draftBrowseFile");
    connect(browse_,&QPushButton::clicked,this,[this,paths]{
        if(current_==StepType::OpenFolder)choosePath(false);
        else paths->popup(browse_->mapToGlobal(QPoint(0,browse_->height())));
    });
    selectType();
    const auto space=screen()->availableGeometry().size();
    resize(qMin(800,space.width()-46),qMin(type==StepType::OpenProgram?555:360,space.height()-60));
    if(!current_)type_->setFocus();
    else if(current_==StepType::LoadPage)page_->setFocus();
    else if(!content_->isHidden())content_->setFocus();
    else if(!path_->isHidden())path_->setFocus();
    else target_->setFocus();
}

bool BasicActionDialog::supports(const Action& action)
{
    if(action.steps.size()!=1 || !action.variables.isEmpty() || !action.subprograms.isEmpty())return false;
    const auto& step=action.steps.first();
    return supports(step.type) && step.children.isEmpty() && step.otherwise.isEmpty();
}

BasicActionDialog::BasicActionDialog(const Document& document,const Action& action,QWidget* owner)
    :BasicActionDialog(document,std::nullopt,owner)
{
    if(!supports(action)){setBusy(true);showError(QStringLiteral("请在组合动作编辑器中编辑此动作。"));return;}
    setWindowTitle(QStringLiteral("编辑动作 · %1").arg(action.title));
    draft_=action;
    const auto& step=action.steps.first();
    steps_.insert(step.type,step);
    loading_=true;
    title_->setMaxLength(qMax(80,int(action.title.size())));
    description_->setMaxLength(qMax(180,int(action.description.size())));
    title_->setText(action.title);description_->setText(action.description);
    icon_->setIcon(action.icon,action.iconFile);
    originalSymbol_=icon_->symbol();originalFile_=icon_->file();
    type_->setCurrentIndex(type_->findData(int(step.type)));
    loading_=false;
    selectType();
    if(step.type==StepType::OpenProgram)resize(width(),qMin(555,screen()->availableGeometry().height()-60));
    if(step.type==StepType::LoadPage)page_->setFocus();
    else if(!content_->isHidden())content_->setFocus();
    else if(!path_->isHidden())path_->setFocus();
    else target_->setFocus();
}

bool BasicActionDialog::fitsIcon(const QString& path,QString& message) const
{
    auto next=snapshot_;
    if(draft_.steps.isEmpty())next.actions.append(draft_);
    return fitsActionIcon(next,draft_.id,path,message);
}

Step BasicActionDialog::value() const
{
    if(!current_)return {};
    const auto ui=readFields();
    auto step=loadedStep_;
    if(ui.value!=loadedFields_.value)step.value=ui.value;
    if(ui.arguments!=loadedFields_.arguments)step.arguments=ui.arguments;
    if(ui.workingDirectory!=loadedFields_.workingDirectory)step.workingDirectory=ui.workingDirectory;
    for(const auto& key:{"activateExisting","activationShortcut","runAsAdmin","fallbackPath","windowStyle","browser","browserPath","textMode","appendEnter"}){
        if(ui.parameters.value(key)==loadedFields_.parameters.value(key))continue;
        if(ui.parameters.contains(key))step.parameters.insert(key,ui.parameters.value(key));
        else step.parameters.remove(key);
    }
    return step;
}

Step BasicActionDialog::readFields() const
{
    if(!current_)return {};
    const auto type=*current_;
    Step step;step.type=type;
    if(type==StepType::LoadPage)step.value=page_->currentData().toString();
    else if(type==StepType::PasteText || type==StepType::CopyText || type==StepType::RunScript)
        step.value=content_->toPlainText();
    else if(type==StepType::OpenProgram || type==StepType::OpenFile || type==StepType::OpenFolder)
        step.value=path_->document()->toRawText().trimmed();
    else step.value=target_->text().trimmed();
    if(type==StepType::OpenProgram)step.arguments=arguments_->text();
    if(type==StepType::OpenProgram)style_->save(step);
    if(type==StepType::OpenUrl)browser_->save(step);
    if(type==StepType::PasteText)sendText_->save(step);
    if(type==StepType::RunScript)step.arguments=language_->currentData().toString();
    if(type==StepType::OpenProgram || type==StepType::RunScript)step.workingDirectory=directory_->text().trimmed();
    if(type==StepType::OpenProgram || type==StepType::OpenFile)options_->save(step);
    if(type==StepType::OpenProgram || type==StepType::OpenFile || type==StepType::OpenFolder){
        const auto text=fallback_->toPlainText();
        if(text.trimmed().isEmpty())step.parameters.remove("fallbackPath");
        else step.parameters.insert("fallbackPath",text);
    }
    return step;
}

void BasicActionDialog::selectType()
{
    if(loading_)return;
    loading_=true;cancelWebsite();++revision_;
    if(current_)steps_.insert(*current_,value());
    current_.reset();
    if(type_->currentIndex()>=0)current_=StepType(type_->currentData().toInt());
    const auto type=current_.value_or(StepType::OpenProgram);
    auto step=steps_.value(type);step.type=type;
    if(type==StepType::Wait && !steps_.contains(type))step.value="500";
    if(type==StepType::PasteText && !steps_.contains(type))step.parameters.insert("textMode","type");
    if(type==StepType::RunScript && !steps_.contains(type))step.arguments="powershell";
    if(!steps_.contains(type) && !draft_.steps.isEmpty()){
        step.enabled=draft_.steps.first().enabled;
        step.postDelayMs=draft_.steps.first().postDelayMs;
    }
    const bool program=current_==StepType::OpenProgram,file=current_==StepType::OpenFile,folder=current_==StepType::OpenFolder;
    const bool script=current_==StepType::RunScript,page=current_==StepType::LoadPage,url=current_==StepType::OpenUrl;
    const bool text=script || current_==StepType::PasteText || current_==StepType::CopyText;
    const bool single=current_ && !text && !page;
    form_->setRowVisible(targetRow_,single);form_->setRowVisible(page_,page);
    form_->setRowVisible(content_,text);form_->setRowVisible(language_,script);
    const bool send=current_==StepType::PasteText;
    form_->setRowVisible(sendText_,send);
    if(send)sendText_->load(step);
    form_->setRowVisible(argumentRow_,program);form_->setRowVisible(directory_,program || script);
    form_->setRowVisible(directoryHint_,program);
    style_->load(step,program);
    form_->setRowVisible(options_,program || file);form_->setRowVisible(fallback_,program || file || folder);
    options_->showShortcut(program || file);
    form_->setRowVisible(fallbackHint_,program || file || folder);
    form_->setRowVisible(getIcon_,url);
    browser_->load(step,url);
    const bool local=program || file || folder;
    path_->setVisible(local);target_->setVisible(single && !local);expandUrl_->setVisible(url);
    browse_->setVisible(local);browse_->setText(folder?QStringLiteral("浏览…"):QStringLiteral("选择…"));
    const auto label=program?QStringLiteral("路径/命令"):file?QStringLiteral("文件"):folder?QStringLiteral("文件夹"):
        url?QStringLiteral("网址"):current_==StepType::Wait?QStringLiteral("等待(毫秒)"):QStringLiteral("按键");
    targetLabel_->setText(label);target_->setAccessibleName(label);
    targetLabel_->setBuddy(local?static_cast<QWidget*>(path_):target_);path_->setAccessibleName(label);
    path_->setPlaceholderText(program?QStringLiteral("notepad.exe"):QString());
    path_->setPlainText(local?step.value:QString());
    target_->setText(single && !local?step.value:QString());
    target_->setPlaceholderText(url?"https://":current_==StepType::SendKeys?"Ctrl+C":QString());
    content_->setPlainText(text?step.value:QString());
    contentLabel_->setText(script?QStringLiteral("脚本"):send?QStringLiteral("要发送的文本"):QStringLiteral("文本"));
    content_->setAccessibleName(contentLabel_->text());
    content_->setPlaceholderText(!send?QString():sendText_->usesClipboard()?
        QStringLiteral("留空时粘贴剪贴板内容"):QStringLiteral("在这里输入要发送的内容"));
    page_->setCurrentIndex(page?qMax(0,page_->findData(step.value)):0);
    language_->setCurrentIndex(script?language_->findData(step.arguments):0);
    arguments_->setText(program?step.arguments:QString());
    directory_->setText(step.workingDirectory);
    directory_->setPlaceholderText(program?QString():QStringLiteral("可选"));
    options_->load(step);fallback_->setPlainText(step.parameters.value("fallbackPath"));
    // Keep untouched values in their stored form, including CRLF and explicit defaults.
    loadedStep_=step;loadedFields_=readFields();
    loading_=false;
    refreshIcon();
    showError({});
    save_->setEnabled(current_.has_value() && !busy_);
}

void BasicActionDialog::edited()
{
    if(loading_)return;
    ++revision_;cancelWebsite();showError({});refreshIcon();
}
void BasicActionDialog::refreshIcon()
{
    const auto current=value();
    icon_->setIconSource(nullptr,current_?&current:nullptr);
    getIcon_->setEnabled(!busy_ && (site_ || (current_==StepType::OpenUrl && WebsiteIcon::accepts(target_->text()))));
}
void BasicActionDialog::showError(const QString& text)
{
    error_->setText(text.left(250));error_->setToolTip(text.toHtmlEscaped());error_->setVisible(!text.isEmpty());
}
void BasicActionDialog::setBusy(bool busy)
{
    ++revision_;busy_=busy;if(busy)cancelWebsite();
    body_->setEnabled(!busy);save_->setEnabled(!busy && current_.has_value());
    refreshIcon();
}
void BasicActionDialog::hideEvent(QHideEvent* event)
{
    ++revision_;cancelWebsite();QDialog::hideEvent(event);
}
void BasicActionDialog::cancelWebsite()
{
    if(!site_)return;
    site_->cancel();site_->deleteLater();site_=nullptr;
    getIcon_->setText(QStringLiteral("获取网站图标"));
}
void BasicActionDialog::fetchWebsite()
{
    if(site_){cancelWebsite();refreshIcon();return;}
    if(!isVisible() || busy_ || current_!=StepType::OpenUrl || !WebsiteIcon::accepts(target_->text()))return;
    auto* job=new WebsiteIcon(this);site_=job;
    getIcon_->setText(QStringLiteral("取消获取"));showError({});
    connect(job,&WebsiteIcon::finished,this,[this,job,revision=revision_](const QString& path,const QString& name,const QString& message){
        if(site_!=job || revision_!=revision || !isVisible() || busy_)return;
        cancelWebsite();refreshIcon();
        if(path.isEmpty()){showError(message);return;}
        QString issue;
        if(!fitsIcon(path,issue)){showError(issue);return;}
        icon_->setIcon(icon_->symbol(),path);
        if(!name.isEmpty() && (title_->text().trimmed().isEmpty() || title_->text()==target_->text() ||
           title_->text()==stepTypeLabel(StepType::OpenUrl)))title_->setText(name);
        edited();
    });
    job->fetch(target_->text());
}
void BasicActionDialog::expandField()
{
    if(busy_ || !isVisible() || (current_!=StepType::OpenProgram && current_!=StepType::OpenUrl))return;
    const bool url=current_==StepType::OpenUrl;
    auto* field=url?target_:arguments_;
    const auto initial=field->text();
    auto* editor=new QDialog(this);
    editor->setObjectName("draftExpanded");editor->setAttribute(Qt::WA_DeleteOnClose);
    editor->setWindowTitle(url?QStringLiteral("编辑网址"):QStringLiteral("编辑程序参数"));
    auto* layout=new QVBoxLayout(editor);
    auto* text=new QPlainTextEdit; text->setObjectName("draftExpandedText");
    text->setAccessibleName(editor->windowTitle());text->setTabChangesFocus(true);
    text->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    text->setPlainText(initial);layout->addWidget(text,1);
    auto* hint=new QLabel(QStringLiteral("内容会自动折行。按 Ctrl+Enter 确定，按 Esc 取消。"));
    hint->setObjectName("draftExpandedHint");hint->setWordWrap(true);layout->addWidget(hint);
    auto* row=new QHBoxLayout;row->addStretch();
    auto* ok=button(QStringLiteral("确定"),"draftExpandedOk");
    auto* cancel=button(QStringLiteral("取消"),"draftExpandedCancel");
    for(auto* item:{ok,cancel}){item->setFixedSize(88,32);row->addWidget(item);}
    layout->addLayout(row);
    connect(cancel,&QPushButton::clicked,editor,&QDialog::reject);
    for(auto key:{Qt::Key_Return,Qt::Key_Enter})
        connect(new QShortcut(QKeySequence(Qt::CTRL|key),editor),&QShortcut::activated,ok,&QPushButton::click);
    connect(ok,&QPushButton::clicked,editor,[this,editor,text,hint,field,initial,revision=revision_]{
        if(!isVisible() || busy_ || revision!=revision_ || field->text()!=initial){
            editor->reject();
            if(isVisible() && !busy_)showError(QStringLiteral("动作已更改，未覆盖当前内容。请重新展开编辑。"));
            return;
        }
        const auto result=text->document()->toRawText();
        if(hasLineBreak(result) || result.contains(QChar::Null)){
            hint->setText(QStringLiteral("请将内容放在一行中，移除手动换行或无效字符。"));
            text->setFocus();return;
        }
        if(result.size()>field->maxLength()){
            hint->setText(QStringLiteral("最多可输入 %1 个字符。").arg(field->maxLength()));
            text->setFocus();return;
        }
        if(result!=initial)field->setText(result);
        editor->accept();field->setFocus();
    });
    editor->resize(qMin(600,screen()->availableGeometry().width()-40),
                   qMin(285,screen()->availableGeometry().height()-60));
    editor->open();text->setFocus();
}

void BasicActionDialog::choosePath(bool installed)
{
    if(!isVisible() || busy_ || (current_!=StepType::OpenProgram && current_!=StepType::OpenFolder && current_!=StepType::OpenFile))return;
    const auto revision=revision_;
    if(installed){
        if(current_==StepType::OpenFolder)return;
        auto* picker=new PanelToolsWindow(PanelToolsWindow::Source::Picker,this);
        picker->setAttribute(Qt::WA_DeleteOnClose);
        connect(picker,&QDialog::accepted,this,[this,picker,revision]{
            if(revision!=revision_ || !isVisible() || busy_)return;
            if(const auto selected=picker->selectedApplication()){
                const auto type=current_==StepType::OpenProgram?StepType::OpenProgram:selected->type;
                applyPath(selected->key,type,true);
            }
        });
        picker->open();return;
    }
    const bool folder=current_==StepType::OpenFolder;
    const auto file=folder?QFileDialog::getExistingDirectory(this,QStringLiteral("选择文件夹"),path_->document()->toRawText()):
        QFileDialog::getOpenFileName(this,QStringLiteral("选择文件"),path_->document()->toRawText(),
            current_==StepType::OpenProgram?QStringLiteral("程序与快捷方式 (*.exe *.com *.lnk *.appref-ms *.url);;全部文件 (*)"):
            QStringLiteral("全部文件 (*)"),nullptr,QFileDialog::DontResolveSymlinks);
    if(file.isEmpty() || revision!=revision_ || !isVisible() || busy_)return;
    applyPath(file,*current_,false);
}

void BasicActionDialog::applyPath(const QString& path,StepType type,bool fromPicker)
{
    const QFileInfo file(path);const bool folder=type==StepType::OpenFolder;
    if((folder?!file.isDir():!file.isFile()) || !file.isReadable()){showError(QStringLiteral("文件或文件夹不可用。"));return;}
    type_->setCurrentIndex(type_->findData(int(type)));
    path_->setPlainText(file.absoluteFilePath());
    const auto name=folder?file.fileName():file.completeBaseName();
    title_->setText(name.isEmpty()?file.fileName():name);
    QString warning;
    const auto selected=type==StepType::OpenProgram?programActionIcon(file.absoluteFilePath(),warning):
        fromPicker?file.absoluteFilePath():fileActionIcon(file.absoluteFilePath(),folder,warning);
    if(!selected.isEmpty())icon_->setIcon(icon_->symbol(),selected);
    edited();showError(warning);
}

void BasicActionDialog::accept()
{
    if(!current_ || busy_ || !isVisible() || !saveAction)return;
    auto action=draft_;
    action.title=title_->text();action.description=description_->text();
    if(action.steps.isEmpty() || icon_->symbol()!=originalSymbol_ || icon_->file()!=originalFile_){
        action.icon=icon_->symbol();action.iconFile=icon_->file();
    }
    action.steps={value()};
    if(!path_->isHidden() && hasLineBreak(action.steps.first().value)){
        showError(QStringLiteral("路径中不能包含换行。多个路径请填写在备用路径中。"));
        path_->setFocus();return;
    }
    auto error=validateAction(action);
    if(!error.isEmpty()){
        showError(error);
        if(action.title.trimmed().isEmpty())title_->setFocus();
        else if(current_==StepType::LoadPage)page_->setFocus();
        else if(current_==StepType::OpenUrl && error.contains(QStringLiteral("浏览器")))browser_->focusError();
        else if(!path_->isHidden())path_->setFocus();
        else if(!targetRow_->isHidden())target_->setFocus();
        else content_->setFocus();
        return;
    }
    cancelWebsite();
    if(!saveAction(action,error)){showError(error);return;}
    QDialog::accept();
}

} // namespace ap
