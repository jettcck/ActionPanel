#include "pinyinsearch.h"

#include <algorithm>
#include <array>
#include <QVarLengthArray>
#include <QHash>
#include <windows.h>

namespace ap {
namespace {

// Standard GB2312 Level-1 Pinyin initial boundary table (GBK 16-bit big-endian codes)
// Plus common GB2312 Level-2 characters frequently used in Chinese UI labels.
char gbkCodeToInitial(quint16 code)
{
    static constexpr struct { quint16 start; char letter; } kBoundaries[] = {
        {0xB0A1, 'a'}, {0xB0C5, 'b'}, {0xB2C1, 'c'}, {0xB4EE, 'd'},
        {0xB6EA, 'e'}, {0xB7A2, 'f'}, {0xB8C1, 'g'}, {0xB9FE, 'h'},
        {0xBBF7, 'j'}, {0xBFA6, 'k'}, {0xC0AC, 'l'}, {0xC2E8, 'm'},
        {0xC4C3, 'n'}, {0xC5B6, 'o'}, {0xC5BE, 'p'}, {0xC6DA, 'q'},
        {0xC8BB, 'r'}, {0xC8F6, 's'}, {0xCBFA, 't'}, {0xCDDA, 'w'},
        {0xCEF4, 'x'}, {0xD1B9, 'y'}, {0xD4D1, 'z'}
    };
    if (code >= 0xB0A1 && code <= 0xD7F9) {
        char result = 'a';
        for (const auto& entry : kBoundaries) {
            if (code >= entry.start)
                result = entry.letter;
            else
                break;
        }
        return result;
    }
    // Common Level-2 GB2312 characters (e.g. 浏=0xE4AF)
    switch (code) {
    case 0xE4AF: return 'l'; // 浏
    case 0xD8A1: return 'y'; // 亍
    default: return 0;
    }
}

// Each Han character has one preferred, toneless reading. A view points
// into a static literal, so the index is shared by all search threads.
QStringView reading(QChar ch)
{
    static const auto index=[] {
        static constexpr struct { QStringView key, characters; } groups[] = {
#include "pinyindata.inc"
        };
        std::array<quint16,0xa000-0x3400> ids{};
        for (quint16 i=0;i<std::size(groups);++i)
            for (const auto c:groups[i].characters) ids[c.unicode()-0x3400]=i+1;
        return std::pair{ids,groups};
    }();
    const auto code=ch.unicode();
    if (code<0x3400 || code>0x9fff) return {};
    const auto id=index.first[code-0x3400];
    return id ? index.second[id-1].key : QStringView{};
}

// Key by adjacent code units. The two positions have separate maps so
// a second query word can still see the character immediately before it.
QStringView phraseReading(QStringView text,qsizetype i)
{
    const auto key=[](QChar left,QChar right) {
        return (quint32(left.unicode())<<16) | right.unicode();
    };
    static const auto pairs=[&] {
        static constexpr struct { QStringView word; int position; QStringView py; } rules[] = {
#include "pinyinphrases.inc"
        };
        std::array<QHash<quint32,QStringView>,2> index;
        for (const auto& rule:rules)
            index[rule.position].insert(key(rule.word[0],rule.word[1]),rule.py);
        return index;
    }();
    const auto ch=text[i];
    if (i>0) {
        const auto prev=pairs[1].value(key(text[i-1],ch));
        if (!prev.isEmpty()) return prev;
    }
    return i+1<text.size() ? pairs[0].value(key(ch,text[i+1])) : QStringView{};
}

} // namespace

PinyinSpan matchPinyin(QStringView text,QStringView term,qsizetype from)
{
    if (from<0 || from>=text.size() || term.isEmpty() || term.size()>(text.size()-from)*6) return {};
    const auto han=[](QChar c) { return c.unicode()>=0x3400 && c.unicode()<=0x9fff; };
    for (const auto c:term)
        if (!han(c) && (c.unicode()>=128 || !c.isLetterOrNumber())) return {};

    // At each character boundary keep only the earliest start reaching
    // each query offset. Descending updates cannot reuse a character.
    QVarLengthArray<qsizetype,64> starts(term.size()+1);
    std::fill(starts.begin(),starts.end(),-1);
    qsizetype last=0;
    for (qsizetype i=from;i<text.size();++i) {
        const auto c=text[i];
        const auto py=reading(c);
        if (py.isEmpty() && !han(c) && !(c.unicode()<128 && c.isLetterOrNumber())) {
            if (c.isLetterOrNumber()) {
                std::fill_n(starts.begin(),last+1,-1);
                last=0;
            }
            continue;
        }
        const auto first=py.isEmpty() ? c.toLower() : py[0];
        const auto extra=py.isEmpty() ? QStringView{} : phraseReading(text,i);
        const auto accepts=[&](QChar ch) {
            return ch==c || ch==first || (!extra.isEmpty() && ch==extra[0]);
        };
        if (!last && !accepts(term[0].toLower())) continue;
        starts[0]=i;
        const auto bound=last;
        last=0;
        for (qsizetype j=bound;j>=0;--j) {
            const auto start=starts[j];
            starts[j]=-1;
            if (start<0 || !accepts(term[j].toLower())) continue;
            const auto advance=[&](qsizetype end) {
                auto& slot=starts[end];
                if (slot<0 || start<slot) slot=start;
                last=std::max(last,end);
            };
            advance(j+1);
            if (py.size()>1 && term.sliced(j).startsWith(py,Qt::CaseInsensitive))
                advance(j+py.size());
            if (extra.size()>1 && term.sliced(j).startsWith(extra,Qt::CaseInsensitive))
                advance(j+extra.size());
        }
        if (last==term.size()) return {starts[last],i+1};
    }
    return {};
}

QString pinyinInitials(const QString& text)
{
    QString out;
    out.reserve(text.size());
    for (const QChar ch : text) {
        const ushort u = ch.unicode();
        if (u < 128) {
            if (ch.isLetterOrNumber())
                out.append(ch.toLower());
            continue;
        }
        wchar_t wc = static_cast<wchar_t>(u);
        char gbk[4]{};
        const int len = WideCharToMultiByte(936, 0, &wc, 1, gbk, sizeof(gbk), nullptr, nullptr);
        if (len == 2) {
            const quint16 code = (static_cast<quint16>(static_cast<uchar>(gbk[0])) << 8)
                | static_cast<quint16>(static_cast<uchar>(gbk[1]));
            const char initial = gbkCodeToInitial(code);
            if (initial != 0)
                out.append(QLatin1Char(initial));
        }
    }
    return out;
}

PinyinSpan matchSearchWords(QStringView text,QStringView query)
{
    PinyinSpan range;
    qsizetype next=0;
    while (!query.isEmpty()) {
        query=query.trimmed();
        if (query.isEmpty()) break;
        const auto space=query.indexOf(u' ');
        const auto word=space<0 ? query : query.first(space);
        const auto literal=text.indexOf(word,next,Qt::CaseInsensitive);
        const auto phonetic=matchPinyin(text,word,next);
        // The earliest end leaves the most room for subsequent words.
        if (phonetic && (literal<0 || phonetic.end<literal+word.size())) {
            if (!range) range.start=phonetic.start;
            next=phonetic.end;
        } else if (literal>=0) {
            if (!range) range.start=literal;
            next=literal+word.size();
        } else return {};
        range.end=next;
        if (space<0) break;
        query=query.sliced(space+1);
    }
    return range;
}

int scoreActionSearch(const Action& action, const QString& rawQuery)
{
    const QString query = rawQuery.trimmed();
    if (query.isEmpty())
        return 100;

    const QString qLower = query.toLower();
    const QString titleLower = action.title.toLower();
    if (titleLower == qLower)
        return 1000;
    if (titleLower.startsWith(qLower))
        return 850;
    if (titleLower.contains(qLower))
        return 700;

    const QString titlePy = pinyinInitials(action.title);
    if (!titlePy.isEmpty()) {
        if (titlePy == qLower)
            return 650;
        if (titlePy.startsWith(qLower))
            return 600;
        if (titlePy.contains(qLower))
            return 520;
    }

    if (const auto span=matchSearchWords(action.title,qLower))
        return span.start==0 ? (span.end==action.title.size() ? 650 : 600) : 520;

    const QString descLower = action.description.toLower();
    if (descLower.contains(qLower))
        return 400;

    const QString descPy = pinyinInitials(action.description);
    if (descPy.contains(qLower) || matchSearchWords(action.description,qLower))
        return 320;

    for (const auto& step : action.steps) {
        if (step.value.contains(query, Qt::CaseInsensitive)
            || ((step.type == StepType::OpenProgram || step.type == StepType::OpenFile || step.type == StepType::OpenFolder)
                && step.parameters.value("fallbackPath").contains(query, Qt::CaseInsensitive))
            || step.parameters.value("url").contains(query, Qt::CaseInsensitive)
            || step.parameters.value("path").contains(query, Qt::CaseInsensitive)) {
            return 220;
        }
    }
    return 0;
}

QVector<const Action*> searchActionsRanked(const QVector<Action>& actions, const QString& query)
{
    struct Ranked {
        const Action* action;
        int score;
        int index;
    };
    QVector<Ranked> hits;
    hits.reserve(actions.size());
    for (int i = 0; i < actions.size(); ++i) {
        const int s = scoreActionSearch(actions[i], query);
        if (s > 0)
            hits.append({&actions[i], s, i});
    }
    std::stable_sort(hits.begin(), hits.end(), [](const Ranked& a, const Ranked& b) {
        if (a.score != b.score)
            return a.score > b.score;
        return a.index < b.index;
    });
    QVector<const Action*> result;
    result.reserve(hits.size());
    for (const auto& h : hits)
        result.append(h.action);
    return result;
}

} // namespace ap
