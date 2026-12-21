#pragma once

#include <QDialog>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QTimer>

class QLabel;

namespace ap {

struct UiElementInfo {
    QString name;
    QString automationId;
    QString className;
    QString controlType;
    QString windowTitle;
    QString processName;
    QRect boundingRect; // Physical screen pixels
    bool valid = false;
};

// Inspects the Win32 UI Automation element at the given physical screen coordinate.
UiElementInfo inspectUiElementAtPhysical(int physX, int physY);

// Convenience wrapper that inspects the element currently under the OS cursor.
UiElementInfo inspectUiElementAtCursor();

// Interactive floating crosshair HUD + click-through highlight rectangle for picking UIA controls.
class UiPickerDialog : public QDialog {
    Q_OBJECT
public:
    explicit UiPickerDialog(QWidget* parent = nullptr);
    ~UiPickerDialog() override;

    UiElementInfo pickedElement() const { return picked_; }

    // Runs the interactive picker modal dialog and returns true if an element was captured.
    static bool pickElement(UiElementInfo& outInfo, QWidget* parent = nullptr);

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    void pollCursor();
    void acceptCurrent();
    void updateHighlightRect(const QRect& physRect);
    void hideHighlight();

    QTimer pollTimer_;
    QLabel* titleLabel_ = nullptr;
    QLabel* detailLabel_ = nullptr;
    QWidget* highlightOverlay_ = nullptr;
    UiElementInfo current_;
    UiElementInfo picked_;
    QPoint lastPhysPos_{-99999, -99999};
    bool prevCtrlClick_ = false;
    bool prevF2_ = false;
};

} // namespace ap
