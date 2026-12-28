#pragma once

#include "datamodules.h"
#include <QImage>

namespace ap {

// Local byte-mode QR with a four-module quiet zone and whole-pixel modules.
QImage connectionQrImage(const QByteArray& url, int maxPixels);
bool isVisionModule(StepType type);
QVector<ModuleField> visionModuleFields(StepType type);
QString validateVisionModule(const Step& step);
bool executeVisionModule(const Step& step, ExecutionContext& context, QString& error,
                         const ModuleServices& services = {});

} // namespace ap
