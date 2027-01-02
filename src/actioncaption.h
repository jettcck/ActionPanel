#pragma once
#include <QFont>
#include <QString>
#include <QSize>

namespace ap {
QString actionCaption(const QString& value);
struct CaptionLayout {
    QString text;
    QFont font;
    int height=0;
};
CaptionLayout fitCaption(const QString& value,const QSize& area,QFont font,bool shrink=true);
}
