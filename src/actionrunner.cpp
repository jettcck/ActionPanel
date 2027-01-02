#include "actionrunner.h"
#include "debuglocation.h"
#include "datamodules.h"
#include "websocketpool.h"
#include "explorerselection.h"
#include "launchactivation.h"
#include "urlbrowser.h"
#include "variablestate.h"
#include "actiondata.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QInputDialog>
#include <QOperatingSystemVersion>
#include <QProcess>
#include <QStandardPaths>
#include <QSet>
#include <QUrl>
#include <QScopeGuard>
#include <QScopedValueRollback>
#include <windows.h>
#include <cmath>
#include <algorithm>

namespace ap {

namespace {
QString locateProgram(const QString& name)
{
    const auto path = name.trimmed();
    if (path.isEmpty() || path.contains(QChar::Null)) return {};
    const auto normalized = QDir::fromNativeSeparators(path);
    const QFileInfo file(normalized);
    if (!normalized.contains('/') && !normalized.contains(':')){
        if(file.isDir())return file.absoluteFilePath();
        const auto executable=QStandardPaths::findExecutable(path);
        if(!executable.isEmpty())return executable;
    }
    if (file.isFile() || file.isDir()) return file.absoluteFilePath();
    if (file.suffix().isEmpty() && QFileInfo(normalized + ".exe").isFile())
        return QFileInfo(normalized + ".exe").absoluteFilePath();
    return {};
}
}

ActionRunner::ActionRunner(QObject* parent) : QObject(parent)
{
    timer_.setSingleShot(true);
    timer_.setTimerType(Qt::PreciseTimer);
    setStateDirectory({});
}
ActionRunner::~ActionRunner()
{
    busy_=false;
    textInput_.disconnect(this);
    textInput_.cancel();
    closeActionMenu();
    stopGroups();
    stopEach();
    script_.disconnect(this);
    if(script_.state()!=QProcess::NotRunning){script_.kill();script_.waitForFinished(1000);}
}

bool ActionRunner::setStateDirectory(const QString& directory)
{
    if(busy_ || !invoked_.isEmpty())return false;
    if(stateStore_){if(directory==stateDirectory_)return true;QString error;if(!stateStore_->flush(error)){emit stateFlushFailed(error);return false;}}
    stopGroups();
    if (webSockets_) webSockets_->clear();
    stateDirectory_=directory;stateStore_=std::make_shared<VariableStateStore>(directory,VariableStateStore::WriteMode::Deferred);
    connect(stateStore_.get(),&VariableStateStore::flushFailed,this,&ActionRunner::stateFlushFailed);return true;
}
bool ActionRunner::clearActionData(const QString& id,QString& error)
{
    if(busy_ || runningInstances(id)){error=QStringLiteral("动作正在运行，结束后可删除动作数据。");return false;}
    if(id==action_.id)stopGroups();
    bool removed=false;const bool success=ActionDataStore(stateDirectory_).clear(id,error,&removed);
    if(removed)stateStore_->invalidateAction(id);return success;
}

bool ActionRunner::start(const Action& action, platform::Window target,const QString& parameters,
                         const ActionExtraContextData& extraContext)
{
    return startPrepared(action,target,{},{},parameters,extraContext.trigger != ActionTrigger::SearchResult,true,extraContext);
}

bool ActionRunner::repeatAction(const Action& previous,const QString& parameters,platform::Window target,
                                const std::function<bool()>& cancelled,QString& error)
{
    if(!busy_ || repeating_ || previous.id==action_.id){
        error=QStringLiteral("不能嵌套或重复调用当前动作。");
        return false;
    }
    if(cancelled && cancelled()){error=QStringLiteral("已取消。");return false;}
    const QScopedValueRollback<bool> guard(repeating_,true);
    const auto run=runId_;
    ActionRunner child;
    // Separate variables and control flow, shared deferred state and socket lifetime.
    child.stateStore_=stateStore_;
    child.stateDirectory_=stateDirectory_;
    child.socketOwner_=socketOwner_;
    child.webSocketService_=webSocketService_;
    child.controlApplication_=controlApplication_;
    child.inheritInvocationScope(*this);
    child.callers_.append(action_.id);
    child.shellLauncher_=shellLauncher_;
    child.pageLoader_=pageLoader_;
    connect(&child,&ActionRunner::adornmentChanged,this,&ActionRunner::adornmentChanged);
    connect(this,&ActionRunner::finished,&child,&ActionRunner::cancel);
    QEventLoop loop;
    bool ok=false;
    connect(&child,&ActionRunner::finished,&loop,[&](bool success,const QString& message){
        ok=success;
        if(!success)error=message;
        loop.quit();
    });
    QTimer poll;
    if(cancelled){
        connect(&poll,&QTimer::timeout,&child,[&]{if(cancelled())child.cancel();});
        poll.start(15);
    }
    if(!child.start(previous,target,parameters))return false;
    if(child.busy())loop.exec();
    if(child.busy())child.cancel();
    return ok && busy_ && run==runId_ && (!cancelled || !cancelled());
}

bool ActionRunner::startSearch(const Action& action, platform::Window target, const QString& query,
                               const ActionRunner& owner)
{
    if (busy_ || !action.supportsRealtimeSearch) return false;
    // Use the same deferred state cache as the ordinary runner, with a separate execution stack.
    stateStore_ = owner.stateStore_;
    stateDirectory_ = owner.stateDirectory_;
    pageLoader_ = owner.pageLoader_;
    // A search query may return results, but cannot re-enter the search that issued it.
    controlApplication_ = {};
    webSocketService_ = owner.webSocketService_;
    return startPrepared(action,target,{},{},QStringLiteral("search:")+query,false,true,{});
}

bool ActionRunner::startSelection(const Action& action,const QVector<Step>& steps,const QString& scope,const QVariantMap& values,
                                  platform::Window target,const QStringList& locations)
{
    if(busy_||script_.state()!=QProcess::NotRunning)return false;
    stopGroups();
    debugLog_.beginRun(action,false);traceStep_=-1;
    Action slice=action;slice.steps=steps;
    if(isPublicTarget(scope)){
        // A selection is executed as a temporary main program. Keep the
        // public scope's isolation, even for steps pasted from another action.
        slice.subprograms.removeIf([](const Subprogram& sub){return !isPublicTarget(sub.name);});
    }
    if(!scope.isEmpty()){
        const Subprogram* selected=nullptr;for(const auto& sub:action.subprograms)if(sub.name==scope){selected=&sub;break;}
        if(!selected){emit finished(false,QStringLiteral("子程序不存在：%1").arg(scope));return false;}slice.variables=selected->variables;
    }
    // Ignore unrelated draft subprograms, but retain the full reachable call graph.
    QSet<QString> reachable;
    std::function<void(const QVector<Step>&)> visit=[&](const QVector<Step>& sequence){for(const auto& step:sequence){if(!step.enabled)continue;
        const auto callee = referencedSubprogram(step);
        if (!callee.isEmpty() && !reachable.contains(callee)) {
            reachable.insert(callee);
            for (const auto& sub : action.subprograms) if (sub.name == callee) { visit(sub.steps); break; }
        }
        visit(step.children);visit(step.otherwise);
    }};visit(steps);
    slice.subprograms.removeIf([&](const Subprogram& sub){return !reachable.contains(sub.name);});
    if(!startPrepared(slice,target,scope,values,values.value("quicker_in_param").toString(),false,false,{}))return false;
    // A selection is a temporary main program. Preserve its original tree
    // coordinates, including duplicate steps and selections inside branches.
    const auto* source=debugScopeSteps(action,scope);
    if(debugMode_ && source && locations.size()==steps.size()){
        const auto prefix=scope.isEmpty()?QStringLiteral("主程序/"):QStringLiteral("子程序/")+scope+'/';
        for(qsizetype i=0;i<steps.size();++i){
            const auto* step=debugStepAt(*source,locations[i]);
            if(!locations[i].startsWith(prefix) || !step || !(*step==steps[i]))return true;
        }
        selectionLocations_=locations;
        debugLog_.setNavigation(debugProfile_,action);
    }
    return true;
}

bool ActionRunner::startPrepared(const Action& action,platform::Window target,const QString& scope,const QVariantMap& values,
                                 const QString& parameters,bool writeParameterVariables,bool persistState,
                                 const ActionExtraContextData& extraContext)
{
    if (busy_ || script_.state() != QProcess::NotRunning) return false;
    stopGroups();
    nextTransfer_=0;
    debugLog_.beginRun(action,false);traceStep_=-1;
    returnValue_.clear();
    eachExit_=Exit::Done;
    const auto error = validateAction(action);
    if (!error.isEmpty()) { emit finished(false, error); return false; }
    ExecutionContext next;if(!next.initialize(action.variables,errorBuffer_)){emit finished(false,errorBuffer_);return false;}
    if(persistState&&!stateStore_->load(action,next,errorBuffer_)){emit finished(false,errorBuffer_);return false;}
    if(!next.applyActionParameters(parameters,errorBuffer_,writeParameterVariables)){emit finished(false,errorBuffer_);return false;}
    for(const auto& variable:action.variables)if(values.contains(variable.name)&&!next.assign(variable.name,values.value(variable.name),errorBuffer_)){emit finished(false,errorBuffer_);return false;}
    next.clearAssignments();context_=std::move(next);rootScope_=scope;
    persistState_=persistState;
    extraContext_=extraContext;
    action_ = action;
    stoppedByPeer_=false;
    if(this==invocationHost_ || persistState){
        instance_=++invocationHost_->nextInstance_;
        if(this==invocationHost_)selfArguments_.clear();
    }
    debugLog_.beginRun(action_,debugMode_);traceStep_=-1;
    selectionLocations_.clear();
    if(persistState)debugLog_.setNavigation(debugProfile_,action_);
    calls_.clear();frames_.clear(); frames_.append(Frame{&action_.steps,0,nullptr,0,0,{},false,scope.isEmpty()?QStringLiteral("主程序"):QStringLiteral("子程序/")+scope});
    source_=nullptr;nextDelayMs_=0; paused_=false;debugPermit_=false;continuous_=!debugMode_||!pauseBeforeFirst_;
    stepTargetDepth_=-1;runToTarget_.clear();
    target_ = target;
    index_ = 0;
    busy_ = true;
    ++runId_;
    timer_.disconnect(this);
    script_.disconnect(this);
    if (script_.state() != QProcess::NotRunning) script_.kill();
    else scriptDirectory_.reset();
    connect(&timer_, &QTimer::timeout, this, &ActionRunner::executeNext);
    timer_.start(0);
    return true;
}

bool ActionRunner::runSseLine(const QString& name, const QString& line,
                              const std::function<bool()>& cancelled, QString& error)
{
    if (cancelled()) return false;
    if (streamDepth_ >= 16) {
        error = QStringLiteral("SSE 子程序嵌套超过 16 层。");
        return false;
    }
    const auto it = std::find_if(action_.subprograms.cbegin(), action_.subprograms.cend(),
                                 [&](const auto& sub) { return sub.name == name; });
    if (it == action_.subprograms.cend() || !acceptsSseLine(*it)) {
        error = QStringLiteral("SSE 子程序 %1 缺少 data 输入。").arg(name);
        return false;
    }
    if (it->steps.isEmpty()) return true;

    // Each invocation gets fresh locals. Assign the received text as a value, never as an expression.
    Action slice = action_;
    slice.steps = it->steps;
    slice.variables = it->variables;
    ActionRunner child;
    child.stateStore_ = stateStore_;
    child.stateDirectory_ = stateDirectory_;
    child.pageLoader_ = pageLoader_;
    child.controlApplication_ = controlApplication_;
    child.inheritInvocationScope(*this);
    child.shellLauncher_ = shellLauncher_;
    child.streamDepth_ = streamDepth_ + 1;
    child.socketOwner_ = socketOwner_;
    connect(&child, &ActionRunner::adornmentChanged, this, &ActionRunner::adornmentChanged);
    connect(this, &ActionRunner::finished, &child, &ActionRunner::cancel);

    QEventLoop loop;
    bool ok = false;
    connect(&child, &ActionRunner::finished, &loop, [&](bool success, const QString& message) {
        ok = success;
        if (!success) error = message;
        loop.quit();
    });
    QTimer poll;
    poll.setInterval(15);
    connect(&poll, &QTimer::timeout, &child, [&] { if (cancelled()) child.cancel(); });
    poll.start();
    if (!child.startPrepared(slice, target_, name, {{"data", line}}, {}, false, false, extraContext_))
        return false;
    if (child.busy()) loop.exec();
    return ok && !cancelled();
}

void ActionRunner::cancel()
{
    if(this==invocationHost_)cancelInvocations();
    cancelInstance();
}

void ActionRunner::cancelInstance()
{
    if(!busy_){stopGroups();releaseInvocation();return;}
    endTrace("cancelled");
    closeFrameTrace(0,"cancelled");
    finish(false, QStringLiteral("已取消；已经完成的步骤保留。"));
}

void ActionRunner::endTrace(const QString& status,const QString& message)
{
    debugLog_.endStep(traceStep_,context_,status,message);traceStep_=-1;
}
void ActionRunner::closeFrameTrace(qsizetype first,const QString& status,const QString& message)
{
    for(qsizetype i=frames_.size();i>first;--i){
        const ExecutionContext* scope=&context_;
        for(qsizetype call=calls_.size();call>0;--call)if(i-1<=calls_[call-1].frameIndex)scope=&calls_[call-1].caller;
        debugLog_.endStep(frames_[i-1].trace,*scope,status,message);
    }
}

void ActionRunner::finish(bool success, const QString& message)
{
    const auto generation=runId_;
    closeActionMenu();
    if(!busy_ || generation!=runId_)return;
    textInput_.disconnect(this);
    textInput_.cancel();
    if(waitingFor_){
        auto child=waitingFor_;
        waitingFor_.clear();
        if(child->instance_!=invocationHost_->protectedInstance_)child->cancel();
        if(!busy_ || generation!=runId_)return;
    }
    stopGroups(success && eachExit_!=Exit::StopAction);
    if (!busy_ || runId_ != generation) return;
    stopEach();
    if (!busy_ || runId_ != generation) return;
    QString finalMessage=message;
    const auto& rootContext=calls_.isEmpty()?context_:calls_.first().caller;
    if(success&&persistState_){QString error;if(!stateStore_->save(action_,rootContext,error)){
        success=false;finalMessage=QStringLiteral("状态保存失败：%1").arg(error);
    }}
    endTrace(success?"ok":"error",success?QString():finalMessage);
    closeFrameTrace(0,success?"stopped":"error",finalMessage);
    debugLog_.endRun(success,finalMessage,returnValue_);
    timer_.stop();
    timer_.disconnect(this);
    script_.disconnect(this);
    if (script_.state() != QProcess::NotRunning) {
        connect(&script_, &QProcess::finished, this, [this] { scriptDirectory_.reset(); });
        script_.kill();
    } else scriptDirectory_.reset();
    if(!calls_.isEmpty())context_=calls_.first().caller;
    calls_.clear();busy_ = false;paused_=false;source_=nullptr;nextDelayMs_=0;frames_.clear();
    emit variablesChanged(context_.values());
    emit finished(success, finalMessage);
}

bool ActionRunner::commitGroupResult(const Step& group,const QString& failure,QString& error,int trace)
{
    const auto success=group.parameters.value("isSuccess");
    const auto message=group.parameters.value("errorMessage");
    if(success.isEmpty() && message.isEmpty())return true;
    auto next=context_;
    if(!success.isEmpty() && !next.assign(success,failure.isEmpty(),error))return false;
    if(!message.isEmpty() && !next.assign(message,failure,error))return false;
    return commitOutputs(std::move(next),error,trace);
}

void ActionRunner::fail(const QString& reason)
{
    auto message=reason;
    endTrace("error",message);
    script_.disconnect(this);
    if(script_.state()==QProcess::NotRunning)scriptDirectory_.reset();
    // Visit groups and call boundaries in execution order, restoring each scope.
    while(!frames_.isEmpty()){
        const auto index=frames_.size()-1;
        if(const auto* group=frames_.last().group){
            QString error;
            if(!commitGroupResult(*group,message,error,frames_.last().trace)){
                // A broken result binding belongs to the group itself. Only an outer
                // error handler can absorb it, and neither output should be published.
                message=frames_.last().path+": "+error;
            }else if(frames_.last().ignoreErrors){
                closeFrameTrace(index,"ignored",message);
                nextDelayMs_=frames_.last().postDelayMs;
                frames_.resize(index);
                advance();
                return;
            }
        }
        if(frames_.last().call){
            const auto delay=frames_.last().postDelayMs;
            auto call=calls_.takeLast();
            context_=std::move(call.caller);
            QString error;
            const bool recorded=storeOutput(call.successOutput,false,error,frames_.last().trace);
            if(!recorded)message=frames_.last().path+": "+error;
            closeFrameTrace(index,"error",message);
            frames_.resize(call.frameIndex);
            if(recorded && !call.stopOnError){nextDelayMs_=delay;advance();return;}
        }else{
            closeFrameTrace(index,"error",message);
            frames_.removeLast();
        }
    }
    finish(false,message);
}

bool ActionRunner::leaveIgnoringGroup(const Step& stop)
{
    for(qsizetype i=frames_.size();i>0;--i){
        if(frames_[i-1].call)break;
        if(!frames_[i-1].ignoreErrors)continue;
        if(stop.parameters.value("markError")=="true"){
            fail(location_+": "+(stop.value.isEmpty()?QStringLiteral("停止模块标记为出错。"):stop.value));
            return true;
        }
        endTrace();
        nextDelayMs_=frames_[i-1].postDelayMs;
        while(frames_.size()>=i){
            const auto frame=frames_.takeLast();
            QString error;
            if(frame.group && !commitGroupResult(*frame.group,{},error,frame.trace)){
                debugLog_.endStep(frame.trace,context_,"error",error);
                fail(frame.path+": "+error);
                return true;
            }
            debugLog_.endStep(frame.trace,context_,"stopped");
        }
        advance();
        return true;
    }
    return false;
}

void ActionRunner::configureWebSockets(ModuleServices& services)
{
    auto* owner = socketOwner_;
    if (!owner->webSockets_) {
        owner->webSockets_ = std::make_unique<WebSocketPool>();
        connect(owner->webSockets_.get(), &WebSocketPool::serverClosed,
                owner, &ActionRunner::webSocketServerClosed);
        connect(owner->webSockets_.get(), &WebSocketPool::handlerFailed,
                owner, &ActionRunner::webSocketHandlerFailed);
    }
    services.webSockets = owner->webSockets_.get();
    services.webSocketService = owner->webSocketService_;
    // Freeze the handler's action and context. The owner can run a different action later.
    services.webSocketMessage = [owner, action = action_, target = target_, extra = extraContext_,
                                 instance=instance_, history=selfArguments_, callers=callers_]
            (QObject* channel, const QString& name, const QString& text, ModuleServices::MessageDone done) {
        const auto it = std::find_if(action.subprograms.cbegin(), action.subprograms.cend(),
                                     [&](const auto& sub) { return sub.name == name; });
        if (it == action.subprograms.cend() || !acceptsWebSocketMessage(*it)) {
            done(false, QStringLiteral("消息处理子程序无效：%1").arg(name));
            return;
        }
        if (it->steps.isEmpty()) { done(true, {}); return; }
        Action slice = action;
        slice.steps = it->steps;
        slice.variables = it->variables;
        auto* child = new ActionRunner(owner);
        child->socketOwner_ = owner;
        child->stateStore_ = owner->stateStore_;
        child->stateDirectory_ = owner->stateDirectory_;
        child->pageLoader_ = owner->pageLoader_;
        child->controlApplication_ = owner->controlApplication_;
        child->inheritInvocationScope(*owner);
        child->instance_=instance;
        child->selfArguments_=history;
        child->callers_=callers;
        child->shellLauncher_ = owner->shellLauncher_;
        connect(channel, &QObject::destroyed, child, &ActionRunner::cancel);
        connect(child, &ActionRunner::adornmentChanged, owner, &ActionRunner::adornmentChanged);
        connect(child, &ActionRunner::finished, child, [child, done](bool ok, const QString& reason) {
            const auto response = ExecutionContext::text(child->variables().value("Response"));
            child->deleteLater();
            done(ok, ok ? response : reason);
        });
        child->startPrepared(slice, target, name, {{"Data", text}}, {}, false, false, extra);
    };
}

void ActionRunner::executeNext()
{
    if (!busy_) return;
    ++executing_;
    const auto executingGuard=qScopeGuard([this]{
        if(--executing_==0 && retired_)deleteLater();
    });
    refreshEachContext();
    if(!source_ && !selectNext())return;
    if(debugMode_ && !debugPermit_){
        const bool hitBreakpoint = !breakpoints_.isEmpty() && breakpoints_.contains(location_);
        const bool hitRunTo = !runToTarget_.isEmpty() && location_ == runToTarget_;
        const bool hitStepDepth = stepTargetDepth_ >= 0 && static_cast<int>(calls_.size()) <= stepTargetDepth_;
        if (hitBreakpoint || hitRunTo || hitStepDepth || !continuous_) {
            continuous_ = false;
            stepTargetDepth_ = -1;
            if (hitRunTo) runToTarget_.clear();
            paused_ = true;
            emit debugPaused(location_, context_.values());
            return;
        }
    }
    debugPermit_=false;paused_=false;
    const bool skipDebug=std::any_of(frames_.cbegin(),frames_.cend(),[](const Frame& frame){return frame.skipDebugOutput;});
    const auto& traceFrame=frames_.last();
    traceStep_=skipDebug?-1:debugLog_.beginStep(*source_,context_,location_,activeScope(),static_cast<int>(frames_.size()-1),
                                               traceFrame.loop?traceFrame.iteration:-1);
    QString error;
    if(!resolveStep(*source_,current_,error)){fail(location_+": "+error);return;}
    nextDelayMs_=current_.postDelayMs;
    const auto step=current_;
    const auto executingRun = runId_;
    const int stepNumber = static_cast<int>(index_ + 1);
    const int count = static_cast<int>(std::max(index_ + 1, action_.steps.size()));
    emit progress(stepNumber, count, stepTypeLabel(step.type));
    if (!busy_ || runId_ != executingRun) return;
    const auto fail=[this](const QString& message){this->fail(location_+": "+message);};
    const auto validation=validateStep(step,false);if(!validation.isEmpty()){fail(validation);return;}
    if(step.type==StepType::RunAction){invokeActionStep(step);return;}
    if((eachParent_ || groupBranch_) && startBranchJob(step))return;
    if(isDataModule(step.type)){
        const auto run=runId_;AdornmentStore adornments(stateDirectory_);ModuleServices services{stateStore_.get(),action_.id,
            [this](const QString& title,QString& value){QInputDialog dialog;
                dialog.setWindowTitle(title.isEmpty()?QStringLiteral("输入状态值"):title);dialog.setLabelText(QStringLiteral("值"));
                connect(this,&ActionRunner::finished,&dialog,&QDialog::reject);
                const bool accepted=dialog.exec()==QDialog::Accepted;value=dialog.textValue();return accepted;},
            [this,run]{return !busy_||runId_!=run;}};
        services.adornmentStore=&adornments;services.adornmentChanged=[this](const ActionAdornment& adornment){emit adornmentChanged(action_.id,adornment);};
        bool reported = false;
        services.networkProgress = [this, run, stepNumber, count, &reported](const QString& label, qint64 bytes, qint64 total) {
            if (!busy_ || runId_ != run) return;
            reported = true;
            emit networkProgress(stepNumber, count, label, bytes, total, 0);
        };
        services.sseLine = [this](const QString& name, const QString& line,
                                  const std::function<bool()>& cancelled, QString& message) {
            return runSseLine(name, line, cancelled, message);
        };
        if (step.type == StepType::WebSocketClient) configureWebSockets(services);
        services.targetWindow=target_;
        services.controlApplication=controlApplication_;
        services.extraContext=&extraContext_;
        const auto revision=backgroundRevision_;
        auto next=context_;const bool success=executeDataModule(step,next,error,services);
        if (!busy_ || runId_ != run) return;
        if (reported) emit networkProgressEnded(0);
        if (!busy_ || runId_ != run) return;
        if(!success || (revision!=backgroundRevision_ && !rebaseAssignments(next,error)) ||
           !commitOutputs(std::move(next),error,traceStep_)){fail(error);return;}
        advance();return;
    }
    if ((step.type == StepType::OpenProgram || step.type == StepType::OpenFile) &&
        step.parameters.value("activateExisting") == "true") {
        const auto running = runningProgram(step.value);
        if (running.running) {
            const auto key = step.parameters.value("activationShortcut").trimmed();
            if (!key.isEmpty()) {
                HotkeySpec shortcut;
                if (!parseActivationShortcut(key, shortcut, error)) { fail(error); return; }
                pasteWait_.restart();
                timer_.disconnect(this);
                connect(&timer_, &QTimer::timeout, this, [this, shortcut, fail] {
                    if (!busy_) return;
                    if (!platform::modifiersReleased() && pasteWait_.elapsed() < 2000) {
                        timer_.start(25);
                        return;
                    }
                    QString message;
                    if (!runningProgram(current_.value).running) {
                        fail(QStringLiteral("程序已退出，未发送激活快捷键。"));
                        return;
                    }
                    if (!sendActivationShortcut(shortcut, message)) { fail(message); return; }
                    advance();
                });
                timer_.start(25);
                return;
            }
            if (!running.window || !platform::restoreWindow(running.window)) {
                fail(QStringLiteral("程序已在运行，但未能激活窗口。可填写该程序的全局激活快捷键。"));
                return;
            }
            advance();
            return;
        }
    }
    switch (step.type) {
    case StepType::OpenProgram: {
        auto directory = step.workingDirectory;
        if (directory == "0") {
            directory = explorerWorkingDirectory(target_);
            if (directory.isEmpty()) {
                fail(QStringLiteral("无法获取目标资源管理器窗口的当前目录。请在文件夹窗口中执行此动作。"));
                return;
            }
        }
        const bool elevated = step.parameters.value("runAsAdmin") == "true";
        const int show=launchShowCommand(step.parameters.value("windowStyle"));
        if (elevated || isShellLaunchTarget(step.value)) {
            const auto arguments = platform::splitArguments(step.arguments);
            const bool launched = shellLauncher_
                ? shellLauncher_(step.value, arguments, directory, elevated, show, error)
                : runProgramWithShellExecute(step.value, arguments, directory, elevated, error, {}, show);
            if (!launched) {
                fail(error);
                return;
            }
        } else {
            QProcess process;
            process.setProgram(step.value.trimmed());
            process.setArguments(platform::splitArguments(step.arguments));
            if(show!=SW_SHOWNORMAL){
                process.setCreateProcessArgumentsModifier([show](QProcess::CreateProcessArguments* args){
                    args->startupInfo->dwFlags|=STARTF_USESHOWWINDOW;
                    args->startupInfo->wShowWindow=static_cast<WORD>(show);
                });
            }
            if (!directory.isEmpty()) process.setWorkingDirectory(directory);
            if (!process.startDetached()) { fail(process.errorString()); return; }
        }
        break;
    }
    case StepType::OpenFolder:
    case StepType::OpenFile:
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(step.value))) {
            fail(step.type == StepType::OpenFile ? QStringLiteral("系统未能打开文件。") : QStringLiteral("系统未能打开文件夹。"));
            return;
        }
        break;
    case StepType::OpenUrl: {
        const auto mode=step.parameters.value("browser");
        const QUrl url(step.value,QUrl::StrictMode);
        if(mode.isEmpty()){
            if(!QDesktopServices::openUrl(url)){fail(QStringLiteral("系统未能打开网页。"));return;}
        }else if(mode=="local"){
            if(!openLocalBrowser(url,error)){fail(error);return;}
        }else{
            const auto path=mode=="foreground"?platform::processImagePath(target_):QString();
            const auto command=browserCommand(step,path,
                QOperatingSystemVersion::current()>=QOperatingSystemVersion::Windows11,error);
            if(command.program.isEmpty()){fail(error);return;}
            const bool launched=shellLauncher_?shellLauncher_(command.program,command.arguments,{},false,SW_SHOWNORMAL,error):
                runProgramWithShellExecute(command.program,command.arguments,{},false,error);
            if(!launched){fail(QStringLiteral("无法启动浏览器 %1。%2").arg(command.program,error));return;}
        }
        break;
    }
    case StepType::CopyText:
        QApplication::clipboard()->setText(step.value);
        if (QApplication::clipboard()->text() != step.value) { fail(QStringLiteral("剪贴板写入失败，请重试。")); return; }
        break;
    case StepType::PasteText:
        if(step.parameters.value("textMode")=="type" || step.parameters.value("appendEnter")=="true"){
            textInput_.disconnect(this);
            connect(&textInput_,&InputSequence::finished,this,[this,executingRun](bool ok,const QString& message){
                if(!busy_ || executingRun!=runId_)return;
                if(ok)advance();
                else this->fail(location_+": "+message);
            });
            auto commands=textInputCommands(step.value,step.parameters.value("textMode","paste")=="paste",
                                            step.parameters.value("appendEnter")=="true");
            if(!textInput_.start(std::move(commands),target_,error))fail(error);
            return;
        }
        // Preserve legacy clipboard writes even when the target is no longer available.
        if (!step.value.isEmpty()) {
            QApplication::clipboard()->setText(step.value);
            if (QApplication::clipboard()->text() != step.value) { fail(QStringLiteral("剪贴板写入失败，请重试。")); return; }
        }
        if (!platform::restoreWindow(target_)) { fail(QStringLiteral("未找到可恢复的目标窗口。可先在目标应用中按热键呼出面板，再运行动作。")); return; }
        pasteWait_.restart();
        timer_.disconnect(this);
        connect(&timer_, &QTimer::timeout, this, &ActionRunner::pollPaste);
        timer_.start(120);
        return;
    case StepType::SendKeys:
        if (!platform::restoreWindow(target_)) { fail(QStringLiteral("未找到可恢复的目标窗口。")); return; }
        pasteWait_.restart();
        timer_.disconnect(this); connect(&timer_, &QTimer::timeout, this, &ActionRunner::pollPaste); timer_.start(120);
        return;
    case StepType::RunScript:
        runScript(step); return;
    case StepType::LoadPage:
        if (!pageLoader_ || !pageLoader_(step.value, error)) { fail(error.isEmpty() ? QStringLiteral("动作页不可用。") : error); return; }
        break;
    case StepType::Wait:
        timer_.disconnect(this);connect(&timer_,&QTimer::timeout,this,&ActionRunner::advance);timer_.start(step.value.toInt());return;
    case StepType::Assign: {
        auto next=context_;
        if(!next.executeAssignment(*source_,error) || !commitOutputs(std::move(next),error,traceStep_)){
            fail(error);
            return;
        }
        break;
    }
    case StepType::GetClipboard:
        if(!storeOutput(step.output,QApplication::clipboard()->text(),error,traceStep_)){fail(error);return;}break;
    case StepType::IfOnly:
    case StepType::If: {
        QVariant value;bool condition=false;
        if(!context_.resolve(source_->value,value,error)||!ExecutionContext::boolean(value,condition)){fail(error.isEmpty()?QStringLiteral("如果条件需要布尔值。"):error);return;}
        frames_.append(Frame{condition?&source_->children:&source_->otherwise,0,nullptr,0,0,{},false,location_+(condition?QStringLiteral("/如果"):QStringLiteral("/否则")),false,step.postDelayMs,traceStep_});traceStep_=-1;nextDelayMs_=0;break;
    }
    case StepType::Group: {
        const auto mode=step.parameters.value("executionMode","sequential");
        if(mode=="parallel" || mode=="waitAny"){
            if(inheritedDepth_+frames_.size()>=64){fail(QStringLiteral("多线程步骤组调用深度超过 64。"));return;}
            launchGroup(mode=="waitAny");
            return;
        }
        frames_.append(Frame{&source_->children,0,nullptr,0,0,{},false,location_,step.parameters.value("ignoreErrors","false")=="true",step.postDelayMs,traceStep_,step.parameters.value("skipDebugOutput","false")=="true",source_});
        traceStep_=-1;
        nextDelayMs_=0;
        break;
    }
    case StepType::Repeat:
    case StepType::Each: {
        QVariant value;if(!context_.resolve(source_->value,value,error)){fail(error);return;}
        Frame frame;frame.steps=&source_->children;frame.loop=source_;frame.path=location_;frame.postDelayMs=step.postDelayMs;
        if(step.type==StepType::Repeat){bool ok=false;const double number=value.toDouble(&ok);
            if(!ok||!std::isfinite(number)||std::floor(number)!=number||number<-1||number>9007199254740991.0){fail(QStringLiteral("循环次数需要 -1 或非负整数。"));return;}frame.total=static_cast<qint64>(number);
        }else{
            if(value.metaType().id()!=QMetaType::QVariantList){fail(QStringLiteral("每个模块需要列表变量。"));return;}
            if(step.parameters.value("useThreads")=="true"){
                if(inheritedDepth_+frames_.size()>=64){fail(QStringLiteral("多线程循环调用深度超过 64。"));return;}
                launchEach(value.toList());
                return;
            }
            frame.items=value.toList();frame.total=frame.items.size();
        }
        frame.trace=traceStep_;traceStep_=-1;frames_.append(frame);nextDelayMs_=0;if(!startIteration())return;break;
    }
    case StepType::Break:
    case StepType::Continue: {
        int loop=-1;
        for(int i=static_cast<int>(frames_.size())-1;i>=0;--i){if(frames_[i].call)break;if(frames_[i].loop){loop=i;break;}}
        if(loop<0 && eachParent_ && calls_.isEmpty()){
            if(step.type==StepType::Break)eachExit_=Exit::Break;
            closeFrameTrace(0,"stopped");
            frames_.clear();
            break;
        }
        if(loop<0){fail(QStringLiteral("当前步骤没有所在循环。"));return;}
        if(step.type==StepType::Break)nextDelayMs_+=frames_[loop].postDelayMs;
        closeFrameTrace(step.type==StepType::Break?loop:loop+1,"stopped");
        frames_.resize(step.type==StepType::Break?loop:loop+1);
        if(step.type==StepType::Continue)frames_.last().next=frames_.last().steps->size();break;
    }
    case StepType::Return:handleReturn(step);return;
    case StepType::CallSubprogram: {
        const bool stopOnError=step.parameters.value("stopOnError","true")=="true";
        const auto successOutput=step.parameters.value("isSuccess");
        const auto failCall=[&](const QString& message){
            // Input binding can fail before there is a call frame to unwind.
            QString bindingError;
            if(!storeOutput(successOutput,false,bindingError,traceStep_)){fail(bindingError);return;}
            if(stopOnError)fail(message);
            else{endTrace("error",message);advance();}
        };
        const Subprogram* sub=nullptr;for(const auto& candidate:action_.subprograms)if(candidate.name==source_->value){sub=&candidate;break;}
        if(!sub){failCall(QStringLiteral("子程序不存在。"));return;}
        if(inheritedDepth_+frames_.size()>=64){failCall(QStringLiteral("子程序调用深度超过 64。"));return;}
        ExecutionContext local;if(!local.initialize(sub->variables,error)){failCall(error);return;}
        for(auto it=source_->inputs.cbegin();it!=source_->inputs.cend();++it){
            if(!local.bindInput(it.key(),context_,it.value(),error)){failCall(error);return;}
        }
        local.clearAssignments();
        calls_.append({frames_.size(),context_,source_->outputs,sub->name,stopOnError,++nextScope_,successOutput});
        context_=std::move(local);
        frames_.append(Frame{&sub->steps,0,nullptr,0,0,{},true,QStringLiteral("子程序/")+sub->name,
                             false,step.postDelayMs,traceStep_,step.parameters.value("skipDebugOutput")=="true"});
        traceStep_=-1;nextDelayMs_=0;break;
    }
    case StepType::Comment:break;
    default:fail(QStringLiteral("模块未实现。"));return;
    }
    advance();
}
void ActionRunner::handleReturn(const Step& step)
{
    const bool stopAction=step.parameters.value("operation","default")=="action";
    if(!stopAction && leaveIgnoringGroup(step))return;
    const bool stopHere=stopAction || calls_.isEmpty();
    if(stopHere){
        returnValue_=step.value;
        eachExit_=stopAction?Exit::StopAction:Exit::Return;
    }
    if(step.parameters.value("markError","false")=="true"){
        const auto message=step.value.isEmpty()?QStringLiteral("停止模块标记为出错。"):step.value;
        if(stopHere)finish(false,location_+": "+message);else fail(location_+": "+message);
        return;
    }
    if(stopHere){finish(true,QStringLiteral("“%1”已返回").arg(action_.title));return;}
    endTrace();
    if(returnFromSubprogram())advance();
}

void ActionRunner::advance()
{
    endTrace();
    ++index_;source_=nullptr;emit variablesChanged(context_.values());
    if(!busy_)return;
    const auto delay=nextDelayMs_;nextDelayMs_=0;scheduleNext(delay);
}
void ActionRunner::scheduleNext(int delayMs)
{
    timer_.disconnect(this);connect(&timer_,&QTimer::timeout,this,&ActionRunner::executeNext);timer_.start(delayMs);
}
void ActionRunner::resume(){if(!busy_||!paused_)return;continuous_=true;stepTargetDepth_=-1;debugPermit_=true;paused_=false;timer_.start(0);}
void ActionRunner::stepOnce(){if(!busy_||!paused_)return;continuous_=false;stepTargetDepth_=-1;debugPermit_=true;paused_=false;timer_.start(0);}
void ActionRunner::stepOver(){if(!busy_||!paused_)return;continuous_=true;stepTargetDepth_=static_cast<int>(calls_.size());debugPermit_=true;paused_=false;timer_.start(0);}
void ActionRunner::stepOut(){if(!busy_||!paused_)return;continuous_=true;stepTargetDepth_=std::max(0,static_cast<int>(calls_.size())-1);debugPermit_=true;paused_=false;timer_.start(0);}
void ActionRunner::runToLocation(const QString& location){if(!busy_||!paused_)return;runToTarget_=location;continuous_=true;stepTargetDepth_=-1;debugPermit_=true;paused_=false;timer_.start(0);}
QStringList ActionRunner::callStack() const
{
    QStringList stack;
    stack.append(rootScope_.isEmpty() ? QStringLiteral("主程序") : QStringLiteral("子程序/") + rootScope_);
    for (const auto& call : calls_)
        stack.append(QStringLiteral("子程序/") + call.scope);
    return stack;
}
QString ActionRunner::activeScope()const{return calls_.isEmpty()?rootScope_:calls_.last().scope;}
bool ActionRunner::returnFromSubprogram()
{
    if(calls_.isEmpty())return true;
    const auto call=calls_.last();auto restored=call.caller;QString error;
    for(auto it=call.outputs.cbegin();it!=call.outputs.cend();++it){
        if(!restored.assign(it.value(),context_.values().value(it.key()),error)){fail(error);return false;}
    }
    // Publish the success flag together with the converted output values.
    if(!call.successOutput.isEmpty() && !restored.assign(call.successOutput,true,error)){fail(error);return false;}
    if(calls_.size()==1 && !saveOutputs(restored,error)){fail(error);return false;}
    nextDelayMs_+=frames_[call.frameIndex].postDelayMs;
    closeFrameTrace(call.frameIndex+1,"stopped");
    debugLog_.captureOutputs(frames_[call.frameIndex].trace,restored);
    restored.clearAssignments();context_=std::move(restored);
    debugLog_.endStep(frames_[call.frameIndex].trace,context_,"ok");frames_.resize(call.frameIndex);calls_.removeLast();return true;
}
bool ActionRunner::storeOutput(const QString& name,const QVariant& value,QString& error,int trace)
{
    if(name.isEmpty())return true;
    auto next=context_;if(!next.assign(name,value,error))return false;
    return commitOutputs(std::move(next),error,trace);
}
bool ActionRunner::commitOutputs(ExecutionContext next,QString& error,int trace)
{
    return commitScope(std::move(next),calls_.size(),error,trace);
}
bool ActionRunner::commitScope(ExecutionContext next,qsizetype depth,QString& error,int trace)
{
    const auto scopeAt=[this](qsizetype index)->ExecutionContext&{
        return index==calls_.size()?context_:calls_[index].caller;
    };
    // Stage the only fallible publication first. On failure no caller, local
    // alias or debugger snapshot may observe the partially completed step.
    if(depth==0){
        if(!saveOutputs(next,error))return false;
    }else if(!next.mutations().isEmpty()){
        auto root=scopeAt(0);
        root.applyMutations(next.mutations());
        if(!root.assignedVariables().isEmpty() && !saveOutputs(root,error))return false;
        root.clearAssignments();
        scopeAt(0)=std::move(root);
    }
    if(!next.mutations().isEmpty()){
        for(qsizetype i=1;i<=calls_.size();++i){
            if(i==depth)continue;
            auto& scope=scopeAt(i);
            scope.applyMutations(next.mutations());
            scope.clearAssignments();
        }
    }
    // Only a successfully published binding is an output, even if the value
    // stayed the same. Background merges never inherit an unrelated step ID.
    debugLog_.captureOutputs(trace,next);
    next.clearAssignments();
    scopeAt(depth)=std::move(next);
    return true;
}
bool ActionRunner::saveOutputs(const ExecutionContext& next,QString& error)
{
    if(eachParent_ && !publishEachOutputs(next,error))return false;
    if(groupBranch_)next.collectChanges(branchOutputs_);
    if(persistState_&&!stateStore_->saveAssigned(action_,next,error)){
        error=QStringLiteral("状态保存失败：%1").arg(error);return false;
    }
    return true;
}
bool ActionRunner::resolveStep(const Step& source,Step& result,QString& error)
{
    result=source;
    if(isDataModule(source.type))return true;
    if(source.type==StepType::Assign||isConditional(source.type)||source.type==StepType::Repeat||source.type==StepType::Each||source.type==StepType::CallSubprogram||source.type==StepType::Comment||source.type==StepType::Group)return true;
    QVariant value;
    for(auto pair:{qMakePair(&source.value,&result.value),qMakePair(&source.arguments,&result.arguments),qMakePair(&source.workingDirectory,&result.workingDirectory)}){
        if(!context_.resolve(*pair.first,value,error))return false;*pair.second=ExecutionContext::text(value);
    }
    if(source.type==StepType::OpenUrl && source.parameters.value("browser")=="custom"){
        if(!context_.resolve(source.parameters.value("browserPath").trimmed(),value,error))return false;
        result.parameters["browserPath"]=ExecutionContext::text(value).trimmed();
    }
    const bool program = result.type == StepType::OpenProgram;
    if (!program && result.type != StepType::OpenFile && result.type != StepType::OpenFolder) return true;
    if (result.value.trimmed().isEmpty() || result.value.contains(QChar::Null)) {
        error = QStringLiteral("启动路径为空或包含无效字符。");
        return false;
    }
    // Stop at the first matching target. Never try a different path after a launch error.
    if(program)result.value=result.value.trimmed();
    auto executable=program?locateProgram(result.value):QString();
    const auto protocol=[](const QString& target){
        const QUrl url(target,QUrl::StrictMode);
        return url.isValid() && url.scheme().size()>1 && !url.isLocalFile();
    };
    if(executable.isEmpty() && !QFileInfo::exists(result.value) && !(program && protocol(result.value))){
        const auto candidates=fallbackPaths(source.parameters.value("fallbackPath"));
        QString firstError;
        bool found=false;
        for(const auto& line:candidates){
            QString message;
            if(!context_.resolve(line,value,message)){
                if(firstError.isEmpty())firstError=message;
                continue;
            }
            const auto path=ExecutionContext::text(value).trimmed();
            if(path.isEmpty() || path.contains(QChar::Null) || path.contains('\n') || path.contains('\r'))continue;
            if(program){
                executable=locateProgram(path);
                if(executable.isEmpty() && !protocol(path))continue;
            }else if(result.type==StepType::OpenFolder?!QFileInfo(path).isDir():!QFileInfo(path).isFile())continue;
            result.value=path;
            found=true;
            break;
        }
        if(!found && !candidates.isEmpty()){
            error=firstError.isEmpty()?QStringLiteral("找不到主路径或可用的备用路径：%1").arg(result.value):firstError;
            return false;
        }
    }
    if (!program) return true;
    if (!executable.isEmpty()) result.value = executable;
    if (result.workingDirectory == "1") {
        if (executable.isEmpty()) {
            error = QStringLiteral("找不到程序所在目录：%1").arg(result.value);
            return false;
        }
        const QFileInfo selected(executable);
        result.workingDirectory=selected.isDir()?selected.absoluteFilePath():selected.absolutePath();
    }
    return true;
}
bool ActionRunner::startIteration()
{
    if(frames_.isEmpty())return true;auto& frame=frames_.last();const auto* loop=frame.loop;if(!loop)return true;QString error;
    auto next=context_;
    bool stop=false;
    if(frame.total!=-1 && frame.iteration>=frame.total){debugLog_.endStep(frame.trace,context_,"ok");nextDelayMs_+=frame.postDelayMs;frames_.removeLast();return true;}
    if(loop->type==StepType::Repeat && !loop->arguments.isEmpty()){
        QVariant condition;if(!context_.resolve(loop->arguments,condition,error)||!ExecutionContext::boolean(condition,stop)){fail(error.isEmpty()?QStringLiteral("中止条件需要布尔值。"):error);return false;}
        if(stop){debugLog_.endStep(frame.trace,context_,"ok");nextDelayMs_+=frame.postDelayMs;frames_.removeLast();return true;}
    }
    if(loop->type==StepType::Repeat){
        qint64 start=0;
        if(!loop->workingDirectory.isEmpty()){
            QVariant value;bool ok=false;if(!context_.resolve(loop->workingDirectory,value,error)){fail(error);return false;}
            const double number=value.toDouble(&ok);
            if(!ok||!std::isfinite(number)||std::floor(number)!=number||number< -9007199254740991.0||number>9007199254740991.0){fail(QStringLiteral("计数开始值需要整数。"));return false;}
            start=static_cast<qint64>(number);
        }
        if(start>9007199254740991LL-frame.iteration || start< -9007199254740991LL){fail(QStringLiteral("循环计数超出范围。"));return false;}
        if(!loop->output.isEmpty()&&!next.assign(loop->output,start+frame.iteration,error)){fail(error);return false;}
    }else{
        if((!loop->output.isEmpty()&&!next.assign(loop->output,frame.items[frame.iteration],error))||
           (!loop->secondaryOutput.isEmpty()&&!next.assign(loop->secondaryOutput,frame.iteration,error))){fail(error);return false;}
    }
    if(!commitOutputs(std::move(next),error,frame.trace)){fail(error);return false;}
    frame.next=0;return true;
}
bool ActionRunner::selectNext()
{
    for(int work=0;work<128 && busy_;++work){
        if(nextDelayMs_>0){const auto delay=nextDelayMs_;nextDelayMs_=0;scheduleNext(delay);return false;}
        if(frames_.isEmpty()){finish(true,QStringLiteral("“%1”已完成").arg(action_.title));return false;}
        auto& frame=frames_.last();
        if(frame.next>=frame.steps->size()){
            if(frame.loop){++frame.iteration;if(!startIteration())return false;}
            else if(frame.call){if(!returnFromSubprogram())return false;}
            else {
                const auto completed=frames_.takeLast();
                QString error;
                if(completed.group && !commitGroupResult(*completed.group,{},error,completed.trace)){
                    debugLog_.endStep(completed.trace,context_,"error",error);
                    fail(completed.path+": "+error);
                    return false;
                }
                debugLog_.endStep(completed.trace,context_,"ok");
                nextDelayMs_+=completed.postDelayMs;
            }
            continue;
        }
        const auto index=frame.next++;const auto* next=&(*frame.steps)[index];if(!next->enabled)continue;
        source_=next;
        location_=frames_.size()==1 && index<selectionLocations_.size()
            ?selectionLocations_.at(index):frame.path+QStringLiteral("/%1").arg(index+1);
        return true;
    }
    timer_.start(0);return false;
}

void ActionRunner::pollPaste()
{
    if (!busy_) return;
    if (!platform::isForeground(target_)) {
        fail(QStringLiteral("第 %1 步：窗口焦点已变化，未发送粘贴按键。").arg(index_ + 1));
        return;
    }
    if (!platform::modifiersReleased()) {
        if (pasteWait_.elapsed() > 2000) { fail(QStringLiteral("请松开 Ctrl / Alt / Shift / Win 后重试。")); return; }
        timer_.start(25);
        return;
    }
    QString error;
    const bool ok = current_.type == StepType::SendKeys
        ? platform::sendKeys(target_, current_.value, error) : platform::paste(target_, error);
    if (!ok) { fail(QStringLiteral("第 %1 步：%2").arg(index_ + 1).arg(error)); return; }
    advance();
}

void ActionRunner::runScript(const Step& step)
{
    scriptDirectory_ = std::make_unique<QTemporaryDir>(QDir::tempPath()+"/ActionPanel-script-XXXXXX");
    if (!scriptDirectory_->isValid()) { fail(QStringLiteral("创建脚本临时目录失败。")); return; }
    QString program, suffix; QStringList arguments; QByteArray bytes=step.value.toUtf8();
    if(step.arguments=="powershell"){
        program=QDir::fromNativeSeparators(qEnvironmentVariable("SystemRoot"))+"/System32/WindowsPowerShell/v1.0/powershell.exe";
        suffix=".ps1";arguments={"-NoLogo","-NoProfile","-NonInteractive","-File"};bytes.prepend("\xEF\xBB\xBF");
    }else if(step.arguments=="cmd"){
        program=QDir::fromNativeSeparators(qEnvironmentVariable("SystemRoot"))+"/System32/cmd.exe";suffix=".cmd";arguments={"/D","/C"};
        bytes=QByteArray("@chcp 65001 >nul\r\n")+bytes;
    }else if(step.arguments=="python"){
        program=QStandardPaths::findExecutable("python.exe");suffix=".py";
    }else{
        program=QDir::fromNativeSeparators(qEnvironmentVariable("SystemRoot"))+"/System32/cscript.exe";
        suffix=step.arguments=="javascript" ? ".js" : ".vbs"; arguments={"//Nologo"};
        bytes=QByteArray("\xFF\xFE",2);
        for(const auto ch:step.value){bytes.append(static_cast<char>(ch.unicode()&0xff));bytes.append(static_cast<char>(ch.unicode()>>8));}
    }
    if(program.isEmpty() || !QFileInfo::exists(program)){fail(QStringLiteral("未找到 %1 脚本解释器。").arg(step.arguments));return;}
    const auto path=scriptDirectory_->filePath("action"+suffix);QFile file(path);
    if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()){file.close();fail(QStringLiteral("写入脚本临时文件失败。"));return;}file.close();
    arguments.append(QDir::toNativeSeparators(path));script_.disconnect(this);scriptError_.clear();
    script_.setProgram(program);script_.setArguments(arguments);script_.setWorkingDirectory(step.workingDirectory);
    script_.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) { args->flags |= CREATE_NO_WINDOW; });
    connect(&script_,&QProcess::readyReadStandardOutput,this,[this]{script_.readAllStandardOutput();});
    connect(&script_,&QProcess::readyReadStandardError,this,[this]{
        const auto bytes=script_.readAllStandardError();if(scriptError_.size()<4096)scriptError_.append(bytes.left(4096-scriptError_.size()));
    });
    connect(&script_,&QProcess::errorOccurred,this,[this](QProcess::ProcessError error){
        if(busy_ && error==QProcess::FailedToStart)fail(QStringLiteral("脚本启动失败：%1").arg(script_.errorString()));
    });
    connect(&script_,&QProcess::finished,this,[this](int exitCode,QProcess::ExitStatus status){
        if(!busy_)return;
        if(status!=QProcess::NormalExit || exitCode!=0){fail(QStringLiteral("脚本退出码 %1：%2").arg(exitCode).arg(QString::fromLocal8Bit(scriptError_).left(700)));return;}
        script_.disconnect(this);scriptDirectory_.reset();advance();
    });
    script_.start();
}

} // namespace ap
