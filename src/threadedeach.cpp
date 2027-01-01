#include "actionrunner.h"
#include "datamodules.h"

#include <QFutureWatcher>
#include <QPromise>
#include <QtConcurrent/QtConcurrentRun>
#include <utility>

namespace ap {

struct ActionRunner::EachRun {
    QVariantList items;
    qsizetype next = 0;
    QSet<ActionRunner*> active;
    QSet<int> transfers;
};

void ActionRunner::launchEach(const QVariantList& items)
{
    if (items.isEmpty()) { advance(); return; }
    eachRun_ = std::make_shared<EachRun>();
    eachRun_->items = items;
    timer_.disconnect(this);
    connect(&timer_, &QTimer::timeout, this, &ActionRunner::dispatchEach);
    dispatchEach();
}

void ActionRunner::dispatchEach()
{
    const auto run = eachRun_;
    if (!busy_ || !run || run->next >= run->items.size()) return;
    refreshEachContext();
    const auto index = run->next++;
    const bool independent = current_.parameters.value("independentContext") == "true";
    auto next = context_;
    QString error;
    if ((!current_.output.isEmpty() && !next.assign(current_.output, run->items.at(index), error)) ||
        (!current_.secondaryOutput.isEmpty() && !next.assign(current_.secondaryOutput, index, error)) ||
        (!independent && !commitOutputs(next, error, calls_.isEmpty()))) {
        stopEach();
        fail(location_ + QStringLiteral("/每个[%1]：").arg(index) + error);
        return;
    }

    // The parent already validated the entire tree, including the enclosing loop
    // for break/continue. Do not re-evaluate defaults or reload persisted state.
    auto* child = new ActionRunner(this);
    run->active.insert(child);
    child->eachParent_ = this;
    child->independent_ = independent;
    child->inheritedDepth_ = inheritedDepth_ + static_cast<int>(frames_.size());
    child->action_ = action_;
    child->action_.steps = source_->children;
    child->rootScope_ = activeScope();
    child->context_ = std::move(next);
    child->context_.clearAssignments();
    if (independent) {
        const auto& values = context_.values();
        for (auto it = values.cbegin(); it != values.cend(); ++it) {
            const int type = it.value().typeId();
            if ((type == QMetaType::QVariantList || type == QMetaType::QVariantMap) &&
                it.key() != current_.output && it.key() != current_.secondaryOutput)
                child->sharedCollections_.insert(it.key());
        }
    }
    child->stateStore_ = stateStore_;
    child->stateDirectory_ = stateDirectory_;
    child->target_ = target_;
    child->extraContext_ = extraContext_;
    child->pageLoader_ = pageLoader_;
    child->controlApplication_ = controlApplication_;
    child->shellLauncher_ = shellLauncher_;
    child->socketOwner_ = socketOwner_;
    child->webSocketService_ = webSocketService_;
    child->streamDepth_ = streamDepth_;
    const auto path = location_ + QStringLiteral("/每个[%1]").arg(index);
    child->frames_.append(Frame{&child->action_.steps, 0, nullptr, 0, 0, {}, false, path});
    child->busy_ = true;
    ++child->runId_;
    connect(child, &ActionRunner::adornmentChanged, this, &ActionRunner::adornmentChanged);
    connect(child, &ActionRunner::progress, this, &ActionRunner::progress);
    const int branch = static_cast<int>(index + 1);
    connect(child, &ActionRunner::networkProgress, this,
            [this, branch](int step, int total, const QString& label, qint64 n, qint64 size, int) {
                if (!eachRun_) return;
                eachRun_->transfers.insert(branch);
                emit networkProgress(step, total, label, n, size, branch);
            });
    connect(child, &ActionRunner::networkProgressEnded, this,
            [this, branch](int) {
                if (eachRun_ && eachRun_->transfers.remove(branch)) emit networkProgressEnded(branch);
            });
    connect(child, &ActionRunner::finished, this, [this, child](bool ok, const QString& reason) {
        endEach(child, ok, reason);
    });
    if (run->next < run->items.size()) timer_.start(50);
    child->scheduleNext(0);
    if (!independent) emit variablesChanged(context_.values());
}

void ActionRunner::stopEach()
{
    if (auto cancelled = std::move(jobCancelled_)) cancelled->store(true);
    auto run = std::move(eachRun_);
    if (!run) return;
    timer_.stop();
    for (auto* child : std::as_const(run->active)) {
        child->disconnect(this);
        child->eachParent_ = nullptr;
        child->cancel();
        child->deleteLater();
    }
    // An interrupted request never posts its normal completion to the watcher.
    // Clear its progress row even if a surrounding group will keep running.
    const auto generation = runId_;
    for (int branch : std::as_const(run->transfers)) {
        if (!busy_ || generation != runId_) break;
        emit networkProgressEnded(branch);
    }
}

void ActionRunner::endEach(ActionRunner* child, bool success, const QString& message)
{
    const auto run = eachRun_;
    if (!run || !run->active.remove(child)) return;
    const auto exit = child->eachExit_;
    const auto value = child->returnValue_;
    child->eachParent_ = nullptr;
    child->deleteLater();
    if (exit == Exit::Done && success &&
        (!run->active.isEmpty() || run->next < run->items.size())) return;

    const auto generation = runId_;
    stopEach();
    if (!busy_ || runId_ != generation) return;
    refreshEachContext();
    if (exit == Exit::Return || exit == Exit::StopAction) {
        Step stop{StepType::Return, value};
        if (exit == Exit::StopAction) stop.parameters["operation"] = "action";
        if (!success) stop.parameters["markError"] = "true";
        nextDelayMs_ = 0;
        handleReturn(stop);
    } else if (!success) {
        fail(message);
    } else {
        advance();
    }
}

void ActionRunner::refreshEachContext()
{
    if (!eachParent_) return;
    eachParent_->refreshEachContext();
    // A subprogram has private locals. Refresh its suspended caller instead.
    auto& root = calls_.isEmpty() ? context_ : calls_.first().caller;
    const auto& latest = eachParent_->context_;
    if (!independent_) {
        root = latest;
        return;
    }
    QString error;
    for (const auto& name : std::as_const(sharedCollections_))
        root.assign(name, latest.values().value(name), error);
    root.clearAssignments();
}

bool ActionRunner::publishEachOutputs(const ExecutionContext& next, QString& error, const QString& mutation)
{
    auto* parent = eachParent_;
    parent->refreshEachContext();
    auto updated = parent->context_;
    for (const auto& name : next.assignedVariables()) {
        if (independent_ && (name != mutation || !sharedCollections_.contains(name))) continue;
        if (!updated.assign(name, next.values().value(name), error)) return false;
    }
    if (!updated.assignedVariables().isEmpty() &&
        !parent->commitOutputs(std::move(updated), error, parent->calls_.isEmpty(), mutation))
        return false;
    // Rebinding a variable to a different collection detaches it from the original.
    if (independent_) {
        for (const auto& name : next.assignedVariables())
            if (name != mutation) sharedCollections_.remove(name);
    }
    return true;
}

namespace {
struct EachResult {
    bool ok = false;
    QString error;
    ExecutionContext outputs;
    QString phase;
    qint64 transferred = 0;
    qint64 total = -1;
};

bool canRunInPool(const Step& step)
{
    // Dynamic interpolation can make a second pass and read the clipboard.
    const auto needsOwner = [](const QString& input) {
        return input.startsWith("$$") || input.startsWith("{vault:");
    };
    if (needsOwner(step.value)) return false;
    for (const auto& input : step.parameters)
        if (needsOwner(input)) return false;
    using T = StepType;
    switch (step.type) {
    case T::Assign: case T::SplitText: case T::JoinList: case T::ReplaceText:
    case T::ProcessText: case T::ReadTextFile: case T::WriteTextFile:
    case T::CheckPathExists: case T::GetDateTime: case T::NumberCompare:
    case T::NumberConvert: case T::GenerateGuid: case T::RandomValue:
    case T::PathInfo: case T::BuildPath: case T::FileTransfer:
        return true;
    case T::HttpRequest:
        return step.parameters.value("useSse", "false") == "false";
    default:
        // Mutations of shared collections, UI and long-lived services are serialized.
        return false;
    }
}
} // namespace

bool ActionRunner::startEachJob(const Step& step)
{
    if (!canRunInPool(step)) return false;
    const auto stopped = jobCancelled_ = std::make_shared<std::atomic_bool>(false);
    auto* watcher = new QFutureWatcher<EachResult>(this);
    connect(watcher, &QFutureWatcher<EachResult>::resultReadyAt, this,
            [this, watcher, stopped](int index) {
        if (!busy_ || stopped->load() || jobCancelled_ != stopped) return;
        const auto report = watcher->resultAt(index);
        if (!report.phase.isEmpty())
            emit networkProgress(static_cast<int>(index_ + 1), static_cast<int>(action_.steps.size()),
                                 report.phase, report.transferred, report.total, 0);
    });
    connect(watcher, &QFutureWatcher<EachResult>::finished, this, [this, watcher, stopped] {
        watcher->deleteLater();
        if (!busy_ || stopped->load() || jobCancelled_ != stopped) return;
        jobCancelled_.reset();
        const auto count = watcher->future().resultCount();
        if (count > 1) emit networkProgressEnded(0);
        if (!busy_) return;
        if (!count) { fail(location_ + QStringLiteral("：线程任务已中断。")); return; }
        auto result = watcher->resultAt(count - 1);
        if (!result.ok || !commitOutputs(std::move(result.outputs), result.error, calls_.isEmpty())) {
            fail(location_ + ": " + result.error);
            return;
        }
        advance();
    });
    // Workers never capture this or any QObject. The watcher is owned by the
    // branch, so cancelling or destroying a runner discards pending results.
    watcher->setFuture(QtConcurrent::run([step, ctx = context_, stopped, id = action_.id]
                                        (QPromise<EachResult>& promise) mutable {
        if (stopped->load()) return;
        ModuleServices services;
        services.actionId = id;
        services.cancelled = [stopped] { return stopped->load(); };
        services.networkProgress = [&](const QString& phase, qint64 n, qint64 total) {
            if (!stopped->load()) promise.addResult(EachResult{false, {}, {}, phase, n, total});
        };
        EachResult result;
        ctx.clearAssignments();
        result.ok = step.type == StepType::Assign
            ? ctx.executeAssignment(step, result.error)
            : executeDataModule(step, ctx, result.error, services);
        result.outputs = std::move(ctx);
        if (!stopped->load()) promise.addResult(std::move(result));
    }));
    return true;
}

} // namespace ap
