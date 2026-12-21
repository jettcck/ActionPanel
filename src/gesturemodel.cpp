#include "gesturemodel.h"
#include "circlemodel.h"
#include <QColor>
#include <QLineF>
#include <QRectF>
#include <algorithm>
#include <cmath>

namespace ap {
QVector<QPointF> normalizeGesturePath(const QVector<QPointF>& points)
{
    QVector<QPointF> path;
    QVector<double> lengths;
    double length = 0;
    for (const auto& point : points) {
        if (!std::isfinite(point.x()) || !std::isfinite(point.y())) return {};
        const double segment = path.isEmpty() ? 0 : QLineF(path.last(), point).length();
        if (!path.isEmpty() && segment < 0.000001) continue;
        length += segment;
        path.append(point);
        lengths.append(length);
    }
    if (path.size() < 2 || length < 0.000001) return {};
    QVector<QPointF> sampled;
    qsizetype segment = 1;
    for (int index = 0; index < 64; ++index) {
        const double distance = length * index / 63.0;
        while (segment + 1 < path.size() && lengths[segment] < distance) ++segment;
        const double fraction = (distance - lengths[segment - 1]) / (lengths[segment] - lengths[segment - 1]);
        sampled.append(path[segment - 1] + (path[segment] - path[segment - 1]) * fraction);
    }
    double left = sampled.first().x(), right = left, top = sampled.first().y(), bottom = top;
    for (const auto& point : sampled) {
        left = std::min(left, point.x()); right = std::max(right, point.x());
        top = std::min(top, point.y()); bottom = std::max(bottom, point.y());
    }
    const double size = std::max(right - left, bottom - top);
    if (size < 0.000001) return {};
    const QPointF center((left + right) / 2, (top + bottom) / 2);
    for (auto& point : sampled) point = (point - center) / size;
    return sampled;
}

QVector<GestureMatch> matchGestures(const QVector<QPointF>& points, const QVector<GestureTrace>& traces)
{
    const auto path = normalizeGesturePath(points);
    if (path.isEmpty()) return {};
    QVector<GestureMatch> matches;
    for (const auto& trace : traces) {
        const auto candidate = normalizeGesturePath(trace.points);
        if (candidate.isEmpty()) continue;
        double distance = 0;
        for (int index = 0; index < path.size(); ++index) distance += QLineF(path[index], candidate[index]).length();
        matches.append({trace.id, std::clamp(100.0 * (1.0 - distance / path.size()), 0.0, 100.0)});
    }
    std::stable_sort(matches.begin(), matches.end(), [](const GestureMatch& a, const GestureMatch& b) { return a.score > b.score; });
    return matches;
}

QVector<GestureTrace> predefinedGestures()
{
    return {{"up", QStringLiteral("上"), {{0, 100}, {0, 0}}, false},
        {"down", QStringLiteral("下"), {{0, 0}, {0, 100}}, false},
        {"left", QStringLiteral("左"), {{100, 0}, {0, 0}}, false},
        {"right", QStringLiteral("右"), {{0, 0}, {100, 0}}, false},
        {"down-right", QStringLiteral("下右"), {{0, 0}, {0, 100}, {100, 100}}, false},
        {"down-left", QStringLiteral("下左"), {{100, 0}, {100, 100}, {0, 100}}, false},
        {"up-right", QStringLiteral("上右"), {{0, 100}, {0, 0}, {100, 0}}, false},
        {"up-left", QStringLiteral("上左"), {{100, 100}, {100, 0}, {0, 0}}, false},
        {"v", "V", {{0, 0}, {50, 100}, {100, 0}}, false},
        {"inverted-v", QStringLiteral("倒 V"), {{0, 100}, {50, 0}, {100, 100}}, false},
        {"z", "Z", {{0, 0}, {100, 0}, {0, 100}, {100, 100}}, false},
        {"square", QStringLiteral("方框"), {{0, 0}, {100, 0}, {100, 100}, {0, 100}, {0, 0}}, false}};
}

bool gestureEnabled(const Document& document, const QString& profileId)
{
    const auto* profile = findProfile(document, profileId);
    if (!profile) return false;
    return profile->gestures.availability < 0 ? !document.gestureSettings.defaultDisabled : profile->gestures.availability == 1;
}

QuickAction gestureOperation(const Document& document, const QString& profileId, const QString& traceId, const QString& input)
{
    const auto* global = findProfile(document, "global");
    const auto* profile = findProfile(document, profileId);
    const auto local = profile ? profile->gestures.bindings.value(traceId) : GestureBinding{};
    const auto fallback = global ? global->gestures.bindings.value(traceId) : GestureBinding{};
    if (input.isEmpty()) {
        const auto operation = local.direct.type == QuickActionType::InheritGlobal ? fallback.direct : local.direct;
        return operation.type == QuickActionType::InheritGlobal ? QuickAction{} : operation;
    }
    const auto name = normalizeCircleTrigger(input);
    for (const auto& trigger : {name, QStringLiteral("Any")}) {
        for (const auto& binding : {local, fallback}) {
            for (const auto& rule : binding.rules) {
                if (rule.trigger != trigger) continue;
                auto operation = circleQuickAction(rule);
                if (operation.type == QuickActionType::InheritGlobal) continue;
                if (trigger == "Any" && operation.type == QuickActionType::Action) operation.parameters = input;
                return operation;
            }
        }
    }
    return {};
}

bool gestureConfigured(const Document& document, const QString& profileId, const QString& traceId)
{
    if (gestureOperation(document, profileId, traceId).type != QuickActionType::None) return true;
    for (const auto& id : {profileId, QStringLiteral("global")})
        if (const auto* profile = findProfile(document, id); profile && !profile->gestures.bindings.value(traceId).rules.isEmpty()) return true;
    return false;
}

QString gestureLabel(const Document& document, const QString& profileId, const QString& traceId)
{
    for (const auto& id : {profileId, QStringLiteral("global")})
        if (const auto* profile = findProfile(document, id); profile && !profile->gestures.bindings.value(traceId).name.isEmpty())
            return profile->gestures.bindings.value(traceId).name;
    const auto operation = gestureOperation(document, profileId, traceId);
    if (operation.type != QuickActionType::None) return quickActionLabel(operation, document);
    for (const auto& trace : document.gestures) if (trace.id == traceId) return trace.name;
    return {};
}

QJsonObject serializeGestureSettings(const GestureSettings& s)
{
    return {{"mouseButton", s.mouseButton}, {"repeatKey", s.repeatKey}, {"activateWindow", s.activateWindow},
        {"showTrace", s.showTrace}, {"showText", s.showText}, {"fixedText", s.fixedText}, {"fadeTrace", s.fadeTrace},
        {"keyConfirm", s.keyConfirm}, {"defaultDisabled", s.defaultDisabled}, {"minimumMatch", s.minimumMatch},
        {"lineWidth", s.lineWidth}, {"hintDelayMs", s.hintDelayMs}, {"unmatchedColor", s.unmatchedColor}, {"matchedColor", s.matchedColor},
        {"advancedRules", [&] {
            QJsonArray rules;
            for (const auto& rule : s.advancedRules)
                rules.append(QJsonObject{{"id", rule.id}, {"profileId", rule.profileId}, {"mouseButton", rule.mouseButton},
                    {"guideKey", rule.guideKey}, {"longPress", rule.longPress}, {"longPressMs", rule.longPressMs}, {"enabled", rule.enabled}});
            return rules;
        }()}};
}

bool deserializeGestureSettings(const QJsonValue& value, GestureSettings& settings, QString& error)
{
    if (value.isUndefined()) return true;
    if (!value.isObject()) { error = QStringLiteral("手势设置必须为对象。"); return false; }
    auto data = serializeGestureSettings({});
    const auto incoming = value.toObject();
    for (auto it = incoming.begin(); it != incoming.end(); ++it) {
        if (!data.contains(it.key())) continue;
        if (it->type() != data.value(it.key()).type()) { error = QStringLiteral("手势设置 %1 类型无效。").arg(it.key()); return false; }
        data.insert(it.key(), it.value());
    }
    GestureSettings next;
    next.mouseButton = data.value("mouseButton").toString();
    next.repeatKey = normalizeCircleTrigger(data.value("repeatKey").toString());
    if (!QStringList{"none", "middle", "right", "x1", "x2"}.contains(next.mouseButton)
        || next.repeatKey.isEmpty() || next.repeatKey == "Any" || next.repeatKey == "ESCAPE") {
        error = QStringLiteral("手势触发键或重复触发键无效。"); return false;
    }
    for (const auto& entry : QList<QPair<QString, QPair<int, int>>>{{"minimumMatch", {0, 100}}, {"lineWidth", {1, 30}}, {"hintDelayMs", {0, 60000}}}) {
        const auto number = data.value(entry.first).toDouble();
        if (number != std::floor(number) || number < entry.second.first || number > entry.second.second) {
            error = QStringLiteral("手势设置 %1 超出范围。").arg(entry.first); return false;
        }
    }
    next.unmatchedColor = data.value("unmatchedColor").toString(); next.matchedColor = data.value("matchedColor").toString();
    if (!QColor::isValidColorName(next.unmatchedColor) || !QColor::isValidColorName(next.matchedColor)) {
        error = QStringLiteral("手势轨迹颜色无效。"); return false;
    }
    next.minimumMatch = data.value("minimumMatch").toInt(); next.lineWidth = data.value("lineWidth").toInt();
    next.hintDelayMs = data.value("hintDelayMs").toInt(); next.activateWindow = data.value("activateWindow").toBool();
    next.showTrace = data.value("showTrace").toBool(); next.showText = data.value("showText").toBool(); next.fixedText = data.value("fixedText").toBool();
    next.fadeTrace = data.value("fadeTrace").toBool(); next.keyConfirm = data.value("keyConfirm").toBool(); next.defaultDisabled = data.value("defaultDisabled").toBool();
    if (data.value("advancedRules").isArray()) {
        QSet<QString> ids;
        for (const auto& ruleVal : data.value("advancedRules").toArray()) {
            if (!ruleVal.isObject()) { error = QStringLiteral("高级鼠标触发规则格式无效。"); return false; }
            const auto object = ruleVal.toObject();
            GestureTriggerRule rule;
            rule.id = object.value("id").toString();
            rule.profileId = object.value("profileId").toString();
            rule.mouseButton = object.value("mouseButton").toString();
            const auto guide = object.value("guideKey").toString().trimmed();
            if (guide.compare(QStringLiteral("Ctrl"), Qt::CaseInsensitive) == 0) rule.guideKey = QStringLiteral("Ctrl");
            else if (guide.compare(QStringLiteral("Alt"), Qt::CaseInsensitive) == 0) rule.guideKey = QStringLiteral("Alt");
            else if (guide.compare(QStringLiteral("Shift"), Qt::CaseInsensitive) == 0) rule.guideKey = QStringLiteral("Shift");
            else if (guide.compare(QStringLiteral("Win"), Qt::CaseInsensitive) == 0) rule.guideKey = QStringLiteral("Win");
            else rule.guideKey = normalizeCircleTrigger(guide);
            rule.longPress = object.value("longPress").toBool();
            rule.longPressMs = object.value("longPressMs").toInt();
            rule.enabled = object.value("enabled").toBool(true);
            if (rule.id.isEmpty() || ids.contains(rule.id) || rule.id.size() > 128
                || !QStringList{"middle", "right", "x1", "x2"}.contains(rule.mouseButton)
                || rule.guideKey.isEmpty() || rule.guideKey == "Any" || rule.guideKey == "ESCAPE"
                || rule.longPressMs < 100 || rule.longPressMs > 5000) {
                error = QStringLiteral("高级鼠标触发规则无效。"); return false;
            }
            ids.insert(rule.id); next.advancedRules.append(rule);
        }
        if (next.advancedRules.size() > 128) { error = QStringLiteral("高级鼠标触发规则超过 128 条。"); return false; }
    }
    settings = next; error.clear(); return true;
}

QJsonArray serializeGestureTraces(const QVector<GestureTrace>& traces)
{
    QJsonArray result;
    for (const auto& trace : traces) {
        QJsonArray points;
        for (const auto& point : trace.points) points.append(QJsonArray{point.x(), point.y()});
        result.append(QJsonObject{{"id", trace.id}, {"name", trace.name}, {"custom", trace.custom}, {"points", points}});
    }
    return result;
}

bool deserializeGestureTraces(const QJsonValue& value, QVector<GestureTrace>& traces, QString& error)
{
    if (value.isUndefined()) return true;
    const auto fail = [&] { error = QStringLiteral("手势轨迹格式无效、ID 重复或坐标无效。"); return false; };
    if (!value.isArray() || value.toArray().size() > 1000) return fail();
    QVector<GestureTrace> next; QSet<QString> ids;
    for (const auto& entry : value.toArray()) {
        if (!entry.isObject()) return fail();
        const auto data = entry.toObject();
        if (!data.value("id").isString() || !data.value("name").isString() || !data.value("custom").isBool() || !data.value("points").isArray()) return fail();
        GestureTrace trace; trace.id = data.value("id").toString(); trace.name = data.value("name").toString(); trace.custom = data.value("custom").toBool();
        if (trace.id.isEmpty() || trace.id.size() > 128 || ids.contains(trace.id) || trace.name.size() > 256 || data.value("points").toArray().size() > 4096) return fail();
        for (const auto& item : data.value("points").toArray()) {
            const auto point = item.toArray();
            if (point.size() != 2 || !point[0].isDouble() || !point[1].isDouble()
                || !std::isfinite(point[0].toDouble()) || !std::isfinite(point[1].toDouble())
                || std::abs(point[0].toDouble()) > 10000000 || std::abs(point[1].toDouble()) > 10000000) return fail();
            trace.points.append({point[0].toDouble(), point[1].toDouble()});
        }
        if (normalizeGesturePath(trace.points).isEmpty()) return fail();
        ids.insert(trace.id); next.append(trace);
    }
    traces = next; error.clear(); return true;
}

QJsonObject serializeGestureLayout(const GestureLayout& layout)
{
    QJsonObject bindings;
    for (auto it = layout.bindings.begin(); it != layout.bindings.end(); ++it) {
        QJsonArray rules;
        for (const auto& rule : it->rules) {
            QJsonObject item{{"trigger", rule.trigger}, {"actionId", rule.actionId}, {"parameters", rule.parameters}};
            if (rule.operation) item.insert("operation", serializeQuickAction(*rule.operation));
            rules.append(item);
        }
        bindings.insert(it.key(), QJsonObject{{"name", it->name}, {"direct", serializeQuickAction(it->direct)}, {"rules", rules}});
    }
    return {{"availability", layout.availability}, {"bindings", bindings}};
}

bool deserializeGestureLayout(const QJsonValue& value, const QSet<QString>& traceIds, const QSet<QString>& actionIds, GestureLayout& layout, QString& error)
{
    if (value.isUndefined()) return true;
    const auto fail = [&] { error = QStringLiteral("手势场景、轨迹引用或按键规则无效。"); return false; };
    if (!value.isObject()) return fail();
    const auto data = value.toObject(); const double availability = data.value("availability").toDouble(-2);
    if ((availability != -1 && availability != 0 && availability != 1) || !data.value("bindings").isObject()) return fail();
    GestureLayout next; next.availability = static_cast<int>(availability);
    const auto bindings = data.value("bindings").toObject();
    for (auto it = bindings.begin(); it != bindings.end(); ++it) {
        if (!traceIds.contains(it.key()) || !it->isObject()) return fail();
        const auto binding = it->toObject(); GestureBinding record;
        if (!binding.value("name").isString() || binding.value("name").toString().size() > 256 || !binding.value("rules").isArray()
            || binding.value("rules").toArray().size() > 256) return fail();
        record.name = binding.value("name").toString();
        if (!deserializeQuickAction(binding.value("direct"), actionIds, record.direct, error)) return false;
        QSet<QString> triggers;
        for (const auto& entry : binding.value("rules").toArray()) {
            if (!entry.isObject()) return fail();
            const auto rule = entry.toObject();
            if (!rule.value("trigger").isString() || !rule.value("actionId").isString() || !rule.value("parameters").isString()) return fail();
            CircleKeyRule item{normalizeCircleTrigger(rule.value("trigger").toString()), rule.value("actionId").toString(), rule.value("parameters").toString()};
            if (item.trigger.isEmpty() || item.trigger == "ESCAPE" || triggers.contains(item.trigger)) return fail();
            if (item.parameters.size() > 65536) return fail();
            if (rule.contains("operation")) {
                QuickAction operation;
                if (!item.actionId.isEmpty() || !item.parameters.isEmpty()) return fail();
                if (!deserializeQuickAction(rule.value("operation"), actionIds, operation, error)) return false;
                item.operation = operation;
            } else if (!item.actionId.isEmpty() && !actionIds.contains(item.actionId)) return fail();
            record.rules.append(item); triggers.insert(item.trigger);
        }
        next.bindings.insert(it.key(), record);
    }
    layout = next; error.clear(); return true;
}
}
