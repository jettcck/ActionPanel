#pragma once
#include "actionadornment.h"

#include <QColor>
#include <QJsonObject>
#include <QPoint>
#include <QPointer>
#include <QSize>
#include <QString>
#include <QWidget>
#include <QTimer>
#include <functional>

class QPushButton;
class QMenu;

namespace ap {

enum class FloatingKind { ActionButton, TextNote, TriggerOrb, ActionGrid };

struct FloatingWidgetConfig {
    QString id;
    FloatingKind kind = FloatingKind::ActionButton;
    QString title;
    QString text;
    QString actionId;
    QStringList actionIds; // manually configured grid
    QString pageId; // linked page, resolved against the current document
    QString sourcePageId; // origin of a single button, not a linked page
    bool pinned = false;
    bool panelButton = false;
    QString attachedTo;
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
    void setActionTitles(const QMap<QString,QString>& titles,const QMap<QString,QImage>& images={});
    using TileFactory = std::function<QPushButton*(QWidget*,const QString&)>;
    void setPanelContent(const QString& title, const QStringList& ids, const TileFactory& createTile);
    void setActiveProcess(const QString& process);
    void setActionsEnabled(bool enabled);
    void setAdornments(const QMap<QString,ActionAdornment>& values);
    bool acceptsMenuChoice(const QMenu* menu) const;
    void setPlacement(const QPoint& position,const QString& attachedTo);
    void setPanelBackground(const QColor& color,const QImage& image,int opacity);
    bool isCollapsed() const { return !config_.pageId.isEmpty() && !expanded_; }
    bool matchesProcess(const QString& processName) const;
    void moveToPosition(const QPoint& pos);
    static QPoint defaultNotePosition(const QRect& available, const QSize& size, int index);

signals:
    void populateActionMenu(QMenu* menu,const QString& actionId);
    void actionTriggered(const QString& actionId, const QString& parameters);
    void editRequested(const QString& actionId);
    void debugRequested(const QString& actionId,const QString& parameters);
    void movePreview(const QString& id,const QPoint& position);
    void moveCancelled();
    void configChanged(const FloatingWidgetConfig& config);
    void closeRequested(const QString& id);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void enterEvent(QEnterEvent*) override;
    void leaveEvent(QEvent*) override;
    void hideEvent(QHideEvent*) override;
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    void expandPage(bool expand);
    void refreshBinding();
    void toggleBinding();
    void requestClose();
    void beginMove(const QPoint& global);
    void dragTo(const QPoint& global);
    void endMove();
    void activate(const QString& id, Qt::KeyboardModifiers modifiers);
    QString actionAt(const QPoint& point) const;
    void dismissMenu();
    QRectF gridCellRect(int index) const;
    int hitTestGridCell(const QPoint& localPos) const;
    FloatingWidgetConfig config_;
    QMap<QString,QString> actionTitles_;
    QMap<QString,QImage> actionImages_;
    QMap<QString,ActionAdornment> adornments_;
    QPointer<QMenu> openMenu_;
    bool actionsEnabled_=true;
    QString activeProcess_;
    QColor panelColor_{"#cecece"};
    QImage panelImage_;
    int imageOpacity_=100;
    QWidget* content_ = nullptr;
    QPushButton *binding_ = nullptr, *pin_ = nullptr;
    QTimer collapseTimer_;
    bool expanded_ = false;
    bool dragging_ = false;
    bool moved_ = false;
    QPoint dragOffset_;
    QPoint pressGlobal_;
};

} // namespace ap
