#include "paneltrigger.h"
#include "automationtriggers.h"
#include "platform.h"
#include "circlemodel.h"
#include "quickcapture.h"
#include <QCursor>
#include <QGuiApplication>
#include <QMetaObject>
#include <QScopedValueRollback>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>
namespace ap {
namespace {
bool textCursorVisible()
{
    CURSORINFO info{};
    info.cbSize=sizeof(info);
    return GetCursorInfo(&info) && (info.flags & CURSOR_SHOWING)
        && info.hCursor==LoadCursorW(nullptr,MAKEINTRESOURCEW(32513)); // IDC_IBEAM
}
quint64 mouseMessageKey(WPARAM message, DWORD mouseData)
{
    const auto sideButton = message == WM_XBUTTONDOWN || message == WM_XBUTTONUP ? HIWORD(mouseData) : 0;
    return static_cast<quint64>(message) | (static_cast<quint64>(sideButton) << 32);
}

QString canonicalGuideKey(const QString& input)
{
    auto value = input.trimmed();
    if (value.compare(QStringLiteral("ctrl"), Qt::CaseInsensitive) == 0) return QStringLiteral("Ctrl");
    if (value.compare(QStringLiteral("alt"), Qt::CaseInsensitive) == 0) return QStringLiteral("Alt");
    if (value.compare(QStringLiteral("shift"), Qt::CaseInsensitive) == 0) return QStringLiteral("Shift");
    if (value.compare(QStringLiteral("win"), Qt::CaseInsensitive) == 0) return QStringLiteral("Win");
    return normalizeCircleTrigger(value);
}

bool keyPressed(const QString& input)
{
    const auto value = canonicalGuideKey(input);
    if (value.isEmpty()) return false;
    const auto parts = value.split('+', Qt::SkipEmptyParts);
    for (const auto& part : parts) {
        int key = 0;
        if (part.compare(QStringLiteral("Ctrl"), Qt::CaseInsensitive) == 0) key = VK_CONTROL;
        else if (part.compare(QStringLiteral("Alt"), Qt::CaseInsensitive) == 0) key = VK_MENU;
        else if (part.compare(QStringLiteral("Shift"), Qt::CaseInsensitive) == 0) key = VK_SHIFT;
        else if (part.compare(QStringLiteral("Win"), Qt::CaseInsensitive) == 0) key = VK_LWIN;
        else {
            for (unsigned int candidate = 1; candidate < 255; ++candidate) {
                if (circleVirtualKeyName(candidate).compare(part, Qt::CaseInsensitive) == 0) {
                    key = static_cast<int>(candidate);
                    break;
                }
            }
        }
        if (!key || !(GetAsyncKeyState(key) & 0x8000)) return false;
    }
    return true;
}
QString canonicalVirtualKeyName(DWORD vk)
{
    switch (vk) {
    case VK_LCONTROL: case VK_RCONTROL: case VK_CONTROL: return QStringLiteral("Ctrl");
    case VK_LSHIFT: case VK_RSHIFT: case VK_SHIFT: return QStringLiteral("Shift");
    case VK_LMENU: case VK_RMENU: case VK_MENU: return QStringLiteral("Alt");
    case VK_LWIN: case VK_RWIN: return QStringLiteral("Win");
    case VK_CAPITAL: return QStringLiteral("CapsLock");
    case VK_SPACE: return QStringLiteral("Space");
    case VK_TAB: return QStringLiteral("Tab");
    case VK_RETURN: return QStringLiteral("Enter");
    case VK_ESCAPE: return QStringLiteral("Esc");
    default: return circleVirtualKeyName(vk);
    }
}

QChar translateVirtualKeyToChar(DWORD vk, DWORD scanCode, DWORD targetThread)
{
    if ((GetAsyncKeyState(VK_CONTROL) | GetAsyncKeyState(VK_MENU)
         | GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN)) & 0x8000) return {};
    if (vk == VK_BACK) return QChar(QLatin1Char('\b'));
    if (vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT) return {};
    if ((GetAsyncKeyState(VK_SHIFT) & 0x8000) && (vk == VK_TAB || vk == VK_RETURN || vk == VK_SPACE)) return {};
    if (vk == VK_RETURN) return QChar(QLatin1Char('\n'));
    if (vk == VK_TAB) return QChar(QLatin1Char('\t'));
    if (vk == VK_SPACE) return QChar(QLatin1Char(' '));
    BYTE keyState[256]{};
    if (!GetKeyboardState(keyState)) return {};
    if (GetAsyncKeyState(VK_SHIFT) & 0x8000) keyState[VK_SHIFT] |= 0x80;
    wchar_t buf[4]{};
    const int n = ToUnicodeEx(vk, scanCode, keyState, buf, 4, 4, GetKeyboardLayout(targetThread));
    if (n == 1 && buf[0] >= 0x20 && buf[0] != 0x7F)
        return QChar(buf[0]);
    return {};
}
}
QString PanelTrigger::leftButtonAssistCommand(DWORD virtualKey)
{
    switch (virtualKey) {
    case 'C': return QStringLiteral("Ctrl+C");
    case 'X': return QStringLiteral("Ctrl+X");
    case 'V': return QStringLiteral("Ctrl+V");
    case 'A': return QStringLiteral("Ctrl+A");
    case 'S': return QStringLiteral("Search");
    case 'D': return QStringLiteral("Delete");
    case 'R': return QStringLiteral("Run");
    case 'B': return QStringLiteral("Ctrl+B");
    case 'Z': return QStringLiteral("Ctrl+Z");
    case 'I': return QStringLiteral("Ctrl+I");
    case 'U': return QStringLiteral("Ctrl+U");
    case VK_CAPITAL: return QStringLiteral("Enter");
    default: return {};
    }
}

QString PanelTrigger::leftButtonAssistMouseCommand(UINT message, DWORD mouseData)
{
    if (message == WM_RBUTTONDOWN) return QStringLiteral("CopyOrPaste");
    if (message == WM_XBUTTONDOWN && (HIWORD(mouseData) == XBUTTON1 || HIWORD(mouseData) == XBUTTON2))
        return QStringLiteral("Ctrl+V");
    return {};
}

int PanelTrigger::leftButtonAssistVirtualKey(const QString& key)
{
    const auto value = normalizeLeftButtonAssistKey(key);
    if (value.isEmpty()) return 0;
    if (value.compare(QStringLiteral("RightButton"), Qt::CaseInsensitive) == 0) return VK_RBUTTON;
    if (value.compare(QStringLiteral("X1"), Qt::CaseInsensitive) == 0) return VK_XBUTTON1;
    if (value.compare(QStringLiteral("X2"), Qt::CaseInsensitive) == 0) return VK_XBUTTON2;
    for (int candidate = 8; candidate < 255; ++candidate) {
        if (canonicalVirtualKeyName(candidate).compare(value, Qt::CaseInsensitive) == 0) return candidate;
    }
    return 0;
}

const LeftButtonAssistRule* PanelTrigger::leftButtonAssistRule(DWORD virtualKey, quintptr target) const
{
    const auto process = platform::processName(target);
    if (!leftButtonAssistProcessAllowed(target)) return nullptr;
    const LeftButtonAssistRule* global = nullptr;
    for (const auto& rule : leftButtonAssistRules_) {
        if (!rule.enabled || leftButtonAssistVirtualKey(rule.key) != static_cast<int>(virtualKey)) continue;
        if (rule.processFilter.trimmed().isEmpty()) { global = &rule; continue; }
        HotkeyBinding filter;
        filter.whitelist = rule.processFilter;
        filter.blacklist = leftButtonAssistExcludedProcesses_;
        if (hotkeyAllowed(filter, process)) return &rule;
    }
    return global;
}

bool PanelTrigger::leftButtonAssistProcessAllowed(quintptr target) const
{
    HotkeyBinding excluded;
    excluded.blacklist = leftButtonAssistExcludedProcesses_;
    return hotkeyAllowed(excluded, platform::processName(target));
}

void PanelTrigger::queueLeftButtonAssistAction(const QuickAction& action, quintptr target)
{
    leftButtonCommandTriggered_ = true;
    if (action.type == QuickActionType::None || action.type == QuickActionType::InheritGlobal) return;
    trackedKeyVk_ = 0;
    trackedKeyClean_ = false;
    const auto sequence = leftButtonSequence_;
    QMetaObject::invokeMethod(this, [this, action, target, sequence] {
        if (paused_ || !selectionAssistEnabled_ || sequence != leftButtonSequence_
            || !platform::isExternalWindow(target) || !platform::isForeground(target)) return;
        emit leftButtonAssistActionTriggered(action, target);
    }, Qt::QueuedConnection);
}

void PanelTrigger::queueLeftButtonAssist(const QString& command)
{
    leftButtonCommandTriggered_ = true;
    trackedKeyVk_ = 0;
    trackedKeyClean_ = false;
    const auto target = leftButtonTarget_;
    const auto sequence = leftButtonSequence_;
    QMetaObject::invokeMethod(this, [this, command, target, sequence] {
        if (paused_ || !selectionAssistEnabled_ || sequence != leftButtonSequence_
            || !platform::isExternalWindow(target) || !platform::isForeground(target)) return;
        emit leftButtonAssistTriggered(command, target);
    }, Qt::QueuedConnection);
}

PanelTrigger* PanelTrigger::instance_ = nullptr;
PanelTrigger::PanelTrigger(QObject* parent):QObject(parent)
{
    instance_=this;
    nativeInput_=QGuiApplication::platformName()=="windows";
    replayPanelMouse_=[](bool middle,bool released){
        if(QGuiApplication::platformName()!="windows")return false;
        INPUT events[2]{};
        events[0].type=events[1].type=INPUT_MOUSE;
        events[0].mi.dwFlags=middle?MOUSEEVENTF_MIDDLEDOWN:MOUSEEVENTF_RIGHTDOWN;
        events[1].mi.dwFlags=middle?MOUSEEVENTF_MIDDLEUP:MOUSEEVENTF_RIGHTUP;
        const UINT count=released?2u:1u;
        return SendInput(count,events,sizeof(INPUT))==count;
    };
    panelPressTimer_.setSingleShot(true);
    panelPressTimer_.setTimerType(Qt::PreciseTimer);
    connect(&panelPressTimer_,&QTimer::timeout,this,[this]{
        if(!deferredRelease_)return;
        resolvePanelPress(deferredRelease_==WM_MBUTTONUP || settings_.holdRightPanel,false);
    });
    leftButtonAssistTimer_.setSingleShot(true);
    connect(&leftButtonAssistTimer_, &QTimer::timeout, this, [this] {
        if (!leftButtonAssistKeyVk_ || !leftDragTracking_ || paused_ || !selectionAssistEnabled_
            || leftButtonAssistKeySequence_ != leftButtonSequence_
            || !platform::isForeground(leftButtonAssistKeyTarget_)) return;
        queueLeftButtonAssistAction(leftButtonAssistLongAction_, leftButtonAssistKeyTarget_);
    });
    advancedTimer_.setSingleShot(true);
    connect(&advancedTimer_, &QTimer::timeout, this, [this] {
        if (!advancedCaptured_ || !advancedCandidate_ || !advancedRule_.longPress) return;
        advancedArmed_ = true;
        advancedCandidate_ = false;
        advancedActive_ = true;
        const auto point = advancedAnchor_;
        const auto target = advancedTarget_;
        const auto surface = advancedSurface_;
        const auto profile = !advancedRule_.profileId.isEmpty()
            ? advancedRule_.profileId
            : gestureProfileResolver_ ? gestureProfileResolver_(target, surface) : QString();
        queueCircleEvent([this, point, target, surface, profile] {
            emit gestureStartedForProfile(point, target, surface, profile);
        });
    });
}
PanelTrigger::~PanelTrigger(){if(mouse_)UnhookWindowsHookEx(mouse_);if(keyboard_)UnhookWindowsHookEx(keyboard_);if(instance_==this)instance_=nullptr;}
bool PanelTrigger::advancedRuleMatches(const GestureTriggerRule& rule, const QString& button) const
{
    return rule.enabled && rule.mouseButton == button;
}
const GestureTriggerRule* PanelTrigger::advancedRuleFor(quintptr target, const QString& surface, const QString& button) const
{
    const auto profile = gestureProfileResolver_ ? gestureProfileResolver_(target, surface) : QString();
    for (const auto& rule : gestureSettings_.advancedRules) {
        if (!advancedRuleMatches(rule, button)) continue;
        if (!rule.profileId.isEmpty() && rule.profileId != profile) continue;
        if (rule.longPress || keyPressed(rule.guideKey)) return &rule;
    }
    return nullptr;
}
bool PanelTrigger::apply(const PanelSettings& settings,QString& error)
{
    return apply(settings,circleSettings_,gestureSettings_,error);
}
bool PanelTrigger::apply(const PanelSettings& settings,const CircleSettings& circle,QString& error)
{
    return apply(settings,circle,gestureSettings_,error);
}
bool PanelTrigger::apply(const PanelSettings& settings,const CircleSettings& circle,const GestureSettings& gesture,QString& error)
{
    if(circle.mouseButton!="none" && circle.mouseButton==gesture.mouseButton){
        error=QStringLiteral("轮盘菜单和鼠标手势不能使用同一个触发键。");return false;
    }
    freeCircle_={};
    cancelCircle(circleSequence_);finishGesture();circleSettings_=circle;gestureSettings_=gesture;
    if(settings!=settings_ || deferredRelease_){
        cancelPanelPress();
        panelReleaseKey_=0;
    }
    settings_=settings;leftButtonAssistRules_=settings.leftButtonAssistRules;
    leftButtonAssistExcludedProcesses_=settings.leftButtonAssistExcludedProcesses;
    leftButtonAssistRulesConfigured_=settings.leftButtonAssistRulesConfigured;ctrlCandidate_=false;ctrlKey_=0;
    const bool circleEnabled=circle.mouseButton!="none";
    const bool gestureEnabled=gesture.mouseButton!="none";
    const bool advancedEnabled=std::any_of(gesture.advancedRules.cbegin(),gesture.advancedRules.cend(),[](const GestureTriggerRule& rule){return rule.enabled;});
    const auto quickButton=normalizeQuickCaptureTrigger(settings.quickCaptureTrigger);
    const bool quickCaptureEnabled=settings.quickCaptureEnabled&&!quickButton.isEmpty()&&quickButton!="none";
    const bool needsMouse=settings.middleButton||settings.ctrlTap||quickCaptureEnabled||circleEnabled||gestureEnabled||advancedEnabled||circleCaptured_||gestureCaptured_||advancedCaptured_||middleCaptured_||quickCaptureCaptured_||!consumedMouseUps_.isEmpty()||selectionAssistEnabled_||(textFloatEnabled_ && QGuiApplication::platformName()=="windows")||
        settings.x1PanelTrigger||settings.x2PanelTrigger||settings.ctrlMiddlePanelTrigger||
        settings.holdMiddlePanel||settings.holdRightPanel||settings.dragRightPanel||settings.freeCirclePanel||
        settings.ctrlRightPanelTrigger||settings.wheelLeftPanelTrigger||edgeTriggerEnabled_||bool(textCommandHandler_);
    const bool needsKeyboard=settings.holdMiddlePanel||settings.holdRightPanel||settings.dragRightPanel||settings.ctrlTap||circleEnabled||gestureEnabled||advancedEnabled||!consumedKeys_.isEmpty()||globalKbEnabled_||bool(textCommandHandler_)||selectionAssistEnabled_;
    if(needsMouse && !mouse_)mouse_=SetWindowsHookExW(WH_MOUSE_LL,mouseProc,GetModuleHandleW(nullptr),0);
    if(needsKeyboard && !keyboard_)keyboard_=SetWindowsHookExW(WH_KEYBOARD_LL,keyboardProc,GetModuleHandleW(nullptr),0);
    if(!needsMouse && mouse_){UnhookWindowsHookEx(mouse_);mouse_=nullptr;}
    if(!needsKeyboard && keyboard_){UnhookWindowsHookEx(keyboard_);keyboard_=nullptr;}
    if((needsMouse&&!mouse_) || (needsKeyboard&&!keyboard_)){
        error=QStringLiteral("鼠标/键盘触发安装失败（Windows %1）。").arg(GetLastError());return false;
    }
    error.clear();return true;
}
void PanelTrigger::refreshHookInstallation()
{
    QString ignored;
    apply(settings_, circleSettings_, gestureSettings_, ignored);
}
void PanelTrigger::setGlobalKeyboardTriggersEnabled(bool enabled)
{
    if (globalKbEnabled_ == enabled) return;
    globalKbEnabled_ = enabled;
    refreshHookInstallation();
}
void PanelTrigger::setTextCommandHandler(std::function<bool(QChar, const QString&, quintptr, quintptr)> handler)
{
    const bool installationChanged = bool(handler) != bool(textCommandHandler_);
    textCommandHandler_ = std::move(handler);
    if (installationChanged) refreshHookInstallation();
}
bool PanelTrigger::matchesTextFloat(TextFloatMode mode,bool before,bool after,bool doubleClick,double distance)
{
    if(mode==TextFloatMode::Always)return true;
    if(mode==TextFloatMode::Editing)return after;
    return (before || after) && (doubleClick || distance>=15.0);
}
bool PanelTrigger::setTextFloatEnabled(bool enabled,QString& error)
{
    if(enabled==textFloatEnabled_)return true;
    textFloatEnabled_=enabled;
    previousTextWindow_=0;
    if(!selectionAssistEnabled_)leftDragTracking_=false;
    if(apply(settings_,circleSettings_,gestureSettings_,error))return true;
    textFloatEnabled_=!enabled;
    refreshHookInstallation();
    return false;
}
void PanelTrigger::setSelectionAssistEnabled(bool enabled)
{
    if (selectionAssistEnabled_ == enabled) return;
    selectionAssistEnabled_ = enabled;
    if (!enabled) {
        leftButtonAssistTimer_.stop();
        leftButtonAssistKeyVk_ = 0;
        leftDragTracking_ = false;
        leftButtonTarget_ = 0;
        leftButtonCommandTriggered_ = false;
        ++leftButtonSequence_;
    }
    refreshHookInstallation();
}
bool PanelTrigger::matchesPanelChord(WPARAM message,bool ctrl) const
{
    return ctrl && ((message==WM_MBUTTONDOWN && settings_.ctrlMiddlePanelTrigger)
                 || (message==WM_RBUTTONDOWN && settings_.ctrlRightPanelTrigger));
}
void PanelTrigger::setEdgeTriggerEnabled(bool enabled)
{
    if (edgeTriggerEnabled_ == enabled) return;
    edgeTriggerEnabled_ = enabled;
    refreshHookInstallation();
}
void PanelTrigger::finishCircle()
{
    cancelCircle(deliveringCircleSequence_ ? deliveringCircleSequence_ : circleSequence_);
}
void PanelTrigger::finishGesture()
{
    advancedTimer_.stop();
    gestureCaptured_=false;gestureCandidate_=false;gestureActive_=false;gesturePoints_.clear();
    advancedCaptured_=false;advancedCandidate_=false;advancedActive_=false;advancedArmed_=false;capturedAdvancedButton_.clear();
}
void PanelTrigger::cancelCircle(quint64 sequence)
{
    cancelledCircleThrough_=std::max(cancelledCircleThrough_,sequence);
    if(sequence!=circleSequence_)return;
    ++circleSequence_;
    circleCandidate_=false;
    circleActive_=false;
    const QScopedValueRollback<quint64> delivering(deliveringCircleSequence_,sequence);
    emit circleCancelled();
    if(gestureActive_||gestureCandidate_||advancedActive_||advancedCandidate_) { finishGesture(); emit gestureCancelled(); }
}
void PanelTrigger::queueCircleEvent(std::function<void()> event)
{
    const auto sequence=circleSequence_;
    QMetaObject::invokeMethod(this,[this,sequence,event=std::move(event)]{
        if(sequence<=cancelledCircleThrough_)return;
        const QScopedValueRollback<quint64> delivering(deliveringCircleSequence_,sequence);
        event();
    },Qt::QueuedConnection);
}
void PanelTrigger::resetKeyboardState()
{
    ++keyboardGeneration_;
    trackedKeyVk_ = ctrlKey_ = 0;
    trackedKeyDownMs_ = ctrlTime_ = 0;
    trackedKeyClean_ = ctrlCandidate_ = false;
    consumedKeys_.clear();
    leftButtonAssistTimer_.stop();
    leftButtonAssistKeyVk_ = 0;
    leftButtonAssistKeyTarget_ = 0;
    leftButtonAssistLongAction_ = {};
    leftButtonAssistPreserveOriginal_ = false;
    ++leftButtonSequence_;
    if (textCommandHandler_) textCommandHandler_({}, {}, 0, 0);
}

void PanelTrigger::setApplicationBlocked(bool blocked)
{
    if(applicationBlocked_==blocked)return;
    applicationBlocked_=blocked;
    freeCircle_.interrupt(GetTickCount64());
    cancelPanelPress();
    panelReleaseKey_=0;
    ctrlCandidate_=false;
    ctrlKey_=0;
    if(settings_.blockExtendedHotkeys){
        trackedKeyVk_=0;
        trackedKeyClean_=false;
        ++keyboardGeneration_;
    }
}

void PanelTrigger::setPaused(bool paused)
{
    if(paused){freeCircle_.interrupt(GetTickCount64());cancelPanelPress();panelReleaseKey_=0;}
    paused_=paused;ctrlCandidate_=false;ctrlKey_=0;
    if (paused) {
        previousTextWindow_=0;
        leftButtonAssistTimer_.stop();
        leftButtonAssistKeyVk_ = 0;
        leftDragTracking_ = false;
        leftButtonTarget_ = 0;
        leftButtonCommandTriggered_ = false;
        ++leftButtonSequence_;
    }
    if (textCommandHandler_) textCommandHandler_({}, {}, 0, 0);
    if(paused)cancelCircle(circleSequence_);
}
void PanelTrigger::FreeCircle::interrupt(ULONGLONG now)
{
    points.clear();
    last=now;
    waitForPause=true;
}

bool PanelTrigger::FreeCircle::move(QPoint point,ULONGLONG now)
{
    if(now-last>=180){
        points.clear();
        waitForPause=false;
    }
    last=now;
    if(waitForPause)return false;
    if(points.isEmpty()){
        low=high=point;
        first=now;
        length=0;
        points.append(point);
        return false;
    }
    const auto delta=point-points.constLast();
    const double step=std::hypot(delta.x(),delta.y());
    if(step<3)return false;
    length+=step;
    low=QPoint(std::min(low.x(),point.x()),std::min(low.y(),point.y()));
    high=QPoint(std::max(high.x(),point.x()),std::max(high.y(),point.y()));
    const int width=high.x()-low.x(),height=high.y()-low.y();
    const int diameter=std::max(width,height);
    if(now-first>1800 || diameter>400 || points.size()>=512 || length>1520){
        interrupt(now);
        return false;
    }
    points.append(point);
    // Avoid the angular pass on open paths and linear motion.
    const auto gap=point-points.constFirst();
    if(diameter<50 || std::min(width,height)<diameter*0.70 || points.size()<12 ||
       length<2.4*diameter || length>3.8*diameter || std::hypot(gap.x(),gap.y())>diameter*0.18)return false;
    const QPointF center=(QPointF(low)+QPointF(high))*0.5;
    const double radius=(width+height)*0.25;
    double rotation=0,travel=0,squaredError=0;
    QPointF prior;
    for(const auto& sample:std::as_const(points)){
        const auto vector=QPointF(sample)-center;
        const auto error=std::hypot(vector.x(),vector.y())/radius-1.0;
        if(std::abs(error)>0.38)return false;
        squaredError+=error*error;
        if(!prior.isNull()){
            const double turn=std::atan2(prior.x()*vector.y()-prior.y()*vector.x(),QPointF::dotProduct(prior,vector));
            if(std::abs(turn)>0.95)return false;
            rotation+=turn;
            travel+=std::abs(turn);
        }
        prior=vector;
    }
    if(std::abs(rotation)<1.87*std::numbers::pi || travel>std::abs(rotation)*1.18 ||
       squaredError>0.025*points.size())return false;
    interrupt(now);
    return true;
}

bool PanelTrigger::startPanelPress(WPARAM message,POINT point)
{
    const bool middle=message==WM_MBUTTONDOWN && settings_.holdMiddlePanel;
    const bool right=message==WM_RBUTTONDOWN && (settings_.holdRightPanel || settings_.dragRightPanel);
    if(!middle && !right)return false;
    const auto window=reinterpret_cast<quintptr>(GetAncestor(WindowFromPoint(point),GA_ROOT));
    if(window && ((panelWindow_ && window==panelWindow_()) || (searchWindow_ && window==searchWindow_())))return false;
    deferredRelease_=middle?WM_MBUTTONUP:WM_RBUTTONUP;
    deferredOrigin_=deferredPoint_=point;
    deferredTime_=GetTickCount64();
    deferredWindow_=window;
    deferredForeground_=platform::foregroundWindow();
    panelPressTimer_.start(settings_.triggerHoldMs);
    return true;
}

bool PanelTrigger::panelPressTargetCurrent() const
{
    if(QGuiApplication::platformName()!="windows")return true;
    return deferredForeground_==platform::foregroundWindow() && deferredWindow_ &&
        deferredWindow_==reinterpret_cast<quintptr>(GetAncestor(WindowFromPoint(deferredPoint_),GA_ROOT));
}

void PanelTrigger::cancelPanelPress()
{
    if(!deferredRelease_)return;
    panelPressTimer_.stop();
    consumedMouseUps_.insert(mouseMessageKey(deferredRelease_,0));
    deferredRelease_=0;
}

void PanelTrigger::resolvePanelPress(bool open,bool released)
{
    const auto release=deferredRelease_;
    if(!release)return;
    deferredRelease_=0;
    panelPressTimer_.stop();
    const auto key=mouseMessageKey(release,0);
    const bool valid=!paused_ && !applicationBlocked_ && panelPressTargetCurrent();
    if(valid && !open){
        // On drag fallback restore only the down event. The physical up then passes through.
        if(replayPanelMouse_(release==WM_MBUTTONUP,released))return;
    }
    if(!released)consumedMouseUps_.insert(key);
    if(valid && open)activate(true,deferredPoint_,released?0:key);
}

bool PanelTrigger::trackPanelPress(WPARAM message,POINT point)
{
    if(!deferredRelease_)return false;
    const bool released=message==deferredRelease_;
    if(!released && message!=WM_MOUSEMOVE){
        resolvePanelPress(false,false);
        return false;
    }
    deferredPoint_=point;
    const bool right=deferredRelease_==WM_RBUTTONUP;
    const bool hold=right?settings_.holdRightPanel:settings_.holdMiddlePanel;
    const bool elapsed=GetTickCount64()-deferredTime_>=static_cast<ULONGLONG>(settings_.triggerHoldMs);
    const auto distance=std::hypot(point.x-deferredOrigin_.x,point.y-deferredOrigin_.y);
    if(elapsed)resolvePanelPress(hold,released);
    else if(released)resolvePanelPress(false,true);
    else if(distance>=settings_.triggerDistance)resolvePanelPress(right && settings_.dragRightPanel,false);
    return released;
}

void PanelTrigger::activate(bool mouse,POINT point,quint64 releaseKey)
{
    panelReleaseKey_=mouse && settings_.runOnPanelRelease ? releaseKey : 0;
    panelOrigin_=point;
    const auto press=panelReleaseKey_ ? ++panelPress_ : quint64(0);
    const auto target=platform::foregroundWindow();
    QString surface;
    if(mouse){const auto window=GetAncestor(WindowFromPoint(point),GA_ROOT);surface=platform::windowSurface(reinterpret_cast<quintptr>(window));}
    QMetaObject::invokeMethod(this,[this,mouse,target,surface,press]{
        if(!paused_ && !applicationBlocked_)emit activated(mouse,target,surface,press);
    },Qt::QueuedConnection);
}

void PanelTrigger::releasePanelButton(quint64 releaseKey,POINT point)
{
    if(!panelReleaseKey_ || releaseKey!=panelReleaseKey_)return;
    panelReleaseKey_=0;
    if(paused_ || !settings_.runOnPanelRelease)return;
    // A click can land over a tile when the panel is clamped to a screen edge.
    if(std::hypot(point.x-panelOrigin_.x,point.y-panelOrigin_.y)<4)return;
    const auto press=panelPress_;
    QMetaObject::invokeMethod(this,[this,press,point]{
        if(!paused_ && !applicationBlocked_ && settings_.runOnPanelRelease && press==panelPress_)
            emit panelButtonReleased(press,QPoint(point.x,point.y));
    },Qt::QueuedConnection);
}
LRESULT CALLBACK PanelTrigger::mouseProc(int code,WPARAM message,LPARAM raw)
{
    auto* self=instance_;const auto* data=reinterpret_cast<MSLLHOOKSTRUCT*>(raw);
    if(code==HC_ACTION && self && !(data->flags&LLMHF_INJECTED)){
        self->ctrlCandidate_=false;
        if(self->settings_.freeCirclePanel && message!=WM_MOUSEMOVE)self->freeCircle_.interrupt(GetTickCount64());
        if (self->textCommandHandler_ && (message == WM_LBUTTONDOWN || message == WM_MBUTTONDOWN
            || message == WM_RBUTTONDOWN || message == WM_XBUTTONDOWN))
            self->textCommandHandler_({}, {}, 0, 0);
        const auto key=mouseMessageKey(message,data->mouseData);
        if(self->deferredRelease_){
            if(self->trackPanelPress(message,data->pt))return 1;
            if(message==WM_MOUSEMOVE)return CallNextHookEx(nullptr,code,message,raw);
        }
        if(self->consumedMouseUps_.remove(key)){
            self->releasePanelButton(key,data->pt);
            return 1;
        }
        if(message==WM_MBUTTONUP && self->middleCaptured_){
            self->middleCaptured_=false;
            self->releasePanelButton(key,data->pt);
            return 1;
        }
        if(message==WM_LBUTTONDOWN || message==WM_RBUTTONDOWN || message==WM_MBUTTONDOWN || message==WM_XBUTTONDOWN)
            self->panelReleaseKey_=0;
        // Let Qt handle presses in the diagnostic area before any global trigger can consume them.
        const bool press=message==WM_LBUTTONDOWN || message==WM_RBUTTONDOWN || message==WM_MBUTTONDOWN ||
                         message==WM_XBUTTONDOWN || message==WM_MOUSEWHEEL || message==WM_MOUSEHWHEEL;
        if(press && self->mouseTestArea_ && self->mouseTestArea_(data->pt))
            return CallNextHookEx(nullptr,code,message,raw);
        // Reserve desktop action gestures for the controls under the pointer.
        if(message==WM_MBUTTONDOWN || message==WM_RBUTTONDOWN ||
           (message==WM_LBUTTONDOWN && (GetAsyncKeyState(VK_MENU)&0x8000))){
            const auto native=reinterpret_cast<quintptr>(GetAncestor(WindowFromPoint(data->pt),GA_ROOT));
            if(native && ((self->floatingWindow_ && self->floatingWindow_(native)) ||
                          (self->panelWindow_ && native==self->panelWindow_())))
                return CallNextHookEx(nullptr,code,message,raw);
        }
        if (message == WM_MBUTTONDOWN && self->searchWindow_) {
            const auto search = self->searchWindow_();
            if (search && reinterpret_cast<quintptr>(GetAncestor(WindowFromPoint(data->pt),GA_ROOT)) == search)
                return CallNextHookEx(nullptr,code,message,raw);
        }
        const auto quickButton=normalizeQuickCaptureTrigger(self->settings_.quickCaptureTrigger);
        const auto quickX=quickButton=="x1"?XBUTTON1:XBUTTON2;
        const bool quickDown=(quickButton=="middle"&&message==WM_MBUTTONDOWN)||(quickButton=="right"&&message==WM_RBUTTONDOWN)
            ||((quickButton=="x1"||quickButton=="x2")&&message==WM_XBUTTONDOWN&&HIWORD(data->mouseData)==quickX);
        const bool quickUp=(self->quickCaptureButton_=="middle"&&message==WM_MBUTTONUP)||(self->quickCaptureButton_=="right"&&message==WM_RBUTTONUP)
            ||((self->quickCaptureButton_=="x1"||self->quickCaptureButton_=="x2")&&message==WM_XBUTTONUP&&HIWORD(data->mouseData)==(self->quickCaptureButton_=="x1"?XBUTTON1:XBUTTON2));
        if(quickUp&&self->quickCaptureCaptured_){
            const auto target=self->quickCaptureTarget_;
            self->quickCaptureCaptured_=false;self->quickCaptureButton_.clear();self->quickCaptureTarget_=0;
            // Always pair a consumed press with its release, even when capture has since been disabled.
            if(!self->paused_&&self->settings_.quickCaptureEnabled){
                self->queueCircleEvent([self,target]{
                    if(!self->paused_&&self->settings_.quickCaptureEnabled)emit self->quickCaptureRequested(target);
                });
            }
            return 1;
        }
        if(!self->paused_&&self->settings_.quickCaptureEnabled&&!self->quickCaptureCaptured_&&quickDown&&
           (self->settings_.quickCaptureAdornKey.isEmpty()||keyPressed(self->settings_.quickCaptureAdornKey))){
            self->quickCaptureCaptured_=true;self->quickCaptureButton_=quickButton;
            self->quickCaptureTarget_=platform::foregroundWindow();
            return 1;
        }
        if (!self->paused_ && self->selectionAssistEnabled_ && self->leftDragTracking_
            && platform::modifiersReleased()) {
            const DWORD virtualKey = message == WM_RBUTTONDOWN ? VK_RBUTTON
                : (message == WM_XBUTTONDOWN && HIWORD(data->mouseData) == XBUTTON1 ? VK_XBUTTON1
                : (message == WM_XBUTTONDOWN && HIWORD(data->mouseData) == XBUTTON2 ? VK_XBUTTON2 : 0));
            const auto target = self->leftButtonTarget_;
            if (virtualKey && platform::isExternalWindow(target) && platform::isForeground(target)) {
                if (const auto* rule = self->leftButtonAssistRule(virtualKey, target)) {
                    self->queueLeftButtonAssistAction(rule->pressAction, target);
                    if (!rule->preserveOriginal) {
                        const auto release = virtualKey == VK_RBUTTON ? WM_RBUTTONUP : WM_XBUTTONUP;
                        self->consumedMouseUps_.insert(mouseMessageKey(release, data->mouseData));
                        return 1;
                    }
                } else if (self->leftButtonAssistProcessAllowed(target)) {
                    const auto command = self->leftButtonAssistRulesConfigured_ ? QString() : leftButtonAssistMouseCommand(message, data->mouseData);
                    if (!command.isEmpty()) {
                        self->queueLeftButtonAssist(command);
                        const auto release = virtualKey == VK_RBUTTON ? WM_RBUTTONUP : WM_XBUTTONUP;
                        self->consumedMouseUps_.insert(mouseMessageKey(release, data->mouseData));
                        return 1;
                    }
                }
            }
        }
        const auto button=self->circleSettings_.mouseButton;
        const auto gestureButton=self->gestureSettings_.mouseButton;
        const auto messageButton = [&]() -> QString {
            if (message == WM_MBUTTONDOWN || message == WM_MBUTTONUP) return QStringLiteral("middle");
            if (message == WM_RBUTTONDOWN || message == WM_RBUTTONUP) return QStringLiteral("right");
            if (message == WM_XBUTTONDOWN || message == WM_XBUTTONUP)
                return HIWORD(data->mouseData) == XBUTTON1 ? QStringLiteral("x1") : QStringLiteral("x2");
            return {};
        }();
        const bool isX=(button=="x1"&&HIWORD(data->mouseData)==XBUTTON1)||(button=="x2"&&HIWORD(data->mouseData)==XBUTTON2);
        const bool down=(button=="middle"&&message==WM_MBUTTONDOWN)||(button=="right"&&message==WM_RBUTTONDOWN)||(isX&&message==WM_XBUTTONDOWN);
        const auto capturedButton=self->capturedCircleButton_;
        const bool capturedX=(capturedButton=="x1"&&HIWORD(data->mouseData)==XBUTTON1)||(capturedButton=="x2"&&HIWORD(data->mouseData)==XBUTTON2);
        const bool up=(capturedButton=="middle"&&message==WM_MBUTTONUP)||(capturedButton=="right"&&message==WM_RBUTTONUP)||(capturedX&&message==WM_XBUTTONUP);
        if(up&&self->circleCaptured_){
            self->circleCaptured_=false;
            self->capturedCircleButton_.clear();
            const bool candidate=self->circleCandidate_;
            self->circleCandidate_=false;
            if(self->circleActive_){
                self->circleActive_=false;
                const bool menu=(GetAsyncKeyState(VK_LSHIFT)&0x8000)!=0;
                const bool debug=(GetAsyncKeyState(VK_RSHIFT)&0x8000)!=0;
                const auto point=QCursor::pos();
                self->queueCircleEvent([self,point,menu,debug]{emit self->circleReleased(point,menu&&!debug,debug);});
            }else if(candidate){
                INPUT inputs[2]{};inputs[0].type=INPUT_MOUSE;inputs[1].type=INPUT_MOUSE;
                if(capturedButton=="middle"){inputs[0].mi.dwFlags=MOUSEEVENTF_MIDDLEDOWN;inputs[1].mi.dwFlags=MOUSEEVENTF_MIDDLEUP;}
                else if(capturedButton=="right"){inputs[0].mi.dwFlags=MOUSEEVENTF_RIGHTDOWN;inputs[1].mi.dwFlags=MOUSEEVENTF_RIGHTUP;}
                else {inputs[0].mi.dwFlags=MOUSEEVENTF_XDOWN;inputs[1].mi.dwFlags=MOUSEEVENTF_XUP;inputs[0].mi.mouseData=inputs[1].mi.mouseData= capturedButton=="x1"?XBUTTON1:XBUTTON2;}
                SendInput(2,inputs,sizeof(INPUT));
            }
            return 1;
        }
        const auto capturedAdvancedButton=self->capturedAdvancedButton_;
        const bool capturedAdvancedX=(capturedAdvancedButton=="x1"&&HIWORD(data->mouseData)==XBUTTON1)
            ||(capturedAdvancedButton=="x2"&&HIWORD(data->mouseData)==XBUTTON2);
        const bool advancedUp=(capturedAdvancedButton=="middle"&&message==WM_MBUTTONUP)
            ||(capturedAdvancedButton=="right"&&message==WM_RBUTTONUP)
            ||(capturedAdvancedX&&message==WM_XBUTTONUP);
        if (advancedUp && self->advancedCaptured_) {
            self->advancedCaptured_=false;
            self->capturedAdvancedButton_.clear();
            self->advancedTimer_.stop();
            const bool active=self->advancedActive_;
            self->advancedCandidate_=false;
            self->advancedActive_=false;
            self->advancedArmed_=false;
            if (active) {
                self->queueCircleEvent([self] { emit self->gestureReleased(); });
            } else {
                INPUT inputs[2]{}; inputs[0].type=INPUT_MOUSE; inputs[1].type=INPUT_MOUSE;
                if (capturedAdvancedButton=="middle") {
                    inputs[0].mi.dwFlags=MOUSEEVENTF_MIDDLEDOWN; inputs[1].mi.dwFlags=MOUSEEVENTF_MIDDLEUP;
                } else if (capturedAdvancedButton=="right") {
                    inputs[0].mi.dwFlags=MOUSEEVENTF_RIGHTDOWN; inputs[1].mi.dwFlags=MOUSEEVENTF_RIGHTUP;
                } else {
                    inputs[0].mi.dwFlags=MOUSEEVENTF_XDOWN; inputs[1].mi.dwFlags=MOUSEEVENTF_XUP;
                    inputs[0].mi.mouseData=inputs[1].mi.mouseData=capturedAdvancedButton=="x1"?XBUTTON1:XBUTTON2;
                }
                SendInput(2,inputs,sizeof(INPUT));
            }
            return 1;
        }
        const auto capturedGestureButton=self->capturedGestureButton_;
        const bool gestureX=(capturedGestureButton=="x1"&&HIWORD(data->mouseData)==XBUTTON1)||(capturedGestureButton=="x2"&&HIWORD(data->mouseData)==XBUTTON2);
        const bool gestureUp=(capturedGestureButton=="middle"&&message==WM_MBUTTONUP)||(capturedGestureButton=="right"&&message==WM_RBUTTONUP)||(gestureX&&message==WM_XBUTTONUP);
        if(gestureUp&&self->gestureCaptured_){
            self->gestureCaptured_=false;self->capturedGestureButton_.clear();
            if(self->gestureActive_){self->gestureActive_=false;self->queueCircleEvent([self]{emit self->gestureReleased();});}
            else if(self->gestureCandidate_)self->gestureCandidate_=false;
            return 1;
        }
        if(self->circleActive_){
            if(message==WM_MOUSEMOVE&&self->moveQueuedSequence_!=self->circleSequence_){
                const auto sequence=self->circleSequence_;
                self->moveQueuedSequence_=sequence;
                self->queueCircleEvent([self,sequence]{
                    if(self->moveQueuedSequence_==sequence)self->moveQueuedSequence_=0;
                    emit self->circleMoved(QCursor::pos());
                });
            }
            QString input;
            WPARAM release=0;
            if(message==WM_LBUTTONDOWN){input="LeftButton";release=WM_LBUTTONUP;}
            else if(message==WM_RBUTTONDOWN){input="RightButton";release=WM_RBUTTONUP;}
            else if(message==WM_MBUTTONDOWN){input="MiddleButton";release=WM_MBUTTONUP;}
            else if(message==WM_XBUTTONDOWN){input=HIWORD(data->mouseData)==XBUTTON1?"X1":"X2";release=WM_XBUTTONUP;}
            else if(message==WM_MOUSEWHEEL)input=static_cast<short>(HIWORD(data->mouseData))>0?"WheelUp":"WheelDown";
            else if(message==WM_MOUSEHWHEEL)input=static_cast<short>(HIWORD(data->mouseData))>0?"WheelRight":"WheelLeft";
            if(!input.isEmpty()){
                if(release)self->consumedMouseUps_.insert(mouseMessageKey(release,data->mouseData));
                self->queueCircleEvent([self,input]{emit self->circleInput(input);});
                return 1;
            }
        }
        if(self->gestureActive_ || self->advancedActive_){
            if(message==WM_MOUSEMOVE&&self->gestureMoveQueuedSequence_!=self->circleSequence_){
                const auto sequence=self->circleSequence_;self->gestureMoveQueuedSequence_=sequence;
                self->gesturePoints_.append(QPoint(data->pt.x,data->pt.y));
                self->queueCircleEvent([self,sequence]{if(self->gestureMoveQueuedSequence_==sequence)self->gestureMoveQueuedSequence_=0;emit self->gestureMoved(QCursor::pos());});
            }
            QString input;WPARAM release=0;
            if(message==WM_LBUTTONDOWN){input="LeftButton";release=WM_LBUTTONUP;}
            else if(message==WM_RBUTTONDOWN){input="RightButton";release=WM_RBUTTONUP;}
            else if(message==WM_MBUTTONDOWN){input="MiddleButton";release=WM_MBUTTONUP;}
            else if(message==WM_XBUTTONDOWN){input=HIWORD(data->mouseData)==XBUTTON1?"X1":"X2";release=WM_XBUTTONUP;}
            else if(message==WM_MOUSEWHEEL)input=static_cast<short>(HIWORD(data->mouseData))>0?"WheelUp":"WheelDown";
            else if(message==WM_MOUSEHWHEEL)input=static_cast<short>(HIWORD(data->mouseData))>0?"WheelRight":"WheelLeft";
            if(!input.isEmpty()){
                if(release)self->consumedMouseUps_.insert(mouseMessageKey(release,data->mouseData));
                self->queueCircleEvent([self,input]{emit self->gestureInput(input);});return 1;
            }
        }
        if(message==WM_MOUSEMOVE&&self->circleCandidate_){
            const auto distance=std::hypot(data->pt.x-self->circleOrigin_.x,data->pt.y-self->circleOrigin_.y);
            if(distance>=self->settings_.triggerDistance && GetTickCount64()-self->circleTime_<static_cast<ULONGLONG>(self->settings_.triggerHoldMs)){
                self->circleCandidate_=false;self->circleActive_=true;
                const auto point=self->circleAnchor_;
                const auto target=self->circleTarget_;
                const auto surface=self->circleSurface_;
                self->queueCircleEvent([self,point,target,surface]{
                    emit self->circleStarted(point,target,surface);
                });
            }
        }
        if(message==WM_MOUSEMOVE&&self->advancedCandidate_){
            const auto distance=std::hypot(data->pt.x-self->advancedOrigin_.x,data->pt.y-self->advancedOrigin_.y);
            const bool guideHeld=!self->advancedRule_.longPress && keyPressed(self->advancedRule_.guideKey);
            if(distance>=self->settings_.triggerDistance && ((self->advancedRule_.longPress && self->advancedArmed_) || guideHeld)) {
                self->advancedCandidate_=false; self->advancedActive_=true;
                self->advancedArmed_=true;
                const auto point=self->advancedAnchor_; const auto target=self->advancedTarget_; const auto surface=self->advancedSurface_;
                const auto profile=!self->advancedRule_.profileId.isEmpty()
                    ? self->advancedRule_.profileId
                    : self->gestureProfileResolver_ ? self->gestureProfileResolver_(target,surface) : QString();
                self->queueCircleEvent([self,point,target,surface,profile]{ emit self->gestureStartedForProfile(point,target,surface,profile); });
            }
        }
        if(message==WM_MOUSEMOVE&&self->gestureCandidate_){
            const auto distance=std::hypot(data->pt.x-self->gestureOrigin_.x,data->pt.y-self->gestureOrigin_.y);
            if(distance>=self->settings_.triggerDistance && GetTickCount64()-self->gestureTime_<static_cast<ULONGLONG>(self->settings_.triggerHoldMs)){
                self->gestureCandidate_=false;self->gestureActive_=true;self->gesturePoints_.clear();self->gesturePoints_.append(self->gestureAnchor_);self->gesturePoints_.append(QPoint(data->pt.x,data->pt.y));
                const auto point=self->gestureAnchor_;const auto target=self->gestureTarget_;const auto surface=self->gestureSurface_;
                self->queueCircleEvent([self,point,target,surface]{emit self->gestureStarted(point,target,surface);});
            }
        }
        // Existing presses must keep their release even after the foreground application changes.
        if(self->applicationBlocked_ && (message==WM_MBUTTONDOWN || message==WM_XBUTTONDOWN ||
            message==WM_RBUTTONDOWN || message==WM_MOUSEHWHEEL))
            return CallNextHookEx(nullptr,code,message,raw);
        const bool messageButtonDown = message == WM_MBUTTONDOWN || message == WM_RBUTTONDOWN || message == WM_XBUTTONDOWN;
        if(!self->paused_ && !self->circleCaptured_ && !self->gestureCaptured_ && !self->advancedCaptured_){
            const bool wheelLeft=self->settings_.wheelLeftPanelTrigger && message==WM_MOUSEHWHEEL
                && static_cast<short>(HIWORD(data->mouseData))<0;
            const bool chord=(message==WM_MBUTTONDOWN || message==WM_RBUTTONDOWN)
                && self->matchesPanelChord(message,(GetAsyncKeyState(VK_CONTROL)&0x8000)!=0);
            if(wheelLeft || chord){
                const auto panel=self->panelWindow_?self->panelWindow_():0;
                if(panel && reinterpret_cast<quintptr>(GetAncestor(WindowFromPoint(data->pt),GA_ROOT))==panel)
                    return CallNextHookEx(nullptr,code,message,raw);
                const auto release=chord ? mouseMessageKey(
                    message==WM_MBUTTONDOWN?WM_MBUTTONUP:WM_RBUTTONUP,data->mouseData) : quint64(0);
                if(release)self->consumedMouseUps_.insert(release);
                self->activate(true,data->pt,release);
                return 1;
            }
        }
        if(!self->paused_ && messageButtonDown && messageButton != button && !self->circleCaptured_
            && !self->gestureCaptured_ && !self->advancedCaptured_) {
            const auto target=platform::foregroundWindow();
            const auto window=GetAncestor(WindowFromPoint(data->pt),GA_ROOT);
            const auto surface=platform::windowSurface(reinterpret_cast<quintptr>(window));
            if (const auto* rule=self->advancedRuleFor(target,surface,messageButton)) {
                {
                    ++self->circleSequence_;
                    self->advancedCaptured_=true; self->advancedCandidate_=true; self->advancedActive_=false; self->advancedArmed_=false;
                    self->advancedRule_=*rule; self->capturedAdvancedButton_=messageButton; self->advancedOrigin_=data->pt;
                    self->advancedAnchor_=QCursor::pos(); self->advancedTime_=GetTickCount64(); self->advancedTarget_=target; self->advancedSurface_=surface;
                    if (rule->longPress) self->advancedTimer_.start(rule->longPressMs);
                    return 1;
                }
            }
        }
        if(!self->paused_&&down&&!self->circleCaptured_){
            const auto target=platform::foregroundWindow();
            const auto window=GetAncestor(WindowFromPoint(data->pt),GA_ROOT);
            const auto surface=platform::windowSurface(reinterpret_cast<quintptr>(window));
            if(!self->circleEligible_||self->circleEligible_(target,surface)){
                ++self->circleSequence_;
                self->circleCaptured_=true;self->capturedCircleButton_=button;self->circleCandidate_=true;self->circleOrigin_=data->pt;
                self->circleAnchor_=QCursor::pos();
                self->circleTime_=GetTickCount64();self->circleTarget_=target;self->circleSurface_=surface;return 1;
            }
        }
        const bool gestureDown=(gestureButton=="middle"&&message==WM_MBUTTONDOWN)||(gestureButton=="right"&&message==WM_RBUTTONDOWN)
            ||(gestureButton=="x1"&&HIWORD(data->mouseData)==XBUTTON1&&message==WM_XBUTTONDOWN)
            ||(gestureButton=="x2"&&HIWORD(data->mouseData)==XBUTTON2&&message==WM_XBUTTONDOWN);
        if(!self->paused_&&gestureDown&&!self->gestureCaptured_){
            const auto target=platform::foregroundWindow();const auto window=GetAncestor(WindowFromPoint(data->pt),GA_ROOT);const auto surface=platform::windowSurface(reinterpret_cast<quintptr>(window));
            if(!self->gestureEligible_||self->gestureEligible_(target,surface)){
                ++self->circleSequence_;self->gestureCaptured_=true;self->capturedGestureButton_=gestureButton;self->gestureCandidate_=true;self->gestureOrigin_=data->pt;self->gestureAnchor_=QCursor::pos();self->gestureTime_=GetTickCount64();self->gestureTarget_=target;self->gestureSurface_=surface;return 1;
            }
        }
        if(!self->paused_ && messageButtonDown && !self->circleCaptured_ && !self->gestureCaptured_
            && !self->advancedCaptured_ && !self->quickCaptureCaptured_ && !self->middleCaptured_
            && self->startPanelPress(message,data->pt))return 1;
        if(!self->paused_ && self->settings_.middleButton && button!="middle" && message==WM_MBUTTONDOWN){
            // Use the physical screen coordinates supplied by Windows. The panel knows which child was hit.
            const auto panel=self->panelWindow_?self->panelWindow_():0;
            if(panel&&reinterpret_cast<quintptr>(GetAncestor(WindowFromPoint(data->pt),GA_ROOT))==panel)
                return CallNextHookEx(nullptr,code,message,raw);
            self->middleCaptured_=true;
            self->activate(true,data->pt,mouseMessageKey(WM_MBUTTONUP,0));
            return 1;
        }
        // Side-button (X1 / X2) direct panel activation when not claimed by circle/gesture
        if(!self->paused_ && message==WM_XBUTTONDOWN){
            const auto xb = HIWORD(data->mouseData);
            if ((xb == XBUTTON1 && self->settings_.x1PanelTrigger && button != "x1" && gestureButton != "x1")
                || (xb == XBUTTON2 && self->settings_.x2PanelTrigger && button != "x2" && gestureButton != "x2")) {
                const auto release=mouseMessageKey(WM_XBUTTONUP,data->mouseData);
                self->consumedMouseUps_.insert(release);
                self->activate(true,data->pt,release);
                return 1;
            }
        }
        if(message==WM_MOUSEMOVE && self->settings_.freeCirclePanel){
            const auto now=GetTickCount64();
            bool held=self->paused_ || self->applicationBlocked_ || self->circleCaptured_ ||
                self->gestureCaptured_ || self->advancedCaptured_ || self->quickCaptureCaptured_ ||
                self->middleCaptured_ || !self->consumedMouseUps_.isEmpty() || self->leftDragTracking_;
            if(!held && self->nativeInput_){
                for(int vk:{VK_LBUTTON,VK_RBUTTON,VK_MBUTTON,VK_XBUTTON1,VK_XBUTTON2})
                    if(GetAsyncKeyState(vk)&0x8000){held=true;break;}
            }
            if(held)self->freeCircle_.interrupt(now);
            else if(self->freeCircle_.move(QPoint(data->pt.x,data->pt.y),now)){
                const auto panel=self->panelWindow_?self->panelWindow_():0;
                if(!(panel && panel==reinterpret_cast<quintptr>(GetAncestor(WindowFromPoint(data->pt),GA_ROOT))) && !(self->mouseTestArea_ && self->mouseTestArea_(data->pt)))
                    self->activate(true,data->pt);
                return CallNextHookEx(nullptr,code,message,raw);
            }
        }
        // Left-edge hot-corner trigger (x <= virtualLeft + 1) with 900ms cooldown
        if(!self->paused_ && !self->applicationBlocked_ && self->edgeTriggerEnabled_ && message==WM_MOUSEMOVE) {
            const int vLeft = GetSystemMetrics(SM_XVIRTUALSCREEN);
            const ULONGLONG now = GetTickCount64();
            if (data->pt.x <= vLeft + 1 && now - self->lastEdgeTriggerMs_ > 900) {
                self->lastEdgeTriggerMs_ = now;
                self->freeCircle_.interrupt(now);
                self->activate(true, data->pt);
            }
        }
        // Selection-assist (划词/拖选/双击选词) detection
        if(!self->paused_ && (self->selectionAssistEnabled_ || self->textFloatEnabled_)) {
            if (message == WM_LBUTTONDOWN) {
                self->leftDragTracking_ = true;
                const auto window = GetAncestor(WindowFromPoint(data->pt), GA_ROOT);
                self->leftButtonTarget_ = reinterpret_cast<quintptr>(window);
                if(self->textFloatEnabled_){
                    self->textCursorAtPress_=textCursorVisible();
                    if(platform::isExternalWindow(self->leftButtonTarget_))
                        QMetaObject::invokeMethod(self,&PanelTrigger::dismissTextFloatRequested,Qt::QueuedConnection);
                }
                self->leftButtonCommandTriggered_ = false;
                ++self->leftButtonSequence_;
                self->leftDownPt_ = data->pt;
                self->leftDownMs_ = GetTickCount64();
            } else if (message == WM_LBUTTONUP && self->leftDragTracking_) {
                self->leftDragTracking_ = false;
                const auto target = self->leftButtonTarget_;
                self->leftButtonTarget_ = 0;
                self->leftButtonAssistTimer_.stop();
                self->leftButtonAssistKeyVk_ = 0;
                self->leftButtonAssistLongAction_ = {};
                self->leftButtonAssistPreserveOriginal_ = false;
                const bool commandTriggered = self->leftButtonCommandTriggered_;
                self->leftButtonCommandTriggered_ = false;
                const ULONGLONG now = GetTickCount64();
                const double dragDist = std::hypot(data->pt.x - self->leftDownPt_.x, data->pt.y - self->leftDownPt_.y);
                const bool isDoubleClick = (now - self->lastLeftUpMs_ <= 420)
                    && std::hypot(data->pt.x - self->lastLeftUpPt_.x, data->pt.y - self->lastLeftUpPt_.y) <= 8.0;
                bool showFloat=false;
                if(self->textFloatEnabled_){
                    const bool second=self->previousTextWindow_==target && self->lastLeftUpMs_
                        && self->leftDownMs_-self->lastLeftUpMs_<500
                        && std::hypot(self->leftDownPt_.x-self->lastLeftUpPt_.x,self->leftDownPt_.y-self->lastLeftUpPt_.y)<=8;
                    const bool before=self->textCursorAtPress_ || (second && self->previousTextCursor_);
                    showFloat=matchesTextFloat(self->textFloatMode_,before,textCursorVisible(),second,dragDist);
                    self->previousTextWindow_=target;
                    self->previousTextCursor_=self->textCursorAtPress_;
                }
                self->lastLeftUpMs_ = now;
                self->lastLeftUpPt_ = data->pt;
                const bool assist=self->selectionAssistEnabled_ && (dragDist>=18.0 || isDoubleClick);
                if(!commandTriggered && (showFloat || assist) && platform::isExternalWindow(target)
                   && platform::isForeground(target)){
                    const QPoint pos=QCursor::pos();
                    const auto sequence=self->leftButtonSequence_;
                    QMetaObject::invokeMethod(self,[self,pos,target,sequence,showFloat]{
                        if(self->paused_ || sequence!=self->leftButtonSequence_ || !platform::isForeground(target))return;
                        if(showFloat){
                            if(self->textFloatEnabled_)emit self->textFloatRequested(pos,target);
                        }else if(self->selectionAssistEnabled_)emit self->selectionGestureFinished(pos,target);
                    },Qt::QueuedConnection);
                }
            }
        }
    }
    return CallNextHookEx(nullptr,code,message,raw);
}
LRESULT CALLBACK PanelTrigger::keyboardProc(int code,WPARAM message,LPARAM raw)
{
    auto* self=instance_;const auto* data=reinterpret_cast<KBDLLHOOKSTRUCT*>(raw);
    if(code==HC_ACTION && self && !(data->flags&LLKHF_INJECTED)){
        const bool down=message==WM_KEYDOWN || message==WM_SYSKEYDOWN;
        if(down && self->deferredRelease_){
            if(data->vkCode==VK_ESCAPE)self->cancelPanelPress();
            else self->resolvePanelPress(false,false);
        }
        if (!down && self->leftButtonAssistKeyVk_ == data->vkCode) {
            self->leftButtonAssistTimer_.stop();
            self->leftButtonAssistKeyVk_ = 0;
            self->leftButtonAssistLongAction_ = {};
            self->leftButtonAssistPreserveOriginal_ = false;
        }
        if(!down&&self->consumedKeys_.remove(data->vkCode))return 1;
        if(down&&self->consumedKeys_.contains(data->vkCode)&&(self->paused_||!self->circleActive_))return 1;
        if(!self->paused_&&self->circleActive_){
            const auto name=circleVirtualKeyName(data->vkCode);
            const bool modifier=data->vkCode==VK_LSHIFT||data->vkCode==VK_RSHIFT||data->vkCode==VK_LCONTROL||data->vkCode==VK_RCONTROL||data->vkCode==VK_LMENU||data->vkCode==VK_RMENU||data->vkCode==VK_LWIN||data->vkCode==VK_RWIN;
            if(!modifier&&down){
                QStringList parts;
                if(GetAsyncKeyState(VK_CONTROL)&0x8000)parts<<"Ctrl";
                if(GetAsyncKeyState(VK_MENU)&0x8000)parts<<"Alt";
                if(GetAsyncKeyState(VK_SHIFT)&0x8000)parts<<"Shift";
                if((GetAsyncKeyState(VK_LWIN)|GetAsyncKeyState(VK_RWIN))&0x8000)parts<<"Win";
                if(!name.isEmpty())parts<<name;
                const auto input=data->vkCode==VK_ESCAPE?QString("ESCAPE"):parts.join('+');
                self->consumedKeys_.insert(data->vkCode);
                self->queueCircleEvent([self,input]{emit self->circleInput(input);});return 1;
            }
        }
        if(!self->paused_&&self->gestureActive_){
            const auto name=circleVirtualKeyName(data->vkCode);const bool modifier=data->vkCode==VK_LSHIFT||data->vkCode==VK_RSHIFT||data->vkCode==VK_LCONTROL||data->vkCode==VK_RCONTROL||data->vkCode==VK_LMENU||data->vkCode==VK_RMENU||data->vkCode==VK_LWIN||data->vkCode==VK_RWIN;
            if(!modifier&&down){
                QStringList parts;if(GetAsyncKeyState(VK_CONTROL)&0x8000)parts<<"Ctrl";if(GetAsyncKeyState(VK_MENU)&0x8000)parts<<"Alt";if(GetAsyncKeyState(VK_SHIFT)&0x8000)parts<<"Shift";if((GetAsyncKeyState(VK_LWIN)|GetAsyncKeyState(VK_RWIN))&0x8000)parts<<"Win";if(!name.isEmpty())parts<<name;
                const auto input=data->vkCode==VK_ESCAPE?QString("ESCAPE"):parts.join('+');self->consumedKeys_.insert(data->vkCode);self->queueCircleEvent([self,input]{emit self->gestureInput(input);});return 1;
            }
        }
        if (down && !self->paused_ && self->selectionAssistEnabled_ && self->leftDragTracking_
            && !((GetAsyncKeyState(VK_CONTROL) | GetAsyncKeyState(VK_MENU) | GetAsyncKeyState(VK_SHIFT)
                | GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN)) & 0x8000)) {
            if (self->leftButtonAssistKeyVk_ == data->vkCode)
                return self->leftButtonAssistPreserveOriginal_ ? CallNextHookEx(nullptr, code, message, raw) : 1;
            const auto target = self->leftButtonTarget_;
            if (platform::isExternalWindow(target) && platform::isForeground(target)) {
                const auto* rule = self->leftButtonAssistRule(data->vkCode, target);
                if (rule) {
                    self->leftButtonAssistTimer_.stop();
                    self->queueLeftButtonAssistAction(rule->pressAction, target);
                    self->leftButtonAssistKeyVk_ = static_cast<DWORD>(data->vkCode);
                    self->leftButtonAssistKeyTarget_ = target;
                    self->leftButtonAssistLongAction_ = rule->longPressAction;
                    self->leftButtonAssistPreserveOriginal_ = rule->preserveOriginal;
                    if (rule->longPressAction.type != QuickActionType::None
                        && rule->longPressAction.type != QuickActionType::InheritGlobal) {
                        self->leftButtonAssistKeySequence_ = self->leftButtonSequence_;
                        self->leftButtonAssistTimer_.start(rule->longPressMs);
                    }
                    if (!rule->preserveOriginal) {
                        self->consumedKeys_.insert(data->vkCode);
                        return 1;
                    }
                } else if (self->leftButtonAssistProcessAllowed(target)) {
                    const auto command = self->leftButtonAssistRulesConfigured_ ? QString() : leftButtonAssistCommand(data->vkCode);
                    if (!command.isEmpty()) {
                        self->queueLeftButtonAssist(command);
                        self->consumedKeys_.insert(data->vkCode);
                        return 1;
                    }
                }
            }
        }
        if (down && !self->paused_ && self->textCommandHandler_) {
            const auto target = platform::foregroundWindow();
            const DWORD thread = GetWindowThreadProcessId(reinterpret_cast<HWND>(target), nullptr);
            const auto focus = platform::focusedControl(target);
            const auto ch = translateVirtualKeyToChar(data->vkCode, data->scanCode, thread);
            const bool unconstrained = !((GetAsyncKeyState(VK_CONTROL) | GetAsyncKeyState(VK_MENU)
                | GetAsyncKeyState(VK_SHIFT) | GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN)) & 0x8000)
                && !(data->flags & LLKHF_ALTDOWN);
            const auto key = unconstrained ? textCommandVirtualKeyName(data->vkCode) : QString();
            if (!ch.isNull() || (data->vkCode != VK_SHIFT && data->vkCode != VK_LSHIFT && data->vkCode != VK_RSHIFT)) {
                if (self->textCommandHandler_(ch, key, target, focus)) {
                    self->trackedKeyVk_ = 0;
                    self->trackedKeyClean_ = false;
                    self->ctrlCandidate_ = false;
                    self->consumedKeys_.insert(data->vkCode);
                    return 1;
                }
            }
        }
        // Extended hotkeys observe taps and holds independently of text matching.
        if(!self->paused_ && self->globalKbEnabled_ && !(self->applicationBlocked_ && self->settings_.blockExtendedHotkeys)) {
            const auto target = platform::foregroundWindow();
            const ULONGLONG now = GetTickCount64();
            if (down) {
                if (self->trackedKeyVk_ == 0) {
                    self->trackedKeyVk_ = data->vkCode;
                    self->trackedKeyDownMs_ = now;
                    self->trackedKeyClean_ = true;
                } else if (self->trackedKeyVk_ != data->vkCode) {
                    self->trackedKeyClean_ = false;
                }
            } else {
                if (self->trackedKeyVk_ == data->vkCode) {
                    const int heldMs = static_cast<int>(now - self->trackedKeyDownMs_);
                    const bool clean = self->trackedKeyClean_;
                    const QString keyName = canonicalVirtualKeyName(data->vkCode);
                    self->trackedKeyVk_ = 0;
                    self->trackedKeyClean_ = false;
                    if (clean && !keyName.isEmpty()) {
                        const auto generation = self->keyboardGeneration_;
                        if (heldMs >= 260) {
                            QMetaObject::invokeMethod(self, [self, keyName, heldMs, target, generation] {
                                if (generation != self->keyboardGeneration_) return;
                                emit self->globalKeyHeld(keyName, heldMs, target);
                            }, Qt::QueuedConnection);
                        } else {
                            const qint64 ts = static_cast<qint64>(now);
                            QMetaObject::invokeMethod(self, [self, keyName, ts, target, generation] {
                                if (generation != self->keyboardGeneration_) return;
                                emit self->globalKeyTapped(keyName, ts, target);
                            }, Qt::QueuedConnection);
                        }
                    }
                }
            }
        }
        if(self->paused_||self->applicationBlocked_||!self->settings_.ctrlTap)return CallNextHookEx(nullptr,code,message,raw);
        const bool control=data->vkCode==VK_LCONTROL || data->vkCode==VK_RCONTROL;
        if(control && down){
            if(!self->ctrlKey_){
                self->ctrlCandidate_=!(GetAsyncKeyState(VK_SHIFT)&0x8000) && !(GetAsyncKeyState(VK_MENU)&0x8000)
                    && !(GetAsyncKeyState(VK_LWIN)&0x8000) && !(GetAsyncKeyState(VK_RWIN)&0x8000);
                self->ctrlTime_=GetTickCount64();self->ctrlKey_=data->vkCode;
                for(int key=8;key<256;++key)if(key!=VK_CONTROL && key!=VK_LCONTROL && key!=VK_RCONTROL && (GetAsyncKeyState(key)&0x8000))self->ctrlCandidate_=false;
            }else if(self->ctrlKey_!=data->vkCode)self->ctrlCandidate_=false;
        }else if(control && !down){
            const bool tap=self->ctrlCandidate_ && self->ctrlKey_==data->vkCode && GetTickCount64()-self->ctrlTime_<200;
            self->ctrlCandidate_=false;self->ctrlKey_=0;if(tap)self->activate(false);
        }else self->ctrlCandidate_=false;
    }
    return CallNextHookEx(nullptr,code,message,raw);
}
} // namespace ap
