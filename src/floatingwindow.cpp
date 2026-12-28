#include "floatingwindow.h"

#include <QContextMenuEvent>
#include <QJsonArray>
#include <QLinearGradient>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

namespace ap {

namespace {
QString kindToString(FloatingKind k)
{
    switch (k) {
    case FloatingKind::ActionButton: return QStringLiteral("actionButton");
    case FloatingKind::TextNote: return QStringLiteral("textNote");
    case FloatingKind::TriggerOrb: return QStringLiteral("triggerOrb");
    case FloatingKind::ActionGrid: return QStringLiteral("actionGrid");
    }
    return QStringLiteral("actionButton");
}

bool kindFromString(const QString& s, FloatingKind& out)
{
    if (s == "actionButton") { out = FloatingKind::ActionButton; return true; }
    if (s == "textNote") { out = FloatingKind::TextNote; return true; }
    if (s == "triggerOrb") { out = FloatingKind::TriggerOrb; return true; }
    if (s == "actionGrid") { out = FloatingKind::ActionGrid; return true; }
    return false;
}
} // namespace

QJsonObject serializeFloatingConfig(const FloatingWidgetConfig& c)
{
    QJsonArray ids;
    for (const auto& aid : c.actionIds) ids.append(aid);
    return QJsonObject{
        {"id", c.id},
        {"kind", kindToString(c.kind)},
        {"title", c.title},
        {"text", c.text},
        {"actionId", c.actionId},
        {"actionIds", ids},
        {"columns", c.columns},
        {"parameters", c.parameters},
        {"boundProcess", c.boundProcess},
        {"x", c.position.x()},
        {"y", c.position.y()},
        {"width", c.size.width()},
        {"height", c.size.height()},
        {"opacity", c.opacity},
        {"topmost", c.topmost},
        {"backgroundColor", c.backgroundColor},
        {"textColor", c.textColor}};
}

bool deserializeFloatingConfig(const QJsonObject& obj, FloatingWidgetConfig& c, QString& error)
{
    FloatingWidgetConfig next;
    next.id = obj.value("id").toString();
    if (next.id.isEmpty()) {
        error = QStringLiteral("悬浮窗配置缺少 id。");
        return false;
    }
    if (!kindFromString(obj.value("kind").toString(QStringLiteral("actionButton")), next.kind)) {
        error = QStringLiteral("悬浮窗类型无效。");
        return false;
    }
    next.title = obj.value("title").toString();
    next.text = obj.value("text").toString();
    next.actionId = obj.value("actionId").toString();
    for (const auto& v : obj.value("actionIds").toArray()) {
        const auto s = v.toString().trimmed();
        if (!s.isEmpty()) next.actionIds.append(s);
    }
    next.columns = std::clamp(obj.value("columns").toInt(3), 1, 6);
    next.parameters = obj.value("parameters").toString();
    next.boundProcess = obj.value("boundProcess").toString();
    next.position = QPoint(obj.value("x").toInt(120), obj.value("y").toInt(120));
    next.size = QSize(std::clamp(obj.value("width").toInt(96), 28, 1200),
                      std::clamp(obj.value("height").toInt(42), 28, 900));
    next.opacity = std::clamp(obj.value("opacity").toInt(92), 20, 100);
    next.topmost = obj.value("topmost").toBool(true);
    next.backgroundColor = obj.value("backgroundColor").toString(QStringLiteral("#2b3240"));
    next.textColor = obj.value("textColor").toString(QStringLiteral("#ffffff"));
    c = std::move(next);
    return true;
}

FloatingWindow::FloatingWindow(const FloatingWidgetConfig& config, QWidget* parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setObjectName(QStringLiteral("floatingWindow_") + config.id);
    applyConfig(config);
}

void FloatingWindow::applyConfig(const FloatingWidgetConfig& config)
{
    config_ = config;
    Qt::WindowFlags flags = Qt::FramelessWindowHint | Qt::Tool;
    if (config_.topmost)
        flags |= Qt::WindowStaysOnTopHint;
    setWindowFlags(flags);
    setWindowOpacity(std::clamp(config_.opacity, 20, 100) / 100.0);
    resize(config_.size);
    move(config_.position);
    setToolTip(config_.title.isEmpty() ? config_.text : config_.title);
    update();
}

void FloatingWindow::setTextContent(const QString& text)
{
    config_.text = text;
    update();
}

void FloatingWindow::setActionTitles(const QMap<QString, QString>& titles)
{
    actionTitles_ = titles;
    update();
}

QRectF FloatingWindow::gridCellRect(int index) const
{
    const int cols = std::clamp(config_.columns, 1, 6);
    const int count = std::max(1, static_cast<int>(config_.actionIds.size()));
    const int rows = (count + cols - 1) / cols;
    const QRectF inner = QRectF(rect()).adjusted(8, 26, -8, -8);
    const qreal gap = 6.0;
    const qreal cellW = (inner.width() - gap * (cols - 1)) / cols;
    const qreal cellH = (inner.height() - gap * (rows - 1)) / rows;
    const int r = index / cols;
    const int c = index % cols;
    return QRectF(inner.left() + c * (cellW + gap), inner.top() + r * (cellH + gap), cellW, cellH);
}

int FloatingWindow::hitTestGridCell(const QPoint& localPos) const
{
    if (config_.kind != FloatingKind::ActionGrid)
        return -1;
    for (int i = 0; i < config_.actionIds.size(); ++i) {
        if (gridCellRect(i).contains(localPos))
            return i;
    }
    return -1;
}

QPoint FloatingWindow::defaultNotePosition(const QRect& available, const QSize& size, int index)
{
    const QPoint start = FloatingWidgetConfig{}.position;
    const auto offset = [index](int initial, int room) {
        if (room <= 0) return 0;
        const int first = room >= initial + 28 ? initial : room / 2;
        return first + (index % ((room - first) / 28 + 1)) * 28;
    };
    return available.topLeft() + QPoint(offset(start.x(), available.width() - size.width()),
                                        offset(start.y(), available.height() - size.height()));
}

void FloatingWindow::moveToPosition(const QPoint& pos)
{
    move(pos);
    config_.position = pos;
    emit configChanged(config_);
}

bool FloatingWindow::matchesProcess(const QString& processName) const
{
    const auto bound = config_.boundProcess.trimmed();
    if (bound.isEmpty())
        return true;
    const auto parts = bound.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const auto& p : parts) {
        if (p.trimmed().compare(processName.trimmed(), Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

void FloatingWindow::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor bg = QColor(config_.backgroundColor).isValid() ? QColor(config_.backgroundColor) : QColor("#2b3240");
    const QColor fg = QColor(config_.textColor).isValid() ? QColor(config_.textColor) : QColor("#ffffff");

    QPainterPath path;
    const QRectF r = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);
    if (config_.kind == FloatingKind::TriggerOrb) {
        path.addEllipse(r);
    } else {
        path.addRoundedRect(r, 10.0, 10.0);
    }
    QLinearGradient grad(r.topLeft(), r.bottomRight());
    grad.setColorAt(0.0, bg.lighter(118));
    grad.setColorAt(1.0, bg);
    p.fillPath(path, grad);
    p.setPen(QPen(QColor(255, 255, 255, 95), 1.4));
    p.drawPath(path);

    p.setPen(fg);
    const QString label = !config_.text.isEmpty() ? config_.text
        : (!config_.title.isEmpty() ? config_.title : QStringLiteral("✦"));
    if (config_.kind == FloatingKind::ActionGrid) {
        QFont hdrFont = p.font();
        hdrFont.setBold(true);
        hdrFont.setPointSize(9);
        p.setFont(hdrFont);
        p.drawText(QRectF(r.left() + 10, r.top() + 4, r.width() - 20, 18), Qt::AlignLeft | Qt::AlignVCenter, label);
        QFont cellFont = p.font();
        cellFont.setBold(false);
        p.setFont(cellFont);
        for (int i = 0; i < config_.actionIds.size(); ++i) {
            const QRectF cell = gridCellRect(i);
            QPainterPath cp;
            cp.addRoundedRect(cell, 7.0, 7.0);
            p.fillPath(cp, QColor(255, 255, 255, 34));
            p.setPen(QPen(QColor(255, 255, 255, 70), 1.0));
            p.drawPath(cp);
            p.setPen(fg);
            const QString aid = config_.actionIds[i];
            const QString caption = actionTitles_.value(aid, aid.left(8));
            p.drawText(cell.adjusted(4, 2, -4, -2), Qt::AlignCenter | Qt::TextWordWrap, caption);
        }
    } else if (config_.kind == FloatingKind::TextNote) {
        p.drawText(r.adjusted(10, 8, -10, -8), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, label);
    } else {
        p.drawText(r.adjusted(6, 4, -6, -4), Qt::AlignCenter | Qt::TextWordWrap, label);
    }
}

void FloatingWindow::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        dragging_ = true;
        moved_ = false;
        pressGlobal_ = event->globalPosition().toPoint();
        dragOffset_ = pressGlobal_ - frameGeometry().topLeft();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void FloatingWindow::mouseMoveEvent(QMouseEvent* event)
{
    if (dragging_ && ((event->buttons() & Qt::LeftButton) || event->button() == Qt::LeftButton)) {
        const QPoint cur = event->globalPosition().toPoint();
        if ((cur - pressGlobal_).manhattanLength() >= 4)
            moved_ = true;
        move(cur - dragOffset_);
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void FloatingWindow::mouseReleaseEvent(QMouseEvent* event)
{
    if (dragging_ && event->button() == Qt::LeftButton) {
        dragging_ = false;
        if (moved_) {
            config_.position = pos();
            emit configChanged(config_);
        } else if (config_.kind == FloatingKind::ActionGrid) {
            const int idx = hitTestGridCell(event->position().toPoint());
            if (idx >= 0 && idx < config_.actionIds.size())
                emit actionTriggered(config_.actionIds[idx], config_.parameters);
        } else if (!config_.actionId.isEmpty()) {
            emit actionTriggered(config_.actionId, config_.parameters);
        }
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void FloatingWindow::contextMenuEvent(QContextMenuEvent* event)
{
    QMenu menu(this);
    auto* topAct = menu.addAction(QStringLiteral("窗口置顶"));
    topAct->setCheckable(true);
    topAct->setChecked(config_.topmost);
    connect(topAct, &QAction::toggled, this, [this](bool checked) {
        config_.topmost = checked;
        applyConfig(config_);
        show();
        emit configChanged(config_);
    });
    auto* closeAct = menu.addAction(QStringLiteral("关闭悬浮窗"));
    connect(closeAct, &QAction::triggered, this, [this] {
        hide();
        emit closeRequested(config_.id);
    });
    menu.exec(event->globalPos());
}

} // namespace ap
