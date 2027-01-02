#pragma once
#include <QImage>
#include <QIcon>
#include <QString>
namespace ap {
QImage loadActionIcon(const QString& path, QString* error = nullptr);
bool isVectorIcon(const QString& symbol);
QImage actionImage(const QString& path,const QString& symbol,const QString& defaultColor,QString* error=nullptr);
QIcon actionIcon(const QString& path,const QString& symbol,const QString& defaultColor=QStringLiteral("#696969"));
}
