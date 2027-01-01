#include "debuglog.h"
#include "datamodules.h"
#include "stepdescription.h"
#include "appversion.h"
#include <QFile>
#include <QSaveFile>
#include <QSysInfo>
#include <algorithm>

static void initializeLogResources() { Q_INIT_RESOURCE(debuglog); }

namespace ap {
namespace {
QString table(const QMap<QString,QString>& values)
{
    QString result="<table><tbody>";
    for(auto it=values.cbegin();it!=values.cend();++it)
        result+="<tr><th>"+it.key().toHtmlEscaped()+"</th><td><pre>"+it.value().toHtmlEscaped()+"</pre></td></tr>";
    return result+"</tbody></table>";
}
QString asset(const QString& filename)
{
    static const auto initialized=[] { initializeLogResources();return true; }();
    Q_UNUSED(initialized)
    QFile file(QStringLiteral(":/debuglog/")+filename);
    return file.open(QIODevice::ReadOnly)?QString::fromUtf8(file.readAll()):QString();
}

QString stepNumber(const DebugRecord& record)
{
    const auto root=record.scope.isEmpty()?QStringLiteral("主程序/"):QStringLiteral("子程序/")+record.scope+'/';
    auto number=record.location;
    if(number.startsWith(root))number.remove(0,root.size());
    number.replace(QStringLiteral("/如果/"),"/T/").replace(QStringLiteral("/否则/"),"/F/");
    return number.replace('/','.');
}

QString statusLabel(const QString& status)
{
    if(status=="ok")return {};
    if(status=="error")return QStringLiteral("失败");
    if(status=="ignored")return QStringLiteral("已忽略错误");
    if(status=="stopped")return QStringLiteral("已停止");
    if(status=="cancelled")return QStringLiteral("已取消");
    if(status=="running")return QStringLiteral("执行中");
    return status.toHtmlEscaped();
}

QString groupLabel(const DebugRecord& parent,const DebugRecord& first)
{
    if(first.iteration>=0)return QStringLiteral("第 %1 次循环").arg(first.iteration+1);
    if(isConditional(parent.type)){
        const auto branch=first.location.mid(parent.location.size());
        return branch.startsWith(QStringLiteral("/否则/"))?QStringLiteral("执行 False 分支"):QStringLiteral("执行 True 分支");
    }
    if(parent.type==StepType::CallSubprogram)return QStringLiteral("子程序：")+first.scope.toHtmlEscaped();
    return QStringLiteral("执行步骤组");
}

void appendStep(QString& result,const DebugRecord& record)
{
    const auto location=record.location.toHtmlEscaped();
    const auto state=record.status.toHtmlEscaped();
    result+="<details open class=\"step\" data-location=\""+location+"\"><summary title=\""+location+
            QStringLiteral("\"><span class=\"rail\" title=\"双击折叠此步骤\"></span><time title=\"从动作启动开始的毫秒数\">")+
            QString::number(record.startedMs)+"</time> <span class=\"number\">"+stepNumber(record).toHtmlEscaped()+
            "</span> <strong>"+record.module.toHtmlEscaped()+"</strong> "+record.summary.toHtmlEscaped();
    if(record.status!="ok")result+=" <b class=\""+state+"\">"+statusLabel(record.status)+"</b>";
    result+="<span class=\"elapsed\">"+QString::number(record.durationMs)+" ms</span></summary><div class=\"info\">";
    if(!record.message.isEmpty())result+="<div class=\"message "+state+"\">"+record.message.toHtmlEscaped()+"</div>";
    for(auto it=record.inputs.cbegin();it!=record.inputs.cend();++it)
        result+="<div class=\"line\">[in] "+it.key().toHtmlEscaped()+" <pre>"+it.value().toHtmlEscaped()+"</pre></div>";
    if(!record.before.isEmpty()||!record.after.isEmpty()){
        result+=QStringLiteral("<details class=\"snapshots\"><summary>执行前后变量</summary>执行前变量")+
                table(record.before)+QStringLiteral("[out] 执行后变量")+table(record.after)+"</details>";
    }
    result+="</div>";
}

// Records are in execution order. Each stack frame owns the following deeper
// records, including subprograms whose location starts at a different root.
void appendBranch(QString& result,const QVector<DebugRecord>& records,qsizetype& cursor)
{
    const auto depth=records[cursor].depth;
    const auto iteration=records[cursor].iteration;
    result+="<div class=\"branch\">";
    while(cursor<records.size() && records[cursor].depth==depth && records[cursor].iteration==iteration){
        const auto& step=records[cursor++];
        appendStep(result,step);
        while(cursor<records.size() && records[cursor].depth>depth){
            const auto& child=records[cursor];
            result+="<div class=\"group\"><time>"+QString::number(child.startedMs)+"</time> "+groupLabel(step,child)+"</div>";
            appendBranch(result,records,cursor);
        }
        result+="</details>";
    }
    result+="</div>";
}
}
void DebugLog::beginRun(const Action& action,bool enabled)
{
    enabled_=enabled;truncated_=false;success_=false;records_.clear();remainingCharacters_=4*1024*1024;
    message_.clear();result_.clear();durationMs_=0;actionId_.clear();title_.clear();
    if(!enabled)return;
    actionId_=bounded(action.id);title_=bounded(action.title);started_=QDateTime::currentDateTime();clock_.start();
}
QString DebugLog::bounded(const QString& value)
{
    constexpr qsizetype maxValue=2048;
    const auto count=std::min({value.size(),maxValue,remainingCharacters_});remainingCharacters_-=count;
    if(count<value.size()){truncated_=true;return value.left(count)+QStringLiteral("…[已截断]");}
    return value;
}
QMap<QString,QString> DebugLog::snapshot(const ExecutionContext& context)
{
    QMap<QString,QString> result;
    int count=0;
    for(auto it=context.values().cbegin();it!=context.values().cend();++it){
        if(++count>128||remainingCharacters_<=0){truncated_=true;break;}
        result.insert(bounded(it.key()),bounded(ExecutionContext::text(it.value())));
    }
    return result;
}
int DebugLog::beginStep(const Step& step,const ExecutionContext& context,const QString& location,const QString& scope,int depth,qint64 iteration)
{
    if(!enabled_)return -1;
    if(records_.size()>=2000||remainingCharacters_<=0){truncated_=true;return -1;}
    DebugRecord record;record.location=bounded(location);record.scope=bounded(scope);record.depth=depth;
    record.type=step.type;record.iteration=iteration;
    const auto note=step.parameters.value("note").trimmed();
    const auto summary=note.isEmpty()?describeStep(step).detail:note;
    record.summary=bounded(summary.simplified().left(140));
    record.module=stepTypeLabel(step.type);record.startedMs=clock_.elapsed();record.status="running";record.before=snapshot(context);
    const auto input=[&](const QString& key,const QString& raw,bool resolve=true){
        if(record.inputs.size()>=128||remainingCharacters_<=0){truncated_=true;return;}
        QVariant value;QString error;
        const auto rendered=!resolve?raw:context.resolve(raw,value,error)?ExecutionContext::text(value):QStringLiteral("[解析失败] ")+error;
        record.inputs.insert(bounded(key),bounded(raw==rendered?raw:raw+QStringLiteral("\n→ ")+rendered));
    };
    if(isDataModule(step.type)){
        for(const auto& field:dataModuleFields(step.type)){
            const auto raw=step.parameters.value(field.key,field.initial);
            if(field.key=="note" && raw==record.summary)continue;
            if (step.type == StepType::WebSocketClient &&
                (field.key == "credentials" || field.key == "cookies" || field.key == "headers")) {
                if (!raw.isEmpty()) record.inputs.insert(field.label, QStringLiteral("[已隐藏]"));
                continue;
            }
            if(field.kind!=ModuleFieldKind::Output)input(field.label,raw,field.kind!=ModuleFieldKind::Choice && field.kind!=ModuleFieldKind::Subprogram);
        }
    }else{
        if(!step.value.isEmpty() && (step.type!=StepType::Comment || step.value!=record.summary))
            input(QStringLiteral("值 / 表达式"),step.value,step.type!=StepType::Comment&&step.type!=StepType::CallSubprogram);
        if(!step.arguments.isEmpty())input(QStringLiteral("参数"),step.arguments);
        if(!step.workingDirectory.isEmpty())input(QStringLiteral("工作目录 / 计数起点"),step.workingDirectory);
        for(auto it=step.inputs.cbegin();it!=step.inputs.cend();++it)input(QStringLiteral("输入：")+it.key(),it.value());
        for(auto it=step.parameters.cbegin();it!=step.parameters.cend();++it){
            if(it.key()=="note" && it.value()==record.summary)continue;
            input(it.key(),it.value(),false);
        }
    }
    records_.append(std::move(record));return static_cast<int>(records_.size()-1);
}
void DebugLog::endStep(int id,const ExecutionContext& context,const QString& status,const QString& message)
{
    if(id<0||id>=records_.size()||records_[id].status!="running")return;
    auto& record=records_[id];record.durationMs=clock_.elapsed()-record.startedMs;record.status=status;
    record.message=bounded(message);record.after=snapshot(context);
}
void DebugLog::endRun(bool success,const QString& message,const QString& result)
{
    if(!enabled_)return;success_=success;message_=bounded(message);result_=bounded(result);durationMs_=clock_.elapsed();
}
QString DebugLog::html() const
{
    if(!enabled_)return {};
    const auto time=started_.toString("yyyy-MM-dd HH:mm:ss.zzz");
    const auto title=title_.toHtmlEscaped()+" "+time;
    QString result=QStringLiteral(R"html(<!doctype html><html lang="zh-CN"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; base-uri 'none'; form-action 'none'">
<title>)html")+title+"</title><style>"+asset("debuglog.css")+"</style></head><body>";
    result+=QStringLiteral(R"html(<header><nav aria-label="步骤显示">
<button id="collapse" type="button">折叠全部</button><button id="expand" type="button">展开全部</button>
<label>筛选 <input type="search" id="filter" autocomplete="off"></label>
<span id="count" role="status"></span></nav><div>)html");
    result+=QSysInfo::prettyProductName().toHtmlEscaped()+" &nbsp; ActionPanel-"+QStringLiteral(ACTIONPANEL_VERSION_STRING)+
            QStringLiteral(" &nbsp; 动作ID：")+actionId_.toHtmlEscaped()+
            QStringLiteral("</div><div id=\"path\"></div><div>开始执行动作：")+title+"</div></header><main>";
    qsizetype cursor=0;
    while(cursor<records_.size())appendBranch(result,records_,cursor);
    result+="</main><footer>";
    if(truncated_)result+=QStringLiteral("<div class=\"warning\">日志达到容量限制，部分记录或内容已截断。</div>");
    result+=QStringLiteral("动作结束 &nbsp; 总耗时 ")+QString::number(durationMs_)+" ms &nbsp; "+
            (success_?QStringLiteral("成功"):QStringLiteral("<b class=\"error\">未完成</b>"));
    if(!message_.isEmpty())result+="<div class=\"message\">"+message_.toHtmlEscaped()+"</div>";
    if(!result_.isEmpty())result+=QStringLiteral("<div>返回值：<pre>")+result_.toHtmlEscaped()+"</pre></div>";
    return result+"</footer><script>"+asset("debuglog.js")+"</script></body></html>";
}
bool DebugLog::save(const QString& path,QString& error) const
{
    error.clear();if(!enabled_){error=QStringLiteral("本次运行未开启调试记录。");return false;}
    QSaveFile file(path);if(!file.open(QIODevice::WriteOnly)){error=file.errorString();return false;}
    const auto bytes=html().toUtf8();if(file.write(bytes)!=bytes.size()||!file.commit()){error=file.errorString();return false;}return true;
}
} // namespace ap
