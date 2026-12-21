#pragma once

#include "datamodules.h"

namespace ap {

bool isHostModule(StepType type);
QVector<ModuleField> hostModuleFields(StepType type);
QString validateHostModule(const Step& step);
bool executeHostModule(const Step& step, ExecutionContext& context, QString& error,
                       const ModuleServices& services = {});

} // namespace ap
