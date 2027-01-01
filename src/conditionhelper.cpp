#include "conditionhelper.h"
#include "datetimevalue.h"
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include "modulecombo.h"
#include <QAbstractItemView>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QSignalBlocker>
#include <QSyntaxHighlighter>
#include <QTabBar>
#include <QTextCursor>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace ap {
using Kind = ConditionOperand;

QVector<ConditionRule> conditionRules(VariableType type)
{
    QVector<ConditionRule> rules;
    const auto comparisons = [&](Kind operand){
        rules.append({"==",QStringLiteral("等于"),operand});
        rules.append({"!=",QStringLiteral("不等于"),operand});
        rules.append({">",QStringLiteral("大于"),operand});
        rules.append({">=",QStringLiteral("大于等于"),operand});
        rules.append({"<",QStringLiteral("小于"),operand});
        rules.append({"<=",QStringLiteral("小于等于"),operand});
    };
    switch(type){
    case VariableType::Text:
        rules={{"empty",QStringLiteral("为空")},{"blank",QStringLiteral("为空或空白")}};
        for(const auto& pair:QList<QPair<QString,QString>>{
            {"Contains",QStringLiteral("包含")},{"==",QStringLiteral("等于")},
            {"StartsWith",QStringLiteral("以指定内容开始")},{"EndsWith",QStringLiteral("以指定内容结束")}}){
            rules.append({pair.first,pair.second+QStringLiteral("（区分大小写）"),Kind::Text});
            rules.append({pair.first+"IgnoreCase",pair.second+QStringLiteral("（不区分大小写）"),Kind::Text});
        }
        rules.append({"notEmpty",QStringLiteral("不为空")});
        rules.append({"notBlank",QStringLiteral("不是空白文本")});
        rules.append({"!=",QStringLiteral("不等于"),Kind::Text});
        rules.append({"length>",QStringLiteral("长度大于"),Kind::Count});
        rules.append({"length==",QStringLiteral("长度等于"),Kind::Count});
        rules.append({"length<",QStringLiteral("长度小于"),Kind::Count});
        break;
    case VariableType::Integer:
    case VariableType::Number:
        comparisons(Kind::Number);
        rules.append({"range",QStringLiteral("在两个值之间（含边界）"),Kind::Range});
        break;
    case VariableType::Boolean:
        rules={{"true",QStringLiteral("为真")},{"false",QStringLiteral("为假")},
               {"==",QStringLiteral("等于另一布尔变量"),Kind::Boolean},
               {"!=",QStringLiteral("不等于另一布尔变量"),Kind::Boolean}};
        break;
    case VariableType::List:
    case VariableType::Dictionary:
        rules={{"empty",QStringLiteral("为空")},{"notEmpty",QStringLiteral("不为空")},
               {"count>",QStringLiteral("数量大于"),Kind::Count},
               {"count==",QStringLiteral("数量等于"),Kind::Count},
               {"count<",QStringLiteral("数量小于"),Kind::Count}};
        if(type==VariableType::List)rules.append({"Contains",QStringLiteral("包含文本项"),Kind::Text});
        else rules.append({"ContainsKey",QStringLiteral("包含键"),Kind::Text});
        break;
    case VariableType::DateTime:
        comparisons(Kind::Date);
        break;
    case VariableType::Object:
        rules={{"null",QStringLiteral("为空对象")},{"notNull",QStringLiteral("不为空对象")}};
        break;
    }
    return rules;
}

bool acceptsConditionOperand(Kind kind,VariableType type)
{
    switch(kind){
    case Kind::Text:return type==VariableType::Text;
    case Kind::Date:return type==VariableType::DateTime;
    case Kind::Number:
    case Kind::Count:return type==VariableType::Integer || type==VariableType::Number;
    case Kind::Boolean:return type==VariableType::Boolean;
    default:return false;
    }
}

namespace {
QString quoteText(const QString& text)
{
    QString result="\"";
    for(const auto ch:text){
        if(ch=='"' || ch=='\\')result+='\\';
        if(ch.unicode()<32 || ch.unicode()==0x2028 || ch.unicode()==0x2029)
            result+="\\u"+QString::number(ch.unicode(),16).rightJustified(4,'0');
        else result+=ch;
    }
    return result+'"';
}

bool safeName(const QString& name)
{
    // These tokens are literals or keywords in the local expression parser.
    return name==name.trimmed() && validVariableName(name) && name!="true" && name!="false" && name!="null" && name!="new";
}

bool numberLiteral(const QString& text,double& value)
{
    static const QRegularExpression number(R"(^[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?$)");
    if(!number.match(text).hasMatch())return false;
    bool ok=false;
    value=text.toDouble(&ok);
    return ok && std::isfinite(value);
}
}

QString buildCondition(const Variable& variable,const QString& rule,const QString& literal,
                       const Variable* other,const QString& upper,QString& error)
{
    error.clear();
    const auto fail=[&](const QString& message){error=message;return QString();};
    const auto rules=conditionRules(variable.type);
    const auto it=std::find_if(rules.cbegin(),rules.cend(),[&](const auto& entry){return entry.key==rule;});
    if(it==rules.cend())return fail(QStringLiteral("请选择判断的类型。"));
    if(!safeName(variable.name) || (other && !safeName(other->name)))
        return fail(QStringLiteral("变量名与表达式关键字冲突或格式无效，请先重命名。"));
    const auto kind=it->operand;
    if(other && !acceptsConditionOperand(kind,other->type))
        return fail(QStringLiteral("比较变量的类型不匹配。"));
    QString left="{"+variable.name+"}";
    if(rule=="true")return left;
    if(rule=="false")return "!"+left;
    if(rule=="null" || rule=="notNull")return left+(rule=="null"?" == null":" != null");
    if(kind==Kind::None){
        const bool negative=rule=="notEmpty" || rule=="notBlank";
        if(variable.type!=VariableType::Text)return left+(negative?".Count != 0":".Count == 0");
        const auto method=rule=="blank" || rule=="notBlank"?"IsNullOrWhiteSpace":"IsNullOrEmpty";
        return QString(negative?"!String.":"String.")+method+"("+left+")";
    }
    QString right;
    if(other)right="{"+other->name+"}";
    else if(kind==Kind::Text)right=quoteText(literal);
    else if(kind==Kind::Boolean)return fail(QStringLiteral("请选择另一个布尔变量。"));
    else if(kind==Kind::Date){
        QDateTime parsed;
        if(!dateTimeValue(literal,parsed))return fail(QStringLiteral("请填写有效日期，例如 2026-01-01。"));
        right="DateTime.Parse("+quoteText(literal.trimmed())+")";
    }else{
        right=literal.trimmed();
        double value=0;
        if(!numberLiteral(right,value))return fail(QStringLiteral("请填写有效数字。"));
        if(kind==Kind::Count && (value<0 || value!=std::floor(value)))
            return fail(QStringLiteral("长度或数量应为非负整数。"));
        if(kind==Kind::Range){
            double end=0;
            if(!numberLiteral(upper.trimmed(),end) || end<value)
                return fail(QStringLiteral("请填写不小于下限的有效上限。"));
            return "("+left+" >= "+right+" && "+left+" <= "+upper.trimmed()+")";
        }
    }
    auto op=rule;
    if(op.endsWith("IgnoreCase")){
        op.chop(10);
        left+=".ToLower()";
        right+=".ToLower()";
    }
    if(op.startsWith("length")){left+=".Length";op.remove(0,6);}
    if(op.startsWith("count")){left+=".Count";op.remove(0,5);}
    if(op=="Contains" || op=="StartsWith" || op=="EndsWith" || op=="ContainsKey")
        return left+"."+op+"("+right+")";
    return left+" "+op+" "+right;
}

namespace {
class FormulaColors final : public QSyntaxHighlighter {
public:
    explicit FormulaColors(QPlainTextEdit* editor):QSyntaxHighlighter(editor->document()),
        assignment_(editor->property("assignmentInput").toBool()) { rehighlight(); }
private:
    void highlightBlock(const QString& line) override
    {
        static const QRegularExpression tokens(
            R"rx("(?:[^"\\]|\\.)*"|'(?:[^'\\]|\\.)*'|\{[\p{L}\p{N}_]+\}|\$=|&&|\|\||!=|==|<=|>=|[!<>]|\b(?:true|false|null)\b)rx");
        static const QRegularExpression assignmentTokens(
            R"rx("(?:[^"\\]|\\.)*"|'(?:[^'\\]|\\.)*'|\{[\p{L}\p{N}_]+\}|\$[=$]|\b\d+(?:\.\d+)?\b|\b(?:true|false|null)\b)rx");
        auto matches=(assignment_?assignmentTokens:tokens).globalMatch(line);
        while(matches.hasNext()){
            const auto match=matches.next();
            const auto first=match.capturedView().front();
            const QColor color(first=='{'?"#006e78":first=='"' || first=='\''?"#ac422f":"#3259c9");
            if(assignment_){
                const auto word=match.capturedView();
                QTextCharFormat format;
                format.setForeground(QColor(word=="$="?"#008600":first=='{'?"#ee1616":
                                             first=='"' || first=='\''?"#c41a16":"#1423ca"));
                if(first=='{' || first=='$')format.setFontWeight(QFont::Bold);
                setFormat(int(match.capturedStart()),int(match.capturedLength()),format);
            }else setFormat(int(match.capturedStart()),int(match.capturedLength()),color);
        }
    }
    const bool assignment_;
};

QIcon typeIcon(VariableType type)
{
    static QHash<VariableType,QIcon> icons;
    if(icons.contains(type))return icons.value(type);
    const auto glyph=[type]()->QString{
        switch(type){
        case VariableType::Text:return "T";
        case VariableType::Number:return ".5";
        case VariableType::Integer:return "1";
        case VariableType::Boolean:return QStringLiteral("✓");
        case VariableType::List:return "[]";
        case VariableType::Dictionary:return "{}";
        case VariableType::DateTime:return "D";
        case VariableType::Object:return "O";
        }
        return {};
    };
    QPixmap icon(40,40);
    icon.fill(Qt::transparent);
    QPainter p(&icon);
    p.scale(2,2);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(type==VariableType::Boolean?QColor("#178763"):QColor("#478fd1"));
    p.drawRoundedRect(1,1,18,18,3,3);
    auto font=p.font();
    font.setPixelSize(13);
    font.setBold(true);
    p.setFont(font);
    p.setPen(Qt::white);
    p.drawText(QRect(0,0,20,20),Qt::AlignCenter,glyph());
    p.end();
    icons.insert(type,QIcon(icon));
    return icons.value(type);
}

QString variableCaption(const Variable& v)
{
    return v.name+(v.description.isEmpty()?QString():"   "+v.description.simplified());
}

// A single reference preserves the original type. Mixed text needs interpolation.
void insertTextVariable(QPlainTextEdit* editor,const QString& reference)
{
    const auto text=editor->toPlainText();
    auto cursor=editor->textCursor();
    const int start=cursor.selectionStart();
    const int end=cursor.selectionEnd();
    const int prefix=text.startsWith("$$")?2:0;
    cursor.beginEditBlock();
    cursor.setPosition(qMax(prefix,start));
    cursor.setPosition(qMax(prefix,end),QTextCursor::KeepAnchor);
    cursor.insertText(reference);
    if(!prefix && editor->toPlainText()!=reference){
        const int position=cursor.position();
        cursor.setPosition(0);
        cursor.insertText("$$");
        cursor.setPosition(position+2);
    }
    cursor.endEditBlock();
    editor->setTextCursor(cursor);
    editor->setFocus();
}

// Protect the leading marker even when the selection begins in it. One undo restores
// the original prefix, selection contents and line breaks together.
void writeFormula(QPlainTextEdit* editor,QString fragment,bool replace=false)
{
    auto cursor=editor->textCursor();
    const auto text=editor->toPlainText();
    const int marker=text.indexOf(QRegularExpression("\\S"));
    const bool prefixed=marker>=0 && text.mid(marker,2)=="$=";
    const int body=prefixed?marker+2:0;
    int start=qMax(body,cursor.selectionStart());
    int end=qMax(start,cursor.selectionEnd());
    if(replace || text.mid(body).trimmed().isEmpty()){
        start=0;
        end=int(text.size());
        fragment="$= "+fragment;
    }else{
        if(prefixed && start==body && start<text.size() && text.at(start)==' '){
            ++start;
            end=qMax(start,end);
        }
        const auto selected=text.mid(start,end-start);
        if((fragment=="!" && !selected.isEmpty()) || fragment=="()")
            fragment=(fragment=="!"?"!(":"(")+selected+")";
    }
    cursor.beginEditBlock();
    cursor.setPosition(start);
    cursor.setPosition(end,QTextCursor::KeepAnchor);
    cursor.insertText(fragment);
    int position=cursor.position();
    if(start!=0 && prefixed && marker>0){
        cursor.setPosition(0);
        cursor.setPosition(marker,QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
        position-=marker;
    }else if(!replace && !prefixed && !text.trimmed().isEmpty()){
        cursor.setPosition(0);
        cursor.insertText("$= ");
        position+=3;
    }
    if(fragment=="()" || fragment=="$= ()" || fragment=="[]" || fragment=="$= []")--position;
    cursor.setPosition(position);
    cursor.endEditBlock();
    editor->setTextCursor(cursor);
    editor->setFocus();
}

class ConditionDialog final : public QDialog {
    const QVector<Variable>& variables_;
    QTabBar* tabs_=new QTabBar;
    QWidget* generator_=new QWidget;
    QWidget* operators_=new QWidget;
    QWidget* ruleBox_=new QWidget;
    QGroupBox* operand_=new QGroupBox(QStringLiteral("比较的内容"));
    QComboBox* variable_=new ModuleCombo;
    QComboBox* rule_=new ModuleCombo;
    QComboBox* other_=new ModuleCombo;
    QLabel* valueLabel_=new QLabel;
    QLabel* otherLabel_=new QLabel;
    QLineEdit* value_=new QLineEdit;
    QLineEdit* upper_=new QLineEdit;
    QLabel* error_=new QLabel;
    QVector<ConditionRule> rules_;
    QBoxLayout* fields_=nullptr;

    void addVariable(QComboBox* box,const Variable& v)
    {
        box->addItem(typeIcon(v.type),variableCaption(v),v.name);
        box->setItemData(box->count()-1,variableTypeLabel(v.type)+"  "+variableCaption(v),Qt::ToolTipRole);
    }

    void fit()
    {
        const auto area=screen()->availableGeometry().adjusted(12,32,-12,-16);
        const int wide=variable_->minimumWidth()+rule_->minimumWidth()+66+
                         (operand_->isHidden()?0:operand_->minimumWidth()+14);
        const bool narrow=area.width()<wide && !ruleBox_->isHidden();
        variable_->setMaximumWidth(ruleBox_->isHidden()?145:QWIDGETSIZE_MAX);
        fields_->setDirection(narrow?QBoxLayout::TopToBottom:QBoxLayout::LeftToRight);
        fields_->setSpacing(narrow?8:14);
        generator_->layout()->setContentsMargins(6,narrow?10:24,6,0);
        generator_->layout()->setSpacing(narrow?5:14);
        operand_->layout()->activate();
        ruleBox_->layout()->activate();
        variable_->parentWidget()->layout()->activate();
        generator_->layout()->invalidate();
        generator_->layout()->activate();
        generator_->updateGeometry();
        layout()->invalidate();
        layout()->activate();
        const auto desired=layout()->sizeHint().expandedTo(minimumSize()).boundedTo(area.size());
        const auto center=geometry().center();
        resize(desired);
        if(isVisible()){
            const int x=qMax(area.left(),qMin(center.x()-width()/2,area.right()-width()+1));
            const int y=qMax(area.top(),qMin(center.y()-height()/2,area.bottom()-height()+1));
            move(x,y);
        }
    }

    void changeRule()
    {
        const auto kind=rules_.value(rule_->currentIndex()).operand;
        error_->hide();
        operand_->setVisible(kind!=Kind::None);
        const bool range=kind==Kind::Range;
        const bool boolean=kind==Kind::Boolean;
        value_->clear();
        upper_->clear();
        valueLabel_->setText(range?QStringLiteral("下限："):QStringLiteral("值："));
        valueLabel_->setVisible(!boolean);
        value_->setVisible(!boolean);
        value_->setPlaceholderText(kind==Kind::Date?QStringLiteral("年-月-日 时:分:秒"):QString());
        otherLabel_->setText(range?QStringLiteral("上限："):boolean?QStringLiteral("其它变量："):QStringLiteral("或其它变量："));
        upper_->setVisible(range);
        otherLabel_->setBuddy(range?static_cast<QWidget*>(upper_):other_);
        other_->setVisible(!range);
        other_->clear();
        other_->addItem(QString(),QString());
        for(const auto& v:variables_)
            if(v.name!=variable_->currentData().toString() && acceptsConditionOperand(kind,v.type))
                addVariable(other_,v);
        other_->setEnabled(other_->count()>1);
        value_->setEnabled(true);
        fit();
    }

    void changeVariable()
    {
        const int index=variable_->currentIndex()-1;
        const QSignalBlocker block(rule_);
        rule_->clear();
        rules_.clear();
        ruleBox_->setVisible(index>=0);
        variable_->setMinimumWidth(index<0?145:208);
        if(index>=0){
            rules_=conditionRules(variables_.at(index).type);
            for(const auto& rule:rules_)rule_->addItem(rule.label,rule.key);
            rule_->setCurrentIndex(-1);
        }
        changeRule();
    }

    void generate(bool replace)
    {
        QString message;
        const int index=variable_->currentIndex()-1;
        const auto name=other_->currentData().toString();
        const Variable* other=nullptr;
        if(!name.isEmpty())
            for(const auto& v:variables_)if(v.name==name){other=&v;break;}
        if(index<0)message=QStringLiteral("请选择要判断的变量。");
        else fragment=buildCondition(variables_.at(index),rule_->currentData().toString(),
                                     value_->text(),other,upper_->text(),message);
        if(!message.isEmpty()){
            error_->setText(message);
            error_->show();
            fit();
            return;
        }
        replaceAll=replace;
        accept();
    }

public:
    bool replaceAll=false;
    QString fragment;
    ConditionDialog(QWidget* parent,const QVector<Variable>& vars):QDialog(parent),variables_(vars)
    {
        setObjectName("conditionHelperDialog");
        setFont(parent->font());
        setWindowTitle(QStringLiteral("布尔判断表达式助手"));
        setWindowFlag(Qt::WindowContextHelpButtonHint,false);
        setStyleSheet(QStringLiteral(R"(
            QDialog#conditionHelperDialog { background:white; }
            QTabBar { border-bottom:1px solid #d6dce5; }
            QTabBar::tab { background:white; padding:8px 14px; border-bottom:3px solid transparent; }
            QTabBar::tab:selected { color:#336bfa; border-color:#336bfa; }
            QGroupBox { border:1px solid #dae1ec; margin-top:9px; border-radius:4px; padding:12px 8px 6px; }
            QGroupBox::title { subcontrol-origin:margin; left:8px; background:white; }
            QLineEdit,QComboBox { border:1px solid #d1d9e3; border-radius:4px; padding:5px 8px; background:#fff; min-height:18px; }
            QComboBox { padding-right:24px; }
            QComboBox::drop-down { border:0; }
            QLineEdit:disabled,QComboBox:disabled { background:#f7f8fa; }
            QLineEdit:focus,QComboBox:focus { border-color:#376ef9; }
            QComboBox QAbstractItemView { background:white; selection-background-color:#eaf2ff; selection-color:#184dbb; }
            QComboBox QAbstractItemView::item { padding:4px; }
            QPushButton { background:white; border:1px solid #cad3df; border-radius:4px; padding:9px 13px; }
            QPushButton:hover { background:#edf4ff; }
            QPushButton#conditionGenerate { background:#376cf6; border-color:#376cf6; color:white; }
            QPushButton#conditionGenerate:hover { background:#2457da; }
            QLabel#conditionError { color:#b42318; }
        )"));
        auto* layout=new QVBoxLayout(this);
        layout->setContentsMargins(20,6,20,22);
        layout->setSpacing(0);
        tabs_->setObjectName("conditionTabs");
        tabs_->setDrawBase(false);
        tabs_->setExpanding(false);
        tabs_->addTab(QStringLiteral("生成表达式"));
        tabs_->addTab(QStringLiteral("逻辑运算符"));
        layout->addWidget(tabs_);
        layout->addWidget(generator_);
        layout->addWidget(operators_);
        auto* generateLayout=new QVBoxLayout(generator_);
        generateLayout->setContentsMargins(6,24,6,0);
        generateLayout->setSpacing(14);
        fields_=new QHBoxLayout;
        fields_->setSpacing(14);
        generateLayout->addLayout(fields_,1);
        variable_->setObjectName("conditionVariable");
        rule_->setObjectName("conditionRule");
        other_->setObjectName("conditionOtherVariable");
        value_->setObjectName("conditionLiteral");
        upper_->setObjectName("conditionUpper");
        operand_->setObjectName("conditionOperand");
        error_->setObjectName("conditionError");
        for(auto* combo:{variable_,rule_,other_}){
            combo->setView(new QListView);
            combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
            combo->setMaxVisibleItems(13);
        }
        const auto field=[&](QWidget* section,const QString& label,QComboBox* box){
            auto* column=new QVBoxLayout(section);
            column->setContentsMargins(0,0,0,0);
            column->setSpacing(6);
            auto* title=new QLabel(label);
            title->setBuddy(box);
            column->addWidget(title);
            column->addWidget(box);
            fields_->addWidget(section,1,Qt::AlignVCenter);
        };
        field(new QWidget,QStringLiteral("要判断的变量："),variable_);
        field(ruleBox_,QStringLiteral("判断的类型："),rule_);
        variable_->addItem(QString(),QString());
        for(const auto& v:variables_)addVariable(variable_,v);
        rule_->setMinimumWidth(qMax(240,fontMetrics().horizontalAdvance(QStringLiteral("以指定内容开始（不区分大小写）"))+52));
        auto* comparison=new QVBoxLayout(operand_);
        comparison->setSpacing(7);
        valueLabel_->setBuddy(value_);
        comparison->addWidget(valueLabel_);
        comparison->addWidget(value_);
        comparison->addWidget(otherLabel_);
        comparison->addWidget(other_);
        comparison->addWidget(upper_);
        operand_->setMinimumWidth(228);
        fields_->addWidget(operand_,1,Qt::AlignVCenter);
        fields_->addStretch(1);
        generateLayout->addWidget(error_);
        generateLayout->addSpacing(8);
        auto* actions=new QHBoxLayout;
        actions->setSpacing(12);
        auto* generateButton=new QPushButton(QStringLiteral("生成表达式(&S)"));
        auto* insertButton=new QPushButton(QStringLiteral("插入到已有内容中(&I)"));
        generateButton->setObjectName("conditionGenerate");
        insertButton->setObjectName("conditionInsert");
        actions->addWidget(generateButton);
        actions->addWidget(insertButton);
        actions->addStretch();
        generateLayout->addLayout(actions);
        connect(generateButton,&QPushButton::clicked,this,[this]{generate(true);});
        connect(insertButton,&QPushButton::clicked,this,[this]{generate(false);});
        connect(variable_,&QComboBox::currentIndexChanged,this,[this]{changeVariable();});
        connect(rule_,&QComboBox::currentIndexChanged,this,[this]{changeRule();});
        connect(other_,&QComboBox::currentIndexChanged,this,[this](int index){
            value_->setEnabled(index<=0);
            error_->hide();
        });
        for(auto* edit:{value_,upper_})connect(edit,&QLineEdit::textChanged,error_,&QWidget::hide);
        auto* logic=new QVBoxLayout(operators_);
        logic->setContentsMargins(6,18,6,0);
        logic->addWidget(new QLabel(QStringLiteral("插入到光标处。选中条件后可取反或加括号。")));
        auto* buttons=new QHBoxLayout;
        const auto op=[this,buttons](const QString& id,const QString& label,const QString& token){
            auto* button=new QPushButton(label);
            button->setObjectName(id);
            buttons->addWidget(button);
            connect(button,&QPushButton::clicked,this,[this,token]{fragment=token;accept();});
        };
        op("conditionAnd",QStringLiteral("与  &&&&")," && ");
        op("conditionOr",QStringLiteral("或  ||")," || ");
        op("conditionNot",QStringLiteral("非  !"),"!");
        op("conditionGroup",QStringLiteral("括号  ( )"),"()");
        logic->addLayout(buttons);
        connect(tabs_,&QTabBar::currentChanged,this,[this](int index){
            generator_->setVisible(index==0);
            operators_->setVisible(index==1);
            fit();
        });
        operators_->hide();
        setMinimumSize(370,232);
        changeVariable();
        variable_->setFocus();
    }
};

void expandFormula(QPlainTextEdit* editor)
{
    QDialog dialog(editor);
    dialog.setWindowTitle(QStringLiteral("编辑")+editor->accessibleName());
    auto* layout=new QVBoxLayout(&dialog);
    auto* large=new QPlainTextEdit(editor->toPlainText());
    large->setObjectName("conditionLargeEditor");
    large->setProperty("assignmentInput",editor->property("assignmentInput"));
    new FormulaColors(large);
    auto cursor=large->textCursor();
    cursor.setPosition(editor->textCursor().anchor());
    cursor.setPosition(editor->textCursor().position(),QTextCursor::KeepAnchor);
    large->setTextCursor(cursor);
    layout->addWidget(large);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    dialog.resize(QSize(640,360).boundedTo(editor->screen()->availableSize()-QSize(48,72)));
    if(dialog.exec()==QDialog::Accepted){
        cursor=editor->textCursor();
        if(large->toPlainText()!=editor->toPlainText()){
            cursor.select(QTextCursor::Document);
            cursor.insertText(large->toPlainText());
        }
        cursor.setPosition(large->textCursor().anchor());
        cursor.setPosition(large->textCursor().position(),QTextCursor::KeepAnchor);
        editor->setTextCursor(cursor);
    }
    editor->setFocus();
}
}

QIcon formulaVariableIcon(VariableType type)
{
    return typeIcon(type);
}

void appendFormulaVariable(QMenu* menu, QPlainTextEdit* editor,const Variable& variable,bool text)
{
    auto* action=menu->addAction(typeIcon(variable.type),variableCaption(variable).replace("&","&&"));
    action->setEnabled(safeName(variable.name));
    QObject::connect(action,&QAction::triggered,editor,[editor,name=variable.name,text]{
        const auto reference="{"+name+"}";
        if(text && !editor->toPlainText().startsWith("$="))insertTextVariable(editor,reference);
        else writeFormula(editor,reference);
    });
}

QWidget* formulaInput(QPlainTextEdit* editor,QComboBox* source,QVector<Variable> variables,
                      bool mainProgram,FormulaLayout mode)
{
    const bool stacked=mode!=FormulaLayout::InlineCondition && mode!=FormulaLayout::InlineText;
    const bool number=mode==FormulaLayout::StackedNumber;
    const bool list=mode==FormulaLayout::StackedList;
    const bool call=mode==FormulaLayout::CallText;
    const bool text=mode==FormulaLayout::StackedText || mode==FormulaLayout::InlineText || call;
    if(mainProgram && std::none_of(variables.cbegin(),variables.cend(),[](const auto& v){return v.name=="quicker_in_param";}))
        variables.append({"quicker_in_param",VariableType::Text,{},QStringLiteral("动作参数")});
    auto* row=new QWidget;
    auto* column=new QVBoxLayout(row);
    column->setContentsMargins(0,0,0,0);
    column->setSpacing(4);
    if(stacked){
        source->setMaximumWidth(275);
        source->setMinimumHeight(28);
        column->addWidget(source);
    }
    auto* line=new QHBoxLayout;
    column->addLayout(line);
    line->setContentsMargins(0,0,0,0);
    line->setSpacing(1);
    line->addWidget(editor,1);
    auto font=editor->font();
    font.setFamilies({"Microsoft YaHei UI","Segoe UI","Arial"});
    editor->setFont(font);
    editor->moveCursor(QTextCursor::End);
    editor->setProperty("assignmentInput",mode==FormulaLayout::InlineText);
    new FormulaColors(editor);
    auto* tools=new QWidget;
    auto* bar=new QHBoxLayout(tools);
    if(call)bar->setDirection(QBoxLayout::TopToBottom);
    bar->setContentsMargins(0,0,0,0);
    bar->setSpacing(0);
    const auto tool=[bar](const QString& id,const QString& title){
        auto* button=new QToolButton;
        button->setObjectName(id);
        button->setProperty("operationTool",true);
        button->setToolTip(title);
        button->setAccessibleName(title);
        button->setFixedSize(24,28);
        QPixmap icon(40,40);
        icon.setDevicePixelRatio(2);
        icon.fill(Qt::transparent);
        QPainter p(&icon);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor("#376ef9"),1.15,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        if(id=="conditionHelper"){
            p.setBrush(QColor("#daedff"));
            p.drawPolygon(QPolygonF{{2,18},{3,13},{14,2},{18,6},{7,17}});
            p.drawLine(11,5,15,9);
            p.drawLine(3,13,7,17);
        }else if(id.endsWith("Expand")){
            p.drawRoundedRect(QRectF(2,2,16,16),1,1);
            p.drawLine(6,14,14,6);
            p.drawLine(9,6,14,6);
            p.drawLine(14,6,14,11);
        }else{
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#376ef9"));
            for(int x:{3,10,17})p.drawEllipse(QPointF(x,10),1.8,1.8);
        }
        p.end();
        button->setIcon(QIcon(icon));
        button->setIconSize(QSize(19,19));
        bar->addWidget(button);
        return button;
    };
    auto* pencil=(number || list || text)?nullptr:tool("conditionHelper",QStringLiteral("布尔判断表达式助手"));
    const auto prefix=(number || list || text)?editor->objectName():QStringLiteral("condition");
    auto* expand=tool(prefix+"Expand",QStringLiteral("展开编辑"));
    auto* more=tool(prefix+"More",text?QStringLiteral("插入变量"):list?QStringLiteral("插入列表变量或表达式"):number?QStringLiteral("插入变量或算术运算符"):QStringLiteral("插入变量或逻辑运算符"));
    line->addWidget(tools,0,(call || mode==FormulaLayout::InlineText)?Qt::AlignBottom:Qt::AlignTop);
    if(!stacked)line->addWidget(source);
    source->setAccessibleName(stacked || text?editor->accessibleName()+QStringLiteral("变量"):QStringLiteral("选择布尔变量或输入条件"));
    source->setToolTip(source->accessibleName());
    source->setStyleSheet("QComboBox#conditionSource, QComboBox#assignSource { padding:0px 28px 0px 6px; } QComboBox::drop-down { border:none; }");
    if(mode==FormulaLayout::InlineText){
        column->setContentsMargins(1,1,1,1);
        editor->setStyleSheet("QPlainTextEdit#workflowValue { border:none; padding:2px 7px; }");
        source->setStyleSheet("QComboBox#assignSource { border:none; padding:0px 28px 0px 6px; background:#f9f9f9; } "
                              "QComboBox::drop-down { border:none; }");
    }
    const auto update=[=]{
        const bool input=source->currentIndex()==0;
        editor->setVisible(input);
        tools->setVisible(input);
        if(stacked)return;
        source->setSizePolicy(input?QSizePolicy::Fixed:QSizePolicy::Expanding,QSizePolicy::Preferred);
        if(input)source->setFixedWidth(34);
        else{
            source->setMinimumWidth(0);
            source->setMaximumWidth(QWIDGETSIZE_MAX);
        }
        source->setFixedHeight(input?editor->height():qMax(30,source->fontMetrics().height()+12));
        source->view()->setMinimumWidth(qMin(380,qMax(240,source->sizeHint().width())));
    };
    QObject::connect(source,&QComboBox::currentIndexChanged,row,update);
    update();
    if(pencil)QObject::connect(pencil,&QToolButton::clicked,row,[=]{
        ConditionDialog dialog(editor,variables);
        if(dialog.exec()==QDialog::Accepted)writeFormula(editor,dialog.fragment,dialog.replaceAll);
        else editor->setFocus();
    });
    QObject::connect(expand,&QToolButton::clicked,row,[=]{expandFormula(editor);});
    auto* menu=new QMenu(more);
    for(const auto& v:variables){
        if(list && v.type!=VariableType::List && v.type!=VariableType::Object && v.type!=VariableType::Text)continue;
        appendFormulaVariable(menu,editor,v,text);
    }
    if(!menu->isEmpty() && !text)menu->addSeparator();
    const auto operators=text?QStringList{}:list?QStringList{"[]",", ",".Split(\"\\n\")"}:number?QStringList{" + "," - "," * "," / ","()"}:QStringList{" && "," || ","!","()"};
    for(const auto& token:operators){
        auto* action=menu->addAction(token.trimmed().replace("&","&&"));
        QObject::connect(action,&QAction::triggered,row,[editor,token]{writeFormula(editor,token);});
    }
    more->setEnabled(!menu->isEmpty());
    more->setMenu(menu);
    more->setPopupMode(QToolButton::InstantPopup);
    more->setStyleSheet("QToolButton::menu-indicator { image:none; }");
    return row;
}
} // namespace ap
