#pragma once

#include "model.h"
#include <QString>
#include <QVector>

namespace ap {

// Returns lowercase Pinyin initials for Chinese characters (GB2312 Level-1 via CP936)
// and preserves ASCII alphanumerics in lowercase.
QString pinyinInitials(const QString& text);

// Computes relevance score (>0 if matched, 0 if not matched) for an action against query.
// Matches title, Pinyin initials of title, description, Pinyin initials of description,
// and step targets (program/file/URL).
int scoreActionSearch(const Action& action, const QString& query);

// Returns pointers to matching actions sorted by descending relevance score.
QVector<const Action*> searchActionsRanked(const QVector<Action>& actions, const QString& query);

} // namespace ap
