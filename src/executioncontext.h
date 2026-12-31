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
    bool executeAssignment(const Step& step, QString& error);
    const QVariantMap& values() const { return values_; }
    const QSet<QString>& assignedVariables() const { return assigned_; }
    void clearAssignments() { assigned_.clear(); }
    static QString text(const QVariant& value);
    static bool boolean(const QVariant& value, bool& result);
private:
    QVariantMap values_;
    QMap<QString, VariableType> types_;
    QSet<QString> assigned_;
};
} // namespace ap
