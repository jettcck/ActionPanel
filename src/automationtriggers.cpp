#include "automationtriggers.h"

#include <QDir>
#include <QFileInfo>
#include <algorithm>
#include <utility>

namespace ap {
namespace {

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
    return false;
}

} // namespace

QJsonObject serializeAutomationConfig(const AutomationTriggerConfig& config)
{
    QJsonArray tcArr, ehArr, atArr;
    for (const auto& r : config.textCommands) {
        tcArr.append(QJsonObject{
            {"id", r.id}, {"keyword", r.keyword}, {"actionId", r.actionId},
            {"replacementText", r.replacementText}, {"parameters", r.parameters},
            {"processFilter", r.processFilter}, {"enabled", r.enabled}, {"caseSensitive", r.caseSensitive}});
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
    return QJsonObject{{"textCommands", tcArr}, {"extendedHotkeys", ehArr}, {"autoTriggers", atArr}};
}

bool deserializeAutomationConfig(const QJsonObject& obj, AutomationTriggerConfig& config, QString& error)
{
    AutomationTriggerConfig next;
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
        r.enabled = o.value("enabled").toBool(true);
        r.caseSensitive = o.value("caseSensitive").toBool(false);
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

AutomationTriggerEngine::AutomationTriggerEngine(QObject* parent) : QObject(parent)
{
    schedulerTimer_.setInterval(1000);
    connect(&schedulerTimer_, &QTimer::timeout, this, [this] {
        evaluateScheduledTick(QDateTime::currentDateTime());
    });
    connect(&fileWatcher_, &QFileSystemWatcher::fileChanged, this, [this](const QString& path) {
        handleWatchedFileChanged(path);
    });
    connect(&fileWatcher_, &QFileSystemWatcher::directoryChanged, this, [this](const QString& path) {
        handleWatchedDirectoryChanged(path);
    });
}

void AutomationTriggerEngine::setConfig(const AutomationTriggerConfig& config)
{
    config_ = config;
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

void AutomationTriggerEngine::resetTextBuffer()
{
    textBuffer_.clear();
}

bool AutomationTriggerEngine::feedTypedChar(QChar ch, const QString& activeProcess, TextCommandMatch& outMatch)
{
    if (ch == QLatin1Char('\b')) {
        if (!textBuffer_.isEmpty())
            textBuffer_.chop(1);
        return false;
    }
    if (ch == QLatin1Char('\r') || ch == QLatin1Char('\n') || ch == QLatin1Char('\t')) {
        textBuffer_.clear();
        return false;
    }
    textBuffer_.append(ch);
    if (textBuffer_.size() > 64)
        textBuffer_.remove(0, textBuffer_.size() - 64);

    for (const auto& rule : config_.textCommands) {
        if (!rule.enabled || rule.keyword.isEmpty() || !processMatches(rule.processFilter, activeProcess))
            continue;
        const auto cs = rule.caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
        if (textBuffer_.endsWith(rule.keyword, cs)) {
            outMatch = {rule, static_cast<int>(rule.keyword.size())};
            textBuffer_.clear();
            if (!rule.actionId.isEmpty())
                emit actionTriggered(rule.actionId, rule.parameters, QStringLiteral("textCommand:") + rule.keyword);
            return true;
        }
    }
    return false;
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
            lastTapKey_.clear();
            lastTapTimeMs_ = -1;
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
            lastTapKey_.clear();
            lastTapTimeMs_ = -1;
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
}

} // namespace ap
