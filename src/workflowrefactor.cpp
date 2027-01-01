#include "workflowrefactor.h"
#include "datamodules.h"
#include <QRegularExpression>
#include <QSet>
#include <QHash>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>

namespace ap {
namespace {
QString renameExpression(const QString& source,const QString& oldName,const QString& newName)
{
    QString result;QChar previous;
    for(qsizetype i=0;i<source.size();){
        const auto start=i;const auto c=source[i++];
        if(c.isSpace()){result+=c;continue;}
        if(c=='\''||c=='"'){
            while(i<source.size()){
                const auto ch=source[i++];
                if(ch=='\\'&&i<source.size())++i;
                else if(ch==c)break;
            }
        }else if(c.isDigit()||(c=='.'&&i<source.size()&&source[i].isDigit())){
            while(i<source.size()&&(source[i].isDigit()||source[i]=='.'))++i;
            if(i<source.size()&&(source[i]=='e'||source[i]=='E')){
                ++i;if(i<source.size()&&(source[i]=='+'||source[i]=='-'))++i;
                while(i<source.size()&&source[i].isDigit())++i;
            }
        }else if(c.isLetter()||c=='_'){
            while(i<source.size()&&(source[i].isLetterOrNumber()||source[i]=='_'))++i;
            const auto token=source.mid(start,i-start);auto next=i;
            while(next<source.size()&&source[next].isSpace())++next;
            const bool special=token=="true"||token=="false"||token=="null"||
                token=="new"||((token=="String"||token=="string"||token=="Math"||token=="Convert"||token=="DateTime"||token=="TimeSpan")&&next<source.size()&&(source[next]=='.'||source[next]=='('));
            result+=token==oldName&&previous!='.'&&!special?newName:token;
            previous='v';continue;
        }
        result+=source.mid(start,i-start);previous=c;
    }
    return result;
}
void renameExact(QString& value,const QString& oldName,const QString& newName)
{if(value==oldName)value=newName;}
bool mappingCollision(const QVector<Step>& steps,const QString& scope,const QString& oldName,const QString& newName)
{
    for(const auto& step:steps){
        if(step.type==StepType::CallSubprogram&&step.value==scope)
            for(const auto* mapping:{&step.inputs,&step.outputs})
                if(mapping->contains(oldName)&&mapping->contains(newName))return true;
        if(mappingCollision(step.children,scope,oldName,newName)||mappingCollision(step.otherwise,scope,oldName,newName))return true;
    }
    return false;
}
void renameSteps(QVector<Step>& steps,bool local,const QString& targetScope,const QString& oldName,const QString& newName)
{
    const auto reference=[&](QString& value){value=renamedVariableReference(value,oldName,newName);};
    for(auto& step:steps){
        if(local){
            renameExact(step.output,oldName,newName);renameExact(step.secondaryOutput,oldName,newName);
            if(step.type==StepType::Assign || step.type==StepType::Group)for(const auto* key:{"isSuccess","errorMessage"}){
                auto binding=step.parameters.find(key);
                if(binding!=step.parameters.end())renameExact(binding.value(),oldName,newName);
            }
            if(isDataModule(step.type)){
                for(const auto& field:dataModuleFields(step.type)){
                    auto value=step.parameters.find(field.key);if(value==step.parameters.end())continue;
                    if(field.kind==ModuleFieldKind::Variable||field.kind==ModuleFieldKind::Output)renameExact(value.value(),oldName,newName);
                    else if(step.type==StepType::SearchControl && field.key=="operation" && isDynamicOperation(value.value()))
                        reference(value.value());
                    else if(field.kind!=ModuleFieldKind::Choice && field.kind!=ModuleFieldKind::Subprogram)reference(value.value());
                }
            }else if(step.type==StepType::CallSubprogram){
                auto status=step.parameters.find("isSuccess");
                if(status!=step.parameters.end())renameExact(status.value(),oldName,newName);
                for(auto& value:step.inputs)reference(value);
                for(auto& value:step.outputs)renameExact(value,oldName,newName);
            }else if(step.type!=StepType::Comment&&step.type!=StepType::Group){
                reference(step.value);reference(step.arguments);reference(step.workingDirectory);
            }
        }
        // Keys name the callee's variables; values belong to the caller's scope.
        if(!targetScope.isEmpty()&&step.type==StepType::CallSubprogram&&step.value==targetScope){
            for(auto* mapping:{&step.inputs,&step.outputs})
                if(mapping->contains(oldName)){const auto value=mapping->take(oldName);mapping->insert(newName,value);}
        }
        renameSteps(step.children,local,targetScope,oldName,newName);
        renameSteps(step.otherwise,local,targetScope,oldName,newName);
    }
}
}
QString renamedVariableReference(const QString& input,const QString& oldName,const QString& newName)
{
    if(input.startsWith("$="))return QStringLiteral("$=")+renameExpression(input.mid(2),oldName,newName);
    if(input.startsWith("$$")){
        static const QRegularExpression placeholder(QStringLiteral("\\{([^{}]+)\\}"));
        QString result;qsizetype start=0;auto matches=placeholder.globalMatch(input);
        while(matches.hasNext()){
            const auto match=matches.next();const auto key=match.captured(1);result+=input.mid(start,match.capturedStart()-start);
            result+=key!=key.trimmed()||key=="[cliptext]"?match.captured():QStringLiteral("{")+renameExpression(key,oldName,newName)+QStringLiteral("}");
            start=match.capturedEnd();
        }
        return result+input.mid(start);
    }
    if(input.startsWith("json:"))return input;
    if(input==oldName)return newName;
    if(input.startsWith('{')&&input.endsWith('}')&&!input.mid(1,input.size()-2).contains('{'))return renameExpression(input,oldName,newName);
    return input;
}
bool renameWorkflowVariable(Action& action,const QString& scope,const QString& oldName,const QString& newName,QString& error)
{
    error.clear();
    if(!validVariableName(newName)){error=QStringLiteral("变量名无效。");return false;}
    if(oldName!=newName&&QStringList{"true","false","null","String","string","Math","Convert","new","DateTime","TimeSpan"}.contains(newName)){
        error=QStringLiteral("新名称是表达式保留字，请使用其他名称。");return false;
    }
    if(scope.isEmpty()&&oldName!=newName&&(oldName=="quicker_in_param"||newName=="quicker_in_param")){
        error=QStringLiteral("quicker_in_param 是内置动作参数变量，请使用其他名称。");return false;
    }
    QVector<Variable>* variables=scope.isEmpty()?&action.variables:nullptr;
    for(auto& sub:action.subprograms)if(!scope.isEmpty()&&sub.name==scope){variables=&sub.variables;break;}
    if(!variables){error=QStringLiteral("子程序不存在。");return false;}
    qsizetype index=-1;
    for(qsizetype i=0;i<variables->size();++i){
        if((*variables)[i].name==oldName)index=i;
        else if((*variables)[i].name==newName){error=QStringLiteral("变量名已存在。");return false;}
    }
    if(index<0){error=QStringLiteral("变量不存在。");return false;}
    if(oldName==newName)return true;
    if(!scope.isEmpty()){
        bool collision=mappingCollision(action.steps,scope,oldName,newName);
        for(const auto& sub:action.subprograms)collision|=mappingCollision(sub.steps,scope,oldName,newName);
        if(collision){error=QStringLiteral("调用步骤中已存在同名参数映射，请先移除重复映射。");return false;}
    }
    (*variables)[index].name=newName;
    for(auto& variable:*variables)if(variable.initial.startsWith("$=")||variable.initial.startsWith("$$"))
        variable.initial=renamedVariableReference(variable.initial,oldName,newName);
    renameSteps(action.steps,scope.isEmpty(),scope,oldName,newName);
    for(auto& sub:action.subprograms)renameSteps(sub.steps,sub.name==scope,scope,oldName,newName);
    return true;
}
bool stepUsesVariable(const Step& step,const QString& name)
{
    if(name.isEmpty())return false;
    auto local=step;local.children.clear();local.otherwise.clear();QVector<Step> probe{local};
    renameSteps(probe,true,{},name,name+QStringLiteral("_"));
    return !(probe.first()==local);
}
QStringList unusedWorkflowVariables(const Action& action,const QString& scope)
{
    const QVector<Variable>* variables=scope.isEmpty()?&action.variables:nullptr;
    const QVector<Step>* steps=scope.isEmpty()?&action.steps:nullptr;
    for(const auto& sub:action.subprograms)if(!scope.isEmpty()&&sub.name==scope){variables=&sub.variables;steps=&sub.steps;break;}
    if(!variables)return {};
    const auto uses=[&](const auto& self,const QVector<Step>& sequence,const QString& name)->bool{
        for(const auto& step:sequence)if(stepUsesVariable(step,name)||self(self,step.children,name)||self(self,step.otherwise,name))return true;
        return false;
    };
    const auto mapped=[&](const auto& self,const QVector<Step>& sequence,const QString& name)->bool{
        for(const auto& step:sequence){
            if(step.type==StepType::CallSubprogram&&step.value==scope&&(step.inputs.contains(name)||step.outputs.contains(name)))return true;
            if(self(self,step.children,name)||self(self,step.otherwise,name))return true;
        }return false;
    };
    QSet<QString> used;
    for(const auto& variable:*variables){
        bool keep=variable.input||variable.output||variable.state||(scope.isEmpty()&&variable.name=="quicker_in_param")||uses(uses,*steps,variable.name);
        if(!scope.isEmpty()){
            keep|=mapped(mapped,action.steps,variable.name);
            for(const auto& sub:action.subprograms)keep|=mapped(mapped,sub.steps,variable.name);
        }
        if(keep)used.insert(variable.name);
    }
    // Keep recognizable default dependencies of retained variables, including cycles.
    bool changed=true;while(changed){changed=false;
        for(const auto& variable:*variables)if(used.contains(variable.name))
            for(const auto& dependency:*variables)if(!used.contains(dependency.name)&&
                (variable.initial.startsWith("$=")||variable.initial.startsWith("$$"))&&
                renamedVariableReference(variable.initial,dependency.name,dependency.name+QStringLiteral("_"))!=variable.initial){
                used.insert(dependency.name);changed=true;
            }
    }
    QStringList unused;for(const auto& variable:*variables)if(!used.contains(variable.name))unused.append(variable.name);return unused;
}
QStringList removeUnusedWorkflowVariables(Action& action,const QString& scope)
{
    const auto unused=unusedWorkflowVariables(action,scope);
    auto* variables=scope.isEmpty()?&action.variables:nullptr;
    for(auto& sub:action.subprograms)if(!scope.isEmpty()&&sub.name==scope){variables=&sub.variables;break;}
    if(variables)variables->removeIf([&](const auto& variable){return unused.contains(variable.name);});return unused;
}
namespace {
qsizetype subprogramIndex(const Action& action,const QString& name)
{
    for(qsizetype i=0;i<action.subprograms.size();++i)if(action.subprograms[i].name==name)return i;return -1;
}
bool availableSubprogramName(const Action& action,const QString& name,QString& error)
{
    if(!validVariableName(name)){error=QStringLiteral("子程序名需以字母、中文或下划线开始，只含字母、数字或下划线，最多 80 字符。");return false;}
    if(subprogramIndex(action,name)>=0){error=QStringLiteral("子程序名已存在。");return false;}return true;
}
void setCallTarget(Step& step,const QString& target)
{
    if (step.type == StepType::CallSubprogram) step.value = target;
    else if (step.type == StepType::HttpRequest) step.parameters["sseHandler"] = target;
    else if (step.type == StepType::WebSocketClient) step.parameters["messageHandler"] = target;
}
void renameCalls(QVector<Step>& steps,const QString& oldName,const QString& newName)
{
    for(auto& step:steps){if(referencedSubprogram(step)==oldName)setCallTarget(step,newName);
        renameCalls(step.children,oldName,newName);renameCalls(step.otherwise,oldName,newName);}
}
int countCalls(const QVector<Step>& steps,const QString& name)
{
    int count=0;for(const auto& step:steps){if(referencedSubprogram(step)==name)++count;
        count+=countCalls(step.children,name)+countCalls(step.otherwise,name);}return count;
}
void collectCalls(const QVector<Step>& steps,QStringList& targets)
{
    for(const auto& step:steps){const auto target=referencedSubprogram(step);if(!target.isEmpty()&&!targets.contains(target))targets.append(target);
        collectCalls(step.children,targets);collectCalls(step.otherwise,targets);}
}
void remapCalls(QVector<Step>& steps,const QMap<QString,QString>& names)
{
    for(auto& step:steps){const auto target=referencedSubprogram(step);if(names.contains(target))setCallTarget(step,names.value(target));
        remapCalls(step.children,names);remapCalls(step.otherwise,names);}
}
}
bool renameWorkflowSubprogram(Action& action,const QString& oldName,const QString& newName,QString& error)
{
    error.clear();const auto index=subprogramIndex(action,oldName);
    if(index<0){error=QStringLiteral("子程序不存在。");return false;}
    if(oldName==newName)return true;if(!availableSubprogramName(action,newName,error))return false;
    action.subprograms[index].name=newName;renameCalls(action.steps,oldName,newName);
    for(auto& sub:action.subprograms)renameCalls(sub.steps,oldName,newName);return true;
}
bool duplicateWorkflowSubprogram(Action& action,const QString& sourceName,const QString& newName,QString& error)
{
    error.clear();const auto index=subprogramIndex(action,sourceName);
    if(index<0){error=QStringLiteral("子程序不存在。");return false;}
    if(action.subprograms.size()>=100){error=QStringLiteral("子程序数量超过 100。");return false;}
    if(!availableSubprogramName(action,newName,error))return false;
    auto copy=action.subprograms[index];copy.name=newName;renameCalls(copy.steps,sourceName,newName);
    action.subprograms.append(copy);return true;
}
bool removeWorkflowSubprogram(Action& action,const QString& name,QString& error)
{
    error.clear();const auto index=subprogramIndex(action,name);
    if(index<0){error=QStringLiteral("子程序不存在。");return false;}
    int count=countCalls(action.steps,name);
    for(const auto& sub:action.subprograms)if(sub.name!=name)count+=countCalls(sub.steps,name);
    if(count){error=QStringLiteral("仍有 %1 个步骤调用此子程序，请先修改或移除调用（含停用步骤）。").arg(count);return false;}
    action.subprograms.removeAt(index);return true;
}
QJsonObject workflowSubprogramBundle(const Action& action,const QString& name,QString& error)
{
    error.clear();QStringList pending{name};QVector<Subprogram> programs;
    for(qsizetype i=0;i<pending.size();++i){
        const auto index=subprogramIndex(action,pending[i]);
        if(index<0){error=QStringLiteral("缺少被调用子程序：%1").arg(pending[i]);return {};}
        programs.append(action.subprograms[index]);collectCalls(action.subprograms[index].steps,pending);
    }
    return {{"format","actionpanel-subprograms"},{"version",1},{"root",name},{"subprograms",serializeSubprograms(programs)}};
}
bool importWorkflowSubprogramBundle(Action& action,const QJsonObject& bundle,QString& importedName,QString& error)
{
    error.clear();
    if(bundle.value("format")!="actionpanel-subprograms"||bundle.value("version")!=QJsonValue(1)||
       !bundle.value("root").isString()||!bundle.value("subprograms").isArray()){
        error=QStringLiteral("剪贴板不是受支持的子程序数据。");return false;
    }
    QVector<Subprogram> programs;if(!deserializeSubprograms(bundle.value("subprograms").toArray(),programs,error))return false;
    const auto root=bundle.value("root").toString();QSet<QString> incoming,reserved;
    for(const auto& sub:programs)incoming.insert(sub.name);
    if(!incoming.contains(root)){error=QStringLiteral("子程序数据缺少入口。");return false;}
    if(action.subprograms.size()+programs.size()>100){error=QStringLiteral("粘贴后子程序数量超过 100。");return false;}
    for(const auto& sub:programs){QStringList targets;collectCalls(sub.steps,targets);
        for(const auto& target:targets)if(!incoming.contains(target)){error=QStringLiteral("子程序数据缺少依赖：%1").arg(target);return false;}}
    // Reserve all incoming names before choosing suffixes; never rename an unrelated incoming node by accident.
    for(const auto& sub:action.subprograms)reserved.insert(sub.name);reserved.unite(incoming);
    QMap<QString,QString> names;
    for(const auto& sub:programs){
        auto name=sub.name;if(subprogramIndex(action,name)>=0){const auto base=name.left(70)+QStringLiteral("_副本");name=base;int number=2;
            while(reserved.contains(name))name=base+QString::number(number++);reserved.insert(name);}
        names.insert(sub.name,name);
    }
    for(auto& sub:programs){sub.name=names.value(sub.name);remapCalls(sub.steps,names);}
    action.subprograms+=programs;importedName=names.value(root);return true;
}
bool saveWorkflowSubprogramBundle(const QString& path,const QJsonObject& bundle,QString& error)
{
    Action checked;QString name;if(!importWorkflowSubprogramBundle(checked,bundle,name,error))return false;
    const auto bytes=QJsonDocument(bundle).toJson(QJsonDocument::Indented);
    if(bytes.size()>8*1024*1024){error=QStringLiteral("子程序文件超过 8 MiB。");return false;}
    QSaveFile file(path);
    if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit()){error=file.errorString();return false;}
    error.clear();return true;
}
bool loadWorkflowSubprogramBundle(const QString& path,QJsonObject& bundle,QString& error)
{
    QFile file(path);if(!file.open(QIODevice::ReadOnly)){error=file.errorString();return false;}
    if(file.size()>8*1024*1024){error=QStringLiteral("子程序文件超过 8 MiB。");return false;}
    const auto bytes=file.read(8*1024*1024+1);
    if(file.error()!=QFileDevice::NoError){error=file.errorString();return false;}
    if(bytes.size()>8*1024*1024){error=QStringLiteral("子程序文件超过 8 MiB。");return false;}
    QJsonParseError parseError;const auto json=QJsonDocument::fromJson(bytes,&parseError);
    if(parseError.error!=QJsonParseError::NoError){error=QStringLiteral("JSON 字节 %1：%2").arg(parseError.offset).arg(parseError.errorString());return false;}
    if(!json.isObject()){error=QStringLiteral("子程序文件根节点必须是对象。");return false;}
    Action checked;QString name;if(!importWorkflowSubprogramBundle(checked,json.object(),name,error))return false;
    bundle=json.object();return true;
}
QStringList unusedWorkflowSubprograms(const Action& action)
{
    QStringList reachable;collectCalls(action.steps,reachable);
    for(qsizetype i=0;i<reachable.size();++i){const auto index=subprogramIndex(action,reachable[i]);
        if(index>=0)collectCalls(action.subprograms[index].steps,reachable);}
    QStringList unused;for(const auto& sub:action.subprograms)if(!reachable.contains(sub.name))unused.append(sub.name);return unused;
}
QStringList removeUnusedWorkflowSubprograms(Action& action)
{
    const auto unused=unusedWorkflowSubprograms(action);
    action.subprograms.removeIf([&](const auto& sub){return unused.contains(sub.name);});return unused;
}
Action newWorkflowAction(const Document& document,const QString& preferredPage)
{
    Action result{newId(),QStringLiteral("新动作"),{},QStringLiteral("✦"),{}};
    QHash<QString,const Action*> templates;
    for(const auto& entry:document.actions)
        if(entry.title==QStringLiteral("_template_"))templates.insert(entry.id,&entry);
    if(templates.isEmpty())return result;
    const auto onPage=[&](const Page& page)->const Action*{
        for(const auto& id:page.actionIds)
            if(const auto* source=templates.value(id,nullptr))return source;
        return nullptr;
    };
    const auto* preferred=preferredPage.isEmpty()?nullptr:findPage(document,preferredPage);
    const auto* source=preferred?onPage(*preferred):nullptr;
    if(!source)for(const auto& page:document.pages){
        if((source=onPage(page)))break;
    }
    if(source){
        result.steps=source->steps;
        result.variables=source->variables;
        result.subprograms=source->subprograms;
        removeUnusedWorkflowSubprograms(result);
    }
    return result;
}
} // namespace ap
