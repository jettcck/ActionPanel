#include "searchextensions.h"
#include "websuggestions.h"
#include <QJsonArray>
#include <QDir>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

namespace ap {
const QVector<WebEngine>& webEngineCatalog()
{
    static const QVector<WebEngine> catalog{
        {QStringLiteral("百度"),"bd","https://www.baidu.com/s?wd=%[s]"},
        {QStringLiteral("360搜索"),"so","https://www.so.com/s?q=%[s]"},
        {"bilibili","bili","https://search.bilibili.com/all?keyword=%[s]"},
        {QStringLiteral("必应"),"bing","https://www.bing.com/search?q=%[s]"},
        {QStringLiteral("谷歌"),"gg","https://www.google.com/search?q=%[s]"},
        {QStringLiteral("搜狗"),"sg","https://www.sogou.com/web?query=%[s]"},
        {QStringLiteral("淘宝"),"tb","https://s.taobao.com/search?q=%[s]"},
        {QStringLiteral("京东"),"jd","https://search.jd.com/Search?keyword=%[s]&enc=utf-8"},
        {QStringLiteral("必应(国际版)"),"bingen","https://www.bing.com/search?q=%[s]&ensearch=1"},
        {"Pinterest","pin","https://www.pinterest.com/search/pins/?q=%[s]"},
        {"zhihu","zhihu","https://www.zhihu.com/search?type=content&q=%[s]"},
        {QStringLiteral("豆瓣"),"douban","https://www.douban.com/search?q=%[s]"},
        {"YouTube","yt","https://www.youtube.com/results?search_query=%[s]"},
        {QStringLiteral("抖音"),"dy","https://www.douyin.com/search/%[s]"},
        {"Yandex","ya","https://yandex.com/search/?text=%[s]"}
    };
    return catalog;
}

bool validWebEngine(const WebEngine& engine,QString& error)
{
    static const QRegularExpression word(QStringLiteral(R"(^[\p{L}\p{N}_.+-]{1,32}\z)"));
    static const QRegularExpression controls(QStringLiteral(R"([\x00-\x1f])"));
    static const QRegularExpression token(QStringLiteral(R"(%(?:s|\[s\]|\{s\}))"));
    if (engine.name.trimmed().isEmpty() || engine.name.size()>64 || engine.name.contains(controls) ||
        !word.match(engine.keyword).hasMatch()) {
        error=QStringLiteral("请填写名称和不含空格的触发词，触发词最多 32 个字符。");
        return false;
    }
    const auto validTemplate=[&](const QString& pattern) {
        if (pattern.size()>4096 || pattern.contains(controls)) return false;
        const auto position=pattern.indexOf(token);
        const auto slash=pattern.indexOf(QRegularExpression(QStringLiteral("[/?#]")),pattern.indexOf("://")+3);
        const auto url=QUrl(QString(pattern).replace(token,"example"),QUrl::StrictMode);
        return slash>=0 && position>slash && url.isValid() && !url.host().isEmpty() && url.userInfo().isEmpty() &&
               (url.scheme()=="http" || url.scheme()=="https");
    };
    if (!validTemplate(engine.pattern)) {
        error=QStringLiteral("请填写有效的 http 或 https 搜索网址，域名后的路径或参数中需包含 %s、%[s] 或 %{s}。");
        return false;
    }
    if ((!engine.suggestUrl.isEmpty() && !validTemplate(engine.suggestUrl)) ||
        (engine.suggestUrl.isEmpty() && !engine.suggestPath.isEmpty())) {
        error=QStringLiteral("请填写含关键词占位符的 HTTP 或 HTTPS 补全请求网址，或清空两个补全字段。");
        return false;
    }
    if (!validSuggestionPath(engine.suggestPath)) {
        error=QStringLiteral("补全提取路径无效。可填写 .s、$[1] 或 $.items[*].name 等。");
        return false;
    }
    return true;
}

const QVector<SearchSource>& searchSources()
{
    static const QVector<SearchSource> sources{
        {"actions",QStringLiteral("本地动作"),QStringLiteral("搜索动作名称、描述和拼音"),{true,true}},
        {"settings",QStringLiteral("ActionPanel 设置"),QStringLiteral("搜索设置页"),{true,true,100,1,{},{{"sz "}}}},
        {"documents",QStringLiteral("Quicker 文档"),QStringLiteral("搜索 Quicker 在线文档"),{true,false,100,1,{},{{"?"},{QStringLiteral("？")}}}},
        {"system",QStringLiteral("Windows 设置"),QStringLiteral("搜索系统设置项"),{true,false,100,1,{},{{"#"}}}},
        {"programs",QStringLiteral("Windows 应用程序"),QStringLiteral("搜索开始菜单、绿色软件目录和 PATH 中的程序"),{true,false,100,1,{},{{"#"}}}},
        {"windows",QStringLiteral("窗口"),QStringLiteral("查找已打开的窗口"),{true,false,100,1,{},{{"<"}}}},
        {"calculator",QStringLiteral("计算器"),QStringLiteral("计算表达式或换算单位"),{true,true,100,1,{},{{"="}}}},
        {"dictionary",QStringLiteral("简易词典"),QStringLiteral("离线查询英文单词和短语"),{true,false,100,2,{},{{"w "}}}},
        {"browserTabs",QStringLiteral("浏览器标签页"),QStringLiteral("搜索当前打开的浏览器标签"),{true,false,100,1,{},{{"<"},{"@"}}}},
        {"browserHistory",QStringLiteral("浏览器历史"),QStringLiteral("搜索浏览器浏览历史"),{true,false,100,1,{},{{"!"},{"@"}}}},
        {"bookmarks",QStringLiteral("浏览器书签"),QStringLiteral("搜索本机书签名称和网址"),{true,true,100,1,{},{{"##"},{"@"}}}},
        {"web",QStringLiteral("网络搜索"),QStringLiteral("通过搜索引擎查找内容，支持引擎触发词"),[] {
            SearchExtension config{true,true,1000,2,{},{{"web "}}};
            config.engines=webEngineCatalog();
            return config;
        }()},
        {"defaultOperations",QStringLiteral("默认操作"),QStringLiteral("搜索结果较少时提供命令、网址和附加操作"),{true,true,20,0}},
        {"textCommands",QStringLiteral("文本指令"),QStringLiteral("搜索本地的缩写、说明和分组"),
            {true,false,100,1,{},{{"`"},{QStringLiteral("·")}}}},
        {"snippets",QStringLiteral("文本片段"),QStringLiteral("在指定的文本文件中搜索常用片段"),{true,true}},
        {"everything",QStringLiteral("文件(Everything)"),QStringLiteral("通过本机 Everything 搜索文件和文件夹"),
            {true,false,100,2,{},{{"f "},{"fd ","folder:"},{"fi ","file:"},{"fw ","ext:docx;doc;"},
                                {"fx ","ext:xlsx;xls;xlsm;csv;"},{"fpdf ","ext:pdf"},{"fc ","_current_"}}}},
        {"files",QStringLiteral("文件（指定位置和文件类型）"),QStringLiteral("按名称、路径、拼音或扩展名筛选"),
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

bool parseBookmarkFiles(const QString& text,const QString& localAppData,QVector<BookmarkFile>& files,QString& error)
{
    if (text.size()>65536 || text.count('\n')>=128 || text.contains(QChar::Null)) {
        error=QStringLiteral("包含的浏览器最多填写 128 行，共 65536 个字符。");
        return false;
    }
    static const QMap<QString,QPair<QString,QString>> known{
        {"chrome",{"Chrome","Google/Chrome/User Data"}},
        {"msedge",{"Edge","Microsoft/Edge/User Data"}},
        {"brave",{"Brave","BraveSoftware/Brave-Browser/User Data"}},
        {"vivaldi",{"Vivaldi","Vivaldi/User Data"}},
        {"360chromex",{"360ChromeX","360ChromeX/Chrome/User Data"}}
    };
    static const QRegularExpression process(QStringLiteral(R"(^[\p{L}\p{N}_.-]{1,128}\z)"));
    static const QRegularExpression drive(QStringLiteral(R"(^[A-Za-z]:/[^<>:"|?*\x00-\x1f]+$)"));
    const auto local=QDir::fromNativeSeparators(localAppData);
    const auto variable=QStringLiteral("%LOCALAPPDATA%/");
    QSet<QString> seen;
    QVector<BookmarkFile> parsed;
    const auto lines=text.split('\n');
    for (int i=0;i<lines.size();++i) {
        const auto line=lines.at(i).trimmed();
        if (line.isEmpty() || line.startsWith('#')) continue;
        const auto colon=line.indexOf(':');
        const auto name=line.left(colon).trimmed().toLower();
        if (!process.match(name).hasMatch() || name.endsWith(".exe") || name=="." || name=="..") {
            error=QStringLiteral("第 %1 行请填写浏览器进程名，省略 .exe。").arg(i+1);
            return false;
        }
        const auto preset=known.value(name);
        QString path;
        if (colon>=0) path=QDir::fromNativeSeparators(line.mid(colon+1).trimmed());
        else if (!preset.second.isEmpty()) path=variable+preset.second+"/Default/Bookmarks";
        else {
            error=QStringLiteral("第 %1 行的浏览器没有预设路径，请填写 进程名:书签文件绝对路径。").arg(i+1);
            return false;
        }
        const bool portable=path.startsWith(variable,Qt::CaseInsensitive);
        if (!drive.match(portable ? "C:/"+path.mid(variable.size()) : path).hasMatch() || path.endsWith('/')) {
            error=QStringLiteral("第 %1 行请指定本地书签文件的完整路径，支持 %LOCALAPPDATA%。").arg(i+1);
            return false;
        }
        if (portable) {
            if (local.isEmpty()) continue;
            path=local+"/"+path.mid(variable.size());
        }
        path=QDir::cleanPath(path);
        if (seen.contains(path.toCaseFolded())) continue;
        seen.insert(path.toCaseFolded());
        parsed.append({path,preset.first.isEmpty() ? name : preset.first});
    }
    files=std::move(parsed);
    return true;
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

bool parseFileIndex(const SearchExtension& settings,FileIndexFilter& filter,QString& error)
{
    FileIndexFilter next;
    next.folders=settings.includeFolders;
    if (settings.indexFolders.size()>65536 || settings.indexFolders.count('\n')>=128 ||
        settings.excludedFolders.size()>16384 || settings.fileTypes.size()>4096) {
        error=QStringLiteral("索引目录最多 128 行。请检查目录、排除项和扩展名列表的长度。");
        return false;
    }
    static const QRegularExpression invalidPath(QStringLiteral(R"([<>|"?*\x00-\x1F])"));
    const auto lines=settings.indexFolders.split('\n');
    for (const auto& line:lines) {
        const auto field=QDir::fromNativeSeparators(line.trimmed());
        if (field.isEmpty()) continue;
        const auto path=QDir::cleanPath(field);
        if (!QDir::isAbsolutePath(path) || path.startsWith(':') || field.startsWith("//./") ||
            invalidPath.match(field).hasMatch() || field.indexOf(':',2)>=0) {
            error=QStringLiteral("请每行填写一个完整目录路径。");
            return false;
        }
        const auto under=[](const QString& child,const QString& parent) {
            return child.compare(parent,Qt::CaseInsensitive)==0 ||
                child.startsWith(parent.endsWith('/') ? parent : parent+'/',Qt::CaseInsensitive);
        };
        for (const auto& previous:std::as_const(next.roots)) {
            if (under(path,previous) || under(previous,path)) {
                error=QStringLiteral("索引目录重复或互相包含，请只保留上级目录。");
                return false;
            }
        }
        next.roots.append(path);
    }
    static const QRegularExpression separator(QStringLiteral("[;\\r\\n]"));
    const auto names=settings.excludedFolders.split(separator,Qt::SkipEmptyParts);
    for (const auto& item:names) {
        const auto name=item.trimmed().toCaseFolded();
        if (name.isEmpty()) continue;
        if (name=="." || name==".." || invalidPath.match(name).hasMatch() || name.contains(':') ||
            name.contains('/') || name.contains('\\')) {
            error=QStringLiteral("排除项请填写文件夹名称，用分号或换行分隔。");
            return false;
        }
        next.excluded.insert(name);
    }
    static const QRegularExpression suffix(QStringLiteral(R"(^[\p{L}\p{N}_+-]+\z)"));
    const auto types=settings.fileTypes.split(';',Qt::SkipEmptyParts);
    for (const auto& item:types) {
        auto type=item.trimmed().toCaseFolded();
        if (type.isEmpty()) continue;
        if (type=="*") {next.allFiles=true;continue;}
        if (type.startsWith('.')) type.remove(0,1);
        if (!suffix.match(type).hasMatch()) {
            error=QStringLiteral("扩展名请用半角分号分隔，如 .docx;.pdf，全部文件请填 *。");
            return false;
        }
        next.suffixes.insert(type);
    }
    if (next.allFiles && !next.suffixes.isEmpty()) {
        error=QStringLiteral("全部文件请只填写 *。");
        return false;
    }
    if (!next.folders && !next.allFiles && next.suffixes.isEmpty()) {
        error=QStringLiteral("请选择文件夹或填写要索引的文件扩展名。");
        return false;
    }
    filter=std::move(next);
    return true;
}

bool parseSearchOperations(const QString& text,QVector<SearchOperation>& out,QString& error)
{
    if (text.size()>65536 || text.count('\n')>=32 || text.contains(QChar::Null)) {
        error=QStringLiteral("附加命令最多 32 行、65536 个字符，请检查内容。");
        return false;
    }
    QVector<SearchOperation> parsed;
    const auto lines=text.split('\n');
    for (int i=0;i<lines.size();++i) {
        auto line=lines.at(i).trimmed();
        if (line.isEmpty()) continue;
        const auto invalid=[&] {
            error=QStringLiteral("附加命令第 %1 行格式有误，请填写 [图标]标题|命令模板，图标可省略。").arg(i+1);
            return false;
        };
        SearchOperation op;
        if (line.startsWith('[')) {
            const auto end=line.indexOf(']');
            if (end<2 || end>129) return invalid();
            op.icon=line.mid(1,end-1).trimmed();
            if (op.icon.isEmpty() || op.icon.contains('|')) return invalid();
            line.remove(0,end+1);
        }
        const auto separator=line.indexOf('|');
        if (separator<=0 || line.contains('\r')) return invalid();
        op.title=line.left(separator).trimmed();
        op.target=line.mid(separator+1).trimmed();
        if (op.title.isEmpty() || op.title.size()>256 || op.target.isEmpty() || op.target.size()>4096)
            return invalid();
        parsed.append(std::move(op));
    }
    out=std::move(parsed);
    return true;
}

int historySearchDays(const QString& condition)
{
    if (condition.isEmpty()) return 0;
    if (condition.size()>64) return -1;
    static const QRegularExpression full(QStringLiteral(R"(^full +maxdays:([1-9][0-9]{0,7})\z)"),
                                         QRegularExpression::CaseInsensitiveOption);
    const auto days=full.match(condition).captured(1).toInt();
    return days>0 ? days : -1;
}

QStringList historyDomainFilters(const QString& text)
{
    QStringList domains;
    for (const auto& line:text.split('\n')) {
        const auto domain=line.trimmed().toLower();
        if (!domain.isEmpty() && !domains.contains(domain)) domains.append(domain);
    }
    return domains;
}

bool validSearchExtension(const QString& key,const SearchExtension& settings,QString& error)
{
    if (key=="browserHistory") {
        const auto& exclusions=settings.historyExclusions;
        if (exclusions.size()>8192 || exclusions.count('\n')>=128 || exclusions.contains(QChar::Null)) {
            error=QStringLiteral("域名黑名单最多 128 行、8192 个字符。");
            return false;
        }
        for (const auto& domain:historyDomainFilters(exclusions)) {
            if (domain.size()>253 || domain.contains(QRegularExpression(QStringLiteral(R"([\s/\\?#@\x00-\x1f])")))) {
                error=QStringLiteral("每行填写一个域名片段，不含协议、路径或空格。");
                return false;
            }
        }
    }
    if (key=="defaultOperations") {
        if (!settings.triggers.isEmpty()) {
            error=QStringLiteral("默认操作无需触发词，请移除触发词。");
            return false;
        }
        QVector<SearchOperation> parsed;
        if (!parseSearchOperations(settings.extraCommands,parsed,error)) return false;
    }
    if (key=="files") {
        FileIndexFilter filter;
        if (!parseFileIndex(settings,filter,error)) return false;
    }
    if (key=="bookmarks") {
        QVector<BookmarkFile> files;
        if (!parseBookmarkFiles(settings.bookmarkBrowsers,{},files,error)) return false;
    }
    if (key=="programs") {
        QVector<QPair<QString,int>> roots;
        if (!parseProgramFolders(settings.programFolders,roots,error)) return false;
    }
    if (key=="snippets") {
        const auto paths=settings.snippetPaths();
        if (paths.size()>16 || (settings.snippetFile.isEmpty() && !paths.isEmpty())) {
            error=QStringLiteral("请先指定首个文本文件，最多可添加 16 个文件。");
            return false;
        }
        QSet<QString> seenPaths;
        for (const auto& entry:paths) {
            const auto path=QDir::fromNativeSeparators(entry);
            static const QRegularExpression local(QStringLiteral(R"(^[A-Za-z]:/[^:*?"<>|\x00-\x1f]+\z)"));
            if (path.size()>4096 || !local.match(path).hasMatch() || path.endsWith('/') ||
                !(path.endsWith(".txt",Qt::CaseInsensitive) || path.endsWith(".tsv",Qt::CaseInsensitive))) {
                error=QStringLiteral("请填写本地 .txt 或 .tsv 文件的完整路径，留空可取消加载。");
                return false;
            }
            const auto canonical=QDir::cleanPath(path).toCaseFolded();
            if (seenPaths.contains(canonical)) {
                error=QStringLiteral("请删除重复的文本片段文件路径。");
                return false;
            }
            seenPaths.insert(canonical);
        }
    }
    if (key=="everything" && (settings.everythingExclusions.size()>8192 ||
        settings.everythingExclusions.count('\n')>=128 ||
        settings.everythingExclusions.contains(QRegularExpression(QStringLiteral("[\"\\x00-\\x09\\x0b-\\x1f]"))))) {
        error=QStringLiteral("排除路径最多 128 行、8192 个字符，不能含双引号或控制字符。");
        return false;
    }
    const auto validCondition=[&](const QString& condition) {
        if (key=="browserHistory") return historySearchDays(condition)>=0;
        if (key=="everything") return condition.size()<=4096 &&
            !condition.contains(QRegularExpression(QStringLiteral("[\\x00-\\x1f]")));
        if (key=="snippets") {
            static const QRegularExpression syntax(QStringLiteral(R"(^[^:*?"<>|/\\\x00-\x1f]{0,255}:[01]\z)"));
            return condition.isEmpty() || syntax.match(condition).hasMatch();
        }
        static const QRegularExpression filter(QStringLiteral(
            R"(^(?:pinyin(?: |$))?(?:file:?|folder:?|ext:\.?[\p{L}\p{N}_+-]+(?:;\.?[\p{L}\p{N}_+-]+)*;?)?\z)"),
            QRegularExpression::CaseInsensitiveOption);
        return condition.isEmpty() || (key=="files" && condition.size()<=256 && filter.match(condition).hasMatch());
    };
    if (settings.priority<1 || settings.priority>10000 || settings.minimum<0 || settings.minimum>64 ||
        settings.triggers.size()>32 || !validCondition(settings.condition)) {
        error=key=="browserHistory" && !validCondition(settings.condition)
            ? QStringLiteral("历史条件请留空或填写 full maxdays:10，天数须为正整数。")
            : QStringLiteral("请检查优先级、最少字符数或条件参数，触发词最多 32 个。");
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
            error=key=="browserHistory" && !validCondition(trigger.condition)
                ? QStringLiteral("触发词条件请留空或填写 full maxdays:10，天数须为正整数。")
                : QStringLiteral("请检查触发词的条件参数和优先级。");
            return false;
        }
        seen.insert(word.trimmed());
    }
    if (key=="web") {
        if (settings.engines.size()>64) { error=QStringLiteral("最多可配置 64 个搜索引擎。"); return false; }
        for (const auto& engine:settings.engines) {
            if (!validWebEngine(engine,error)) return false;
            const auto word=engine.keyword.toCaseFolded();
            if (seen.contains(word)) {
                error=QStringLiteral("搜索引擎的触发词不能重复或与网络搜索扩展词相同。");
                return false;
            }
            seen.insert(word);
        }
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
        if (it.key()=="browserHistory" && !it->historyExclusions.isEmpty())
            record.insert("historyExclusions",it->historyExclusions);
        if (it.key()=="bookmarks") {
            record.insert("readBookmarkFiles",it->readBookmarkFiles);
            record.insert("bookmarkBrowsers",it->bookmarkBrowsers);
        }
        if (it.key()=="everything") {
            record.insert("everythingExclusions",it->everythingExclusions);
            record.insert("everythingNewest",it->everythingNewest);
        }
        if (it.key()=="web") {
            QJsonArray engines;
            for (const auto& e:it->engines) {
                QJsonObject item{{"name",e.name},{"keyword",e.keyword},{"pattern",e.pattern}};
                if (!e.suggestUrl.isEmpty()) item.insert("suggestUrl",e.suggestUrl);
                if (!e.suggestPath.isEmpty()) item.insert("suggestPath",e.suggestPath);
                engines.append(item);
            }
            record.insert("engines",engines);
        }
        if (it.key()=="programs") {
            record.insert("indexPath",it->indexPath);
            record.insert("programFolders",it->programFolders);
        }
        if (it.key()=="files") {
            record.insert("indexFolders",it->indexFolders);
            record.insert("excludedFolders",it->excludedFolders);
            record.insert("includeFolders",it->includeFolders);
            record.insert("fileTypes",it->fileTypes);
        }
        if (it.key()=="defaultOperations") {
            record.insert("runCommand",it->runCommand);
            record.insert("openWebsite",it->openWebsite);
            record.insert("extraCommands",it->extraCommands);
        }
        if (it.key()=="snippets") {
            record.insert("snippetFile",it->snippetFile);
            if (!it->additionalSnippetFiles.isEmpty())
                record.insert("additionalSnippetFiles",QJsonArray::fromStringList(it->additionalSnippetFiles));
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
        if (it.key()=="browserHistory" && obj.contains("historyExclusions")) {
            if (!obj["historyExclusions"].isString()) return invalid();
            s.historyExclusions=obj["historyExclusions"].toString();
        }
        if (it.key()=="everything") {
            if ((obj.contains("everythingExclusions") && !obj["everythingExclusions"].isString()) ||
                (obj.contains("everythingNewest") && !obj["everythingNewest"].isBool())) return invalid();
            s.everythingExclusions=obj["everythingExclusions"].toString(s.everythingExclusions);
            s.everythingNewest=obj["everythingNewest"].toBool();
        }
        if (it.key()=="bookmarks") {
            if ((obj.contains("readBookmarkFiles") && !obj["readBookmarkFiles"].isBool()) ||
                (obj.contains("bookmarkBrowsers") && !obj["bookmarkBrowsers"].isString())) return invalid();
            s.readBookmarkFiles=obj["readBookmarkFiles"].toBool(s.readBookmarkFiles);
            s.bookmarkBrowsers=obj["bookmarkBrowsers"].toString(s.bookmarkBrowsers);
        }
        if (it.key()=="web" && obj.contains("engines")) {
            if (!obj["engines"].isArray() || obj["engines"].toArray().size()>64) return invalid();
            s.engines.clear();
            const auto engines=obj["engines"].toArray();
            for (const auto& entry:engines) {
                const auto engine=entry.toObject();
                for (const auto* key:{"suggestUrl","suggestPath"})
                    if (engine.contains(key) && !engine[key].isString()) return invalid();
                s.engines.append({engine["name"].toString(),engine["keyword"].toString(),engine["pattern"].toString(),
                                  engine["suggestUrl"].toString(),engine["suggestPath"].toString()});
            }
        }
        if (it.key()=="programs") {
            if ((obj.contains("indexPath") && !obj["indexPath"].isBool()) ||
                (obj.contains("programFolders") && !obj["programFolders"].isString())) return invalid();
            s.indexPath=obj["indexPath"].toBool();
            s.programFolders=obj["programFolders"].toString();
        }
        if (it.key()=="files") {
            for (const auto* key:{"indexFolders","excludedFolders","fileTypes"})
                if (obj.contains(key) && !obj[key].isString()) return invalid();
            if (obj.contains("includeFolders") && !obj["includeFolders"].isBool()) return invalid();
            s.indexFolders=obj["indexFolders"].toString();
            s.excludedFolders=obj["excludedFolders"].toString(s.excludedFolders);
            s.fileTypes=obj["fileTypes"].toString(s.fileTypes);
            s.includeFolders=obj["includeFolders"].toBool(true);
        }
        if (it.key()=="defaultOperations") {
            if ((obj.contains("runCommand") && !obj["runCommand"].isBool()) ||
                (obj.contains("openWebsite") && !obj["openWebsite"].isBool()) ||
                (obj.contains("extraCommands") && !obj["extraCommands"].isString())) return invalid();
            s.runCommand=obj["runCommand"].toBool(true);
            s.openWebsite=obj["openWebsite"].toBool();
            s.extraCommands=obj["extraCommands"].toString();
        }
        if (it.key()=="snippets") {
            if (obj.contains("snippetFile") && !obj["snippetFile"].isString()) return invalid();
            s.snippetFile=obj["snippetFile"].toString();
            if (obj.contains("additionalSnippetFiles")) {
                if (!obj["additionalSnippetFiles"].isArray()) return invalid();
                const auto paths=obj["additionalSnippetFiles"].toArray();
                if (paths.size()>15) return invalid();
                for (const auto& path:paths) {
                    if (!path.isString()) return invalid();
                    s.additionalSnippetFiles.append(path.toString());
                }
            }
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
