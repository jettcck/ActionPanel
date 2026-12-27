#include "launchoptions.h"
#include "launchactivation.h"
#include <QCheckBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSignalBlocker>

namespace ap {
LaunchOptions::LaunchOptions(QWidget* parent) : QWidget(parent)
{
    auto* form = new QFormLayout(this);
    form->setContentsMargins(0, 0, 0, 0);
    form->setHorizontalSpacing(8);
    activate_ = new QCheckBox(QStringLiteral("如果程序已在运行，则尝试激活已打开的窗口"));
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
    connect(activate_, &QCheckBox::toggled, this, update);
    connect(shortcut_, &QLineEdit::textChanged, this, update);
    refresh();
}

void LaunchOptions::load(const Step& step)
{
    const QSignalBlocker block(this);
    activate_->setChecked(step.parameters.value("activateExisting") == "true");
    shortcut_->setText(step.parameters.value("activationShortcut"));
    refresh();
}

void LaunchOptions::save(Step& step) const
{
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
    error_->setVisible(!error.isEmpty());
}
}
