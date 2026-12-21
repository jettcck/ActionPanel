#pragma once
#include <QDateTime>
#include <QVariant>

namespace ap {
struct DateDuration {
    qint64 milliseconds = 0;
    bool operator==(const DateDuration&) const = default;
};
bool dateTimeValue(const QVariant& input, QDateTime& result);
bool parseDateTimeText(const QString& text, const QString& format, const QString& culture, QDateTime& result, QString& error);
QString formatDateTimeText(const QDateTime& value, const QString& format, const QString& culture, QString& error);
QString dateTimeText(const QDateTime& value);
QString durationText(DateDuration value);
bool temporalValue(const QVariant& value);
QVariant temporalProperty(const QVariant& value, const QString& member, QString& error);
QVariant temporalMethod(const QVariant& value, const QString& method, const QVariantList& args, QString& error);
QVariant temporalStatic(const QString& owner, const QString& member, const QVariantList& args, bool call, QString& error);
QVariant temporalBinary(const QVariant& left, const QVariant& right, const QString& op, QString& error);
}
Q_DECLARE_METATYPE(ap::DateDuration)
