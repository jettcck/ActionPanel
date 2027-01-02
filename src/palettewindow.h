#pragma once
#include "model.h"
#include "actionadornment.h"
#include "actionmenu.h"
#include <QDialog>
#include <QHash>
#include <QImage>
#include <QPointer>
#include <QDateTime>
#include <optional>
class QGridLayout;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QMenu;
class QTimer;
class QShortcut;
class QPushButton;
class QCloseEvent;
class QShowEvent;

namespace ap {
class PanelToolsWindow;
class PaletteWindow : public QDialog {
    Q_OBJECT
public:
    explicit PaletteWindow(QWidget* parent = nullptr);
    ~PaletteWindow() override;
    void setDocument(const Document& document);
    void setHostName(const QString& hostName);
    void setContext(const QString& process, const QString& surface = {}, const QString& browserUrl = {},
                    const QString& executable = {});
    QString contextProfile() const { return contextId_; }
    bool pinned() const { return pinned_; }
    const QImage& backgroundImage() const { return backgroundImage_; }
    bool contextLocked() const { return locked_; }
    QString blockableApplication() const;
    void selectContext(const QString& id, bool firstPage = false);
    bool loadPage(const QString& id, QString& error);
    void setBusy(bool busy);
    void setStatus(const QString& message);
    enum class SyncState { Idle, Pending, Running, Failed };
    void setSyncState(SyncState state);
    void setPhoneConnectionAvailable(bool available);
    void setPushStatus(const QString& account, const QString& state, bool active, bool connected,
                       std::optional<bool> deviceActivity);
    void setAdornments(const QMap<QString,ActionAdornment>& adornments);
    void setAdornment(const QString& id,const ActionAdornment& adornment);
    const QMap<QString,ActionAdornment>& adornments() const { return adornments_; }
    QString extraActionMenu(const QString& id) const {return adornments_.value(id).extraMenu;}
    void setAutoDebugAction(const QString& id) { autoDebugActionId_=id; }
    void setClipboardScope(const QString& scope) { clipboardScope_=scope; }
    enum class OpenSource { Other, Keyboard, Mouse };
    void present(bool atCursor = false, quint64 press = 0, OpenSource source = OpenSource::Other);
    bool releaseOnAction(quint64 press, const QPoint& localPoint);
    bool presentDashboard(const QString& profile,QString& error);
    bool dismissDashboard();
    const Page* localTextPage(const QString& id) const;
    QString defaultTextPage() const;
    int textPageSlotCount(const QString& id) const;
    QPushButton* createTextFloatButton(QWidget* parent,const QString& actionId) const;
    void showSearch(const QString& initialQuery = {}, bool replaceQuery = false);
    void toggleContextLock();
    void showActionMenu(const QString& id, const QPoint& position);
    void appendFloatingActionMenu(QMenu& menu,const QString& id,const QString& sourcePage,
                                  const QPoint& point,const QString& process,const QString& parameters,
                                  const std::function<bool()>& active,const ActionMenuRun& run);
    QMenu* createWorkflowActionMenu(const QString& id,bool customOnly,const ActionMenuRun& choose,QString& error);
signals:
    void adornmentsChanged(const QMap<QString,ap::ActionAdornment>& values);
    void runRequested(const QString& id);
    void runWithParametersRequested(const QString& id, const QString& parameters);
    void debugRunRequested(const QString& id);
    void debugWithParametersRequested(const QString& id,const QString& parameters);
    void autoDebugRequested(const QString& id);
    void editRequested();
    void editActionRequested(const QString& id);
    void actionHotkeyRequested(const QString& id);
    void actionDataRequested(const QString& id,bool openFile);
    void newActionRequested(const QString& pageId, int slot);
    void newBasicActionRequested(const QString& pageId, int slot, ap::StepType type);
    void newBasicChoiceRequested(const QString& pageId, int slot);
    void manageRequested();
    void blockApplicationRequested();
    void settingsRequested();
    void guideRequested();
    void extendedHotkeysRequested();
    void textCommandsRequested();
    void syncHistoryRequested();
    void syncNowRequested();
    void dataFolderRequested();
    void recycleBinRequested();
    void exportActionListRequested();
    void resetTextNotesRequested();
    void addTextPageRequested(const QString& pageId);
    void floatActionRequested(const QString& id,const QPoint& point,const QString& process,const QString& sourcePageId={});
    void floatPageRequested(const QString& pageId,const QPoint& point,const QString& process);
    void textPagesChanged();
    void keyboardStatusRequested();
    void checkUpdatesRequested();
    void aboutRequested();
    void circleManagerRequested();
    void gestureManagerRequested();
    void phoneConnectionRequested();
    void userCenterRequested();
    void pushToggleRequested();
    void pushActivationRequested();
    void pushToolRequested();
    void quitRequested();
    void documentEdited(const ap::Document& document);
    void cancelRequested();
protected:
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void moveEvent(QMoveEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
private:
    void showTools(bool applications);
    void showVectorLibrary();
    void refreshTools();
    void checkPanelFocus();
    bool toolDrop(QWidget* widget, QEvent* event);
    QDialog* iconLibrary_ = nullptr;
    PanelToolsWindow* toolbox_ = nullptr;
    PanelToolsWindow* applications_ = nullptr;
    void rebuild();
    void activateAction(const QString& id);
    void updateTriggerKeys();
    void triggerSlot(int position);
    OpenSource openSource_ = OpenSource::Other;
    QVector<QShortcut*> triggerShortcuts_;
    void applyAppearance();
    void applyGlass();
    void buildRegion(bool global);
    void turnPage(bool global, int delta);
    void returnToScene();
    void choosePage(const QString& sceneId, const QString& pageId);
    void slotMenu(const QString& pageId, int slot, const QPoint& position);
    void actionMenu(QMenu& menu,const QString& id,const ActionMenuRun& choose={});
    void appendCopyAction(QMenu& menu,const QString& id,const std::function<bool()>& active);
    void appendActionInfo(QMenu& menu,const QString& id,const std::function<bool()>& active);
    void clipboardAction(const QString& pageId,int slot,int operation);
    void pageMenu(bool global, const QPoint& position);
    void commit();
    Document document_;
    QMap<QString,ActionAdornment> adornments_;
    QString baseStyle_;
    QImage backgroundImage_;
    QString backgroundImagePath_;
    QDateTime backgroundImageModified_;
    QLineEdit* search_;
    QWidget* globalRegion_;
    QWidget* contextRegion_;
    QWidget* waist_;
    QWidget* footer_;
    QWidget* searchScroll_;
    QGridLayout* globalGrid_;
    QGridLayout* contextGrid_;
    QGridLayout* searchGrid_;
    QHBoxLayout* globalDots_;
    QHBoxLayout* contextDots_;
    QLabel* status_;
    QPushButton *userButton_, *phoneButton_, *syncButton_, *pinButton_;
    QTimer* syncAnimation_;
    QAction* syncNow_;
    QAction *userCenter_, *pushStatus_, *pushToggle_, *pushActivate_;
    QPushButton* contextTitle_;
    QPushButton* returnToSceneButton_;
    QPushButton* lock_;
    QPushButton* cancel_;
    QPushButton *sceneHint_, *footerSettings_, *blockApplication_;
    QString contextId_ = QStringLiteral("generic");
    QString temporaryPage_;
    QPointer<QDialog> dashboard_;
    QString process_;
    QString executable_;
    void updateContextIcon();
    QString hostName_;
    QString surface_;
    QString browserUrl_;
    QString clipboardScope_ = newId();
    QString autoDebugActionId_;
    QHash<QString, QString> currentPageIds_;
    QPoint dragOffset_;
    QPointer<QWidget> floatSource_;
    QLabel* floatPreview_=nullptr;
    void cancelFloatDrag();
    QPoint floatStart_;
    Qt::MouseButton floatButton_ = Qt::NoButton;
    bool floatPageGesture_ = false;
    bool suppressFloatMenu_ = false;
    quint64 pendingPanelPress_ = 0;
    bool dragging_ = false;
    bool busy_ = false;
    bool pinned_ = false;
    bool locked_ = false;
    quintptr glassWindow_ = 0;
};
} // namespace ap
