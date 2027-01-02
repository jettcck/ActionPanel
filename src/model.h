#pragma once

#include <QJsonObject>
#include <QJsonArray>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QMap>
#include <QPointF>
#include "hotkey.h"
#include "searchextensions.h"
#include "quickaction.h"
#include <optional>

namespace ap {

enum class StepType { OpenProgram, OpenFolder, OpenUrl, CopyText, PasteText, Wait, OpenFile, SendKeys, RunScript, LoadPage,
    Assign, If, Repeat, Each, Break, Continue, Return, Group, Comment, CallSubprogram, GetClipboard, GetClipboardText, GetClipboardImage, GetClipboardFiles, GetSelectedFiles,
    SplitText, JoinList, ReplaceText, ProcessText, ListOperation, DictionaryOperation, ReadTextFile, WriteTextFile, GetDateTime, StateStorage,
    ScreenCapture, RecordInput, PlayInput, CheckPathExists, CheckProcessExists, GetActiveProcessInfo, GetExplorerPath, GetWindowTitle,
    WriteClipboard, FileToClipboard, ReadFile, GetImageInfo, WriteImageFile, ImageBase64, ImageProcess,
    TempPath, PathInfo, BuildPath, SystemPath, GenerateGuid, RandomValue, NumberCompare, NumberConvert, ColorOperation,
    FileOperation, WindowOperation, SystemInfo, ClipboardWait,
    HttpRequest, FileTransfer, WebSocketClient, SendEmail,
    QrCode, OcrRecognize, ScreenFind,
    ScriptExecute, BrowserControl, OfficeAutomation,
    UiAutomation, ZipArchive, SelectFileInExplorer, SelectFile, SelectFolder, CustomForm, SearchControl, IfOnly, RunAction };
const QVector<StepType>& stepTypes();
QString stepTypeKey(StepType type);
bool stepTypeFromKey(const QString& key, StepType& type);
QString stepTypeLabel(StepType type);
QString stepTypeCategory(StepType type);
constexpr bool isConditional(StepType type) { return type==StepType::If || type==StepType::IfOnly; }
bool isContainer(StepType type);

enum class VariableType { Text, Number, Integer, Boolean, List, Dictionary, Object, DateTime };
QString variableTypeKey(VariableType type);
QString variableTypeLabel(VariableType type);
const QVector<VariableType>& variableTypes();
struct Variable {
    QString name;
    VariableType type = VariableType::Text;
    QString initial;
    QString description;
    bool input = false;
    bool output = false;
    bool state = false;
    bool operator==(const Variable&) const = default;
};

struct Step {
    StepType type = StepType::OpenProgram;
    QString value;
    QString arguments;
    QString workingDirectory;
    QString output;
    QString secondaryOutput;
    QVector<Step> children;
    QVector<Step> otherwise;
    bool enabled = true;
    QMap<QString,QString> inputs;
    QMap<QString,QString> outputs;
    QMap<QString,QString> parameters;
    int postDelayMs = 0;
    bool operator==(const Step& other) const;
};

struct Subprogram {
    QString name;
    QVector<Step> steps;
    QVector<Variable> variables;
    bool operator==(const Subprogram&) const = default;
};

// Direct calls and network event handlers reference named subprograms.
QString referencedSubprogram(const Step& step);
// Qualified targets belong to the document, never to the current action.
QString publicTarget(const QString& name);
bool isPublicTarget(const QString& target);
QString subprogramName(const QString& target);
bool validSubprogramTarget(const QString& target);
bool acceptsSseLine(const Subprogram& sub);
bool acceptsWebSocketMessage(const Subprogram& sub);

struct ActionHotkey {
    QString id;
    HotkeyBinding binding;
    bool operator==(const ActionHotkey&) const = default;
};

struct Action {
    QString id;
    QString title;
    QString description;
    QString icon = QStringLiteral("✦");
    QVector<Step> steps;
    QVector<Variable> variables;
    QVector<Subprogram> subprograms;
    QString iconFile;
    QString hotkey;
    QString hotkeyWhitelist;
    QString hotkeyBlacklist;
    bool hotkeyWaitForRelease = false;
    QString hotkeyParameters;
    QVector<ActionHotkey> additionalHotkeys;
    bool supportsRealtimeSearch = false;
    QString contextMenu;
    bool operator==(const Action&) const = default;
};

inline constexpr int GlobalSlots = 12;
inline constexpr int PageSlots = 16;

struct Page {
    QString id;
    QString title;
    QVector<QString> actionIds = QVector<QString>(PageSlots);
    QString hostName;
    bool operator==(const Page&) const = default;
};

struct CircleKeyRule {
    QString trigger;
    QString actionId;
    QString parameters;
    std::optional<QuickAction> operation;
    bool operator==(const CircleKeyRule&) const = default;
};

struct CirclePosition {
    QString actionId;
    QString parameters;
    QVector<CircleKeyRule> rules;
    std::optional<QuickAction> operation;
    bool operator==(const CirclePosition&) const = default;
};

inline constexpr int CirclePositions = 32;
struct CircleLayout {
    int availability = -1; // -1 follows the global setting, 0 disables, 1 enables.
    QVector<CirclePosition> positions = QVector<CirclePosition>(CirclePositions);
    bool operator==(const CircleLayout&) const = default;
};

struct GestureTrace {
    QString id;
    QString name;
    QVector<QPointF> points;
    bool custom = true;
    bool operator==(const GestureTrace&) const = default;
};

struct GestureBinding {
    QString name;
    QuickAction direct{QuickActionType::InheritGlobal, {}, {}};
    QVector<CircleKeyRule> rules;
    bool operator==(const GestureBinding&) const = default;
};

struct GestureLayout {
    int availability = -1;
    QMap<QString, GestureBinding> bindings;
    bool operator==(const GestureLayout&) const = default;
};

struct GestureTriggerRule {
    QString id;
    QString profileId;
    QString mouseButton = QStringLiteral("right");
    QString guideKey = QStringLiteral("Ctrl");
    bool longPress = false;
    int longPressMs = 500;
    bool enabled = true;
    bool operator==(const GestureTriggerRule&) const = default;
};

struct GestureSettings {
    QString mouseButton = QStringLiteral("none");
    QString repeatKey = QStringLiteral("F1");
    bool activateWindow = true;
    bool showTrace = true;
    bool showText = true;
    bool fixedText = false;
    bool fadeTrace = true;
    bool keyConfirm = false;
    bool defaultDisabled = false;
    int minimumMatch = 80;
    int lineWidth = 3;
    int hintDelayMs = 700;
    QString unmatchedColor = QStringLiteral("#ff6600");
    QString matchedColor = QStringLiteral("#0088ff");
    QVector<GestureTriggerRule> advancedRules;
    bool operator==(const GestureSettings&) const = default;
};

struct LeftButtonAssistRule {
    QString id;
    QString key;
    QuickAction pressAction;
    QuickAction longPressAction;
    int longPressMs = 700;
    QString processFilter;
    bool preserveOriginal = false;
    bool enabled = true;
    bool operator==(const LeftButtonAssistRule&) const = default;
};
QString normalizeLeftButtonAssistKey(const QString& key);
QVector<LeftButtonAssistRule> defaultLeftButtonAssistRules();
QJsonArray serializeLeftButtonAssistRules(const QVector<LeftButtonAssistRule>& rules);
bool deserializeLeftButtonAssistRules(const QJsonValue& value, const QSet<QString>& actionIds,
                                     QVector<LeftButtonAssistRule>& rules, QString& error);

struct Profile {
    QString id;
    QString title;
    QString processes; // Semicolon separated executable names, without .exe.
    QStringList pageIds;
    bool returnToFirst = false;
    CircleLayout circle;
    GestureLayout gestures;
    QString urlPattern; // Optional semicolon-separated URL/domain substrings for browser URL-aware profiles
    bool operator==(const Profile&) const = default;
};

bool validSearchActionWord(const QString& word);

enum class TextFloatMode { Selection, Editing, Always };

// One portable key per visible slot, global region first, then context.
QString panelTriggerKeyName(int key);
QStringList defaultPanelTriggerKeys();

struct PanelSettings {
    bool middleButton = true;
    bool ctrlTap = false;
    bool keyboardAtCursor = false;
    int tileWidth = 76;
    int tileHeight = 76;
    int fontSize = 12;
    int opacity = 100;
    QString backgroundColor = QStringLiteral("#cecece");
    QString textColor = QStringLiteral("#202020");
    bool shrinkText = true;
    bool hideNames = false;
    bool showPinButton = true;
    bool showSceneHint = true;
    bool hideContextProcessIcon = false;
    bool showStartupNotice = false;
    bool timedDefinitionBackup = false;
    bool restoreFloatingActions = true;
    bool bindFloatingToProcess = false;
    QString trayIconColor = QStringLiteral("blue");
    bool wrapPanelPages = false;
    bool emptySlotMenu = false;
    QString buttonColor = QStringLiteral("#ffffff");
    QString emptyButtonColor = QStringLiteral("#00000000");
    QString toolbarColor = QStringLiteral("#00ffffff");
    int buttonSpacing = 0;
    int frameWidth = 2;
    int cornerRadius = 0;
    QString fontFamily = QStringLiteral("Microsoft YaHei UI");
    int fontWeight = 400;
    QString iconColor = QStringLiteral("#696969");
    QString toolbarTextColor = QStringLiteral("#666666");
    QString hoverColor = QStringLiteral("#ffb2f2ff");
    QString emptyHoverColor = QStringLiteral("#05000000");
    QString backgroundImage;
    int backgroundImageOpacity = 100;
    QString fontFamily2;
    bool iconShadow = false;
    bool hoverZoom = true;
    bool glass = false;
    bool quickCaptureEnabled = false;
    QString quickCaptureTrigger = QStringLiteral("middle");
    QString quickCaptureAdornKey;
    QString quickCaptureLegacyHotkey;
    bool quickCaptureAutoCopy = true;
    bool quickCaptureAutoSave = true;
    bool quickCapturePinImage = false;
    bool quickCaptureAutoShowMenu = true;
    bool quickCaptureAutoRunAction = false;
    QString quickCaptureActionId;
    bool selectionAssistEnabled = false;
    QVector<LeftButtonAssistRule> leftButtonAssistRules = defaultLeftButtonAssistRules();
    bool leftButtonAssistRulesConfigured = true;
    QString leftButtonAssistExcludedProcesses;
    bool x1PanelTrigger = false;
    bool x2PanelTrigger = false;
    bool ctrlMiddlePanelTrigger = false;
    bool ctrlRightPanelTrigger = false;
    bool holdMiddlePanel = false;
    bool holdRightPanel = false;
    bool dragRightPanel = false;
    bool freeCirclePanel = false;
    int triggerDistance = 7;
    int triggerHoldMs = 400;
    bool wheelLeftPanelTrigger = false;
    bool keyboardActivateAtCursor = false;
    bool runOnPanelRelease = false;
    bool mousePanelTriggerKeys = false;
    QStringList panelTriggerKeys = defaultPanelTriggerKeys();
    QString blockedApplications;
    bool blockFullscreen = false;
    QString fullscreenExceptions;
    bool blockExtendedHotkeys = false;
    bool edgeHotCorner = false;
    QString syncFolder;
    bool remoteDashboardEnabled = false;
    int remoteDashboardPort = 18688;
    QString remoteDashboardToken;
    bool webSocketEnabled = false;
    bool webSocketLan = false;
    bool webSocketSecure = false;
    bool webSocketClipboard = false;
    bool webSocketPaste = false;
    bool webSocketReceiveFiles = false;
    QString webSocketReceiveFolder;
    int webSocketPort = 668;
    QString webSocketCode;
    QString clipboardExcludedProcesses = QStringLiteral("keepass;keepassxc;1password;bitwarden;enpass;lastpass");
    SearchExtensions searchExtensions=defaultSearchExtensions();
    QString superSearchHotkey;
    QString dashboardHotkey;
    QString textFloatHotkey;
    QString runLastHotkey;
    QString stopActionsHotkey;
    QString pauseHotkey;
    QString settingsHotkey;
    QString closeButtonsHotkey;
    bool textFloatAtStartup = false;
    QString searchImeMode = QStringLiteral("keep");
    int searchHintKey = 1; // F1..F12, 0 disables the hint
    int searchVisibleRows = 7;
    QMap<QString,QString> searchActionWords;
    QString searchDefaultMode = QStringLiteral("command");
    QString searchDefaultAction;
    QString searchDefaultTemplate = QStringLiteral("%s");
    QString lastSettingsPage; // Empty opens General, otherwise remember the stable page ID.
    bool autoCheckUpdates = true;
    QString updateMirrorMode = QStringLiteral("auto");
    QString updateCustomMirror;
    bool operator==(const PanelSettings&) const = default;
};

QStringList triggerProcessNames(const QString& text);
bool triggerBlocked(const PanelSettings& settings,const QString& process,bool fullscreen,bool extended=false);

struct FunctionHotkey {
    const char* id;
    const char* label;
    const char* editor;
    QString PanelSettings::*field;
};
inline constexpr FunctionHotkey functionHotkeys[]={
    {"__stop_actions__","停止运行中的动作","settingsStopActionsHotkey",&PanelSettings::stopActionsHotkey},
    {"__pause__","暂停/恢复 ActionPanel","settingsPauseHotkey",&PanelSettings::pauseHotkey},
    {"__super_search__","启动搜索","settingsFunctionSearchHotkey",&PanelSettings::superSearchHotkey},
    {"__settings__","打开设置窗口","settingsOpenSettingsHotkey",&PanelSettings::settingsHotkey},
    {"__run_last__","运行最后使用的动作","settingsRunLastHotkey",&PanelSettings::runLastHotkey},
    {"__dashboard__","打开仪表盘窗口","settingsDashboardHotkey",&PanelSettings::dashboardHotkey},
    {"__close_buttons__","关闭所有浮动按钮","settingsCloseButtonsHotkey",&PanelSettings::closeButtonsHotkey},
    {"__text_float__","开启/关闭文本悬浮窗","settingsTextFloatHotkey",&PanelSettings::textFloatHotkey}
};

struct CircleSettings {
    QString mouseButton = QStringLiteral("none");
    QString repeatKey = QStringLiteral("F1");
    int size = 400;
    int timeoutMs = 10000;
    bool outer16 = false;
    bool hideLabels = false;
    bool constrainToScreen = true;
    bool moveCursor = true;
    bool defaultDisabled = false;
    QString labelColor = QStringLiteral("#000000");
    QString buttonColor = QStringLiteral("#00000000");
    QString hoverColor = QStringLiteral("#a0e0e0e0");
    QString separatorColor = QStringLiteral("#a0e0e0e0");
    QString indicatorColor = QStringLiteral("#ff0000");
    QString iconColor = QStringLiteral("#696969");
    QString backgroundColor = QStringLiteral("#ffffff");
    int backgroundOpacity = 93;
    QString backgroundImage;
    QString overlayColor = QStringLiteral("#ffffff");
    int overlayOpacity = 0;
    bool shadow = false;
    bool operator==(const CircleSettings&) const = default;
};

struct Document {
    QString hotkey = QStringLiteral("Ctrl+Shift+Space");
    QVector<Action> actions;
    QVector<Page> pages;
    QVector<Profile> profiles;
    PanelSettings panel;
    CircleSettings circle;
    GestureSettings gestureSettings;
    QVector<GestureTrace> gestures;
    QVector<Subprogram> publicSubprograms;
    bool operator==(const Document&) const = default;
};

struct ActionHotkeyTarget {
    QString actionId;
    QString additionalId; // Empty for the primary binding used by action editors.
    HotkeyBinding binding;
};
QString actionHotkeyKey(const QString& actionId, const QString& additionalId = {});
QMap<QString, ActionHotkeyTarget> actionHotkeyTargets(const Document& document);

QString resolveActionSelector(const Document& document, const QString& selector, QString& error);
bool validateSearchDefault(PanelSettings& panel, const Document& doc, QString& error);
const Action* findAction(const Document& document, const QString& id);
Page* findPage(Document& document, const QString& id);
const Page* findPage(const Document& document, const QString& id);
QStringList availablePageIds(const Document& document, const Profile& profile, const QString& hostName);
Profile* findProfile(Document& document, const QString& id);
const Profile* findProfile(const Document& document, const QString& id);
QString profileForContext(const Document& document, const QString& process, const QString& surface = {}, const QString& browserUrl = {}, const QString& hostName = {});
void initializeLayout(Document& document);
void placeInGlobal(Document& document, const QString& actionId);
void removePlacements(Document& document, const QString& actionId);

QString newId();
Document starterDocument();
QJsonObject serialize(const Document& document);
bool deserialize(const QJsonObject& json, Document& document, QString& error);
QStringList fallbackPaths(const QString& input);
QString validateStep(const Step& step, bool allowDynamic = true);
QString validateAction(const Action& action);
bool validVariableName(const QString& name);
QJsonObject actionDefinition(const Action& action);
bool applyActionDefinition(Action& action,const QJsonObject& definition,QString& error);
QJsonArray serializeSteps(const QVector<Step>& steps);
bool deserializeSteps(const QJsonArray& array, QVector<Step>& steps, QString& error);
QJsonArray serializeSubprograms(const QVector<Subprogram>& subprograms);
bool deserializeSubprograms(const QJsonArray& array, QVector<Subprogram>& subprograms, QString& error);

} // namespace ap
