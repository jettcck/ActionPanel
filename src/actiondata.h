#pragma once
#include <QString>

namespace ap {
class ActionDataStore {
public:
    explicit ActionDataStore(QString directory);
    QString statePath(const QString& actionId) const;
    bool clear(const QString& actionId,QString& error,bool* stateRemoved = nullptr) const;
private:
    QString directory_;
};
}
