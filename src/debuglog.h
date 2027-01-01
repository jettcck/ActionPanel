#pragma once
#include "executioncontext.h"
#include <QDateTime>
#include <QElapsedTimer>

namespace ap {
struct DebugInput {
    enum class Source { Unset, Variable, Expression, Hidden };
    QString label;
    Source source = Source::Unset;
    QString raw;
    QString value;
};

struct DebugOutput {
    QString label;
    QString variable;
    QString value;
    bool committed = false;
    qsizetype charged = 0;
};

struct DebugRecord {
    QString location;
    QString stepUri;
    QString scope;
    QString module;
    QString summary;
    StepType type = StepType::Comment;
    qint64 iteration = -1;
    QString status;
    QString message;
    QVector<DebugInput> inputs;
    QVector<DebugOutput> outputs;
    QMap<QString,QString> before;
    QMap<QString,QString> after;
    qint64 startedMs = 0;
    qint64 durationMs = 0;
    int depth = 0;
};

class DebugLog {
public:
    void beginRun(const Action& action, bool enabled);
    void setNavigation(const QString& profile, const Action& original);
    int beginStep(const Step& step, const ExecutionContext& context, const QString& location,
                  const QString& scope, int depth, qint64 iteration = -1);
    void captureOutputs(int id, const ExecutionContext& committed);
    void endStep(int id, const ExecutionContext& context, const QString& status, const QString& message = {});
    void endRun(bool success, const QString& message, const QString& result);
    bool enabled() const { return enabled_; }
    bool truncated() const { return truncated_; }
    const QVector<DebugRecord>& records() const { return records_; }
    QString html() const;
    bool save(const QString& path, QString& error,const QString& profile = {}) const;
private:
    QString render(const QString& fileName,const QString& profile) const;
    QString bounded(const QString& value);
    QMap<QString,QString> snapshot(const ExecutionContext& context);
    bool enabled_ = false;
    bool truncated_ = false;
    bool success_ = false;
    qsizetype remainingCharacters_ = 0;
    QString actionId_, title_, message_, result_;
    QString profile_;
    QMap<QString,QString> revisions_;
    QDateTime started_;
    QElapsedTimer clock_;
    qint64 durationMs_ = 0;
    QVector<DebugRecord> records_;
};
} // namespace ap
