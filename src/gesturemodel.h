#pragma once
#include "model.h"
#include <QSet>

namespace ap {
struct GestureMatch {
    QString id;
    double score = 0;
};
QVector<QPointF> normalizeGesturePath(const QVector<QPointF>& points);
QVector<GestureMatch> matchGestures(const QVector<QPointF>& points, const QVector<GestureTrace>& traces);
QVector<GestureTrace> predefinedGestures();
bool gestureEnabled(const Document& document, const QString& profileId);
QuickAction gestureOperation(const Document& document, const QString& profileId, const QString& traceId,
                             const QString& input = {});
bool gestureConfigured(const Document& document, const QString& profileId, const QString& traceId);
QString gestureLabel(const Document& document, const QString& profileId, const QString& traceId);
QJsonObject serializeGestureSettings(const GestureSettings& settings);
bool deserializeGestureSettings(const QJsonValue& value, GestureSettings& settings, QString& error);
QJsonArray serializeGestureTraces(const QVector<GestureTrace>& traces);
bool deserializeGestureTraces(const QJsonValue& value, QVector<GestureTrace>& traces, QString& error);
QJsonObject serializeGestureLayout(const GestureLayout& layout);
bool deserializeGestureLayout(const QJsonValue& value, const QSet<QString>& traceIds, const QSet<QString>& actionIds,
                              GestureLayout& layout, QString& error);
}
