#include "searchextensions.h"
#include <QJsonArray>
#include <QDir>
#include <QRegularExpression>
#include <QSet>

namespace ap {
const QVector<SearchSource>& searchSources()
{
    static const QVector<SearchSource> sources{
        {"actions",QStringLiteral("本地动作"),QStringLiteral("搜索动作名称、描述和拼音"),{true,true}},
        {"settings",QStringLiteral("ActionPanel 设置"),QStringLiteral("搜索设置页"),{true,true,100,1,{},{{"sz "}}}},
        {"system",QStringLiteral("Windows 设置"),QStringLiteral("搜索系统设置项"),{true,false,100,1,{},{{"#"}}}},
        {"programs",QStringLiteral("Windows 应用程序"),QStringLiteral("搜索开始菜单、绿色软件目录和 PATH 中的程序"),{true,false,100,1,{},{{"#"}}}},
        {"windows",QStringLiteral("窗口"),QStringLiteral("查找已打开的窗口"),{true,false,100,1,{},{{"<"}}}},
        {"calculator",QStringLiteral("计算器"),QStringLiteral("计算表达式或换算单位"),{true,true,100,1,{},{{"="}}}},
        {"bookmarks",QStringLiteral("浏览器书签"),QStringLiteral("搜索本机书签名称和网址"),{true,true,100,1,{},{{"##"},{"@"}}}},
        {"files",QStringLiteral("文件和文件夹"),QStringLiteral("按名称、路径、拼音或扩展名筛选"),
            {true,true,100,1,{},{{"f "},{"fd ","folder"},{"fi ","file"},{"fw ","ext:doc;docx;docm;dotx"},
                                {"fx ","ext:xls;xlsx;xlsm;xlsb;csv"},{"fpdf ","ext:pdf"},
                                {"ff ","pinyin"},{"ffw ","pinyin ext:doc;docx;docm;dotx"}}}}
    };
    return sources;
}

SearchExtensions defaultSearchExtensions()
{
    static const auto defaults=[] {
        SearchExtensions settings;
        for (const auto& source:searchSources()) settings.insert(source.key,source.defaults);
        return settings;
    }();
    return defaults;
}

QString visibleTrigger(QString value)
{
    return value.replace(' ',QChar(0x23B5));
}

bool parseProgramFolders(const QString& text,QVector<QPair<QString,int>>& roots,QString& error)
{
    if (text.size()>65536 || text.count('\n')>=128 || text.contains(QChar::Null)) {
        error=QStringLiteral("绿色软件文件夹最多 128 行，共 65536 个字符。");
        return false;
    }
    QVector<QPair<QString,int>> parsed;
    int number=0;
    const auto lines=text.split('\n');
    for (const auto& item:lines) {
        ++number;
        const auto line=item.trimmed();
        if (line.isEmpty()) continue;
        const auto parts=line.split('|');
        const auto path=QDir::fromNativeSeparators(parts.first().trimmed());
        bool ok=false;
        const auto depth=parts.value(1).trimmed().toInt(&ok);
        if (parts.size()!=2 || !ok || depth<0 || depth>32 || path.startsWith(':') ||
            !QDir::isAbsolutePath(path) || path.contains('"') || path.contains('\r') ||
            path.contains('*') || path.contains('?') || path.startsWith("//./")) {
            error=QStringLiteral("第 %1 行请填写“绝对路径|扫描深度”，深度为 0 到 32。").arg(number);
            return false;
        }
        parsed.append({QDir::cleanPath(path),depth});
    }
    roots=parsed;
    return true;
}

bool validSearchExtension(const QString& key,const SearchExtension& settings,QString& error)
{
    if (key=="programs") {
        QVector<QPair<QString,int>> roots;
        if (!parseProgramFolders(settings.programFolders,roots,error)) return false;
    }
    const auto validCondition=[&](const QString& condition) {
        static const QRegularExpression filter(QStringLiteral(
            R"(^(?:pinyin(?: |$))?(?:file:?|folder:?|ext:\.?[\p{L}\p{N}_+-]+(?:;\.?[\p{L}\p{N}_+-]+)*;?)?\z)"),
            QRegularExpression::CaseInsensitiveOption);
        return condition.isEmpty() || (key=="files" && condition.size()<=256 && filter.match(condition).hasMatch());
    };
    if (settings.priority<1 || settings.priority>10000 || settings.minimum<0 || settings.minimum>64 ||
        settings.triggers.size()>32 || !validCondition(settings.condition)) {
        error=QStringLiteral("请检查优先级、最少字符数或条件参数，触发词最多 32 个。");
        return false;
    }
    QSet<QString> seen;
    for (const auto& trigger:settings.triggers) {
        const auto word=trigger.prefix.toCaseFolded();
        if (word.isEmpty() || word.size()>32 || word.front().isSpace() || word.contains(QChar(0x23B5)) ||
            word.contains(QRegularExpression(QStringLiteral("[\\x00-\\x1f]"))) || word.startsWith('>') ||
            word.startsWith("li:") || word.startsWith("le:") || seen.contains(word.trimmed())) {
            error=QStringLiteral("请填写不重复的触发词，最多 32 个字符，不能以空格、>、li: 或 le: 开头。");
            return false;
        }
        if (trigger.priority<1 || trigger.priority>10000 || !validCondition(trigger.condition)) {
            error=QStringLiteral("请检查触发词的条件参数和优先级。");
            return false;
        }
        seen.insert(word.trimmed());
    }
    return true;
}

bool searchWordConflict(const SearchExtensions& settings,const QMap<QString,QString>& words,QString& error)
{
    for (const auto& source:settings) for (const auto& rule:source.triggers) {
        if (words.contains(rule.prefix.trimmed().toCaseFolded())) {
            error=QStringLiteral("触发词与动作直达词重复，请修改其中一项。");
            return true;
        }
    }
    return false;
}

QJsonObject serializeSearchExtensions(const SearchExtensions& settings)
{
    QJsonObject result;
    for (auto it=settings.cbegin();it!=settings.cend();++it) {
        QJsonArray triggers;
        for (const auto& rule:it->triggers)
            triggers.append(QJsonObject{{"prefix",rule.prefix},{"condition",rule.condition},{"priority",rule.priority}});
        QJsonObject record{{"enabled",it->enabled},{"global",it->global},{"minimum",it->minimum},
            {"priority",it->priority},{"condition",it->condition},{"triggers",triggers}};
        if (it.key()=="programs") {
            record.insert("indexPath",it->indexPath);
            record.insert("programFolders",it->programFolders);
        }
        result.insert(it.key(),record);
    }
    return result;
}

bool deserializeSearchExtensions(const QJsonValue& json,SearchExtensions& out,QString& error)
{
    auto next=defaultSearchExtensions();
    const auto invalid=[&]{error=QStringLiteral("搜索扩展配置格式无效。");return false;};
    if (!json.isObject()) return invalid();
    const auto entries=json.toObject();
    for (auto it=entries.begin();it!=entries.end();++it) {
        const auto obj=it.value().toObject();
        if (!next.contains(it.key()) || !obj["enabled"].isBool() || !obj["global"].isBool() ||
            !obj["condition"].isString() || !obj["triggers"].isArray() || obj["triggers"].toArray().size()>32)
            return invalid();
        auto& s=next[it.key()];
        if (it.key()=="programs") {
            if ((obj.contains("indexPath") && !obj["indexPath"].isBool()) ||
                (obj.contains("programFolders") && !obj["programFolders"].isString())) return invalid();
            s.indexPath=obj["indexPath"].toBool();
            s.programFolders=obj["programFolders"].toString();
        }
        s.enabled=obj["enabled"].toBool();
        s.global=obj["global"].toBool();
        s.priority=obj["priority"].toInt(-1);
        s.minimum=obj["minimum"].toInt(-1);
        s.condition=obj["condition"].toString();
        s.triggers.clear();
        const auto rows=obj["triggers"].toArray();
        for (const auto& value:rows) {
            const auto rule=value.toObject();
            if (!rule["prefix"].isString() || !rule["condition"].isString()) return invalid();
            s.triggers.append({rule["prefix"].toString(),rule["condition"].toString(),rule["priority"].toInt(-1)});
        }
        if (!validSearchExtension(it.key(),s,error)) return false;
    }
    out=next;
    return true;
}
} // namespace ap
