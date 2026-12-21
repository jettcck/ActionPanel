#pragma once

#include "datamodules.h"

namespace ap {

bool isUtilityModule(StepType type);
QVector<ModuleField> utilityModuleFields(StepType type);
QString validateUtilityModule(const Step& step);
bool executeUtilityModule(const Step& step, ExecutionContext& context, QString& error,
                          const ModuleServices& services = {});

// Exposed pure helpers for unit verification and reuse.
QString formatChineseCurrency(double value, QString& error);
bool parseColorValue(const QString& input, QColor& color);
void registerAutoCleanTempPath(const QString& path);
int cleanupAutoTempPaths();
int autoCleanTempPathCount();

} // namespace ap
