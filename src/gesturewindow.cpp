#include "gesturewindow.h"
#include "circlemodel.h"
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <algorithm>

namespace ap {
GestureWindow::GestureWindow(QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("gestureWindow"));
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    hintTimer_.setSingleShot(true);
    fadeTimer_.setInterval(16);
    connect(&hintTimer_, &QTimer::timeout, this, [this] { hintVisible_ = true; update(); });
    connect(&fadeTimer_, &QTimer::timeout, this, [this] {
        visualOpacity_ = std::max<qreal>(0.0, 1.0 - fadeClock_.elapsed() / 150.0);
        update();
        if (visualOpacity_ <= 0.0) { fadeTimer_.stop(); hide(); emit dismissed(); }
    });
}

void GestureWindow::setDocument(const Document& document)
{
    document_ = document;
    if (active_) rematch();
}

QRect GestureWindow::virtualGeometry() const
{
    if (auto* screen = QGuiApplication::primaryScreen()) return screen->virtualGeometry();
    return QRect(0, 0, 1920, 1080);
}

void GestureWindow::begin(const QPoint& point, const QString& profileId)
{
    profileId_ = profileId;
    points_.clear();
    points_.append(QPointF(point));
    matches_.clear();
    matchedId_.clear();
    invoked_ = false;
    hintVisible_ = false;
    visualOpacity_ = 1.0;
    active_ = true;
    hintTimer_.start(document_.gestureSettings.hintDelayMs);
    fadeTimer_.stop();
    if (document_.gestureSettings.showTrace || document_.gestureSettings.showText) {
        setGeometry(virtualGeometry());
        show();
        raise();
    }
    update();
}

void GestureWindow::track(const QPoint& point)
{
    if (!active_) return;
    if (points_.isEmpty() || points_.last() != QPointF(point)) points_.append(QPointF(point));
    rematch();
}

void GestureWindow::rematch()
{
    matches_ = matchGestures(points_, document_.gestures);
    matchedId_.clear();
    for (const auto& match : matches_) {
        if (match.score < document_.gestureSettings.minimumMatch) break;
        if (gestureConfigured(document_, profileId_, match.id)) {
            matchedId_ = match.id;
            break;
        }
    }
    update();
}

void GestureWindow::invoke(const QuickAction& operation)
{
    if (operation.type == QuickActionType::None || operation.type == QuickActionType::InheritGlobal) return;
    invoked_ = true;
    if (operation.type == QuickActionType::Action) emit runRequested(operation.content, operation.parameters);
    else emit quickActionRequested(operation);
}

void GestureWindow::input(const QString& input)
{
    if (!active_) return;
    const auto name = normalizeCircleTrigger(input);
    if (name == QStringLiteral("ESCAPE")) {
        cancel();
        return;
    }
    if (document_.gestureSettings.keyConfirm && !matchedId_.isEmpty()) {
        auto operation = gestureOperation(document_, profileId_, matchedId_);
        if (operation.type == QuickActionType::Action) operation.parameters = input;
        invoke(operation);
        finishVisual();
        active_ = false;
        return;
    }
    if (name == normalizeCircleTrigger(document_.gestureSettings.repeatKey) && !matchedId_.isEmpty()) {
        invoke(gestureOperation(document_, profileId_, matchedId_));
        return;
    }
    if (matchedId_.isEmpty()) return;
    const auto operation = gestureOperation(document_, profileId_, matchedId_, input);
    if (operation.type != QuickActionType::None) invoke(operation);
}

void GestureWindow::release()
{
    if (!active_) return;
    if (!invoked_ && !matchedId_.isEmpty()) invoke(gestureOperation(document_, profileId_, matchedId_));
    active_ = false;
    hintTimer_.stop();
    finishVisual();
}

void GestureWindow::finishVisual()
{
    if (!isVisible()) {
        emit dismissed();
        return;
    }
    if (document_.gestureSettings.fadeTrace) {
        fadeClock_.restart();
        fadeTimer_.start();
    } else {
        hide();
        emit dismissed();
    }
    update();
}

void GestureWindow::cancel()
{
    const bool wasActive = active_ || isVisible();
    active_ = false;
    hintTimer_.stop();
    fadeTimer_.stop();
    hide();
    points_.clear();
    matches_.clear();
    matchedId_.clear();
    if (wasActive) emit dismissed();
}

void GestureWindow::paintEvent(QPaintEvent*)
{
    if (points_.isEmpty()) return;
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setOpacity(visualOpacity_);
    const auto topLeft = virtualGeometry().topLeft();
    QPainterPath path;
    path.moveTo(points_.first() - QPointF(topLeft));
    for (int index = 1; index < points_.size(); ++index) path.lineTo(points_[index] - topLeft);
    const auto color = matchedId_.isEmpty() ? QColor(document_.gestureSettings.unmatchedColor) : QColor(document_.gestureSettings.matchedColor);
    painter.setPen(QPen(color, document_.gestureSettings.lineWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    if (document_.gestureSettings.showTrace) painter.drawPath(path);
    if (!document_.gestureSettings.showText) return;

    QString text;
    if (!matchedId_.isEmpty()) text = gestureLabel(document_, profileId_, matchedId_);
    else if (hintVisible_) {
        QStringList candidates;
        for (const auto& match : matches_) {
            if (match.score < document_.gestureSettings.minimumMatch * 0.75) break;
            const auto label = gestureLabel(document_, profileId_, match.id);
            if (!label.isEmpty()) candidates.append(label);
            if (candidates.size() == 3) break;
        }
        text = candidates.join(QStringLiteral("  ·  "));
    }
    if (text.isEmpty()) return;
    const auto cursor = points_.last() - QPointF(topLeft);
    const QRectF box = document_.gestureSettings.fixedText
        ? QRectF(width() / 2.0 - 180, 32, 360, 36)
        : QRectF(cursor.x() + 16, cursor.y() + 16, 340, 36);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(25, 35, 55, 220));
    painter.drawRoundedRect(box, 7, 7);
    painter.setPen(Qt::white);
    painter.drawText(box.adjusted(10, 0, -10, 0), Qt::AlignCenter | Qt::TextWordWrap, text);
}
}
