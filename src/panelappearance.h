#pragma once
#include <QImage>
#include <QString>
namespace ap {
QImage loadPanelBackground(const QString& path, QString* error = nullptr);
}
