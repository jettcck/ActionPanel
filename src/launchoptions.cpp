#include "launchoptions.h"
#include "launchactivation.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QDesktopServices>
#include <QUrl>
#include <QSignalBlocker>
#include <QPainter>
#include <QStyleOptionButton>

namespace ap {
namespace {
class LaunchCheckBox final : public QCheckBox {
public:
    explicit LaunchCheckBox(const QString& label):QCheckBox(label){}
    void wrapActivationLabel()
    {
        wrap_=true;
        setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    }
protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QCheckBox::resizeEvent(event);
        if(!wrap_)return;
        const auto full=QStringLiteral("如果程序已在运行，则尝试激活已打开的窗口");
        const auto label=width()<fontMetrics().horizontalAdvance(full)+28?
            QStringLiteral("如果程序已在运行，\n则尝试激活已打开的窗口"):full;
        if(text()!=label)setText(label);
    }
    void paintEvent(QPaintEvent* event) override
    {
        QCheckBox::paintEvent(event);
        if(!isChecked())return;
        QStyleOptionButton option;
        initStyleOption(&option);
        const auto box=style()->subElementRect(QStyle::SE_CheckBoxIndicator,&option,this);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.translate(box.center());
        painter.setPen(QPen(Qt::white,1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        painter.drawPolyline(QPolygonF{{-4.5,0},{-1,3.25},{5,-3.5}});
    }
private:
    bool wrap_=false;
};
}
WindowStyleOptions::WindowStyleOptions(QFormLayout* form,QComboBox* combo)
    :QObject(form),form_(form),style_(combo?combo:new QComboBox)
{
    style_->setObjectName("launchWindowStyle");
    style_->setAccessibleName(QStringLiteral("窗口风格"));
    style_->setMaximumWidth(240);
    style_->setPlaceholderText(QStringLiteral("请选择有效的窗口风格"));
    for(const auto& entry:launchStyles())style_->addItem(entry.label,entry.key);
    form_->addRow(QStringLiteral("窗口风格"),style_);
    hint_=new QLabel(QStringLiteral("设置期望的窗口风格，是否有效依赖于具体的软件。"));
    hint_->setObjectName("launchStyleHint");
    hint_->setWordWrap(true);
    hint_->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
    form_->addRow(new QLabel,hint_);
    connect(style_,&QComboBox::currentIndexChanged,this,&WindowStyleOptions::changed);
}

void WindowStyleOptions::load(const Step& step,bool show)
{
    const QSignalBlocker block(this);
    const bool visible=show && step.type==StepType::OpenProgram;
    const auto key=visible?step.parameters.value("windowStyle"):QString();
    style_->setCurrentIndex(key.isEmpty()?0:style_->findData(key));
    form_->setRowVisible(style_,visible);
    form_->setRowVisible(hint_,visible);
}

void WindowStyleOptions::save(Step& step) const
{
    if(step.type!=StepType::OpenProgram || style_->currentIndex()<0)return;
    const auto key=style_->currentData().toString();
    if(key!="normal")step.parameters["windowStyle"]=key;
    else if(step.parameters.value("windowStyle")!="normal")step.parameters.remove("windowStyle");
}

void WindowStyleOptions::setEnabled(bool enabled){style_->setEnabled(enabled);}

QPlainTextEdit* fallbackEditor(const QString& name,const QString& text)
{
    auto* field=new QPlainTextEdit(text);
    field->setObjectName(name);
    field->setAccessibleName(QStringLiteral("备用路径"));
    field->setTabChangesFocus(true);
    field->setWordWrapMode(QTextOption::WrapAnywhere);
    field->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    field->setFixedHeight(qMax(72,field->fontMetrics().lineSpacing()*3+20));
    field->setToolTip(QStringLiteral("主路径不存在时按行依次查找。每行一个路径，可使用变量。"));
    return field;
}

LaunchOptions::LaunchOptions(QWidget* parent) : QWidget(parent)
{
    auto* form = new QFormLayout(this);
    form->setContentsMargins(0, 0, 0, 0);
    form->setHorizontalSpacing(8);
    administrator_ = new LaunchCheckBox(QStringLiteral("用管理员身份运行"));
    administrator_->setObjectName("runAsAdministrator");
    administrator_->setToolTip(QStringLiteral("使用 Windows 用户账户控制请求提升权限。取消 UAC 提示时，此动作会报告启动失败。"));
    form->addRow(administrator_);
    activate_ = new LaunchCheckBox(QStringLiteral("如果程序已在运行，则尝试激活已打开的窗口"));
    activate_->setObjectName("activateExisting");
    activate_->setToolTip(QStringLiteral("匹配程序或快捷方式的目标路径。激活失败时不再打开新实例。"));
    form->addRow(activate_);
    shortcut_ = new QLineEdit;
    shortcut_->setObjectName("activationShortcut");
    shortcut_->setAccessibleName(QStringLiteral("激活窗口快捷键"));
    shortcut_->setPlaceholderText(QStringLiteral("可选，例如 ^%z 或 Ctrl+Alt+Z"));
    shortcut_->setToolTip(QStringLiteral("填写应用已注册的全局快捷键。^ 表示 Ctrl，% 表示 Alt，+ 表示 Shift。留空则直接激活窗口。"));
    form->addRow(QStringLiteral("激活窗口快捷键"), shortcut_);
    error_ = new QLabel;
    error_->setObjectName("activationShortcutError");
    error_->setTextFormat(Qt::PlainText);
    error_->setWordWrap(true);
    form->addRow(error_);
    const auto update = [this] { refresh(); emit changed(); };
    connect(administrator_, &QCheckBox::toggled, this, [this] { emit changed(); });
    connect(activate_, &QCheckBox::toggled, this, update);
    connect(shortcut_, &QLineEdit::textChanged, this, update);
    refresh();
}

void LaunchOptions::placeShortcut(QFormLayout* form)
{
    if(externalForm_)return;
    static_cast<LaunchCheckBox*>(activate_)->wrapActivationLabel();
    auto* previous=static_cast<QFormLayout*>(layout());
    // Keep the shortcut field aligned with the path and working directory in the two-column dialog.
    const auto row=previous->takeRow(shortcut_);
    if(row.labelItem)delete row.labelItem->widget();
    delete row.labelItem;
    delete row.fieldItem;
    previous->removeWidget(error_);
    externalForm_=form;
    form->addRow(QStringLiteral("激活窗口快捷键"),shortcut_);
    shortcutHint_=new QLabel(QStringLiteral("可选。使用模拟按键语法。 <a href=\"https://getquicker.net/KC/Help/Doc/sendkeys\">参考文档</a>"));
    shortcutHint_->setObjectName("draftShortcutHint");
    shortcutHint_->setTextInteractionFlags(Qt::TextBrowserInteraction);
    shortcutHint_->setWordWrap(true);
    shortcutHint_->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
    connect(shortcutHint_,&QLabel::linkActivated,this,[](const QString& url){QDesktopServices::openUrl(QUrl(url));});
    form->addRow(new QLabel,shortcutHint_);
    form->addRow(new QLabel,error_);
    showShortcut(false);
}

void LaunchOptions::showShortcut(bool visible)
{
    externalVisible_=visible;
    refresh();
}

void LaunchOptions::load(const Step& step)
{
    const QSignalBlocker block(this);
    administrator_->setVisible(step.type == StepType::OpenProgram);
    administrator_->setChecked(step.parameters.value("runAsAdmin") == "true");
    activate_->setChecked(step.parameters.value("activateExisting") == "true");
    shortcut_->setText(step.parameters.value("activationShortcut"));
    refresh();
}

void LaunchOptions::save(Step& step) const
{
    if (step.type == StepType::OpenProgram && administrator_->isChecked())
        step.parameters.insert("runAsAdmin", "true");
    else
        step.parameters.remove("runAsAdmin");
    if (activate_->isChecked()) step.parameters.insert("activateExisting", "true");
    else step.parameters.remove("activateExisting");
    if (shortcut_->text().isEmpty()) step.parameters.remove("activationShortcut");
    else step.parameters.insert("activationShortcut", shortcut_->text());
}

void LaunchOptions::refresh()
{
    const auto active = activate_->isChecked();
    shortcut_->setEnabled(active);
    QString error;
    HotkeySpec spec;
    if (active && !shortcut_->text().trimmed().isEmpty())
        parseActivationShortcut(shortcut_->text(), spec, error);
    error_->setText(error);
    if(externalForm_){
        externalForm_->setRowVisible(shortcut_,externalVisible_ && active);
        externalForm_->setRowVisible(shortcutHint_,externalVisible_ && active);
        externalForm_->setRowVisible(error_,externalVisible_ && !error.isEmpty());
    }else error_->setVisible(!error.isEmpty());
}
}
