#pragma once
#include <QByteArray>
#include <QList>
#include <QString>
#include <QUrl>

namespace ap {
struct SharedParameter {
    QString name;
    QString type;
    QString description;
    bool output = false;
};

struct SharedProgram {
    QString id;
    QString title;
    QString description;
    QString author;
    QString updated;
    QList<SharedParameter> parameters;
    bool hasDetails = false;
};

struct SharedProgramPage {
    QList<SharedProgram> entries;
    bool hasNext = false;
};

// This catalogue contains public metadata only, never executable workflow steps.
namespace shared {
inline constexpr qsizetype maxPageBytes = 2*1024*1024;
inline constexpr int maxQueryLength = 256;
QUrl searchUrl(const QString& keyword, int page=1);
QUrl programUrl(const QString& id);
QString programId(const QUrl& url);
bool readPage(const QByteArray& content, int page, SharedProgramPage& result, QString& error);
bool readProgram(const QByteArray& content, const QString& id, SharedProgram& result, QString& error);
}
}
