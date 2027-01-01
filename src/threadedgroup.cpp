#include "actionrunner.h"

#include <utility>

namespace ap {

struct ActionRunner::GroupRun {
    struct Outcome {
        QVariantMap outputs;
        QString error;
    };
    QVector<Outcome> outcomes;
    QSet<ActionRunner*> active;
    QSet<int> transfers;
    quint64 generation = 0;
    quint64 scope = 0;
    bool waitAny = false;
    bool released = false;
    bool discardOutputs = false;
};

ActionRunner* ActionRunner::createBranch(const QVector<Step>& steps, ExecutionContext context,
                                        const QString& path)
{
    auto* child = new ActionRunner(this);
    child->inheritedDepth_ = inheritedDepth_ + static_cast<int>(frames_.size());
    child->action_ = action_;
    child->action_.steps = steps;
    child->rootScope_ = activeScope();
    child->context_ = std::move(context);
    child->context_.clearAssignments();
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
    child->frames_.append(Frame{&child->action_.steps, 0, nullptr, 0, 0, {}, false, path});
    child->busy_ = true;
    ++child->runId_;
    connect(child, &ActionRunner::adornmentChanged, this, &ActionRunner::adornmentChanged);
    return child;
}

void ActionRunner::retireBranch()
{
    // The owner may finish from a nested Qt event loop (an SSE callback or
    // socket handshake). Defer destruction until the outer module has returned.
    retired_ = true;
    if (!executing_) deleteLater();
}

bool ActionRunner::rebaseAssignments(ExecutionContext& next, QString& error) const
{
    auto merged = context_;
    for (const auto& key : next.assignedVariables())
        if (!merged.assign(key, next.values().value(key), error)) return false;
    next = std::move(merged);
    return true;
}

void ActionRunner::launchGroup(bool waitAny)
{
    auto run = std::make_shared<GroupRun>();
    run->generation = runId_;
    run->scope = calls_.isEmpty() ? 0 : calls_.last().serial;
    run->waitAny = waitAny;
    for (const auto& step : source_->children) {
        if (!step.enabled) continue;
        // Only direct children are peers. A container keeps its own ordered
        // execution stack, local subprograms and post-step delays.
        const int branch = static_cast<int>(run->outcomes.size());
        run->outcomes.append(GroupRun::Outcome{});
        auto* child = createBranch({step}, context_, location_ + QStringLiteral("/分支[%1]").arg(branch + 1));
        child->groupBranch_ = true;
        run->active.insert(child);
        attachGroupBranch(run, child, branch);
        child->scheduleNext(0);
    }
    if (run->active.isEmpty()) {
        QString error;
        if (!commitGroupResult(current_, {}, error)) fail(location_ + ": " + error);
        else advance();
        return;
    }
    groups_.append(run);
}

void ActionRunner::attachGroupBranch(const std::shared_ptr<GroupRun>& run, ActionRunner* child, int branch)
{
    const int stepNumber = static_cast<int>(index_ + 1);
    const int total = qMax(stepNumber, static_cast<int>(action_.steps.size()));
    const auto transfers = std::make_shared<QHash<int, int>>();
    connect(child, &ActionRunner::networkProgress, this,
            [this, run, transfers, stepNumber, total](int, int, const QString& label, qint64 bytes, qint64 size, int id) {
        if (!busy_ || run->generation != runId_) return;
        if (!transfers->contains(id)) transfers->insert(id, ++nextTransfer_);
        const int transfer = transfers->value(id);
        run->transfers.insert(transfer);
        emit networkProgress(stepNumber, total, label, bytes, size, transfer);
    });
    connect(child, &ActionRunner::networkProgressEnded, this, [this, run, transfers](int id) {
        const int transfer = transfers->take(id);
        if (run->transfers.remove(transfer) && busy_ && runId_ == run->generation)
            emit networkProgressEnded(transfer);
    });
    connect(child, &ActionRunner::finished, this,
            [this, run, child, branch](bool success, const QString& message) {
        endGroupBranch(run, child, branch, success, message);
    });
}

void ActionRunner::adoptBackgroundGroups(ActionRunner* child, quint64 scope)
{
    // Only released WaitAny groups survive a successful branch return. Move
    // their timers and watchers to the enclosing runner before deleting it.
    const auto pending = std::exchange(child->groups_, {});
    for (const auto& run : pending) {
        run->generation = runId_;
        run->discardOutputs |= run->scope != 0 || child->independent_;
        run->scope = scope;
        for (auto* task : std::as_const(run->active)) {
            task->disconnect(child);
            task->setParent(this);
            connect(task, &ActionRunner::adornmentChanged, this, &ActionRunner::adornmentChanged);
            attachGroupBranch(run, task, -1);
        }
        groups_.append(run);
    }
}

void ActionRunner::endGroupBranch(const std::shared_ptr<GroupRun>& run, ActionRunner* child,
                                  int branch, bool success, const QString& message)
{
    if (!run->active.remove(child)) return;
    const auto exit = child->eachExit_;
    const auto value = child->returnValue_;
    auto outputs = std::move(child->branchOutputs_);
    adoptBackgroundGroups(child, run->scope);
    child->retireBranch();
    if (run->active.isEmpty()) groups_.removeOne(run);
    if (runId_ != run->generation) return;
    if (run->released) {
        // The winning branch has already set the group status and advanced.
        // A late completion must never advance the foreground cursor again.
        if (success && !run->discardOutputs) mergeBackgroundOutputs(*run, outputs);
        return;
    }
    if (!busy_) return;
    if (exit == Exit::StopAction) {
        returnValue_ = value;
        eachExit_ = exit;
        finish(success, message);
        return;
    }
    auto& outcome = run->outcomes[branch];
    if (success) outcome.outputs = std::move(outputs);
    else outcome.error = message.isEmpty() ? QStringLiteral("步骤组分支执行失败。") : message;
    if (!run->waitAny && !run->active.isEmpty()) return;
    run->released = true;
    refreshEachContext();
    auto merged = context_;
    QString failure, error;
    // In all-branches mode commit in document order, independent of timing.
    // With WaitAny only the winning outcome has been filled at this point.
    for (const auto& result : std::as_const(run->outcomes)) {
        if (failure.isEmpty()) failure = result.error;
        for (auto it = result.outputs.cbegin(); it != result.outputs.cend(); ++it) {
            if (!merged.assign(it.key(), it.value(), error)) {
                fail(location_ + ": " + error);
                return;
            }
        }
    }
    const bool ignore = current_.parameters.value("ignoreErrors") == "true";
    if ((failure.isEmpty() || ignore) && !merged.assignedVariables().isEmpty() &&
        !commitOutputs(std::move(merged), error, calls_.isEmpty())) {
        fail(location_ + ": " + error);
        return;
    }
    if (!commitGroupResult(current_, failure, error)) { fail(location_ + ": " + error); return; }
    if (!failure.isEmpty() && !ignore) { fail(failure); return; }
    if (!failure.isEmpty()) endTrace("ignored", failure);
    advance();
}

void ActionRunner::mergeBackgroundOutputs(const GroupRun& run, const QVariantMap& outputs)
{
    if (outputs.isEmpty()) return;
    // Match the exact invocation, not just the subprogram name or stack depth.
    // A still-active caller can be suspended while a different child is running.
    qsizetype depth = 0;
    if (run.scope) {
        while (depth < calls_.size() && calls_[depth].serial != run.scope) ++depth;
        if (depth == calls_.size()) return;
        ++depth;
    }
    refreshEachContext();
    const bool current = depth == calls_.size();
    auto& scope = current ? context_ : calls_[depth].caller;
    auto merged = scope;
    QString error;
    for (auto it = outputs.cbegin(); it != outputs.cend(); ++it)
        if (!merged.assign(it.key(), it.value(), error)) return;
    if (current) {
        if (!commitOutputs(std::move(merged), error, depth == 0)) {
            emit stateFlushFailed(error);
            return;
        }
        ++backgroundRevision_;
        if (busy_) emit variablesChanged(context_.values());
    } else {
        if ((!depth && eachParent_ && !publishEachOutputs(merged, error, {})) ||
            !saveOutputs(merged, error, depth == 0)) {
            emit stateFlushFailed(error);
            return;
        }
        merged.clearAssignments();
        scope = std::move(merged);
    }
}

void ActionRunner::stopGroups(bool keepBackground)
{
    const auto generation = runId_;
    const auto runs = std::exchange(groups_, {});
    QSet<int> transfers;
    for (const auto& run : runs) {
        transfers.unite(run->transfers);
        run->transfers.clear();
        const auto active = std::exchange(run->active, {});
        for (auto* child : active) {
            // An outstanding handshake or streaming handler owns a nested event
            // loop. Unwind it at the action boundary. Timers and pool jobs may
            // finish after a normal return, until cancellation or the next run.
            if (keepBackground && run->released && !child->executing_) {
                run->active.insert(child);
                continue;
            }
            child->disconnect(this);
            child->cancel();
            child->retireBranch();
        }
        if (!run->active.isEmpty()) groups_.append(run);
    }
    for (const int transfer : std::as_const(transfers)) {
        if (!busy_ || generation != runId_) break;
        emit networkProgressEnded(transfer);
    }
}

} // namespace ap
