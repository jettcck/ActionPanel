#pragma once
#include "model.h"
#include <QPointF>
#include <QSet>

namespace ap {
enum class CircleDisplay { Global, Merged, Current };
QString circleProfileForContext(const Document& document, const QString& process, const QString& surface = {});
bool circleEnabled(const Document& document, const QString& profileId);
const CirclePosition* circlePosition(const Document& document, const QString& profileId, int position,
                                     CircleDisplay display = CircleDisplay::Merged);
bool circlePositionConfigured(const CirclePosition& position);
QuickAction circleQuickAction(const CirclePosition& position);
QuickAction circleQuickAction(const CircleKeyRule& rule);
int circleHitTest(QPointF offset, qreal radius, bool outer16, bool editing = false);
QString normalizeCircleTrigger(const QString& input);
QString circleVirtualKeyName(unsigned int key);
QJsonObject serializeCircleSettings(const CircleSettings& settings);
bool deserializeCircleSettings(const QJsonValue& value, CircleSettings& settings, QString& error);
QJsonObject serializeCircleLayout(const CircleLayout& layout);
bool deserializeCircleLayout(const QJsonValue& value, const QSet<QString>& actionIds,
                             CircleLayout& layout, QString& error);
}
