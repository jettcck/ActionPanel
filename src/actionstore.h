#pragma once

#include "model.h"
#include <QDateTime>
#include <QString>

namespace ap {

class ActionStore {
public:
    explicit ActionStore(QString filePath);
    static QString defaultPath();
    QString filePath() const { return filePath_; }
    bool exists() const;
    static constexpr qint64 MaxBytes = 8 * 1024 * 1024;
    static bool decode(const QByteArray& bytes, Document& document, QString& error);
    bool load(Document& document, QString& error) const;
    bool save(const Document& document, QString& error, const QDateTime& keepTime = {}) const;

private:
    QString filePath_;
};

} // namespace ap
