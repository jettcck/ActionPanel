#pragma once
#include "model.h"
#include <QMap>
#include <QSet>
#include <QVariant>
namespace ap {
class ExecutionContext {
public:
    bool initialize(const QVector<Variable>& variables, QString& error);
    bool applyActionParameters(const QString& parameters, QString& error, bool writeVariables = true);
    bool resolve(const QString& input, QVariant& value, QString& error) const;
    bool evaluate(const QString& expression, QVariant& value, QString& error) const;
    bool assign(const QString& name, const QVariant& value, QString& error);
    bool bindInput(const QString& name, const ExecutionContext& caller, const QString& input, QString& error);
    bool mutateCollection(const QString& name, const QVariant& value, QString& error);
    bool executeAssignment(const Step& step, QString& error);
    const QVariantMap& values() const { return values_; }
    const QSet<QString>& assignedVariables() const { return assigned_; }
    // Context copies are isolated snapshots. Only a successful commit publishes
    // mutations by identity, separately from ordinary replacement outputs by name.
    using Mutations = QMap<quint64, QVariant>;
    struct Changes {
        Mutations mutations;
        QVariantMap replacements;
        bool isEmpty() const { return mutations.isEmpty() && replacements.isEmpty(); }
    };
    const Mutations& mutations() const { return mutations_; }
    void applyMutations(const Mutations& changes);
    void refreshCollections(const ExecutionContext& source);
    void collectChanges(Changes& changes) const;
    bool applyChanges(const Changes& changes, QString& error);
    void clearAssignments() { assigned_.clear(); mutations_.clear(); }
    static QString text(const QVariant& value);
    static bool boolean(const QVariant& value, bool& result);
private:
    QVariantMap values_;
    QMap<QString, VariableType> types_;
    QSet<QString> assigned_;
    QMap<QString, quint64> collections_;
    Mutations mutations_;
};
} // namespace ap
