#pragma once

#include "model.h"
#include <QString>
#include <QVector>

namespace ap {

// Returns lowercase Pinyin initials for Chinese characters (GB2312 Level-1 via CP936)
// and preserves ASCII alphanumerics in lowercase.
QString pinyinInitials(const QString& text);

// A half-open range in the original UTF-16 text, including intervening punctuation.
struct PinyinSpan {
    qsizetype start=-1;
    qsizetype end=-1;
    explicit operator bool() const { return start>=0; }
};

// Each Han character can match itself, one initial or a whole syllable.
// Keep the preceding character available for phrase readings after a term boundary.
PinyinSpan matchPinyin(QStringView text,QStringView term,qsizetype from=0);

// Match space-separated terms in order, returning offsets in the original text.
PinyinSpan matchSearchWords(QStringView text,QStringView query);

// Computes relevance score (>0 if matched, 0 if not matched) for an action against query.
// Matches title, title and description Pinyin, description text,
// and step targets (program/file/URL).
int scoreActionSearch(const Action& action, const QString& query);

// Returns pointers to matching actions sorted by descending relevance score.
QVector<const Action*> searchActionsRanked(const QVector<Action>& actions, const QString& query);

} // namespace ap
