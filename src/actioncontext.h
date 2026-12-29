#pragma once

#include <QImage>
#include <QRect>
#include <QString>
#include <functional>

namespace ap {

struct SearchControlRequest {
    enum class Mode { Show, Close, Current, Specified };
    Mode mode=Mode::Show;
    QString selector;
    QString query;
    quintptr target=0;
};
using SearchControlHandler=std::function<bool(const SearchControlRequest&,QString&)>;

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
