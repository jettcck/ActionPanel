#pragma once
#include <QComboBox>
#include <QPainter>

namespace ap {
class ModuleCombo final : public QComboBox {
    void paintEvent(QPaintEvent* event) override
    {
        QComboBox::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor("#68717c"),1.1,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        const QPoint c(width()-14,height()/2);
        painter.drawLine(c+QPoint(-4,-2),c+QPoint(0,2));
        painter.drawLine(c+QPoint(0,2),c+QPoint(4,-2));
    }
};
} // namespace ap
