#include <windows.h>
#include <tlhelp32.h>
#include <Wtsapi32.h>

#include "automationtriggers.h"
#include "inputsequence.h"
#include "circlemodel.h"
#include "platform.h"

#include <QDir>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkInterface>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>
#include <algorithm>
#include <utility>

namespace ap {
namespace {

constexpr qsizetype textCommandPackageMaxRules = 500;
constexpr auto textCommandPackageFormat = "actionpanel.text-commands";

QString extKindKey(ExtendedHotkeyKind k)
{
    switch (k) {
    case ExtendedHotkeyKind::DoubleTap: return QStringLiteral("doubleTap");
    case ExtendedHotkeyKind::HoldKey: return QStringLiteral("holdKey");
    case ExtendedHotkeyKind::KeySequence: return QStringLiteral("keySequence");
    }
    return QStringLiteral("doubleTap");
}

bool extKindFromKey(const QString& s, ExtendedHotkeyKind& out)
{
    if (s == "doubleTap") { out = ExtendedHotkeyKind::DoubleTap; return true; }
    if (s == "holdKey") { out = ExtendedHotkeyKind::HoldKey; return true; }
    if (s == "keySequence") { out = ExtendedHotkeyKind::KeySequence; return true; }
    return false;
}

QString autoKindKey(AutoTriggerKind k)
{
    switch (k) {
    case AutoTriggerKind::Startup: return QStringLiteral("startup");
    case AutoTriggerKind::Interval: return QStringLiteral("interval");
    case AutoTriggerKind::DailyTime: return QStringLiteral("dailyTime");
    case AutoTriggerKind::WindowActivated: return QStringLiteral("windowActivated");
    case AutoTriggerKind::ClipboardChanged: return QStringLiteral("clipboardChanged");
    case AutoTriggerKind::FileModified: return QStringLiteral("fileModified");
    case AutoTriggerKind::ProcessStarted: return QStringLiteral("processStarted");
    case AutoTriggerKind::ProcessExited: return QStringLiteral("processExited");
    case AutoTriggerKind::NetworkConnected: return QStringLiteral("networkConnected");
    case AutoTriggerKind::NetworkDisconnected: return QStringLiteral("networkDisconnected");
    case AutoTriggerKind::SessionSwitch: return QStringLiteral("sessionSwitch");
    case AutoTriggerKind::SessionLock: return QStringLiteral("sessionLock");
    case AutoTriggerKind::SessionUnlock: return QStringLiteral("sessionUnlock");
    case AutoTriggerKind::SessionLogon: return QStringLiteral("sessionLogon");
    case AutoTriggerKind::SessionLogoff: return QStringLiteral("sessionLogoff");
    case AutoTriggerKind::SessionRemoteConnect: return QStringLiteral("sessionRemoteConnect");
    case AutoTriggerKind::SessionRemoteDisconnect: return QStringLiteral("sessionRemoteDisconnect");
    case AutoTriggerKind::SessionConsoleConnect: return QStringLiteral("sessionConsoleConnect");
    case AutoTriggerKind::SessionConsoleDisconnect: return QStringLiteral("sessionConsoleDisconnect");
    case AutoTriggerKind::PowerResume: return QStringLiteral("powerResume");
    case AutoTriggerKind::PowerSuspend: return QStringLiteral("powerSuspend");
    case AutoTriggerKind::SessionEnding: return QStringLiteral("sessionEnding");
    case AutoTriggerKind::DisplaySettingsChanged: return QStringLiteral("displaySettingsChanged");
    case AutoTriggerKind::UserPreferenceChanged: return QStringLiteral("userPreferenceChanged");
    }
    return QStringLiteral("interval");
}

bool autoKindFromKey(const QString& s, AutoTriggerKind& out)
{
    if (s == "startup") { out = AutoTriggerKind::Startup; return true; }
    if (s == "interval") { out = AutoTriggerKind::Interval; return true; }
    if (s == "dailyTime") { out = AutoTriggerKind::DailyTime; return true; }
    if (s == "windowActivated") { out = AutoTriggerKind::WindowActivated; return true; }
    if (s == "clipboardChanged") { out = AutoTriggerKind::ClipboardChanged; return true; }
    if (s == "fileModified") { out = AutoTriggerKind::FileModified; return true; }
    if (s == "processStarted") { out = AutoTriggerKind::ProcessStarted; return true; }
    if (s == "processExited") { out = AutoTriggerKind::ProcessExited; return true; }
    if (s == "networkConnected") { out = AutoTriggerKind::NetworkConnected; return true; }
    if (s == "networkDisconnected") { out = AutoTriggerKind::NetworkDisconnected; return true; }
    if (s == "sessionSwitch") { out = AutoTriggerKind::SessionSwitch; return true; }
    if (s == "sessionLock") { out = AutoTriggerKind::SessionLock; return true; }
    if (s == "sessionUnlock") { out = AutoTriggerKind::SessionUnlock; return true; }
    if (s == "sessionLogon") { out = AutoTriggerKind::SessionLogon; return true; }
    if (s == "sessionLogoff") { out = AutoTriggerKind::SessionLogoff; return true; }
    if (s == "sessionRemoteConnect") { out = AutoTriggerKind::SessionRemoteConnect; return true; }
    if (s == "sessionRemoteDisconnect") { out = AutoTriggerKind::SessionRemoteDisconnect; return true; }
    if (s == "sessionConsoleConnect") { out = AutoTriggerKind::SessionConsoleConnect; return true; }
    if (s == "sessionConsoleDisconnect") { out = AutoTriggerKind::SessionConsoleDisconnect; return true; }
    if (s == "powerResume") { out = AutoTriggerKind::PowerResume; return true; }
    if (s == "powerSuspend") { out = AutoTriggerKind::PowerSuspend; return true; }
    if (s == "sessionEnding") { out = AutoTriggerKind::SessionEnding; return true; }
    if (s == "displaySettingsChanged") { out = AutoTriggerKind::DisplaySettingsChanged; return true; }
    if (s == "userPreferenceChanged") { out = AutoTriggerKind::UserPreferenceChanged; return true; }
    return false;
}

QString normalizedProcess(QString value)
{
    value = value.trimmed().toCaseFolded();
    if (value.endsWith(QStringLiteral(".exe"))) value.chop(4);
    return value;
}

QSet<QString> runningProcessNames()
{
    QSet<QString> result;
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return result;
    PROCESSENTRY32W entry{sizeof(entry)};
    if (Process32FirstW(snapshot, &entry)) {
        do {
            const auto name = normalizedProcess(QString::fromWCharArray(entry.szExeFile));
            if (!name.isEmpty()) result.insert(name);
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return result;
}

bool networkInterfaceConnected()
{
    for (const auto& iface : QNetworkInterface::allInterfaces()) {
        const auto flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp)
            || !(flags & QNetworkInterface::IsRunning)
            || (flags & QNetworkInterface::IsLoopBack)) continue;
        for (const auto& entry : iface.addressEntries()) {
            const auto address = entry.ip();
            if (!address.isNull() && !address.isLoopback()) return true;
        }
    }
    return false;
}

bool processTargetMatches(const QString& target, const QString& process)
{
    const auto normalizedTarget = normalizedProcess(target);
    return normalizedTarget.isEmpty() || process.contains(normalizedTarget, Qt::CaseInsensitive);
}

QRegularExpression textPattern(const TextCommandRule& rule)
{
    return QRegularExpression(QStringLiteral("(*LIMIT_MATCH=10000)(*LIMIT_DEPTH=128)(?:%1)\\z").arg(rule.keyword),
        rule.caseSensitive ? QRegularExpression::NoPatternOption : QRegularExpression::CaseInsensitiveOption);
}

QString expandCaptures(const QString& value, const QStringList& groups, bool encode)
{
    static const QRegularExpression token(QStringLiteral(R"(\{\$(\d+)\})"));
    QString result;
    qsizetype offset = 0;
    auto matches = token.globalMatch(value);
    while (matches.hasNext()) {
        const auto match = matches.next();
        result += QStringView(value).mid(offset, match.capturedStart() - offset);
        bool ok = false;
        const int index = match.captured(1).toInt(&ok);
        if (ok && index >= 0 && index < groups.size()) {
            const auto& group = groups.at(index);
            result += encode ? QString::fromLatin1(QUrl::toPercentEncoding(group)) : group;
        }
        offset = match.capturedEnd();
    }
    result += QStringView(value).mid(offset);
    return result;
}

} // namespace

QString textCommandVirtualKeyName(unsigned int virtualKey)
{
    switch (virtualKey) {
    case VK_TAB: return QStringLiteral("Tab");
    case VK_RETURN: return QStringLiteral("Enter");
    case VK_BACK:
    case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT:
    case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
    case VK_MENU: case VK_LMENU: case VK_RMENU:
    case VK_LWIN: case VK_RWIN:
    case VK_PROCESSKEY: case VK_PACKET:
        return {};
    default:
        return virtualKey >= VK_TAB ? circleVirtualKeyName(virtualKey) : QString();
    }
}

QString normalizeTextCommandTriggerKey(const QString& key)
{
    const auto trimmed = key.trimmed();
    if (trimmed.isEmpty()) return {};
    static const auto names = [] {
        QHash<QString, QString> result;
        for (unsigned int vk = VK_TAB; vk < 255; ++vk) {
            const auto name = textCommandVirtualKeyName(vk);
            if (!name.isEmpty()) result.insert(name.toUpper(), name);
        }
        return result;
    }();
    return names.value(trimmed.toUpper());
}

const QVector<QuickActionType>& textCommandOperationTypes()
{
    static const QVector<QuickActionType> types{
        QuickActionType::InputText, QuickActionType::PasteText, QuickActionType::PasteHtml,
        QuickActionType::InputScript, QuickActionType::Operation, QuickActionType::RunOrOpen,
        QuickActionType::InputRecord};
    return types;
}

QString validateTextCommand(const TextCommandRule& rule)
{
    if (rule.keyword.isEmpty()) return QStringLiteral("请填写缩写或正则表达式。");
    if (rule.operation.type != QuickActionType::None) {
        if (!textCommandOperationTypes().contains(rule.operation.type))
            return QStringLiteral("该快速操作不适用于文本指令。");
        if (!rule.actionId.isEmpty() || !rule.replacementText.isEmpty()
            || !rule.shortcut.isEmpty() || !rule.inputScript.isEmpty())
            return QStringLiteral("快速操作不能与其他文本指令操作混填。");
        if (rule.operation.content.isEmpty()) return QStringLiteral("请填写操作内容。");
        const auto error = validateQuickAction(rule.operation, {});
        if (!error.isEmpty()) return error;
    }
    if ((!rule.shortcut.isEmpty() || !rule.inputScript.isEmpty()) &&
        (!rule.actionId.isEmpty() || !rule.replacementText.isEmpty() ||
         (!rule.shortcut.isEmpty() && !rule.inputScript.isEmpty())))
        return QStringLiteral("发送快捷键、键入内容、替换文本和运行动作须分别配置。");
    if (!rule.shortcut.isEmpty()) {
        QVector<QVector<quint16>> chords;
        QString error;
        if (!platform::parseKeys(rule.shortcut, chords, error)) return error;
    }
    if (rule.inputScript.startsWith("FILE:", Qt::CaseInsensitive)) {
        const auto path = rule.inputScript.mid(5).trimmed();
        if (path.isEmpty() || path.contains('\n') || path.contains('\r'))
            return QStringLiteral("FILE: 后请填写一行文本文件路径。");
    } else if (!rule.inputScript.isEmpty()) {
        QVector<InputCommand> commands;
        QString error;
        if (!compileSendKeys(rule.inputScript, commands, error)) return error;
        if (commands.isEmpty()) return QStringLiteral("键入内容须包含有效的按键或文本。");
    }
    if (!rule.triggerKey.isEmpty() && rule.triggerKey.compare(QStringLiteral("Default"), Qt::CaseInsensitive)
        && normalizeTextCommandTriggerKey(rule.triggerKey).isEmpty())
        return QStringLiteral("请选择一个不带修饰键的触发键、默认键或即时触发。");
    if (rule.regularExpression) {
        const auto pattern = textPattern(rule);
        if (!pattern.isValid()) return QStringLiteral("正则表达式无效（%1）。").arg(pattern.errorString());
        if (rule.passFirstCaptureAsParameter && pattern.captureCount() < 1)
            return QStringLiteral("正则表达式须包含至少一个捕获组。");
    }
    return {};
}

QJsonObject serializeAutomationConfig(const AutomationTriggerConfig& config)
{
    QJsonArray tcArr, ehArr, atArr;
    for (const auto& r : config.textCommands) {
        QJsonObject entry{
            {"id", r.id}, {"keyword", r.keyword}, {"actionId", r.actionId},
            {"replacementText", r.replacementText}, {"parameters", r.parameters},
            {"processFilter", r.processFilter}, {"triggerKey", r.triggerKey},
            {"enabled", r.enabled}, {"caseSensitive", r.caseSensitive},
            {"regularExpression", r.regularExpression},
            {"passFirstCaptureAsParameter", r.passFirstCaptureAsParameter},
            {"description", r.description}, {"group", r.group}, {"imeBackspace", r.imeBackspace},
            {"shortcut", r.shortcut}, {"inputScript", r.inputScript}};
        if (r.operation.type != QuickActionType::None)
            entry.insert("operation", serializeQuickAction(r.operation));
        tcArr.append(entry);
    }
    for (const auto& r : config.extendedHotkeys) {
        ehArr.append(QJsonObject{
            {"id", r.id}, {"kind", extKindKey(r.kind)}, {"key", r.key}, {"secondaryKey", r.secondaryKey},
            {"thresholdMs", r.thresholdMs}, {"actionId", r.actionId}, {"parameters", r.parameters},
            {"processFilter", r.processFilter}, {"enabled", r.enabled}});
    }
    for (const auto& r : config.autoTriggers) {
        atArr.append(QJsonObject{
            {"id", r.id}, {"name", r.name}, {"kind", autoKindKey(r.kind)},
            {"intervalSeconds", r.intervalSeconds}, {"timeOfDay", r.timeOfDay},
            {"matchTarget", r.matchTarget}, {"actionId", r.actionId},
            {"parameters", r.parameters}, {"enabled", r.enabled}});
    }
    return QJsonObject{{"textCommands", tcArr}, {"extendedHotkeys", ehArr}, {"autoTriggers", atArr},
        {"textCommandSettings", QJsonObject{{"enabled", config.textCommandsEnabled},
            {"defaultKey", config.textCommandDefaultKey}, {"excludedProcesses", config.textCommandExcludedProcesses}}}};
}

bool deserializeAutomationConfig(const QJsonObject& obj, AutomationTriggerConfig& config, QString& error)
{
    AutomationTriggerConfig next;
    const auto textSettings = obj.value("textCommandSettings").toObject();
    next.textCommandsEnabled = textSettings.value("enabled").toBool(true);
    const auto defaultKey = normalizeTextCommandTriggerKey(textSettings.value("defaultKey").toString());
    if (!defaultKey.isEmpty()) next.textCommandDefaultKey = defaultKey;
    next.textCommandExcludedProcesses = textSettings.value("excludedProcesses").toString();
    for (const auto& v : obj.value("textCommands").toArray()) {
        const auto o = v.toObject();
        TextCommandRule r;
        r.id = o.value("id").toString();
        r.keyword = o.value("keyword").toString();
        if (r.keyword.isEmpty()) { error = QStringLiteral("文本指令缺少触发词。"); return false; }
        r.actionId = o.value("actionId").toString();
        r.replacementText = o.value("replacementText").toString();
        r.parameters = o.value("parameters").toString();
        r.processFilter = o.value("processFilter").toString();
        r.triggerKey = o.value("triggerKey").toString();
        if (const auto key = normalizeTextCommandTriggerKey(r.triggerKey); !key.isEmpty())
            r.triggerKey = key;
        r.enabled = o.value("enabled").toBool(true);
        r.caseSensitive = o.value("caseSensitive").toBool(false);
        r.regularExpression = o.value("regularExpression").toBool(false);
        r.passFirstCaptureAsParameter = o.value("passFirstCaptureAsParameter").toBool(false);
        r.description = o.value("description").toString();
        r.group = o.value("group").toString();
        r.imeBackspace = o.value("imeBackspace").toBool(true);
        if (o.contains("shortcut") && !o.value("shortcut").isString()) {
            error = QStringLiteral("文本指令快捷键须为字符串。");
            return false;
        }
        r.shortcut = o.value("shortcut").toString();
        if (o.contains("inputScript") && !o.value("inputScript").isString()) {
            error = QStringLiteral("文本指令键入内容须为字符串。");
            return false;
        }
        r.inputScript = o.value("inputScript").toString();
        if (o.contains("operation")) {
            if (!deserializeQuickAction(o.value("operation"), {}, r.operation, error)) return false;
            if (!textCommandOperationTypes().contains(r.operation.type)) {
                error = QStringLiteral("文本指令快速操作类型无效。");
                return false;
            }
        }
        if (!r.shortcut.isEmpty() || !r.inputScript.isEmpty() || r.operation.type != QuickActionType::None) {
            error = validateTextCommand(r);
            if (!error.isEmpty()) return false;
        }
        next.textCommands.append(r);
    }
    for (const auto& v : obj.value("extendedHotkeys").toArray()) {
        const auto o = v.toObject();
        ExtendedHotkeyRule r;
        r.id = o.value("id").toString();
        if (!extKindFromKey(o.value("kind").toString(QStringLiteral("doubleTap")), r.kind)) {
            error = QStringLiteral("扩展热键类型无效。");
            return false;
        }
        r.key = o.value("key").toString();
        if (r.key.isEmpty()) { error = QStringLiteral("扩展热键缺少按键名称。"); return false; }
        r.secondaryKey = o.value("secondaryKey").toString();
        r.thresholdMs = std::clamp(o.value("thresholdMs").toInt(350), 80, 3000);
        r.actionId = o.value("actionId").toString();
        r.parameters = o.value("parameters").toString();
        r.processFilter = o.value("processFilter").toString();
        r.enabled = o.value("enabled").toBool(true);
        next.extendedHotkeys.append(r);
    }
    for (const auto& v : obj.value("autoTriggers").toArray()) {
        const auto o = v.toObject();
        AutoTriggerRule r;
        r.id = o.value("id").toString();
        r.name = o.value("name").toString();
        if (!autoKindFromKey(o.value("kind").toString(QStringLiteral("interval")), r.kind)) {
            error = QStringLiteral("自动触发类型无效。");
            return false;
        }
        r.intervalSeconds = std::clamp(o.value("intervalSeconds").toInt(60), 1, 86400);
        r.timeOfDay = o.value("timeOfDay").toString();
        r.matchTarget = o.value("matchTarget").toString();
        r.actionId = o.value("actionId").toString();
        r.parameters = o.value("parameters").toString();
        r.enabled = o.value("enabled").toBool(true);
        next.autoTriggers.append(r);
    }
    config = std::move(next);
    return true;
}

bool encodeTextCommandPackage(const QVector<TextCommandRule>& rules, QByteArray& output, QString& error)
{
    if (rules.isEmpty() || rules.size() > textCommandPackageMaxRules) {
        error = QStringLiteral("文本指令包须包含 1 至 %1 条规则。").arg(textCommandPackageMaxRules);
        return false;
    }
    for (const auto& rule : rules) {
        error = validateTextCommand(rule);
        if (!error.isEmpty()) return false;
    }
    AutomationTriggerConfig config;
    config.textCommands = rules;
    const auto data = QJsonDocument(QJsonObject{
        {"format", QLatin1StringView(textCommandPackageFormat)}, {"version", 1},
        {"textCommands", serializeAutomationConfig(config).value("textCommands")}
    }).toJson(QJsonDocument::Indented);
    if (data.size() > textCommandPackageMaxBytes) {
        error = QStringLiteral("文本指令包超过 2 MiB。");
        return false;
    }
    output = data;
    error.clear();
    return true;
}

bool saveTextCommandPackage(const QString& path, const QVector<TextCommandRule>& rules, QString& error)
{
    QByteArray data;
    if (!encodeTextCommandPackage(rules, data, error)) return false;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        error = file.errorString();
        return false;
    }
    error.clear();
    return true;
}

bool loadTextCommandPackage(const QString& path, QVector<TextCommandRule>& rules, QString& error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) { error = file.errorString(); return false; }
    const auto bytes = file.read(textCommandPackageMaxBytes + 1);
    if (file.error() != QFileDevice::NoError) { error = file.errorString(); return false; }
    return decodeTextCommandPackage(bytes, rules, error);
}

bool decodeTextCommandPackage(const QByteArray& bytes, QVector<TextCommandRule>& rules, QString& error)
{
    if (bytes.size() > textCommandPackageMaxBytes) {
        error = QStringLiteral("文本指令包超过 2 MiB。");
        return false;
    }
    const auto document = QJsonDocument::fromJson(bytes);
    const auto root = document.object();
    const auto entries = root.value("textCommands").toArray();
    if (root.value("format").toString() != QLatin1StringView(textCommandPackageFormat)
        || root.value("version") != QJsonValue(1) || entries.isEmpty() || entries.size() > textCommandPackageMaxRules) {
        error = QStringLiteral("文本指令包格式、版本或规则数量无效。");
        return false;
    }
    for (const auto& entry : entries) {
        if (!entry.isObject()) { error = QStringLiteral("文本指令必须是 JSON 对象。"); return false; }
        const auto fields = entry.toObject();
        for (const auto* key : {"id", "keyword", "actionId", "replacementText", "parameters", "processFilter",
                "triggerKey", "description", "group", "shortcut", "inputScript"}) {
            if (fields.contains(key) && !fields.value(key).isString()) {
                error = QStringLiteral("文本指令字段 %1 须为字符串。").arg(QString::fromLatin1(key));
                return false;
            }
        }
        for (const auto* key : {"enabled", "caseSensitive", "regularExpression", "passFirstCaptureAsParameter",
                "imeBackspace"}) {
            if (fields.contains(key) && !fields.value(key).isBool()) {
                error = QStringLiteral("文本指令字段 %1 须为布尔值。").arg(QString::fromLatin1(key));
                return false;
            }
        }
    }
    AutomationTriggerConfig incoming;
    if (!deserializeAutomationConfig(QJsonObject{{"textCommands", entries}}, incoming, error)) return false;
    for (const auto& rule : incoming.textCommands) {
        error = validateTextCommand(rule);
        if (!error.isEmpty()) return false;
    }
    rules = std::move(incoming.textCommands);
    error.clear();
    return true;
}

bool textCommandConflicts(const TextCommandRule& a, const TextCommandRule& b, const QString& defaultKey)
{
    const auto effectiveKey = [&defaultKey](const TextCommandRule& rule) {
        return rule.triggerKey.compare(QStringLiteral("Default"), Qt::CaseInsensitive) == 0
            ? defaultKey : rule.triggerKey;
    };
    if (effectiveKey(a).compare(effectiveKey(b), Qt::CaseInsensitive) != 0
        || a.regularExpression != b.regularExpression) return false;
    const auto cs = (a.regularExpression || (a.caseSensitive && b.caseSensitive))
        ? Qt::CaseSensitive : Qt::CaseInsensitive;
    if (a.keyword.compare(b.keyword, cs) != 0) return false;
    if (a.processFilter.trimmed().isEmpty() || b.processFilter.trimmed().isEmpty()) return true;
    QSet<QString> processes;
    for (const auto& entry : a.processFilter.split(QLatin1Char(';'))) {
        const auto process = normalizedProcess(entry);
        if (!process.isEmpty()) processes.insert(process);
    }
    for (const auto& entry : b.processFilter.split(QLatin1Char(';'))) {
        if (processes.contains(normalizedProcess(entry))) return true;
    }
    return false;
}

AutomationTriggerEngine::AutomationTriggerEngine(QObject* parent) : QObject(parent)
{
    QCoreApplication::instance()->installNativeEventFilter(this);
    schedulerTimer_.setInterval(1000);
    connect(&schedulerTimer_, &QTimer::timeout, this, [this] {
        const auto processes = runningProcessNames();
        QStringList names;
        names.reserve(processes.size());
        for (const auto& process : processes) names.append(process);
        evaluateProcessSnapshot(names);
        evaluateNetworkState(networkInterfaceConnected());
        evaluateScheduledTick(QDateTime::currentDateTime());
    });
    connect(&fileWatcher_, &QFileSystemWatcher::fileChanged, this, [this](const QString& path) {
        handleWatchedFileChanged(path);
    });
    connect(&fileWatcher_, &QFileSystemWatcher::directoryChanged, this, [this](const QString& path) {
        handleWatchedDirectoryChanged(path);
    });
}

AutomationTriggerEngine::~AutomationTriggerEngine()
{
    if (nativeEventWindow_)
        WTSUnRegisterSessionNotification(reinterpret_cast<HWND>(nativeEventWindow_));
    if (QCoreApplication::instance())
        QCoreApplication::instance()->removeNativeEventFilter(this);
}

void AutomationTriggerEngine::attachNativeEventWindow(quintptr windowId)
{
    const auto hwnd = reinterpret_cast<HWND>(windowId);
    if (!hwnd || hwnd == reinterpret_cast<HWND>(nativeEventWindow_))
        return;
    if (nativeEventWindow_)
        WTSUnRegisterSessionNotification(reinterpret_cast<HWND>(nativeEventWindow_));
    nativeEventWindow_ = windowId;
    WTSRegisterSessionNotification(hwnd, NOTIFY_FOR_THIS_SESSION);
}

void AutomationTriggerEngine::setConfig(const AutomationTriggerConfig& config)
{
    ++textCommandRevision_;
    config_ = config;
    config_.textCommandDefaultKey = normalizeTextCommandTriggerKey(config_.textCommandDefaultKey);
    if (config_.textCommandDefaultKey.isEmpty()) config_.textCommandDefaultKey = QStringLiteral("Tab");
    resetTextBuffer();
    resetKeySequence();
    runningProcesses_.clear();
    processSnapshotInitialized_ = false;
    networkConnected_ = false;
    networkSnapshotInitialized_ = false;
    textCommandExcludedProcesses_.clear();
    for (const auto& entry : config_.textCommandExcludedProcesses.split(QLatin1Char(';'))) {
        const auto process = normalizedProcess(entry);
        if (!process.isEmpty()) textCommandExcludedProcesses_.insert(process);
    }
    textPatterns_.clear();
    textPatterns_.reserve(config_.textCommands.size());
    textMatchOrder_.clear();
    textMatchOrder_.reserve(config_.textCommands.size());
    for (const auto& rule : std::as_const(config_.textCommands)) {
        textMatchOrder_.append(textPatterns_.size());
        textPatterns_.append(rule.regularExpression ? textPattern(rule) : QRegularExpression());
        if (rule.regularExpression && textPatterns_.last().isValid())
            textPatterns_.last().optimize();
    }
    // Keep original indices for the editor, search selection and capture patterns.
    // Build the priority order once, outside the keyboard event path.
    std::stable_partition(textMatchOrder_.begin(),textMatchOrder_.end(),[this](qsizetype i) {
        return !config_.textCommands.at(i).regularExpression;
    });
    rebuildFileWatchers();
}

void AutomationTriggerEngine::rebuildFileWatchers(bool detectMissedChanges)
{
    const auto previousFingerprints = watchedFileFingerprints_;
    if (!fileWatcher_.files().isEmpty())
        fileWatcher_.removePaths(fileWatcher_.files());
    if (!fileWatcher_.directories().isEmpty())
        fileWatcher_.removePaths(fileWatcher_.directories());
    watchedFileTargets_.clear();
    watchedDirectoryTargets_.clear();
    watchedParentDirectories_.clear();
    watchedFileFingerprints_.clear();

    for (const auto& rule : config_.autoTriggers) {
        if (!rule.enabled || rule.kind != AutoTriggerKind::FileModified)
            continue;
        const QString target = rule.matchTarget.trimmed();
        if (target.isEmpty())
            continue;
        const QString absoluteTarget = normalizedPath(target);
        const QFileInfo info(absoluteTarget);
        if (info.exists() && info.isDir()) {
            watchedDirectoryTargets_.insert(absoluteTarget);
            if (!fileWatcher_.directories().contains(absoluteTarget))
                fileWatcher_.addPath(absoluteTarget);
        } else {
            // Watch the file when it exists. A parent watcher also covers a
            // deleted file and lets a missing target become watchable later.
            watchedFileTargets_.insert(absoluteTarget);
            if (info.exists() && !fileWatcher_.files().contains(absoluteTarget))
                fileWatcher_.addPath(absoluteTarget);
        }

        const QString fingerprint = fileFingerprint(absoluteTarget);
        watchedFileFingerprints_.insert(absoluteTarget, fingerprint);
        if (detectMissedChanges && previousFingerprints.contains(absoluteTarget)
            && previousFingerprints.value(absoluteTarget) != fingerprint)
            evaluateFileModified(absoluteTarget);
        const QString parent = existingParentDirectory(absoluteTarget);
        if (QFileInfo(parent).isDir() && !watchedParentDirectories_.contains(parent)) {
            watchedParentDirectories_.insert(parent);
            if (!fileWatcher_.directories().contains(parent))
                fileWatcher_.addPath(parent);
        }
    }
}

QString AutomationTriggerEngine::normalizedPath(const QString& path)
{
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

QString AutomationTriggerEngine::existingParentDirectory(const QString& path)
{
    QString parent = normalizedPath(QFileInfo(path).absolutePath());
    while (!QFileInfo(parent).isDir()) {
        const QString next = normalizedPath(QFileInfo(parent).absolutePath());
        if (next == parent)
            return {};
        parent = next;
    }
    return parent;
}

QString AutomationTriggerEngine::fileFingerprint(const QString& path)
{
    const QFileInfo info(path);
    if (!info.exists())
        return QStringLiteral("missing");
    return QStringLiteral("%1:%2:%3:%4")
        .arg(info.isDir() ? QStringLiteral("directory") : QStringLiteral("file"))
        .arg(info.size())
        .arg(info.lastModified().toMSecsSinceEpoch())
        .arg(info.fileName());
}

void AutomationTriggerEngine::handleWatchedFileChanged(const QString& path, bool forceTrigger)
{
    const QString absolutePath = normalizedPath(path);
    if (!watchedFileTargets_.contains(absolutePath)
        && !watchedDirectoryTargets_.contains(absolutePath))
        return;

    const QString fingerprint = fileFingerprint(absolutePath);
    const QString previous = watchedFileFingerprints_.value(absolutePath);
    watchedFileFingerprints_.insert(absolutePath, fingerprint);
    if (forceTrigger || fingerprint != previous)
        evaluateFileModified(absolutePath);

    const QFileInfo info(absolutePath);
    if (info.isDir() && !fileWatcher_.directories().contains(absolutePath))
        fileWatcher_.addPath(absolutePath);
    else if (info.isFile() && !fileWatcher_.files().contains(absolutePath))
        fileWatcher_.addPath(absolutePath);
}

void AutomationTriggerEngine::handleWatchedDirectoryChanged(const QString& path)
{
    const QString changedDirectory = normalizedPath(path);

    // A directory rule receives the directory path itself as the event target.
    if (watchedDirectoryTargets_.contains(changedDirectory))
        handleWatchedFileChanged(changedDirectory, true);
    else if (watchedFileTargets_.contains(changedDirectory) && QFileInfo(changedDirectory).isDir())
        handleWatchedFileChanged(changedDirectory, true);

    // Parent directory notifications cover file creation, deletion and
    // replacement. Compare the file fingerprint so unrelated sibling changes
    // do not trigger a file-specific rule.
    QSet<QString> targets = watchedFileTargets_;
    targets.unite(watchedDirectoryTargets_);
    for (const QString& target : std::as_const(targets)) {
        if (existingParentDirectory(target) != changedDirectory)
            continue;
        handleWatchedFileChanged(target);
    }

    // New or removed parent folders change which existing path must be watched.
    // Rebuilding also switches a newly created directory target to a direct
    // directory watch and restores watches dropped by rename/delete operations.
    rebuildFileWatchers(true);
}

bool AutomationTriggerEngine::processMatches(const QString& filter, const QString& activeProcess)
{
    const auto trimmed = filter.trimmed();
    if (trimmed.isEmpty())
        return true;
    for (const auto& part : trimmed.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        if (part.trimmed().compare(activeProcess.trimmed(), Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

void AutomationTriggerEngine::resetKeySequence()
{
    lastTapKey_.clear();
    lastTapTimeMs_ = -1;
}

void AutomationTriggerEngine::resetTextBuffer()
{
    textBuffer_.clear();
    textBufferProcess_.clear();
}

bool AutomationTriggerEngine::feedTypedChar(QChar ch, const QString& activeProcess,
                                           TextCommandMatch& outMatch, bool dispatchAction)
{
    QString key;
    if (ch == QLatin1Char('\t')) key = QStringLiteral("Tab");
    if (ch == QLatin1Char('\r') || ch == QLatin1Char('\n')) key = QStringLiteral("Enter");
    if (ch == QLatin1Char(' ')) key = QStringLiteral("Space");
    return feedTextCommandKey(ch, key, activeProcess, outMatch, dispatchAction);
}

namespace {
bool hasTextOperation(const TextCommandRule& rule)
{
    return rule.enabled && !rule.keyword.isEmpty() &&
        (!rule.actionId.isEmpty() || !rule.replacementText.isEmpty() || !rule.shortcut.isEmpty() ||
         !rule.inputScript.isEmpty() || rule.operation.type!=QuickActionType::None);
}

bool acceptsTextProcess(const TextCommandRule& rule,const QString& process)
{
    if (rule.processFilter.trimmed().isEmpty()) return true;
    if (process.isEmpty()) return false;
    const auto allowed=rule.processFilter.split(';',Qt::SkipEmptyParts);
    return std::any_of(allowed.cbegin(),allowed.cend(),
                       [&](const QString& value){return normalizedProcess(value)==process;});
}

TextCommandMatch makeTextMatch(const TextCommandRule& rule,const QString& matched,const QStringList& captures)
{
    QString parameters=rule.parameters;
    if (parameters=="*NULL*") parameters.clear();
    else if (rule.regularExpression && rule.passFirstCaptureAsParameter && captures.size()>1)
        parameters=captures.at(1);
    else if (parameters.isEmpty()) parameters=matched;
    else if (rule.regularExpression) parameters=expandCaptures(parameters,captures,true);
    return {rule,0,matched,rule.regularExpression ? expandCaptures(rule.replacementText,captures,false)
                                                 : rule.replacementText,parameters,false};
}
}

bool AutomationTriggerEngine::textCommandAvailable(qsizetype index,const QString& activeProcess) const
{
    if (!config_.textCommandsEnabled || index<0 || index>=config_.textCommands.size()) return false;
    const auto& rule=config_.textCommands.at(index);
    const auto process=normalizedProcess(activeProcess);
    if (!textCommandExcludedProcesses_.isEmpty() &&
        (process.isEmpty() || textCommandExcludedProcesses_.contains(process))) return false;
    return hasTextOperation(rule) && acceptsTextProcess(rule,process) &&
           (!rule.regularExpression || textPatterns_.at(index).isValid());
}

bool AutomationTriggerEngine::matchSelectedCommand(qsizetype index,const QString& activeProcess,
                                                    const QString& term,TextCommandMatch& match) const
{
    if (!textCommandAvailable(index,activeProcess)) return false;
    const auto& rule=config_.textCommands.at(index);
    // The abbreviation was entered in the search box, never in the target editor.
    if (!rule.regularExpression) {
        const auto cs=rule.caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
        match=makeTextMatch(rule,term.compare(rule.keyword,cs)==0 ? term : rule.keyword,{});
        return true;
    }
    if (term.isEmpty() || term.size()>256) return false;
    const auto found=textPatterns_.at(index).match(term,0,QRegularExpression::NormalMatch,
                                                   QRegularExpression::AnchorAtOffsetMatchOption);
    if (!found.hasMatch() || found.capturedLength()!=term.size()) return false;
    match=makeTextMatch(rule,term,found.capturedTexts());
    return true;
}

bool AutomationTriggerEngine::feedTextCommandKey(QChar ch, const QString& trigger, const QString& activeProcess,
                                                TextCommandMatch& outMatch, bool dispatchAction)
{
    const QString process = normalizedProcess(activeProcess);
    if (!config_.textCommandsEnabled || (!textCommandExcludedProcesses_.isEmpty()
        && (process.isEmpty() || textCommandExcludedProcesses_.contains(process)))) {
        resetTextBuffer();
        return false;
    }
    if (textBufferProcess_ != process || (ch.isNull() && trigger.isEmpty())) {
        resetTextBuffer();
        textBufferProcess_ = process;
    }
    if (ch == QLatin1Char('\b')) {
        if (!textBuffer_.isEmpty()) textBuffer_.chop(1);
        return false;
    }

    const auto matchesRule = [&](bool delimited) {
        for (const auto i : std::as_const(textMatchOrder_)) {
            const auto& rule = config_.textCommands.at(i);
            if (!hasTextOperation(rule)) continue;
            const QString key = rule.triggerKey.compare(QStringLiteral("Default"), Qt::CaseInsensitive) == 0
                ? config_.textCommandDefaultKey : rule.triggerKey;
            if (delimited ? key.compare(trigger, Qt::CaseInsensitive) != 0 : !key.isEmpty()) continue;
            if (!acceptsTextProcess(rule,process)) continue;

            QString matched;
            QStringList captures;
            if (rule.regularExpression) {
                const auto& pattern = textPatterns_.at(i);
                if (!pattern.isValid()) continue;
                const auto result = pattern.match(textBuffer_);
                if (!result.hasMatch() || result.capturedLength() == 0) continue;
                captures = result.capturedTexts();
                matched = captures.constFirst();
            } else {
                if (!textBuffer_.endsWith(rule.keyword, rule.caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive))
                    continue;
                matched = textBuffer_.right(rule.keyword.size());
            }

            outMatch=makeTextMatch(rule,matched,captures);
            outMatch.eraseLength=static_cast<int>(matched.size());
            outMatch.consumesTriggerKey=delimited;
            textBuffer_.clear();
            if (dispatchAction) dispatchTextCommand(outMatch);
            return true;
        }
        return false;
    };

    if (!trigger.isEmpty() && matchesRule(true)) return true;
    if (!ch.isPrint()) {
        textBuffer_.clear();
        return false;
    }
    textBuffer_.append(ch);
    if (textBuffer_.size() > 256) textBuffer_.remove(0, textBuffer_.size() - 256);
    return matchesRule(false);
}

void AutomationTriggerEngine::dispatchTextCommand(const TextCommandMatch& match)
{
    if (!match.rule.actionId.isEmpty())
        emit actionTriggered(match.rule.actionId, match.parameters,
                             QStringLiteral("textCommand:") + match.rule.keyword);
}

bool AutomationTriggerEngine::feedKeyTap(const QString& keyName, qint64 timestampMs,
                                         const QString& activeProcess, ExtendedHotkeyRule& outRule)
{
    const QString key = keyName.trimmed();
    if (key.isEmpty())
        return false;

    for (const auto& rule : config_.extendedHotkeys) {
        if (!rule.enabled || !processMatches(rule.processFilter, activeProcess))
            continue;
        if (rule.kind == ExtendedHotkeyKind::DoubleTap
            && rule.key.compare(key, Qt::CaseInsensitive) == 0
            && lastTapKey_.compare(key, Qt::CaseInsensitive) == 0
            && lastTapTimeMs_ >= 0
            && (timestampMs - lastTapTimeMs_) >= 0
            && (timestampMs - lastTapTimeMs_) <= rule.thresholdMs) {
            outRule = rule;
            resetKeySequence();
            if (!rule.actionId.isEmpty())
                emit actionTriggered(rule.actionId, rule.parameters, QStringLiteral("doubleTap:") + rule.key);
            return true;
        }
        if (rule.kind == ExtendedHotkeyKind::KeySequence
            && rule.secondaryKey.compare(key, Qt::CaseInsensitive) == 0
            && lastTapKey_.compare(rule.key, Qt::CaseInsensitive) == 0
            && lastTapTimeMs_ >= 0
            && (timestampMs - lastTapTimeMs_) >= 0
            && (timestampMs - lastTapTimeMs_) <= rule.thresholdMs) {
            outRule = rule;
            resetKeySequence();
            if (!rule.actionId.isEmpty())
                emit actionTriggered(rule.actionId, rule.parameters, QStringLiteral("keySequence:") + rule.key + "+" + rule.secondaryKey);
            return true;
        }
    }

    lastTapKey_ = key;
    lastTapTimeMs_ = timestampMs;
    return false;
}

bool AutomationTriggerEngine::feedKeyHold(const QString& keyName, int heldMs,
                                          const QString& activeProcess, ExtendedHotkeyRule& outRule)
{
    const QString key = keyName.trimmed();
    for (const auto& rule : config_.extendedHotkeys) {
        if (!rule.enabled || rule.kind != ExtendedHotkeyKind::HoldKey)
            continue;
        if (!processMatches(rule.processFilter, activeProcess))
            continue;
        if (rule.key.compare(key, Qt::CaseInsensitive) == 0 && heldMs >= rule.thresholdMs) {
            outRule = rule;
            if (!rule.actionId.isEmpty())
                emit actionTriggered(rule.actionId, rule.parameters, QStringLiteral("holdKey:") + rule.key);
            return true;
        }
    }
    return false;
}

QVector<AutoTriggerRule> AutomationTriggerEngine::fireStartupTriggers()
{
    QVector<AutoTriggerRule> fired;
    for (const auto& rule : config_.autoTriggers) {
        if (rule.enabled && rule.kind == AutoTriggerKind::Startup && !rule.actionId.isEmpty()) {
            fired.append(rule);
            emit actionTriggered(rule.actionId, rule.parameters, QStringLiteral("startup:") + rule.name);
        }
    }
    return fired;
}

QVector<AutoTriggerRule> AutomationTriggerEngine::evaluateWindowActivated(const QString& processName, const QString& windowTitle)
{
    QVector<AutoTriggerRule> fired;
    for (const auto& rule : config_.autoTriggers) {
        if (!rule.enabled || rule.kind != AutoTriggerKind::WindowActivated || rule.actionId.isEmpty())
            continue;
        const auto target = rule.matchTarget.trimmed();
        if (target.isEmpty()
            || processName.contains(target, Qt::CaseInsensitive)
            || windowTitle.contains(target, Qt::CaseInsensitive)) {
            fired.append(rule);
            emit actionTriggered(rule.actionId, rule.parameters, QStringLiteral("window:") + target);
        }
    }
    return fired;
}

QVector<AutoTriggerRule> AutomationTriggerEngine::evaluateClipboardChanged(const QString& textContent)
{
    QVector<AutoTriggerRule> fired;
    for (const auto& rule : config_.autoTriggers) {
        if (!rule.enabled || rule.kind != AutoTriggerKind::ClipboardChanged || rule.actionId.isEmpty())
            continue;
        const auto target = rule.matchTarget.trimmed();
        if (target.isEmpty() || textContent.contains(target, Qt::CaseInsensitive)) {
            fired.append(rule);
            emit actionTriggered(rule.actionId, rule.parameters, QStringLiteral("clipboard:") + target);
        }
    }
    return fired;
}

QVector<AutoTriggerRule> AutomationTriggerEngine::evaluateFileModified(const QString& filePath)
{
    QVector<AutoTriggerRule> fired;
    const QString normPath = QFileInfo(filePath).absoluteFilePath();
    for (const auto& rule : config_.autoTriggers) {
        if (!rule.enabled || rule.kind != AutoTriggerKind::FileModified || rule.actionId.isEmpty())
            continue;
        const auto target = rule.matchTarget.trimmed();
        if (target.isEmpty()
            || normPath.contains(target, Qt::CaseInsensitive)
            || QFileInfo(target).absoluteFilePath().compare(normPath, Qt::CaseInsensitive) == 0) {
            fired.append(rule);
            emit actionTriggered(rule.actionId, rule.parameters, QStringLiteral("file:") + target);
        }
    }
    return fired;
}

QVector<AutoTriggerRule> AutomationTriggerEngine::evaluateProcessSnapshot(const QStringList& processNames)
{
    QSet<QString> current;
    for (const auto& process : processNames) {
        const auto normalized = normalizedProcess(process);
        if (!normalized.isEmpty()) current.insert(normalized);
    }
    if (!processSnapshotInitialized_) {
        runningProcesses_ = current;
        processSnapshotInitialized_ = true;
        return {};
    }

    const auto started = current - runningProcesses_;
    const auto exited = runningProcesses_ - current;
    runningProcesses_ = current;
    QVector<AutoTriggerRule> fired;
    for (const auto& rule : config_.autoTriggers) {
        if (!rule.enabled || rule.actionId.isEmpty()) continue;
        const bool startRule = rule.kind == AutoTriggerKind::ProcessStarted;
        const bool exitRule = rule.kind == AutoTriggerKind::ProcessExited;
        if (!startRule && !exitRule) continue;
        const auto& changed = startRule ? started : exited;
        for (const auto& process : changed) {
            if (!processTargetMatches(rule.matchTarget, process)) continue;
            fired.append(rule);
            const auto reason = (startRule ? QStringLiteral("processStarted:") : QStringLiteral("processExited:")) + process;
            emit actionTriggered(rule.actionId, rule.parameters, reason);
        }
    }
    return fired;
}

QVector<AutoTriggerRule> AutomationTriggerEngine::evaluateNetworkState(bool connected)
{
    if (!networkSnapshotInitialized_) {
        networkConnected_ = connected;
        networkSnapshotInitialized_ = true;
        return {};
    }
    if (networkConnected_ == connected) return {};

    networkConnected_ = connected;
    const auto kind = connected ? AutoTriggerKind::NetworkConnected : AutoTriggerKind::NetworkDisconnected;
    const auto reason = connected ? QStringLiteral("networkConnected") : QStringLiteral("networkDisconnected");
    QVector<AutoTriggerRule> fired;
    for (const auto& rule : config_.autoTriggers) {
        if (!rule.enabled || rule.actionId.isEmpty() || rule.kind != kind) continue;
        const auto target = rule.matchTarget.trimmed().toCaseFolded();
        if (!target.isEmpty()) {
            const bool targetMatches = connected
                ? target == QStringLiteral("online") || target == QStringLiteral("connected") || target == QStringLiteral("up")
                : target == QStringLiteral("offline") || target == QStringLiteral("disconnected") || target == QStringLiteral("down");
            if (!targetMatches) continue;
        }
        fired.append(rule);
        emit actionTriggered(rule.actionId, rule.parameters, reason);
    }
    return fired;
}

QVector<AutoTriggerRule> AutomationTriggerEngine::evaluateSystemEvent(const QString& eventName,
                                                                       const QString& detail)
{
    AutoTriggerKind specificKind;
    if (!autoKindFromKey(eventName, specificKind))
        return {};

    QVector<AutoTriggerRule> fired;
    const auto normalizedDetail = detail.trimmed();
    for (const auto& rule : config_.autoTriggers) {
        if (!rule.enabled || rule.actionId.isEmpty())
            continue;
        const bool isSessionEvent = eventName.startsWith(QStringLiteral("session"));
        const bool kindMatches = rule.kind == specificKind
            || (isSessionEvent && rule.kind == AutoTriggerKind::SessionSwitch);
        if (!kindMatches)
            continue;
        const auto target = rule.matchTarget.trimmed();
        const auto searchableDetail = eventName + QLatin1Char(' ') + normalizedDetail;
        if (!target.isEmpty() && !searchableDetail.contains(target, Qt::CaseInsensitive))
            continue;
        fired.append(rule);
        const auto reason = eventName + (normalizedDetail.isEmpty()
            ? QString() : QStringLiteral(":") + normalizedDetail);
        emit actionTriggered(rule.actionId, rule.parameters, reason);
    }
    return fired;
}

bool AutomationTriggerEngine::nativeEventFilter(const QByteArray&, void* message, qintptr*)
{
    const auto* msg = static_cast<MSG*>(message);
    if (!msg)
        return false;

    switch (msg->message) {
    case WM_WTSSESSION_CHANGE: {
        QString eventName;
        switch (msg->wParam) {
        case WTS_CONSOLE_CONNECT: eventName = QStringLiteral("sessionConsoleConnect"); break;
        case WTS_CONSOLE_DISCONNECT: eventName = QStringLiteral("sessionConsoleDisconnect"); break;
        case WTS_REMOTE_CONNECT: eventName = QStringLiteral("sessionRemoteConnect"); break;
        case WTS_REMOTE_DISCONNECT: eventName = QStringLiteral("sessionRemoteDisconnect"); break;
        case WTS_SESSION_LOGON: eventName = QStringLiteral("sessionLogon"); break;
        case WTS_SESSION_LOGOFF: eventName = QStringLiteral("sessionLogoff"); break;
        case WTS_SESSION_LOCK: eventName = QStringLiteral("sessionLock"); break;
        case WTS_SESSION_UNLOCK: eventName = QStringLiteral("sessionUnlock"); break;
        default: break;
        }
        if (!eventName.isEmpty())
            evaluateSystemEvent(eventName, QString::number(static_cast<qulonglong>(msg->lParam)));
        break;
    }
    case WM_POWERBROADCAST:
        if (msg->wParam == PBT_APMRESUMEAUTOMATIC || msg->wParam == PBT_APMRESUMECRITICAL
            || msg->wParam == PBT_APMRESUMESUSPEND)
            evaluateSystemEvent(QStringLiteral("powerResume"));
        else if (msg->wParam == PBT_APMSUSPEND)
            evaluateSystemEvent(QStringLiteral("powerSuspend"));
        break;
    case WM_DISPLAYCHANGE:
        evaluateSystemEvent(QStringLiteral("displaySettingsChanged"));
        break;
    case WM_SETTINGCHANGE: {
        QString detail;
        if (msg->lParam)
            detail = QString::fromWCharArray(reinterpret_cast<LPCWSTR>(msg->lParam));
        evaluateSystemEvent(QStringLiteral("userPreferenceChanged"), detail);
        break;
    }
    case WM_QUERYENDSESSION:
        evaluateSystemEvent(QStringLiteral("sessionEnding"));
        break;
    default:
        break;
    }
    return false;
}

QVector<AutoTriggerRule> AutomationTriggerEngine::evaluateScheduledTick(const QDateTime& now)
{
    QVector<AutoTriggerRule> fired;
    const qint64 nowMs = now.toMSecsSinceEpoch();
    const QString todayKey = now.toString(QStringLiteral("yyyy-MM-dd"));
    const QString hm = now.toString(QStringLiteral("HH:mm"));

    for (const auto& rule : config_.autoTriggers) {
        if (!rule.enabled || rule.actionId.isEmpty())
            continue;
        if (rule.kind == AutoTriggerKind::Interval) {
            const qint64 intervalMs = static_cast<qint64>(std::max(1, rule.intervalSeconds)) * 1000LL;
            const qint64 prev = lastIntervalFireMs_.value(rule.id, -1);
            if (prev < 0 || (nowMs - prev) >= intervalMs) {
                lastIntervalFireMs_.insert(rule.id, nowMs);
                fired.append(rule);
                emit actionTriggered(rule.actionId, rule.parameters, QStringLiteral("interval:") + rule.name);
            }
        } else if (rule.kind == AutoTriggerKind::DailyTime) {
            if (rule.timeOfDay.trimmed() == hm && lastDailyFireDate_.value(rule.id) != todayKey) {
                lastDailyFireDate_.insert(rule.id, todayKey);
                fired.append(rule);
                emit actionTriggered(rule.actionId, rule.parameters, QStringLiteral("daily:") + rule.timeOfDay);
            }
        }
    }
    return fired;
}

void AutomationTriggerEngine::startScheduler()
{
    rebuildFileWatchers();
    if (!processSnapshotInitialized_) {
        const auto processes = runningProcessNames();
        QStringList names;
        names.reserve(processes.size());
        for (const auto& process : processes) names.append(process);
        evaluateProcessSnapshot(names);
    }
    if (!networkSnapshotInitialized_)
        evaluateNetworkState(networkInterfaceConnected());
    if (!schedulerTimer_.isActive())
        schedulerTimer_.start();
}

void AutomationTriggerEngine::stopScheduler()
{
    schedulerTimer_.stop();
    if (!fileWatcher_.files().isEmpty())
        fileWatcher_.removePaths(fileWatcher_.files());
    if (!fileWatcher_.directories().isEmpty())
        fileWatcher_.removePaths(fileWatcher_.directories());
    runningProcesses_.clear();
    processSnapshotInitialized_ = false;
    networkConnected_ = false;
    networkSnapshotInitialized_ = false;
}

} // namespace ap
