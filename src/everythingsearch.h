#pragma once
#include "supersearch.h"
#include <QByteArrayView>

namespace ap {
struct EverythingReply {
    QVector<LocalFileEntry> files;
    QString error;
};

QString everythingExpression(const QString& term, const QString& condition,
                             const QString& directory, const QString& exclusions);
EverythingReply parseEverythingReply(QByteArrayView bytes, const QString& exclusions);
EverythingReply queryEverything(const QString& term, const QString& condition, const SearchExtension& settings,
                                platform::Window target, const std::shared_ptr<std::atomic_bool>& cancelled,
                                const QString& instance = {});
} // namespace ap
