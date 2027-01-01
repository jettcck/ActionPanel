#include "stepdescription.h"
#include "datamodules.h"

namespace ap {
StepDescription describeStep(const Step& step)
{
    const auto outputName=isDataModule(step.type)?step.parameters.value("result"):step.output;
    auto output=outputName.isEmpty()?QString():QStringLiteral(" → ")+outputName;
    if(step.type==StepType::Each && !step.secondaryOutput.isEmpty())
        output+=(output.isEmpty()?QStringLiteral(" → "):QStringLiteral("、"))+step.secondaryOutput;
    auto detail=step.value;
    if(step.type==StepType::CallSubprogram){
        QStringList outputs=step.outputs.values();
        const auto success=step.parameters.value("isSuccess");
        if(!success.isEmpty())outputs.prepend(success);
        if(!outputs.isEmpty())output=QStringLiteral(" → ")+outputs.join(QStringLiteral("、"));
        if(step.parameters.value("stopOnError")=="false")detail+=QStringLiteral(" · 失败后继续");
    }
    if(step.type==StepType::Group){
        const auto mode=step.parameters.value("executionMode");
        QStringList flags;
        if(mode=="parallel")flags<<QStringLiteral("多线程");
        if(mode=="waitAny")flags<<QStringLiteral("多线程 WaitAny");
        if(step.parameters.value("ignoreErrors")=="true")flags<<QStringLiteral("忽略错误");
        if(!flags.isEmpty())detail+=(detail.isEmpty()?QString():QStringLiteral(" · "))+flags.join(QStringLiteral(" · "));
        for(const auto* key:{"isSuccess","errorMessage"}){
            const auto name=step.parameters.value(key);
            if(!name.isEmpty())output+=(output.isEmpty()?QStringLiteral(" → "):QStringLiteral("、"))+name;
        }
    }
    if(step.type==StepType::Each && step.parameters.value("useThreads")=="true"){
        detail+=(step.parameters.value("independentContext")=="true"
                 ?QStringLiteral("  · 多线程，独立上下文"):QStringLiteral("  · 多线程，共享上下文"));
    }
    if(isDataModule(step.type)){
        const auto fields=dataModuleFields(step.type);QString operation;
        for(const auto& field:fields){
            if(field.key=="operation"||field.key=="method"||field.key=="security"||field.key=="engine"||field.key=="mode"||field.key=="kind"||field.key=="folder"||field.key=="base"||field.key=="format"){
                auto value=step.parameters.value(field.key,field.initial);
                if(step.type==StepType::SearchControl && field.key=="operation")value=applicationOperationKey(value);
                for(const auto& choice:field.choices)if(choice.second==value){operation=choice.first;break;}
                if(!operation.isEmpty())break;
            }
        }
        detail=step.parameters.value("input",step.parameters.value("list",step.parameters.value("dictionary",
            step.parameters.value("url",step.parameters.value("host",step.parameters.value("path",step.parameters.value("source",step.parameters.value("left",step.parameters.value("color",
            step.parameters.value("basePath",step.parameters.value("regPath",step.parameters.value("envName",
            step.parameters.value("windowName",step.parameters.value("hWnd",step.parameters.value("prefix")))))))))))))));
        if(step.type==StepType::StateStorage){
            const auto mode=step.parameters.value("operation","readAction");
            detail=step.parameters.value("key");
            if(mode=="setExtraMenu"){
                detail=step.parameters.value("extraMenu").section('\n',0,0).trimmed();
                if(step.parameters.value("extraMenu").isEmpty())detail=QStringLiteral("清除附加菜单");
            }else if(mode=="setBadgeText")detail=step.parameters.value("badgeText");
            else if(mode=="setBadgeIcon")detail=step.parameters.value("badgeIcon");
            const auto note=step.parameters.value("note").trimmed();
            if(!note.isEmpty())detail=(note+"  "+detail).trimmed();
            QStringList names;
            for(const auto& f:fields)if(f.kind==ModuleFieldKind::Output && stateStorageFieldActive(mode,f.key)
                && !step.parameters.value(f.key).isEmpty())names<<step.parameters.value(f.key);
            output=names.isEmpty()?QString():QStringLiteral(" → ")+names.join(QStringLiteral("、"));
        }
        if(step.type==StepType::RunAction){
            const auto mode=step.parameters.value("operation","run");
            QStringList details;
            if(runActionFieldActive(mode,"selector") && !step.parameters.value("selector").isEmpty())
                details<<step.parameters.value("selector");
            if(runActionFieldActive(mode,"wait") && step.parameters.value("wait")=="false")details<<QStringLiteral("不等待");
            if(runActionFieldActive(mode,"debug") && step.parameters.value("debug")=="true")details<<QStringLiteral("调试");
            if(mode=="menu" && step.parameters.value("customOnly")=="true")details<<QStringLiteral("仅自定义菜单");
            detail=details.join(QStringLiteral(" · "));
            const auto note=step.parameters.value("note").trimmed();
            if(!note.isEmpty())detail=note+"  "+detail;
            QStringList names;
            for(const auto& f:fields)if(f.kind==ModuleFieldKind::Output && !step.parameters.value(f.key).isEmpty())
                names.append(step.parameters.value(f.key));
            if(!names.isEmpty())output=QStringLiteral(" → ")+names.join(QStringLiteral("、"));
        }
        if (step.type == StepType::SearchControl) {
            const auto mode=applicationOperationKey(step.parameters.value("operation","show"));
            if (isDynamicOperation(mode)){operation=mode;detail.clear();}
            else if (mode=="specified") detail=(step.parameters.value("selector")+"  "+detail).trimmed();
            else if (mode=="page") detail=step.parameters.value("pageId");
            else if (mode!="current" && mode!="show") detail=step.parameters.value("profile");
            const auto note=step.parameters.value("note").trimmed();
            if (!note.isEmpty()) detail=(note+"  "+detail).trimmed();
        }
        if (step.type == StepType::WebSocketClient) {
            const auto mode = step.parameters.value("operation");
            if (mode == "send" || mode == "status" || mode == "close")
                detail = step.parameters.value("connectionId");
            const auto note = step.parameters.value("note").trimmed();
            if (!note.isEmpty()) detail = note + "  " + detail;
        }
        if(!operation.isEmpty())detail=detail.isEmpty()?operation:(operation+QStringLiteral(" · ")+detail);
    }
    if((isConditional(step.type) || step.type==StepType::Each || step.type==StepType::Repeat || step.type==StepType::Group
        || step.type==StepType::Break || step.type==StepType::Continue || step.type==StepType::Return || step.type==StepType::CallSubprogram)
       && !step.parameters.value("note").trimmed().isEmpty())
        detail=step.parameters.value("note").trimmed()+"  "+detail;
    return {output,detail};
}
} // namespace ap
