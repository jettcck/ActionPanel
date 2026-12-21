#include "datetimevalue.h"
#include <QLocale>
#include <QRegularExpression>
#include <QTimeZone>
#include <cmath>
#include <limits>

namespace ap {
namespace {
bool validDate(const QDateTime& value){return value.isValid()&&value.date().year()>=1&&value.date().year()<=9999;}
bool scaledMilliseconds(const QVariant& input,double scale,qint64& result)
{
    if(input.metaType().id()==QMetaType::Bool||input.metaType().id()==QMetaType::QVariantList||input.metaType().id()==QMetaType::QVariantMap)return false;
    bool ok=false;const double number=input.toDouble(&ok)*scale;
    // Keep conversion within the exactly representable integer range.
    if(!ok||!std::isfinite(number)||std::abs(number)>9007199254740991.0)return false;
    result=static_cast<qint64>(std::round(number));return true;
}
QString customDateText(const QDateTime& date,const QString& pattern,const QLocale& locale,QString& error)
{
    if(pattern.isEmpty())return dateTimeText(date);
    if(pattern=="o"||pattern=="O")return date.toString(Qt::ISODateWithMs);
    if(pattern=="s")return date.toString("yyyy-MM-dd'T'HH:mm:ss");
    if(pattern=="u")return date.toUTC().toString("yyyy-MM-dd HH:mm:ss'Z'");
    if(pattern=="d")return locale.toString(date.date(),QLocale::ShortFormat);
    if(pattern=="D")return locale.toString(date.date(),QLocale::LongFormat);
    if(pattern=="t")return locale.toString(date.time(),"HH:mm");
    if(pattern=="T")return date.toString("HH:mm:ss");
    if(pattern=="g")return locale.toString(date,QLocale::ShortFormat);
    if(pattern=="G")return dateTimeText(date);
    if(pattern=="f"||pattern=="F")return locale.toString(date.date(),QLocale::LongFormat)+' '+(pattern=="f"?date.toString("HH:mm"):date.toString("HH:mm:ss"));
    if(pattern=="m"||pattern=="M")return locale.toString(date.date(),"MMMM d");
    if(pattern=="y"||pattern=="Y")return locale.toString(date.date(),"yyyy MMMM");
    if(pattern=="r"||pattern=="R")return QLocale::c().toString(date.toUTC(),"ddd, dd MMM yyyy HH:mm:ss 'GMT'");
    if(pattern=="U")return locale.toString(date.toUTC(),QLocale::LongFormat);
    if(pattern.size()==1){error=QStringLiteral("不支持的日期格式：%1").arg(pattern);return {};}
    QString result;
    const auto padded=[](int number,int width){return QString::number(number).rightJustified(width,'0');};
    for(qsizetype i=0;i<pattern.size();){
        const auto c=pattern[i++];
        if(c=='\\'){if(i==pattern.size()){error=QStringLiteral("日期格式转义不完整。");return {};}result+=pattern[i++];continue;}
        if(c=='\''||c=='"'){
            bool closed=false;while(i<pattern.size()){auto ch=pattern[i++];if(ch==c){closed=true;break;}
                if(ch=='\\'&&i<pattern.size())ch=pattern[i++];result+=ch;}
            if(!closed){error=QStringLiteral("日期格式引号未闭合。");return {};}continue;
        }
        bool single=false;if(c=='%'){single=true;if(i==pattern.size()){error=QStringLiteral("日期格式 % 后缺少字段。");return {};} }
        const auto token=single?pattern[i++]:c;int count=1;
        if(!single)while(i<pattern.size()&&pattern[i]==token){++i;++count;}
        const auto d=date.date();const auto t=date.time();
        if(token=='y')result+=count<=2?padded(d.year()%100,count):padded(d.year(),count);
        else if(token=='M')result+=count<=2?padded(d.month(),count):locale.monthName(d.month(),count==3?QLocale::ShortFormat:QLocale::LongFormat);
        else if(token=='d')result+=count<=2?padded(d.day(),count):locale.dayName(d.dayOfWeek(),count==3?QLocale::ShortFormat:QLocale::LongFormat);
        else if(token=='H')result+=padded(t.hour(),count);
        else if(token=='h')result+=padded(t.hour()%12?t.hour()%12:12,count);
        else if(token=='m')result+=padded(t.minute(),count);
        else if(token=='s')result+=padded(t.second(),count);
        else if(token=='f'||token=='F'){
            if(count>7){error=QStringLiteral("日期小数秒最多七位。");return {};}
            auto fraction=(padded(t.msec(),3)+"0000").left(count);if(token=='F')while(fraction.endsWith('0'))fraction.chop(1);result+=fraction;
        }else if(token=='t'){const auto ampm=t.hour()<12?locale.amText():locale.pmText();result+=count==1?ampm.left(1):ampm;}
        else if(token=='z'){
            const int seconds=date.offsetFromUtc();const auto sign=seconds<0?QString("-"):QString("+");const int minutes=std::abs(seconds)/60;
            result+=sign+padded(minutes/60,count==1?1:2);if(count>=3)result+=":"+padded(minutes%60,2);
        }else if(token=='K'){
            if(date.timeSpec()==Qt::UTC)result+='Z';else {const int minutes=date.offsetFromUtc()/60;result+=(minutes<0?QString("-"):QString("+"))+padded(std::abs(minutes)/60,2)+":"+padded(std::abs(minutes)%60,2);}
        }else result+=QString(count,token);
    }return result;
}
QVariant failure(QString& error,const QString& message){error=message;return {};}
}
bool dateTimeValue(const QVariant& input,QDateTime& result)
{
    if(input.metaType().id()==QMetaType::QDateTime){result=input.toDateTime();return validDate(result);}
    if(input.metaType().id()==QMetaType::QDate){result=QDateTime(input.toDate(),QTime(0,0));return validDate(result);}
    if(input.metaType().id()!=QMetaType::QString)return false;
    const auto text=input.toString().trimmed();if(text.isEmpty())return false;
    result=QDateTime::fromString(text,Qt::ISODateWithMs);if(validDate(result))return true;
    for(const auto& pattern:{"yyyy-M-d H:m:s.zzz","yyyy-M-d H:m:s","yyyy-M-d H:m","yyyy-M-d","yyyy/M/d H:m:s","yyyy/M/d H:m","yyyy/M/d"}){
        result=QDateTime::fromString(text,pattern);if(validDate(result))return true;
    }return false;
}
QString formatDateTimeText(const QDateTime& value,const QString& format,const QString& culture,QString& error)
{
    const QLocale locale=culture.isEmpty()?QLocale():QLocale(culture);
    if(!culture.isEmpty()&&culture!="C"&&locale.language()==QLocale::C){error=QStringLiteral("日期语言文化无效：%1。").arg(culture);return {};}
    return customDateText(value,format,locale,error);
}
bool parseDateTimeText(const QString& text,const QString& format,const QString& culture,QDateTime& result,QString& error)
{
    const QLocale locale=culture.isEmpty()?QLocale():QLocale(culture);
    if(!culture.isEmpty()&&culture!="C"&&locale.language()==QLocale::C){error=QStringLiteral("日期语言文化无效：%1。").arg(culture);return false;}
    if(format.isEmpty()){
        if(dateTimeValue(text,result))return true;
        result=locale.toDateTime(text,QLocale::ShortFormat);if(validDate(result))return true;
        result=locale.toDateTime(text,QLocale::LongFormat);if(validDate(result))return true;
    }else {
        QString converted;bool quote=false;QChar delimiter;
        for(qsizetype i=0;i<format.size();){auto c=format[i++];
            if(c=='\''||c=='"'){if(quote&&delimiter==c)quote=false;else if(!quote){quote=true;delimiter=c;}converted+='\'';continue;}
            if(c=='\\'){if(i==format.size()){error=QStringLiteral("日期格式转义不完整。");return false;}converted+='\'';converted+=format[i++];converted+='\'';continue;}
            if(quote){converted+=c;continue;}
            if(c=='%'){if(i==format.size()){error=QStringLiteral("日期格式 % 后缺少字段。");return false;}c=format[i++];}
            int count=1;while(i<format.size()&&format[i]==c){++i;++count;}
            if(c=='f'||c=='F'){if(count>3){error=QStringLiteral("自定义日期解析的小数秒最多三位。");return false;}converted+=QString(count,'z');}
            else if(c=='t')converted+=count==1?"A":"AP";
            else if(c=='z'||c=='K'){error=QStringLiteral("带时区的日期请使用 ISO 日期格式并留空解析格式。");return false;}
            else converted+=QString(count,c);
        }
        if(quote){error=QStringLiteral("日期格式引号未闭合。");return false;}
        result=locale.toDateTime(text,converted);if(validDate(result))return true;
    }
    error=QStringLiteral("日期文本与格式不匹配。");return false;
}
QString dateTimeText(const QDateTime& value){return value.toString("yyyy-MM-dd HH:mm:ss");}
QString durationText(DateDuration value)
{
    const auto absolute=value.milliseconds<0?quint64(-(value.milliseconds+1))+1:quint64(value.milliseconds);
    const auto days=absolute/86400000;const auto time=absolute%86400000;
    auto result=(value.milliseconds<0?QString("-"):QString())+(days?QString::number(days)+'.':QString())+
        QString("%1:%2:%3").arg(time/3600000,2,10,QChar('0')).arg(time/60000%60,2,10,QChar('0')).arg(time/1000%60,2,10,QChar('0'));
    if(absolute%1000)result+='.'+QString::number(absolute%1000).rightJustified(3,'0');return result;
}
bool temporalValue(const QVariant& value){return value.metaType().id()==QMetaType::QDateTime||value.metaType()==QMetaType::fromType<DateDuration>();}
QVariant temporalProperty(const QVariant& value,const QString& member,QString& error)
{
    if(value.metaType()==QMetaType::fromType<DateDuration>()){
        const auto ms=value.value<DateDuration>().milliseconds;
        if(member=="TotalDays")return ms/86400000.0;if(member=="TotalHours")return ms/3600000.0;
        if(member=="TotalMinutes")return ms/60000.0;if(member=="TotalSeconds")return ms/1000.0;if(member=="TotalMilliseconds")return static_cast<double>(ms);
        if(member=="Days")return ms/86400000;if(member=="Hours")return ms/3600000%24;if(member=="Minutes")return ms/60000%60;
        if(member=="Seconds")return ms/1000%60;if(member=="Milliseconds")return ms%1000;
    }else{
        const auto date=value.toDateTime();const auto d=date.date();const auto t=date.time();
        if(member=="Year")return d.year();if(member=="Month")return d.month();if(member=="Day")return d.day();
        if(member=="Hour")return t.hour();if(member=="Minute")return t.minute();if(member=="Second")return t.second();if(member=="Millisecond")return t.msec();
        if(member=="DayOfYear")return d.dayOfYear();if(member=="DayOfWeek")return d.dayOfWeek()%7;
        if(member=="Date"){auto result=date;result.setTime(QTime(0,0));return result;}
        if(member=="TimeOfDay")return QVariant::fromValue(DateDuration{QTime(0,0).msecsTo(t)});
    }return failure(error,QStringLiteral("不支持的日期/时间间隔属性：%1。").arg(member));
}
QVariant temporalMethod(const QVariant& value,const QString& method,const QVariantList& args,QString& error)
{
    const auto count=args.size();
    if(value.metaType()==QMetaType::fromType<DateDuration>()){
        if(method=="ToString"&&count==0)return durationText(value.value<DateDuration>());
        return failure(error,QStringLiteral("不支持的时间间隔方法：%1。").arg(method));
    }
    auto date=value.toDateTime();
    if(method=="ToString"&&(count==0||count==1))return count?formatDateTimeText(date,args[0].toString(),{},error):dateTimeText(date);
    if(method=="ToUniversalTime"&&count==0)return date.toUTC();if(method=="ToLocalTime"&&count==0)return date.toLocalTime();
    if(count==1){
        if(method=="Add"&&args[0].metaType()==QMetaType::fromType<DateDuration>())date=date.addMSecs(args[0].value<DateDuration>().milliseconds);
        else if(method=="Subtract")return temporalBinary(value,args[0],"-",error);
        else if(method=="AddMonths"||method=="AddYears"){
            qint64 amount=0;if(!scaledMilliseconds(args[0],1,amount)||amount<std::numeric_limits<int>::min()||amount>std::numeric_limits<int>::max()||args[0].toDouble()!=amount)
                return failure(error,QStringLiteral("日期月份/年份需要范围内整数。"));
            date=method=="AddMonths"?date.addMonths(static_cast<int>(amount)):date.addYears(static_cast<int>(amount));
        }else {
            double scale=0;if(method=="AddDays")scale=86400000;else if(method=="AddHours")scale=3600000;else if(method=="AddMinutes")scale=60000;else if(method=="AddSeconds")scale=1000;else if(method=="AddMilliseconds")scale=1;
            if(!scale)return failure(error,QStringLiteral("不支持的日期方法：%1。").arg(method));
            qint64 amount=0;if(!scaledMilliseconds(args[0],scale,amount))return failure(error,QStringLiteral("日期增量无效或超出范围。"));date=date.addMSecs(amount);
        }
        if(validDate(date))return date;return failure(error,QStringLiteral("日期超出 1–9999 年范围。"));
    }return failure(error,QStringLiteral("不支持的日期方法或参数：%1。").arg(method));
}
QVariant temporalStatic(const QString& owner,const QString& member,const QVariantList& args,bool call,QString& error)
{
    if(owner=="TimeSpan"&&call&&args.size()==1){
        double scale=0;if(member=="FromDays")scale=86400000;else if(member=="FromHours")scale=3600000;else if(member=="FromMinutes")scale=60000;else if(member=="FromSeconds")scale=1000;else if(member=="FromMilliseconds")scale=1;
        qint64 ms=0;if(scale&&scaledMilliseconds(args[0],scale,ms))return QVariant::fromValue(DateDuration{ms});
    }
    if(owner=="DateTime"){
        if(!call){
            if(member=="Now")return QDateTime::currentDateTime();if(member=="UtcNow")return QDateTime::currentDateTimeUtc();
            if(member=="Today"){auto result=QDateTime::currentDateTime();result.setTime(QTime(0,0));return result;}
        }else if(member=="Parse"&&args.size()==1){QDateTime result;if(dateTimeValue(args[0],result))return result;return failure(error,QStringLiteral("日期文本无效。"));}
        else if(member=="new"&&(args.size()==3||args.size()==6||args.size()==7)){
            QVector<int> values;for(const auto& arg:args){qint64 number=0;if(!scaledMilliseconds(arg,1,number)||number<0||number>9999||arg.toDouble()!=number)return failure(error,QStringLiteral("日期构造参数无效。"));values.append(static_cast<int>(number));}
            QDateTime result(QDate(values[0],values[1],values[2]),args.size()==3?QTime(0,0):QTime(values[3],values[4],values[5],args.size()==7?values[6]:0));
            if(validDate(result))return result;return failure(error,QStringLiteral("日期构造参数超出范围。"));
        }
    }return failure(error,QStringLiteral("不支持的日期/时间间隔成员：%1.%2。").arg(owner,member));
}
QVariant temporalBinary(const QVariant& left,const QVariant& right,const QString& op,QString& error)
{
    const bool ld=left.metaType().id()==QMetaType::QDateTime,rd=right.metaType().id()==QMetaType::QDateTime;
    const bool ls=left.metaType()==QMetaType::fromType<DateDuration>(),rs=right.metaType()==QMetaType::fromType<DateDuration>();
    if((ld&&rd)||(ls&&rs)){
        const auto a=ld?left.toDateTime().toMSecsSinceEpoch():left.value<DateDuration>().milliseconds;
        const auto b=rd?right.toDateTime().toMSecsSinceEpoch():right.value<DateDuration>().milliseconds;
        if(op=="==")return a==b;if(op=="!=")return a!=b;if(op=="<")return a<b;if(op==">")return a>b;if(op=="<=")return a<=b;if(op==">=")return a>=b;
        if(op=="-"||(ls&&op=="+")){
            const long double result=static_cast<long double>(a)+(op=="+"?static_cast<long double>(b):-static_cast<long double>(b));
            if(std::abs(result)<=9007199254740991.0L)return QVariant::fromValue(DateDuration{static_cast<qint64>(result)});
        }
    }
    if((ld&&rs&&(op=="+"||op=="-"))||(ls&&rd&&op=="+")){
        const auto date=ld?left.toDateTime():right.toDateTime();const auto ms=ls?left.value<DateDuration>().milliseconds:right.value<DateDuration>().milliseconds;
        const auto result=date.addMSecs(op=="-"?-ms:ms);if(validDate(result))return result;
    }
    if((op=="=="||op=="!=")&&(left.isNull()||right.isNull()))return op=="!=";
    return failure(error,QStringLiteral("日期/时间间隔运算无效或超出范围：%1。").arg(op));
}
}
