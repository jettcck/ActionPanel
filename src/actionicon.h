#pragma once
#include <QImage>
#include <QIcon>
#include <QString>
class QMimeData;
namespace ap {
struct Document;
bool embeddedActionIcon(const QString& path);
QString packIconBitmap(const QImage& image);
bool croppableIcon(const QString& path);
QImage cropIconSource(const QString& path);
QString fileActionIcon(const QString& value,bool folder,QString& error);
QString programActionIcon(const QString& path,QString& error);
bool canPasteActionIcon(const QMimeData* mime);
QString pastedActionIcon(const QMimeData* mime,QString& error);
bool fitsActionIcon(const Document& document,const QString& actionId,const QString& path,QString& error);
QImage loadActionIcon(const QString& path, QString* error = nullptr);
bool isVectorIcon(const QString& symbol);
QImage actionImage(const QString& path,const QString& symbol,const QString& defaultColor,QString* error=nullptr);
QIcon actionIcon(const QString& path,const QString& symbol,const QString& defaultColor=QStringLiteral("#696969"));
}
