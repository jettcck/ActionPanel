#include "supersearch.h"
#include <QJsonDocument>
#include <QUrl>
#include <algorithm>

namespace ap {
namespace {
constexpr int maxRows = 256;
constexpr int maxMenuDepth = 8;

void parseCaption(QString text, QString& icon, QString& title, QString& description)
{
    text = text.trimmed();
    const auto close = text.indexOf(']');
    if (text.startsWith('[') && close > 0) {
        icon = text.mid(1,close-1);
        text = text.mid(close+1).trimmed();
    }
    // Match the final balanced group, retaining parentheses inside a tooltip.
    if (text.endsWith(')')) {
        int depth=0;
        for (qsizetype i=text.size()-1;i>0;--i) {
            if (text.at(i)==')') ++depth;
            else if (text.at(i)=='(' && --depth==0) {
                description=text.mid(i+1,text.size()-i-2);
                text.truncate(i);
                break;
            }
        }
    }
    title = text.trimmed();
}

QVector<SearchMenuItem> textMenu(const QString& raw)
{
    QVector<SearchMenuItem> menu;
    QVector<int> levels;
    int count = 0;
    for (const auto& line : raw.split('\n',Qt::SkipEmptyParts)) {
        QString text = line.trimmed();
        if (text.isEmpty() || text.startsWith("////")) continue;
        int indent = 0;
        while (indent < line.size() && line.at(indent).isSpace()) ++indent;
        if (text.startsWith("[+]") || text.startsWith("[-]")) {
            indent = text.at(1)=='-' ? 1 : 0;
            text = text.mid(3);
        }
        while (!levels.isEmpty() && levels.last() >= indent) levels.removeLast();
        if (levels.size() >= maxMenuDepth) continue;
        SearchMenuItem entry;
        entry.separator = text == "----";
        parseCaption(text.section('|',0,0), entry.icon, entry.title, entry.description);
        if (entry.title.isEmpty()) continue;
        entry.data = text.contains('|') ? text.section('|',1).trimmed() : entry.title;
        auto* siblings = &menu;
        for (int level=0; level<levels.size(); ++level) siblings = &siblings->last().children;
        siblings->append(entry);
        levels.append(indent);
        if (++count == maxRows) break;
    }
    return menu;
}

QJsonValue field(const QJsonObject& object, const QString& key)
{
    if (object.contains(key)) return object.value(key);
    for (auto i=object.begin(); i!=object.end(); ++i)
        if (i.key().compare(key,Qt::CaseInsensitive)==0) return i.value();
    return QJsonValue::Undefined;
}

QVector<SearchMenuItem> jsonMenu(const QJsonArray& array, int depth, int& remaining)
{
    QVector<SearchMenuItem> menu;
    if (depth >= maxMenuDepth) return menu;
    for (const auto& child : array) {
        if (remaining <= 0) break;
        --remaining;
        const auto o = child.toObject();
        SearchMenuItem entry;
        entry.separator = field(o,"IsSeparator").toBool();
        entry.title = field(o,"Title").toString().trimmed();
        if (!entry.separator && entry.title.isEmpty()) continue;
        entry.description = field(o,"Description").toString();
        entry.icon = field(o,"Icon").toString();
        entry.data = field(o,"Data").toString();
        entry.children = jsonMenu(field(o,"Children").toArray(),depth+1,remaining);
        menu.append(entry);
    }
    return menu;
}

QString decode(const QString& value)
{
    return QUrl::fromPercentEncoding(value.toUtf8().replace('+',' '));
}
}

QVector<SearchResultItem> SuperSearchEngine::parseRealtimeResults(const QString& result, QString& error)
{
    error.clear();
    QVector<SearchResultItem> rows;
    if (result.size()>1024*1024) {
        error = QStringLiteral("动作返回内容过长");
        return rows;
    }
    const auto body = result.trimmed();
    const auto append = [&](SearchResultItem item) {
        if (item.title.isEmpty()) return;
        item.kind = SearchResultKind::Realtime;
        item.operation = item.operation.trimmed().toLower();
        item.dataType = item.dataType.trimmed().toLower();
        item.badge = item.dataType=="path" ? QStringLiteral("路径") :
                     item.dataType=="text" ? QStringLiteral("文本") : QStringLiteral("结果");
        rows.append(std::move(item));
    };
    if (body.startsWith('{')) {
        const auto doc = QJsonDocument::fromJson(body.toUtf8());
        const auto items = field(doc.object(),"Items");
        if (!items.isArray()) {
            error = QStringLiteral("搜索结果 JSON 需要 Items 数组");
            return rows;
        }
        for (const auto& value : items.toArray()) {
            const auto o = value.toObject();
            if (field(o,"IsSeparator").toBool()) continue;
            SearchResultItem item;
            item.title = field(o,"Title").toString().trimmed();
            item.subtitle = field(o,"Description").toString();
            item.payload = field(o,"Data").toString();
            item.dataType = field(o,"DataType").toString();
            item.operation = field(o,"Operation").toString();
            item.icon = field(o,"Icon").toString();
            item.secondaryIcon = field(o,"SecondaryIcon").toString();
            item.noHide = field(o,"NoHide").toBool();
            item.score = field(o,"Score").toInt();
            int remaining = maxRows;
            item.contextMenu = jsonMenu(field(o,"Children").toArray(),0,remaining);
            append(std::move(item));
        }
        std::stable_sort(rows.begin(),rows.end(),[](const auto& a,const auto& b){return a.score>b.score;});
        if (rows.size()>maxRows) rows.resize(maxRows);
    } else {
        for (const auto& line : body.split('\n',Qt::SkipEmptyParts)) {
            const auto split = line.indexOf('|');
            if (split<1) continue;
            SearchResultItem item;
            parseCaption(line.left(split),item.icon,item.title,item.subtitle);
            for (const auto& pair : line.mid(split+1).trimmed().split('&')) {
                const auto eq = pair.indexOf('=');
                if (eq<1) continue;
                const auto key = decode(pair.left(eq)).toLower();
                const auto data = decode(pair.mid(eq+1));
                if (key=="data") item.payload = data;
                else if (key=="datatype") item.dataType = data;
                else if (key=="operation") item.operation = data;
                else if (key=="menu") item.contextMenu = textMenu(data);
                else if (key=="nohide") item.noHide = data=="1" || data.compare("true",Qt::CaseInsensitive)==0;
            }
            append(std::move(item));
            if (rows.size()==maxRows) break;
        }
        if (!body.isEmpty() && rows.isEmpty()) error = QStringLiteral("未识别动作返回的搜索结果");
    }
    return rows;
}
} // namespace ap
