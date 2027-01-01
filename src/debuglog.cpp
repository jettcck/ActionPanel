#include "debuglog.h"
#include "debuglocation.h"
#include "datamodules.h"
#include "stepdescription.h"
#include "appversion.h"
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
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

QString parameterValue(const QVariant& value)
{
    if(value.typeId()!=QMetaType::QVariantList)return ExecutionContext::text(value);
    const auto list=value.toList();
    if(list.isEmpty())return "[]";
    QString lines;
    for(qsizetype i=0;i<list.size();++i){
        if(i)lines+='\n';
        // Keep quotes, line escapes and nested types distinct on each indexed line.
        const auto json=QJsonDocument(QJsonArray{QJsonValue::fromVariant(list.at(i))}).toJson(QJsonDocument::Compact);
        lines+=QString::number(i)+": "+QString::fromUtf8(json.mid(1,json.size()-2));
        if(lines.size()>2048)break;
    }
    return lines;
}

QString valueLabel(StepType type)
{
    switch(type){
    case StepType::If:
    case StepType::IfOnly:return QStringLiteral("如果");
    case StepType::Repeat:return QStringLiteral("循环次数");
    case StepType::Each:return QStringLiteral("列表");
    case StepType::CallSubprogram:return QStringLiteral("子程序");
    case StepType::Return:return QStringLiteral("返回值");
    case StepType::Assign:return QStringLiteral("值");
    case StepType::OpenUrl:return QStringLiteral("网址");
    case StepType::OpenProgram:return QStringLiteral("程序");
    case StepType::OpenFile:return QStringLiteral("文件");
    case StepType::OpenFolder:return QStringLiteral("文件夹");
    case StepType::Wait:return QStringLiteral("等待时间");
    default:return QStringLiteral("值 / 表达式");
    }
}

QString parameterLabel(const QString& key)
{
    static const QMap<QString,QString> names{
        {"stopIfFail",QStringLiteral("失败后停止")},{"stopOnError",QStringLiteral("失败后停止")},
        {"ignoreErrors",QStringLiteral("忽略错误")},{"executionMode",QStringLiteral("执行方式")},
        {"skipDebugOutput",QStringLiteral("跳过调试输出")},{"useThreads",QStringLiteral("多线程")},
        {"independentContext",QStringLiteral("独立上下文")},{"markError",QStringLiteral("标记为出错")},
        {"operation",QStringLiteral("操作类型")},{"note",QStringLiteral("注释")}
    };
    return names.value(key,key);
}

void appendFields(QString& result,const DebugRecord& record)
{
    using Source=DebugInput::Source;
    for(const auto& field:record.inputs){
        result+="<div class=\"line\">[in] "+field.label.toHtmlEscaped()+" ";
        if(field.source==Source::Expression){
            const auto raw=field.raw.toHtmlEscaped();
            result+=QStringLiteral("<span class=\"source expression\" tabindex=\"0\" title=\"")+raw+
                    QStringLiteral("\">【值/表达式】</span>");
        }else if(field.source==Source::Variable){
            result+=QStringLiteral("<span class=\"source\">【变量 ")+field.raw.toHtmlEscaped()+QStringLiteral("】</span>");
        }else if(field.source==Source::Unset){
            result+=QStringLiteral("<span class=\"source\">【无输入】</span>");
        }
        result+=" <pre>"+field.value.toHtmlEscaped()+"</pre></div>";
    }
    for(const auto& output:record.outputs){
        if(!output.committed)continue;
        result+="<div class=\"line output\">[out] "+output.label.toHtmlEscaped()+"=&gt;"+output.variable.toHtmlEscaped()+
                " <pre>"+output.value.toHtmlEscaped()+"</pre></div>";
    }
}

void appendStep(QString& result,const DebugRecord& record)
{
    const auto location=record.location.toHtmlEscaped();
    const auto state=record.status.toHtmlEscaped();
    const auto number=stepNumber(record).toHtmlEscaped();
    const auto control=record.stepUri.isEmpty()?"<span class=\"number\">"+number+"</span>":
        QStringLiteral("<a class=\"number\" title=\"在编辑器中定位此步骤\" href=\"")+record.stepUri.toHtmlEscaped()+"\">"+number+"</a>";
    result+="<details open class=\"step\" data-location=\""+location+"\"><summary title=\""+location+
            QStringLiteral("\"><span class=\"rail\" title=\"双击折叠此步骤\"></span><time title=\"从动作启动开始的毫秒数\">")+
            QString::number(record.startedMs)+"</time> "+control+
            " <strong>"+record.module.toHtmlEscaped()+"</strong> "+record.summary.toHtmlEscaped();
    if(record.status!="ok")result+=" <b class=\""+state+"\">"+statusLabel(record.status)+"</b>";
    result+="<span class=\"elapsed\">"+QString::number(record.durationMs)+" ms</span></summary><div class=\"info\">";
    if(!record.message.isEmpty())result+="<div class=\"message "+state+"\">"+record.message.toHtmlEscaped()+"</div>";
    appendFields(result,record);
    if(!record.before.isEmpty()||!record.after.isEmpty()){
        result+=QStringLiteral("<details class=\"snapshots\"><summary>执行前后变量</summary>执行前变量")+
                table(record.before)+QStringLiteral("执行后变量")+table(record.after)+"</details>";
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
    profile_.clear();revisions_.clear();
    if(!enabled)return;
    actionId_=bounded(action.id);title_=bounded(action.title);started_=QDateTime::currentDateTime();clock_.start();
}
void DebugLog::setNavigation(const QString& profile,const Action& original)
{
    if(!enabled_ || profile.isEmpty() || original.id!=actionId_)return;
    profile_=profile;
    revisions_.insert(QString(),debugScopeRevision(original.steps));
    for(const auto& sub:original.subprograms)
        revisions_.insert(sub.name,debugScopeRevision(sub.steps));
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
    if(!profile_.isEmpty() && record.location==location && record.scope==scope){
        const auto uri=debugStepUri({profile_,actionId_,scope,location,revisions_.value(scope)});
        if(uri.size()<=remainingCharacters_){
            record.stepUri=uri;remainingCharacters_-=uri.size();
        }else truncated_=true;
    }
    record.type=step.type;record.iteration=iteration;
    const auto note=step.parameters.value("note").trimmed();
    const auto summary=note.isEmpty()?describeStep(step).detail:note;
    record.summary=bounded(summary.contains("{vault:")?QStringLiteral("[已隐藏]"):summary.simplified().left(140));
    record.module=stepTypeLabel(step.type);record.startedMs=clock_.elapsed();record.status="running";record.before=snapshot(context);
    using Source=DebugInput::Source;
    const auto output=[&](const QString& label,const QString& name){
        if(name.isEmpty())return;
        if(record.outputs.size()>=128||remainingCharacters_<=0){truncated_=true;return;}
        record.outputs.append({bounded(label),bounded(name),{},false});
    };
    const auto input=[&](const QString& label,const QString& raw,bool resolve=true,
                         bool supplied=true,bool hide=false){
        if(record.inputs.size()>=128||remainingCharacters_<=0){truncated_=true;return;}
        DebugInput item;
        item.label=bounded(label);
        if(hide || raw.contains("{vault:")){
            item.source=Source::Hidden;
            item.value=QStringLiteral("[已隐藏]");
        }else{
            auto name=raw;
            if(name.startsWith('{') && name.endsWith('}'))name=name.mid(1,name.size()-2);
            if(supplied){
                if(resolve && context.values().contains(name)){
                    item.source=Source::Variable;
                    item.raw=bounded(name);
                }else{
                    item.source=Source::Expression;
                    item.raw=bounded(raw);
                }
            }
            QVariant value;QString error;
            const auto rendered=!resolve?raw:context.resolve(raw,value,error)?parameterValue(value):QStringLiteral("[解析失败] ")+error;
            item.value=bounded(rendered);
        }
        record.inputs.append(std::move(item));
    };
    if(isDataModule(step.type)){
        for(const auto& field:dataModuleFields(step.type)){
            const auto raw=step.parameters.value(field.key,field.initial);
            if(step.type==StepType::StateStorage && !stateStorageFieldActive(step.parameters.value("operation","readAction"),
               field.key,step.parameters.value("prompt")=="true"))continue;
            if(step.type==StepType::RunAction){
                const auto mode=step.parameters.value("operation","run");
                if(!runActionFieldActive(mode,field.key,step.parameters.value("wait")!="false"))continue;
            }
            if(field.kind==ModuleFieldKind::Output){output(field.label,raw);continue;}
            if(step.type==StepType::ListOperation){
                const auto operation=step.parameters.value("operation","info");
                if(field.key=="list2" && operation!="concat")continue;
                if(field.key=="pattern" && !operation.endsWith("Regex"))continue;
            }
            if(field.key=="note" && raw==record.summary)continue;
            const bool hide=field.key=="credentials" || field.key=="cookies" || field.key=="headers" || field.key=="password";
            const bool dynamicChoice=field.kind==ModuleFieldKind::Choice && isDynamicOperation(raw);
            const bool resolve=field.kind!=ModuleFieldKind::Subprogram &&
                               (field.kind!=ModuleFieldKind::Choice || dynamicChoice);
            const auto label=step.type==StepType::ListOperation && field.key=="list"?QStringLiteral("列表"):field.label;
            input(label,raw,resolve,step.parameters.contains(field.key),hide && !raw.isEmpty());
        }
    }else{
        if((!step.value.isEmpty() || step.type==StepType::Assign) &&
           (step.type!=StepType::Comment || step.value!=record.summary))
            input(valueLabel(step.type),step.value,step.type!=StepType::Comment && step.type!=StepType::CallSubprogram);
        if(!step.arguments.isEmpty())
            input(step.type==StepType::Repeat?QStringLiteral("中止条件"):QStringLiteral("参数"),step.arguments);
        if(!step.workingDirectory.isEmpty())
            input(step.type==StepType::Repeat?QStringLiteral("计数起点"):QStringLiteral("工作目录"),step.workingDirectory);
        for(auto it=step.inputs.cbegin();it!=step.inputs.cend();++it)input(it.key(),it.value());
        if(step.type==StepType::Each){
            output(QStringLiteral("当前项"),step.output);
            output(QStringLiteral("计数序号"),step.secondaryOutput);
        }else if(step.type==StepType::Repeat){
            output(QStringLiteral("计数序号"),step.output);
        }else if(step.type==StepType::Assign || step.type==StepType::GetClipboard){
            output(QStringLiteral("结果"),step.output);
        }
        for(auto it=step.outputs.cbegin();it!=step.outputs.cend();++it)output(it.key(),it.value());
        for(auto it=step.parameters.cbegin();it!=step.parameters.cend();++it){
            if(it.key()=="note" && it.value()==record.summary)continue;
            if(it.key()=="isSuccess"){output(QStringLiteral("是否成功"),it.value());continue;}
            if(it.key()=="errorMessage"){output(QStringLiteral("错误消息"),it.value());continue;}
            input(parameterLabel(it.key()),it.value(),false);
        }
    }
    records_.append(std::move(record));return static_cast<int>(records_.size()-1);
}
void DebugLog::captureOutputs(int id,const ExecutionContext& committed)
{
    if(id<0 || id>=records_.size() || records_[id].status!="running")return;
    for(auto& output:records_[id].outputs){
        if(!committed.assignedVariables().contains(output.variable))continue;
        // Loop bindings may be overwritten by the body. Keep the last value
        // actually bound by the loop and charge only its current size.
        remainingCharacters_+=output.charged;
        const auto available=remainingCharacters_;
        const auto text=parameterValue(committed.values().value(output.variable));
        output.value=bounded(text);
        output.charged=available-remainingCharacters_;
        output.committed=true;
    }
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
    return render({},{});
}
QString DebugLog::render(const QString& fileName,const QString& profile) const
{
    if(!enabled_)return {};
    const auto time=started_.toString("yyyy-MM-dd HH:mm:ss.zzz");
    const auto title=title_.toHtmlEscaped()+" "+time;
    const auto marker=debugFileMarker({profile,fileName});
    QString result=QStringLiteral(R"html(<!doctype html><html lang="zh-CN"><head><meta charset="utf-8">)html")+marker+QStringLiteral(R"html(
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; base-uri 'none'; form-action 'none'">
<title>)html")+title+"</title><style>"+asset("debuglog.css")+"</style></head><body>";
    result+=QStringLiteral(R"html(<header><nav aria-label="步骤显示">
<button id="collapse" type="button">折叠全部</button><button id="expand" type="button">展开全部</button>
<label>筛选 <input type="search" id="filter" autocomplete="off"></label>
<span id="count" role="status"></span></nav><div>)html");
    result+=QSysInfo::prettyProductName().toHtmlEscaped()+" &nbsp; ActionPanel-"+QStringLiteral(ACTIONPANEL_VERSION_STRING)+
            QStringLiteral(" &nbsp; 动作ID：")+actionId_.toHtmlEscaped()+
            QStringLiteral("</div><div><span id=\"path\"></span>");
    if(!marker.isEmpty()){
        const auto reveal=debugFileUri({profile,fileName,DebugFileLink::Reveal});
        const auto copy=debugFileUri({profile,fileName,DebugFileLink::Copy});
        result+=QStringLiteral(" <span id=\"file-tools\" hidden><a href=\"")+reveal+
                QStringLiteral("\" title=\"在资源管理器中选中原日志\">在资源管理器中查看</a> <a href=\"")+copy+
                QStringLiteral("\" title=\"将原日志文件复制到剪贴板\">复制文件</a></span>");
    }
    result+=QStringLiteral("</div><div>开始执行动作：")+title+"</div></header><main>";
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
bool DebugLog::save(const QString& path,QString& error,const QString& profile) const
{
    error.clear();if(!enabled_){error=QStringLiteral("本次运行未开启调试记录。");return false;}
    QSaveFile file(path);if(!file.open(QIODevice::WriteOnly)){error=file.errorString();return false;}
    const auto bytes=render(QFileInfo(path).fileName(),profile).toUtf8();
    if(file.write(bytes)!=bytes.size()||!file.commit()){error=file.errorString();return false;}
    return true;
}
} // namespace ap
