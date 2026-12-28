#include "keyboardstatus.h"
#include "platform.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <utility>

namespace ap {
KeyboardStatusDialog::KeyboardStatusDialog(QWidget* parent, ReadKeys read, ReleaseKeys release)
    : QDialog(parent), read_(std::move(read)), release_(std::move(release))
{
    setWindowTitle(QStringLiteral("键盘状态"));
    setObjectName("keyboardStatusDialog");
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20,18,20,16);
    layout->setSpacing(12);
    summary_ = new QLabel;
    summary_->setObjectName("keyboardSummary");
    summary_->setStyleSheet("font-size:16px;font-weight:600;");
    layout->addWidget(summary_);
    keys_ = new QPlainTextEdit;
    keys_->setObjectName("keyboardPressedKeys");
    keys_->setAccessibleName(QStringLiteral("检测到的按键"));
    keys_->setReadOnly(true);
    keys_->setTabChangesFocus(true);
    keys_->setFixedHeight(86);
    keys_->setPlaceholderText(QStringLiteral("未检测到按下的按键"));
    layout->addWidget(keys_);
    auto* hint = new QLabel(QStringLiteral("请先松开键盘，再点击“重新检测”。如果仍有按键显示，重置会尝试抬起这些键并清除本程序的热键等待状态。"));
    hint->setObjectName("keyboardInstructions");
    hint->setWordWrap(true);
    layout->addWidget(hint);
    result_ = new QLabel;
    result_->setObjectName("keyboardResult");
    result_->setWordWrap(true);
    layout->addWidget(result_);
    auto* buttons = new QHBoxLayout;
    auto* scan = new QPushButton(QStringLiteral("重新检测"));
    scan->setObjectName("keyboardRefresh");
    scan->setDefault(true);
    buttons->addWidget(scan);
    auto* reset = new QPushButton(QStringLiteral("重置键盘状态"));
    reset->setObjectName("keyboardReset");
    reset->setAutoDefault(false);
    buttons->addWidget(reset);
    buttons->addStretch();
    auto* close = new QPushButton(QStringLiteral("关闭"));
    close->setObjectName("keyboardClose");
    buttons->addWidget(close);
    layout->addLayout(buttons);
    connect(scan,&QPushButton::clicked,this,&KeyboardStatusDialog::refresh);
    connect(close,&QPushButton::clicked,this,&QDialog::reject);
    connect(reset,&QPushButton::clicked,this,[this] {
        const auto current = read_();
        QVector<quint16> remaining;
        for (const auto key : std::as_const(detected_))
            if (current.contains(key)) remaining.append(key);
        emit resetRequested();
        const bool ok = remaining.isEmpty() || release_(remaining);
        refresh();
        if (!ok) result_->setText(QStringLiteral("热键等待已清除，Windows 未接受全部抬键请求。"));
        else if (!detected_.isEmpty()) result_->setText(QStringLiteral("仍检测到按键，请检查键盘并重新检测。"));
        else result_->setText(QStringLiteral("已重置，当前没有按下的键。"));
    });
    ensurePolished();
    const int width = qMax(520,layout->minimumSize().width());
    result_->setMinimumHeight(2*result_->fontMetrics().lineSpacing()+4);
    const int height = qMax(360,layout->totalHeightForWidth(width)+12);
    setMinimumSize(width,height);
    resize(width,height);
}

void KeyboardStatusDialog::refresh()
{
    detected_ = read_();
    summary_->setText(QStringLiteral("当前按下的键  ·  %1").arg(detected_.size()));
    QStringList names;
    for (const auto key : std::as_const(detected_)) names.append(platform::keyboardKeyName(key));
    keys_->setPlainText(names.join(QStringLiteral("    ")));
    result_->clear();
}

void KeyboardStatusDialog::showEvent(QShowEvent* event)
{
    refresh();
    layout()->activate();
    QDialog::showEvent(event);
}

void KeyboardStatusDialog::hideEvent(QHideEvent* event)
{
    detected_.clear();
    keys_->clear();
    result_->clear();
    summary_->clear();
    QDialog::hideEvent(event);
}
}
