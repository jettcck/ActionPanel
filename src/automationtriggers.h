#pragma once

#include "quickaction.h"
#include <QDateTime>
#include <QAbstractNativeEventFilter>
#include <QFileSystemWatcher>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QVector>

namespace ap {

// 1. Text Command (文本指令): e.g., typing ";addr" expands or triggers an action.
struct TextCommandRule {
    QString id;
    QString keyword;           // trigger abbreviation, e.g. ";mail"
    QString actionId;          // optional action to invoke
    QString replacementText;   // optional direct text expansion
    QString parameters;
    QString processFilter;     // semicolon-separated process names (empty = global)
    QString triggerKey;        // empty = immediate, Default = global setting, otherwise one key
    bool enabled = true;
    bool caseSensitive = false;
    bool regularExpression = false;
    bool passFirstCaptureAsParameter = false;
    QString description;
    QString group;
    bool imeBackspace = true;   // false = Esc while the target IME is open
    QString shortcut;          // optional shortcut instead of text or an action
    QString inputScript;       // optional simulated keystroke-B input
    QuickAction operation;    // Additional quick actions, legacy fields retain their original behavior.
    bool operator==(const TextCommandRule&) const = default;
};

// 2. Extended Hotkey / Double-tap / Chord Rule (扩展热键与双击键)
enum class ExtendedHotkeyKind { DoubleTap, HoldKey, KeySequence };

struct ExtendedHotkeyRule {
    QString id;
    ExtendedHotkeyKind kind = ExtendedHotkeyKind::DoubleTap;
    QString key;               // primary key name, e.g. "Ctrl", "Shift", "Alt", "CapsLock", "Space"
    QString secondaryKey;      // optional second key for KeySequence
    int thresholdMs = 350;     // double-tap window or hold threshold
    QString actionId;
    QString parameters;
    QString processFilter;
    bool enabled = true;
    bool operator==(const ExtendedHotkeyRule&) const = default;
};

// 3. Automation Event / Schedule Trigger (自动运行/定时/事件触发)
enum class AutoTriggerKind {
    Startup,
    Interval,
    DailyTime,
    WindowActivated,
    ClipboardChanged,
    FileModified,
    ProcessStarted,
    ProcessExited,
    NetworkConnected,
    NetworkDisconnected,
    SessionSwitch,
    SessionLock,
    SessionUnlock,
    SessionLogon,
    SessionLogoff,
    SessionRemoteConnect,
    SessionRemoteDisconnect,
    SessionConsoleConnect,
    SessionConsoleDisconnect,
    PowerResume,
    PowerSuspend,
    SessionEnding,
    DisplaySettingsChanged,
    UserPreferenceChanged
};

struct AutoTriggerRule {
    QString id;
    QString name;
    AutoTriggerKind kind = AutoTriggerKind::Interval;
    int intervalSeconds = 60;  // for Interval
    QString timeOfDay;         // "HH:mm" for DailyTime
    QString matchTarget;       // process/window title substring or file path
    QString actionId;
    QString parameters;
    bool enabled = true;
    bool operator==(const AutoTriggerRule&) const = default;
};

struct AutomationTriggerConfig {
    QVector<TextCommandRule> textCommands;
    QVector<ExtendedHotkeyRule> extendedHotkeys;
    QVector<AutoTriggerRule> autoTriggers;
    bool textCommandsEnabled = true;
    QString textCommandDefaultKey = QStringLiteral("Tab");
    QString textCommandExcludedProcesses;
    bool operator==(const AutomationTriggerConfig&) const = default;
};

QJsonObject serializeAutomationConfig(const AutomationTriggerConfig& config);
bool deserializeAutomationConfig(const QJsonObject& obj, AutomationTriggerConfig& config, QString& error);
const QVector<QuickActionType>& textCommandOperationTypes();
QString validateTextCommand(const TextCommandRule& rule);
QString normalizeTextCommandTriggerKey(const QString& key);
QString textCommandVirtualKeyName(unsigned int virtualKey);
inline constexpr qint64 textCommandPackageMaxBytes = 2 * 1024 * 1024;
bool encodeTextCommandPackage(const QVector<TextCommandRule>& rules, QByteArray& output, QString& error);
bool decodeTextCommandPackage(const QByteArray& bytes, QVector<TextCommandRule>& rules, QString& error);
bool saveTextCommandPackage(const QString& path, const QVector<TextCommandRule>& rules, QString& error);
bool loadTextCommandPackage(const QString& path, QVector<TextCommandRule>& rules, QString& error);
bool textCommandConflicts(const TextCommandRule& a, const TextCommandRule& b, const QString& defaultKey);

struct TextCommandMatch {
    TextCommandRule rule;
    int eraseLength = 0;
    QString matchedText;
    QString replacementText;
    QString parameters;
    bool consumesTriggerKey = false;
};

class AutomationTriggerEngine : public QObject, public QAbstractNativeEventFilter {
    Q_OBJECT
public:
    explicit AutomationTriggerEngine(QObject* parent = nullptr);
    ~AutomationTriggerEngine() override;

    void setConfig(const AutomationTriggerConfig& config);
    const AutomationTriggerConfig& config() const { return config_; }

    // Feed typed characters to match text commands; returns match if triggered.
    bool feedTypedChar(QChar ch, const QString& activeProcess, TextCommandMatch& outMatch,
                       bool dispatchAction = true);
    bool feedTextCommandKey(QChar ch, const QString& key, const QString& activeProcess,
                            TextCommandMatch& outMatch, bool dispatchAction = true);
    void dispatchTextCommand(const TextCommandMatch& match);
    quint64 textCommandRevision() const { return textCommandRevision_; }
    bool textCommandAvailable(qsizetype index,const QString& activeProcess) const;
    bool matchSelectedCommand(qsizetype index,const QString& activeProcess,const QString& term,
                              TextCommandMatch& match) const;
    void resetTextBuffer();
    void resetKeySequence();

    // Feed key tap/hold events with millisecond timestamp for deterministic testing & runtime hooks.
    bool feedKeyTap(const QString& keyName, qint64 timestampMs, const QString& activeProcess, ExtendedHotkeyRule& outRule);
    bool feedKeyHold(const QString& keyName, int heldMs, const QString& activeProcess, ExtendedHotkeyRule& outRule);

    // Event notifications for AutoTriggerRule
    QVector<AutoTriggerRule> fireStartupTriggers();
    QVector<AutoTriggerRule> evaluateWindowActivated(const QString& processName, const QString& windowTitle);
    QVector<AutoTriggerRule> evaluateClipboardChanged(const QString& textContent);
    QVector<AutoTriggerRule> evaluateFileModified(const QString& filePath);
    QVector<AutoTriggerRule> evaluateProcessSnapshot(const QStringList& processNames);
    QVector<AutoTriggerRule> evaluateNetworkState(bool connected);
    QVector<AutoTriggerRule> evaluateSystemEvent(const QString& eventName, const QString& detail = {});
    QVector<AutoTriggerRule> evaluateScheduledTick(const QDateTime& now);

    // Register a native Qt window for Windows session/power/system messages.
    void attachNativeEventWindow(quintptr windowId);

    // Start/stop internal 1-second timer for Interval/DailyTime triggers and live file watcher
    void startScheduler();
    void stopScheduler();
    void rebuildFileWatchers(bool detectMissedChanges = false);
    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override;

signals:
    void actionTriggered(const QString& actionId, const QString& parameters, const QString& reason);

private:
    static bool processMatches(const QString& filter, const QString& activeProcess);
    static QString normalizedPath(const QString& path);
    static QString existingParentDirectory(const QString& path);
    static QString fileFingerprint(const QString& path);
    void handleWatchedFileChanged(const QString& path, bool forceTrigger = false);
    void handleWatchedDirectoryChanged(const QString& path);

    AutomationTriggerConfig config_;
    QString textBuffer_;
    QVector<QRegularExpression> textPatterns_;
    QVector<qsizetype> textMatchOrder_;
    quint64 textCommandRevision_=0;
    QSet<QString> textCommandExcludedProcesses_;
    QString textBufferProcess_;
    QString lastTapKey_;
    qint64 lastTapTimeMs_ = -1;
    QMap<QString, qint64> lastIntervalFireMs_;
    QMap<QString, QString> lastDailyFireDate_;
    QTimer schedulerTimer_;
    QFileSystemWatcher fileWatcher_;
    QSet<QString> watchedFileTargets_;
    QSet<QString> watchedDirectoryTargets_;
    QSet<QString> watchedParentDirectories_;
    QHash<QString, QString> watchedFileFingerprints_;
    QSet<QString> runningProcesses_;
    bool processSnapshotInitialized_ = false;
    bool networkConnected_ = false;
    bool networkSnapshotInitialized_ = false;
    quintptr nativeEventWindow_ = 0;
};

} // namespace ap
