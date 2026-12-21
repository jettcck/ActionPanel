#pragma once

#include "datamodules.h"

namespace ap {

bool isSystemModule(StepType type);
QVector<ModuleField> systemModuleFields(StepType type);
QString validateSystemModule(const Step& step);
bool executeSystemModule(const Step& step, ExecutionContext& context, QString& error,
                         const ModuleServices& services = {});

// Shared Windows .lnk shortcut resolver (also used by CheckPathExists).
bool resolveWindowsShortcut(const QString& lnkPath, QString& target, QString& arguments,
                            QString& workingDir, QString& description, QString& error);

} // namespace ap
