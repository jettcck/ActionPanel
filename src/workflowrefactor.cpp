#include "workflowrefactor.h"
#include "datamodules.h"
#include <QRegularExpression>
#include <QSet>
#include <QHash>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <utility>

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
                if(step.type==StepType::OpenUrl && step.parameters.value("browser")=="custom"){
                    auto path=step.parameters.find("browserPath");
                    if(path!=step.parameters.end())reference(path.value());
                }
                if(step.type==StepType::OpenProgram || step.type==StepType::OpenFolder || step.type==StepType::OpenFile){
                    auto paths=step.parameters.find("fallbackPath");
                    if(paths!=step.parameters.end()){
                        auto lines=paths.value().split('\n');
                        for(auto& line:lines){
                            const auto original=line.trimmed();
                            if(original.isEmpty())continue;
                            const auto replacement=renamedVariableReference(original,oldName,newName);
                            if(replacement!=original)line.replace(line.indexOf(original),original.size(),replacement);
                        }
                        paths.value()=lines.join('\n');
                    }
                }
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
}
void setCallTarget(Step& step,const QString& target)
{
    if (step.type == StepType::CallSubprogram) step.value = target;
    else if (step.type == StepType::HttpRequest) step.parameters["sseHandler"] = target;
    else if (step.type == StepType::WebSocketClient) step.parameters["messageHandler"] = target;
}
namespace {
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
void collectCalls(const QVector<Step>& steps,QStringList& targets,bool enabledOnly=false)
{
    for(const auto& step:steps){
        if(enabledOnly && !step.enabled)continue;
        const auto target=referencedSubprogram(step);
        if(!target.isEmpty()&&!targets.contains(target))targets.append(target);
        collectCalls(step.children,targets,enabledOnly);collectCalls(step.otherwise,targets,enabledOnly);
    }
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
QVector<SubprogramUsage> localSubprogramUsages(const Action& action,const QString& name)
{
    QVector<SubprogramUsage> result;
    if(name.isEmpty() || isPublicTarget(name) || subprogramIndex(action,name)<0)return result;
    const auto visit=[&](const auto& self,const QVector<Step>& steps,const QString& scope,
                         const QString& parent,bool parentEnabled)->void{
        for(qsizetype i=0;i<steps.size();++i){
            const auto& step=steps.at(i);
            const auto path=parent+'/'+QString::number(i+1);
            const bool enabled=parentEnabled && step.enabled;
            if(referencedSubprogram(step)==name)
                result.append({scope,path,step.type,step.parameters.value("note"),enabled});
            if(!step.children.isEmpty())
                self(self,step.children,scope,isConditional(step.type)?path+QStringLiteral("/如果"):path,enabled);
            if(!step.otherwise.isEmpty())
                self(self,step.otherwise,scope,path+QStringLiteral("/否则"),enabled);
        }
    };
    visit(visit,action.steps,{},QStringLiteral("主程序"),true);
    for(const auto& sub:action.subprograms)
        visit(visit,sub.steps,sub.name,QStringLiteral("子程序/")+sub.name,true);
    return result;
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
namespace {
QStringList publicDependencies(const Document& document,const Action& action,bool enabledOnly)
{
    QStringList calls;
    collectCalls(action.steps,calls,enabledOnly);
    for(const auto& sub:action.subprograms)collectCalls(sub.steps,calls,enabledOnly);
    for(qsizetype i=0;i<calls.size();++i){
        if(!isPublicTarget(calls[i]))continue;
        const auto name=subprogramName(calls[i]);
        for(const auto& sub:document.publicSubprograms)if(sub.name==name){
            collectCalls(sub.steps,calls,enabledOnly);
            break;
        }
    }
    calls.removeIf([](const QString& name){return !isPublicTarget(name);});
    return calls;
}

QString reserveName(const QString& name,QSet<QString>& reserved)
{
    auto result=name;
    if(reserved.contains(name)){
        const auto base=name.left(70)+QStringLiteral("_副本");
        result=base;
        for(int index=2;reserved.contains(result);++index)result=base+QString::number(index);
    }
    reserved.insert(result);
    return result;
}

// Reserve plain names first so a qualified name never steals a local name
// or the preferred name of another dependency.
QMap<QString,QString> detachedNames(const QVector<Subprogram>& programs,QSet<QString> reserved)
{
    QMap<QString,QString> names;
    for(const auto& sub:programs)if(!isPublicTarget(sub.name))reserved.insert(sub.name);
    for(const auto& sub:programs)if(isPublicTarget(sub.name)){
        const auto name=subprogramName(sub.name);
        if(!reserved.contains(name)){names.insert(sub.name,name);reserved.insert(name);}
    }
    for(const auto& sub:programs)if(isPublicTarget(sub.name)&&!names.contains(sub.name))
        names.insert(sub.name,reserveName(subprogramName(sub.name),reserved));
    return names;
}
void remapPrograms(QVector<Subprogram>& programs,const QMap<QString,QString>& names)
{
    for(auto& sub:programs){
        sub.name=names.value(sub.name,sub.name);
        remapCalls(sub.steps,names);
    }
}
bool independentPublicSteps(const QVector<Step>& steps,QString& error)
{
    QStringList calls;
    collectCalls(steps,calls);
    for(const auto& target:calls)if(!isPublicTarget(target)){
        error=QStringLiteral("公共子程序不能调用动作内子程序：%1").arg(target);
        return false;
    }
    return true;
}
}

Action withPublicSubprograms(const Document& document,const Action& action,bool all)
{
    if(document.publicSubprograms.isEmpty())return action;
    const auto reachable=all?QStringList{}:publicDependencies(document,action,true);
    auto result=action;
    for(const auto& sub:document.publicSubprograms){
        const auto target=publicTarget(sub.name);
        if(all||reachable.contains(target))
            result.subprograms.append({target,sub.steps,sub.variables});
    }
    return result;
}

QVector<Subprogram> referencedPublicSubprograms(const Document& document,const Action& action)
{
    const auto targets=publicDependencies(document,action,false);
    QVector<Subprogram> result;
    for(const auto& sub:document.publicSubprograms)
        if(targets.contains(publicTarget(sub.name)))result.append(sub);
    return result;
}

bool publicCallsResolved(const Document& document,const Action& action)
{
    const auto targets=publicDependencies(document,action,false);
    QSet<QString> names;
    for(const auto& sub:document.publicSubprograms)names.insert(publicTarget(sub.name));
    for(const auto& target:targets)if(!names.contains(target))return false;
    return true;
}

QJsonObject workflowDefinitionSnapshot(const Document& document,const Action& action)
{
    auto definition=actionDefinition(action);
    const auto dependencies=referencedPublicSubprograms(document,action);
    if(!dependencies.isEmpty())definition["publicSubprograms"]=serializeSubprograms(dependencies);
    return definition;
}

bool restoreWorkflowDefinition(const Document& document,Action& action,const QJsonObject& definition,QString& error)
{
    auto next=action;
    if(!applyActionDefinition(next,definition,error))return false;
    if(definition.contains("publicSubprograms")){
        Document saved;
        if(!definition["publicSubprograms"].isArray()){
            error=QStringLiteral("历史版本中的公共子程序格式无效。");
            return false;
        }
        if(!deserializeSubprograms(definition["publicSubprograms"].toArray(),saved.publicSubprograms,error))return false;
        // A historical version must not roll back a library used by other actions.
        // Keep a live link only if the original definitions are still identical.
        bool same=true;
        for(const auto& sub:saved.publicSubprograms)if(!document.publicSubprograms.contains(sub)){same=false;break;}
        if(!publicCallsResolved(saved,next)){
            error=QStringLiteral("历史版本缺少调用的公共子程序。");
            return false;
        }
        if(!same && !localizePublicCalls(saved,next,error))return false;
    }
    action=std::move(next);
    return true;
}

QStringList publicSubprogramUsers(const Document& document,const QString& target)
{
    QStringList ids;
    if(isPublicTarget(target))for(const auto& action:document.actions)
        if(publicDependencies(document,action,false).contains(target))ids.append(action.id);
    return ids;
}

bool localizePublicCalls(const Document& document,Action& action,QString& error)
{
    error.clear();
    const auto targets=publicDependencies(document,action,false);
    if(targets.isEmpty())return true;
    auto next=action;
    const auto source=withPublicSubprograms(document,{},true);
    if(targets.size()+next.subprograms.size()>100){
        error=QStringLiteral("转换后动作内子程序超过 100 个。");return false;
    }
    for(const auto& target:targets){
        const auto index=subprogramIndex(source,target);
        if(index<0){error=QStringLiteral("缺少公共子程序：%1").arg(target);return false;}
        const auto& sub=source.subprograms[index];
        if(!independentPublicSteps(sub.steps,error))return false;
        next.subprograms.append(sub);
    }
    const auto names=detachedNames(next.subprograms,{});
    remapCalls(next.steps,names);
    remapPrograms(next.subprograms,names);
    action=std::move(next);
    return true;
}

bool publishLocalSubprogram(Document& document,const QString& actionId,const QString& name,
                            QString& target,QString& error)
{
    error.clear();
    const auto* source=findAction(document,actionId);
    if(!source || isPublicTarget(name) || subprogramIndex(*source,name)<0){
        error=QStringLiteral("动作内子程序不存在。");return false;
    }
    const auto all=withPublicSubprograms(document,*source,true);
    QStringList pending{name};
    QVector<Subprogram> copies;
    QSet<QString> reserved;
    for(const auto& sub:document.publicSubprograms)reserved.insert(sub.name);
    for(qsizetype i=0;i<pending.size();++i){
        const auto index=subprogramIndex(all,pending[i]);
        if(index<0){error=QStringLiteral("缺少被调用子程序：%1").arg(pending[i]);return false;}
        const auto& sub=all.subprograms[index];
        if(isPublicTarget(sub.name)){
            if(!independentPublicSteps(sub.steps,error))return false;
        }else copies.append(sub);
        collectCalls(sub.steps,pending);
    }
    if(copies.size()+document.publicSubprograms.size()>100){
        error=QStringLiteral("转换后公共子程序超过 100 个。");return false;
    }
    QMap<QString,QString> names;
    for(const auto& sub:copies)if(!reserved.contains(sub.name)){
        reserved.insert(sub.name);
        names.insert(sub.name,publicTarget(sub.name));
    }
    for(const auto& sub:copies)if(!names.contains(sub.name))
        names.insert(sub.name,publicTarget(reserveName(sub.name,reserved)));
    remapPrograms(copies,names);
    for(auto& sub:copies)sub.name=subprogramName(sub.name);
    // Retain local helpers for their other callers. Only move the selected root.
    const auto nextTarget=names.value(name);
    for(auto& action:document.actions)if(action.id==actionId){
        action.subprograms.removeAt(subprogramIndex(action,name));
        renameCalls(action.steps,name,nextTarget);
        for(auto& sub:action.subprograms)renameCalls(sub.steps,name,nextTarget);
        break;
    }
    document.publicSubprograms+=copies;
    target=nextTarget;
    return true;
}

bool renamePublicSubprogram(Document& document,const QString& target,const QString& name,QString& error)
{
    error.clear();
    if(!validVariableName(name)){error=QStringLiteral("子程序名称无效。");return false;}
    const auto library=withPublicSubprograms(document,{},true);
    const auto index=subprogramIndex(library,target);
    if(index<0){error=QStringLiteral("公共子程序不存在。");return false;}
    const auto next=publicTarget(name);
    if(next==target)return true;
    if(subprogramIndex(library,next)>=0){error=QStringLiteral("公共子程序名已存在。");return false;}
    document.publicSubprograms[index].name=name;
    for(auto& sub:document.publicSubprograms)renameCalls(sub.steps,target,next);
    for(auto& action:document.actions){
        renameCalls(action.steps,target,next);
        for(auto& sub:action.subprograms)renameCalls(sub.steps,target,next);
    }
    return true;
}

bool removePublicSubprogram(Document& document,const QString& target,QString& error)
{
    error.clear();
    const auto library=withPublicSubprograms(document,{},true);
    const auto index=subprogramIndex(library,target);
    if(index<0){error=QStringLiteral("公共子程序不存在。");return false;}
    int count=0;
    for(const auto& sub:library.subprograms)if(sub.name!=target)count+=countCalls(sub.steps,target);
    for(const auto& action:std::as_const(document.actions)){
        count+=countCalls(action.steps,target);
        for(const auto& sub:action.subprograms)count+=countCalls(sub.steps,target);
    }
    if(count){error=QStringLiteral("仍有 %1 个步骤调用此公共子程序（含停用步骤）。").arg(count);return false;}
    document.publicSubprograms.removeAt(index);
    return true;
}

bool renamePublicVariable(Document& document,const QString& target,const QString& oldName,
                          const QString& newName,QString& error)
{
    auto library=withPublicSubprograms(document,{},true);
    if(!isPublicTarget(target)){error=QStringLiteral("公共子程序不存在。");return false;}
    if(!renameWorkflowVariable(library,target,oldName,newName,error))return false;
    if(oldName==newName)return true;
    for(const auto& action:std::as_const(document.actions)){
        bool collision=mappingCollision(action.steps,target,oldName,newName);
        for(const auto& sub:action.subprograms)collision|=mappingCollision(sub.steps,target,oldName,newName);
        if(collision){error=QStringLiteral("动作“%1”已存在同名参数映射。").arg(action.title);return false;}
    }
    for(auto& action:document.actions){
        renameSteps(action.steps,false,target,oldName,newName);
        for(auto& sub:action.subprograms)renameSteps(sub.steps,false,target,oldName,newName);
    }
    for(auto& sub:library.subprograms)sub.name=subprogramName(sub.name);
    document.publicSubprograms=library.subprograms;
    return true;
}

QJsonObject workflowSubprogramBundle(const Action& action,const QString& name,QString& error)
{
    error.clear();QStringList pending{name};QVector<Subprogram> programs;
    for(qsizetype i=0;i<pending.size();++i){
        const auto index=subprogramIndex(action,pending[i]);
        if(index<0){error=QStringLiteral("缺少被调用子程序：%1").arg(pending[i]);return {};}
        const auto& sub=action.subprograms[index];
        if(isPublicTarget(sub.name)&&!independentPublicSteps(sub.steps,error))return {};
        programs.append(sub);collectCalls(sub.steps,pending);
    }
    if(programs.size()>100){error=QStringLiteral("包含依赖后子程序超过 100 个。");return {};}
    const auto names=detachedNames(programs,{});
    remapPrograms(programs,names);
    return {{"format","actionpanel-subprograms"},{"version",1},{"root",names.value(name,name)},{"subprograms",serializeSubprograms(programs)}};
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
