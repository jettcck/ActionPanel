#include "phoneconnection.h"
#include "visionmodules.h"

#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPixmap>
#include <QPushButton>
#include <QKeyEvent>
#include <QVBoxLayout>

namespace ap {
PhoneConnectionDialog::PhoneConnectionDialog(QWidget* parent) : QDialog(parent)
{
    setObjectName("phoneConnectionDialog");
    setWindowFlag(Qt::WindowContextHelpButtonHint,false);
    setStyleSheet(QStringLiteral(
        "QDialog#phoneConnectionDialog {background:white;}"
        "QDialog#phoneConnectionDialog QLabel {color:#192737;background:transparent;}"
        "QDialog#phoneConnectionDialog QGroupBox {border:1px solid #c7d8e7;border-radius:5px;"
        "margin-top:12px;padding:12px 4px 4px;}"
        "QDialog#phoneConnectionDialog QGroupBox::title {subcontrol-origin:margin;left:12px;"
        "padding:0 6px;color:#61758c;background:white;}"
        "QDialog#phoneConnectionDialog QPushButton {border:1px solid #367bce;border-radius:2px;"
        "background:white;color:#174d8f;padding:5px 12px;min-height:20px;}"
        "QDialog#phoneConnectionDialog QPushButton:hover {background:#edf6ff;}"
        "QDialog#phoneConnectionDialog QPushButton:disabled {color:#8597aa;border-color:#c8d2de;}"
        "QDialog#phoneConnectionDialog QListWidget {background:white;color:#172a42;border:1px solid #b7c9da;}"
        "QDialog#phoneConnectionDialog QListWidget::item {border:0;border-bottom:1px solid #e5edf4;border-radius:0;margin:0;padding:5px 8px;}"
        "QDialog#phoneConnectionDialog QListWidget::item:selected {background:#d2ecfb;color:#102e50;}"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16,16,16,16);
    // Each page has a different minimum. Do not let the hidden page constrain the native window.
    layout->setSizeConstraint(QLayout::SetNoConstraint);
    pickerPage_ = new QWidget;
    layout->addWidget(pickerPage_);
    auto* picker = new QVBoxLayout(pickerPage_);
    picker->setContentsMargins(0,0,0,0);
    picker->setSpacing(14);
    addressHint_ = new QLabel;
    addressHint_->setWordWrap(true);
    addressHint_->setObjectName("phoneAddressHint");
    picker->addWidget(addressHint_);
    addresses_ = new QListWidget;
    addresses_->setObjectName("phoneAddresses");
    addresses_->setMinimumHeight(148);
    addresses_->installEventFilter(this);
    addresses_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    picker->addWidget(addresses_);
    auto* actions = new QHBoxLayout;
    auto* refresh = new QPushButton(QStringLiteral("刷新"));
    refresh->setObjectName("phoneRefresh");
    actions->addWidget(refresh);
    actions->addStretch();
    confirm_ = new QPushButton(QStringLiteral("确定(&S)"));
    confirm_->setObjectName("phoneConfirm");
    actions->addWidget(confirm_);
    auto* cancel = new QPushButton(QStringLiteral("取消"));
    actions->addWidget(cancel);
    picker->addLayout(actions);
    connect(cancel,&QPushButton::clicked,this,&QDialog::reject);
    connect(refresh,&QPushButton::clicked,this,&PhoneConnectionDialog::refreshRequested);
    connect(confirm_,&QPushButton::clicked,this,[this]{ chooseRow(addresses_->currentRow()); });
    connect(addresses_,&QListWidget::itemClicked,this,[this](QListWidgetItem* item){ chooseRow(addresses_->row(item)); });

    detailsPage_ = new QWidget;
    layout->addWidget(detailsPage_);
    detailsPage_->hide();
    auto* column = new QVBoxLayout(detailsPage_);
    column->setContentsMargins(0,0,0,0);
    auto* info = new QGroupBox(QStringLiteral("手机连接信息"));
    column->addWidget(info);
    auto* body = new QVBoxLayout(info);
    body->setSpacing(8);
    auto* host = new QHBoxLayout;
    ip_ = new QLabel;
    ip_->setObjectName("phoneIp");
    host->addWidget(ip_);
    auto* change = new QPushButton(QStringLiteral("更改…"));
    change->setObjectName("phoneChange");
    host->addWidget(change);
    host->addStretch();
    body->addLayout(host);
    connect(change,&QPushButton::clicked,this,&PhoneConnectionDialog::refreshRequested);
    port_ = new QLabel;
    token_ = new QLabel;
    token_->setObjectName("phoneTokenState");
    body->addWidget(port_);
    body->addWidget(token_);
    code_ = new QLabel;
    code_->setObjectName("phoneQr");
    code_->setAlignment(Qt::AlignCenter);
    code_->setMinimumSize(248,248);
    code_->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
    code_->setWordWrap(true);
    body->addWidget(code_,1);
    body->addSpacing(6);
    hint_ = new QLabel;
    hint_->setWordWrap(true);
    hint_->setObjectName("phoneQrHint");
    body->addWidget(hint_);
    auto* tools = new QHBoxLayout;
    copy_ = new QPushButton(QStringLiteral("复制连接地址"));
    copy_->setObjectName("phoneCopy");
    auto* close = new QPushButton(QStringLiteral("关闭"));
    tools->addWidget(copy_);
    tools->addStretch();
    tools->addWidget(close);
    column->addLayout(tools);
    connect(copy_,&QPushButton::clicked,this,&PhoneConnectionDialog::copyRequested);
    connect(close,&QPushButton::clicked,this,&QDialog::accept);
    for (auto* button : findChildren<QPushButton*>()) button->setAutoDefault(false);
    confirm_->setDefault(false);
    connect(this,&QDialog::finished,this,[this] {
        code_->clear();
        displayedAddress_.clear();
    });
}

bool PhoneConnectionDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (watched==addresses_ && event->type()==QEvent::KeyPress && !pickerPage_->isHidden()) {
        const auto* key=static_cast<QKeyEvent*>(event);
        if (!(key->modifiers() & (Qt::ControlModifier|Qt::AltModifier|Qt::MetaModifier|Qt::ShiftModifier))) {
            if (key->key()>=Qt::Key_1 && key->key()<=Qt::Key_9) {
                chooseRow(key->key()-Qt::Key_1);
                return true;
            }
            if (key->key()==Qt::Key_Return || key->key()==Qt::Key_Enter) {
                chooseRow(addresses_->currentRow());
                return true;
            }
        }
    }
    return QDialog::eventFilter(watched,event);
}

void PhoneConnectionDialog::chooseRow(int row)
{
    if (pickerPage_->isHidden() || row<0 || row>=addresses_->count()) return;
    emit addressChosen(addresses_->item(row)->data(Qt::UserRole).toString());
}

void PhoneConnectionDialog::fitPage(const QSize& minimum, const QSize& preferred)
{
    // Only the visible page should contribute a height-for-width constraint on Windows.
    layout()->invalidate();
    layout()->activate();
    setMinimumSize(minimum);
    resize(preferred.expandedTo(minimum));
}

void PhoneConnectionDialog::setAddresses(const QStringList& addresses, const QString& current, bool choose)
{
    displayedAddress_.clear();
    code_->clear();
    addresses_->clear();
    for (const auto& address : addresses) {
        auto* item = new QListWidgetItem(QStringLiteral("%1    %2").arg(addresses_->count()+1).arg(address),addresses_);
        item->setData(Qt::UserRole,address);
    }
    detailsPage_->hide();
    pickerPage_->show();
    if (!choose && addresses.size()==1) return chooseRow(0);
    setWindowTitle(QStringLiteral("选择手机连接地址"));
    addressHint_->setText(addresses.isEmpty()
        ? QStringLiteral("未找到可用的局域网 IPv4 地址。请连接网络后刷新。")
        : QStringLiteral("请选择与手机在同一网络的 IP。\n单击或按数字键，也可以用方向键选择后按回车。"));
    confirm_->setEnabled(!addresses.isEmpty());
    if (!addresses.isEmpty()) addresses_->setCurrentRow(qMax(0,int(addresses.indexOf(current))));
    fitPage(QSize(400,300),QSize(534,304));
    addresses_->setFocus(Qt::OtherFocusReason);
}

void PhoneConnectionDialog::showConnection(const QString& address, quint16 port, const QString& link, bool hasToken)
{
    displayedAddress_=address;
    pickerPage_->hide();
    detailsPage_->show();
    setWindowTitle(QStringLiteral("手机连接参数"));
    ip_->setText(QStringLiteral("IP  %1").arg(address));
    port_->setText(QStringLiteral("端口  %1").arg(port));
    token_->setText(hasToken ? QStringLiteral("访问令牌  ••••••••") : QStringLiteral("访问令牌  未设置"));
    const auto image=connectionQrImage(link.toUtf8(),248);
    if (image.isNull()) {
        code_->setText(QStringLiteral("连接地址过长，无法生成二维码。请复制完整地址。"));
    } else {
        code_->setPixmap(QPixmap::fromImage(image));
    }
    hint_->setText(hasToken
        ? QStringLiteral("手机与电脑连接同一局域网后，扫码在浏览器打开。二维码含访问令牌，请勿分享。")
        : QStringLiteral("手机与电脑连接同一局域网后，扫码在浏览器打开。当前未设置访问令牌。"));
    hint_->setMinimumHeight(hint_->fontMetrics().lineSpacing()*3+8);
    const int height=qMax(585,detailsPage_->minimumSizeHint().height()+46);
    fitPage(QSize(400,height),QSize(415,height));
    copy_->setFocus(Qt::OtherFocusReason);
}
} // namespace ap
