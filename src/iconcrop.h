#pragma once
#include <QString>
class QWidget;
class QImage;

namespace ap {
bool cropActionIcon(QWidget* owner,const QImage& source,QString& result);
}
