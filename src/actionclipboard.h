#pragma once
#include "model.h"

namespace ap {
class ActionClipboard {
public:
    static bool copy(const Document& document, const QString& actionId, const QString& scope,
                     const QString& pageId, int slot, bool cut, QString& error);
    static bool copy(const Action& action, QString& error);
    static bool available();
    static bool paste(Document& document, const QString& scope, const QString& pageId, int slot, QString& error);
};
}
