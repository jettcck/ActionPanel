#pragma once

#include <QImage>
#include <QColor>
#include <QRect>
#include <QWidget>
#include <QString>

class QMouseEvent;
class QKeyEvent;
class QPaintEvent;
class QScreen;

namespace ap {

QString normalizeQuickCaptureTrigger(const QString& input);
QString normalizeQuickCaptureAdornKey(const QString& input);
bool isQuickCaptureTrigger(const QString& input);

class QuickCaptureWindow : public QWidget {
    Q_OBJECT
public:
    explicit QuickCaptureWindow(QWidget* parent = nullptr);
    bool begin();
    void cancel();
signals:
    void captured(const QImage& image, const QRect& screenRect);
    void canceled();
protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
private:
    QRect normalizedSelection() const;
    QRect screenRect_; 
    QScreen* screen_ = nullptr;
    QImage background_;
    QPoint origin_;
    QPoint current_;
    bool selecting_ = false;
};

QString quickCaptureDirectory();
QString quickCaptureDefaultPath();
bool copyQuickCaptureImage(const QImage& image, QString& error);
bool saveQuickCaptureImage(const QImage& image, QString& path, QString& error);
QImage annotateQuickCaptureRectangle(const QImage& image, const QRect& rectangle,
                                     const QColor& color = QColor("#ff2d55"), int width = 4);
QImage annotateQuickCaptureArrow(const QImage& image, const QPoint& start, const QPoint& end,
                                 const QColor& color = QColor("#ff2d55"), int width = 4);
QImage annotateQuickCaptureEllipse(const QImage& image, const QRect& rectangle,
                                   const QColor& color = QColor("#ff2d55"), int width = 4);
QImage annotateQuickCaptureMosaic(const QImage& image, const QRect& rectangle, int blockSize = 10);
void showQuickCapturePreview(QWidget* owner, const QImage& image, const QString& path, bool pin);

} // namespace ap
