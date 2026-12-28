#pragma once

#include <QImage>
#include <QRect>

namespace ap {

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
