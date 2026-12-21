#pragma once
#include "circlemodel.h"
#include <QImage>
#include <QTimer>
#include <QWidget>
class QMimeData;

namespace ap {
class CircleWindow : public QWidget {
    Q_OBJECT
public:
    explicit CircleWindow(bool editing = false, QWidget* parent = nullptr);
    void setDocument(const Document& document);
    void setProfile(const QString& profileId);
    void setDisplay(CircleDisplay display);
    CircleDisplay display() const { return display_; }
    int selectedPosition() const { return selected_; }
    QPointF positionCenter(int position) const;
    bool presentAt(QPoint point, const QString& profileId, bool clickToSelect = false);
    void track(QPoint globalPoint);
    void release(bool actionMenu = false, bool debug = false);
    bool trigger(const QString& input);
    void cancel();
signals:
    void runRequested(const QString& actionId, const QString& parameters, bool debug);
    void quickActionRequested(const ap::QuickAction& action);
    void actionMenuRequested(const QString& actionId, const QPoint& point);
    void positionRequested(int position, const QPoint& point, bool contextMenu);
    void positionMoved(int from, int to, bool copy);
    void actionDropped(int position, const QString& actionId);
    void dismissed();
protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
private:
    qreal radius() const;
    int hit(QPointF point) const;
    const CirclePosition* selection() const;
    void choose(int position);
    QuickAction resolvedOperation(QuickAction operation, const QString& input = {}) const;
    void invoke(const QuickAction& operation, bool debug = false);
    Document document_;
    QString profileId_ = QStringLiteral("global");
    CircleDisplay display_ = CircleDisplay::Merged;
    QTimer timeout_;
    int selected_ = -1;
    int pressed_ = -1;
    QPoint pressPoint_;
    bool editing_ = false;
    bool repeated_ = false;
    bool clickToSelect_ = false;
    QImage background_;
};
}
