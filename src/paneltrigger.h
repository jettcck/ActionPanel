#pragma once
#include "model.h"
#include <QObject>
#include <QPoint>
#include <QSet>
#include <QTimer>
#include <functional>
#include <windows.h>
class CircleTests;
namespace ap {
class PanelTrigger : public QObject {
    Q_OBJECT
public:
    explicit PanelTrigger(QObject* parent = nullptr);
    ~PanelTrigger() override;
    bool apply(const PanelSettings& settings, QString& error);
    bool apply(const PanelSettings& settings, const CircleSettings& circle, QString& error);
    bool apply(const PanelSettings& settings, const CircleSettings& circle, const GestureSettings& gesture, QString& error);
    void setPaused(bool paused);
    void resetKeyboardState();
    void setGlobalKeyboardTriggersEnabled(bool enabled);
    void setTextCommandHandler(std::function<bool(QChar, const QString&, quintptr, quintptr)> handler);
    bool isPaused() const { return paused_; }
    void setApplicationBlocked(bool blocked);
    bool applicationBlocked() const { return applicationBlocked_; }
    void setSelectionAssistEnabled(bool enabled);
    bool setTextFloatEnabled(bool enabled, QString& error);
    void setTextFloatMode(TextFloatMode mode) { textFloatMode_=mode; }
    static bool matchesTextFloat(TextFloatMode mode,bool before,bool after,bool doubleClick,double distance);
    void setLeftButtonAssistRules(const QVector<LeftButtonAssistRule>& rules) { leftButtonAssistRules_ = rules; }
    void setLeftButtonAssistExcludedProcesses(const QString& processes) { leftButtonAssistExcludedProcesses_ = processes; }
    void setMouseTestArea(std::function<bool(POINT)> hitTest) { mouseTestArea_=std::move(hitTest); }
    void setEdgeTriggerEnabled(bool enabled);
    void setSearchWindowProvider(std::function<quintptr()> provider) { searchWindow_=std::move(provider); }
    void setFloatingWindowTest(std::function<bool(quintptr)> test) { floatingWindow_=std::move(test); }
    void setPanelWindowProvider(std::function<quintptr()> provider) { panelWindow_=std::move(provider); }
    void setCircleEligibility(std::function<bool(quintptr,const QString&)> eligible) { circleEligible_=std::move(eligible); }
    void setGestureEligibility(std::function<bool(quintptr,const QString&)> eligible) { gestureEligible_=std::move(eligible); }
    void setGestureProfileResolver(std::function<QString(quintptr,const QString&)> resolver) { gestureProfileResolver_=std::move(resolver); }
    void finishCircle();
    void finishGesture();
signals:
    void activated(bool mouse, quintptr target, const QString& surface, quint64 press);
    void panelButtonReleased(quint64 press, const QPoint& physicalPoint);
    void quickCaptureRequested(quintptr target);
    void circleStarted(const QPoint& point, quintptr target, const QString& surface);
    void circleMoved(const QPoint& point);
    void circleReleased(const QPoint& point, bool actionMenu, bool debug);
    void circleInput(const QString& input);
    void circleCancelled();
    void leftButtonAssistTriggered(const QString& command, quintptr target);
    void leftButtonAssistActionTriggered(const ap::QuickAction& action, quintptr target);
    void gestureStarted(const QPoint& point, quintptr target, const QString& surface);
    void gestureStartedForProfile(const QPoint& point, quintptr target, const QString& surface, const QString& profileId);
    void gestureMoved(const QPoint& point);
    void gestureReleased();
    void gestureInput(const QString& input);
    void gestureConfirmed(const QString& input);
    void gestureCancelled();
    void globalKeyTapped(const QString& keyName, qint64 timestampMs, quintptr target);
    void globalKeyHeld(const QString& keyName, int heldMs, quintptr target);
    void textFloatRequested(const QPoint& globalPos,quintptr target);
    void dismissTextFloatRequested();
    void selectionGestureFinished(const QPoint& globalPos, quintptr target);
private:
    friend class ::CircleTests;
    static LRESULT CALLBACK mouseProc(int code, WPARAM message, LPARAM data);
    static LRESULT CALLBACK keyboardProc(int code, WPARAM message, LPARAM data);
    static QString leftButtonAssistCommand(DWORD virtualKey);
    static QString leftButtonAssistMouseCommand(UINT message, DWORD mouseData);
    void queueLeftButtonAssist(const QString& command);
    void queueLeftButtonAssistAction(const QuickAction& action, quintptr target);
    const LeftButtonAssistRule* leftButtonAssistRule(DWORD virtualKey, quintptr target) const;
    bool leftButtonAssistProcessAllowed(quintptr target) const;
    static int leftButtonAssistVirtualKey(const QString& key);
    void activate(bool mouse, POINT point = {}, quint64 releaseKey = 0);
    void releasePanelButton(quint64 releaseKey, POINT point);
    struct FreeCircle {
        bool move(QPoint point,ULONGLONG now);
        void interrupt(ULONGLONG now);
        QVector<QPoint> points;
        QPoint low,high;
        ULONGLONG first=0,last=0;
        double length=0;
        bool waitForPause=false;
    } freeCircle_;
    bool nativeInput_=false;
    bool startPanelPress(WPARAM message,POINT point);
    bool trackPanelPress(WPARAM message,POINT point);
    void resolvePanelPress(bool open,bool released);
    void cancelPanelPress();
    bool panelPressTargetCurrent() const;
    QTimer panelPressTimer_;
    WPARAM deferredRelease_=0;
    POINT deferredOrigin_{},deferredPoint_{};
    quintptr deferredForeground_=0,deferredWindow_=0;
    ULONGLONG deferredTime_=0;
    // Test input is delivered to a local recorder without injecting system events.
    std::function<bool(bool,bool)> replayPanelMouse_;
    quint64 panelPress_=0;
    quint64 panelReleaseKey_=0;
    POINT panelOrigin_{};
    void queueCircleEvent(std::function<void()> event);
    void cancelCircle(quint64 sequence);
    bool advancedRuleMatches(const GestureTriggerRule& rule, const QString& button) const;
    const GestureTriggerRule* advancedRuleFor(quintptr target, const QString& surface, const QString& button) const;
    static PanelTrigger* instance_;
    HHOOK mouse_ = nullptr;
    HHOOK keyboard_ = nullptr;
    PanelSettings settings_;
    CircleSettings circleSettings_;
    GestureSettings gestureSettings_;
    std::function<quintptr()> panelWindow_, searchWindow_;
    std::function<bool(quintptr,const QString&)> circleEligible_;
    std::function<bool(quintptr,const QString&)> gestureEligible_;
    std::function<QString(quintptr,const QString&)> gestureProfileResolver_;
    bool circleCaptured_ = false;
    QString capturedCircleButton_;
    bool circleCandidate_ = false;
    bool circleActive_ = false;
    quint64 circleSequence_ = 1;
    quint64 cancelledCircleThrough_ = 0;
    quint64 deliveringCircleSequence_ = 0;
    quint64 moveQueuedSequence_ = 0;
    POINT circleOrigin_{};
    QPoint circleAnchor_;
    ULONGLONG circleTime_ = 0;
    quintptr circleTarget_ = 0;
    QString circleSurface_;
    bool gestureCaptured_ = false;
    QString capturedGestureButton_;
    bool gestureCandidate_ = false;
    bool gestureActive_ = false;
    POINT gestureOrigin_{};
    QPoint gestureAnchor_;
    ULONGLONG gestureTime_ = 0;
    quintptr gestureTarget_ = 0;
    QString gestureSurface_;
    QVector<QPoint> gesturePoints_;
    quint64 gestureMoveQueuedSequence_ = 0;
    bool advancedCaptured_ = false;
    bool advancedCandidate_ = false;
    bool advancedActive_ = false;
    bool advancedArmed_ = false;
    GestureTriggerRule advancedRule_;
    QString capturedAdvancedButton_;
    POINT advancedOrigin_{};
    QPoint advancedAnchor_;
    ULONGLONG advancedTime_ = 0;
    quintptr advancedTarget_ = 0;
    QString advancedSurface_;
    QSet<DWORD> consumedKeys_;
    QSet<quint64> consumedMouseUps_;
    QTimer advancedTimer_;
    bool paused_ = false;
    bool applicationBlocked_ = false;
    bool middleCaptured_ = false;
    bool quickCaptureCaptured_ = false;
    QString quickCaptureButton_;
    quintptr quickCaptureTarget_ = 0;
    bool ctrlCandidate_ = false;
    DWORD ctrlKey_ = 0;
    ULONGLONG ctrlTime_ = 0;
    bool globalKbEnabled_ = false;
    std::function<bool(QChar, const QString&, quintptr, quintptr)> textCommandHandler_;
    bool selectionAssistEnabled_ = false;
    bool textFloatEnabled_ = false;
    TextFloatMode textFloatMode_ = TextFloatMode::Selection;
    bool textCursorAtPress_ = false;
    bool previousTextCursor_ = false;
    quintptr previousTextWindow_ = 0;
    QVector<LeftButtonAssistRule> leftButtonAssistRules_;
    QString leftButtonAssistExcludedProcesses_;
    bool leftButtonAssistRulesConfigured_ = false;
    std::function<bool(POINT)> mouseTestArea_;
    std::function<bool(quintptr)> floatingWindow_;
    bool matchesPanelChord(WPARAM message,bool ctrl) const;
    bool edgeTriggerEnabled_ = false;
    ULONGLONG lastEdgeTriggerMs_ = 0;
    bool leftDragTracking_ = false;
    POINT leftDownPt_{};
    quintptr leftButtonTarget_ = 0;
    bool leftButtonCommandTriggered_ = false;
    quint64 leftButtonSequence_ = 0;
    ULONGLONG leftDownMs_ = 0;
    ULONGLONG lastLeftUpMs_ = 0;
    POINT lastLeftUpPt_{};
    quint64 keyboardGeneration_ = 0;
    DWORD trackedKeyVk_ = 0;
    ULONGLONG trackedKeyDownMs_ = 0;
    bool trackedKeyClean_ = false;
    QTimer leftButtonAssistTimer_;
    DWORD leftButtonAssistKeyVk_ = 0;
    quintptr leftButtonAssistKeyTarget_ = 0;
    QuickAction leftButtonAssistLongAction_;
    bool leftButtonAssistPreserveOriginal_ = false;
    quint64 leftButtonAssistKeySequence_ = 0;
    void refreshHookInstallation();
};
} // namespace ap
