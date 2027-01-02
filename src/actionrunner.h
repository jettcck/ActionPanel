#pragma once

#include "model.h"
#include "platform.h"
#include "inputsequence.h"
#include "executioncontext.h"
#include "debuglog.h"
#include "actionadornment.h"
#include "actioncontext.h"
#include "actionmenu.h"
#include "variablestate.h"
#include <QElapsedTimer>
#include <QPointer>
#include <QObject>
#include <QTimer>
#include <QProcess>
#include <QTemporaryDir>
#include <atomic>
#include <functional>
#include <memory>

namespace ap {

class WebSocketPool;
class WebSocketService;
struct ModuleServices;
class ActionRunner : public QObject {
    Q_OBJECT
public:
    explicit ActionRunner(QObject* parent = nullptr);
    ~ActionRunner() override;
    bool busy() const { return busy_; }
    void setActionCatalog(std::function<const Document&()> catalog,
                          std::function<bool(const QString&)> autoDebug = {}) {
        actionCatalog_=std::move(catalog);
        autoDebug_=std::move(autoDebug);
    }
    int runningInstances(const QString& id) const;
    using MenuFactory=std::function<QMenu*(const QString&,bool,const ActionMenuRun&,QString&)>;
    void setActionMenuFactory(MenuFactory factory,std::function<QString(const QString&)> extra={}){
        menuFactory_=std::move(factory);extraActionMenu_=std::move(extra);
    }
    bool stoppedByPeer() const { return stoppedByPeer_; }
    bool start(const Action& action, platform::Window target, const QString& parameters = {},
               const ActionExtraContextData& extraContext = {});
    bool canRepeatFrom(const QString& id) const { return busy_ && action_.id==id && !repeating_; }
    bool repeatAction(const Action& previous,const QString& parameters,platform::Window target,
                      const std::function<bool()>& cancelled,QString& error);
    bool startSearch(const Action& action, platform::Window target, const QString& query,
                     const ActionRunner& owner);
    bool startSelection(const Action& action, const QVector<Step>& steps, const QString& scope,
                        const QVariantMap& values, platform::Window target, const QStringList& locations = {});
    void setDebugProfile(const QString& profile) { debugProfile_=profile; }
    const QVariantMap& variables() const { return context_.values(); }
    const ActionExtraContextData& extraContext() const { return extraContext_; }
    QString returnValue() const { return returnValue_; }
    QString activeScope() const;
    const DebugLog& debugLog() const { return debugLog_; }
    void setDebugMode(bool enabled, bool pauseBeforeFirst = true) { debugMode_=enabled;pauseBeforeFirst_=pauseBeforeFirst; }
    void setBreakpoints(const QSet<QString>& locations) { breakpoints_ = locations; }
    const QSet<QString>& breakpoints() const { return breakpoints_; }
    QStringList callStack() const;
    void resume();
    void stepOnce();
    void stepOver();
    void stepOut();
    void runToLocation(const QString& location);
    void cancel();
    void setWebSocketService(WebSocketService* service) { webSocketService_ = service; }
    void setPageLoader(std::function<bool(const QString&, QString&)> loader) { pageLoader_ = std::move(loader); }
    void setApplicationControlHandler(ApplicationControlHandler handler) { controlApplication_ = std::move(handler); }
    using ShellLauncher = std::function<bool(const QString&, const QStringList&, const QString&, bool, QString&)>;
    using StyledShellLauncher = std::function<bool(const QString&, const QStringList&, const QString&, bool, int, QString&)>;
    void setStyledShellLauncher(StyledShellLauncher launcher) { shellLauncher_ = std::move(launcher); }
    void setShellLauncher(ShellLauncher launcher)
    {
        if(!launcher){shellLauncher_={};return;}
        shellLauncher_=[launch=std::move(launcher)](const QString& program,const QStringList& args,
            const QString& dir,bool elevated,int,QString& error){return launch(program,args,dir,elevated,error);};
    }
    bool setStateDirectory(const QString& directory);
    bool flushState(QString& error) const { return stateStore_->flush(error); }
    bool flushActionState(const QString& id, QString& error) const { return stateStore_->flushAction(id,error); }
    bool clearActionData(const QString& id, QString& error);
signals:
    void progress(int current, int total, const QString& label);
    // Branch 0 is sequential, positive numbers identify enabled parallel children, -1 clears all rows.
    void networkProgress(int current, int total, const QString& label, qint64 transferred, qint64 totalBytes, int branch);
    void networkProgressEnded(int branch);
    void finished(bool success, const QString& message);
    void invokedActionFinished(const QString& id,bool success,const QString& message);
    void invokedDebugLog(const ap::DebugLog& log);
    void actionStopped(const QString& title);
    void debugPaused(const QString& location, const QVariantMap& variables);
    void variablesChanged(const QVariantMap& variables);
    void adornmentChanged(const QString& actionId, const ap::ActionAdornment& adornment);
    void stateFlushFailed(const QString& error);
    void webSocketServerClosed(const QString& actionId);
    void webSocketHandlerFailed(const QString& id, const QString& message);
private:
    bool startPrepared(const Action& action, platform::Window target, const QString& scope, const QVariantMap& values,
                       const QString& parameters, bool writeParameterVariables, bool persistState,
                       const ActionExtraContextData& extraContext);
    void executeNext();
    struct MenuChoice {QString id;QString parameters;bool debug;};
    void invokeActionStep(const Step& step,const std::optional<MenuChoice>& choice={});
    void openActionMenu(const Step& step,const Action& target);
    void closeActionMenu();
    MenuFactory menuFactory_;
    std::function<QString(const QString&)> extraActionMenu_;
    QPointer<QMenu> actionMenu_;
    quint64 menuRequest_=0;
    void finishInvocation(const Step& step,const QString& title,const QString& value,
                          int count,const QString& failure);
    void cancelInvocations();
    void cancelInstance();
    void releaseInvocation();
    void stopOtherInstances();
    void inheritInvocationScope(const ActionRunner& parent);
    // Detached actions belong to the profile runner, not the calling branch.
    ActionRunner* invocationHost_=this;
    QSet<ActionRunner*> invoked_;
    QPointer<ActionRunner> waitingFor_;
    // Each full launch has a distinct identity, also shared by its branches.
    quint64 instance_=0;
    quint64 nextInstance_=0;
    quint64 protectedInstance_=0;
    bool managedInvocation_=false;
    bool stoppedByPeer_=false;
    QStringList selfArguments_;
    QStringList callers_;
    std::function<const Document&()> actionCatalog_;
    std::function<bool(const QString&)> autoDebug_;
    struct EachRun;
    std::shared_ptr<EachRun> eachRun_;
    // All runner/context access stays on the owner thread. Jobs only own snapshots.
    ActionRunner* eachParent_ = nullptr;
    bool independent_ = false;
    std::shared_ptr<std::atomic_bool> jobCancelled_;
    enum class Exit { Done, Break, Return, StopAction };
    Exit eachExit_ = Exit::Done;
    int inheritedDepth_ = 0;
    void launchEach(const QVariantList& items);
    void dispatchEach();
    void stopEach();
    void endEach(ActionRunner* child, bool success, const QString& message);
    void refreshEachContext();
    bool publishEachOutputs(const ExecutionContext& next, QString& error);
    ActionRunner* createBranch(const QVector<Step>& steps, ExecutionContext context, const QString& path);
    void retireBranch();
    bool startBranchJob(const Step& step);
    bool rebaseAssignments(ExecutionContext& next, QString& error) const;
    struct GroupRun;
    QVector<std::shared_ptr<GroupRun>> groups_;
    int executing_ = 0;
    bool retired_ = false;
    bool groupBranch_ = false;
    ExecutionContext::Changes branchOutputs_;
    int nextTransfer_ = 0;
    quint64 nextScope_ = 0;
    quint64 backgroundRevision_ = 0;
    void launchGroup(bool waitAny);
    void attachGroupBranch(const std::shared_ptr<GroupRun>& run, ActionRunner* child, int branch);
    void adoptBackgroundGroups(ActionRunner* child, quint64 scope);
    void stopGroups(bool keepBackground = false);
    void endGroupBranch(const std::shared_ptr<GroupRun>& run, ActionRunner* child, int branch,
                        bool success, const QString& message);
    void mergeBackgroundOutputs(const GroupRun& run, const ExecutionContext::Changes& outputs);
    void handleReturn(const Step& step);
    void configureWebSockets(ModuleServices& services);
    bool runSseLine(const QString& name, const QString& line,
                    const std::function<bool()>& cancelled, QString& error);
    void finish(bool success, const QString& message);
    void fail(const QString& message);
    void pollPaste();
    void runScript(const Step& step);
    void advance();
    void scheduleNext(int delayMs);
    bool selectNext();
    bool startIteration();
    bool resolveStep(const Step& source, Step& resolved, QString& error);
    bool storeOutput(const QString& name, const QVariant& value, QString& error, int trace);
    bool commitOutputs(ExecutionContext next, QString& error, int trace = -1);
    bool commitScope(ExecutionContext next, qsizetype depth, QString& error, int trace = -1);
    bool saveOutputs(const ExecutionContext& next, QString& error);
    bool returnFromSubprogram();
    bool leaveIgnoringGroup(const Step& stop);
    bool commitGroupResult(const Step& group, const QString& failure, QString& error, int trace);
    void endTrace(const QString& status = QStringLiteral("ok"), const QString& message = {});
    void closeFrameTrace(qsizetype first, const QString& status, const QString& message = {});
    struct Frame {
        const QVector<Step>* steps = nullptr;
        qsizetype next = 0;
        const Step* loop = nullptr;
        qint64 iteration = 0;
        qint64 total = 0;
        QVariantList items;
        bool call = false;
        QString path;
        bool ignoreErrors = false;
        int postDelayMs = 0;
        int trace = -1;
        bool skipDebugOutput = false;
        const Step* group = nullptr;
    };
    QVector<Frame> frames_;
    struct CallState {
        qsizetype frameIndex;
        ExecutionContext caller;
        QMap<QString,QString> outputs;
        QString scope;
        bool stopOnError = true;
        quint64 serial = 0;
        QString successOutput;
    };
    QVector<CallState> calls_;
    const Step* source_ = nullptr;
    Step current_;
    QString location_;
    QString rootScope_;
    QString errorBuffer_;
    QString returnValue_;
    ActionExtraContextData extraContext_;
    ExecutionContext context_;
    QString stateDirectory_;
    std::shared_ptr<VariableStateStore> stateStore_;
    int streamDepth_ = 0;
    bool repeating_=false;
    ActionRunner* socketOwner_ = this;
    std::unique_ptr<WebSocketPool> webSockets_;
    WebSocketService* webSocketService_ = nullptr;
    bool persistState_ = false;
    DebugLog debugLog_;
    QString debugProfile_;
    QStringList selectionLocations_;
    int traceStep_ = -1;
    bool debugMode_ = false;
    bool pauseBeforeFirst_ = true;
    bool paused_ = false;
    bool debugPermit_ = false;
    bool continuous_ = false;
    QSet<QString> breakpoints_;
    int stepTargetDepth_ = -1; // >=0 for stepOver/stepOut depth gate
    QString runToTarget_;
    int nextDelayMs_ = 0;
    Action action_;
    qsizetype index_ = 0;
    platform::Window target_ = 0;
    bool busy_ = false;
    quint64 runId_ = 0;
    QTimer timer_;
    QElapsedTimer pasteWait_;
    InputSequence textInput_;
    QProcess script_;
    std::unique_ptr<QTemporaryDir> scriptDirectory_;
    QByteArray scriptError_;
    std::function<bool(const QString&, QString&)> pageLoader_;
    ApplicationControlHandler controlApplication_;
    StyledShellLauncher shellLauncher_;
};

} // namespace ap
