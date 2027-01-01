#pragma once
#include "model.h"

namespace ap {
// Use a placed _template_ action and copy only the definitions needed by its main steps.
Action newWorkflowAction(const Document& document,const QString& preferredPage={});
// Rewrites references understood by ExecutionContext; literal text is preserved.
QString renamedVariableReference(const QString& input, const QString& oldName, const QString& newName);
// Tests this step's fields only; nested steps are independent matches.
bool stepUsesVariable(const Step& step, const QString& name);
// Includes disabled/nested steps, incoming parameter keys and interface variables.
QStringList unusedWorkflowVariables(const Action& action, const QString& scope);
QStringList removeUnusedWorkflowVariables(Action& action, const QString& scope);
// Empty scope means main program. A failed rename leaves the action unchanged.
bool renameWorkflowVariable(Action& action, const QString& scope, const QString& oldName,
                            const QString& newName, QString& error);
bool renameWorkflowSubprogram(Action& action, const QString& oldName, const QString& newName, QString& error);
bool duplicateWorkflowSubprogram(Action& action, const QString& sourceName, const QString& newName, QString& error);
struct SubprogramUsage {
    QString scope;       // Empty for the main program.
    QString location;    // Same path as a debugger breakpoint.
    StepType type;
    QString note;
    bool enabled;        // Also false inside a disabled container.
};
// One row for each direct call or handler, including recursive references.
QVector<SubprogramUsage> localSubprogramUsages(const Action& action,const QString& name);
// Rejects calls from other scopes, including disabled steps; self calls are removed with the program.
bool removeWorkflowSubprogram(Action& action, const QString& name, QString& error);
// Execution snapshots contain only referenced public programs. The editor and
// selection runner also need programs that have no callers yet.
Action withPublicSubprograms(const Document& document, const Action& action, bool all = false);
QVector<Subprogram> referencedPublicSubprograms(const Document& document, const Action& action);
bool publicCallsResolved(const Document& document, const Action& action);
QJsonObject workflowDefinitionSnapshot(const Document& document, const Action& action);
bool restoreWorkflowDefinition(const Document& document, Action& action, const QJsonObject& definition, QString& error);
QStringList publicSubprogramUsers(const Document& document, const QString& target);
bool publishLocalSubprogram(Document& document, const QString& actionId, const QString& name,
                            QString& target, QString& error);
bool renamePublicSubprogram(Document& document, const QString& target, const QString& name, QString& error);
bool removePublicSubprogram(Document& document, const QString& target, QString& error);
bool renamePublicVariable(Document& document, const QString& target, const QString& oldName,
                          const QString& newName, QString& error);
void setCallTarget(Step& step, const QString& target);
// Use independent local definitions when exporting outside this document.
bool localizePublicCalls(const Document& document, Action& action, QString& error);
// Self-contained clipboard bundle: includes the transitive closure, including disabled calls.
QJsonObject workflowSubprogramBundle(const Action& action, const QString& name, QString& error);
// Imports independent copies, renaming colliding targets together. Failure changes no output.
bool importWorkflowSubprogramBundle(Action& action, const QJsonObject& bundle, QString& importedName, QString& error);
bool saveWorkflowSubprogramBundle(const QString& path, const QJsonObject& bundle, QString& error);
bool loadWorkflowSubprogramBundle(const QString& path, QJsonObject& bundle, QString& error);
QStringList unusedWorkflowSubprograms(const Action& action);
QStringList removeUnusedWorkflowSubprograms(Action& action);
} // namespace ap
