#include "actionrunner.h"
#include "workflowrefactor.h"
#include <QScopedValueRollback>
#include <QCursor>
#include <QMenu>
#include <utility>

namespace ap {
void ActionRunner::inheritInvocationScope(const ActionRunner& parent)
{
    invocationHost_=parent.invocationHost_;
    instance_=parent.instance_;
    selfArguments_=parent.selfArguments_;
    callers_=parent.callers_;
    debugProfile_=parent.debugProfile_;
}

int ActionRunner::runningInstances(const QString& id) const
{
    const auto* host=invocationHost_;
    int count=(host->busy_ || !host->groups_.isEmpty()) && host->action_.id==id?1:0;
    for(auto* child:host->invoked_)
        if((child->busy_ || !child->groups_.isEmpty()) && child->action_.id==id)++count;
    return count;
}

void ActionRunner::releaseInvocation()
{
    // A successful return can leave WaitAny siblings behind. Their state
    // belongs to the invoked action, never to the caller's variable scope.
    if(!managedInvocation_ || busy_ || !groups_.isEmpty())return;
    managedInvocation_=false;
    invocationHost_->invoked_.remove(this);
    retireBranch();
}

void ActionRunner::stopOtherInstances()
{
    auto* host=invocationHost_;
    const auto generation=runId_;
    const auto rootInstance=host->instance_;
    const auto id=action_.id;
    // Stopping an ancestor may cancel a waiting branch. Detach its wait
    // without cancelling the instance that issued this operation.
    const QScopedValueRollback<quint64> protect(host->protectedInstance_,instance_);
    const auto active=host->invoked_;
    for(auto* child:active){
        if(!host->invoked_.contains(child) || child->instance_==instance_ || child->action_.id!=id)continue;
        child->stoppedByPeer_=true;
        child->cancelInstance();
        if(!busy_ || generation!=runId_)return;
    }
    if(host->instance_==rootInstance && rootInstance!=instance_ && host->action_.id==id &&
       (host->busy_ || !host->groups_.isEmpty())){
        host->stoppedByPeer_=true;
        host->cancelInstance();
    }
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

void ActionRunner::closeActionMenu()
{
    ++menuRequest_;
    if(!actionMenu_)return;
    const auto menu=actionMenu_;
    actionMenu_.clear();
    menu->disconnect(this);
    menu->hide();
    if(menu)menu->deleteLater();
}

void ActionRunner::openActionMenu(const Step& step,const Action& target)
{
    const auto generation=runId_;
    const auto request=++menuRequest_;
    const auto id=target.id;
    const auto definition=target.contextMenu;
    const auto extraMenu=invocationHost_->extraActionMenu_;
    const auto extra=extraMenu?extraMenu(id):QString();
    const auto selected=std::make_shared<std::optional<MenuChoice>>();
    const auto choose=[selected,id](const QString& parameters,bool debug){
        if(!*selected)*selected=MenuChoice{id,parameters,debug};
    };
    QString error;
    auto& factory=invocationHost_->menuFactory_;
    auto* menu=factory?factory(id,step.parameters.value("customOnly")=="true",choose,error):nullptr;
    if(!busy_ || generation!=runId_){if(menu)menu->deleteLater();return;}
    if(!menu){
        finishInvocation(step,{},{},0,error.isEmpty()?QStringLiteral("当前执行环境不支持动作右键菜单。"):error);
        return;
    }
    actionMenu_=menu;
    // Windows can hide a menu before emitting QAction::triggered. Defer the
    // decision one event-loop turn and consume each menu at most once.
    const auto complete=[this,request,generation,step,selected,id,definition,extraMenu,extra]{
        if(!busy_ || generation!=runId_ || request!=menuRequest_)return;
        closeActionMenu();
        if(!busy_ || generation!=runId_)return;
        if(!*selected){finishInvocation(step,{},{},0,{});return;}
        const auto& catalog=invocationHost_->actionCatalog_;
        const auto* action=catalog?findAction(catalog(),id):nullptr;
        if(!action || action->contextMenu!=definition || (extraMenu && extraMenu(id)!=extra)){
            finishInvocation(step,{},{},0,QStringLiteral("目标动作或菜单已更改，请重新打开菜单。"));return;
        }
        invokeActionStep(step,*selected);
    };
    const auto resume=[this,complete]{QTimer::singleShot(0,this,complete);};
    connect(menu,&QMenu::aboutToHide,this,resume);
    connect(menu,&QMenu::triggered,this,resume);
    connect(menu,&QObject::destroyed,this,resume);
    menu->popup(QCursor::pos());
}

void ActionRunner::invokeActionStep(const Step& step,const std::optional<MenuChoice>& choice)
{
    auto* host=invocationHost_;
    const auto reject=[&](const QString& reason){
        finishInvocation(step,{},{},0,reason.isEmpty()?QStringLiteral("未能运行动作。"):reason);
    };
    const auto operation=step.parameters.value("operation","run");
    if(operation=="stopOthers"){
        const auto generation=runId_;
        stopOtherInstances();
        if(busy_ && generation==runId_)finishInvocation(step,action_.title,{},0,{});
        return;
    }
    if(!host->actionCatalog_){reject(QStringLiteral("当前执行环境没有本地动作列表。"));return;}
    const bool self=operation=="runCurrent" || (choice && choice->id==action_.id);
    QString error;
    QVariant input;
    if(!self && !choice && !context_.resolve(step.parameters.value("selector"),input,error)){reject(error);return;}
    const auto& catalog=host->actionCatalog_();
    const auto id=choice?choice->id:self?action_.id:resolveActionSelector(catalog,ExecutionContext::text(input),error);
    const auto* target=id.isEmpty()?nullptr:findAction(catalog,id);
    if(!target){reject(self?QStringLiteral("当前动作不在本地动作列表中。"):error);return;}
    const auto title=target->title;
    if(operation=="menu" && !choice){openActionMenu(step,*target);return;}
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
            if(!host->invoked_.contains(child) || child->action_.id!=id)continue;
            child->cancel();++stopped;
            if(!busy_ || generation!=runId_)return;
        }
        if(!stopped){reject(QStringLiteral("目标动作没有正在运行的实例。"));return;}
        if(step.parameters.value("silent")!="true")emit host->actionStopped(title);
        if(busy_ && generation==runId_)finishInvocation(step,title,{},0,{});
        return;
    }
    if(!self && (id==action_.id || callers_.contains(id))){
        reject(QStringLiteral("检测到动作循环调用：%1").arg(title));return;
    }
    if(callers_.size()>=16 || host->invoked_.size()>=64){
        reject(QStringLiteral("动作调用超过 16 层或正在运行的子动作达到 64 个。"));return;
    }
    const auto action=withPublicSubprograms(catalog,*target);
    if(!choice && !context_.resolve(step.parameters.value("arguments"),input,error)){reject(error);return;}
    const auto arguments=choice?choice->parameters:ExecutionContext::text(input);
    if(self && selfArguments_.contains(arguments)){
        reject(QStringLiteral("运行当前动作时检测到相同参数的递归调用：%1").arg(title));return;
    }
    const bool wait=!choice && step.parameters.value("wait","true")=="true";
    const bool debug=(choice?choice->debug:step.parameters.value("debug")=="true") ||
                     (host->autoDebug_ && host->autoDebug_(id));
    auto* child=new ActionRunner(host);
    child->inheritInvocationScope(*this);
    // Allow one explicit restart with the original parameters, even when empty.
    if(self)child->selfArguments_.append(arguments);
    else child->selfArguments_.clear();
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
    child->managedInvocation_=true;
    host->invoked_.insert(child);
    connect(child,&ActionRunner::adornmentChanged,host,&ActionRunner::adornmentChanged);
    connect(child,&ActionRunner::finished,host,[host,child,id](bool ok,const QString& message){
        child->releaseInvocation();
        if(child->debugLog_.enabled())emit host->invokedDebugLog(child->debugLog_);
        emit host->invokedActionFinished(id,ok,message);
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
