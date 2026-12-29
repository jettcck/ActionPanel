#pragma once
#include <QString>
#include <QVector>

namespace ap {
struct LookupMatch {
    QString title, subtitle, value;
    int rank;
};

struct LookupReply {
    QVector<LookupMatch> matches;
    QString error;
};

LookupReply searchManual(const QString& term,int limit);
LookupReply searchDictionary(const QString& term,int limit);
} // namespace ap
