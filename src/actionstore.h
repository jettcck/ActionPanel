#pragma once

#include "model.h"
#include <QString>

namespace ap {

class ActionStore {
public:
    explicit ActionStore(QString filePath);
    static QString defaultPath();
    QString filePath() const { return filePath_; }
    bool exists() const;
    bool load(Document& document, QString& error) const;
    bool save(const Document& document, QString& error) const;

private:
    QString filePath_;
};

} // namespace ap
