#pragma once
#include <QImage>
#include <QIcon>
#include <QString>
namespace ap {
QImage loadActionIcon(const QString& path, QString* error = nullptr);
QIcon actionIcon(const QString& path,const QString& symbol);
}
