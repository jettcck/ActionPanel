#pragma once

#include "gesturemodel.h"
#include <QPoint>
#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>

namespace ap {
class GestureWindow : public QWidget {
    Q_OBJECT
public:
    explicit GestureWindow(QWidget* parent = nullptr);
    void setDocument(const Document& document);
    void begin(const QPoint& point, const QString& profileId);
    void track(const QPoint& point);
    void input(const QString& input);
    void release();
    void cancel();
    bool active() const { return active_; }
signals:
    void runRequested(const QString& actionId, const QString& parameters);
    void quickActionRequested(const ap::QuickAction& action);
    void dismissed();
protected:
    void paintEvent(QPaintEvent* event) override;
private:
    void rematch();
    void invoke(const QuickAction& operation);
    void finishVisual();
    QRect virtualGeometry() const;
    Document document_;
    QString profileId_ = QStringLiteral("global");
    QVector<QPointF> points_;
    QVector<GestureMatch> matches_;
    QString matchedId_;
    bool active_ = false;
    bool invoked_ = false;
    bool hintVisible_ = false;
    QTimer hintTimer_;
    QTimer fadeTimer_;
    QElapsedTimer fadeClock_;
    qreal visualOpacity_ = 1.0;
};
}
