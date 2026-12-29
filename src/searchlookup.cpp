#include "searchlookup.h"
#include "pinyinsearch.h"
#include <QCoreApplication>
#include <QFile>
#include <QRegularExpression>
#include <QtEndian>
#include <algorithm>

namespace ap {
namespace {
QString dataFile(const QString& name)
{
    return QCoreApplication::applicationDirPath()+"/search-data/"+name;
}

struct Topic {
    QString slug,title,section,initials;
};

QVector<Topic> loadManual()
{
    QFile file(dataFile("manual.tsv"));
    if (!file.open(QIODevice::ReadOnly) || file.size()>1024*1024) return {};
    const QRegularExpression slug(QStringLiteral(R"(^[A-Za-z0-9_-]{1,128}\z)"));
    QVector<Topic> topics;
    while (!file.atEnd()) {
        const auto fields=QString::fromUtf8(file.readLine()).trimmed().split('\t');
        if (fields.size()!=3 || !slug.match(fields[0]).hasMatch() || fields[1].isEmpty()) return {};
        topics.append({fields[0],fields[1],fields[2],pinyinInitials(fields[1])});
    }
    return topics;
}

struct Block {
    QByteArray first;
    qint64 offset,size;
};

QVector<Block> loadBlocks(QFile& file)
{
    const auto header=file.read(8);
    if (header.size()!=8 || !header.startsWith("APD1")) return {};
    const auto size=qFromBigEndian<quint32>(header.constData()+4);
    if (size==0 || size>1024*1024 || size+8>=file.size()) return {};
    const auto index=file.read(size);
    if (index.size()!=size || !index.endsWith('\n')) return {};
    QVector<Block> blocks;
    qint64 offset=8+size;
    for (const auto& line:index.chopped(1).split('\n')) {
        const auto fields=line.split('\t');
        if (fields.size()!=3 || fields[0].isEmpty() ||
            (!blocks.isEmpty() && fields[0]<=blocks.last().first)) return {};
        bool valid=false;
        const auto position=fields[1].toLongLong(&valid);
        if (!valid || position!=offset-8-size) return {};
        const auto bytes=fields[2].toLongLong(&valid);
        if (!valid || bytes<=4 || bytes>1024*1024 || bytes>file.size()-offset) return {};
        blocks.append({fields[0],offset,bytes});
        offset+=bytes;
    }
    if (offset!=file.size()) return {};
    return blocks;
}
} // namespace

LookupReply searchManual(const QString& term,int limit)
{
    static const auto topics=loadManual();
    if (topics.isEmpty()) return {{},QStringLiteral("文档目录不可用，请检查 search-data/manual.tsv")};
    LookupReply reply;
    if (limit<=0 || term.size()>256) return reply;
    const auto parts=term.simplified().split(' ',Qt::SkipEmptyParts);
    for (const auto& topic:topics) {
        int rank=920;
        for (const auto& part:parts) {
            const int score=topic.title.startsWith(part,Qt::CaseInsensitive) ? 920 :
                topic.title.contains(part,Qt::CaseInsensitive) ? 890 :
                topic.slug.compare(part,Qt::CaseInsensitive)==0 ? 910 :
                topic.initials.contains(part,Qt::CaseInsensitive) || matchPinyin(topic.title,part) ? 810 :
                topic.slug.contains(part,Qt::CaseInsensitive) ? 730 :
                topic.section.contains(part,Qt::CaseInsensitive) ? 610 : 0;
            rank=std::min(rank,score);
            if (!rank) break;
        }
        if (!rank) continue;
        if (topic.title.compare(term,Qt::CaseInsensitive)==0) rank=1000;
        reply.matches.append({topic.title,topic.section+"  ·  "+topic.slug,
                              "https://getquicker.net/KC/Manual/Doc/"+topic.slug,rank});
    }
    std::stable_sort(reply.matches.begin(),reply.matches.end(),[](const auto& a,const auto& b){return a.rank>b.rank;});
    if (reply.matches.size()>limit) reply.matches.resize(limit);
    return reply;
}

LookupReply searchDictionary(const QString& term,int limit)
{
    const auto text=term.simplified();
    if (limit<=0 || text.isEmpty() || text.size()>256 ||
        std::any_of(text.cbegin(),text.cend(),[](QChar ch){return ch.unicode()>127;})) return {};
    const auto prefix=text.toLatin1().toLower();
    const auto failed=[] {return LookupReply{{},QStringLiteral("离线词典不可用，请检查 search-data/english.apd")};};
    QFile file(dataFile("english.apd"));
    if (!file.open(QIODevice::ReadOnly)) return failed();
    static const auto blocks=loadBlocks(file);
    if (blocks.isEmpty() || blocks.last().offset+blocks.last().size!=file.size()) return failed();
    auto it=std::upper_bound(blocks.cbegin(),blocks.cend(),prefix,
        [](const QByteArray& word,const Block& block){return word<block.first;});
    if (it!=blocks.cbegin()) --it;
    LookupReply reply;
    // Decode only the block spanning the lower bound and any matching successors.
    for (;it!=blocks.cend();++it) {
        if (it->first>prefix && !it->first.startsWith(prefix)) break;
        if (!file.seek(it->offset)) return failed();
        const auto bytes=file.read(it->size);
        if (bytes.size()!=it->size || qFromBigEndian<quint32>(bytes.constData())>1024*1024) return failed();
        const auto raw=qUncompress(bytes);
        if (raw.isEmpty() || !raw.endsWith('\n')) return failed();
        for (const auto& line:raw.chopped(1).split('\n')) {
            const auto fields=line.split('\t');
            if (fields.size()!=3) return failed();
            const auto word=fields[0].toLower();
            if (word<prefix) continue;
            if (!word.startsWith(prefix)) return reply;
            const auto meaning=QString::fromUtf8(fields[2]).replace("\\n","\n");
            const auto phonetic=fields[1].isEmpty() ? QString() : "["+QString::fromUtf8(fields[1])+"]  ";
            reply.matches.append({QString::fromUtf8(fields[0]),phonetic+meaning.simplified(),meaning,
                                  word==prefix ? 1000 : 800});
            if (reply.matches.size()>=limit) return reply;
        }
    }
    return reply;
}
} // namespace ap
