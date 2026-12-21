#pragma once

#include "datamodules.h"

namespace ap {

bool isNetworkModule(StepType type);
QVector<ModuleField> networkModuleFields(StepType type);
QString validateNetworkModule(const Step& step);
bool executeNetworkModule(const Step& step, ExecutionContext& context, QString& error,
                          const ModuleServices& services = {});

} // namespace ap
