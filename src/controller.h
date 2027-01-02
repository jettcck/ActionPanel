#pragma once
#include "websocketservice.h"
#include "pushclient.h"
#include "actionrunner.h"
#include "actionstore.h"
#include "hotkey.h"
#include "editorwindow.h"
#include "palettewindow.h"
#include "paneltrigger.h"
#include "profilemanager.h"
#include "workflowwindow.h"
#include "settingswindow.h"
#include "externalcommand.h"
#include "circleeditor.h"
#include "gesturewindow.h"
#include "gestureeditor.h"
#include "quickactionrunner.h"
#include "quickcapture.h"
#include "automationtriggers.h"
#include "floatingwindow.h"
#include "maintenance.h"
#include "selectionassist.h"
#include "textfloatwindow.h"
#include "ecosystem.h"
#include "clipboardhistory.h"
#include "credentialvault.h"
#include "supersearch.h"
#include <QObject>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QPointer>
#include <optional>
#include <functional>

class QMenu;
class QProgressDialog;

namespace ap {
class TransferWindow;
class PhoneConnectionDialog;
class BasicActionDialog;
class Controller : public QObject {
    Q_OBJECT
public:
    explicit Controller(QString configPath, QObject* parent = nullptr);
    bool initialize(bool editorFirst, bool startHidden = false, bool settingsFirst = false);
    EditorWindow& editor() { return editor_; }
    PaletteWindow& palette() { return palette_; }
    SettingsWindow& settingsWindow() { return settings_; }
    AutomationTriggerEngine& automationEngine() { return automation_; }
    ClipboardHistoryModel& clipboardHistory() { return clipboardHistory_; }
    CredentialVault& credentialVault() { return vault_; }
    SuperSearchWindow& superSearchWindow() { return superSearch_; }
    RemoteDashboardServer& remoteDashboard() { return remoteDashboard_; }
    const QVector<QPointer<FloatingWindow>>& floatingWindows() const { return floatingWindows_; }
    void showClipboardHistory();
    void showCredentialVault();
    void showSuperSearch();
    bool startRemoteDashboard(quint16 port, const QString& token, QString& error);
    void stopRemoteDashboard();
    void checkUpdatesNow();
    void checkUpdatesSilent();
    void startMirrorAutoUpdate(const UpdateInfo& info);
    bool importActionFromShareCode(const QString& code, QString& outActionId, QString& error);
    QString exportActionToShareCode(const QString& actionId, QString& error) const;
    void setStartupRegSubKey(const QString& subKey) { startupRegSubKey_ = subKey; }
    void setDebugExplorerLauncher(std::function<bool(const QStringList&)> launcher) {
        debugExplorerLauncher_=std::move(launcher);
    }
    bool exportActionsToPackage(const QString& packagePath, QString& error);
    bool importActionsFromPackage(const QString& packagePath, PackageConflictPolicy policy, QStringList& importedIds, QString& error);
    void activate(bool editorFirst, bool settingsFirst = false);
    void shutdown();
    CommandReply executeExternal(const ExternalCommand& command);
    CommandReply executeExternalAsync(const ExternalCommand& command, LocalCommandServer::Completion completion);
signals:
    void startupNoticeRequested(const QString& message);
private:
    void showSearchWithPreset(const QString& preset);
    void prepareSearch(platform::Window foreground);
    bool controlApplication(const ApplicationControlRequest& request,ApplicationControlResult& result,QString& error);
    bool editAction(const QString& id);
    void createBasicAction(const QString& pageId,int slot,std::optional<StepType> type);
    bool showBasicDraft(const QString& pageId,int slot,std::optional<StepType> type,std::optional<Action> initial);
    void showPalette();
    void refreshPaletteContext(const QString& surface = {});
    void showEditor();
    void showManager();
    void showSettings();
    void showGuide();
    void showCircleManager();
    void showGestureManager();
    void showWorkflow(const QString& id);
    void saveDebugLog(const DebugLog& log);
    void runWorkflow(const QString& id, bool debug);
    void runWorkflowSelection(const QString& id, const QVector<Step>& steps, const QString& scope,
                              const QVariantMap& values, bool debug, const QStringList& locations);
    void runWithParameters(const QString& id, const QString& parameters, bool debug = false, bool pauseBeforeFirst = true);
    bool startAction(const QString& id, const QString& parameters, bool debug, QString& error,
                     bool pauseBeforeFirst = true, bool allowQuickActionRunner = false,
                     const ActionExtraContextData& extraContext = {});
    bool busy() const;
    void setBusy(bool busy);
    void cancelExecution();
    void dispatchWebSocketClose();
    bool showClipboardMenu();
    void runQuickAction(const QuickAction& action);
    bool runApplicationOperation(const QuickAction& action, quint64 requestId, QString& error, bool& deferred);
    void toggleAutoDebug(const QString& id);
    void manageActionData(const QString& id,bool openFile);
    void updateDocument(const Document& document, QObject* source, bool persisted = false);
    void loadActionHistory();
    void updateActionHistory(const Document& next);
    void saveActionHistory();
    void recordDefinitionChanges();
    QVector<Action> savedActions_;
    QVector<Subprogram> savedPublicSubprograms_;
    QStringList recentEdits_;
    QStringList recentAdditions_;
    bool historyDirty_ = false;
    void triggerPanel(bool mouse, platform::Window target, const QString& surface = {}, quint64 press = 0);
    void run(const QString& id);
    bool save();
    void changeHotkey(const QString& text);
    void refreshHotkeys();
    void startQuickCapture(platform::Window target);
    void finishQuickCapture(const QImage& image, const QRect& screenRect);
    void loadSidecarConfigs();
    bool saveAutomationConfig(const AutomationTriggerConfig& config, QString& error);
    void refreshAutomationKeyboard();
    void pasteSearchSnippet(const QString& text);
    void withSearchFocus(std::function<void(platform::Window,platform::Window)> operation,
                         std::function<void()> cancelled);
    void runSearchTextCommand(const TextCommandMatch& match);
    void executeTextCommand(const TextCommandMatch& match,platform::Window target,platform::Window focus);
    bool handleTextCommandKey(QChar ch, const QString& key, quintptr target, quintptr focus);
    bool saveFloatingConfigs(const QVector<FloatingWidgetConfig>& configs);
    void resetTextNotes();
    bool enableTextFloat(bool enabled,QString& error);
    void showKeyboardStatus();
    void clearKeyboardTracking();
    bool resetKeyboard(QString& error);
    bool floatAction(const QString& id,const QPoint& point,bool center,QString& error,
                     const QString& process,bool fromPanel=false,const QString& sourcePageId={});
    bool floatPage(const QString& id,const QPoint& point,const QString& process,QString& error);
    bool addFloating(FloatingWidgetConfig cfg,const QString& process,QString& error);
    void refreshFloatingContent(FloatingWindow* window);
    QString floatingProcess() const;
    QSet<QString> visibleFloatingButtons() const;
    void moveFloatingGroup(const QString& id,const QPoint& desired,bool preview);
    bool closeFloatButtons(QString& error);
    void rebuildFloatingWindows();
    void updateFloatingVisibility(const QString& activeProcess);
    void applyEnhancedSettings();
    void toggleRemoteDashboard();
    void showPhoneConnection();
    void showPushProfile(bool connectNow);
    void refreshPushMenu();
    void refreshRemoteDashboard(const QString& error = {});
    QString detectBrowserUrl(platform::Window hwnd) const;
    void refreshMaintenanceViews();
    void startFolderSync(const QString& folder);
    void finishFolderSync(const FolderSyncPlan& plan);
    void refreshSyncStatus();
    void refreshSyncHistory();
    QVector<SyncRecord> syncHistory_;
    QString syncHistoryError_;
    bool syncing_ = false;
    bool syncPending_ = false;
    void status(const QString& message);
    void log(const QString& message);
    ActionStore store_;
    std::function<bool(const QStringList&)> debugExplorerLauncher_;
    Document document_;
    EditorWindow editor_;
    QPointer<BasicActionDialog> basicDraft_;
    PaletteWindow palette_;
    ProfileManager manager_;
    WorkflowWindow workflow_;
    SettingsWindow settings_;
    PanelTrigger trigger_;
    CircleWindow circle_;
    GestureWindow gesture_;
    CircleManager circleManager_;
    GestureManager gestureManager_;
    HotkeyBindings hotkeys_;
    HotkeyReleaseWait hotkeyRelease_{platform::hotkeyModifiersReleased};
    platform::Window pendingHotkeyTarget_ = 0;
    QStringList pendingWebSocketClosures_;
    WebSocketService webSocketService_;
    PushClient pushClient_;
    PushProfile pushProfile_;
    QPointer<QDialog> pushDialog_;
    QPointer<QDialog> keyboardDialog_;
    ActionRunner runner_;
    QuickActionRunner quickRunner_;
    QuickCaptureWindow quickCapture_;
    platform::Window quickCaptureTarget_ = 0;
    QPointer<QMenu> clipboardMenu_;
    QAction* pauseAction_ = nullptr;
    QAction* textFloatAction_ = nullptr;
    TextFloatWindow textFloat_{palette_};
    quintptr textFloatTarget_=0;
    bool stoppingFromWorkflow_ = false;
    QAction* remoteAction_ = nullptr;
    QAction* copyRemoteAction_ = nullptr;
    QPointer<PhoneConnectionDialog> phoneConnection_;
    std::optional<bool> remoteOverride_;
    struct Invocation { QString id, parameters; };
    Invocation lastAction_, pendingAction_;
    QSystemTrayIcon tray_;
    QTimer saveTimer_;
    QTimer contextTimer_;
    QTimer hotkeyContextTimer_;
    QMap<QString, QString> hotkeyErrors_;
    platform::Window target_ = 0;
    bool dirty_ = false;
    bool quitting_ = false;
    bool externalRun_ = false;
    QString externalActionId_;
    QString autoDebugActionId_;
    LocalCommandServer::Completion externalCompletion_;
    AutomationTriggerEngine automation_;
    quint64 textCommandGeneration_ = 0;
    quintptr textCommandWindow_ = 0;
    quintptr textCommandFocus_ = 0;
    QString textCommandProcess_;
    SelectionAssistPopup selectionAssist_;
    ClipboardHistoryModel clipboardHistory_;
    QPointer<ClipboardHistoryWindow> clipboardHistoryWindow_;
    CredentialVault vault_;
    QPointer<CredentialVaultDialog> vaultDialog_;
    ActionRunner searchRunner_;
    quint64 searchRequest_ = 0;
    platform::Window searchTarget_ = 0;
    platform::Window searchFocus_ = 0;
    quint32 searchProcessId_ = 0;
    SuperSearchWindow superSearch_;
    RemoteDashboardServer remoteDashboard_;
    UpdateChecker updateChecker_;
    QPointer<QProgressDialog> updateProgress_;
    QPointer<TransferWindow> networkProgress_;
    bool silentUpdateCheck_ = false;
    ApplicationControlRequest::FloatVisibility floatVisibility_=ApplicationControlRequest::FloatVisibility::Auto;
    QSet<QString> dormantFloatingIds_;
    QVector<FloatingWidgetConfig> floatingConfigs_;
    QVector<QPointer<FloatingWindow>> floatingWindows_;
    QString lastActiveProcess_;
    QString startupRegSubKey_ = QStringLiteral("Software\\Microsoft\\Windows\\CurrentVersion\\Run");
};
} // namespace ap
