#pragma once

#include <QPoint>
#include <QRect>
#include <QImage>
#include <QList>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QtGlobal>
#include <QVector>
#include <optional>
#include <functional>

namespace ap::platform {

using Window = quintptr;
bool registerUriProtocol(QString& error);
Window foregroundWindow();
Window panelTriggerTarget(Window original, bool mouse, bool activateAtCursor,
                          const std::function<Window()>& pointed, const std::function<bool(Window)>& activate);
Window pointedApplicationWindow();
bool fullscreenApplication(Window window);
bool isExternalWindow(Window window);
QString processName(Window window);
QString processImagePath(Window window);
QString processFileName(Window window);
QString windowSurface(Window window);
bool restoreWindow(Window window);
bool isForeground(Window window);
QVector<quint16> pressedKeyboardKeys();
QString keyboardKeyName(quint16 key);
bool releaseDetectedKeys(const QVector<quint16>& detected);
bool modifiersReleased();
bool hotkeyModifiersReleased();
bool rightShiftPressed();
bool paste(Window window, QString& error);
bool parseKeys(const QString& text, QVector<QVector<quint16>>& chords, QString& error);
bool sendKeys(Window window, const QString& text, QString& error);
struct SelectionCaptureResult {
    QString text;
    QString html;
    QImage image;
    QList<QUrl> urls;

    bool isEmpty() const { return text.isEmpty() && html.isEmpty() && image.isNull() && urls.isEmpty(); }
};
SelectionCaptureResult captureSelectedContent(Window window, const std::function<void(std::function<void()>)>& scheduleRestore,
                                              int waitMilliseconds = 300, const std::function<bool()>& cancelled = {});
QString captureSelectedText(Window window, const std::function<void(std::function<void()>)>& scheduleRestore);
bool selectionCaptureInProgress();
Window focusedControl(Window window);
struct FileDialogTarget {
    Window dialog = 0;
    Window edit = 0;
    quint32 process = 0;
    bool operator==(const FileDialogTarget&) const = default;
};
FileDialogTarget captureFileDialog(Window window);
bool fillFileDialog(const FileDialogTarget& target, Window sender, const QString& path, QString& error);
enum class TextErase { Backspace, Escape, Cancel };
TextErase textCommandEraseMode(bool imeBackspace, std::optional<bool> imeOpen);
bool replaceTypedText(Window window, Window focus, int eraseLength, const QString& text, bool imeBackspace,
                      const QString& shortcut, const QString& inputScript, QString& error);
bool openTarget(const QString& source, QString& error);
QStringList splitArguments(const QString& text);
bool setWindowGlass(Window window, bool enabled, QString& error);
Window createGlassBackdrop(Window panel, QString& error);
void positionGlassBackdrop(Window backdrop, Window panel);
void destroyGlassBackdrop(Window backdrop);
QPoint clampWindowToScreen(const QPoint& desiredTopLeft, const QSize& windowSize, const QRect& screenAvailable);
QRect virtualDesktopPhysicalRect();
double monitorDpiScaleAt(const QPoint& logicalPoint);

} // namespace ap::platform
