#pragma once
#include "model.h"
#include "supersearch.h"
#include "hotkey.h"
#include "automationtriggers.h"
#include "floatingwindow.h"
#include "maintenance.h"
#include <QDialog>
#include <QPersistentModelIndex>
#include <QSet>
#include <functional>
class QCheckBox;
class QTabBar;
class QCloseEvent;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QFontComboBox;
class QTableWidget;
class QTextBrowser;
class QPlainTextEdit;
namespace ap {
class SearchExtensionEditor;
class PanelTriggerEditor;
class SearchDefaultEditor;
class CircleSettingsEditor;
class GestureSettingsEditor;
class SettingsWindow : public QDialog {
    Q_OBJECT
public:
    explicit SettingsWindow(QWidget* parent = nullptr);
    void setSettings(const PanelSettings& panel, const QString& hotkey);
    void refreshSettings(const PanelSettings& panel, const QString& hotkey);
    void setCircleSettings(const CircleSettings& settings);
    void setGestureSettings(const GestureSettings& settings);
    void refreshGestureSettings(const GestureSettings& settings);
    void refreshCircleSettings(const CircleSettings& settings);
    void setCircleApplyHandler(std::function<bool(const PanelSettings&, const CircleSettings&, const QString&, const QMap<QString, ActionHotkeyTarget>&, QString&)> handler) { circleApplyHandler_=std::move(handler); }
    void setGestureApplyHandler(std::function<bool(const PanelSettings&, const CircleSettings&, const GestureSettings&, const QString&, const QMap<QString, ActionHotkeyTarget>&, QString&)> handler) { gestureApplyHandler_=std::move(handler); }
    void setActions(const QVector<Action>& actions);
    void setHotkeyStates(const QMap<QString, QString>& states);
    bool selectActionHotkey(const QString& id);
    void setDocumentApplyHandler(std::function<bool(const PanelSettings&, const QString&, const QMap<QString, ActionHotkeyTarget>&, QString&)> handler) { documentApplyHandler_=std::move(handler); }
    void setApplyHandler(std::function<bool(const PanelSettings&, const QString&, QString&)> handler) { applyHandler_=std::move(handler); }
    void setAutomationConfig(const AutomationTriggerConfig& config);
    void setAutomationStatus(const QString& message);
    void setRemoteDashboardStatus(const QString& text, bool running);
    void setWebSocketStatus(const QString& message, const QByteArray& certificate = {});
    AutomationTriggerConfig pendingAutomationConfig() const;
    void setFloatingConfigs(const QVector<FloatingWidgetConfig>& configs);
    void appendFloatingConfig(const FloatingWidgetConfig& config);
    void updateFloatingConfig(const FloatingWidgetConfig& config);
    void removeFloatingConfigs(const QSet<QString>& ids);
    void refreshNotePositions(const QVector<FloatingWidgetConfig>& configs);
    QVector<FloatingWidgetConfig> pendingFloatingConfigs() const;
    void setAutoStartChecked(bool enabled);
    bool canAppendBlockedApplication(const QString& name) const;
    void mergeBlockedApplication(const QString& name,const QString& savedNames);
    void setBackupEntries(const QVector<BackupEntry>& entries);
    void setRecycledEntries(const QVector<RecycledActionEntry>& entries);
    void setSyncStatus(const QString& text, bool busy);
    void setSyncHistory(const QString& text);
    void setMaintenanceStatus(const QString& text);
    void setDataFolderPath(const QString& path);
    void showGuidePage();
    enum class Section { ExtendedHotkeys, TextCommands, SyncFolder, SyncHistory, RecycleBin, About, SuperSearch };
    static QVector<SearchSettingsEntry> searchablePages();
    bool openSection(Section section);
    bool selectPageByIdentifier(const QString& identifier, QString* error = nullptr);
    bool apply();
signals:
    void openDataRequested();
    void manageCircleRequested();
    void manageGesturesRequested();
    void automationConfigChanged(const AutomationTriggerConfig& config);
    void floatingConfigsChanged(const QVector<FloatingWidgetConfig>& configs);
    void autoStartToggled(bool enabled);
    void createBackupRequested();
    void restoreBackupRequested(const QString& backupPath);
    void exportPackageRequested();
    void importPackageRequested();
    void restoreRecycledRequested(const QString& entryPath);
    void purgeRecycleRequested();
    void syncFolderNowRequested(const QString& folder);
    void openVaultRequested();
    void openSuperSearchRequested();
    void resetSuperSearchRequested();
    void checkUpdatesRequested();
    void copyRemoteAddressRequested();
    void phoneConnectionRequested();
protected:
    void closeEvent(QCloseEvent* event) override;
    void reject() override;
    bool eventFilter(QObject* watched, QEvent* event) override;
private:
    void appendBlockedApplication(const QString& process);
    void filterPages();
    void selectPage(int row);
    void displayPage(int page, bool triggerKeys=false);
    void showPopupTab(int tab);
    void updatePageList(int category, const QString& query);
    int navigationRow(int page) const;
    QString activeFilter_;
    void populateSettings(const PanelSettings& panel, const QString& hotkey);
    void appendTextCommand(const TextCommandRule& rule);
    void populateTextCommandRow(int row, const TextCommandRule& rule);
    TextCommandRule textCommandAt(int row) const;
    void editTextCommand(int row);
    void moveSelectedTextCommands();
    void removeSelectedTextCommands();
    void refreshTextCommandGroups();
    void filterTextCommands();
    QList<int> selectedTextCommandRows() const;
    void exportTextCommandSelection();
    QVector<TextCommandRule> selectedTextCommands() const;
    void transferTextCommands(bool upload);
    void previewTextCommands(QVector<TextCommandRule> rules, const QString& source = {});
    void importTextCommandSelection();
    void populateLeftButtonAssistRules(const QVector<LeftButtonAssistRule>& rules);
    QVector<LeftButtonAssistRule> pendingLeftButtonAssistRules(QString* error = nullptr) const;
    void editLeftButtonAssistAction(int row, int column);
    PanelSettings pending() const;
    PanelSettings saved_;
    CircleSettings savedCircle_;
    CircleSettingsEditor* circleEditor_;
    GestureSettings savedGesture_;
    GestureSettingsEditor* gestureEditor_;
    std::function<bool(const PanelSettings&,const CircleSettings&,const QString&,const QMap<QString,ActionHotkeyTarget>&,QString&)> circleApplyHandler_;
    std::function<bool(const PanelSettings&,const CircleSettings&,const GestureSettings&,const QString&,const QMap<QString,ActionHotkeyTarget>&,QString&)> gestureApplyHandler_;
    QString savedHotkey_;
    std::function<bool(const PanelSettings&,const QString&,QString&)> applyHandler_;
    std::function<bool(const PanelSettings&,const QString&,const QMap<QString, ActionHotkeyTarget>&,QString&)> documentApplyHandler_;
    QMap<QString, HotkeyBinding> savedActionHotkeys_;
    QMap<QString, ActionHotkeyTarget> rowTargets_;
    QMap<QString, QString> actionTitles_;
    HotkeyBinding rowBinding(int row) const;
    void appendHotkeyRow(const QString& key, const ActionHotkeyTarget& target);
    QTableWidget* actionHotkeys_;
    QLineEdit* actionHotkeySearch_;
    QMap<QString,QLineEdit*> functionKeys_;
    void filterActionHotkeys();
    bool loading_=false;
    int currentPage_=-1;
    QListWidget *categories_, *pages_;
    QLineEdit *search_, *hotkey_, *background_, *textColor_, *buttonColor_, *emptyButtonColor_, *toolbarColor_, *iconColor_, *toolbarTextColor_, *hoverColor_, *emptyHoverColor_, *backgroundImage_;
    QFontComboBox* fontFamily_;
    QFontComboBox* fontFamily2_;
    QStackedWidget *content_, *popupPages_;
    QTabBar* popupTabs_;
    PanelTriggerEditor* triggerEditor_;
    QCheckBox *rememberSettingsPage_, *showStartupNotice_, *timedDefinitionBackup_, *hideContextProcessIcon_;
    QComboBox* trayIconColor_;
    QCheckBox *restoreFloatingActions_, *bindFloatingToProcess_;
    QLabel *heading_, *headingSub_, *status_;
    QTextBrowser* guideBrowser_;
    QLineEdit* guideSearch_;
    QString dataFolderPath_;
    QListWidget* blockedApps_;
    QLineEdit* fullscreenExceptions_;
    QCheckBox *blockFullscreen_, *blockExtended_, *showSceneHint_;
    QCheckBox *wrapPanelPages_, *emptySlotMenu_;
    QCheckBox *holdMiddle_, *holdRight_, *dragRight_, *freeCircle_;
    QSpinBox *triggerDistance_, *triggerHoldMs_;
    QCheckBox *x1Panel_, *x2Panel_, *ctrlMiddlePanel_, *ctrlRightPanel_, *wheelLeftPanel_, *runOnPanelRelease_;
    QCheckBox *middle_, *ctrl_, *cursor_, *activateAtCursor_, *shrink_, *hideNames_, *showPinButton_, *iconShadow_, *hoverZoom_, *glass_;
    QCheckBox *quickCaptureEnabled_, *quickCaptureAutoCopy_, *quickCaptureAutoSave_, *quickCapturePinImage_, *quickCaptureAutoShowMenu_, *quickCaptureAutoRunAction_;
    QComboBox *quickCaptureTrigger_;
    QLineEdit *quickCaptureAdornKey_;
    QComboBox *quickCaptureAction_;
    QSpinBox *tileWidth_, *tileHeight_, *fontSize_, *opacity_, *buttonSpacing_, *frameWidth_, *cornerRadius_, *fontWeight_, *backgroundImageOpacity_;
    QTableWidget *textCommandsTable_, *extendedHotkeysTable_, *autoTriggersTable_, *floatingTable_;
    QTableWidget* leftButtonAssistTable_;
    QVector<Action> leftButtonAssistActions_;
    QLineEdit* leftButtonAssistExcludedProcesses_;
    QLineEdit* textCommandSearch_;
    QComboBox* textCommandGroup_;
    QLabel* textCommandCount_;
    QCheckBox* textCommandsEnabled_;
    QComboBox* textCommandDefaultKey_;
    QLineEdit* textCommandExcludedProcesses_;
    QMap<QString, ExtendedHotkeyRule> savedExtendedHotkeys_;
    QMap<QString, AutoTriggerRule> savedAutoTriggers_;
    QMap<QString, FloatingWidgetConfig> savedFloatingConfigs_;
    QCheckBox *autoStart_, *generalStartup_;
    QListWidget *backupList_, *recycleList_;
    QCheckBox *selectionAssistEnabled_, *textFloatAtStartup_, *edgeHotCorner_, *remoteDashboardEnabled_, *autoCheckUpdates_;
    QPlainTextEdit* syncHistory_;
    QLabel* syncStatus_;
    QPushButton* syncNow_;
    QLineEdit *syncFolder_, *remoteDashboardToken_, *clipboardExcludedProcesses_, *superSearchHotkey_, *updateCustomMirror_;
    QComboBox *updateMirrorMode_;
    SearchExtensionEditor* extensions_;
    QComboBox *searchImeMode_, *searchHintKey_;
    QSpinBox* searchVisibleRows_;
    SearchDefaultEditor* searchDefault_;
    QLineEdit* searchWord_;
    QComboBox* searchAction_;
    QListWidget* searchWords_;
    QPersistentModelIndex editingSearchWord_;
    QPushButton *saveSearchWord_, *cancelSearchWord_, *removeSearchWord_;
    void editSearchWord(int row);
    void removeSearchWord(int row);
    void refreshSearchWords();
    QSpinBox *remoteDashboardPort_;
    QLabel* remoteStatus_;
    QPushButton *remoteCopy_, *remoteConnect_;
    QCheckBox *webSocketEnabled_, *webSocketLan_, *webSocketSecure_;
    QSpinBox* webSocketPort_;
    QLineEdit *webSocketCode_, *webSocketReceiveFolder_;
    QCheckBox *webSocketClipboard_, *webSocketPaste_, *webSocketReceiveFiles_;
    QLabel *webSocketStatus_, *webSocketFingerprint_;
    QByteArray webSocketCertificate_;
};
}
