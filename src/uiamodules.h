#pragma once

#include "datamodules.h"
#include "executioncontext.h"
#include "model.h"
#include <QString>

namespace ap {

bool isUiAutomationModule(StepType type);
QVector<ModuleField> uiAutomationModuleFields(StepType type);
QMap<QString, QString> uiAutomationModuleDefaults(StepType type);
QString validateUiAutomationModule(const Step& step);
QStringList uiAutomationModuleOutputKeys(StepType type);
bool executeUiAutomationModule(const Step& step, ExecutionContext& context, QString& error, const ModuleServices& services);

// Helper used by URL-aware profile matching: reads the address bar URL from Chrome/Edge/Firefox via Win32 UI Automation.
QString queryBrowserUrlViaUia(quintptr hwnd);

} // namespace ap
