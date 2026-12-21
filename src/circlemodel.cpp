#include "circlemodel.h"
#include <QColor>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <cmath>
#include <numbers>
#include <windows.h>

namespace ap {
bool circlePositionConfigured(const CirclePosition& position)
{
    return !position.actionId.isEmpty() || !position.rules.isEmpty()
        || (position.operation && position.operation->type!=QuickActionType::InheritGlobal);
}

QuickAction circleQuickAction(const CirclePosition& position)
{
    if(position.operation)return *position.operation;
    return {position.actionId.isEmpty()?QuickActionType::None:QuickActionType::Action,position.actionId,position.parameters};
}

QuickAction circleQuickAction(const CircleKeyRule& rule)
{
    if(rule.operation)return *rule.operation;
    return {rule.actionId.isEmpty()?QuickActionType::None:QuickActionType::Action,rule.actionId,rule.parameters};
}

QString circleProfileForContext(const Document& document, const QString& process, const QString& surface)
{
    if (surface == "desktop" || surface == "taskbar") return surface;
    auto name = QFileInfo(process).fileName();
    if (name.endsWith(".exe", Qt::CaseInsensitive)) name.chop(4);
    for (const auto& profile : document.profiles) {
        if (profile.processes.isEmpty() || name.isEmpty()) continue;
        for (auto alias : profile.processes.split(';', Qt::SkipEmptyParts)) {
            alias = alias.trimmed();
            if (alias.endsWith(".exe", Qt::CaseInsensitive)) alias.chop(4);
            if (alias.compare(name, Qt::CaseInsensitive) == 0) return profile.id;
        }
    }
    return QStringLiteral("generic");
}

bool circleEnabled(const Document& document, const QString& profileId)
{
    const auto* profile = findProfile(document, profileId);
    if (!profile) return false;
    if (profile->circle.availability >= 0) return profile->circle.availability == 1;
    return !document.circle.defaultDisabled;
}

const CirclePosition* circlePosition(const Document& document, const QString& profileId, int position, CircleDisplay display)
{
    if (position < 0 || position >= CirclePositions) return nullptr;
    const auto* global = findProfile(document, "global");
    const auto* profile = findProfile(document, profileId);
    if (position >= 24 || display == CircleDisplay::Global || profileId == "global")
        return global ? &global->circle.positions[position] : nullptr;
    if (profile && (display == CircleDisplay::Current || circlePositionConfigured(profile->circle.positions[position])))
        return &profile->circle.positions[position];
    if (display == CircleDisplay::Current) return nullptr;
    return global ? &global->circle.positions[position] : nullptr;
}

int circleHitTest(QPointF offset, qreal radius, bool outer16, bool editing)
{
    if (radius <= 0) return -1;
    const auto distance = std::hypot(offset.x(), offset.y());
    if (distance < radius * 0.16 || (editing && distance > radius * 1.32)) return -1;
    const bool inner = distance < radius * 0.55;
    const bool expanded = distance > radius;
    const int count = !inner && !expanded && outer16 ? 16 : 8;
    auto angle = std::atan2(offset.x(), -offset.y());
    if (angle < 0) angle += 2 * std::numbers::pi;
    const int direction = static_cast<int>(std::floor(angle / (2 * std::numbers::pi / count) + 0.5)) % count;
    return (expanded ? 24 : inner ? 0 : 8) + direction;
}

QString normalizeCircleTrigger(const QString& input)
{
    const auto text = input.trimmed();
    for (const auto* name : {"Any", "LeftButton", "RightButton", "MiddleButton", "X1", "X2",
                             "WheelUp", "WheelDown", "WheelLeft", "WheelRight"})
        if (text.compare(QLatin1String(name), Qt::CaseInsensitive) == 0) return QString::fromLatin1(name);
    HotkeySpec spec;
    QString error;
    if (text.contains('+')) {
        if(parseHotkey(text,spec,error))return spec.text;
        const int separator=text.lastIndexOf('+');
        const auto key=normalizeCircleTrigger(text.mid(separator+1));
        if(!key.isEmpty()&&parseHotkey(text.left(separator+1)+"Space",spec,error))
            return spec.text.left(spec.text.size()-5)+key;
        return {};
    }
    if (parseHotkey("Ctrl+" + text, spec, error)) return spec.text.mid(5);
    for(unsigned int key=1;key<255;++key){
        const auto name=circleVirtualKeyName(key);
        if(!name.isEmpty()&&text.compare(name,Qt::CaseInsensitive)==0)return name;
    }
    return {};
}

QString circleVirtualKeyName(unsigned int key)
{
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')) return QString(QChar(key));
    if (key >= VK_F1 && key <= VK_F24) return "F" + QString::number(key - VK_F1 + 1);
    if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9) return "NumPad" + QString::number(key - VK_NUMPAD0);
    static const QHash<unsigned int, QString> names{{VK_SPACE,"Space"},{VK_TAB,"TAB"},{VK_RETURN,"ENTER"},
        {VK_ESCAPE,"ESCAPE"},{VK_HOME,"HOME"},{VK_END,"END"},{VK_PRIOR,"PAGEUP"},{VK_NEXT,"PAGEDOWN"},
        {VK_INSERT,"INSERT"},{VK_DELETE,"DELETE"},{VK_UP,"UP"},{VK_DOWN,"DOWN"},{VK_LEFT,"LEFT"},
        {VK_RIGHT,"RIGHT"},{VK_BACK,"Backspace"},{VK_MULTIPLY,"Multiply"},{VK_ADD,"Add"},
        {VK_SUBTRACT,"Subtract"},{VK_DECIMAL,"Decimal"},{VK_DIVIDE,"Divide"},{VK_SEPARATOR,"Separator"},
        {VK_CAPITAL,"CapsLock"},{VK_NUMLOCK,"NumLock"},{VK_SCROLL,"ScrollLock"},{VK_PAUSE,"Pause"},
        {VK_SNAPSHOT,"PrintScreen"},{VK_APPS,"Apps"},{VK_OEM_1,"OemSemicolon"},{VK_OEM_PLUS,"OemPlus"},
        {VK_OEM_COMMA,"OemComma"},{VK_OEM_MINUS,"OemMinus"},{VK_OEM_PERIOD,"OemPeriod"},
        {VK_OEM_2,"OemQuestion"},{VK_OEM_3,"OemTilde"},{VK_OEM_4,"OemOpenBrackets"},
        {VK_OEM_5,"OemPipe"},{VK_OEM_6,"OemCloseBrackets"},{VK_OEM_7,"OemQuotes"},{VK_OEM_102,"OemBackslash"},
        {VK_VOLUME_MUTE,"VolumeMute"},{VK_VOLUME_DOWN,"VolumeDown"},{VK_VOLUME_UP,"VolumeUp"},
        {VK_MEDIA_NEXT_TRACK,"MediaNextTrack"},{VK_MEDIA_PREV_TRACK,"MediaPreviousTrack"},
        {VK_MEDIA_STOP,"MediaStop"},{VK_MEDIA_PLAY_PAUSE,"MediaPlayPause"},
        {VK_BROWSER_BACK,"BrowserBack"},{VK_BROWSER_FORWARD,"BrowserForward"},{VK_BROWSER_REFRESH,"BrowserRefresh"},
        {VK_BROWSER_STOP,"BrowserStop"},{VK_BROWSER_SEARCH,"BrowserSearch"},{VK_BROWSER_FAVORITES,"BrowserFavorites"},
        {VK_BROWSER_HOME,"BrowserHome"}};
    if(names.contains(key))return names.value(key);
    return key>0&&key<255 ? QString("VK_%1").arg(key,2,16,QLatin1Char('0')).toUpper() : QString();
}

QJsonObject serializeCircleSettings(const CircleSettings& s)
{
    return {{"mouseButton",s.mouseButton},{"repeatKey",s.repeatKey},{"size",s.size},{"timeoutMs",s.timeoutMs},
        {"outer16",s.outer16},{"hideLabels",s.hideLabels},{"constrainToScreen",s.constrainToScreen},
        {"moveCursor",s.moveCursor},{"defaultDisabled",s.defaultDisabled},{"labelColor",s.labelColor},
        {"buttonColor",s.buttonColor},{"hoverColor",s.hoverColor},{"separatorColor",s.separatorColor},
        {"indicatorColor",s.indicatorColor},{"iconColor",s.iconColor},{"backgroundColor",s.backgroundColor},
        {"backgroundOpacity",s.backgroundOpacity},{"backgroundImage",s.backgroundImage},
        {"overlayColor",s.overlayColor},{"overlayOpacity",s.overlayOpacity},{"shadow",s.shadow}};
}

bool deserializeCircleSettings(const QJsonValue& value, CircleSettings& settings, QString& error)
{
    if (value.isUndefined()) return true;
    if (!value.isObject()) { error = QStringLiteral("轮盘设置必须是对象。"); return false; }
    auto next = CircleSettings{};
    auto data = serializeCircleSettings(next);
    const auto incoming = value.toObject();
    for (auto it = incoming.begin(); it != incoming.end(); ++it) {
        if (!data.contains(it.key())) continue;
        if (it->type() != data.value(it.key()).type()) {
            error = QStringLiteral("轮盘设置 %1 类型无效。").arg(it.key()); return false;
        }
        data.insert(it.key(), it.value());
    }
    for (const auto& field : {QString("size"),QString("timeoutMs"),QString("backgroundOpacity"),QString("overlayOpacity")}) {
        const double number = data.value(field).toDouble();
        const int low = field == "size" ? 160 : 0;
        const int high = field == "size" ? 1000 : field == "timeoutMs" ? 600000 : 100;
        if (number != std::floor(number) || number < low || number > high) {
            error = QStringLiteral("轮盘设置 %1 超出范围。").arg(field); return false;
        }
    }
    next.mouseButton = data.value("mouseButton").toString();
    if (!QStringList{"none","middle","right","x1","x2"}.contains(next.mouseButton)) {
        error = QStringLiteral("轮盘触发鼠标键无效。"); return false;
    }
    next.repeatKey = normalizeCircleTrigger(data.value("repeatKey").toString());
    if (next.repeatKey.isEmpty() || next.repeatKey == "Any" || next.repeatKey == "ESCAPE") {
        error = QStringLiteral("轮盘重复触发键无效。"); return false;
    }
    for (const auto* key : {"labelColor","buttonColor","hoverColor","separatorColor","indicatorColor","iconColor","backgroundColor","overlayColor"}) {
        if (!QColor::isValidColorName(data.value(QLatin1String(key)).toString())) {
            error = QStringLiteral("轮盘颜色 %1 无效。").arg(QLatin1String(key)); return false;
        }
    }
    next.size=data.value("size").toInt(); next.timeoutMs=data.value("timeoutMs").toInt();
    next.outer16=data.value("outer16").toBool(); next.hideLabels=data.value("hideLabels").toBool();
    next.constrainToScreen=data.value("constrainToScreen").toBool(); next.moveCursor=data.value("moveCursor").toBool();
    next.defaultDisabled=data.value("defaultDisabled").toBool(); next.shadow=data.value("shadow").toBool();
    next.labelColor=data.value("labelColor").toString(); next.buttonColor=data.value("buttonColor").toString();
    next.hoverColor=data.value("hoverColor").toString(); next.separatorColor=data.value("separatorColor").toString();
    next.indicatorColor=data.value("indicatorColor").toString(); next.iconColor=data.value("iconColor").toString();
    next.backgroundColor=data.value("backgroundColor").toString(); next.backgroundOpacity=data.value("backgroundOpacity").toInt();
    next.backgroundImage=data.value("backgroundImage").toString(); next.overlayColor=data.value("overlayColor").toString();
    next.overlayOpacity=data.value("overlayOpacity").toInt();
    if (next.backgroundImage.size() > 32767) { error=QStringLiteral("轮盘背景图片路径过长。"); return false; }
    settings = next; return true;
}

QJsonObject serializeCircleLayout(const CircleLayout& layout)
{
    QJsonArray positions;
    for (const auto& position : layout.positions) {
        QJsonArray rules;
        for (const auto& rule : position.rules) {
            QJsonObject item{{"trigger",rule.trigger},{"actionId",rule.actionId},{"parameters",rule.parameters}};
            if(rule.operation)item.insert("operation",serializeQuickAction(*rule.operation));
            rules.append(item);
        }
        QJsonObject item{{"actionId",position.actionId},{"parameters",position.parameters},{"rules",rules}};
        if(position.operation)item.insert("operation",serializeQuickAction(*position.operation));
        positions.append(item);
    }
    return {{"availability",layout.availability},{"positions",positions}};
}

bool deserializeCircleLayout(const QJsonValue& value, const QSet<QString>& actionIds, CircleLayout& layout, QString& error)
{
    if (value.isUndefined()) return true;
    const auto fail = [&error] { error=QStringLiteral("轮盘位置、动作引用或按键规则格式无效。"); return false; };
    if (!value.isObject()) return fail();
    const auto data = value.toObject();
    const double availability = data.value("availability").toDouble(-2);
    if (availability != -1 && availability != 0 && availability != 1) return fail();
    if (!data.value("positions").isArray() || data.value("positions").toArray().size() != CirclePositions) return fail();
    CircleLayout next; next.availability=static_cast<int>(availability);
    int index=0;
    for (const auto& entry : data.value("positions").toArray()) {
        if (!entry.isObject()) return fail();
        const auto object=entry.toObject(); auto& position=next.positions[index++];
        if (!object.value("actionId").isString() || !object.value("parameters").isString() || !object.value("rules").isArray()) return fail();
        position.actionId=object.value("actionId").toString(); position.parameters=object.value("parameters").toString();
        if ((!position.actionId.isEmpty() && !actionIds.contains(position.actionId)) || position.parameters.size()>65536) return fail();
        if(object.contains("operation")){
            QuickAction operation;
            if(!position.actionId.isEmpty()||!position.parameters.isEmpty())return fail();
            if(!deserializeQuickAction(object.value("operation"),actionIds,operation,error))return false;
            position.operation=operation;
        }
        if (object.value("rules").toArray().size()>256) return fail();
        QSet<QString> triggers;
        for (const auto& item : object.value("rules").toArray()) {
            if (!item.isObject()) return fail();
            const auto rule=item.toObject();
            if (!rule.value("trigger").isString() || !rule.value("actionId").isString() || !rule.value("parameters").isString()) return fail();
            CircleKeyRule record{normalizeCircleTrigger(rule.value("trigger").toString()),rule.value("actionId").toString(),rule.value("parameters").toString()};
            if (record.trigger.isEmpty() || record.trigger=="ESCAPE" || triggers.contains(record.trigger)
                || record.parameters.size()>65536) return fail();
            if(rule.contains("operation")){
                QuickAction operation;
                if(!record.actionId.isEmpty()||!record.parameters.isEmpty())return fail();
                if(!deserializeQuickAction(rule.value("operation"),actionIds,operation,error))return false;
                record.operation=operation;
            }else if(!actionIds.contains(record.actionId))return fail();
            triggers.insert(record.trigger); position.rules.append(record);
        }
    }
    layout=next; return true;
}
}
