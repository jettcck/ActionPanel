#include "quickcapture.h"
#include "hotkey.h"

#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMessageBox>
#include <QCursor>
#include <QHash>
#include <QFileDialog>
#include <QColorDialog>
#include <QInputDialog>
#include <QButtonGroup>
#include <QSpinBox>
#include <QStyle>
#include <QStack>
#include <QToolButton>
#include <cmath>
#include <functional>
#include <windows.h>

namespace ap {

QString normalizeQuickCaptureTrigger(const QString& input)
{
    const auto value=input.trimmed().toLower();
    if(value.isEmpty()||value==QStringLiteral("none")||value==QStringLiteral("na"))return QStringLiteral("none");
    if(value==QStringLiteral("middle")||value==QStringLiteral("中键")||value==QStringLiteral("中鼠标键"))return QStringLiteral("middle");
    if(value==QStringLiteral("right")||value==QStringLiteral("右键")||value==QStringLiteral("右鼠标键"))return QStringLiteral("right");
    if(value==QStringLiteral("x1")||value==QStringLiteral("xbutton1"))return QStringLiteral("x1");
    if(value==QStringLiteral("x2")||value==QStringLiteral("xbutton2"))return QStringLiteral("x2");
    return {};
}

QString normalizeQuickCaptureAdornKey(const QString& input)
{
    const auto value=input.trimmed();
    if(value.isEmpty())return {};
    if(value.compare(QStringLiteral("ctrl"),Qt::CaseInsensitive)==0||value.compare(QStringLiteral("control"),Qt::CaseInsensitive)==0)return QStringLiteral("Ctrl");
    if(value.compare(QStringLiteral("alt"),Qt::CaseInsensitive)==0)return QStringLiteral("Alt");
    if(value.compare(QStringLiteral("shift"),Qt::CaseInsensitive)==0)return QStringLiteral("Shift");
    if(value.compare(QStringLiteral("win"),Qt::CaseInsensitive)==0||value.compare(QStringLiteral("windows"),Qt::CaseInsensitive)==0)return QStringLiteral("Win");
    HotkeySpec spec;QString error;
    if(parseHotkey(QStringLiteral("Ctrl+")+value,spec,error))return spec.text.mid(5);
    return {};
}

bool isQuickCaptureTrigger(const QString& input)
{
    return !normalizeQuickCaptureTrigger(input).isEmpty();
}

QString quickCaptureDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/ScreenShot");
}

QString quickCaptureDefaultPath()
{
    return quickCaptureDirectory() + QLatin1Char('/')
        + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz")) + QStringLiteral(".png");
}

namespace {

QRect virtualScreenGeometry()
{
    QRect result;
    for (auto* screen : QGuiApplication::screens()) {
        if (!screen) continue;
        result = result.isValid() ? result.united(screen->geometry()) : screen->geometry();
    }
    return result;
}

QImage captureVirtualDesktop(const QRect& geometry)
{
    if (!geometry.isValid()) return {};
    QImage result(geometry.size(), QImage::Format_ARGB32_Premultiplied);
    result.fill(Qt::black);
    QPainter painter(&result);
    for (auto* screen : QGuiApplication::screens()) {
        if (!screen) continue;
        const auto screenGeometry = screen->geometry();
        const auto pixmap = screen->grabWindow(0);
        if (pixmap.isNull()) continue;
        const auto destination = screenGeometry.translated(-geometry.topLeft());
        painter.drawImage(destination, pixmap.toImage());
    }
    return result;
}

}

bool copyQuickCaptureImage(const QImage& image, QString& error)
{
    if (image.isNull()) { error = QStringLiteral("截图图像为空。"); return false; }
    QApplication::clipboard()->setImage(image, QClipboard::Clipboard);
    if (QApplication::clipboard()->image().isNull()) {
        error = QStringLiteral("截图写入剪贴板失败。");
        return false;
    }
    error.clear();
    return true;
}

bool saveQuickCaptureImage(const QImage& image, QString& path, QString& error)
{
    if (image.isNull()) { error = QStringLiteral("截图图像为空。"); return false; }
    if (path.trimmed().isEmpty()) path = quickCaptureDefaultPath();
    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath())) {
        error = QStringLiteral("无法创建截图目录：%1").arg(info.absolutePath());
        return false;
    }
    if (!image.save(path, "PNG")) {
        error = QStringLiteral("截图保存失败：%1").arg(path);
        return false;
    }
    path = info.absoluteFilePath();
    error.clear();
    return true;
}

QImage annotateQuickCaptureRectangle(const QImage& image, const QRect& rectangle, const QColor& color, int width)
{
    if (image.isNull() || !rectangle.isValid()) return image;
    QImage result = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(color, qMax(1, width), Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(rectangle.intersected(result.rect()));
    return result;
}

QImage annotateQuickCaptureArrow(const QImage& image, const QPoint& start, const QPoint& end, const QColor& color, int width)
{
    if (image.isNull() || start == end) return image;
    QImage result = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const auto penWidth = qMax(1, width);
    painter.setPen(QPen(color, penWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawLine(start, end);
    const QLineF line(start, end);
    const double angle = std::atan2(-line.dy(), line.dx());
    const double headLength = qMax(10.0, 4.0 * penWidth);
    const QPointF first = end + QPointF(std::cos(angle + M_PI * 0.82) * headLength,
                                        -std::sin(angle + M_PI * 0.82) * headLength);
    const QPointF second = end + QPointF(std::cos(angle - M_PI * 0.82) * headLength,
                                         -std::sin(angle - M_PI * 0.82) * headLength);
    painter.drawLine(end, first);
    painter.drawLine(end, second);
    return result;
}

QImage annotateQuickCaptureEllipse(const QImage& image, const QRect& rectangle, const QColor& color, int width)
{
    if (image.isNull() || !rectangle.isValid()) return image;
    QImage result = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(color, qMax(1, width), Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(rectangle.intersected(result.rect()));
    return result;
}

QImage annotateQuickCaptureMosaic(const QImage& image, const QRect& rectangle, int blockSize)
{
    if (image.isNull() || !rectangle.isValid() || blockSize < 2) return image;
    QImage result = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const auto region = rectangle.intersected(result.rect());
    if (!region.isValid()) return result;
    for (int y = region.top(); y <= region.bottom(); y += blockSize) {
        for (int x = region.left(); x <= region.right(); x += blockSize) {
            const QRect block(x, y, qMin(blockSize, region.right() - x + 1),
                              qMin(blockSize, region.bottom() - y + 1));
            qint64 red = 0, green = 0, blue = 0, alpha = 0, count = 0;
            for (int row = block.top(); row <= block.bottom(); ++row) {
                for (int column = block.left(); column <= block.right(); ++column) {
                    const auto pixel = image.pixelColor(column, row);
                    red += pixel.red();
                    green += pixel.green();
                    blue += pixel.blue();
                    alpha += pixel.alpha();
                    ++count;
                }
            }
            if (count > 0) {
                QPainter painter(&result);
                painter.fillRect(block, QColor(int(red / count), int(green / count), int(blue / count), int(alpha / count)));
            }
        }
    }
    return result;
}

namespace {

class QuickCaptureCanvas final : public QWidget {
public:
    enum class Mode { Pen, Rectangle, Ellipse, Arrow, Mosaic, Text };

    explicit QuickCaptureCanvas(const QImage& image, QWidget* parent = nullptr)
        : QWidget(parent), image_(image.convertToFormat(QImage::Format_ARGB32_Premultiplied))
    {
        setObjectName(QStringLiteral("quickCaptureCanvas"));
        setMinimumSize(320, 240);
        setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
    }

    const QImage& image() const { return image_; }

    void setMode(Mode mode)
    {
        mode_ = mode;
        drawing_ = false;
        update();
    }

    void setColor(const QColor& color)
    {
        if (color.isValid()) color_ = color;
        update();
    }

    void setWidth(int width)
    {
        width_ = qBound(1, width, 32);
        update();
    }

    void undo()
    {
        if (history_.isEmpty()) return;
        image_ = history_.takeLast();
        update();
    }

    std::function<void()> changed;

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), QColor("#202124"));
        const auto target = displayRect();
        painter.drawImage(target, image_);
        if (!drawing_ || mode_ == Mode::Pen || mode_ == Mode::Text) return;
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(QPen(color_, qMax(1, width_), Qt::DashLine));
        const auto rectangle = QRect(anchor_, current_).normalized();
        if (mode_ == Mode::Rectangle || mode_ == Mode::Mosaic) painter.drawRect(rectangle);
        else if (mode_ == Mode::Ellipse) painter.drawEllipse(rectangle);
        else if (mode_ == Mode::Arrow) painter.drawLine(anchor_, current_);
        painter.restore();
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() != Qt::LeftButton || image_.isNull()) return;
        const auto point = widgetToImage(event->position().toPoint());
        if (!image_.rect().contains(point)) return;
        anchor_ = point;
        current_ = point;
        drawing_ = true;
        if (mode_ == Mode::Pen) {
            history_.append(image_);
            drawPen(point, point);
        }
        update();
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (!drawing_) return;
        const auto point = widgetToImage(event->position().toPoint());
        const auto previous = current_;
        current_ = point;
        if (mode_ == Mode::Pen) drawPen(previous, point);
        update();
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (!drawing_ || event->button() != Qt::LeftButton) return;
        current_ = widgetToImage(event->position().toPoint());
        drawing_ = false;
        if (mode_ == Mode::Rectangle && anchor_ != current_) {
            history_.append(image_);
            image_ = annotateQuickCaptureRectangle(image_, QRect(anchor_, current_).normalized(), color_, width_);
            notifyChanged();
        } else if (mode_ == Mode::Ellipse && anchor_ != current_) {
            history_.append(image_);
            image_ = annotateQuickCaptureEllipse(image_, QRect(anchor_, current_).normalized(), color_, width_);
            notifyChanged();
        } else if (mode_ == Mode::Arrow && anchor_ != current_) {
            history_.append(image_);
            image_ = annotateQuickCaptureArrow(image_, anchor_, current_, color_, width_);
            notifyChanged();
        } else if (mode_ == Mode::Mosaic && anchor_ != current_) {
            history_.append(image_);
            image_ = annotateQuickCaptureMosaic(image_, QRect(anchor_, current_).normalized(), mosaicBlockSize_);
            notifyChanged();
        } else if (mode_ == Mode::Text) {
            bool accepted = false;
            const auto text = QInputDialog::getText(this, QStringLiteral("添加文字"), QStringLiteral("文字"),
                                                    QLineEdit::Normal, {}, &accepted);
            if (accepted && !text.isEmpty()) {
                history_.append(image_);
                QPainter painter(&image_);
                painter.setRenderHint(QPainter::Antialiasing, true);
                painter.setPen(color_);
                painter.setFont(QFont(QStringLiteral("Microsoft YaHei UI"), 24, QFont::DemiBold));
                painter.drawText(anchor_, text);
                notifyChanged();
            }
        }
        update();
    }

private:
    QRect displayRect() const
    {
        if (image_.isNull()) return {};
        return QStyle::alignedRect(Qt::LeftToRight, Qt::AlignCenter,
                                   QSize(image_.width(), image_.height()).scaled(size(), Qt::KeepAspectRatio), rect());
    }

    QPoint widgetToImage(const QPoint& point) const
    {
        const auto target = displayRect();
        if (target.width() <= 0 || target.height() <= 0) return {};
        const auto x = qRound((point.x() - target.left()) * image_.width() / double(target.width()));
        const auto y = qRound((point.y() - target.top()) * image_.height() / double(target.height()));
        return QPoint(qBound(0, x, image_.width() - 1), qBound(0, y, image_.height() - 1));
    }

    void drawPen(const QPoint& first, const QPoint& second)
    {
        QPainter painter(&image_);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(QPen(color_, width_, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawLine(first, second);
        notifyChanged();
    }

    void notifyChanged()
    {
        if (changed) changed();
    }

    QImage image_;
    QStack<QImage> history_;
    QPoint anchor_;
    QPoint current_;
    Mode mode_ = Mode::Pen;
    QColor color_ = QColor("#ff2d55");
    int width_ = 5;
    int mosaicBlockSize_ = 10;
    bool drawing_ = false;
};

QToolButton* addCaptureTool(QLayout* layout, const QString& text, const QString& name, QuickCaptureCanvas* canvas,
                            QuickCaptureCanvas::Mode mode)
{
    auto* button = new QToolButton(canvas->parentWidget());
    button->setText(text);
    button->setObjectName(name);
    button->setCheckable(true);
    layout->addWidget(button);
    QObject::connect(button, &QToolButton::clicked, canvas, [canvas, mode] { canvas->setMode(mode); });
    return button;
}

QToolButton* addCaptureColorTool(QLayout* layout, QuickCaptureCanvas* canvas)
{
    auto* button = new QToolButton(canvas->parentWidget());
    button->setText(QStringLiteral("颜色"));
    button->setObjectName(QStringLiteral("quickCaptureColor"));
    layout->addWidget(button);
    QObject::connect(button, &QToolButton::clicked, canvas, [canvas, button] {
        const auto color = QColorDialog::getColor(QColor("#ff2d55"), button, QStringLiteral("标注颜色"));
        if (color.isValid()) canvas->setColor(color);
    });
    return button;
}

}

QuickCaptureWindow::QuickCaptureWindow(QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("quickCaptureWindow"));
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_DeleteOnClose, false);
    setCursor(Qt::CrossCursor);
}

bool QuickCaptureWindow::begin()
{
    screen_ = QGuiApplication::screenAt(QCursor::pos());
    if (!screen_) screen_ = QGuiApplication::primaryScreen();
    screenRect_ = virtualScreenGeometry();
    background_ = captureVirtualDesktop(screenRect_);
    if (!screen_ || !screenRect_.isValid()) return false;
    if (background_.isNull()) return false;
    setGeometry(screenRect_);
    origin_ = {};
    current_ = {};
    selecting_ = false;
    show();
    raise();
    activateWindow();
    setFocus();
    return true;
}

void QuickCaptureWindow::cancel()
{
    selecting_ = false;
    hide();
    emit canceled();
}

QRect QuickCaptureWindow::normalizedSelection() const
{
    const QRect local(QPoint(qMin(origin_.x(), current_.x()), qMin(origin_.y(), current_.y())),
                      QPoint(qMax(origin_.x(), current_.x()), qMax(origin_.y(), current_.y())));
    return local.intersected(rect());
}

void QuickCaptureWindow::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.fillRect(rect(), QColor(0, 0, 0, 105));
    if (!selecting_) return;
    const auto selection = normalizedSelection();
    painter.setCompositionMode(QPainter::CompositionMode_Clear);
    painter.fillRect(selection, Qt::transparent);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    painter.setPen(QPen(QColor(40, 140, 255), 2));
    painter.drawRect(selection);
    painter.setPen(Qt::white);
    painter.drawText(selection.adjusted(6, 6, -6, -6), Qt::AlignLeft | Qt::AlignTop,
                     QStringLiteral("%1 × %2").arg(selection.width()).arg(selection.height()));
}

void QuickCaptureWindow::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) return;
    origin_ = event->position().toPoint();
    current_ = origin_;
    selecting_ = true;
    update();
}

void QuickCaptureWindow::mouseMoveEvent(QMouseEvent* event)
{
    if (!selecting_) return;
    current_ = event->position().toPoint();
    update();
}

void QuickCaptureWindow::mouseReleaseEvent(QMouseEvent* event)
{
    if (!selecting_ || event->button() != Qt::LeftButton) return;
    current_ = event->position().toPoint();
    const auto local = normalizedSelection();
    selecting_ = false;
    if (local.width() < 2 || local.height() < 2) { update(); return; }
    const auto image = background_.copy(local);
    hide();
    if (image.isNull()) { emit canceled(); return; }
    emit captured(image, local.translated(screenRect_.topLeft()));
}

void QuickCaptureWindow::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) { cancel(); return; }
    QWidget::keyPressEvent(event);
}

void showQuickCapturePreview(QWidget* owner, const QImage& image, const QString& path, bool pin)
{
    auto* dialog = new QDialog(owner);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setObjectName(QStringLiteral("quickCapturePreview"));
    dialog->setWindowTitle(QStringLiteral("截图"));
    dialog->setWindowFlags(Qt::Tool | Qt::WindowCloseButtonHint | (pin ? Qt::WindowStaysOnTopHint : Qt::WindowType(0)));
    dialog->resize(760, 560);
    auto* root = new QVBoxLayout(dialog);
    auto* toolbar = new QHBoxLayout;
    auto* canvas = new QuickCaptureCanvas(image, dialog);
    auto* pen = addCaptureTool(toolbar, QStringLiteral("画笔"), QStringLiteral("quickCapturePen"), canvas, QuickCaptureCanvas::Mode::Pen);
    auto* rectangle = addCaptureTool(toolbar, QStringLiteral("矩形"), QStringLiteral("quickCaptureRectangle"), canvas, QuickCaptureCanvas::Mode::Rectangle);
    auto* ellipse = addCaptureTool(toolbar, QStringLiteral("椭圆"), QStringLiteral("quickCaptureEllipse"), canvas, QuickCaptureCanvas::Mode::Ellipse);
    auto* arrow = addCaptureTool(toolbar, QStringLiteral("箭头"), QStringLiteral("quickCaptureArrow"), canvas, QuickCaptureCanvas::Mode::Arrow);
    auto* mosaic = addCaptureTool(toolbar, QStringLiteral("马赛克"), QStringLiteral("quickCaptureMosaic"), canvas, QuickCaptureCanvas::Mode::Mosaic);
    auto* text = addCaptureTool(toolbar, QStringLiteral("文字"), QStringLiteral("quickCaptureText"), canvas, QuickCaptureCanvas::Mode::Text);
    auto* toolGroup = new QButtonGroup(dialog);
    toolGroup->setExclusive(true);
    toolGroup->addButton(pen);
    toolGroup->addButton(rectangle);
    toolGroup->addButton(ellipse);
    toolGroup->addButton(arrow);
    toolGroup->addButton(mosaic);
    toolGroup->addButton(text);
    pen->setChecked(true);
    addCaptureColorTool(toolbar, canvas);
    auto* width = new QSpinBox(dialog);
    width->setObjectName(QStringLiteral("quickCaptureWidth"));
    width->setRange(1, 32);
    width->setValue(5);
    width->setSuffix(QStringLiteral(" px"));
    width->setToolTip(QStringLiteral("标注线宽"));
    toolbar->addWidget(width);
    QObject::connect(width, qOverload<int>(&QSpinBox::valueChanged), canvas, &QuickCaptureCanvas::setWidth);
    auto* undo = new QPushButton(QStringLiteral("撤销"), dialog);
    undo->setObjectName(QStringLiteral("quickCaptureUndo"));
    toolbar->addWidget(undo);
    toolbar->addStretch(1);
    root->addLayout(toolbar);
    root->addWidget(canvas, 1);
    auto* buttons = new QHBoxLayout;
    auto* pathLabel = new QLabel(path, dialog);
    pathLabel->setObjectName(QStringLiteral("quickCapturePath"));
    pathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    buttons->addWidget(pathLabel, 1);
    auto* copy = new QPushButton(QStringLiteral("复制"), dialog);
    copy->setObjectName(QStringLiteral("quickCaptureCopy"));
    auto* save = new QPushButton(QStringLiteral("保存"), dialog);
    save->setObjectName(QStringLiteral("quickCaptureSave"));
    auto* saveAs = new QPushButton(QStringLiteral("另存为"), dialog);
    saveAs->setObjectName(QStringLiteral("quickCaptureSaveAs"));
    auto* close = new QPushButton(QStringLiteral("关闭"), dialog);
    close->setObjectName(QStringLiteral("quickCaptureClose"));
    buttons->addWidget(copy);
    buttons->addWidget(save);
    buttons->addWidget(saveAs);
    buttons->addWidget(close);
    root->addLayout(buttons);
    const auto updatePath = [pathLabel](const QString& currentPath) { pathLabel->setText(currentPath); };
    QObject::connect(undo, &QPushButton::clicked, canvas, [canvas] { canvas->undo(); });
    QObject::connect(copy, &QPushButton::clicked, dialog, [dialog, canvas] {
        QString error;
        if (!copyQuickCaptureImage(canvas->image(), error)) QMessageBox::warning(dialog, QStringLiteral("截图"), error);
    });
    QObject::connect(save, &QPushButton::clicked, dialog, [dialog, canvas, path, updatePath] {
        QString currentPath = path;
        QString error;
        if (!saveQuickCaptureImage(canvas->image(), currentPath, error)) QMessageBox::warning(dialog, QStringLiteral("截图"), error);
        else updatePath(currentPath);
    });
    QObject::connect(saveAs, &QPushButton::clicked, dialog, [dialog, canvas, updatePath] {
        const auto selected = QFileDialog::getSaveFileName(dialog, QStringLiteral("保存截图"), quickCaptureDefaultPath(),
                                                           QStringLiteral("PNG 图片 (*.png)"));
        if (selected.isEmpty()) return;
        auto currentPath = selected;
        QString error;
        if (!saveQuickCaptureImage(canvas->image(), currentPath, error)) QMessageBox::warning(dialog, QStringLiteral("截图"), error);
        else updatePath(currentPath);
    });
    QObject::connect(close, &QPushButton::clicked, dialog, &QDialog::close);
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}

} // namespace ap
