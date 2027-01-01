#include "sharedprogrampane.h"
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QHideEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QShortcut>
#include <QStyle>
#include <QTableWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <utility>

namespace ap {
namespace {
QString byline(const SharedProgram& item)
{
    QStringList parts;
    if(!item.author.isEmpty())parts.append(item.author);
    if(!item.updated.isEmpty())parts.append(item.updated);
    return parts.join(QStringLiteral("  ·  "));
}
QLabel* textLabel(const QString& text)
{
    auto* label=new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}
}

SharedProgramPane::SharedProgramPane(QListWidget* list,const QIcon& icon,const QIcon& helpIcon,
                                     QNetworkAccessManager* network,QWidget* parent)
    : QWidget(parent),network_(network),list_(list),icon_(icon)
{
    setObjectName("workflowSharedPane");
    setStyleSheet(QStringLiteral(
        "QWidget#workflowSharedPane{background:white;}"
        "QLabel#sharedHeading{color:#929292;font-weight:600;font-size:15px;}"
        "QLineEdit#workflowSharedSearch{border:1px solid #aaaeb5;background:white;border-radius:0;padding:3px 6px;}"
        "QLineEdit#workflowSharedSearch:focus{border:1px solid #4389de;}"
        "QPushButton#workflowSharedSubmit{color:#17447d;background:white;border:1px solid #669bff;border-radius:0;padding:3px;}"
        "QPushButton#workflowSharedSubmit:hover{background:#eef5ff;}"
        "QListWidget#workflowSharedList{background:white;border:1px solid #aaaeb5;outline:none;}"
        "QListWidget#workflowSharedList::item{padding:0 0 0 4px;margin:0;background:white;color:#111;border-radius:0;border:1px solid transparent;}"
        "QListWidget#workflowSharedList::item:hover{background:#f5f6f8;border-color:#d8d8d8;}"
        "QListWidget#workflowSharedList::item:selected{background:#e9f3ff;color:#172537;border-color:#c7def6;}"
        "QPushButton#sharedPrevious,QPushButton#sharedNext{padding:3px;min-width:24px;}"
        "QLabel#workflowSharedStatus{color:#66778c;font-size:12px;}"
        "QLabel#workflowSharedStatus[failed=true]{color:#ad3c2e;}"));
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(3,6,4,4);
    layout->setSpacing(6);
    auto* heading=new QHBoxLayout;
    auto* title=new QLabel(QStringLiteral("网络共享子程序"));
    title->setObjectName("sharedHeading");
    heading->addWidget(title);
    auto* help=new QToolButton;
    help->setObjectName("workflowSharedHelp");
    help->setIcon(helpIcon);
    help->setIconSize(QSize(18,18));
    help->setAutoRaise(true);
    help->setToolTip(QStringLiteral("在浏览器中打开 Quicker 共享子程序库"));
    help->setAccessibleName(help->toolTip());
    heading->addWidget(help);
    heading->addStretch();
    layout->addLayout(heading);
    auto* bar=new QHBoxLayout;
    bar->setSpacing(0);
    query_=new QLineEdit;
    query_->setObjectName("workflowSharedSearch");
    query_->setPlaceholderText(QStringLiteral("关键词或子程序网址"));
    query_->setAccessibleName(QStringLiteral("搜索网络共享子程序"));
    query_->setClearButtonEnabled(true);
    query_->setFixedHeight(32);
    bar->addWidget(query_,1);
    submit_=new QPushButton(QStringLiteral("查询(&Q)"));
    submit_->setObjectName("workflowSharedSubmit");
    submit_->setFixedSize(74,32);
    bar->addWidget(submit_);
    layout->addLayout(bar);
    list_->setObjectName("workflowSharedList");
    list_->setAccessibleName(QStringLiteral("网络共享子程序查询结果"));
    list_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    list_->setSelectionMode(QAbstractItemView::SingleSelection);
    list_->setContextMenuPolicy(Qt::CustomContextMenu);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setTextElideMode(Qt::ElideRight);
    list_->setMouseTracking(true);
    list_->setIconSize(QSize(19,19));
    layout->addWidget(list_,1);
    auto* footer=new QHBoxLayout;
    previous_=new QPushButton(QStringLiteral("‹"));
    previous_->setObjectName("sharedPrevious");
    previous_->setToolTip(QStringLiteral("上一页"));
    previous_->setAccessibleName(previous_->toolTip());
    next_=new QPushButton(QStringLiteral("›"));
    next_->setObjectName("sharedNext");
    next_->setToolTip(QStringLiteral("下一页"));
    next_->setAccessibleName(next_->toolTip());
    status_=textLabel({});
    status_->setObjectName("workflowSharedStatus");
    footer->addWidget(previous_);
    footer->addWidget(status_,1);
    footer->addWidget(next_);
    layout->addLayout(footer);
    setMessage(QStringLiteral("点击查询后访问 getquicker.net"));
    updateControls();
    connect(help,&QToolButton::clicked,this,[]{QDesktopServices::openUrl(shared::searchUrl({}));});
    connect(query_,&QLineEdit::returnPressed,this,[this]{if(!active_)search(1);});
    connect(submit_,&QPushButton::clicked,this,[this]{if(active_)cancel();else search(1);});
    connect(previous_,&QPushButton::clicked,this,[this]{search(page_-1);});
    connect(next_,&QPushButton::clicked,this,[this]{search(page_+1);});
    connect(query_,&QLineEdit::textChanged,this,[this]{
        cancel();
        keyword_.clear();
        results_={};
        page_=0;
        list_->clear();
        updateControls();
        setMessage(QStringLiteral("按回车查询共享库"));
    });
    connect(list_,&QListWidget::itemDoubleClicked,this,[this]{openCurrent();});
    connect(list_,&QListWidget::customContextMenuRequested,this,&SharedProgramPane::showMenu);
    for(const auto key:{Qt::Key_Enter,Qt::Key_Return}){
        auto* shortcut=new QShortcut(QKeySequence(key),list_);
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        connect(shortcut,&QShortcut::activated,this,&SharedProgramPane::openCurrent);
    }
    auto* copy=new QShortcut(QKeySequence::Copy,list_);
    copy->setContext(Qt::WidgetWithChildrenShortcut);
    connect(copy,&QShortcut::activated,this,[this]{
        if(const auto* item=list_->currentItem())
            QApplication::clipboard()->setText(shared::programUrl(item->data(Qt::UserRole).toString()).toString());
    });
}

void SharedProgramPane::focusSearchFromClipboard()
{
    const auto text=QApplication::clipboard()->text().trimmed();
    if(text.size()<=shared::maxQueryLength){
        const auto id=shared::programId(QUrl(text,QUrl::StrictMode));
        if(!id.isEmpty())query_->setText(shared::programUrl(id).toString());
    }
    query_->setFocus(Qt::ShortcutFocusReason);
    query_->selectAll();
}

void SharedProgramPane::hideEvent(QHideEvent* event)
{
    cancel();
    QWidget::hideEvent(event);
}

void SharedProgramPane::setMessage(const QString& text,bool error)
{
    status_->setText(text);
    if(status_->property("failed").toBool()!=error){
        status_->setProperty("failed",error);
        status_->style()->unpolish(status_);
        status_->style()->polish(status_);
    }
}

void SharedProgramPane::updateControls()
{
    const bool paging=page_>1 || results_.hasNext;
    previous_->setVisible(paging);
    next_->setVisible(paging);
    previous_->setEnabled(!active_ && page_>1);
    next_->setEnabled(!active_ && results_.hasNext);
    submit_->setText(active_?QStringLiteral("取消"):QStringLiteral("查询(&Q)"));
    list_->setEnabled(!active_);
}

void SharedProgramPane::cancel()
{
    if(!active_)return;
    auto* reply=active_.data();
    active_=nullptr;
    reply->abort();
    reply->deleteLater();
    setMessage(QStringLiteral("已取消查询"));
    updateControls();
}

void SharedProgramPane::search(int page)
{
    if(active_)return;
    const auto phrase=query_->text().trimmed();
    if(phrase.size()>shared::maxQueryLength){
        setMessage(QStringLiteral("关键词或链接不能超过 %1 个字符。").arg(shared::maxQueryLength),true);
        return;
    }
    static const QRegularExpression scheme(QStringLiteral("^[a-zA-Z][a-zA-Z0-9+.-]*://"));
    if(scheme.match(phrase).hasMatch() || phrase.startsWith("//")){
        const auto id=shared::programId(QUrl(phrase,QUrl::StrictMode));
        if(id.isEmpty()){
            setMessage(QStringLiteral("请输入 getquicker.net 的 HTTPS 子程序网址。"),true);
            return;
        }
        request(shared::programUrl(id),1,id,false);
        return;
    }
    if(page==1)keyword_=phrase;
    request(shared::searchUrl(keyword_,page),page,{},false);
}

void SharedProgramPane::request(const QUrl& url,int page,const QString& id,bool showDetails)
{
    if(active_ || url.isEmpty())return;
    if(!network_)network_=new QNetworkAccessManager(this);
    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::SameOriginRedirectPolicy);
    req.setAttribute(QNetworkRequest::CookieLoadControlAttribute,QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::CookieSaveControlAttribute,QNetworkRequest::Manual);
    req.setMaximumRedirectsAllowed(2);
    req.setTransferTimeout(12000);
    req.setRawHeader("Accept","text/html");
    auto* reply=network_->get(req);
    active_=reply;
    reply->setReadBufferSize(shared::maxPageBytes+1);
    setMessage(id.isEmpty()?QStringLiteral("正在查询共享库…"):QStringLiteral("正在读取参数…"));
    updateControls();
    connect(reply,&QNetworkReply::readyRead,this,[this,reply]{
        if(active_==reply && reply->bytesAvailable()>shared::maxPageBytes){
            reply->setProperty("oversize",true);
            reply->abort();
        }
    });
    auto* timeout=new QTimer(reply);
    timeout->setSingleShot(true);
    timeout->start(20000);
    connect(timeout,&QTimer::timeout,this,[this,reply]{
        if(active_==reply){reply->setProperty("timeout",true);reply->abort();}
    });
    connect(reply,&QNetworkReply::finished,this,[this,reply,page,id,showDetails]{
        reply->deleteLater();
        if(reply!=active_)return;
        active_=nullptr;
        updateControls();
        if(reply->property("oversize").toBool()){
            setMessage(QStringLiteral("共享库页面超过 2 MiB。"),true);
            return;
        }
        if(reply->property("timeout").toBool() || reply->error()==QNetworkReply::TimeoutError){
            setMessage(QStringLiteral("连接共享库超时，请重试。"),true);
            return;
        }
        const auto status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if(reply->error()!=QNetworkReply::NoError || status!=200){
            setMessage(status?QStringLiteral("共享库请求失败 (HTTP %1)，请稍后重试。").arg(status)
                             :QStringLiteral("无法连接共享库，请检查网络后重试。"),true);
            return;
        }
        const auto bytes=reply->read(shared::maxPageBytes+1);
        QString error;
        if(!id.isEmpty()){
            SharedProgram program;
            if(!shared::readProgram(bytes,id,program,error)){setMessage(error,true);return;}
            if(showDetails){
                for(auto& item:results_.entries)if(item.id==id)item=program;
                setMessage(QStringLiteral("已读取公开参数"));
                if(isVisible())showParameters(program);
                return;
            }
            results_={{program},false};
        }else if(!shared::readPage(bytes,page,results_,error)){setMessage(error,true);return;}
        page_=page;
        fill();
    });
}

void SharedProgramPane::fill()
{
    list_->clear();
    for(const auto& item:std::as_const(results_.entries)){
        auto* row=new QListWidgetItem(icon_,item.title,list_);
        row->setData(Qt::UserRole,item.id);
        row->setData(Qt::AccessibleDescriptionRole,item.description);
        row->setToolTip(QStringLiteral("<qt><b>%1</b><br>%2<br>%3</qt>").arg(
            item.title.toHtmlEscaped(),item.description.toHtmlEscaped(),byline(item).toHtmlEscaped()));
    }
    if(list_->count())list_->setCurrentRow(0);
    setMessage(list_->count()?QStringLiteral("第 %1 页 · %2 项").arg(page_).arg(list_->count()):QStringLiteral("未找到匹配的子程序"));
    updateControls();
}

void SharedProgramPane::openCurrent()
{
    const auto* item=list_->currentItem();
    if(active_ || !item || !item->isSelected())return;
    const auto url=shared::programUrl(item->data(Qt::UserRole).toString());
    if(!url.isEmpty() && !QDesktopServices::openUrl(url))setMessage(QStringLiteral("无法打开网页，可右键复制网址。"),true);
}

void SharedProgramPane::showMenu(const QPoint& point)
{
    auto* row=list_->itemAt(point);
    if(active_ || !row)return;
    list_->setCurrentItem(row);
    const auto id=row->data(Qt::UserRole).toString();
    QMenu menu(this);
    menu.setObjectName("sharedProgramMenu");
    menu.addAction(QStringLiteral("查看子程序参数(&P)"),this,[this,id]{details(id);});
    menu.addAction(QStringLiteral("打开子程序网页"),this,&SharedProgramPane::openCurrent);
    menu.addAction(QStringLiteral("复制子程序网址"),this,[id]{
        QApplication::clipboard()->setText(shared::programUrl(id).toString());
    });
    menu.exec(list_->viewport()->mapToGlobal(point));
}

void SharedProgramPane::details(const QString& id)
{
    for(const auto& item:std::as_const(results_.entries))if(item.id==id && item.hasDetails){
        showParameters(item);
        return;
    }
    request(shared::programUrl(id),page_,id,true);
}

void SharedProgramPane::showParameters(const SharedProgram& program)
{
    QDialog dialog(this);
    dialog.setObjectName("sharedParametersDialog");
    dialog.setWindowTitle(QStringLiteral("网络共享子程序 · 公开参数"));
    dialog.resize(620,425);
    auto* layout=new QVBoxLayout(&dialog);
    layout->setContentsMargins(18,16,18,14);
    layout->setSpacing(10);
    auto* heading=new QHBoxLayout;
    auto* icon=new QLabel;
    icon->setPixmap(icon_.pixmap(25,25));
    heading->addWidget(icon);
    auto* name=textLabel(program.title);
    name->setObjectName("sharedProgramTitle");
    name->setStyleSheet("font-size:17px;font-weight:600;");
    heading->addWidget(name,1);
    layout->addLayout(heading);
    if(!byline(program).isEmpty())layout->addWidget(textLabel(byline(program)));
    if(program.description.size()>90){
        auto* description=new QPlainTextEdit;
        description->setObjectName("sharedProgramDescription");
        description->setPlainText(program.description);
        description->setReadOnly(true);
        description->setMaximumHeight(4*description->fontMetrics().lineSpacing()+18);
        description->setStyleSheet("background:transparent;border:none;padding:0;");
        layout->addWidget(description);
    }else if(!program.description.isEmpty())layout->addWidget(textLabel(program.description));
    auto* table=new QTableWidget(int(program.parameters.size()),4,&dialog);
    table->setObjectName("sharedProgramParameters");
    table->setHorizontalHeaderLabels({QStringLiteral("方向"),QStringLiteral("名称"),QStringLiteral("类型"),QStringLiteral("说明")});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->verticalHeader()->hide();
    table->verticalHeader()->setMinimumSectionSize(28);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Interactive);
    table->setColumnWidth(1,138);
    table->horizontalHeader()->setSectionResizeMode(2,QHeaderView::ResizeToContents);
    table->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    for(int i=0;i<program.parameters.size();++i){
        const auto& param=program.parameters[i];
        const QStringList cells{param.output?QStringLiteral("输出"):QStringLiteral("输入"),param.name,param.type,param.description};
        for(int col=0;col<cells.size();++col){
            auto* item=new QTableWidgetItem(cells[col]);
            item->setToolTip(cells[col].toHtmlEscaped());
            table->setItem(i,col,item);
        }
    }
    table->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    connect(table->horizontalHeader(),&QHeaderView::sectionResized,table,&QTableView::resizeRowsToContents,Qt::QueuedConnection);
    if(program.parameters.isEmpty()){
        table->hide();
        layout->addWidget(textLabel(QStringLiteral("此子程序未列出输入或输出参数。")));
    }else layout->addWidget(table,1);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Close);
    buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("关闭"));
    auto* open=buttons->addButton(QStringLiteral("打开网页"),QDialogButtonBox::ActionRole);
    const auto url=shared::programUrl(program.id);
    connect(open,&QPushButton::clicked,&dialog,[url]{QDesktopServices::openUrl(url);});
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    layout->addWidget(buttons);
    dialog.exec();
}
}
