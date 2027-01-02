#include "actionmenu.h"
#include "model.h"
#include "platform.h"
#include "searchicon.h"
#include "vectoricon.h"
#include <QPointer>
#include <QRegularExpression>
#include <QTextBlock>
#include <memory>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QLabel>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QVBoxLayout>

namespace ap {
void parseMenuCaption(QString text, QString& icon, QString& title, QString& description)
{
    text = text.trimmed();
    const auto close = text.indexOf(']');
    if (text.startsWith('[') && close > 0) {
        icon = text.mid(1,close-1);
        text = text.mid(close+1).trimmed();
    }
    // Match the final balanced group, retaining parentheses inside a tooltip.
    if (text.endsWith(')')) {
        int depth=0;
        for (qsizetype i=text.size()-1;i>0;--i) {
            if (text.at(i)==')') ++depth;
            else if (text.at(i)=='(' && --depth==0) {
                description=text.mid(i+1,text.size()-i-2);
                text.truncate(i);
                break;
            }
        }
    }
    title = text.trimmed();
}

QVector<ActionMenuItem> parseActionMenu(const QString& raw,QString* error)
{
    if(error)error->clear();
    QVector<ActionMenuItem> menu;
    QVector<int> levels;
    int count=0,number=0;
    QChar whitespace;
    bool previousSeparator=false,previousParent=false;
    const auto fail=[&](const QString& reason){
        *error=QStringLiteral("第 %1 行，%2").arg(number).arg(reason);
        return QVector<ActionMenuItem>{};
    };
    if(error && raw.size()>65536){*error=QStringLiteral("右键菜单定义最多 65536 个字符。");return {};}
    for(const auto& line:raw.split('\n')){
        ++number;
        QString text=line.trimmed();
        if(text.isEmpty() || text.startsWith("////"))continue;
        if(count==256){
            if(error)return fail(QStringLiteral("菜单不能超过 256 项。"));
            break;
        }
        int indent=0;
        while(indent<line.size() && line.at(indent).isSpace()){
            if(error){
                if(whitespace.isNull())whitespace=line.at(indent);
                if(line.at(indent)!=whitespace || (whitespace!=' ' && whitespace!='\t'))
                    return fail(QStringLiteral("请统一使用空格或制表符缩进。"));
            }
            ++indent;
        }
        const bool parent=text.startsWith("[+]"),child=text.startsWith("[-]");
        if(parent || child){
            if(error && child && !previousParent)return fail(QStringLiteral("请先使用 [+] 定义上级菜单。"));
            indent=child?1:0;
            text=text.mid(3).trimmed();
        }
        if(error){
            if(levels.isEmpty() && indent)return fail(QStringLiteral("首个菜单项请顶格填写。"));
            if(!levels.isEmpty() && indent<levels.last() && !levels.contains(indent))
                return fail(QStringLiteral("同一级的缩进需要对齐。"));
            if(!levels.isEmpty() && indent>levels.last() && previousSeparator)
                return fail(QStringLiteral("分隔线不能包含子菜单。"));
        }
        while(!levels.isEmpty() && levels.last()>=indent)levels.removeLast();
        if(levels.size()>=8){
            if(error)return fail(QStringLiteral("菜单不能超过 8 层。"));
            continue;
        }
        ActionMenuItem entry;
        entry.separator=text=="----";
        parseMenuCaption(text.section('|',0,0),entry.icon,entry.title,entry.description);
        if(entry.title.isEmpty()){
            if(error)return fail(QStringLiteral("菜单标题不能为空。"));
            continue;
        }
        entry.data=text.contains('|')?text.section('|',1).trimmed():entry.title;
        auto* siblings=&menu;
        for(int level=0;level<levels.size();++level)siblings=&siblings->last().children;
        siblings->append(entry);
        levels.append(indent);
        previousSeparator=entry.separator;
        if(!child)previousParent=parent;
        ++count;
    }
    return menu;
}

bool appendActionMenu(QMenu& menu,const QString& raw,const Document& doc,const ActionMenuRun& run,QString& error,
                      const QString& extra)
{
    // The definitions are independent. A malformed draft or indentation
    // in one source must not consume the first item of the other.
    auto entries=parseActionMenu(raw,&error);
    if(!extra.isEmpty()){
        QString extraError;
        entries+=parseActionMenu(extra,&extraError);
        if(error.isEmpty())error=extraError;
    }
    if(entries.isEmpty())return false;
    error.clear();
    const auto append=[&](auto&& self,QMenu& target,const QVector<ActionMenuItem>& items)->bool{
        target.setToolTipsVisible(true);
        bool added=false,separator=false;
        for(const auto& item:items){
            if(item.separator){separator=added;continue;}
            const auto title=QString(item.title).replace("&","&&");
            QAction* action=nullptr;
            if(!item.children.isEmpty()){
                auto* group=new QMenu(title,&target);
                if(!self(self,*group,item.children)){delete group;continue;}
                if(separator)target.addSeparator();
                action=target.addMenu(group);
                action->setObjectName("customActionSubmenu");
            }else{
                if(separator)target.addSeparator();
                action=target.addAction(title,&target,[run,parameters=item.data]{
                    if(run)run(parameters,platform::rightShiftPressed());
                });
                action->setObjectName("customActionItem");
                action->setData(item.data);
            }
            if(!item.description.isEmpty())action->setToolTip("<qt>"+item.description.toHtmlEscaped()+"</qt>");
            auto icon=item.icon;
            if(icon.startsWith("fa:",Qt::CaseInsensitive)){
                if(icon.count(':')==1)icon+=":#008000";
                action->setIcon(searchSymbol(icon,doc));
            }
            separator=false;added=true;
        }
        return added;
    };
    return append(append,menu,entries);
}

namespace {
struct MenuIconTarget {
    int first=-1;
    int last=-1;
    VectorChoice choice;
};

MenuIconTarget menuIconTarget(QPlainTextEdit* edit,const QPoint& point)
{
    if(edit->isReadOnly() || !edit->isEnabled())return {};
    auto cursor=edit->textCursor();
    if(cursor.hasSelection()){
        if(cursor.selectedText().contains(QChar::ParagraphSeparator))return {};
    }else if(edit->viewport()->rect().contains(point)){
        cursor=edit->cursorForPosition(point);
    }
    const auto block=cursor.block();
    const auto line=block.text();
    static const QRegularExpression indent(R"(^\s*(?:\[[+-]\]\s*)?)");
    const int start=int(indent.match(line).capturedLength());
    const auto text=line.mid(start);
    if(text.startsWith("////") || text.trimmed()=="----")return {};
    MenuIconTarget result;
    result.first=result.last=block.position()+start;
    const auto close=text.indexOf(']');
    if(text.startsWith('[') && close>0 && !text.left(close).contains('|')){
        result.last+=int(close)+1;
        const auto spec=text.mid(1,close-1);
        if(spec.startsWith("fa:",Qt::CaseInsensitive)){
            result.choice={spec.section(':',1,1),spec.section(':',2,2)};
        }
    }
    return result;
}
} // namespace

void enableMenuIconInsertion(QPlainTextEdit* edit,QAbstractButton* expand)
{
    edit->setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(edit,&QWidget::customContextMenuRequested,edit,[edit,expand](const QPoint& point){
        std::unique_ptr<QMenu> menu(edit->createStandardContextMenu());
        menu->setObjectName("menuTextTools");
        const auto before=menu->actions().value(0);
        if(expand){
            auto* item=new QAction(expand->text(),menu.get());
            item->setEnabled(expand->isEnabled());
            QObject::connect(item,&QAction::triggered,expand,&QAbstractButton::click);
            menu->insertAction(before,item);
        }
        const auto target=menuIconTarget(edit,point);
        auto* insert=new QAction(QStringLiteral("插入图标名"),menu.get());
        insert->setObjectName("insertMenuIcon");
        insert->setEnabled(target.first>=0);
        const auto revision=edit->document()->revision();
        QObject::connect(insert,&QAction::triggered,edit,[edit,target,revision]{
            auto choice=target.choice;
            const QPointer<QPlainTextEdit> guard(edit);
            if(target.first<0 || edit->document()->revision()!=revision || edit->isReadOnly() ||
               !chooseVectorIcon(edit,choice) || !guard || edit->isReadOnly() || !edit->isEnabled() ||
               edit->document()->revision()!=revision)return;
            const auto token="["+choice.spec()+"]";
            if(edit->toPlainText().size()+token.size()-(target.last-target.first)>65536)return;
            auto cursor=edit->textCursor();
            cursor.setPosition(target.first);
            cursor.setPosition(target.last,QTextCursor::KeepAnchor);
            if(cursor.selectedText()==token)return;
            cursor.beginEditBlock();
            cursor.insertText(token);
            cursor.endEditBlock();
            edit->setTextCursor(cursor);
            edit->ensureCursorVisible();
        });
        menu->insertAction(before,insert);
        menu->insertSeparator(before);
        menu->exec(edit->viewport()->mapToGlobal(point));
    });
}

bool editActionMenu(QWidget* owner,QString& raw,const Document& doc)
{
    QDialog dialog(owner);
    dialog.setObjectName("actionMenuDialog");
    dialog.setWindowTitle(QStringLiteral("右键菜单定义"));
    const auto size=dialog.screen()->availableGeometry().size();
    dialog.resize(qMin(690,size.width()-36),qMin(485,size.height()-54));
    auto* layout=new QVBoxLayout(&dialog);
    auto* hint=new QLabel(QStringLiteral("每行填写“标题(提示)|参数”。用空格或制表符缩进创建子菜单，---- 添加分隔线，//// 开头的行作为注释。"));
    hint->setWordWrap(true);layout->addWidget(hint);
    auto* edit=new QPlainTextEdit(raw);
    edit->setObjectName("actionMenuText");
    enableMenuIconInsertion(edit);
    edit->setLineWrapMode(QPlainTextEdit::NoWrap);
    edit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    edit->setTabStopDistance(4*edit->fontMetrics().horizontalAdvance(' '));
    edit->setPlaceholderText(QStringLiteral("[fa:Light_Cog]设置(打开设置)|_settings\n----\n工具\n    复制链接|_copy\n    查看历史|_history"));
    layout->addWidget(edit,1);
    auto* message=new QLabel;
    message->setTextFormat(Qt::PlainText);
    message->setWordWrap(true);message->setObjectName("actionMenuMessage");
    layout->addWidget(message);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
    auto* save=buttons->button(QDialogButtonBox::Save);save->setText(QStringLiteral("保存(&S)"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    auto* preview=buttons->addButton(QStringLiteral("预览菜单"),QDialogButtonBox::ActionRole);
    preview->setObjectName("actionMenuPreview");
    layout->addWidget(buttons);
    const auto validate=[=]{
        QString error;const auto entries=parseActionMenu(edit->toPlainText(),&error);
        save->setEnabled(error.isEmpty());preview->setEnabled(!entries.isEmpty());
        message->setText(error.isEmpty()?QStringLiteral("右键可插入图标名。预览时点击菜单项可查看传入 quicker_in_param 的参数。"):error);
        message->setStyleSheet(error.isEmpty()?QString():QStringLiteral("color:#cb3535"));
    };
    QObject::connect(edit,&QPlainTextEdit::textChanged,&dialog,validate);
    QObject::connect(preview,&QPushButton::clicked,&dialog,[&]{
        QMenu menu(&dialog);menu.setObjectName("actionMenuPreviewPopup");
        QString error;
        if(appendActionMenu(menu,edit->toPlainText(),doc,[message](const QString& value,bool){
            message->setText(QStringLiteral("quicker_in_param = ")+value);
        },error))menu.exec(preview->mapToGlobal(QPoint(0,preview->height())));
        else message->setText(error.isEmpty()?QStringLiteral("请添加可点击的菜单项。"):error);
    });
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    validate();edit->setFocus();
    if(dialog.exec()!=QDialog::Accepted || !save->isEnabled())return false;
    raw=edit->toPlainText();return true;
}
} // namespace ap
