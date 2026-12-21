#pragma once

#include "datamodules.h"

namespace ap {

bool isVisionModule(StepType type);
QVector<ModuleField> visionModuleFields(StepType type);
QString validateVisionModule(const Step& step);
bool executeVisionModule(const Step& step, ExecutionContext& context, QString& error,
                         const ModuleServices& services = {});

} // namespace ap
