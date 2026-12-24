#pragma once
#include "model.h"

namespace ap {
bool copyActionPage(Document& document, const QString& sourcePageId, const QString& targetProfileId,
                    const QString& title, const QString& hostName, const QVector<int>& selectedSlots,
                    QString& createdPageId, QString& error);
bool movePageActions(Document& document, const QString& sourcePageId, const QString& targetPageId,
                     const QVector<int>& selectedSlots, QString& error);
}
