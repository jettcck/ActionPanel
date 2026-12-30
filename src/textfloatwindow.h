#pragma once
#include "model.h"
#include <QTimer>
#include <QWidget>

namespace ap {
class PaletteWindow;

// The page list and marker position belong to this machine, outside the synced document.
class TextFloatWindow final : public QWidget {
    Q_OBJECT
public:
    explicit TextFloatWindow(PaletteWindow& palette);
    void load(const QString& path);
    bool addPage(const QString& id);
    bool resetPosition();
    void present(const QPoint& anchor);
    TextFloatMode mode() const { return mode_; }
signals:
    void modeChanged(ap::TextFloatMode mode);
    void disabled();
    void runRequested(const QString& id);
    void saveFailed(const QString& error);
protected:
    void enterEvent(QEnterEvent*) override;
    void leaveEvent(QEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void hideEvent(QHideEvent*) override;
    void paintEvent(QPaintEvent*) override;
private:
    bool save(const QStringList& ids, TextFloatMode mode, const QPoint& offset);
    QStringList visiblePages() const;
    void expand();
    void displayPage(const QString& id);
    void place(const QPoint& point);
    PaletteWindow& palette_;
    QString file_;
    QStringList pages_;
    QString current_;
    TextFloatMode mode_=TextFloatMode::Selection;
    QPoint offset_{12,-30};
    QPoint anchor_, press_, origin_;
    QRect area_;
    bool pressed_=false, dragging_=false;
    QWidget* content_=nullptr;
    QTimer expandTimer_, dismissTimer_;
};
}
