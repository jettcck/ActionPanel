#include "editorwindow.h"
#include "actionmenu.h"
#include "workflowrefactor.h"
#include "launchoptions.h"
#include "browseroptions.h"
#include "sendtextoptions.h"
#include "iconeditor.h"
#include "actionicon.h"
#include "websiteicon.h"
#include "paneltools.h"
#include <QMenu>
#include <QFileInfo>
#include <QJsonDocument>
#include "hotkey.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSplitter>
#include <QStatusBar>
#include <QVBoxLayout>
#include <algorithm>

namespace ap {
namespace {
QPushButton* button(const QString& text, const char* name, QBoxLayout* layout)
{
    auto* result = new QPushButton(text);
    result->setObjectName(QLatin1String(name));
    layout->addWidget(result);
    return result;
}
QString stepCaption(const Step& step, qsizetype index)
{
    auto detail = step.value.simplified();
    if (step.type == StepType::Wait) detail += QStringLiteral(" 毫秒");
    if(step.type==StepType::PasteText && detail.isEmpty() && step.parameters.value("textMode","paste")=="paste")
        detail=QStringLiteral("粘贴当前剪贴板");
    return QStringLiteral("%1   %2\n      %3").arg(index + 1, 2, 10, QChar('0')).arg(stepTypeLabel(step.type), detail.left(45));
}
}

EditorWindow::EditorWindow(QWidget* parent) : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("ActionPanel · 动作编辑器"));
    resize(1150, 820);
    setMinimumSize(1040, 760);
    auto* root = new QWidget;
    setCentralWidget(root);
    auto* layout = new QVBoxLayout(root);
    layout->setContentsMargins(26, 24, 26, 12); layout->setSpacing(20);

    auto* header = new QHBoxLayout;
    auto* branding = new QVBoxLayout;
    auto* brandRow = new QHBoxLayout;
    brandRow->setSpacing(8);
    auto* brand = new QLabel("ActionPanel"); brand->setObjectName("brand");
    auto* brandPill = new QLabel(QStringLiteral("✨ 本地极速版 · 零数据库")); brandPill->setObjectName("badge");
    brandRow->addWidget(brand); brandRow->addWidget(brandPill); brandRow->addStretch();
    auto* subtitle = new QLabel(QStringLiteral("把重复操作，变成一个顺手的动作")); subtitle->setObjectName("subtitle");
    branding->addLayout(brandRow); branding->addWidget(subtitle);
    header->addLayout(branding); header->addStretch();
    hotkey_ = new QLineEdit;
    hotkey_->setObjectName("hotkeyInput"); hotkey_->setMaximumWidth(180);
    hotkey_->setPlaceholderText("Ctrl+Shift+Space");
    header->addWidget(hotkey_);
    auto* apply = button(QStringLiteral("应用热键"), "applyHotkey", header);
    connect(apply, &QPushButton::clicked, this, [this] { emit hotkeyRequested(hotkey_->text()); });
    auto* guide = button(QStringLiteral("📖 配置教程"), "openGuide", header);
    guide->setProperty("accentRole", "accent");
    connect(guide, &QPushButton::clicked, this, &EditorWindow::guideRequested);
    auto* palette = button(QStringLiteral("打开面板 ↗"), "showPalette", header);
    palette->setProperty("accentRole", "primary");
    connect(palette, &QPushButton::clicked, this, &EditorWindow::showPaletteRequested);
    layout->addLayout(header);

    auto* body = new QHBoxLayout;
    body->setSpacing(16);
    auto* sidebar = new QFrame; sidebar->setObjectName("surface"); sidebar->setFixedWidth(280);
    auto* side = new QVBoxLayout(sidebar); side->setContentsMargins(16, 17, 16, 14);
    auto* sideHeader = new QHBoxLayout;
    auto* heading = new QLabel(QStringLiteral("我的动作")); heading->setObjectName("section");
    sideHeader->addWidget(heading); sideHeader->addStretch();
    auto* add = button(QStringLiteral("＋ 新建"), "addAction", sideHeader);
    add->setProperty("accentRole", "primary");
    connect(add, &QPushButton::clicked, this, &EditorWindow::addAction);
    side->addLayout(sideHeader);
    count_ = new QLabel; count_->setObjectName("subtitle"); side->addWidget(count_);
    actions_ = new QListWidget;
    actions_->setObjectName("actionsList"); actions_->setWordWrap(true);
    actions_->setDragDropMode(QAbstractItemView::InternalMove);
    actions_->setDefaultDropAction(Qt::MoveAction);
    side->addWidget(actions_, 1);
    auto* actionTools = new QHBoxLayout;
    auto* actionUp = button(QStringLiteral("↑"), "actionUp", actionTools);
    auto* actionDown = button(QStringLiteral("↓"), "actionDown", actionTools);
    auto* remove = button(QStringLiteral("删除动作"), "danger", actionTools);
    connect(actionUp, &QPushButton::clicked, this, [this] { moveAction(-1); });
    connect(actionDown, &QPushButton::clicked, this, [this] { moveAction(1); });
    connect(remove, &QPushButton::clicked, this, &EditorWindow::deleteAction);
    side->addLayout(actionTools);
    auto* config = new QPushButton(QStringLiteral("打开配置目录"));
    config->setObjectName("openConfig");
    connect(config, &QPushButton::clicked, this, &EditorWindow::configFolderRequested);
    side->addWidget(config);
    body->addWidget(sidebar);

    editorSurface_ = new QFrame; editorSurface_->setObjectName("surface");
    auto* edit = new QVBoxLayout(editorSurface_);
    edit->setSizeConstraint(QLayout::SetMinimumSize);
    edit->setContentsMargins(22, 20, 22, 18); edit->setSpacing(14);
    auto* editHeader = new QHBoxLayout;
    auto* editorTitle = new QLabel(QStringLiteral("动作编辑器")); editorTitle->setObjectName("section");
    editHeader->addWidget(editorTitle); editHeader->addStretch();
    auto* workflow=button(QStringLiteral("组合动作…"),"openWorkflow",editHeader);
    connect(workflow,&QPushButton::clicked,this,[this]{if(auto* a=currentAction())emit workflowRequested(a->id);});
    run_ = button(QStringLiteral("▶ 运行动作"), "primary", editHeader);
    run_->setAccessibleName(QStringLiteral("运行动作"));
    connect(run_, &QPushButton::clicked, this, [this] { if (auto* action = currentAction()) emit runRequested(action->id); });
    edit->addLayout(editHeader);
    auto* metadata = new QFormLayout;
    metadata->setHorizontalSpacing(14); metadata->setVerticalSpacing(8);
    auto* titleRow = new QWidget;
    auto* titleLayout = new QHBoxLayout(titleRow); titleLayout->setContentsMargins(0, 0, 0, 0);
    icon_ = new IconEditor("action");
    title_ = new QLineEdit; title_->setObjectName("actionTitle"); title_->setMaxLength(80);
    titleLayout->addWidget(title_);
    description_ = new QLineEdit; description_->setObjectName("actionDescription"); description_->setMaxLength(180);
    metadata->addRow(QStringLiteral("名称"), titleRow);
    metadata->addRow(QStringLiteral("图标"),icon_);
    metadata->addRow(QStringLiteral("一句话说明"), description_);
    realtimeSearch_ = new QCheckBox(QStringLiteral("支持实时搜索（输入时传入 search: 查询词）"));
    realtimeSearch_->setObjectName("actionRealtimeSearch");
    realtimeSearch_->setToolTip(QStringLiteral("动作需要返回多行结果或 CustomSearchResult JSON。"));
    auto* searchOptions=new QHBoxLayout;
    searchOptions->addWidget(realtimeSearch_);searchOptions->addStretch();
    auto* menuEditor=button(QStringLiteral("右键菜单定义…"),"editActionMenu",searchOptions);
    metadata->addRow(QStringLiteral("选项"),searchOptions);
    connect(menuEditor,&QPushButton::clicked,this,[this]{
        if(loading_ || !currentAction())return;
        const auto id=currentAction()->id;
        auto text=currentAction()->contextMenu;
        if(editActionMenu(this,text,document_) && editorSurface_->isEnabled() && currentAction() &&
           currentAction()->id==id && text!=currentAction()->contextMenu){
            currentAction()->contextMenu=text;commit();
        }
    });
    auto* hotkeyRow=new QWidget;auto* hotkeyLayout=new QHBoxLayout(hotkeyRow);hotkeyLayout->setContentsMargins(0,0,0,0);
    actionHotkey_=new QLineEdit;actionHotkey_->setObjectName("actionHotkey");actionHotkey_->setMaxLength(128);actionHotkey_->setPlaceholderText(QStringLiteral("例如 Ctrl+Alt+F8；留空取消"));hotkeyLayout->addWidget(actionHotkey_);
    auto* applyActionHotkey=button(QStringLiteral("应用"),"applyActionHotkey",hotkeyLayout);
    metadata->addRow(QStringLiteral("全局快捷键"),hotkeyRow);
    connect(applyActionHotkey,&QPushButton::clicked,this,[this]{
        auto* action=currentAction();if(loading_||!action)return;QString value=actionHotkey_->text().trimmed(),error;HotkeySpec spec;
        if(!value.isEmpty()){if(!parseHotkey(value,spec,error)){setStatus(error);return;}value=spec.text;}
        actionHotkey_->setText(value);if(action->hotkey==value)return;action->hotkey=value;commit();
    });
    edit->addLayout(metadata);

    auto* stepsHeader = new QHBoxLayout;
    auto* stepsTitle = new QLabel(QStringLiteral("执行步骤")); stepsTitle->setObjectName("section");
    stepsHeader->addWidget(stepsTitle); stepsHeader->addStretch();
    auto* addStepButton = button(QStringLiteral("＋ 添加步骤"), "addStep", stepsHeader);
    auto* stepUp = button(QStringLiteral("↑"), "stepUp", stepsHeader);
    auto* stepDown = button(QStringLiteral("↓"), "stepDown", stepsHeader);
    auto* stepDelete = button(QStringLiteral("移除"), "deleteStep", stepsHeader);
    connect(addStepButton, &QPushButton::clicked, this, &EditorWindow::addStep);
    connect(stepUp, &QPushButton::clicked, this, [this] { moveStep(-1); });
    connect(stepDown, &QPushButton::clicked, this, [this] { moveStep(1); });
    connect(stepDelete, &QPushButton::clicked, this, &EditorWindow::deleteStep);
    edit->addLayout(stepsHeader);
    steps_ = new QListWidget; steps_->setObjectName("stepsList");
    steps_->setMinimumHeight(125); steps_->setMaximumHeight(215);
    steps_->setDragDropMode(QAbstractItemView::InternalMove);
    steps_->setDefaultDropAction(Qt::MoveAction);
    edit->addWidget(steps_, 1);

    auto* parameterSurface = new QFrame; parameterSurface->setObjectName("stepSurface");
    auto* parameters = new QFormLayout(parameterSurface);
    parameters->setContentsMargins(14, 14, 14, 14); parameters->setSpacing(8);
    type_ = new QComboBox; type_->setObjectName("stepType");
    for (const auto type : stepTypes()) if(static_cast<int>(type)<=static_cast<int>(StepType::LoadPage))type_->addItem(stepTypeLabel(type), static_cast<int>(type));
    parameters->addRow(QStringLiteral("步骤类型"), type_);
    scriptLanguage_ = new QComboBox; scriptLanguage_->setObjectName("scriptLanguage");
    scriptLanguage_->addItem("PowerShell", "powershell"); scriptLanguage_->addItem("CMD", "cmd");
    scriptLanguage_->addItem("Python", "python"); scriptLanguage_->addItem("JavaScript (Windows Script Host)", "javascript");
    scriptLanguage_->addItem("VBScript", "vbscript"); parameters->addRow(scriptLanguage_);
    pageTarget_ = new QComboBox; pageTarget_->setObjectName("pageTarget"); parameters->addRow(pageTarget_);
    value_ = new QPlainTextEdit; value_->setObjectName("stepValue"); value_->setFixedHeight(72);
    value_->setTabChangesFocus(true);
    valueLabel_ = new QLabel(QStringLiteral("内容"));
    auto* pathRow = new QHBoxLayout;
    pathRow->addWidget(value_, 1);
    browse_ = new QPushButton(QStringLiteral("选择…"));
    browse_->setObjectName("browseStep");
    pathRow->addWidget(browse_, 0, Qt::AlignTop);
    websiteButton_=new QPushButton(QStringLiteral("获取网站图标"));
    websiteButton_->setObjectName("fetchWebsiteIcon");
    websiteButton_->setToolTip(QStringLiteral("请求当前网页和同站点图标。单步骤新动作也会填写网页标题。"));
    websiteButton_->setSizePolicy(QSizePolicy::Fixed,QSizePolicy::Fixed);
    websiteButton_->hide();
    connect(websiteButton_,&QPushButton::clicked,this,&EditorWindow::fetchWebsiteIcon);
    auto* valueLayout=new QVBoxLayout;
    valueLayout->setSpacing(2);valueLayout->addLayout(pathRow);
    valueLayout->addWidget(websiteButton_,0,Qt::AlignLeft);
    parameters->addRow(valueLabel_,valueLayout);
    sendText_=new SendTextOptions;
    parameters->addRow(new QLabel,sendText_);
    connect(sendText_,&SendTextOptions::changed,this,[this]{
        if(loading_)return;
        auto* step=currentStep();
        if(!step || step->type!=StepType::PasteText)return;
        sendText_->save(*step);
        updateStepFields();
        if(auto* item=steps_->currentItem())item->setText(stepCaption(*step,steps_->currentRow()));
        commit();
    });
    browser_=new BrowserOptions(parameters);
    connect(browser_,&BrowserOptions::changed,this,[this]{
        if(loading_)return;
        auto* step=currentStep();
        if(!step || step->type!=StepType::OpenUrl)return;
        browser_->save(*step);
        commit();
    });
    argumentsRow_ = new QWidget;
    auto* argumentLayout = new QHBoxLayout(argumentsRow_); argumentLayout->setContentsMargins(0, 0, 0, 0);
    arguments_ = new QLineEdit; arguments_->setObjectName("stepArguments");
    arguments_->setPlaceholderText(QStringLiteral("程序参数，例如：\"C:\\My Files\\notes.txt\""));
    argumentLayout->addWidget(new QLabel(QStringLiteral("参数"))); argumentLayout->addWidget(arguments_, 1);
    parameters->addRow(argumentsRow_);
    directoryRow_ = new QWidget;
    auto* directoryLayout = new QHBoxLayout(directoryRow_); directoryLayout->setContentsMargins(0, 0, 0, 0);
    directory_ = new QLineEdit; directory_->setObjectName("workingDirectory"); directory_->setPlaceholderText(QStringLiteral("可选工作目录"));
    directoryLayout->addWidget(new QLabel(QStringLiteral("工作目录"))); directoryLayout->addWidget(directory_, 1);
    parameters->addRow(directoryRow_);
    windowStyle_=new WindowStyleOptions(parameters);
    connect(windowStyle_,&WindowStyleOptions::changed,this,[this]{
        if(loading_)return;
        auto* step=currentStep();
        if(!step || step->type!=StepType::OpenProgram)return;
        windowStyle_->save(*step);
        commit();
    });
    launchOptions_ = new LaunchOptions;
    parameters->addRow(launchOptions_);
    connect(launchOptions_, &LaunchOptions::changed, this, [this] {
        if (loading_) return;
        auto* step = currentStep();
        if (!step || (step->type != StepType::OpenProgram && step->type != StepType::OpenFile)) return;
        launchOptions_->save(*step);
        commit();
    });
    fallbackRow_ = new QWidget;
    auto* fallbackLayout = new QHBoxLayout(fallbackRow_);
    fallbackLayout->setContentsMargins(0, 0, 0, 0);
    fallbackPath_=fallbackEditor("fallbackPath");
    fallbackPath_->setPlaceholderText(QStringLiteral("每行一个路径，支持变量"));
    fallbackLayout->addWidget(new QLabel(QStringLiteral("备用路径")));
    fallbackLayout->addWidget(fallbackPath_, 1);
    parameters->addRow(fallbackRow_);
    parameterHint_ = new QLabel; parameterHint_->setObjectName("hint"); parameterHint_->setWordWrap(true);
    parameters->addRow(parameterHint_);
    edit->addWidget(parameterSurface);
    auto* editorScroll=new QScrollArea;editorScroll->setObjectName("actionEditorScroll");editorScroll->setWidgetResizable(true);editorScroll->setWidget(editorSurface_);body->addWidget(editorScroll,1);
    layout->addLayout(body, 1);

    auto* footer = new QHBoxLayout;
    auto* local = new QLabel("ACTIONPANEL  /  LOCAL DESKTOP AUTOMATION"); local->setObjectName("hint");
    footer->addWidget(local); footer->addStretch();
    auto* saved = new QLabel(QStringLiteral("修改自动保存 · 关闭后驻留托盘")); saved->setObjectName("hint"); footer->addWidget(saved);
    cancel_ = button(QStringLiteral("取消运行"), "cancelRun", footer); cancel_->hide();
    connect(cancel_, &QPushButton::clicked, this, &EditorWindow::cancelRequested);
    layout->addLayout(footer);
    statusBar()->setSizeGripEnabled(true);
    statusBar()->showMessage(QStringLiteral("准备就绪"));

    connect(actions_, &QListWidget::currentRowChanged, this, [this] { if (!loading_) selectAction(); });
    connect(steps_, &QListWidget::currentRowChanged, this, [this] { if (!loading_) selectStep(); });
    const auto metadataChanged = [this] {
        if (loading_) return;
        auto* action = currentAction(); if (!action) return;
        action->title = title_->text(); action->description = description_->text(); action->icon = icon_->symbol();action->iconFile=icon_->file();
        if (auto* item = actions_->currentItem()){item->setText(QStringLiteral("%1\n%2").arg(action->title, action->description));item->setIcon(actionIcon(action->iconFile,action->icon,document_.panel.iconColor));}
        commit();
    };
    connect(title_, &QLineEdit::textChanged, icon_, &IconEditor::setTitle);
    connect(title_, &QLineEdit::textChanged, this, metadataChanged);
    connect(description_, &QLineEdit::textChanged, this, metadataChanged);
    connect(realtimeSearch_, &QCheckBox::toggled, this, [this](bool enabled) {
        if (loading_) return;
        if (auto* action=currentAction(); action && action->supportsRealtimeSearch!=enabled) {
            action->supportsRealtimeSearch=enabled;
            commit();
        }
    });
    icon_->setDocumentReader([this]() -> const Document& {return document_;});
    icon_->setPasteCheck([this](const QString& path,QString& error){
        const auto* target=currentAction();
        return target && fitsActionIcon(document_,target->id,path,error);
    });
    connect(icon_,&IconEditor::iconError,this,&EditorWindow::setStatus);
    connect(icon_, &IconEditor::changed, this, metadataChanged);
    connect(type_, &QComboBox::currentIndexChanged, this, [this] {
        if (loading_) return;
        auto* step = currentStep(); if (!step) return;
        if(step->type==StepType::OpenUrl){
            step->parameters.remove("browser");
            step->parameters.remove("browserPath");
        }
        if(step->type==StepType::OpenProgram)step->parameters.remove("windowStyle");
        if(step->type==StepType::PasteText){
            step->parameters.remove("textMode");
            step->parameters.remove("appendEnter");
        }
        if(type_->currentData().toInt()==int(StepType::PasteText))step->parameters.insert("textMode","type");
        step->type = static_cast<StepType>(type_->currentData().toInt());
        if (step->type == StepType::RunScript) step->arguments = QStringLiteral("powershell");
        if (step->type == StepType::Wait && step->value.isEmpty()) step->value = QStringLiteral("500");
        selectStep();
        if (auto* item = steps_->currentItem()) item->setText(stepCaption(*step, steps_->currentRow()));
        commit();
    });
    connect(scriptLanguage_, &QComboBox::currentIndexChanged, this, [this] {
        if (!loading_) if (auto* step = currentStep()) { step->arguments = scriptLanguage_->currentData().toString(); arguments_->setText(step->arguments); commit(); }
    });
    connect(pageTarget_, &QComboBox::currentIndexChanged, this, [this] {
        if (!loading_ && pageTarget_->currentIndex() >= 0) if (auto* step = currentStep()) {
            step->value = pageTarget_->currentData().toString(); value_->setPlainText(step->value); commit();
        }
    });
    const auto stepChanged = [this] {
        if (loading_) return;
        auto* step = currentStep(); if (!step) return;
        step->value = value_->toPlainText(); step->arguments = arguments_->text(); step->workingDirectory = directory_->text();
        icon_->setIconSource(currentAction(),step);
        if (auto* item = steps_->currentItem()) item->setText(stepCaption(*step, steps_->currentRow()));
        commit();
    };
    connect(value_, &QPlainTextEdit::textChanged, this, stepChanged);
    connect(arguments_, &QLineEdit::textChanged, this, stepChanged);
    connect(directory_, &QLineEdit::textChanged, this, stepChanged);
    connect(fallbackPath_, &QPlainTextEdit::textChanged, this, [this] {
        if (loading_) return;
        auto* step = currentStep();
        if (!step || (step->type != StepType::OpenProgram && step->type != StepType::OpenFile &&
                      step->type != StepType::OpenFolder)) return;
        const auto path=fallbackPath_->toPlainText();
        if (path.trimmed().isEmpty()) step->parameters.remove("fallbackPath");
        else step->parameters.insert("fallbackPath", path);
        commit();
    });
    auto* pathMenu = new QMenu(browse_);
    pathMenu->setObjectName("stepPathMenu");
    auto* installed = pathMenu->addAction(QStringLiteral("已安装的软件…"), this, &EditorWindow::chooseInstalledApplication);
    installed->setObjectName("chooseInstalledApplication");
    auto* localPath = pathMenu->addAction(QStringLiteral("浏览…"), this, &EditorWindow::browsePath);
    localPath->setObjectName("browseLocalPath");
    connect(browse_, &QPushButton::clicked, this, [this, pathMenu] {
        const auto* step = currentStep();
        if (!step || !value_->isEnabled()) return;
        if (step->type == StepType::OpenFolder) { browsePath(); return; }
        if (step->type == StepType::OpenProgram || step->type == StepType::OpenFile)
            pathMenu->popup(browse_->mapToGlobal(QPoint(0, browse_->height())));
    });
    connect(actions_->model(), &QAbstractItemModel::rowsMoved, this, [this] {
        if (loading_) return;
        QVector<Action> ordered;
        for (int row = 0; row < actions_->count(); ++row) {
            const auto id = actions_->item(row)->data(Qt::UserRole).toString();
            for (const auto& action : document_.actions) if (action.id == id) { ordered.append(action); break; }
        }
        document_.actions = ordered; selectAction(); commit();
    });
    connect(steps_->model(), &QAbstractItemModel::rowsMoved, this, [this](const QModelIndex&, int first, int last, const QModelIndex&, int destination) {
        if (loading_ || first != last) return;
        if (auto* action = currentAction()) {
            const int target = destination > first ? destination - 1 : destination;
            action->steps.move(first, target);
            QMetaObject::invokeMethod(this, [this, target] { refreshSteps(target); commit(); }, Qt::QueuedConnection);
        }
    });
}

void EditorWindow::setDocument(const Document& document)
{
    const auto id = currentAction() ? currentAction()->id : QString();
    document_ = document; hotkey_->setText(document.hotkey); refreshActions(id);
}
void EditorWindow::setHotkeyText(const QString& text) { document_.hotkey = text; hotkey_->setText(text); }
void EditorWindow::editAction(const QString& id) { refreshActions(id); }
void EditorWindow::setStatus(const QString& text) { statusBar()->showMessage(text); }
void EditorWindow::setBusy(bool busy)
{
    if(busy)cancelWebsiteIcon();
    editorSurface_->setEnabled(!busy && currentAction());actions_->setEnabled(!busy);cancel_->setVisible(busy);
}

Action* EditorWindow::currentAction()
{
    const auto* item = actions_->currentItem();
    if (!item) return nullptr;
    const auto id = item->data(Qt::UserRole).toString();
    for (auto& action : document_.actions) if (action.id == id) return &action;
    return nullptr;
}

Step* EditorWindow::currentStep()
{
    auto* action = currentAction(); const int row = steps_->currentRow();
    return action && row >= 0 && row < action->steps.size() ? &action->steps[row] : nullptr;
}

void EditorWindow::refreshActions(const QString& selectedId)
{
    loading_ = true;
    actions_->clear();
    int selected = 0;
    for (qsizetype i = 0; i < document_.actions.size(); ++i) {
        const auto& action = document_.actions[i];
        auto* item = new QListWidgetItem(QStringLiteral("%1\n%2").arg(action.title, action.description), actions_);
        item->setIcon(actionIcon(action.iconFile,action.icon,document_.panel.iconColor));
        item->setData(Qt::UserRole, action.id);
        if (action.id == selectedId) selected = static_cast<int>(i);
    }
    count_->setText(QStringLiteral("%1 个本地动作").arg(document_.actions.size()));
    actions_->setCurrentRow(document_.actions.isEmpty() ? -1 : selected);
    loading_ = false;
    selectAction();
}

void EditorWindow::selectAction()
{
    loading_ = true;
    const auto* action = currentAction();
    editorSurface_->setEnabled(action != nullptr);
    title_->setText(action ? action->title : QString());
    description_->setText(action ? action->description : QString());
    realtimeSearch_->setChecked(action && action->supportsRealtimeSearch);
    actionHotkey_->setText(action ? action->hotkey : QString());
    icon_->setAppearance(document_.panel.iconColor,title_->text());
    icon_->setIcon(action ? action->icon : QString(),action ? action->iconFile : QString());
    icon_->setIconSource(action);
    loading_ = false;
    refreshSteps();
}

void EditorWindow::refreshSteps(int row)
{
    loading_ = true; steps_->clear();
    if (const auto* action = currentAction()) {
        for (qsizetype i = 0; i < action->steps.size(); ++i) steps_->addItem(stepCaption(action->steps[i], i));
        steps_->setCurrentRow(action->steps.isEmpty() ? -1 : std::clamp(row, 0, static_cast<int>(action->steps.size() - 1)));
    }
    loading_ = false; selectStep();
    run_->setEnabled(currentAction() && !currentAction()->steps.isEmpty());
}

void EditorWindow::selectStep()
{
    cancelWebsiteIcon();
    loading_ = true;
    const auto* step = currentStep();
    const bool basic=step && static_cast<int>(step->type)<=static_cast<int>(StepType::LoadPage) && step->children.isEmpty() && step->otherwise.isEmpty();
    type_->setEnabled(basic); value_->setEnabled(basic);
    arguments_->setEnabled(step != nullptr); directory_->setEnabled(step != nullptr);
    type_->setCurrentIndex(step ? type_->findData(static_cast<int>(step->type)) : -1);
    value_->setPlainText(step ? step->value : QString());
    arguments_->setText(step ? step->arguments : QString()); directory_->setText(step ? step->workingDirectory : QString());
    if (step) launchOptions_->load(*step);
    browser_->load(step?*step:Step{});
    browser_->setEnabled(basic);
    sendText_->setVisible(step && step->type==StepType::PasteText);
    sendText_->setEnabled(basic);
    if(step && step->type==StepType::PasteText)sendText_->load(*step);
    windowStyle_->load(step?*step:Step{},step!=nullptr);
    windowStyle_->setEnabled(basic);
    fallbackPath_->setPlainText(step ? step->parameters.value("fallbackPath") : QString());
    scriptLanguage_->setCurrentIndex(step ? scriptLanguage_->findData(step->arguments) : -1);
    pageTarget_->clear(); pageTarget_->addItem(QStringLiteral("选择动作页"), QString());
    for (const auto& page : document_.pages) pageTarget_->addItem(page.title + " · " + page.id.left(8), page.id);
    pageTarget_->setCurrentIndex(step ? pageTarget_->findData(step->value) : 0);
    updateStepFields(); loading_ = false;
}

void EditorWindow::updateStepFields()
{
    icon_->setIconSource(currentAction(),currentStep());
    updateWebsiteButton();
    const auto* step = currentStep();
    const auto type = step ? step->type : StepType::CopyText;
    scriptLanguage_->setVisible(step && type == StepType::RunScript);
    pageTarget_->setVisible(step && type == StepType::LoadPage);
    value_->setVisible(type != StepType::LoadPage); valueLabel_->setVisible(type != StepType::LoadPage);
    argumentsRow_->setVisible(step && type == StepType::OpenProgram);
    fallbackRow_->setVisible(step && (type == StepType::OpenProgram || type == StepType::OpenFile || type == StepType::OpenFolder));
    launchOptions_->setVisible(step && (type == StepType::OpenProgram || type == StepType::OpenFile));
    launchOptions_->setEnabled(value_->isEnabledTo(editorSurface_));
    fallbackPath_->setEnabled(value_->isEnabledTo(editorSurface_));
    directory_->setPlaceholderText(type == StepType::OpenProgram
        ? QStringLiteral("留空或填写目录，0 为当前资源管理器目录，1 为程序所在目录") : QStringLiteral("可选工作目录"));
    directoryRow_->setVisible(step && (type == StepType::OpenProgram || type == StepType::RunScript));
    arguments_->setPlaceholderText(type == StepType::RunScript ? QStringLiteral("powershell / cmd / python / javascript / vbscript") : QStringLiteral("程序参数"));
    browse_->setVisible(step && (type == StepType::OpenProgram || type == StepType::OpenFolder || type == StepType::OpenFile));
    browse_->setText(type == StepType::OpenFolder ? QStringLiteral("浏览文件夹…") : QStringLiteral("选择…"));
    browse_->setEnabled(value_->isEnabledTo(editorSurface_));
    QString hint, label, placeholder;
    switch (type) {
    case StepType::OpenProgram: label = QStringLiteral("程序"); placeholder = "notepad.exe"; hint = QStringLiteral("程序路径和参数分开填写，含空格的参数用双引号括起。"); break;
    case StepType::OpenFolder: label = QStringLiteral("文件夹"); placeholder = "C:\\Users"; hint = QStringLiteral("填写已有文件夹的完整路径。"); break;
    case StepType::OpenUrl: label = QStringLiteral("网址"); placeholder = "https://doc.qt.io/qt-6/"; hint = QStringLiteral("使用所选浏览器打开 HTTP(S) 网页。"); break;
    case StepType::CopyText: label = QStringLiteral("文本"); hint = QStringLiteral("将内容写入剪贴板，可配合后续粘贴步骤。"); break;
    case StepType::PasteText:
        label=QStringLiteral("要发送的文本");
        hint=sendText_->usesClipboard()?QStringLiteral("将内容复制后粘贴。留空时使用当前剪贴板。"):
                                        QStringLiteral("直接模拟键入文本，不改动剪贴板。");
        break;
    case StepType::Wait: label = QStringLiteral("毫秒"); placeholder = "500"; hint = QStringLiteral("0–60000 毫秒，等待期间可取消。"); break;
    case StepType::OpenFile: label = QStringLiteral("文件"); hint = QStringLiteral("用系统默认关联程序打开文件。"); break;
    case StepType::SendKeys: label = QStringLiteral("按键"); placeholder = "Ctrl+C"; hint = QStringLiteral("支持组合键、单键，逗号分隔最多四组，例如 Ctrl+K, Ctrl+D。"); break;
    case StepType::RunScript: label = QStringLiteral("脚本"); hint = QStringLiteral("选择脚本类型并填写内容。运行时等待脚本退出，失败停止。"); break;
    case StepType::LoadPage: label = QStringLiteral("动作页"); hint = QStringLiteral("从列表选择动作页，运行后临时加载到上下文区域。"); break;
    default: label=QStringLiteral("模块输入");hint=QStringLiteral("使用“组合动作…”编辑流程、变量和模块参数。");break;
    }
    if (!step) hint = QStringLiteral("添加或选择一个步骤，编辑它的参数。");
    valueLabel_->setText(label); value_->setPlaceholderText(placeholder); parameterHint_->setText(hint);
}

void EditorWindow::updateWebsiteButton()
{
    const auto* step=currentStep();
    const bool show=step && step->type==StepType::OpenUrl;
    websiteButton_->setVisible(show);
    websiteButton_->setEnabled(show && (website_ || WebsiteIcon::accepts(step->value)));
    websiteButton_->setText(website_?QStringLiteral("取消获取"):QStringLiteral("获取网站图标"));
}

void EditorWindow::cancelWebsiteIcon()
{
    if(!website_)return;
    website_->cancel();website_->deleteLater();website_=nullptr;
    updateWebsiteButton();
    statusBar()->clearMessage();
}

void EditorWindow::fetchWebsiteIcon()
{
    if(website_){cancelWebsiteIcon();return;}
    const auto* step=currentStep();
    if(!step || step->type!=StepType::OpenUrl || !WebsiteIcon::accepts(step->value) ||
       !actions_->isEnabled() || !value_->isEnabled() || !isVisible())return;
    const auto initial=*currentAction();
    const auto row=steps_->currentRow();
    auto* job=new WebsiteIcon(this);
    website_=job;updateWebsiteButton();
    connect(job,&WebsiteIcon::finished,this,[this,initial,row,job](const QString& image,const QString& title,const QString& error){
        if(website_!=job)return;
        cancelWebsiteIcon();
        if(!isVisible() || !actions_->isEnabled() || !value_->isEnabled() ||
           !currentAction() || *currentAction()!=initial || steps_->currentRow()!=row)return;
        if(image.isEmpty()){setStatus(error);return;}
        const bool fill=initial.steps.size()==1 && !title.isEmpty() &&
            (initial.title.trimmed().isEmpty() || initial.title==QStringLiteral("新动作") ||
             initial.title==stepTypeLabel(StepType::OpenUrl) || initial.title==initial.steps[row].value);
        auto candidate=document_;
        auto itemIt=std::find_if(candidate.actions.begin(),candidate.actions.end(),[&](const Action& a){return a.id==initial.id;});
        if(itemIt==candidate.actions.end())return;
        auto& changed=*itemIt;
        if(fill)changed.title=title;
        QString issue;
        if(!fitsActionIcon(candidate,initial.id,image,issue)){setStatus(issue);return;}
        changed.iconFile=image;
        if(candidate!=document_){
            document_=std::move(candidate);
            loading_=true;
            const auto* action=currentAction();
            title_->setText(action->title);
            icon_->setIcon(action->icon,action->iconFile);
            auto* item=actions_->currentItem();
            item->setText(QStringLiteral("%1\n%2").arg(action->title,action->description));
            item->setIcon(actionIcon(action->iconFile,action->icon,document_.panel.iconColor));
            loading_=false;
            commit();
        }
        setStatus(fill?QStringLiteral("已获取网站图标和标题。"):QStringLiteral("已获取网站图标。"));
    });
    setStatus(QStringLiteral("正在获取网站图标…"));
    job->fetch(initial.steps[row].value);
}

void EditorWindow::hideEvent(QHideEvent* event)
{
    cancelWebsiteIcon();
    QMainWindow::hideEvent(event);
}

void EditorWindow::chooseInstalledApplication()
{
    const auto* step = currentStep();
    if (!step || !value_->isEnabled() || !actions_->isEnabled() ||
        (step->type != StepType::OpenProgram && step->type != StepType::OpenFile)) return;
    auto* picker = new PanelToolsWindow(PanelToolsWindow::Source::Picker, this);
    picker->setAttribute(Qt::WA_DeleteOnClose);
    connect(picker, &QDialog::accepted, this, [this, picker, initial = *currentAction(), row = steps_->currentRow()] {
        if (const auto choice = picker->selectedApplication())
            applyApplication(initial, row, choice->key, choice->type);
    });
    picker->open();
}

void EditorWindow::applyApplication(const Action& initial, int row, const QString& path, StepType type, bool fromBrowser)
{
    // The asynchronous picker may outlive a refresh, a running action or a change of selection.
    const auto* action = currentAction();
    if (!isVisible() || !actions_->isEnabled() || !value_->isEnabled() || !action ||
        !(*action == initial) || steps_->currentRow() != row || !currentStep()) {
        setStatus(QStringLiteral("动作或步骤已变化，请重新选择。"));
        return;
    }
    const QFileInfo file(path);
    const bool folder=type==StepType::OpenFolder;
    if((folder?!file.isDir():!file.isFile()) || !file.isReadable()){
        setStatus(QStringLiteral("文件或文件夹不可用。"));return;
    }
    auto next = document_;
    auto updated = std::find_if(next.actions.begin(), next.actions.end(), [&initial](const Action& item) {
        return item.id == initial.id;
    });
    if (updated == next.actions.end()) return;
    auto& step = updated->steps[row];
    if(step.type==StepType::OpenProgram && type==StepType::OpenFile &&
       (!step.arguments.isEmpty() || !step.workingDirectory.isEmpty() ||
        step.parameters.value("runAsAdmin")=="true" || step.parameters.contains("windowStyle")))
        type=StepType::OpenProgram;
    step.type = type;
    step.value = file.absoluteFilePath();
    QString iconWarning;
    if (updated->steps.size() == 1) {
        const auto label = (type==StepType::OpenFolder?file.fileName():file.completeBaseName()).left(title_->maxLength());
        updated->title = label.isEmpty() ? file.fileName().left(title_->maxLength()) : label;
        if(updated->title.isEmpty())updated->title=initial.title;
        if(type==StepType::OpenProgram){
            const auto selectedIcon=programActionIcon(step.value,iconWarning);
            if(!selectedIcon.isEmpty())updated->iconFile=selectedIcon;
        }else if (fromBrowser) {
            const auto packed=fileActionIcon(step.value,folder,iconWarning);
            if(!packed.isEmpty())updated->iconFile=packed;
        } else updated->iconFile = step.value;
    }
    if (*updated == initial) return;
    Document checked;
    QString error;
    const auto json = serialize(next);
    if (!deserialize(json, checked, error)) { setStatus(error); return; }
    if (QJsonDocument(json).toJson(QJsonDocument::Indented).size() > 8 * 1024 * 1024) {
        setStatus(QStringLiteral("配置超过 8 MB，未更新启动项。"));
        return;
    }
    document_ = std::move(next);
    loading_ = true;
    const auto* selected = currentAction();
    title_->setText(selected->title);
    icon_->setIcon(selected->icon, selected->iconFile);
    auto* item = actions_->currentItem();
    item->setText(QStringLiteral("%1\n%2").arg(selected->title, selected->description));
    item->setIcon(actionIcon(selected->iconFile,selected->icon,document_.panel.iconColor));
    loading_ = false;
    refreshSteps(row);
    commit();
    if(!iconWarning.isEmpty())setStatus(iconWarning);
}

void EditorWindow::browsePath()
{
    if (!currentStep() || !value_->isEnabled() || !actions_->isEnabled()) return;
    const auto initial = *currentAction();
    const auto row = steps_->currentRow();
    const auto& step = initial.steps[row];
    const bool program = step.type == StepType::OpenProgram;
    if (!program && step.type != StepType::OpenFolder && step.type != StepType::OpenFile) return;
    const auto path = step.type == StepType::OpenFolder
        ? QFileDialog::getExistingDirectory(this, QStringLiteral("选择文件夹"), step.value)
        : QFileDialog::getOpenFileName(this, QStringLiteral("选择文件"), step.value,
            program ? QStringLiteral("程序与快捷方式 (*.exe *.com *.lnk *.appref-ms *.url);;全部文件 (*)")
                    : QStringLiteral("全部文件 (*)"), nullptr, QFileDialog::DontResolveSymlinks);
    if (path.isEmpty()) return;
    if (program) {
        applyApplication(initial,row,path,StepType::OpenProgram);
        return;
    }
    applyApplication(initial,row,path,step.type,true);
}

void EditorWindow::commit()
{
    cancelWebsiteIcon();
    updateWebsiteButton();
    emit documentEdited(document_);
}

void EditorWindow::addAction()
{
    if (document_.actions.size() >= 1000) { setStatus(QStringLiteral("最多支持 1000 个动作。")); return; }
    auto action=newWorkflowAction(document_);
    action.description=QStringLiteral("为这个动作写一句说明");
    document_.actions.append(action); placeInGlobal(document_, action.id); refreshActions(action.id); commit(); title_->setFocus(); title_->selectAll();
}

void EditorWindow::deleteAction()
{
    const auto* action = currentAction(); if (!action) return;
    const auto id = action->id;
    if (QMessageBox::question(this, QStringLiteral("删除动作"), QStringLiteral("删除“%1”及其所有步骤？").arg(action->title), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
    for (qsizetype i = 0; i < document_.actions.size(); ++i) if (document_.actions[i].id == id) { document_.actions.removeAt(i); break; }
    removePlacements(document_, id);
    refreshActions(); commit();
}

void EditorWindow::moveAction(int delta)
{
    const int row = actions_->currentRow(); const int next = row + delta;
    if (row < 0 || next < 0 || next >= document_.actions.size()) return;
    const auto id = document_.actions[row].id;
    document_.actions.move(row, next); refreshActions(id); commit();
}

void EditorWindow::addStep()
{
    auto* action = currentAction(); if (!action || action->steps.size() >= 100) return;
    action->steps.append({StepType::CopyText, QStringLiteral("要复制的文本"), {}, {}});
    refreshSteps(static_cast<int>(action->steps.size() - 1)); commit();
}

void EditorWindow::deleteStep()
{
    auto* action = currentAction(); const int row = steps_->currentRow();
    if (!action || row < 0) return;
    action->steps.removeAt(row); refreshSteps(row); commit();
}

void EditorWindow::moveStep(int delta)
{
    auto* action = currentAction(); const int row = steps_->currentRow(); const int next = row + delta;
    if (!action || row < 0 || next < 0 || next >= action->steps.size()) return;
    action->steps.move(row, next); refreshSteps(next); commit();
}

void EditorWindow::closeEvent(QCloseEvent* event) { event->ignore(); hide(); }

} // namespace ap
