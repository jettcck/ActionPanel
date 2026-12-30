#pragma once

#include <QImage>
#include <QPoint>
#include <QRect>
#include <QString>
#include <functional>

namespace ap {

struct ApplicationControlRequest {
    enum class Mode {
        Show, Close, Current, Specified, Panel, Circle, Settings, Manager, Page,
        Scene, LockedScene, ToggleLock, EditAction, GetActionInfo, ToggleFloatButtons, FloatAction, CloseFloatButtons,
        TogglePause, StopAllActions, ClipboardMenu, ResetKeyboard, Dashboard, ToggleTextFloat, RunLastAction
    };
    enum class FloatVisibility { Auto, Hidden, Shown, Toggle };
    Mode mode=Mode::Show;
    FloatVisibility visibility=FloatVisibility::Auto;
    QPoint position;
    QString selector;
    QString query;
    quintptr target=0;
    bool atCursor=false;
    bool activateWindow=false;
    QString callerId;
    // Only valid for the duration of the synchronous handler.
    std::function<bool()> cancelled;
};

struct ApplicationControlResult {
    QString actionTitle;
    QString actionIcon;
};
using ApplicationControlHandler=std::function<bool(const ApplicationControlRequest&,ApplicationControlResult&,QString&)>;

enum class ActionTrigger {
    Unknown,
    QuickScreenShot,
    SearchResult
};

struct ActionExtraContextData {
    QImage captureImage;
    QRect captureArea;
    ActionTrigger trigger = ActionTrigger::Unknown;

    bool hasCapture() const
    {
        return !captureImage.isNull() && captureArea.isValid();
    }
};

} // namespace ap
