#pragma once
#include "model.h"

namespace ap {
struct DebugLocation {
    QString profile;
    QString actionId;
    QString scope;
    QString location;
    QString revision;
};

struct DebugFileLink {
    QString profile;
    QString fileName;
    enum Operation { Reveal, Copy } operation = Reveal;
};

QString debugFileUri(const DebugFileLink& link);
bool decodeDebugFile(const QString& uri, DebugFileLink& link);
QString debugFileMarker(const DebugFileLink& link);
QString resolveDebugFile(const QString& configPath,const DebugFileLink& link);

// Links address a running profile without embedding a file path or executable action.
QString commandProfileKey(const QString& configPath);
QString debugScopeRevision(const QVector<Step>& steps);
QString debugStepUri(const DebugLocation& target);
bool decodeDebugStep(const QString& uri, DebugLocation& target);
const QVector<Step>* debugScopeSteps(const Action& action,const QString& scope);
const Step* debugStepAt(const QVector<Step>& steps,const QString& location);
} // namespace ap
