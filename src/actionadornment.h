#pragma once
#include <QImage>
#include <QJsonObject>
#include <QMap>
#include <QMetaType>
#include <QString>

class QPainter;

namespace ap {
struct ActionAdornment {
    QString text;
    QString background = QStringLiteral("#ff0000");
    QString foreground = QStringLiteral("#ffffff");
    QString icon;
    QString extraMenu;
    bool operator==(const ActionAdornment&) const = default;
};
bool validBadgeIcon(const QString& specification);
QImage badgeIcon(const QString& specification, int size);
void paintActionBadges(QPainter& painter,const QRect& bounds,const ActionAdornment& value,int iconOffset=2);
class AdornmentStore {
public:
    explicit AdornmentStore(QString directory = {});
    QString filePath() const;
    bool load(QMap<QString,ActionAdornment>& adornments, QString& error) const;
    bool setText(const QString& actionId,const QString& text,const QString& background,const QString& foreground,
                 ActionAdornment& result,QString& error) const;
    bool setIcon(const QString& actionId,const QString& icon,ActionAdornment& result,QString& error) const;
    bool setExtraMenu(const QString& actionId,const QString& menu,ActionAdornment& result,QString& error) const;
private:
    bool update(const QString& actionId,const QJsonObject& fields,ActionAdornment& result,QString& error) const;
    QString directory_;
};
}
Q_DECLARE_METATYPE(ap::ActionAdornment)
