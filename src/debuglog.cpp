#include "debuglog.h"
#include "datamodules.h"
#include <QCoreApplication>
#include <QSaveFile>
#include <QSysInfo>
#include <algorithm>

namespace ap {
namespace {
QString table(const QMap<QString,QString>& values)
{
    QString result="<table><tbody>";
    for(auto it=values.cbegin();it!=values.cend();++it)
        result+="<tr><th>"+it.key().toHtmlEscaped()+"</th><td><pre>"+it.value().toHtmlEscaped()+"</pre></td></tr>";
    return result+"</tbody></table>";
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
int DebugLog::beginStep(const Step& step,const ExecutionContext& context,const QString& location,const QString& scope,int depth)
{
    if(!enabled_)return -1;
    if(records_.size()>=2000||remainingCharacters_<=0){truncated_=true;return -1;}
    DebugRecord record;record.location=bounded(location);record.scope=bounded(scope);record.depth=depth;
    record.module=stepTypeLabel(step.type);record.startedMs=clock_.elapsed();record.status="running";record.before=snapshot(context);
    const auto input=[&](const QString& key,const QString& raw,bool resolve=true){
        if(record.inputs.size()>=128||remainingCharacters_<=0){truncated_=true;return;}
        QVariant value;QString error;
        const auto rendered=!resolve?raw:context.resolve(raw,value,error)?ExecutionContext::text(value):QStringLiteral("[解析失败] ")+error;
        record.inputs.insert(bounded(key),bounded(raw+QStringLiteral("\n→ ")+rendered));
    };
    if(isDataModule(step.type)){
        for(const auto& field:dataModuleFields(step.type)){
            const auto raw=step.parameters.value(field.key,field.initial);
            if (step.type == StepType::WebSocketClient &&
                (field.key == "credentials" || field.key == "cookies" || field.key == "headers")) {
                if (!raw.isEmpty()) record.inputs.insert(field.label, QStringLiteral("[已隐藏]"));
                continue;
            }
            if(field.kind!=ModuleFieldKind::Output)input(field.label,raw,field.kind!=ModuleFieldKind::Choice && field.kind!=ModuleFieldKind::Subprogram);
        }
    }else{
        input(QStringLiteral("值 / 表达式"),step.value,step.type!=StepType::Comment&&step.type!=StepType::CallSubprogram);
        if(!step.arguments.isEmpty())input(QStringLiteral("参数"),step.arguments);
        if(!step.workingDirectory.isEmpty())input(QStringLiteral("工作目录 / 计数起点"),step.workingDirectory);
        for(auto it=step.inputs.cbegin();it!=step.inputs.cend();++it)input(QStringLiteral("输入：")+it.key(),it.value());
        for(auto it=step.parameters.cbegin();it!=step.parameters.cend();++it)input(it.key(),it.value(),false);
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
    QString result=QStringLiteral("<!doctype html><html lang=\"zh-CN\"><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width\"><title>ActionPanel 调试日志</title>")
        +QStringLiteral("<style>body{font:15px 'Segoe UI',sans-serif;margin:24px;background:#f5f5f5;color:#222}details,header{background:white;padding:12px;margin:8px 0;border:1px solid #ddd;border-radius:5px}summary{cursor:pointer}table{border-collapse:collapse;width:100%;table-layout:fixed}th,td{padding:6px;border:1px solid #ddd;text-align:left;vertical-align:top;overflow-wrap:anywhere}th{width:24%}pre{white-space:pre-wrap;margin:0;overflow-wrap:anywhere}.error,.cancelled{border-left:5px solid #b62626}.ignored{border-left:5px solid #bd7500}.ok{border-left:5px solid #218248}button,input{padding:6px;margin:4px}small{color:#555}</style>")
        +QStringLiteral("<header><h1>ActionPanel 调试日志</h1><h2>")+title_.toHtmlEscaped()+"</h2>";
    result+=table({{QStringLiteral("动作 ID"),actionId_},{QStringLiteral("开始时间"),started_.toString(Qt::ISODateWithMs)},
        {QStringLiteral("系统"),QSysInfo::prettyProductName()},{QStringLiteral("版本"),QCoreApplication::applicationVersion()},
        {QStringLiteral("结果"),success_?QStringLiteral("成功"):QStringLiteral("未完成")},{QStringLiteral("消息"),message_},
        {QStringLiteral("返回值"),result_},{QStringLiteral("总耗时 (ms)"),QString::number(durationMs_)}});
    result+=QStringLiteral("<p>输入显示原文与解析值；变量显示每步前后快照。容器包含子步骤耗时，耗时包含暂停，后续延迟另行等待。</p>");
    if(truncated_)result+=QStringLiteral("<p>日志达到容量限制，部分记录或内容已截断。</p>");
    result+=QStringLiteral("<button onclick=\"document.querySelectorAll('details').forEach(d=>d.open=true)\">全部展开</button><button onclick=\"document.querySelectorAll('details').forEach(d=>d.open=false)\">全部折叠</button><label>筛选 <input oninput=\"const q=this.value.toLowerCase();document.querySelectorAll('details').forEach(d=>d.hidden=!d.textContent.toLowerCase().includes(q))\"></label></header>");
    for(const auto& record:records_){
        result+="<details open class=\""+record.status+"\"><summary><small>+"+QString::number(record.startedMs)+" ms · "+QString::number(record.durationMs)+" ms</small> · "+record.location.toHtmlEscaped()+" · "+record.module.toHtmlEscaped()+" · "+record.status+"</summary>";
        if(!record.message.isEmpty())result+="<p>"+record.message.toHtmlEscaped()+"</p>";
        result+=QStringLiteral("<h3>[in] 输入</h3>")+table(record.inputs)+QStringLiteral("<h3>执行前变量</h3>")+table(record.before)
            +QStringLiteral("<h3>[out] 执行后变量</h3>")+table(record.after)+"</details>";
    }
    return result+"</html>";
}
bool DebugLog::save(const QString& path,QString& error) const
{
    error.clear();if(!enabled_){error=QStringLiteral("本次运行未开启调试记录。");return false;}
    QSaveFile file(path);if(!file.open(QIODevice::WriteOnly)){error=file.errorString();return false;}
    const auto bytes=html().toUtf8();if(file.write(bytes)!=bytes.size()||!file.commit()){error=file.errorString();return false;}return true;
}
} // namespace ap
