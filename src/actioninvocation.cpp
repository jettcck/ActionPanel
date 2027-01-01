#include "actionrunner.h"
#include "workflowrefactor.h"
#include <utility>

namespace ap {
void ActionRunner::inheritInvocationScope(const ActionRunner& parent)
{
    invocationHost_=parent.invocationHost_;
    callers_=parent.callers_;
    debugProfile_=parent.debugProfile_;
}

int ActionRunner::runningInstances(const QString& id) const
{
    const auto* host=invocationHost_;
    int count=host->busy_ && host->action_.id==id?1:0;
    for(auto* child:host->invoked_)
        if(child->busy_ && child->action_.id==id)++count;
    return count;
}

void ActionRunner::cancelInvocations()
{
    // Cancellation may recursively finish other instances and remove them
    // from the set. Only cancel instances present at the start of this call.
    const auto active=invoked_;
    for(auto* child:active)if(invoked_.contains(child))child->cancel();
}

void ActionRunner::finishInvocation(const Step& step,const QString& title,const QString& value,
                                    int count,const QString& failure)
{
    if(!busy_)return;
    refreshEachContext();
    auto next=context_;
    QString error;
    const auto bind=[&](const QString& key,const QVariant& data){
        const auto name=step.parameters.value(key);
        return name.isEmpty() || next.assign(name,data,error);
    };
    const bool ok=failure.isEmpty();
    if(!bind("isSuccess",ok) || !bind("errorMessage",failure) ||
       (ok && (!bind("actionName",title) || !bind("result",value) || !bind("count",count))) ||
       !commitOutputs(std::move(next),error,traceStep_)){
        fail(location_+": "+error);
        return;
    }
    if(!ok){
        if(step.parameters.value("stopIfFail","true")=="true"){fail(location_+": "+failure);return;}
        endTrace("error",failure);
    }
    advance();
}

void ActionRunner::invokeActionStep(const Step& step)
{
    auto* host=invocationHost_;
    const auto reject=[&](const QString& reason){
        finishInvocation(step,{},{},0,reason.isEmpty()?QStringLiteral("未能运行动作。"):reason);
    };
    if(!host->actionCatalog_){reject(QStringLiteral("当前执行环境没有本地动作列表。"));return;}
    QString error;
    QVariant input;
    if(!context_.resolve(step.parameters.value("selector"),input,error)){reject(error);return;}
    const auto& catalog=host->actionCatalog_();
    const auto id=resolveActionSelector(catalog,ExecutionContext::text(input),error);
    const auto* target=id.isEmpty()?nullptr:findAction(catalog,id);
    if(!target){reject(error);return;}
    const auto title=target->title;
    const auto operation=step.parameters.value("operation","run");
    if(operation=="count"){
        finishInvocation(step,title,{},runningInstances(id),{});
        return;
    }
    if(operation=="stop"){
        // A step cannot synchronously cancel its own caller and then publish
        // outputs into that destroyed execution context.
        if(id==action_.id || callers_.contains(id)){
            reject(QStringLiteral("请使用“停止”步骤结束当前动作，不能在此停止调用方。"));return;
        }
        const auto active=host->invoked_;
        const auto generation=runId_;
        int stopped=0;
        for(auto* child:active){
            if(!host->invoked_.contains(child) || !child->busy_ || child->action_.id!=id)continue;
            child->cancel();++stopped;
            if(!busy_ || generation!=runId_)return;
        }
        if(!stopped){reject(QStringLiteral("目标动作没有正在运行的实例。"));return;}
        if(step.parameters.value("silent")!="true")emit host->actionStopped(title);
        if(busy_ && generation==runId_)finishInvocation(step,title,{},0,{});
        return;
    }
    if(id==action_.id || callers_.contains(id)){
        reject(QStringLiteral("检测到动作循环调用：%1").arg(title));return;
    }
    if(callers_.size()>=16 || host->invoked_.size()>=64){
        reject(QStringLiteral("动作调用超过 16 层或正在运行的子动作达到 64 个。"));return;
    }
    const auto action=withPublicSubprograms(catalog,*target);
    if(!context_.resolve(step.parameters.value("arguments"),input,error)){reject(error);return;}
    const auto arguments=ExecutionContext::text(input);
    const bool wait=step.parameters.value("wait","true")=="true";
    const bool debug=step.parameters.value("debug")=="true" || (host->autoDebug_ && host->autoDebug_(id));
    auto* child=new ActionRunner(host);
    child->inheritInvocationScope(*this);
    child->callers_.append(action_.id);
    child->stateDirectory_=stateDirectory_;
    child->stateStore_=stateStore_;
    child->socketOwner_=socketOwner_;
    child->webSocketService_=webSocketService_;
    child->controlApplication_=controlApplication_;
    child->pageLoader_=pageLoader_;
    child->shellLauncher_=shellLauncher_;
    child->setDebugMode(debug,false);
    // start() validates synchronously and schedules the first step for the
    // next event loop turn. A rejected launch must also fail non-waiting calls.
    const auto startup=connect(child,&ActionRunner::finished,child,[&error](bool,const QString& reason){error=reason;});
    const bool started=child->start(action,target_,arguments);
    disconnect(startup);
    if(!started){child->deleteLater();reject(error);return;}
    host->invoked_.insert(child);
    connect(child,&ActionRunner::adornmentChanged,host,&ActionRunner::adornmentChanged);
    connect(child,&ActionRunner::finished,host,[host,child,id](bool ok,const QString& message){
        host->invoked_.remove(child);
        if(child->debugLog_.enabled())emit host->invokedDebugLog(child->debugLog_);
        emit host->invokedActionFinished(id,ok,message);
        child->retireBranch();
    });
    if(!wait){finishInvocation(step,title,{},0,{});return;}
    waitingFor_=child;
    const auto generation=runId_;
    connect(child,&ActionRunner::finished,this,[this,child,generation,step,title](bool ok,const QString& reason){
        if(!busy_ || runId_!=generation || waitingFor_!=child)return;
        waitingFor_.clear();
        const auto value=child->returnValue();
        const auto failure=ok?QString():(reason.isEmpty()?QStringLiteral("目标动作未完成。"):reason);
        // Continue on a fresh turn so cancellation and nested returns cannot
        // unwind the caller inside a child's finished signal.
        QTimer::singleShot(0,this,[this,generation,step,title,value,failure]{
            if(busy_ && runId_==generation)finishInvocation(step,title,value,0,failure);
        });
    });
}
} // namespace ap
