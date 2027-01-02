#pragma once
#include <QCheckBox>
#include <QPainter>
#include <QStyleOptionButton>

namespace ap {
// The basic editor paints the indicator background in its style sheet.
class OptionCheckBox : public QCheckBox {
public:
    using QCheckBox::QCheckBox;
protected:
    void paintEvent(QPaintEvent* event) override
    {
        QCheckBox::paintEvent(event);
        if(!isChecked())return;
        QStyleOptionButton option;
        initStyleOption(&option);
        const auto box=style()->subElementRect(QStyle::SE_CheckBoxIndicator,&option,this);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.translate(box.center());
        painter.setPen(QPen(Qt::white,1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        painter.drawPolyline(QPolygonF{{-4.5,0},{-1,3.25},{5,-3.5}});
    }
};
} // namespace ap
