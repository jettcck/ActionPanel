#include "actionrunner.h"
#include "datamodules.h"
#include "websocketpool.h"
#include "explorerselection.h"
#include "launchactivation.h"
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
#include <QProcess>
#include <QStandardPaths>
#include <QSet>
#include <QThread>
#include <QUrl>
#include <future>
#include <atomic>
#include <QScopeGuard>
#include <QScopedValueRollback>
#include <vector>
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
    if (!normalized.contains('/') && !normalized.contains(':'))
        return QStandardPaths::findExecutable(path);
    const QFileInfo file(normalized);
    if (file.exists()) return file.isFile() ? file.absoluteFilePath() : QString();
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
    stopEach();
    script_.disconnect(this);
    if(script_.state()!=QProcess::NotRunning){script_.kill();script_.waitForFinished(1000);}
}

bool ActionRunner::setStateDirectory(const QString& directory)
{
    if(busy_)return false;
    if(stateStore_){if(directory==stateDirectory_)return true;QString error;if(!stateStore_->flush(error)){emit stateFlushFailed(error);return false;}}
    if (webSockets_) webSockets_->clear();
    stateDirectory_=directory;stateStore_=std::make_shared<VariableStateStore>(directory,VariableStateStore::WriteMode::Deferred);
    connect(stateStore_.get(),&VariableStateStore::flushFailed,this,&ActionRunner::stateFlushFailed);return true;
}
bool ActionRunner::clearActionData(const QString& id,QString& error)
{
    if(busy_){error=QStringLiteral("动作正在运行，结束后可删除动作数据。");return false;}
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

bool ActionRunner::startSelection(const Action& action,const QVector<Step>& steps,const QString& scope,const QVariantMap& values,platform::Window target)
{
    if(busy_||script_.state()!=QProcess::NotRunning)return false;
    debugLog_.beginRun(action,false);traceStep_=-1;
    Action slice=action;slice.steps=steps;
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
    slice.subprograms.clear();for(const auto& sub:action.subprograms)if(reachable.contains(sub.name))slice.subprograms.append(sub);
    return startPrepared(slice,target,scope,values,values.value("quicker_in_param").toString(),false,false,{});
}

bool ActionRunner::startPrepared(const Action& action,platform::Window target,const QString& scope,const QVariantMap& values,
                                 const QString& parameters,bool writeParameterVariables,bool persistState,
                                 const ActionExtraContextData& extraContext)
{
    if (busy_ || script_.state() != QProcess::NotRunning) return false;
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
    debugLog_.beginRun(action_,debugMode_);traceStep_=-1;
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
    if (busy_) {endTrace("cancelled");closeFrameTrace(0,"cancelled");finish(false, QStringLiteral("已取消；已经完成的步骤保留。"));}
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

void ActionRunner::fail(const QString& message)
{
    endTrace("error",message);
    script_.disconnect(this);
    if(script_.state()==QProcess::NotRunning)scriptDirectory_.reset();
    // Visit groups and call boundaries in execution order, restoring each scope.
    while(!frames_.isEmpty()){
        const auto index=frames_.size()-1;
        if(frames_.last().ignoreErrors){closeFrameTrace(index,"ignored",message);nextDelayMs_=frames_.last().postDelayMs;frames_.resize(index);advance();return;}
        if(frames_.last().call){
            const auto delay=frames_.last().postDelayMs;
            auto call=calls_.takeLast();context_=std::move(call.caller);closeFrameTrace(index,"error",message);frames_.resize(call.frameIndex);
            if(!call.stopOnError){nextDelayMs_=delay;advance();return;}
        }else{
            closeFrameTrace(index,"error",message);
            frames_.removeLast();
        }
    }
    finish(false,message);
}

bool ActionRunner::leaveIgnoringGroup()
{
    for(qsizetype i=frames_.size();i>0;--i){
        if(frames_[i-1].call)break;
        if(frames_[i-1].ignoreErrors){endTrace();closeFrameTrace(i-1,"stopped");nextDelayMs_=frames_[i-1].postDelayMs;frames_.resize(i-1);advance();return true;}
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
    services.webSocketMessage = [owner, action = action_, target = target_, extra = extraContext_]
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
    traceStep_=skipDebug?-1:debugLog_.beginStep(*source_,context_,location_,activeScope(),static_cast<int>(frames_.size()-1));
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
    if(eachParent_ && startEachJob(step))return;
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
        QString mutation;
        auto next=context_;const bool success=executeDataModule(step,next,error,services,&mutation);
        if (!busy_ || runId_ != run) return;
        if (reported) emit networkProgressEnded(0);
        if (!busy_ || runId_ != run) return;
        if(!success||!commitOutputs(std::move(next),error,calls_.isEmpty(),mutation)){fail(error);return;}advance();return;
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
        if (elevated || isShellLaunchTarget(step.value)) {
            const auto arguments = platform::splitArguments(step.arguments);
            const bool launched = shellLauncher_
                ? shellLauncher_(step.value, arguments, directory, elevated, error)
                : (elevated
                    ? runProgramAsAdministrator(step.value, arguments, directory, error)
                    : runProgramWithShellExecute(step.value, arguments, directory, false, error));
            if (!launched) {
                fail(error);
                return;
            }
        } else {
            QProcess process;
            process.setProgram(step.value.trimmed());
            process.setArguments(platform::splitArguments(step.arguments));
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
    case StepType::OpenUrl:
        if (!QDesktopServices::openUrl(QUrl(step.value))) { fail(QStringLiteral("系统未能打开网页。")); return; }
        break;
    case StepType::CopyText:
        QApplication::clipboard()->setText(step.value);
        if (QApplication::clipboard()->text() != step.value) { fail(QStringLiteral("剪贴板写入失败，请重试。")); return; }
        break;
    case StepType::PasteText:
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
        if(!next.executeAssignment(*source_,error) || !commitOutputs(std::move(next),error,calls_.isEmpty())){
            fail(error);
            return;
        }
        break;
    }
    case StepType::GetClipboard:
        if(!storeOutput(step.output,QApplication::clipboard()->text(),error)){fail(error);return;}break;
    case StepType::IfOnly:
    case StepType::If: {
        QVariant value;bool condition=false;
        if(!context_.resolve(source_->value,value,error)||!ExecutionContext::boolean(value,condition)){fail(error.isEmpty()?QStringLiteral("如果条件需要布尔值。"):error);return;}
        frames_.append(Frame{condition?&source_->children:&source_->otherwise,0,nullptr,0,0,{},false,location_+(condition?QStringLiteral("/如果"):QStringLiteral("/否则")),false,step.postDelayMs,traceStep_});traceStep_=-1;nextDelayMs_=0;break;
    }
    case StepType::Group: {
        const QString mode = step.parameters.value(QStringLiteral("executionMode"), QStringLiteral("sequential"));
        if ((mode == QStringLiteral("parallel") || mode == QStringLiteral("waitAny")) && !source_->children.isEmpty()) {
            const bool waitAny = (mode == QStringLiteral("waitAny"));
            const bool ignoreErrors = step.parameters.value(QStringLiteral("ignoreErrors"), QStringLiteral("false")) == QStringLiteral("true");
            // Execute independent child steps concurrently via std::async (for data modules / waits / comments)
            // and merge outputs deterministically on completion.
            struct BranchOutcome {
                bool ok = true;
                QString error;
                QVariantMap assigned;
            };
            const auto run = runId_;
            std::vector<std::future<BranchOutcome>> futures;
            futures.reserve(static_cast<size_t>(source_->children.size()));
            // Only the GUI thread touches the runner. Invalidate queued progress before joining workers.
            const auto stopped = std::make_shared<std::atomic_bool>(false);
            // A nested line handler can keep the outer GUI polling loop suspended.
            // Publish the winning branch from its worker so the handler can stop immediately.
            const auto winner = std::make_shared<std::atomic_int>(0);
            const auto stopWorkers = qScopeGuard([stopped] { stopped->store(true); });
            // Access this set only on the GUI thread, including in queued callbacks.
            const auto finishedBranches = std::make_shared<QSet<int>>();
            const ExecutionContext baseCtx = context_;
            const auto baseTarget = target_;
            const auto baseExtra = extraContext_;
            const QString actId = action_.id;
            for (const auto& child : source_->children) {
                if (!child.enabled) continue;
                const int branch = static_cast<int>(futures.size()) + 1;
                // UI controls and named sockets stay on the runner's Qt thread.
                // Their promises participate in the same ordered merge and waitAny race.
                if (child.type == StepType::SearchControl || (child.type == StepType::WebSocketClient &&
                    QStringList{"connect","send","status","close","broadcast","broadcastFile","broadcastBase64"}.contains(child.parameters.value("operation")))) {
                    auto result = std::make_shared<std::promise<BranchOutcome>>();
                    futures.push_back(result->get_future());
                    QMetaObject::invokeMethod(this, [this, run, child, baseCtx, actId, branch,
                                                    waitAny, stopped, winner, result] {
                        const auto interrupted = [this, run, stopped, winner, branch] {
                            const int first = winner->load();
                            return stopped->load() || !busy_ || runId_ != run || (first && first != branch);
                        };
                        if (interrupted()) return;
                        auto ctx = baseCtx;
                        ctx.clearAssignments();
                        ModuleServices services;
                        services.actionId = actId;
                        services.cancelled = interrupted;
                        services.targetWindow = target_;
                        if (child.type == StepType::SearchControl) services.controlApplication = controlApplication_;
                        else configureWebSockets(services);
                        BranchOutcome out;
                        out.ok = executeDataModule(child, ctx, out.error, services);
                        if (out.ok) for (const auto& name : ctx.assignedVariables())
                            out.assigned.insert(name, ctx.values().value(name));
                        int first = 0;
                        if (waitAny) winner->compare_exchange_strong(first, branch);
                        result->set_value(std::move(out));
                    }, Qt::QueuedConnection);
                    continue;
                }
                futures.push_back(std::async(std::launch::async, [this, child, baseCtx, baseTarget, baseExtra,
                        actId, run, stepNumber, count, stopped, branch, finishedBranches, winner, waitAny]() -> BranchOutcome {
                    const auto signalCompletion = qScopeGuard([&] {
                        int first = 0;
                        if (waitAny) winner->compare_exchange_strong(first, branch);
                    });
                    const auto interrupted = [stopped, winner, branch] {
                        const int completed = winner->load();
                        return stopped->load() || (completed != 0 && completed != branch);
                    };
                    BranchOutcome out;
                    ExecutionContext ctx = baseCtx;
                    ctx.clearAssignments();
                    if (child.type == StepType::Wait) {
                        const int delay = std::clamp(child.value.toInt(), 0, 60000);
                        QElapsedTimer clock;
                        clock.start();
                        while (!interrupted()) {
                            const auto left = delay - clock.elapsed();
                            if (left <= 0) break;
                            QThread::msleep(static_cast<unsigned long>(std::min<qint64>(left, 10)));
                        }
                        return out;
                    }
                    if (child.type == StepType::Assign) {
                        if (!ctx.executeAssignment(child, out.error)) {
                            out.ok = false;
                            return out;
                        }
                        for (const auto& k : ctx.assignedVariables())
                            out.assigned.insert(k, ctx.values().value(k));
                        return out;
                    }
                    if (isDataModule(child.type)) {
                        ModuleServices svc;
                        svc.actionId = actId;
                        svc.targetWindow = baseTarget;
                        svc.extraContext = &baseExtra;
                        if (child.type == StepType::WebSocketClient) svc.cancelled = interrupted;
                        if (child.type == StepType::HttpRequest || child.type == StepType::FileTransfer) {
                            svc.cancelled = interrupted;
                            // GUI-dependent steps must run on the runner thread. A worker must also
                            // be able to leave while the GUI is joining cancelled parallel branches.
                            svc.sseLine = [this, interrupted, run](const QString& name, const QString& line,
                                    const std::function<bool()>& cancelled, QString& errorText) {
                                auto result = std::make_shared<std::promise<QString>>();
                                auto future = result->get_future();
                                auto abandoned = std::make_shared<std::atomic_bool>(false);
                                QMetaObject::invokeMethod(this, [this, interrupted, run, name, line, result, abandoned] {
                                    const auto stale = [this, interrupted, run, abandoned] {
                                        return interrupted() || abandoned->load() || !busy_ || runId_ != run;
                                    };
                                    QString message;
                                    if (!runSseLine(name, line, stale, message) && message.isEmpty())
                                        message = QStringLiteral("SSE 子程序已取消。");
                                    result->set_value(message);
                                }, Qt::QueuedConnection);
                                while (future.wait_for(std::chrono::milliseconds(10)) != std::future_status::ready) {
                                    if (cancelled()) {
                                        abandoned->store(true);
                                        return false;
                                    }
                                }
                                errorText = future.get();
                                return errorText.isEmpty();
                            };
                            svc.networkProgress = [this, stopped, run, stepNumber, count, branch, finishedBranches]
                                (const QString& label, qint64 bytes, qint64 total) {
                                QMetaObject::invokeMethod(this, [this, stopped, run, stepNumber, count, branch,
                                                                finishedBranches, label, bytes, total] {
                                    if (!stopped->load() && busy_ && runId_ == run && !finishedBranches->contains(branch))
                                        emit networkProgress(stepNumber, count, label, bytes, total, branch);
                                }, Qt::QueuedConnection);
                            };
                        }
                        if (!executeDataModule(child, ctx, out.error, svc)) {
                            out.ok = false;
                            return out;
                        }
                        for (const auto& k : ctx.assignedVariables())
                            out.assigned.insert(k, ctx.values().value(k));
                        return out;
                    }
                    return out;
                }));
            }
            // Wait for all or any while pumping Qt events and checking cancellation
            std::vector<bool> done(futures.size(), false);
            size_t finishedCount = 0;
            while (finishedCount < futures.size()) {
                if (!busy_ || runId_ != run) return;
                for (size_t i = 0; i < futures.size(); ++i) {
                    if (waitAny && winner->load() != static_cast<int>(i + 1)) continue;
                    if (!done[i] && futures[i].wait_for(std::chrono::milliseconds(0)) == std::future_status::ready) {
                        done[i] = true;
                        ++finishedCount;
                        const int branch = static_cast<int>(i) + 1;
                        finishedBranches->insert(branch);
                        emit networkProgressEnded(branch);
                        if (!busy_ || runId_ != run) return;
                    }
                }
                if (waitAny && finishedCount > 0)
                    break;
                QCoreApplication::processEvents(QEventLoop::AllEvents, 15);
                if (finishedCount < futures.size())
                    QThread::msleep(5);
            }
            stopped->store(true);
            if (!busy_ || runId_ != run) return;
            // Drop the remaining progress rows when waitAny returns early.
            if (waitAny && finishedCount < futures.size()) emit networkProgressEnded(-1);
            if (!busy_ || runId_ != run) return;
            auto merged = context_;
            QString firstErr;
            for (size_t i = 0; i < futures.size(); ++i) {
                if (!done[i]) continue;
                const auto res = futures[i].get();
                if (!res.ok) {
                    if (firstErr.isEmpty()) firstErr = res.error;
                    continue;
                }
                for (auto it = res.assigned.cbegin(); it != res.assigned.cend(); ++it) {
                    QString assignErr;
                    if (!merged.assign(it.key(), it.value(), assignErr) && firstErr.isEmpty())
                        firstErr = assignErr;
                }
            }
            if (!firstErr.isEmpty() && !ignoreErrors) { fail(firstErr); return; }
            if (!commitOutputs(std::move(merged), error, calls_.isEmpty())) { fail(error); return; }
            break;
        }
        frames_.append(Frame{&source_->children,0,nullptr,0,0,{},false,location_,step.parameters.value("ignoreErrors","false")=="true",step.postDelayMs,traceStep_,step.parameters.value("skipDebugOutput","false")=="true"});traceStep_=-1;nextDelayMs_=0;break;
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
        const auto failCall=[&](const QString& message){if(stopOnError)fail(message);else{endTrace("error",message);advance();}};
        const Subprogram* sub=nullptr;for(const auto& candidate:action_.subprograms)if(candidate.name==source_->value){sub=&candidate;break;}
        if(!sub){failCall(QStringLiteral("子程序不存在。"));return;}
        if(inheritedDepth_+frames_.size()>=64){failCall(QStringLiteral("子程序调用深度超过 64。"));return;}
        ExecutionContext local;if(!local.initialize(sub->variables,error)){failCall(error);return;}
        for(auto it=source_->inputs.cbegin();it!=source_->inputs.cend();++it){QVariant value;
            if(!context_.resolve(it.value(),value,error)||!local.assign(it.key(),value,error)){failCall(error);return;}
        }
        local.clearAssignments();calls_.append({frames_.size(),context_,source_->outputs,sub->name,stopOnError});context_=std::move(local);
        frames_.append(Frame{&sub->steps,0,nullptr,0,0,{},true,QStringLiteral("子程序/")+sub->name,false,step.postDelayMs,traceStep_});traceStep_=-1;nextDelayMs_=0;break;
    }
    case StepType::Comment:break;
    default:fail(QStringLiteral("模块未实现。"));return;
    }
    advance();
}
void ActionRunner::handleReturn(const Step& step)
{
    const bool stopAction=step.parameters.value("operation","default")=="action";
    if(!stopAction && leaveIgnoringGroup())return;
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
    if(calls_.size()==1 && eachParent_ && !publishEachOutputs(restored,error,{})){fail(error);return false;}
    if(!saveOutputs(restored,error,calls_.size()==1)){fail(error);return false;}
    nextDelayMs_+=frames_[call.frameIndex].postDelayMs;
    closeFrameTrace(call.frameIndex+1,"stopped");
    restored.clearAssignments();context_=std::move(restored);
    debugLog_.endStep(frames_[call.frameIndex].trace,context_,"ok");frames_.resize(call.frameIndex);calls_.removeLast();return true;
}
bool ActionRunner::storeOutput(const QString& name,const QVariant& value,QString& error)
{
    if(name.isEmpty())return true;
    auto next=context_;if(!next.assign(name,value,error))return false;
    return commitOutputs(std::move(next),error,calls_.isEmpty());
}
bool ActionRunner::commitOutputs(ExecutionContext next,QString& error,bool mainScope,const QString& mutation)
{
    if(mainScope && eachParent_ && !publishEachOutputs(next,error,mutation))return false;
    if(!saveOutputs(next,error,mainScope))return false;
    next.clearAssignments();context_=std::move(next);return true;
}
bool ActionRunner::saveOutputs(const ExecutionContext& next,QString& error,bool mainScope)
{
    if(persistState_&&mainScope&&!stateStore_->saveAssigned(action_,next,error)){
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
    const bool program = result.type == StepType::OpenProgram;
    if (!program && result.type != StepType::OpenFile && result.type != StepType::OpenFolder) return true;
    if (result.value.trimmed().isEmpty() || result.value.contains(QChar::Null)) {
        error = QStringLiteral("启动路径为空或包含无效字符。");
        return false;
    }
    const auto fallback = source.parameters.value("fallbackPath");
    // Resolve the alternative only when necessary. Never retry after a launch error.
    if (program) result.value = result.value.trimmed();
    auto executable = program ? locateProgram(result.value) : QString();
    if (!fallback.trimmed().isEmpty() && executable.isEmpty() && !QFileInfo::exists(result.value)) {
        if (!context_.resolve(fallback, value, error)) return false;
        result.value = ExecutionContext::text(value);
        if (program) {
            result.value = result.value.trimmed();
            executable = locateProgram(result.value);
        }
    }
    if (!program) return true;
    if (!executable.isEmpty()) result.value = executable;
    if (result.workingDirectory == "1") {
        if (executable.isEmpty()) {
            error = QStringLiteral("找不到程序所在目录：%1").arg(result.value);
            return false;
        }
        result.workingDirectory = QFileInfo(executable).absolutePath();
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
    if(!commitOutputs(std::move(next),error,calls_.isEmpty())){fail(error);return false;}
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
            else {debugLog_.endStep(frame.trace,context_,"ok");nextDelayMs_+=frame.postDelayMs;frames_.removeLast();}continue;
        }
        const auto index=frame.next++;const auto* next=&(*frame.steps)[index];if(!next->enabled)continue;
        source_=next;location_=frame.path+QStringLiteral("/%1").arg(index+1);return true;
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
