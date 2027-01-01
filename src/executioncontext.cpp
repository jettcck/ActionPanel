#include "executioncontext.h"
#include "credentialvault.h"
#include "datetimevalue.h"
#include <QApplication>
#include <QClipboard>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>
#include <atomic>
#include <cmath>
#include <limits>

namespace ap {
namespace {
bool parseCollectionText(VariableType type,const QString& text,QVariant& value,QString& error)
{
    if(type==VariableType::List){
        QVariantList list;
        if(!text.isEmpty())for(const auto& line:text.split('\n'))
            list.append(line.endsWith('\r')?line.chopped(1):line);
        value=list;
        return true;
    }
    QVariantMap map;
    for(const auto& line:text.split('\n',Qt::SkipEmptyParts)){
        if(line.trimmed().isEmpty())continue;
        const auto colon=line.indexOf(':');
        if(colon<0){
            error=QStringLiteral("词典每行需要 key:value。");
            return false;
        }
        map.insert(line.left(colon).trimmed(),line.mid(colon+1).trimmed());
    }
    value=map;
    return true;
}

class Expression {
public:
    Expression(QString source, const QVariantMap& variables):source_(std::move(source)),variables_(variables) { next(); }
    bool run(QVariant& result, QString& error)
    {
        result=conditional(true);
        if(error_.isEmpty() && token_!="<end>")fail(QStringLiteral("多余内容：%1").arg(token_));
        error=error_;return error.isEmpty();
    }
private:
    void fail(const QString& message){if(error_.isEmpty())error_=QStringLiteral("表达式位置 %1：%2").arg(position_).arg(message);}
    void next()
    {
        while(position_<source_.size() && source_[position_].isSpace())++position_;
        literal_.clear();identifier_=false;
        if(position_>=source_.size()){token_="<end>";return;}
        const QChar c=source_[position_++];
        if(c=='\'' || c=='"'){
            QString value;bool closed=false;
            while(position_<source_.size()){
                auto ch=source_[position_++];if(ch==c){closed=true;break;}
                if(ch=='\\' && position_<source_.size()){
                    ch=source_[position_++];if(ch=='n')ch='\n';else if(ch=='r')ch='\r';else if(ch=='t')ch='\t';
                    else if(ch=='u'){
                        bool ok=false;const auto hex=source_.mid(position_,4).toUShort(&ok,16);
                        if(!ok || source_.size()-position_<4){fail(QStringLiteral("Unicode 转义无效。"));break;}position_+=4;ch=QChar(hex);
                    }
                }value+=ch;
            }
            if(!closed)fail(QStringLiteral("字符串未闭合。"));token_="<literal>";literal_=value;return;
        }
        if(c.isDigit() || (c=='.' && position_<source_.size() && source_[position_].isDigit())){
            const auto start=position_-1;
            while(position_<source_.size() && (source_[position_].isDigit() || source_[position_]=='.'))++position_;
            if(position_<source_.size() && (source_[position_]=='e'||source_[position_]=='E')){
                ++position_;if(position_<source_.size() && (source_[position_]=='+'||source_[position_]=='-'))++position_;
                while(position_<source_.size() && source_[position_].isDigit())++position_;
            }
            bool ok=false;const auto number=source_.mid(start,position_-start).toDouble(&ok);
            if(!ok || !std::isfinite(number))fail(QStringLiteral("数字无效。"));token_="<literal>";literal_=number;return;
        }
        if(c.isLetter() || c=='_'){
            token_=c;
            while(position_<source_.size() && (source_[position_].isLetterOrNumber() || source_[position_]=='_'))token_+=source_[position_++];
            identifier_=true;return;
        }
        token_=c;
        const auto pair=token_+source_.mid(position_,1);
        if(QStringList{"==","!=",">=","<=","&&","||","??"}.contains(pair)){token_=pair;++position_;}
    }
    bool take(const QString& token){if(token_!=token)return false;next();return true;}
    void expect(const QString& token){if(!take(token))fail(QStringLiteral("需要 %1，实际为 %2。").arg(token,token_));}
    bool truth(const QVariant& value,bool active){bool result=false;if(active && !ExecutionContext::boolean(value,result))fail(QStringLiteral("条件必须为布尔值。"));return result;}
    double number(const QVariant& value,bool active){bool ok=false;const double n=value.toDouble(&ok);if(active && (!ok||!std::isfinite(n)))fail(QStringLiteral("需要有效数字。"));return n;}
    QVariant conditional(bool active)
    {
        if(++depth_>64){fail(QStringLiteral("表达式嵌套过深。"));--depth_;return {};}
        auto result=binary(1,active);
        if(take("?")){const bool choice=truth(result,active);const auto yes=conditional(active&&choice);expect(":");const auto no=conditional(active&&!choice);result=choice?yes:no;}
        --depth_;return result;
    }
    int precedence(const QString& op) const
    {
        if(op=="??")return 1;if(op=="||")return 2;if(op=="&&")return 3;if(op=="=="||op=="!=")return 4;
        if(op=="<"||op==">"||op=="<="||op==">=")return 5;if(op=="+"||op=="-")return 6;if(op=="*"||op=="/"||op=="%")return 7;return 0;
    }
    QVariant binary(int minimum,bool active)
    {
        auto left=unary(active);
        while(precedence(token_)>=minimum){
            const auto op=token_;const int level=precedence(op);next();
            bool rightActive=active;
            if(op=="&&")rightActive=active&&truth(left,active);
            if(op=="||")rightActive=active&&!truth(left,active);
            if(op=="??")rightActive=active&&(!left.isValid()||left.isNull());
            const auto right=binary(level+1,rightActive);
            if(!active)continue;
            if(op=="&&")left=truth(left,true) && truth(right,rightActive);
            else if(op=="||")left=truth(left,true) || truth(right,rightActive);
            else if(op=="??"){if(!left.isValid()||left.isNull())left=right;}
            else if(op=="+" && (left.metaType().id()==QMetaType::QString || right.metaType().id()==QMetaType::QString))left=ExecutionContext::text(left)+ExecutionContext::text(right);
            else if(temporalValue(left)||temporalValue(right)){
                QString error;left=temporalBinary(left,right,op,error);if(!error.isEmpty())fail(error);
            }else if(op=="=="||op=="!="){
                bool same;
                if(left.metaType().id()==QMetaType::QString || right.metaType().id()==QMetaType::QString)same=left==right;
                else if(left.isNull()||right.isNull())same=left.isNull()&&right.isNull();
                else same=left==right;
                left=op=="=="?same:!same;
            }else if(op=="<"||op==">"||op=="<="||op==">="){
                const auto a=number(left,true),b=number(right,true);left=op=="<"?a<b:op==">"?a>b:op=="<="?a<=b:a>=b;
            }else{
                const auto a=number(left,true),b=number(right,true);double result=0;
                if(op=="+")result=a+b;else if(op=="-")result=a-b;else if(op=="*")result=a*b;
                else if((op=="/"||op=="%")&&b==0)fail(QStringLiteral("除数不能为零。"));
                else if(op=="/")result=a/b;else result=std::fmod(a,b);
                if(!std::isfinite(result))fail(QStringLiteral("计算结果超出范围。"));left=result;
            }
        }return left;
    }
    QVariant unary(bool active)
    {
        if(token_=="!"||token_=="-"||token_=="+"){
            const auto op=token_;next();if(++unaryDepth_>64){fail(QStringLiteral("一元表达式过深。"));--unaryDepth_;return {};}
            const auto value=unary(active);--unaryDepth_;
            if(op=="!")return !truth(value,active);const auto n=number(value,active);return op=="-"?-n:n;
        }return primary(active);
    }
    QVariant primary(bool active)
    {
        QVariant result;
        if(take("(")){result=conditional(active);expect(")");}
        else if(take("{")){result=conditional(active);expect("}");}
        else if(take("[")){
            QVariantList list;
            if(token_!="]")do{list.append(conditional(active));}while(take(","));expect("]");result=list;
        }else if(token_=="<literal>"){result=literal_;next();}
        else if(identifier_){
            const auto name=token_;next();
            if(name=="new"){
                const auto owner=token_;next();expect("(");const auto args=arguments(active);
                if(owner!="DateTime")fail(QStringLiteral("不支持的构造类型：%1。").arg(owner));
                else if(active){QString error;result=temporalStatic(owner,"new",args,true,error);if(!error.isEmpty())fail(error);}
            }else if(name=="true")result=true;else if(name=="false")result=false;else if(name=="null")result=QVariant();
            else if((name=="DateTime"||name=="TimeSpan")&&take(".")){
                const auto member=token_;next();const bool call=take("(");const auto args=call?arguments(active):QVariantList{};
                if(active){QString error;result=temporalStatic(name,member,args,call,error);if(!error.isEmpty())fail(error);}
            }
            else if((name=="String"||name=="string"||name=="Math"||name=="Convert") && take(".")){
                const auto method=token_;next();expect("(");const auto args=arguments(active);result=staticCall(name,method,args,active);
            }else if(active){if(!variables_.contains(name))fail(QStringLiteral("变量不存在：%1").arg(name));else result=variables_.value(name);}
        }else{fail(QStringLiteral("无法读取 %1。").arg(token_));if(token_!="<end>")next();return {};}
        while(token_=="." || token_=="["){
            if(take("[")){
                const auto key=conditional(active);expect("]");result=lookup(result,key,active);
            }else{
                next();const auto member=token_;next();
                if(take("("))result=methodCall(result,member,arguments(active),active);
                else if(active&&temporalValue(result)){
                    QString error;result=temporalProperty(result,member,error);if(!error.isEmpty())fail(error);
                }else if(member=="Length"||member=="Count"){
                    if(result.metaType().id()==QMetaType::QVariantList)result=result.toList().size();
                    else if(result.metaType().id()==QMetaType::QVariantMap)result=result.toMap().size();else result=ExecutionContext::text(result).size();
                }else result=lookup(result,member,active);
            }
        }return result;
    }
    QVariantList arguments(bool active)
    {
        QVariantList result;if(token_!=")")do{result.append(conditional(active));}while(take(","));expect(")");return result;
    }
    QVariant lookup(const QVariant& base,const QVariant& key,bool active)
    {
        if(!active)return {};
        if(base.metaType().id()==QMetaType::QVariantMap){const auto map=base.toMap();if(!map.contains(key.toString()))fail(QStringLiteral("词典键不存在：%1").arg(key.toString()));return map.value(key.toString());}
        bool ok=false;const auto n=key.toInt(&ok);
        if(base.metaType().id()==QMetaType::QVariantList){const auto list=base.toList();if(!ok||n<0||n>=list.size()){fail(QStringLiteral("列表序号超出范围。"));return {};}return list[n];}
        const auto str=ExecutionContext::text(base);if(!ok||n<0||n>=str.size()){fail(QStringLiteral("索引无效。"));return {};}return QString(str[n]);
    }
    QVariant methodCall(const QVariant& base,const QString& method,const QVariantList& args,bool active)
    {
        if(!active)return {};const auto str=ExecutionContext::text(base);const int n=static_cast<int>(args.size());
        if(temporalValue(base)){QString error;auto result=temporalMethod(base,method,args,error);if(!error.isEmpty())fail(error);return result;}
        if(method=="ToString"&&n==0)return str;
        if(method=="ToUpper"&&n==0)return str.toUpper();if(method=="ToLower"&&n==0)return str.toLower();if(method=="Trim"&&n==0)return str.trimmed();
        if(method=="UrlEncode"&&n==0)return QString::fromLatin1(QUrl::toPercentEncoding(str));if(method=="UrlDecode"&&n==0)return QUrl::fromPercentEncoding(str.toUtf8());
        if(method=="Contains"&&n==1){if(base.metaType().id()==QMetaType::QVariantList)return base.toList().contains(args[0]);return str.contains(ExecutionContext::text(args[0]));}
        if(method=="ContainsKey"&&n==1)return base.toMap().contains(args[0].toString());
        if(method=="StartsWith"&&n==1)return str.startsWith(args[0].toString());if(method=="EndsWith"&&n==1)return str.endsWith(args[0].toString());
        if(method=="Replace"&&n==2){auto text=str;return text.replace(args[0].toString(),args[1].toString());}
        if(method=="Split"&&n==1){QVariantList list;for(const auto& part:str.split(args[0].toString()))list.append(part);return list;}
        if(method=="Substring"&&(n==1||n==2)){
            const auto start=number(args[0],true);const auto length=n==2?number(args[1],true):str.size()-start;
            if(start<0||length<0||start+length>str.size()||std::floor(start)!=start||std::floor(length)!=length){fail(QStringLiteral("Substring 范围无效。"));return {};}
            return str.mid(static_cast<int>(start),static_cast<int>(length));
        }
        fail(QStringLiteral("不支持的方法或参数：%1。").arg(method));return {};
    }
    QVariant staticCall(const QString& owner,const QString& method,const QVariantList& args,bool active)
    {
        if(!active)return {};const int n=static_cast<int>(args.size());
        if(owner=="String"||owner=="string"){
            if(method=="IsNullOrEmpty"&&n==1)return args[0].isNull()||args[0].toString().isEmpty();
            if(method=="IsNullOrWhiteSpace"&&n==1)return args[0].isNull()||args[0].toString().trimmed().isEmpty();
        }
        if(owner=="Convert"&&n==1){
            if(method=="ToString")return ExecutionContext::text(args[0]);
            if(method=="ToDouble")return number(args[0],true);
            if(method=="ToInt32"){const auto value=number(args[0],true);if(value<std::numeric_limits<int>::min()||value>std::numeric_limits<int>::max()){fail(QStringLiteral("整数溢出。"));return {};}return static_cast<int>(std::round(value));}
        }
        if(owner=="Math"){
            if(method=="Abs"&&n==1)return std::abs(number(args[0],true));if(method=="Round"&&n==1)return std::round(number(args[0],true));
            if(method=="Floor"&&n==1)return std::floor(number(args[0],true));if(method=="Ceiling"&&n==1)return std::ceil(number(args[0],true));
            if(method=="Min"&&n==2)return std::min(number(args[0],true),number(args[1],true));if(method=="Max"&&n==2)return std::max(number(args[0],true),number(args[1],true));
        }
        fail(QStringLiteral("不支持的函数：%1.%2。").arg(owner,method));return {};
    }
    QString source_,token_,error_;QVariant literal_;const QVariantMap& variables_;qsizetype position_=0;int depth_=0,unaryDepth_=0;bool identifier_=false;
};
}
QString ExecutionContext::text(const QVariant& value)
{
    if(value.metaType().id()==QMetaType::QDateTime)return dateTimeText(value.toDateTime());
    if(value.metaType()==QMetaType::fromType<DateDuration>())return durationText(value.value<DateDuration>());
    if(value.metaType().id()==QMetaType::Bool)return value.toBool()?QStringLiteral("true"):QStringLiteral("false");
    if(value.metaType().id()==QMetaType::QVariantList)return QString::fromUtf8(QJsonDocument(QJsonArray::fromVariantList(value.toList())).toJson(QJsonDocument::Compact));
    if(value.metaType().id()==QMetaType::QVariantMap)return QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(value.toMap())).toJson(QJsonDocument::Compact));
    return value.toString();
}
bool ExecutionContext::boolean(const QVariant& value,bool& result)
{
    if(value.metaType().id()==QMetaType::Bool){result=value.toBool();return true;}
    const auto str=value.toString().trimmed();if(str=="true"||str=="1"){result=true;return true;}if(str=="false"||str=="0"){result=false;return true;}return false;
}
bool ExecutionContext::evaluate(const QString& input,QVariant& value,QString& error) const
{
    auto source=input.trimmed();if(source.startsWith("$="))source.remove(0,2);
    if(source.size()>65536){error=QStringLiteral("表达式超过 64KB。");return false;}
    return Expression(source,values_).run(value,error);
}
bool ExecutionContext::resolve(const QString& input,QVariant& value,QString& error) const
{
    error.clear();
    if(input.startsWith("$="))return evaluate(input,value,error);
    if(input.startsWith("$$")){
        static const QRegularExpression placeholder(QStringLiteral("\\{([^{}]+)\\}"));
        const auto interpolate=[&](const QString& source,QString& output){
        qsizetype start=0;auto matches=placeholder.globalMatch(source);
        while(matches.hasNext()){
            const auto match=matches.next();output+=source.mid(start,match.capturedStart()-start);const auto key=match.captured(1);QVariant part;
            if(key=="[cliptext]")part=QApplication::clipboard()->text();
            else if(key.startsWith(QStringLiteral("vault:"))){
                QString secret;
                if(!CredentialVault::resolveActiveSecret(key.mid(6),secret,error))return false;
                part=secret;
            }
            else if(key!=key.trimmed()){output+=match.captured();start=match.capturedEnd();continue;}
            else {
                auto expression=key;
                expression.replace(QRegularExpression(QStringLiteral("\\.(\\d+)(?=\\.|\\[|$)")),"[\\1]");
                if(expression.endsWith('='))expression.chop(1);
                if(!evaluate(expression,part,error))return false;
            }
            output+=text(part);start=match.capturedEnd();
        }
        output+=source.mid(start);
        return true;
        };
        QString output;if(!interpolate(input.mid(2),output))return false;
        if(output.startsWith("$$")||output.startsWith("$=")){
            // The manual permits one extra interpolation/evaluation pass.
            if(output.startsWith("$="))return evaluate(output,value,error);
            QString result;if(!interpolate(output.mid(2),result))return false;value=result;return true;
        }
        value=output;return true;
    }
    if(input.startsWith("json:")){
        const auto doc=QJsonDocument::fromJson(input.mid(5).toUtf8());
        if(doc.isNull()){error=QStringLiteral("JSON 值无效。");return false;}value=doc.toVariant();return true;
    }
    if(values_.contains(input)){value=values_.value(input);return true;}
    if(input.startsWith(QStringLiteral("{vault:"))&&input.endsWith(QLatin1Char('}'))&&input.size()>8){
        QString secret;
        if(!CredentialVault::resolveActiveSecret(input.mid(7,input.size()-8),secret,error))return false;
        value=secret;return true;
    }
    if(input.startsWith('{')&&input.endsWith('}')&&!input.mid(1,input.size()-2).contains('{'))return evaluate(input,value,error);
    value=input;return true;
}
bool ExecutionContext::initialize(const QVector<Variable>& variables,QString& error)
{
    ExecutionContext next;
    for(const auto& variable:variables){
        if(!validVariableName(variable.name)||next.types_.contains(variable.name)){error=QStringLiteral("变量名无效或重复：%1").arg(variable.name);return false;}
        next.types_.insert(variable.name,variable.type);
        QVariant initial=variable.initial;
        if(variable.initial.startsWith("$=")||variable.initial.startsWith("$$")){
            if(!next.resolve(variable.initial,initial,error)){error=QStringLiteral("变量 %1 默认值：%2").arg(variable.name,error);return false;}
        }else if(variable.type==VariableType::DateTime){
            const auto raw=variable.initial.trimmed();bool numeric=false;const auto days=raw.isEmpty()?0:raw.toDouble(&numeric);if(raw.isEmpty())numeric=true;
            if(numeric){QString message;initial=temporalMethod(QDateTime::currentDateTime(),"AddDays",{days},message);if(!message.isEmpty()){error=QStringLiteral("变量 %1 默认值：%2").arg(variable.name,message);return false;}}
        }else if((variable.type==VariableType::List || variable.type==VariableType::Dictionary) && !variable.initial.startsWith("json:")){
            if(!parseCollectionText(variable.type,variable.initial,initial,error))return false;
        }else if(variable.initial.startsWith("json:")){if(!next.resolve(variable.initial,initial,error))return false;}
        if(!next.assign(variable.name,initial,error))return false;
    }*this=std::move(next);error.clear();return true;
}
bool ExecutionContext::applyActionParameters(const QString& parameters,QString& error,bool writeVariables)
{
    auto next=*this;
    const QString inputName=QStringLiteral("quicker_in_param");
    if(next.types_.contains(inputName)&&next.types_.value(inputName)!=VariableType::Text){
        error=QStringLiteral("动作参数变量 quicker_in_param 必须为文本类型。");return false;
    }
    next.types_.insert(inputName,VariableType::Text);
    next.values_.insert(inputName,parameters);
    if(writeVariables){
        const auto decode=[](QString value){return QUrl::fromPercentEncoding(value.toUtf8().replace('+',' '));};
        const auto decoded=parameters.trimmed().startsWith('{')?parameters:decode(parameters);
        QVariantMap inputs;bool enabled=false;
        if(decoded.trimmed().startsWith('{')){
            const auto json=QJsonDocument::fromJson(decoded.toUtf8());
            if(json.isObject()){
                inputs=json.object().toVariantMap();
                const auto flag=inputs.value("write_to_vars");
                enabled=flag.metaType().id()==QMetaType::Bool&&flag.toBool();
            }
        }else{
            const QUrlQuery query(parameters);
            for(const auto& item:query.queryItems(QUrl::FullyEncoded))inputs.insert(decode(item.first),decode(item.second));
            enabled=inputs.value("write_to_vars").toString().compare("true",Qt::CaseInsensitive)==0;
        }
        if(enabled)for(auto it=inputs.cbegin();it!=inputs.cend();++it){
            if(it.key()==inputName||it.key()=="write_to_vars"||!next.types_.contains(it.key()))continue;
            if(!next.assign(it.key(),it.value(),error))return false;
        }
    }
    *this=std::move(next);error.clear();return true;
}
bool ExecutionContext::executeAssignment(const Step& step,QString& error)
{
    // Stage all outputs together so a failed status conversion cannot leak a new value.
    auto next=*this;
    QVariant value;
    bool ok=resolve(step.value,value,error);
    const auto type=types_.value(step.output);
    if(ok && value.metaType().id()==QMetaType::QString &&
       (type==VariableType::List || type==VariableType::Dictionary)){
        ok=parseCollectionText(type,value.toString(),value,error);
    }
    if(ok)ok=next.assign(step.output,value,error);
    if(!ok && step.parameters.value("stopIfFail","true")=="true")return false;
    const auto reason=error;
    const auto success=step.parameters.value("isSuccess");
    const auto message=step.parameters.value("errorMessage");
    if(!success.isEmpty() && !next.assign(success,ok,error))return false;
    if(!message.isEmpty() && !next.assign(message,reason,error))return false;
    *this=std::move(next);
    error.clear();
    return true;
}

bool ExecutionContext::bindInput(const QString& name,const ExecutionContext& caller,
                                 const QString& input,QString& error)
{
    QVariant value;
    if(!caller.resolve(input,value,error) || !assign(name,value,error))return false;
    if(!collections_.contains(name))return true;

    // Only a direct reference shares the caller's object. A literal, projection
    // or computed expression can produce the same value without being an alias.
    auto source=input;
    if(source.startsWith("$="))source=source.mid(2).trimmed();
    while((source.startsWith('{') && source.endsWith('}')) ||
          (source.startsWith('(') && source.endsWith(')')))
        source=source.mid(1,source.size()-2).trimmed();
    if(const auto id=caller.collections_.value(source))collections_.insert(name,id);
    return true;
}

bool ExecutionContext::mutateCollection(const QString& name,const QVariant& value,QString& error)
{
    const auto id=collections_.value(name);
    if(!id || value.typeId()!=values_.value(name).typeId()){
        error=QStringLiteral("变量 %1 的集合类型不匹配。").arg(name);
        return false;
    }
    applyMutations({{id,value}});
    error.clear();
    return true;
}

void ExecutionContext::applyMutations(const Mutations& changes)
{
    if(changes.isEmpty())return;
    for(auto it=collections_.cbegin();it!=collections_.cend();++it){
        const auto update=changes.constFind(it.value());
        if(update==changes.cend())continue;
        values_.insert(it.key(),update.value());
        assigned_.insert(it.key());
        mutations_.insert(update.key(),update.value());
    }
}

void ExecutionContext::refreshCollections(const ExecutionContext& source)
{
    if(collections_.isEmpty() || source.collections_.isEmpty())return;
    Mutations latest;
    for(auto it=source.collections_.cbegin();it!=source.collections_.cend();++it)
        latest.insert(it.value(),source.values_.value(it.key()));
    for(auto it=collections_.cbegin();it!=collections_.cend();++it)
        if(latest.contains(it.value()))values_.insert(it.key(),latest.value(it.value()));
}

void ExecutionContext::collectChanges(Changes& changes) const
{
    for(auto it=mutations_.cbegin();it!=mutations_.cend();++it)
        changes.mutations.insert(it.key(),it.value());
    for(const auto& name:assigned_){
        // A branch may replace a collection and then mutate its new local copy.
        if(!mutations_.contains(collections_.value(name)) || changes.replacements.contains(name))
            changes.replacements.insert(name,values_.value(name));
    }
}

bool ExecutionContext::applyChanges(const Changes& changes,QString& error)
{
    applyMutations(changes.mutations);
    for(auto it=changes.replacements.cbegin();it!=changes.replacements.cend();++it)
        if(!assign(it.key(),it.value(),error))return false;
    return true;
}

bool ExecutionContext::assign(const QString& name,const QVariant& input,QString& error)
{
    if(!types_.contains(name)){error=QStringLiteral("输出变量未定义：%1").arg(name);return false;}
    QVariant value=input;bool ok=true;
    const auto type=types_.value(name);const bool collection=input.metaType().id()==QMetaType::QVariantList||input.metaType().id()==QMetaType::QVariantMap;
    if((collection||temporalValue(input))&&(type==VariableType::Number||type==VariableType::Integer||type==VariableType::Boolean)){
        error=QStringLiteral("变量 %1 的值无法转换为%2。").arg(name,variableTypeLabel(type));return false;
    }
    switch(types_.value(name)){
    case VariableType::Text:value=text(input);break;
    case VariableType::Number:{const auto n=input.toString().isEmpty()?0:input.toDouble(&ok);if(!std::isfinite(n))ok=false;value=n;break;}
    case VariableType::Integer:{const auto n=input.toString().isEmpty()?0:input.toDouble(&ok);if(!std::isfinite(n)||std::floor(n)!=n||n<-9007199254740991.0||n>9007199254740991.0)ok=false;if(ok)value=static_cast<qlonglong>(n);break;}
    case VariableType::Boolean:{bool b=false;if(input.toString().isEmpty())b=false;else ok=boolean(input,b);value=b;break;}
    case VariableType::List:ok=input.metaType().id()==QMetaType::QVariantList;break;
    case VariableType::Dictionary:ok=input.metaType().id()==QMetaType::QVariantMap;break;
    case VariableType::Object:break;
    case VariableType::DateTime:{QDateTime date;ok=dateTimeValue(input,date);value=date;break;}
    }
    if(!ok){error=QStringLiteral("变量 %1 的值无法转换为%2。").arg(name,variableTypeLabel(types_.value(name)));return false;}
    // IDs are process-local and never serialized. The contents remain ordinary
    // Qt values so workers and failed output conversions cannot leak a write.
    if(value.typeId()==QMetaType::QVariantList || value.typeId()==QMetaType::QVariantMap){
        static std::atomic<quint64> sequence{1};
        collections_.insert(name,sequence.fetch_add(1,std::memory_order_relaxed));
    }else collections_.remove(name);
    values_.insert(name,value);assigned_.insert(name);error.clear();return true;
}
} // namespace ap
