#pragma once

#include <QColor>
#include <QJsonObject>
#include <QPoint>
#include <QSize>
#include <QString>
#include <QWidget>

namespace ap {

enum class FloatingKind { ActionButton, TextNote, TriggerOrb, ActionGrid };

struct FloatingWidgetConfig {
    QString id;
    FloatingKind kind = FloatingKind::ActionButton;
    QString title;
    QString text;
    QString actionId;
    QStringList actionIds; // multi-button grid page items
    int columns = 3;
    QString parameters;
    QString boundProcess;
    QPoint position{120, 120};
    QSize size{96, 42};
    int opacity = 92; // 20..100
    bool topmost = true;
    QString backgroundColor = QStringLiteral("#2b3240");
    QString textColor = QStringLiteral("#ffffff");
    bool operator==(const FloatingWidgetConfig&) const = default;
};

QJsonObject serializeFloatingConfig(const FloatingWidgetConfig& config);
bool deserializeFloatingConfig(const QJsonObject& obj, FloatingWidgetConfig& config, QString& error);

class FloatingWindow : public QWidget {
    Q_OBJECT
public:
    explicit FloatingWindow(const FloatingWidgetConfig& config, QWidget* parent = nullptr);
    const FloatingWidgetConfig& config() const { return config_; }
    void applyConfig(const FloatingWidgetConfig& config);
    void setTextContent(const QString& text);
    void setActionTitles(const QMap<QString, QString>& titles);
    bool matchesProcess(const QString& processName) const;
    void moveToPosition(const QPoint& pos);
    static QPoint defaultNotePosition(const QRect& available, const QSize& size, int index);

signals:
    void actionTriggered(const QString& actionId, const QString& parameters);
    void configChanged(const FloatingWidgetConfig& config);
    void closeRequested(const QString& id);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    QRectF gridCellRect(int index) const;
    int hitTestGridCell(const QPoint& localPos) const;
    FloatingWidgetConfig config_;
    QMap<QString, QString> actionTitles_;
    bool dragging_ = false;
    bool moved_ = false;
    QPoint dragOffset_;
    QPoint pressGlobal_;
};

} // namespace ap
