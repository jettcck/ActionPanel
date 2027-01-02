#include "supersearch.h"
#include "searchlookup.h"
#include "websuggestions.h"
#include "everythingsearch.h"
#include "searchfiledelegate.h"
#include "searchshellmenu.h"
#include "snippetfile.h"
#include "snippeteditor.h"
#include "actionclipboard.h"
#include "workflowrefactor.h"
#include "actionicon.h"
#include "searchicon.h"
#include <QSignalBlocker>
#include <QSaveFile>
#include <QContextMenuEvent>
#include <functional>
#include "pinyinsearch.h"
#include "platform.h"
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCryptographicHash>
#include <QHash>
#include <QCursor>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QSet>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QFileDialog>
#include <QScopedValueRollback>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QTabBar>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QMenu>
#include <QMimeData>
#include <QToolTip>
#include <QThread>
#include <QPainter>
#include <QPaintEvent>
#include <QStyle>
#include <QPlainTextEdit>
#include <QSvgRenderer>
#include <QFontDatabase>
#include <QPushButton>
#include <QProgressBar>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QTextDocument>
#include <QAbstractTextDocumentLayout>
#include <QStandardPaths>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>
#include <utility>
#include <cmath>
#include <windows.h>
#include <shlobj.h>
#include <cstring>
#include <dwmapi.h>
#include <imm.h>

namespace ap {
namespace {

class CalcParser {
public:
    explicit CalcParser(const QString& src) : s_(src) {}

    bool parse(double& out)
    {
        pos_ = 0;
        ok_ = true;
        out = parseExpr();
        skipWs();
        if (pos_ != s_.size()) ok_ = false;
        if (!std::isfinite(out)) ok_ = false;
        return ok_;
    }

private:
    void skipWs()
    {
        while (pos_ < s_.size() && s_[pos_].isSpace()) ++pos_;
    }

    double parseExpr()
    {
        double lhs = parseTerm();
        while (ok_) {
            skipWs();
            if (pos_ >= s_.size()) break;
            const QChar c = s_[pos_];
            if (c == QLatin1Char('+') || c == QLatin1Char('-')) {
                ++pos_;
                const double rhs = parseTerm();
                lhs = (c == QLatin1Char('+')) ? (lhs + rhs) : (lhs - rhs);
            } else {
                break;
            }
        }
        return lhs;
    }

    double parseTerm()
    {
        double lhs = parsePower();
        while (ok_) {
            skipWs();
            if (pos_ >= s_.size()) break;
            const QChar c = s_[pos_];
            if (c == QLatin1Char('*') || c == QLatin1Char('/') || c == QLatin1Char('%')) {
                ++pos_;
                const double rhs = parsePower();
                if (c == QLatin1Char('*')) lhs *= rhs;
                else if (c == QLatin1Char('/')) {
                    if (rhs == 0.0) { ok_ = false; return 0.0; }
                    lhs /= rhs;
                } else {
                    if (rhs == 0.0) { ok_ = false; return 0.0; }
                    lhs = std::fmod(lhs, rhs);
                }
            } else {
                break;
            }
        }
        return lhs;
    }

    double parsePower()
    {
        double base = parseUnary();
        skipWs();
        if (pos_ < s_.size() && s_[pos_] == QLatin1Char('^')) {
            ++pos_;
            const double exp = parsePower();
            base = std::pow(base, exp);
        }
        return base;
    }

    double parseUnary()
    {
        skipWs();
        if (pos_ < s_.size() && s_[pos_] == QLatin1Char('+')) { ++pos_; return parseUnary(); }
        if (pos_ < s_.size() && s_[pos_] == QLatin1Char('-')) { ++pos_; return -parseUnary(); }
        return parsePrimary();
    }

    double parsePrimary()
    {
        skipWs();
        if (pos_ >= s_.size()) { ok_ = false; return 0.0; }
        if (s_[pos_] == QLatin1Char('(')) {
            ++pos_;
            const double v = parseExpr();
            skipWs();
            if (pos_ >= s_.size() || s_[pos_] != QLatin1Char(')')) { ok_ = false; return 0.0; }
            ++pos_;
            return v;
        }
        if (s_[pos_].isLetter()) {
            const int start = pos_;
            while (pos_ < s_.size() && (s_[pos_].isLetterOrNumber() || s_[pos_] == QLatin1Char('_'))) ++pos_;
            const QString ident = s_.mid(start, pos_ - start).toLower();
            if (ident == QStringLiteral("pi")) return 3.14159265358979323846;
            if (ident == QStringLiteral("e")) return 2.71828182845904523536;
            skipWs();
            if (pos_ >= s_.size() || s_[pos_] != QLatin1Char('(')) { ok_ = false; return 0.0; }
            ++pos_;
            const double arg = parseExpr();
            skipWs();
            if (pos_ >= s_.size() || s_[pos_] != QLatin1Char(')')) { ok_ = false; return 0.0; }
            ++pos_;
            if (ident == QStringLiteral("sqrt")) return arg < 0 ? (ok_ = false, 0.0) : std::sqrt(arg);
            if (ident == QStringLiteral("abs")) return std::fabs(arg);
            if (ident == QStringLiteral("sin")) return std::sin(arg);
            if (ident == QStringLiteral("cos")) return std::cos(arg);
            if (ident == QStringLiteral("tan")) return std::tan(arg);
            if (ident == QStringLiteral("log") || ident == QStringLiteral("log10")) return arg <= 0 ? (ok_ = false, 0.0) : std::log10(arg);
            if (ident == QStringLiteral("ln")) return arg <= 0 ? (ok_ = false, 0.0) : std::log(arg);
            if (ident == QStringLiteral("round")) return std::round(arg);
            if (ident == QStringLiteral("floor")) return std::floor(arg);
            if (ident == QStringLiteral("ceil")) return std::ceil(arg);
            ok_ = false;
            return 0.0;
        }
        // Hex / binary integer literals
        if (pos_ + 2 < s_.size() && s_[pos_] == QLatin1Char('0')
            && (s_[pos_ + 1] == QLatin1Char('x') || s_[pos_ + 1] == QLatin1Char('X'))) {
            pos_ += 2;
            const int start = pos_;
            while (pos_ < s_.size() && (s_[pos_].isDigit() || (s_[pos_].toLower() >= QLatin1Char('a') && s_[pos_].toLower() <= QLatin1Char('f')))) ++pos_;
            if (pos_ == start) { ok_ = false; return 0.0; }
            bool conv = false;
            const qulonglong v = s_.mid(start, pos_ - start).toULongLong(&conv, 16);
            if (!conv) { ok_ = false; return 0.0; }
            return static_cast<double>(v);
        }
        if (pos_ + 2 < s_.size() && s_[pos_] == QLatin1Char('0')
            && (s_[pos_ + 1] == QLatin1Char('b') || s_[pos_ + 1] == QLatin1Char('B'))) {
            pos_ += 2;
            const int start = pos_;
            while (pos_ < s_.size() && (s_[pos_] == QLatin1Char('0') || s_[pos_] == QLatin1Char('1'))) ++pos_;
            if (pos_ == start) { ok_ = false; return 0.0; }
            bool conv = false;
            const qulonglong v = s_.mid(start, pos_ - start).toULongLong(&conv, 2);
            if (!conv) { ok_ = false; return 0.0; }
            return static_cast<double>(v);
        }
        const int start = pos_;
        bool hasDot = false;
        while (pos_ < s_.size() && (s_[pos_].isDigit() || (!hasDot && s_[pos_] == QLatin1Char('.')))) {
            if (s_[pos_] == QLatin1Char('.')) hasDot = true;
            ++pos_;
        }
        if (pos_ == start) { ok_ = false; return 0.0; }
        bool conv = false;
        const double v = s_.mid(start, pos_ - start).toDouble(&conv);
        if (!conv) { ok_ = false; return 0.0; }
        return v;
    }

    QString s_;
    int pos_ = 0;
    bool ok_ = true;
};

QString formatNumber(double v)
{
    if (std::fabs(v - std::round(v)) < 1e-10 && std::fabs(v) < 1e15) {
        return QString::number(static_cast<qlonglong>(std::llround(v)));
    }
    return QString::number(v, 'g', 12);
}

bool tryUnitConversion(const QString& q, QString& outFormatted, QString& outCopyValue)
{
    static const QRegularExpression re(QStringLiteral("^\\s*([+-]?\\d+(?:\\.\\d+)?)\\s*([a-zA-Z]+)\\s+(?:to|in|->)\\s+([a-zA-Z]+)\\s*$"));
    const auto m = re.match(q);
    if (!m.hasMatch()) return false;
    const double val = m.captured(1).toDouble();
    const QString from = m.captured(2).toLower();
    const QString to = m.captured(3).toLower();
    double res = 0.0;
    bool ok = false;

    // Temperature
    if (from == QStringLiteral("c") && to == QStringLiteral("f")) { res = val * 9.0 / 5.0 + 32.0; ok = true; }
    else if (from == QStringLiteral("f") && to == QStringLiteral("c")) { res = (val - 32.0) * 5.0 / 9.0; ok = true; }
    else if (from == QStringLiteral("c") && to == QStringLiteral("k")) { res = val + 273.15; ok = true; }
    else if (from == QStringLiteral("k") && to == QStringLiteral("c")) { res = val - 273.15; ok = true; }

    // Data size (binary 1024)
    auto dataFactor = [](const QString& u) -> double {
        if (u == QStringLiteral("b")) return 1.0;
        if (u == QStringLiteral("kb")) return 1024.0;
        if (u == QStringLiteral("mb")) return 1024.0 * 1024.0;
        if (u == QStringLiteral("gb")) return 1024.0 * 1024.0 * 1024.0;
        if (u == QStringLiteral("tb")) return 1024.0 * 1024.0 * 1024.0 * 1024.0;
        return -1.0;
    };
    if (!ok && dataFactor(from) > 0 && dataFactor(to) > 0) {
        res = val * dataFactor(from) / dataFactor(to);
        ok = true;
    }

    // Length (meters)
    auto lenFactor = [](const QString& u) -> double {
        if (u == QStringLiteral("mm")) return 0.001;
        if (u == QStringLiteral("cm")) return 0.01;
        if (u == QStringLiteral("m")) return 1.0;
        if (u == QStringLiteral("km")) return 1000.0;
        if (u == QStringLiteral("in")) return 0.0254;
        if (u == QStringLiteral("ft")) return 0.3048;
        if (u == QStringLiteral("mi")) return 1609.344;
        return -1.0;
    };
    if (!ok && lenFactor(from) > 0 && lenFactor(to) > 0) {
        res = val * lenFactor(from) / lenFactor(to);
        ok = true;
    }

    // Mass (grams)
    auto massFactor = [](const QString& u) -> double {
        if (u == QStringLiteral("g")) return 1.0;
        if (u == QStringLiteral("kg")) return 1000.0;
        if (u == QStringLiteral("oz")) return 28.349523125;
        if (u == QStringLiteral("lb")) return 453.59237;
        return -1.0;
    };
    if (!ok && massFactor(from) > 0 && massFactor(to) > 0) {
        res = val * massFactor(from) / massFactor(to);
        ok = true;
    }

    if (!ok) return false;
    outCopyValue = formatNumber(res);
    outFormatted = QStringLiteral("%1 %2 = %3 %4").arg(formatNumber(val), from.toUpper(), outCopyValue, to.toUpper());
    return true;
}

QString browserInitials(const QString& text)
{
    for (const auto ch:text)
        if (ch.unicode()>=0x3400 && ch.unicode()<=0x9fff) return pinyinInitials(text);
    return {};
}

// Keep matches from the native history API even when the browser used
// a different tokenizer. Local bookmarks must satisfy every term.
int browserRank(const QStringList& terms,int base,const QString& title,const QString& url,
                const QString& folder,const QString& nameKey,const QString& folderKey,bool live)
{
    const auto phonetic=[](const QString& value,const QString& key,const QString& term) {
        if (key.contains(term,Qt::CaseInsensitive)) return true;
        for (const auto ch:value)
            if (ch.unicode()>=0x3400 && ch.unicode()<=0x9fff)
                return bool(matchPinyin(value,term));
        return false;
    };
    int penalty=0;
    for (const auto& word:terms) {
        if (title.contains(word,Qt::CaseInsensitive)) continue;
        if (phonetic(title,nameKey,word)) penalty+=60;
        else if (url.contains(word,Qt::CaseInsensitive)) penalty+=live ? 160 : 200;
        else if (folder.contains(word,Qt::CaseInsensitive) || phonetic(folder,folderKey,word))
            penalty+=live ? 240 : 320;
        else return live ? base-240 : 0;
    }
    return terms.isEmpty() ? base : base-penalty/int(terms.size());
}

constexpr int MaxBookmarks=50000;
void collectBookmarkNode(const QJsonObject& node,const QString& source,QVector<BookmarkEntry>& out,
                         QString folder={},int depth=0)
{
    if (depth>128 || out.size()>=MaxBookmarks) return;
    const QString type = node.value(QStringLiteral("type")).toString();
    if (type == QStringLiteral("url")) {
        const QString name = node.value(QStringLiteral("name")).toString().trimmed();
        const QString url = node.value(QStringLiteral("url")).toString().trimmed();
        if (!url.isEmpty() && !url.startsWith(QStringLiteral("javascript:"), Qt::CaseInsensitive)) {
            out.append({name.isEmpty() ? url : name,url,source,folder});
        }
    } else {
        const auto name=node.value("name").toString().simplified();
        if (!name.isEmpty()) {
            if (!folder.isEmpty()) folder+=QStringLiteral(" / ");
            folder+=name;
        }
        for (const auto& child : node.value(QStringLiteral("children")).toArray()) {
            if (out.size()>=MaxBookmarks) break;
            if (child.isObject()) collectBookmarkNode(child.toObject(),source,out,folder,depth+1);
        }
    }
}

struct SysCmdDef {
    const char* key;
    const char* title;
    const char* keywords;
};

const SysCmdDef kSystemCommands[] = {
    {"settings", "打开 ActionPanel 设置", "settings shezhi 设置 配置"},
    {"clipboard", "打开剪贴板历史", "clipboard clip jianqieban 剪贴板 历史"},
    {"vault", "打开凭据加密保险箱", "vault secret password key 凭据 密码 保险箱"},
    {"editor", "打开动作编辑器", "editor bianji 编辑器 动作管理"},
    {"profiles", "打开应用场景管理", "profile scene changjing 场景 页面"},
    {"sync", "立即执行文件夹双向同步", "sync tongbu 同步"},
    {"remote", "切换局域网手机遥控服务", "remote lan phone 遥控 手机"},
    {"update", "检查 GitHub 新版本更新", "update gengxin 更新"},
    {"guide", "查看内置配置与使用指南", "guide help jiaocheng 教程 指南 帮助"},
};

} // namespace

bool SuperSearchEngine::evaluateQuickCalc(const QString& input, QString& outFormatted, QString& outCopyValue)
{
    QString expr = input.trimmed();
    if (expr.isEmpty()) return false;
    const bool explicitEquals = expr.startsWith(QLatin1Char('='));
    if (explicitEquals) expr = expr.mid(1).trimmed();
    if (expr.isEmpty()) return false;

    if (tryUnitConversion(expr, outFormatted, outCopyValue))
        return true;

    // Require an operator, hex/bin prefix, parentheses, or explicit '=' so plain numbers like "2026" don't hijack searches
    const bool looksLikeMath = explicitEquals
        || expr.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive)
        || expr.startsWith(QStringLiteral("0b"), Qt::CaseInsensitive)
        || expr.contains(QRegularExpression(QStringLiteral("[+\\-*/%^()]")));
    if (!looksLikeMath) return false;

    double val = 0.0;
    CalcParser parser(expr);
    if (!parser.parse(val)) return false;

    outCopyValue = formatNumber(val);
    if (expr.startsWith(QStringLiteral("0x"), Qt::CaseInsensitive) || expr.startsWith(QStringLiteral("0b"), Qt::CaseInsensitive)) {
        const qlonglong iv = static_cast<qlonglong>(std::llround(val));
        outFormatted = QStringLiteral("%1 = %2 (0x%3 · 0b%4)")
            .arg(expr, QString::number(iv), QString::number(iv, 16).toUpper(), QString::number(iv, 2));
    } else {
        outFormatted = QStringLiteral("%1 = %2").arg(expr, outCopyValue);
    }
    return true;
}

// Precompute the keys during indexing, away from the per-keystroke scan.
BookmarkEntry::BookmarkEntry(QString label,QString address,QString browser,QString path)
    : name(std::move(label)),url(std::move(address)),source(std::move(browser)),folder(std::move(path)),
      nameInitials(browserInitials(name)),folderInitials(browserInitials(folder))
{
}

void SuperSearchEngine::reloadBookmarks(const QStringList& customPaths)
{
    QVector<BookmarkFile> files;
    if (customPaths.isEmpty()) {
        QString error;
        parseBookmarkFiles(defaultSearchExtensions().value("bookmarks").bookmarkBrowsers,
                           qEnvironmentVariable("LOCALAPPDATA"),files,error);
    } else {
        for (const auto& path:customPaths) files.append({path,QStringLiteral("书签")});
    }
    bookmarks_=scanBookmarks(files);
}

QVector<BookmarkEntry> SuperSearchEngine::scanBookmarks(const QVector<BookmarkFile>& files)
{
    constexpr int maxBytes=32*1024*1024;
    QVector<BookmarkEntry> entries;
    for (const auto& file:files) {
        if (entries.size()>=MaxBookmarks) break;
        QFile f(file.path);
        if (!QFileInfo(f).isFile() || !f.open(QIODevice::ReadOnly) || f.size()>maxBytes) continue;
        const auto bytes=f.read(maxBytes+1);
        if (bytes.size()>maxBytes) continue;
        const auto roots=QJsonDocument::fromJson(bytes).object().value("roots").toObject();
        for (const auto* key:{"bookmark_bar","other","synced"}) {
            const auto node=roots.value(key);
            if (node.isObject()) collectBookmarkNode(node.toObject(),file.source,entries);
        }
    }
    return entries;
}

namespace {
SearchFileDetails fileDetails(const QFileInfo& info,bool folder)
{
    return {folder ? -1 : info.size(),info.lastModified(),folder};
}
}

QVector<LocalFileEntry> SuperSearchEngine::scanPrograms(const SearchExtension& config,const QStringList& startMenus,
                                                       const QString& pathVariable)
{
    QVector<LocalFileEntry> entries;
    QVector<QPair<QString,int>> pending;
    QString error;
    if (!config.enabled || !parseProgramFolders(config.programFolders,pending,error)) return entries;
    for (const auto& start:startMenus) if (!start.isEmpty()) pending.append({start,32});
    if (config.indexPath) {
        const auto parts=pathVariable.split(';',Qt::SkipEmptyParts);
        for (const auto& part:parts) {
            auto path=part.trimmed();
            if (path.startsWith('"') && path.endsWith('"')) path=path.mid(1,path.size()-2);
            path=QDir::fromNativeSeparators(path);
            if (!path.isEmpty() && !path.startsWith(':') && QDir::isAbsolutePath(path))
                pending.append({QDir::cleanPath(path),0});
        }
    }
    QMap<QString,int> visited;
    QSet<QString> paths;
    for (qsizetype i=0;i<pending.size() && visited.size()<10000 && entries.size()<20000;++i) {
        const auto [root,depth]=pending.at(i);
        const auto key=QDir::cleanPath(root).toCaseFolded();
        if (visited.value(key,-1)>=depth) continue;
        visited.insert(key,depth);
        QDirIterator children(root,QDir::Files|QDir::Dirs|QDir::NoDotAndDotDot);
        while (children.hasNext() && entries.size()<20000) {
            const auto file=children.nextFileInfo();
            const auto name=file.fileName();
            const auto suffix=file.suffix().toLower();
            const bool link=suffix=="lnk";
            if (!link && file.isDir()) {
                if (depth>0 && pending.size()<10000 && !file.isSymLink() && !file.isJunction())
                    pending.append({file.absoluteFilePath(),depth-1});
                continue;
            }
            if (!link && suffix!="exe" && suffix!="appref-ms") continue;
            const auto path=QDir::toNativeSeparators(file.absoluteFilePath());
            const auto normalized=path.toCaseFolded();
            if (paths.contains(normalized)) continue;
            paths.insert(normalized);
            entries.append({name,path,false,pinyinInitials(name),fileDetails(file,false)});
        }
    }
    return entries;
}

QVector<LocalFileEntry> SuperSearchEngine::scanFileIndex(const FileIndexFilter& filter,
                                                          const std::shared_ptr<std::atomic_bool>& cancelled)
{
    QVector<LocalFileEntry> entries;
    QStringList pending=filter.roots;
    constexpr int limit=100000;
    for (qsizetype index=0;index<pending.size() && entries.size()<limit;++index) {
        if (cancelled && cancelled->load()) return {};
        QDirIterator children(pending.at(index),QDir::Dirs|QDir::Files|QDir::NoDotAndDotDot|QDir::Hidden);
        while (entries.size()<limit && children.hasNext()) {
            if (cancelled && cancelled->load()) return {};
            const auto file=children.nextFileInfo();
            const auto name=file.fileName();
            const bool folder=file.isDir() && file.suffix().compare("lnk",Qt::CaseInsensitive)!=0;
            if (folder) {
                if (filter.excluded.contains(name.toCaseFolded()) || file.isSymLink() || file.isJunction()) continue;
                if (pending.size()<limit) pending.append(file.absoluteFilePath());
                if (!filter.folders) continue;
            } else if (!filter.allFiles && !filter.suffixes.contains(file.suffix().toCaseFolded())) continue;
            entries.append({name,QDir::toNativeSeparators(file.absoluteFilePath()),folder,pinyinInitials(name),fileDetails(file,folder)});
        }
    }
    return entries;
}

void SuperSearchEngine::reloadLocalFiles(const QStringList& customRoots, int maxEntries)
{
    indexedFiles_.reset();
    localFiles_.clear();
    QStringList roots = customRoots;
    if (roots.isEmpty()) {
        for (const auto loc : {QStandardPaths::DesktopLocation, QStandardPaths::DocumentsLocation, QStandardPaths::DownloadLocation}) {
            const QString p = QStandardPaths::writableLocation(loc);
            if (!p.isEmpty() && QDir(p).exists()) roots.append(p);
        }
        const QString appData = qEnvironmentVariable("APPDATA");
        if (!appData.isEmpty()) {
            const QString startMenu = appData + QStringLiteral("/Microsoft/Windows/Start Menu/Programs");
            if (QDir(startMenu).exists()) roots.append(startMenu);
        }
        const QString progData = qEnvironmentVariable("ProgramData");
        if (!progData.isEmpty()) {
            const QString commonStart = progData + QStringLiteral("/Microsoft/Windows/Start Menu/Programs");
            if (QDir(commonStart).exists()) roots.append(commonStart);
        }
    }

    std::function<void(const QString&, int)> scan = [&](const QString& dirPath, int depth) {
        if (localFiles_.size() >= maxEntries || depth > 2) return;
        QDir dir(dirPath);
        const auto entries = dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const auto& fi : entries) {
            if (localFiles_.size() >= maxEntries) return;
            localFiles_.append({fi.fileName(), QDir::toNativeSeparators(fi.absoluteFilePath()), fi.isDir(), pinyinInitials(fi.fileName()), fileDetails(fi,fi.isDir())});
            if (fi.isDir() && depth < 2) {
                scan(fi.absoluteFilePath(), depth + 1);
            }
        }
    };

    for (const auto& r : roots) {
        if (localFiles_.size() >= maxEntries) break;
        scan(r, 0);
    }
}

namespace {
enum class SearchScope { Global, Edited, Added, Trigger };
struct ScopedQuery {
    SearchScope scope;
    QString term;
    QMap<QString,SearchTrigger> sources;
};

ScopedQuery parseScope(const QString& input,const SearchExtensions& settings)
{
    const auto query=input.trimmed();
    if (query.startsWith("le:",Qt::CaseInsensitive)) return {SearchScope::Edited,query.mid(3).trimmed()};
    if (query.startsWith("li:",Qt::CaseInsensitive)) return {SearchScope::Added,query.mid(3).trimmed()};
    ScopedQuery result{SearchScope::Global,query};
    if (input.startsWith(' ') || query.startsWith('>') || query.startsWith("https://",Qt::CaseInsensitive) ||
        query.startsWith("http://",Qt::CaseInsensitive) || QDir::isAbsolutePath(query)) return result;
    const auto suffix=query.lastIndexOf(" @");
    qsizetype longest=0;
    for (auto it=settings.cbegin();it!=settings.cend();++it) {
        for (const auto& rule:it->triggers) {
            const auto length=rule.prefix.size();
            const bool webList=it.key()=="web" && query.compare(rule.prefix.trimmed(),Qt::CaseInsensitive)==0;
            if (length<longest || (!webList && !input.startsWith(rule.prefix,Qt::CaseInsensitive))) continue;
            if (length>longest) {
                result={SearchScope::Trigger,input.mid(length).trimmed()};
                longest=length;
            }
            if (it->enabled) result.sources.insert(it.key(),rule);
        }
    }
    // Even a disabled trigger stays scoped. Never run it as a default command.
    if (!longest && suffix>0) {
        const auto word=query.mid(suffix+2);
        for (auto it=settings.cbegin();it!=settings.cend();++it) for (const auto& rule:it->triggers) {
            if (rule.prefix.trimmed().compare(word,Qt::CaseInsensitive)!=0) continue;
            result.scope=SearchScope::Trigger;
            result.term=query.left(suffix);
            if (it->enabled) result.sources.insert(it.key(),rule);
        }
    }
    return result;
}

QString suggestedWebsite(const QString& query)
{
    // Complete a hostname, never reinterpret a command, path or protocol.
    static const QRegularExpression hostPattern(QStringLiteral(
        R"(^([\p{L}\p{N}-]+(?:\.[\p{L}\p{N}-]+)*)(?::[0-9]{1,5})?(?:[/?#][^\s\\]*)?\z)"));
    const auto match=hostPattern.match(query);
    if (!match.hasMatch()) return {};
    const auto host=match.captured(1);
    QString target="https://"+query;
    if (!host.contains('.') && host.compare("localhost",Qt::CaseInsensitive)!=0) {
        if (!host.contains(QRegularExpression(QStringLiteral(R"(\p{L})")))) return {};
        target.insert(8+host.size(),".com");
    }
    const QUrl url(target,QUrl::StrictMode);
    return url.isValid() && !url.host().isEmpty() && target.size()<=32766 ? target : QString();
}

QString webSearchTarget(const QString& pattern,const QString& term)
{
    if (term.isEmpty()) {
        const auto end=pattern.indexOf(QRegularExpression(QStringLiteral("[/?#]")),pattern.indexOf("://")+3);
        auto home=QUrl(pattern.left(end));
        home.setPath("/");
        return home.toString();
    }
    const auto encoded=QString::fromLatin1(QUrl::toPercentEncoding(term));
    QString gbk;
    if (pattern.contains("%{s}")) {
        const auto text=term.toStdWString();
        BOOL substituted=FALSE;
        const int length=static_cast<int>(text.size());
        const int bytes=WideCharToMultiByte(936,WC_NO_BEST_FIT_CHARS,text.data(),length,nullptr,0,nullptr,&substituted);
        if (!bytes || substituted) return {};
        QByteArray buffer(bytes,Qt::Uninitialized);
        if (WideCharToMultiByte(936,WC_NO_BEST_FIT_CHARS,text.data(),length,buffer.data(),bytes,nullptr,&substituted)!=bytes ||
            substituted) return {};
        gbk=QString::fromLatin1(buffer.toPercentEncoding());
    }
    static const QRegularExpression token(QStringLiteral(R"(%(?:s|\[s\]|\{s\}))"));
    auto placeholders=token.globalMatch(pattern);
    qsizetype start=0;
    QString url;
    while (placeholders.hasNext()) {
        const auto match=placeholders.next();
        url+=QStringView(pattern).sliced(start,match.capturedStart()-start);
        url+=match.capturedLength()==2 ? term : match.capturedView()[1]=='{' ? gbk : encoded;
        if (url.size()>32766) return {};
        start=match.capturedEnd();
    }
    url+=QStringView(pattern).sliced(start);
    return url.size()<=32766 ? url : QString();
}

QString expandSearchTemplate(const QString& pattern, const QString& text)
{
    // Only interpret placeholders in the template, never in the inserted text.
    const auto encoded=QString::fromLatin1(QUrl::toPercentEncoding(text));
    static const QRegularExpression placeholder(QStringLiteral(R"(%(?:s|\[s\]))"));
    QString result;
    qsizetype start=0;
    auto matches=placeholder.globalMatch(pattern);
    while (matches.hasNext()) {
        const auto match=matches.next();
        result+=QStringView(pattern).sliced(start,match.capturedStart()-start);
        result+=match.capturedLength()==2 ? text : encoded;
        start=match.capturedEnd();
        if (result.size()>32766) return {};
    }
    result+=QStringView(pattern).sliced(start);
    return result.size()<=32766 ? result : QString();
}

bool usableSearchWindow(HWND window, DWORD& pid)
{
    const auto handle = reinterpret_cast<platform::Window>(window);
    if (!GetWindowThreadProcessId(window,&pid) || !pid || pid==GetCurrentProcessId() ||
        !IsWindowVisible(window) || !IsWindowEnabled(window) ||
        (GetWindowLongPtrW(window,GWL_EXSTYLE) & (WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE)) ||
        !platform::windowSurface(handle).isEmpty()) return false;
    DWORD cloaked = 0;
    return FAILED(DwmGetWindowAttribute(window,DWMWA_CLOAKED,&cloaked,sizeof(cloaked))) || !cloaked;
}

BOOL CALLBACK collectSearchWindow(HWND hwnd, LPARAM data)
{
    DWORD pid = 0;
    if (!usableSearchWindow(hwnd,pid)) return TRUE;
    wchar_t title[1024]{};
    const auto length = GetWindowTextW(hwnd,title,static_cast<int>(std::size(title)));
    if (!length) return TRUE;
    const auto caption = QString::fromWCharArray(title,length).simplified();
    if (caption.isEmpty()) return TRUE;
    const auto window = reinterpret_cast<platform::Window>(hwnd);
    const auto process = platform::processFileName(window);
    const auto description = process.isEmpty() ? QStringLiteral("进程 %1").arg(pid) : process;
    SearchResultItem item{SearchResultKind::OpenWindow,caption,description,caption,
                          IsIconic(hwnd) ? QStringLiteral("已最小化") : QStringLiteral("窗口"),100};
    item.window = window;
    item.processId = pid;
    reinterpret_cast<QVector<SearchResultItem>*>(data)->append(std::move(item));
    return TRUE;
}

bool sameSearchTarget(const SearchResultItem& a,const SearchResultItem& b)
{
    if (a.kind!=b.kind) return false;
    if (a.kind==SearchResultKind::OpenWindow)
        return a.window==b.window && a.processId==b.processId;
    return a.payload==b.payload && a.browserHit.peer==b.browserHit.peer && a.browserHit.tab==b.browserHit.tab &&
        (a.kind!=SearchResultKind::Bookmark || (a.badge==b.badge && a.bookmarkFolder==b.bookmarkFolder));
}

bool activateSearchWindow(const SearchResultItem& item)
{
    DWORD pid = 0;
    const auto window = reinterpret_cast<HWND>(item.window);
    if (!usableSearchWindow(window,pid) || pid!=item.processId) return false;
    if (IsIconic(window) && !ShowWindowAsync(window,SW_RESTORE)) return false;
    return SetForegroundWindow(window) || platform::isForeground(item.window);
}

// Fixed destinations from the Windows Settings URI reference. The query only filters.
const QVector<SearchSettingsEntry>& windowsSettings()
{
    static const QVector<SearchSettingsEntry> pages{
        {QStringLiteral("显示"),"ms-settings:display",QStringLiteral("屏幕 亮度 缩放 分辨率 多显示器")},
        {QStringLiteral("高级显示"),"ms-settings:display-advanced",QStringLiteral("刷新率 显示器")},
        {QStringLiteral("夜间模式"),"ms-settings:nightlight",QStringLiteral("护眼 蓝光")},
        {QStringLiteral("图形设置"),"ms-settings:display-advancedgraphics",QStringLiteral("显卡 GPU")},
        {QStringLiteral("声音"),"ms-settings:sound",QStringLiteral("音量 音频 扬声器 麦克风 耳机")},
        {QStringLiteral("音量合成器"),"ms-settings:apps-volume",QStringLiteral("应用音量 混音器")},
        {QStringLiteral("通知"),"ms-settings:notifications",QStringLiteral("免打扰")},
        {QStringLiteral("电源和睡眠"),"ms-settings:powersleep",QStringLiteral("待机 电池")},
        {QStringLiteral("存储"),"ms-settings:storagesense",QStringLiteral("磁盘 空间 清理")},
        {QStringLiteral("多任务处理"),"ms-settings:multitasking",QStringLiteral("分屏 贴靠")},
        {QStringLiteral("剪贴板"),"ms-settings:clipboard",QStringLiteral("剪切板 历史")},
        {QStringLiteral("系统信息"),"ms-settings:about",QStringLiteral("关于 设备规格 版本")},
        {QStringLiteral("远程桌面"),"ms-settings:remotedesktop",QStringLiteral("RDP")},
        {QStringLiteral("投影到此电脑"),"ms-settings:project",QStringLiteral("无线投屏")},
        {QStringLiteral("蓝牙和设备"),"ms-settings:bluetooth",QStringLiteral("蓝牙 配对")},
        {QStringLiteral("鼠标"),"ms-settings:mousetouchpad",QStringLiteral("指针 滚轮")},
        {QStringLiteral("触摸板"),"ms-settings:devices-touchpad",QStringLiteral("手势")},
        {QStringLiteral("打印机和扫描仪"),"ms-settings:printers",QStringLiteral("打印 扫描")},
        {QStringLiteral("摄像头"),"ms-settings:camera",QStringLiteral("相机")},
        {QStringLiteral("自动播放"),"ms-settings:autoplay",QStringLiteral("移动设备")},
        {QStringLiteral("网络状态"),"ms-settings:network-status",QStringLiteral("互联网 IP")},
        {QStringLiteral("无线网络"),"ms-settings:network-wifi",QStringLiteral("WiFi WLAN Wi-Fi")},
        {QStringLiteral("以太网"),"ms-settings:network-ethernet",QStringLiteral("有线网络")},
        {QStringLiteral("移动热点"),"ms-settings:network-mobilehotspot",QStringLiteral("共享网络")},
        {QStringLiteral("飞行模式"),"ms-settings:network-airplanemode",QStringLiteral("无线")},
        {QStringLiteral("代理"),"ms-settings:network-proxy",QStringLiteral("网络代理")},
        {QStringLiteral("VPN"),"ms-settings:network-vpn",QStringLiteral("虚拟专用网络")},
        {QStringLiteral("个性化"),"ms-settings:personalization",QStringLiteral("外观")},
        {QStringLiteral("背景"),"ms-settings:personalization-background",QStringLiteral("壁纸 桌面")},
        {QStringLiteral("颜色"),"ms-settings:colors",QStringLiteral("深色 浅色 模式")},
        {QStringLiteral("锁屏界面"),"ms-settings:lockscreen",QStringLiteral("屏保")},
        {QStringLiteral("主题"),"ms-settings:themes",QStringLiteral("桌面")},
        {QStringLiteral("字体"),"ms-settings:fonts",QStringLiteral("字库")},
        {QStringLiteral("开始菜单"),"ms-settings:personalization-start",QStringLiteral("开始屏幕")},
        {QStringLiteral("任务栏"),"ms-settings:taskbar",QStringLiteral("托盘")},
        {QStringLiteral("已安装的应用"),"ms-settings:appsfeatures",QStringLiteral("卸载 程序 软件")},
        {QStringLiteral("默认应用"),"ms-settings:defaultapps",QStringLiteral("文件关联 浏览器")},
        {QStringLiteral("启动应用"),"ms-settings:startupapps",QStringLiteral("开机启动 自启")},
        {QStringLiteral("可选功能"),"ms-settings:optionalfeatures",QStringLiteral("组件")},
        {QStringLiteral("账户信息"),"ms-settings:yourinfo",QStringLiteral("账号 用户")},
        {QStringLiteral("登录选项"),"ms-settings:signinoptions",QStringLiteral("密码 PIN 指纹")},
        {QStringLiteral("日期和时间"),"ms-settings:dateandtime",QStringLiteral("时钟 时区")},
        {QStringLiteral("区域和语言"),"ms-settings:regionlanguage",QStringLiteral("语言包")},
        {QStringLiteral("输入"),"ms-settings:typing",QStringLiteral("键盘 拼写")},
        {QStringLiteral("高级键盘设置"),"ms-settings:keyboard-advanced",QStringLiteral("输入法")},
        {QStringLiteral("放大镜"),"ms-settings:easeofaccess-magnifier",QStringLiteral("缩放")},
        {QStringLiteral("辅助键盘"),"ms-settings:easeofaccess-keyboard",QStringLiteral("粘滞键 筛选键")},
        {QStringLiteral("隐私"),"ms-settings:privacy",QStringLiteral("权限")},
        {QStringLiteral("游戏模式"),"ms-settings:gaming-gamemode",QStringLiteral("游戏")},
        {QStringLiteral("Windows 更新"),"ms-settings:windowsupdate",QStringLiteral("更新 检查更新")},
        {QStringLiteral("更新历史记录"),"ms-settings:windowsupdate-history",QStringLiteral("补丁")},
        {QStringLiteral("恢复"),"ms-settings:recovery",QStringLiteral("重置")},
        {QStringLiteral("疑难解答"),"ms-settings:troubleshoot",QStringLiteral("故障排除")},
    };
    return pages;
}

struct FileFilter {
    bool initials=false;
    QString kind;
    QStringList extensions;

    explicit FileFilter(QString text)
    {
        text=text.toLower().trimmed();
        initials=text.startsWith("pinyin");
        if (initials) text=text.mid(6).trimmed();
        kind=text.section(':',0,0);
        if (kind=="ext") {
            extensions=text.mid(4).split(';',Qt::SkipEmptyParts);
            for (auto& ext:extensions) if (ext.startsWith('.')) ext.remove(0,1);
        }
    }
    bool accepts(const LocalFileEntry& file) const
    {
        if (kind.isEmpty()) return true;
        if (kind=="folder") return file.isDir;
        return !file.isDir && (kind=="file" || extensions.contains(QFileInfo(file.name).suffix().toLower()));
    }
};
}

namespace {
constexpr int UsageLimit=256;
constexpr int RankScale=10000;

// The manual specifies recency as a factor but does not prescribe a curve.
// Compute it per history entry, independent of the amount of matching data.
int recencyBonus(qint64 lastUsed,qint64 now)
{
    if (lastUsed<=0 || lastUsed>now) return 0;
    constexpr double halfLife=7.0*24*60*60;
    return qRound(800.0*std::exp2(-double(now-lastUsed)/halfLife));
}

// Stable keys survive changes to the enum order and to the displayed label.
// Save a fingerprint and the last activation time, never the query or arguments.
QByteArray usageKey(SearchResultKind kind,const QString& payload)
{
    if (payload.isEmpty()) return {};
    QByteArray prefix;
    switch (kind) {
    case SearchResultKind::Action: prefix="action:"; break;
    case SearchResultKind::SystemCommand: prefix="command:"; break;
    case SearchResultKind::WindowsSetting: prefix="settings:"; break;
    case SearchResultKind::Bookmark: prefix="bookmark:"; break;
    case SearchResultKind::LocalFile: prefix="file:"; break;
    default: return {};
    }
    const auto target=kind==SearchResultKind::LocalFile
        ? QDir::cleanPath(QDir::fromNativeSeparators(payload)).toCaseFolded() : payload;
    return QCryptographicHash::hash(prefix+target.toUtf8(),QCryptographicHash::Sha256);
}
}

void SuperSearchEngine::setTextCommandSource(AutomationTriggerEngine* source,const QString& process)
{
    textSource_=source;
    textProcess_=process;
}

bool SuperSearchEngine::resolveTextCommand(const SearchResultItem& item,const QString& term,TextCommandMatch& match) const
{
    return item.kind==SearchResultKind::TextCommand && textSource_ &&
           item.commandRevision==textSource_->textCommandRevision() &&
           textSource_->matchSelectedCommand(item.commandIndex,textProcess_,term,match) &&
           item.title==match.rule.keyword;
}

void SuperSearchEngine::setUsageFile(const QString& path)
{
    usageFile_=path;
    usage_.clear();
    if (path.isEmpty()) return;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size()>32768) return;
    const auto keys=QJsonDocument::fromJson(file.readAll()).array();
    QSet<QByteArray> seen;
    const auto now=QDateTime::currentSecsSinceEpoch();
    for (const auto& entry:keys) {
        const auto object=entry.toObject();
        const auto hex=(entry.isString() ? entry.toString() : object["key"].toString()).toLatin1();
        if (hex.size()!=64) continue;
        const auto key=QByteArray::fromHex(hex);
        if (key.size()!=32 || key.toHex()!=hex || seen.contains(key)) continue;
        const auto timestamp=object["lastUsed"].toInteger();
        seen.insert(key);
        usage_.append(UsageEntry{key,timestamp>0 && timestamp<=now ? timestamp : 0});
        if (usage_.size()==UsageLimit) break;
    }
}

bool SuperSearchEngine::saveUsage() const
{
    if (usageFile_.isEmpty()) return true;
    QJsonArray entries;
    for (const auto& record:usage_) {
        const auto key=QString::fromLatin1(record.key.toHex());
        if (record.lastUsed>0) entries.append(QJsonObject{{"key",key},{"lastUsed",record.lastUsed}});
        else entries.append(key);
    }
    const auto bytes=QJsonDocument(entries).toJson(QJsonDocument::Compact);
    QSaveFile file(usageFile_);
    return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size() && file.commit();
}

bool SuperSearchEngine::recordUse(SearchResultKind kind,const QString& payload)
{
    const auto key=usageKey(kind,payload);
    if (key.isEmpty()) return true;
    usage_.removeIf([&](const UsageEntry& record) { return record.key==key; });
    usage_.prepend(UsageEntry{key,QDateTime::currentSecsSinceEpoch()});
    if (usage_.size()>UsageLimit) usage_.removeLast();
    return saveUsage();
}

bool SuperSearchEngine::clearUsage()
{
    usage_.clear();
    return saveUsage();
}

QVector<SearchResultItem> SuperSearchEngine::search(const Document& doc, const QString& rawQuery, int maxResults,
                                                   const QVector<LocalFileEntry>& everythingFiles,QString* lookupError) const
{
    if (lookupError) lookupError->clear();
    QVector<SearchResultItem> results;
    if (maxResults<=0) return results;
    const auto appendDefault = [&](const QString& text) {
        if (text.trimmed().isEmpty()) return;
        if (doc.panel.searchDefaultMode=="action") {
            if (const auto* action=findAction(doc,doc.panel.searchDefaultAction))
                results.append({SearchResultKind::DefaultAction,QStringLiteral("运行动作 · ")+action->title,
                                text,action->id,QStringLiteral("默认"),200});
        } else if (doc.panel.searchDefaultMode=="command") {
            const auto target=expandSearchTemplate(doc.panel.searchDefaultTemplate,text);
            if (!target.trimmed().isEmpty())
                results.append({SearchResultKind::DefaultCommand,QStringLiteral("执行命令"),
                                target,target,QStringLiteral("默认"),200});
        }
    };
    if (rawQuery.startsWith(' ')) {
        appendDefault(rawQuery.mid(1));
        return results;
    }
    const auto& settings=doc.panel.searchExtensions;
    const auto query=parseScope(rawQuery,settings);
    const auto& q = query.term;
    const auto limitResults = [&] {
        struct HistoryRank { int position=0, bonus=0; };
        QHash<QByteArray,HistoryRank> ranks;
        if (!q.isEmpty() && !usage_.isEmpty()) {
            const auto now=QDateTime::currentSecsSinceEpoch();
            ranks.reserve(usage_.size());
            for (int i=0;i<usage_.size();++i) {
                const auto& entry=usage_.at(i);
                ranks.insert(entry.key,{UsageLimit-i,recencyBonus(entry.lastUsed,now)});
            }
        }
        // Rank before truncating, keeping Everything's own ordering intact.
        for (auto& item:results) {
            const auto rank=ranks.isEmpty() || item.everything ? HistoryRank{} :
                ranks.value(usageKey(item.kind,item.payload));
            item.recentRank=rank.position;
            item.rankingValue=qint64(item.baseHundredths())*(RankScale+rank.bonus);
        }
        std::stable_sort(results.begin(),results.end(),[](const auto& a,const auto& b) {
            if (a.rankingValue!=b.rankingValue) return a.rankingValue>b.rankingValue;
            return a.recentRank>b.recentRank;
        });
        if (results.size()>maxResults) results.resize(maxResults);
    };
    if (query.scope==SearchScope::Edited || query.scope==SearchScope::Added) {
        if (!settings.value("actions").enabled) return results;
        const bool edited = query.scope==SearchScope::Edited;
        const auto& ids = edited ? editedIds_ : addedIds_;
        for (const auto& id : ids) {
            const auto* action = findAction(doc,id);
            if (!action || !scoreActionSearch(*action,q)) continue;
            auto label = edited ? QStringLiteral("最近编辑") : QStringLiteral("最近安装");
            if (action->supportsRealtimeSearch) label += QStringLiteral(" · Tab");
            results.append({SearchResultKind::Action,action->title,action->description,id,label,100});
            if (results.size()>=maxResults) break;
        }
        return results;
    }

    const bool global=query.scope==SearchScope::Global;
    const bool command=global && q.startsWith('>');
    const auto terms=q.split(' ',Qt::SkipEmptyParts);
    const auto matches=[&](const QString& text) {
        qsizetype pos=0;
        for (const auto& term:terms) {
            pos=text.indexOf(term,pos,Qt::CaseInsensitive);
            if (pos<0) return false;
            pos+=term.size();
        }
        return true;
    };
    // Keep indexed initials as the fast path. A mixed spelling must
    // consume each term in order and cannot reuse an earlier character.
    const auto phonetic=[&](const QString& text,const QString& initials) {
        if (matches(initials)) return true;
        qsizetype next=0;
        for (const auto& term:terms) {
            const auto span=matchPinyin(text,term,next);
            if (!span) return false;
            next=span.end;
        }
        return true;
    };
    // Use identical matchers for global and explicit searches. Only the scope,
    // condition, minimum length and weight depend on how a source was selected.
    for (const auto& source:searchSources()) {
        const auto& key=source.key;
        const auto config=settings.value(key);
        // Default operations depend on the number of matches from all other sources.
        if (command || !config.enabled || key=="defaultOperations") continue;
        if (global) {
            if (!config.global || (!q.isEmpty() && q.size()<config.minimum)) continue;
            if (q.isEmpty() && key!="actions") continue;
        } else if (!query.sources.contains(key)) continue;
        const auto trigger=query.sources.value(key);
        const int weight=global ? config.priority : trigger.priority;
        const auto start=results.size();
        if (key=="actions") {
            for (const auto& action:doc.actions) {
                if (q.isEmpty() && global && results.size()-start>=8) break;
                const int score=scoreActionSearch(action,q);
                if (!score) continue;
                auto sub=action.description;
                if (!action.hotkey.isEmpty()) sub=sub.isEmpty() ? action.hotkey : sub+QStringLiteral(" · ")+action.hotkey;
                results.append({SearchResultKind::Action,action.title,sub,action.id,
                                action.supportsRealtimeSearch ? QStringLiteral("实时 · Tab") : QStringLiteral("动作"),score});
            }
        } else if (key=="documents" || key=="dictionary") {
            const bool docs=key=="documents";
            const auto reply=docs ? searchManual(q,maxResults) : searchDictionary(q,maxResults);
            if (!global && lookupError && !reply.error.isEmpty()) *lookupError=reply.error;
            for (const auto& match:reply.matches) {
                results.append({docs ? SearchResultKind::ManualTopic : SearchResultKind::DictionaryEntry,
                    match.title,match.subtitle,match.value,docs ? QStringLiteral("文档") : QStringLiteral("词典"),match.rank});
            }
        } else if (key=="calculator") {
            QString display,copy;
            if (evaluateQuickCalc(global ? q : "="+q,display,copy))
                results.append({SearchResultKind::Calculator,display,QStringLiteral("按 Enter 复制结果到剪贴板"),
                                copy,QStringLiteral("计算"),1000});
        } else if (key=="windows") {
            QVector<SearchResultItem> windows;
            EnumWindows(collectSearchWindow,reinterpret_cast<LPARAM>(&windows));
            for (auto& item : windows) {
                item.score = q.isEmpty() ? 100 :
                    item.title.compare(q,Qt::CaseInsensitive)==0 ? 950 :
                    item.title.startsWith(q,Qt::CaseInsensitive) ? 900 :
                    matches(item.title) ? 800 : matches(item.subtitle) ? 750 :
                    phonetic(item.title,pinyinInitials(item.title)) ? 700 : 0;
                if (item.score) results.append(std::move(item));
            }
        } else if (key=="settings") {
            for (const auto& page : settingsPages_) {
                const int rank = matches(page.title) ? 900 : phonetic(page.title,pinyinInitials(page.title)) ? 800 :
                    matches(page.description) || matches(page.identifier) ? 600 : 0;
                if (rank) results.append({SearchResultKind::SystemCommand,page.title,page.description,
                                          "settings/"+page.identifier,QStringLiteral("设置"),rank});
            }
        } else if (key=="textCommands" && textSource_) {
            const auto& rules=textSource_->config().textCommands;
            for (qsizetype i=0;i<rules.size();++i) {
                if (!textSource_->textCommandAvailable(i,textProcess_)) continue;
                const auto& rule=rules.at(i);
                const auto* action=rule.actionId.isEmpty() ? nullptr : findAction(doc,rule.actionId);
                if (!rule.actionId.isEmpty() && !action) continue;
                TextCommandMatch match;
                const bool ready=!rule.regularExpression || textSource_->matchSelectedCommand(i,textProcess_,q,match);
                const auto info=(rule.group+" "+rule.description).simplified();
                const int rank=q.isEmpty() ? 500 :
                    !rule.regularExpression && rule.keyword.compare(q,rule.caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive)==0 ? 980 :
                    rule.regularExpression && ready ? 970 :
                    rule.keyword.startsWith(q,Qt::CaseInsensitive) ? 870 : matches(rule.keyword) ? 790 :
                    matches(info) || (action && matches(action->title)) ? 740 :
                    phonetic(info,pinyinInitials(info)) ? 670 : 0;
                if (!rank) continue;
                const auto type=action ? action->title :
                    rule.operation.type!=QuickActionType::None ? quickActionTypeLabel(rule.operation.type) :
                    !rule.shortcut.isEmpty() ? rule.shortcut :
                    !rule.inputScript.isEmpty() ? QStringLiteral("键入内容") : QStringLiteral("输入文本");
                QStringList parts;
                if (!rule.group.isEmpty()) parts.append(rule.group);
                if (!rule.description.isEmpty()) parts.append(rule.description.simplified());
                parts.append(type);
                if (!ready) parts.append(QStringLiteral("请输入匹配内容"));
                results.append({SearchResultKind::TextCommand,rule.keyword,parts.join(QStringLiteral(" · ")),
                                rule.keyword,QStringLiteral("文本指令"),rank});
                results.last().commandIndex=i;
                results.last().commandRevision=textSource_->textCommandRevision();
            }
        } else if (key=="snippets") {
            if (config.snippetFile.isEmpty()) continue;
            const auto condition=global ? config.condition : trigger.condition;
            const auto fileKeyword=condition.section(':',0,0);
            const bool literal=condition.endsWith(":1");
            const auto snippetMatches=[&](const QString& value) {
                return literal ? value.contains(q,Qt::CaseInsensitive) : matches(value);
            };
            for (const auto& snippet:snippets_) {
                if (!snippet.sourceName.contains(fileKeyword,Qt::CaseInsensitive)) continue;
                const int rank=snippet.title.compare(q,Qt::CaseInsensitive)==0 ? 960 :
                    snippet.title.startsWith(q,Qt::CaseInsensitive) ? 850 :
                    snippetMatches(snippet.title) ? 780 : !literal && phonetic(snippet.title,snippet.initials) ? 680 :
                    snippetMatches(snippet.description) ? 640 : snippetMatches(snippet.body) ? 570 : 0;
                if (!rank) continue;
                const auto preview=!snippet.description.isEmpty() ? snippet.description.left(120).simplified() :
                    snippet.title==snippet.body ? QString() : snippet.body.left(120).simplified();
                results.append({SearchResultKind::Snippet,snippet.title.left(120),preview,
                                snippet.body,QStringLiteral("文本"),rank});
            }
        } else if (key=="web") {
            const auto space=q.indexOf(' ');
            const auto word=q.section(' ',0,0).toCaseFolded();
            // Direct shortcuts participate in global search. Shared extension
            // triggers (web, or another configured prefix) list all engines.
            if (global && (space<0 || doc.panel.searchActionWords.contains(word))) continue;
            const auto found=std::find_if(config.engines.cbegin(),config.engines.cend(),[&](const WebEngine& e) {
                return e.keyword.compare(word,Qt::CaseInsensitive)==0;
            });
            const bool single=found!=config.engines.cend() && space>=0;
            if (global && !single) continue;
            const auto text=single ? q.mid(space+1).trimmed() : q;
            for (const auto& engine:config.engines) {
                if (single && &engine!=&*found) continue;
                const auto url=webSearchTarget(engine.pattern,text);
                if (url.isEmpty()) {
                    if (single) return {};
                    continue;
                }
                const auto title=single && !text.isEmpty() ? text : engine.name;
                const auto subtitle=text.isEmpty() ? engine.keyword :
                    QStringLiteral("%1 搜索 “%2”").arg(engine.name,text);
                results.append({SearchResultKind::WebSearch,title,subtitle,url,QStringLiteral("网络"),single ? 980 : 720});
                if (single && !text.isEmpty() && !engine.suggestUrl.isEmpty())
                    results.last().webKeyword=engine.keyword;
                results.last().icon=engine.name.left(1).toUpper();
            }
        } else if (key=="browserTabs" || key=="browserHistory" || key=="bookmarks") {
            for (const auto& hit:browserHits_) {
                if (hit.source!=key) continue;
                const auto browser=hit.browser=="msedge" ? QStringLiteral("Edge") : QStringLiteral("Chrome");
                const auto kind=key=="browserTabs" ? SearchResultKind::BrowserTab :
                                key=="bookmarks" ? SearchResultKind::Bookmark : SearchResultKind::BrowserHistory;
                const auto base=key=="browserTabs" ? 880 : key=="bookmarks" ? 800 : 740;
                const int rank=browserRank(terms,base,hit.title,hit.url,hit.folder,
                    browserInitials(hit.title),browserInitials(hit.folder),true);
                results.append({kind,hit.title,hit.url,hit.url,browser,rank});
                results.last().browserHit=hit;
                results.last().bookmarkFolder=hit.folder;
            }
            if (key=="bookmarks") for (const auto& bm : bookmarks_) {
                if (liveBookmarks_.contains(bm.source)) continue;
                const int rank=browserRank(terms,800,bm.name,bm.url,bm.folder,
                    bm.nameInitials,bm.folderInitials,false);
                if (!rank) continue;
                results.append({SearchResultKind::Bookmark,bm.name,bm.url,bm.url,bm.source,rank});
                results.last().bookmarkFolder=bm.folder;
            }
        } else if (key=="system") {
            for (const auto& page : windowsSettings()) {
                const int rank = q.isEmpty() ? 500 :
                    page.title.compare(q,Qt::CaseInsensitive)==0 ? 960 :
                    page.title.startsWith(q,Qt::CaseInsensitive) ? 900 :
                    matches(page.title) ? 830 :
                    matches(page.description) || matches(page.identifier.sliced(12)) ? 770 :
                    phonetic(page.title,pinyinInitials(page.title)) ? 700 : 0;
                if (rank) results.append({SearchResultKind::WindowsSetting,page.title,page.identifier,
                                          page.identifier,QStringLiteral("系统设置"),rank});
            }
        } else if (key=="everything") {
            // The server has evaluated arbitrary expressions. A second literal match
            // here would discard valid paths (e.g. ext:pdf or quoted folders).
            for (const auto& file:everythingFiles) {
                results.append({SearchResultKind::LocalFile,file.name,file.path,file.path,
                                file.isDir ? QStringLiteral("目录") : QStringLiteral("文件"),850});
                results.last().file=file.details;
                results.last().file.folder=file.isDir;
                results.last().everything=true;
            }
        } else if (key=="programs" || key=="files") {
            const bool programs=key=="programs";
            const FileFilter filter(programs ? QStringLiteral("ext:lnk;exe;appref-ms") :
                                    global ? config.condition : trigger.condition);
            const auto appendFile=[&](const LocalFileEntry& file) {
                if (!filter.accepts(file)) return;
                const int rank=file.name.compare(q,Qt::CaseInsensitive)==0 ? 950 :
                    file.name.startsWith(q,Qt::CaseInsensitive) ? 850 : matches(file.name) ? 750 :
                    (programs || filter.initials) && phonetic(file.name,file.initials) ? 650 :
                    !global && matches(file.path) ? 550 : 0;
                if (!rank) return;
                const auto badge=file.isDir ? QStringLiteral("目录") :
                    programs ? QStringLiteral("程序") : QStringLiteral("文件");
                results.append({SearchResultKind::LocalFile,file.name,file.path,file.path,badge,rank});
                results.last().file=file.details;
                results.last().file.folder=file.isDir;
                results.last().program=programs;
            };
            const auto& files=(!programs && indexedFiles_) ? *indexedFiles_ : localFiles_;
            for (const auto& file:files) appendFile(file);
            if (programs) for (const auto& file:programs_) appendFile(file);
        }
        for (auto i=start;i<results.size();++i) {
            auto& item=results[i];
            item.weightedHundredths=item.score*weight;
            item.score=std::max(1,(item.weightedHundredths+50)/100);
        }
    }
    // Keep the highest weighted hit across programs and the two file sources.
    if (!everythingFiles.isEmpty() || (global && settings.value("programs").global) || query.sources.contains("programs")) {
        const auto pathKey=[](const QString& path) {
            return QDir::fromNativeSeparators(path).toCaseFolded();
        };
        QMap<QString,int> best;
        for (const auto& item:std::as_const(results)) if (item.kind==SearchResultKind::LocalFile)
            best[pathKey(item.payload)]=std::max(best.value(pathKey(item.payload)),item.baseHundredths());
        results.removeIf([&](const SearchResultItem& item) {
            if (item.kind!=SearchResultKind::LocalFile) return false;
            const auto key=pathKey(item.payload);
            if (best.value(key)!=item.baseHundredths()) return true;
            best.remove(key);
            return false;
        });
    }
    if (!global) {
        if (q.isEmpty() && maxResults>=2 && query.sources.contains("system") && query.sources.contains("programs")
            && query.sources.value("system").priority==query.sources.value("programs").priority) {
            int slotsLeft=maxResults-std::min(maxResults/2,static_cast<int>(windowsSettings().size()));
            results.removeIf([&](const auto& item) {
                return item.kind==SearchResultKind::LocalFile && slotsLeft--<=0;
            });
        }
        limitResults();
        return results;
    }
    if (q.isEmpty()) {
        for (int i=0;i<4;++i) {
            results.append({SearchResultKind::SystemCommand,QString::fromUtf8(kSystemCommands[i].title),
                            QStringLiteral(">%1").arg(QString::fromLatin1(kSystemCommands[i].key)),
                            QString::fromLatin1(kSystemCommands[i].key),QStringLiteral("命令"),50-i});
        }
        limitResults();
        return results;
    }

    // 2. Direct URL or local path
    if (q.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive)
        || q.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive)) {
        results.append({SearchResultKind::Url, QStringLiteral("打开网址：%1").arg(q), QStringLiteral("使用默认浏览器访问"), q, QStringLiteral("网址"), 950});
    } else if ((q.size() >= 3 && q[1] == QLatin1Char(':') && (q[2] == QLatin1Char('\\') || q[2] == QLatin1Char('/')))
               && QFileInfo::exists(q) && std::none_of(results.cbegin(),results.cend(),[&](const auto& row) {
                   return row.kind==SearchResultKind::LocalFile &&
                          QDir::toNativeSeparators(row.payload).compare(QDir::toNativeSeparators(q),Qt::CaseInsensitive)==0;
               })) {
        const QFileInfo info(q);
        results.append({SearchResultKind::LocalFile, info.fileName().isEmpty() ? q : info.fileName(), q, q, QStringLiteral("路径"), 940});
        results.last().file=fileDetails(info,info.isDir());
    }

    // 3. System commands (forced with '>' or fuzzy match)
    const bool cmdMode = command;
    const QString cmdQuery = cmdMode ? q.mid(1).trimmed() : q;
    for (const auto& c : kSystemCommands) {
        const QString title = QString::fromUtf8(c.title);
        const QString kw = QString::fromUtf8(c.keywords);
        const QString key = QString::fromLatin1(c.key);
        if (cmdMode && cmdQuery.isEmpty()) {
            results.append({SearchResultKind::SystemCommand, title, QStringLiteral(">%1").arg(key), key, QStringLiteral("命令"), 850});
        } else if (!cmdQuery.isEmpty() && (title.contains(cmdQuery, Qt::CaseInsensitive) || kw.contains(cmdQuery, Qt::CaseInsensitive))) {
            results.append({SearchResultKind::SystemCommand, title, QStringLiteral(">%1").arg(key), key, QStringLiteral("命令"), cmdMode ? 900 : 400});
        }
    }

    if (!cmdMode) {
        const auto matchesFound=results.size();
        if (!matchesFound) appendDefault(rawQuery);
        const auto config=settings.value("defaultOperations");
        // An action search can include an operations tab even with many hits.
        const bool offerOperations=matchesFound<2 || std::any_of(results.cbegin(),results.cend(),
            [](const auto& row){return row.kind==SearchResultKind::Action;});
        if (config.enabled && config.global && q.size()>=config.minimum && offerOperations) {
            QSet<QString> targets;
            bool direct=false;
            for (const auto& row:std::as_const(results)) {
                if (row.kind==SearchResultKind::LocalFile || row.kind==SearchResultKind::Url ||
                    row.kind==SearchResultKind::Bookmark || row.kind==SearchResultKind::DefaultCommand)
                    targets.insert(row.payload.trimmed());
                if (row.kind==SearchResultKind::LocalFile || row.kind==SearchResultKind::Url || row.kind==SearchResultKind::WebSearch) direct=true;
            }
            // Do not replace the configured no-match action or silently re-enable it.
            const int score=matchesFound ? config.priority : 1;
            const auto add=[&](const QString& title,const QString& detail,const QString& target,const QString& icon) {
                if (target.trimmed().isEmpty() || target.size()>32766 || title.trimmed().isEmpty() ||
                    targets.contains(target.trimmed())) return;
                targets.insert(target.trimmed());
                results.append({SearchResultKind::DefaultOperation,title,detail,target,QStringLiteral("默认操作"),score});
                results.last().icon=icon;
            };
            if (config.runCommand && !direct && !results.isEmpty()) {
                const auto title=QStringLiteral("作为命令运行");
                const auto detail=QStringLiteral("运行命令 ")+rawQuery;
                if (!matchesFound && results.first().kind==SearchResultKind::DefaultCommand &&
                    results.first().payload==rawQuery) {
                    auto& row=results.first();
                    row.title=title;
                    row.subtitle=detail;
                    row.badge=QStringLiteral("默认操作");
                    row.icon="play";
                    row.operation="run";
                } else add(title,detail,rawQuery,"play");
            }
            if (config.openWebsite && !direct) {
                const auto url=suggestedWebsite(q);
                add(QStringLiteral("打开网址 ")+url,QStringLiteral("作为网址打开"),url,"globe");
            }
            QVector<SearchOperation> extra;
            QString error;
            if (parseSearchOperations(config.extraCommands,extra,error)) {
                for (const auto& op:extra) {
                    const auto target=expandSearchTemplate(op.target,rawQuery);
                    add(expandSearchTemplate(op.title,rawQuery),target,target,op.icon);
                }
            }
        }
        if (results.isEmpty()) return results;
        // A web suggestion always follows real results, including low-priority hits.
        const auto web=settings.value("web");
        if (web.enabled && web.global && q.size()>=web.minimum &&
            std::none_of(results.cbegin(),results.cend(),[](const auto& row){return row.kind==SearchResultKind::WebSearch;})) {
            for (const auto& engine:web.engines) {
                if (engine.keyword.compare("bing",Qt::CaseInsensitive)!=0) continue;
                const auto url=webSearchTarget(engine.pattern,q);
                if (!url.isEmpty() && std::none_of(results.cbegin(),results.cend(),[&](const auto& row){return row.payload==url;})) {
                    results.append({SearchResultKind::WebSearch,engine.name,QStringLiteral("%1 搜索 “%2”").arg(engine.name,q),
                                    url,QStringLiteral("搜索"),0});
                    results.last().icon=engine.name.left(1).toUpper();
                }
                break;
            }
        }
    }

    limitResults();
    return results;
}

namespace {
bool browserLink(SearchResultKind kind)
{
    return kind==SearchResultKind::BrowserTab || kind==SearchResultKind::BrowserHistory ||
           kind==SearchResultKind::Bookmark;
}

QMimeData* browserLinkData(const QString& text)
{
    auto* mime=new QMimeData;
    const QUrl url(text,QUrl::StrictMode);
    if (url.isValid() && !url.host().isEmpty() && url.userInfo().isEmpty() &&
        (url.scheme()=="https" || url.scheme()=="http"))
        mime->setUrls({url});
    // Some editors accept only text. Keep percent escapes, query order and fragments.
    mime->setText(text);
    return mime;
}

class SearchResultList final : public QListWidget {
public:
    explicit SearchResultList(const QVector<SearchResultItem>& rows) : rows_(rows)
    {
        setDragDropMode(QAbstractItemView::DragOnly);
        setDefaultDropAction(Qt::CopyAction);
    }

protected:
    void startDrag(Qt::DropActions supported) override
    {
        const int index=currentRow();
        const bool link=index>=0 && index<rows_.size() && browserLink(rows_.at(index).kind);
        QScopedValueRollback<bool> guard(draggingLink_,link);
        QListWidget::startDrag(supported);
        // A native drop may consume the mouse release outside this viewport.
        if (dragFinished) dragFinished();
    }

    Qt::DropActions supportedDropActions() const override { return Qt::CopyAction; }

    QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override
    {
        if (items.size() != 1) return nullptr;
        const int index = row(items.first());
        if (index < 0 || index >= rows_.size()) return nullptr;
        const auto& result = rows_.at(index);
        if (result.kind == SearchResultKind::Action) return nullptr;
        if (browserLink(result.kind)) return browserLinkData(result.payload);
        auto* mime = new QMimeData;
        if (result.isPath()) {
            if (!QFileInfo::exists(result.payload)) { delete mime; return nullptr; }
            mime->setUrls({QUrl::fromLocalFile(result.payload)});
            mime->setText(QDir::toNativeSeparators(result.payload));
        } else if (result.kind == SearchResultKind::SystemCommand || result.kind == SearchResultKind::OpenWindow) {
            mime->setText(result.title);
        } else {
            if (result.kind != SearchResultKind::Calculator && result.kind != SearchResultKind::Snippet &&
                result.kind != SearchResultKind::DictionaryEntry &&
                result.kind != SearchResultKind::TextCommand) {
                const QUrl url(result.payload);
                if (url.isValid() && (url.scheme() == "https" || url.scheme() == "http"))
                    mime->setUrls({url});
            }
            mime->setText(result.payload);
        }
        return mime;
    }

public:
    bool draggingLink() const {return draggingLink_;}
    std::function<void()> dragFinished;
private:
    bool draggingLink_=false;
    const QVector<SearchResultItem>& rows_;
};

QIcon searchMenuIcon(const QByteArray& path)
{
    const auto svg=QByteArrayLiteral("<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24' viewBox='0 0 24 24'>"
        "<path stroke='#555' fill='none' stroke-width='1.55' stroke-linecap='round' stroke-linejoin='round' d='")
        +path+"'/></svg>";
    QSvgRenderer renderer(svg);
    QIcon icon;
    for (const auto size:{16,20,24,32,48}) {
        QPixmap pixmap(size,size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        renderer.render(&painter);
        painter.end();
        icon.addPixmap(pixmap);
        icon.addPixmap(pixmap,QIcon::Active);
    }
    return icon;
}

QIcon searchSettingsIcon()
{
    return searchMenuIcon("M10 2h4l1 3 2 1 3-1 2 4-2 2v2l2 2-2 4-3-1-2 1-1 3h-4l-1-3-2-1-3 1-2-4 2-2v-2L2 9l2-4 3 1 2-1Z M16 12a4 4 0 1 1-8 0 4 4 0 1 1 8 0");
}

QIcon searchResultIcon(const SearchResultItem& item,const Document& doc)
{
    auto icon = searchSymbol(item.icon,doc);
    if (icon.isNull()) {
        static const QIcon magnifier=[] {
            QPixmap image(96,96);
            image.fill(Qt::transparent);
            QPainter painter(&image);
            painter.scale(3,3);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(QPen(QColor("#32baff"),2,Qt::SolidLine,Qt::RoundCap));
            painter.drawEllipse(QPointF(13,13),12,12);
            painter.drawLine(QPointF(21.5,21.5),QPointF(31,31));
            painter.end();
            return QIcon(image);
        }();
        icon=magnifier;
    }
    const auto badge = searchSymbol(item.secondaryIcon,doc);
    if (badge.isNull()) return icon;
    QPixmap canvas(64,64);
    canvas.fill(Qt::transparent);
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawPixmap(QRect(0,0,52,52),icon.pixmap(52,52));
    painter.fillRect(32,32,32,32,Qt::white);
    painter.drawPixmap(QRect(32,32,32,32),badge.pixmap(32,32));
    painter.end();
    return QIcon(canvas);
}

QIcon lookupIcon(bool manual)
{
    QPixmap image(64,64);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(2,2);
    p.setPen(QPen(QColor("#41658f"),1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    p.setBrush(QColor("#edf5ff"));
    if (manual) {
        p.drawRoundedRect(QRectF(5,3,22,26),2,2);
        p.drawLine(10,4,10,28);
        for (int y:{10,15,20}) p.drawLine(14,y,23,y);
    } else {
        p.drawRoundedRect(QRectF(2,7,28,18),2,2);
        p.drawLine(16,8,16,24);
        p.drawPolyline(QPolygonF{{5,21},{9,11},{13,21}});
        p.drawLine(7,17,11,17);
        p.drawLine(19,14,27,14);
        p.drawLine(23,11,23,14);
        p.drawPolyline(QPolygonF{{20,14},{22,18},{26,21}});
        p.drawPolyline(QPolygonF{{26,14},{24,18},{20,21}});
    }
    p.end();
    return QIcon(image);
}

QIcon browserResultIcon(bool tab)
{
    QPixmap image(64,64);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(2,2);
    p.setPen(QPen(QColor("#1287ef"),2.25,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    if (tab) {
        p.drawEllipse(QRectF(3,3,26,26));
        p.drawEllipse(QRectF(10,3,12,26));
        p.drawLine(4,12,28,12);
        p.drawLine(4,20,28,20);
    } else {
        p.drawArc(QRectF(5,4,23,24),175*16,-300*16);
        p.drawPolyline(QPolygonF{{1.5,11},{5,16},{10,12}});
        p.drawPolyline(QPolygonF{{16,9},{16,16},{21,19}});
    }
    p.end();
    return QIcon(image);
}

QIcon bookmarkIcon()
{
    static const QIcon icon=[] {
        QPixmap image(64,64);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(2,2);
        p.setPen(QPen(QColor("#1287ef"),2.2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.setBrush(QColor("#e9f2ff"));
        p.drawPolygon(QPolygonF{{7,3},{25,3},{25,29},{16,22},{7,29}});
        p.drawLine(QPointF(12,10),QPointF(20,10));
        p.drawLine(QPointF(12,15),QPointF(18,15));
        p.end();
        return QIcon(image);
    }();
    return icon;
}

QImage installedBrowserImage(const QString& relative)
{
    for (const auto* root:{"ProgramFiles","ProgramFiles(x86)","LOCALAPPDATA"}) {
        const auto path=qEnvironmentVariable(root);
        if (path.isEmpty()) continue;
        const auto image=loadActionIcon(QDir(path).filePath(relative));
        if (!image.isNull()) return image;
    }
    return {};
}

QIcon browserRowIcon(const SearchResultItem& item)
{
    static const auto tab=browserResultIcon(true);
    static const auto history=browserResultIcon(false);
    const auto badge=item.kind==SearchResultKind::BrowserTab ? tab :
                     item.kind==SearchResultKind::Bookmark ? bookmarkIcon() : history;
    // Browser-provided pixels belong to this result. Only cache the static fallback.
    if (item.badge!="Chrome" && item.badge!="Edge") return badge;
    static const QImage chrome=installedBrowserImage("Google/Chrome/Application/chrome.exe");
    static const QImage edge=installedBrowserImage("Microsoft/Edge/Application/msedge.exe");
    const bool site=!item.browserHit.siteIcon.isNull();
    const auto& app=site ? item.browserHit.siteIcon : (item.badge=="Chrome" ? chrome : edge);
    if (app.isNull()) return badge;
    static QHash<QPair<QString,int>,QIcon> icons;
    const auto key=qMakePair(item.badge,int(item.kind));
    if (!site) {
        if (const auto it=icons.constFind(key);it!=icons.cend()) return it.value();
    }
    QPixmap canvas(96,96);
    canvas.fill(Qt::transparent);
    QPainter p(&canvas);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRect(0,0,90,90),app);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawRoundedRect(QRectF(49,49,47,47),10,10);
    badge.paint(&p,QRect(50,50,45,45));
    p.end();
    if (site) return QIcon(canvas);
    return icons.insert(key,QIcon(canvas)).value();
}

QString targetHint(SearchResultKind kind)
{
    switch (kind) {
    case SearchResultKind::OpenWindow:
        return QStringLiteral("Enter 切换到窗口  ·  Ctrl+C 复制标题  ·  → 更多操作");
    case SearchResultKind::BrowserTab:
        return QStringLiteral("Enter 切换到标签页  ·  Ctrl+C 复制网址  ·  → 更多操作");
    case SearchResultKind::BrowserHistory:
        return QStringLiteral("Enter 打开历史网址  ·  Ctrl+C 复制网址  ·  → 更多操作");
    case SearchResultKind::Bookmark:
        return QStringLiteral("Enter 打开书签  ·  Ctrl+C 复制网址  ·  → 更多操作");
    default:
        return {};
    }
}

QIcon snippetIcon()
{
    QPixmap pixmap(64,64);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(2,2);
    const QColor color("#496580");
    painter.setPen(QPen(color,2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    painter.drawEllipse(QRectF(2,3,28,23));
    painter.drawPolyline(QPolygonF{{6,23},{3,29},{11,26}});
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    for (int x:{9,16,23}) painter.drawEllipse(QPointF(x,14.5),1.4,1.4);
    painter.end();
    return QIcon(pixmap);
}

QIcon operationIcon(const SearchResultItem& item,const Document& doc)
{
    if (item.icon!="play" && item.icon!="globe") {
        const auto symbol=searchSymbol(item.icon,doc);
        if (!symbol.isNull()) return symbol;
    }
    QPixmap pixmap(64,64);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(2,2);
    painter.setPen(QPen(QColor("#d49000"),1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    if (item.icon=="globe") {
        painter.drawEllipse(QPointF(16,16),14,14);
        painter.drawEllipse(QPointF(16,16),6,14);
        painter.drawLine(3,11,29,11);
        painter.drawLine(3,21,29,21);
    } else if (item.icon=="play") {
        painter.drawPolygon(QPolygonF{{5,2},{29,16},{5,30}});
    } else {
        painter.drawEllipse(QPointF(13,13),10,10);
        painter.drawLine(20,20,29,29);
    }
    painter.end();
    return QIcon(pixmap);
}

QIcon searchPinIcon(bool pinned)
{
    QPixmap image(60,60);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(3,3);
    painter.translate(10,10);
    if (!pinned) painter.rotate(38);
    painter.setPen(QPen(pinned ? QColor("#1d4ed8") : QColor("#596578"),1.5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    if (pinned) painter.setBrush(QColor("#bfdbfe"));
    painter.drawPolygon(QPolygonF{{-5,-8},{5,-8},{3,-5},{3,-1},{7,3},{-7,3},{-3,-1},{-3,-5}});
    painter.drawLine(0,3,0,9);
    painter.end();
    return QIcon(image);
}

void pasteSearchText(QLineEdit* input)
{
    if (input->isReadOnly() || !input->isEnabled()) return;
    const auto* mime=QApplication::clipboard()->mimeData();
    if (!mime || !mime->hasText()) return;
    // Preserve inline whitespace, especially an explicit leading command prefix.
    // Do not turn a leading line break into that prefix.
    static const QRegularExpression breaks(QStringLiteral("\\R+"));
    const auto text=mime->text().split(breaks,Qt::SkipEmptyParts).join(' ');
    if (!text.isEmpty()) input->insert(text);
}
}

// Use the same wrap mode for measuring and painting. An Everything condition
// can be one unbroken string several thousand characters long.
class SearchHintColumn final : public QLabel {
public:
    SearchHintColumn(QWidget* parent,const char* name) : QLabel(parent)
    {
        setObjectName(name);
        setTextFormat(Qt::PlainText);
        setAlignment(Qt::AlignTop|Qt::AlignLeft);
        setMargin(9);
        layout_.setDocumentMargin(0);
        layout_.setUndoRedoEnabled(false);
        auto option=layout_.defaultTextOption();
        option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        layout_.setDefaultTextOption(option);
    }

    int requiredHeight(int width)
    {
        if (layout_.defaultFont()!=font()) layout_.setDefaultFont(font());
        if (layout_.toPlainText()!=text()) layout_.setPlainText(text());
        layout_.setTextWidth(width-2*margin());
        return 2*margin()+qCeil(layout_.size().height());
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0,0,0,136));
        painter.drawRoundedRect(rect(),5,5);
        painter.translate(margin(),margin());
        QAbstractTextDocumentLayout::PaintContext context;
        context.palette.setColor(QPalette::Text,Qt::white);
        context.clip=event->rect().translated(-margin(),-margin());
        layout_.documentLayout()->draw(&painter,context);
    }

private:
    QTextDocument layout_;
};

class SearchHintOverlay final : public QScrollArea {
public:
    explicit SearchHintOverlay(QWidget* parent) : QScrollArea(parent)
    {
        setObjectName("searchHintOverlay");
        setFocusPolicy(Qt::NoFocus);
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setViewportMargins(10,54,10,10);
        setCursor(Qt::ArrowCursor);
        setStyleSheet(QStringLiteral(
            "QScrollArea#searchHintOverlay {background:rgba(0,0,0,80); border-radius:6px;}"
            "QLabel#searchHintTitle {color:white; background:rgba(0,0,0,135);"
            " font-size:20px; padding:6px 11px; border-radius:3px;}"
            "QScrollBar:vertical {width:8px; background:transparent;}"
            "QScrollBar::handle:vertical {background:rgba(255,255,255,190); border-radius:4px; min-height:18px;}"
            "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {height:0;}"
            "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {background:transparent;}"));
        auto* body=new QWidget;
        setWidget(body);
        body->setAutoFillBackground(false);
        viewport()->setAutoFillBackground(false);
        title_=new QLabel(QStringLiteral("搜索提示"),this);
        title_->setObjectName("searchHintTitle");
        global_=new SearchHintColumn(body,"searchHintGlobal");
        features_=new SearchHintColumn(body,"searchHintPanel");
        triggers_=new SearchHintColumn(body,"searchHintTriggers");
        hide();
    }

    void setSections(const QStringList& global,const QStringList& features,const QStringList& triggers)
    {
        global_->setText(global.join('\n'));
        features_->setText(features.join('\n'));
        triggers_->setText(triggers.join('\n'));
        if (isVisible()) arrangeColumns();
    }

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QScrollArea::resizeEvent(event);
        title_->adjustSize();
        title_->move((width()-title_->width())/2,(54-title_->height())/2);
        arrangeColumns();
    }

private:
    void arrangeColumns()
    {
        const int width=viewport()->width();
        if (width<80) return;
        constexpr int gap=10;
        const bool stacked=width<555;
        auto type=font();
        type.setFamilies({"Consolas","Segoe UI Symbol","Microsoft YaHei UI"});
        type.setPixelSize(width>=880 ? 16 : 13);
        const int left=stacked ? width : (width-2*gap)*28/100;
        const int middle=stacked ? width : (width-left-2*gap)/2;
        const int right=stacked ? width : width-left-middle-2*gap;
        for (auto* column:{global_,features_,triggers_}) column->setFont(type);
        const int a=global_->requiredHeight(left);
        const int b=features_->requiredHeight(middle);
        const int c=triggers_->requiredHeight(right);
        if (stacked) {
            global_->setGeometry(0,0,width,a);
            features_->setGeometry(0,a+gap,width,b);
            triggers_->setGeometry(0,a+b+2*gap,width,c);
            widget()->resize(width,a+b+c+2*gap);
        } else {
            const int h=std::max({a,b,c,viewport()->height()});
            global_->setGeometry(0,0,left,h);
            features_->setGeometry(left+gap,0,middle,h);
            triggers_->setGeometry(left+middle+2*gap,0,right,h);
            widget()->resize(width,h);
        }
        verticalScrollBar()->setSingleStep(type.pixelSize()*2);
    }

    QLabel* title_;
    SearchHintColumn *global_,*features_,*triggers_;
};

SuperSearchWindow::SuperSearchWindow(QWidget* parent)
    : QDialog(parent, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool)
{
    setObjectName(QStringLiteral("superSearchWindow"));
    connect(&snippetChanges(),&SnippetChanges::saved,this,[this](const QString& path) {
        if (!indexed_) return;
        const auto paths=document_.panel.searchExtensions.value("snippets").snippetPaths();
        for (const auto& entry:paths) {
            if (QFileInfo(entry)!=QFileInfo(path)) continue;
            refreshSnippets();
            updateIndexedResults("snippets");
            break;
        }
    });
    setWindowTitle(QStringLiteral("ActionPanel · 全局超级搜索"));
    setFixedWidth(640);
    setAttribute(Qt::WA_TranslucentBackground);
    setStyleSheet(QStringLiteral(
        "QDialog#superSearchWindow { background:transparent; border:none; }"
        "QLineEdit#superSearchInput { font-size:26px; padding:4px 9px; border:none; border-radius:0; background:transparent; color:#101010; }"
        "QPushButton#superSearchPin {background:transparent; border:none; border-radius:6px; padding:0px;}"
        "QPushButton#superSearchPin:hover, QPushButton#superSearchPin:checked {background:#e3efff;}"
        "QListWidget#superSearchResults { border:none; background:transparent; outline:none; padding:0px; }"
        "QListWidget#superSearchResults::item { padding:8px 12px; border:none; border-radius:0; color:#1f2937; }"
        "QListWidget#superSearchResults::item:selected { background:#efefef; color:#151515; }"
        "QLabel#superSearchFooter { color:#646464; font-size:12px; padding:4px 10px; background:transparent; }"));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(9,8,9,11);
    layout->setSpacing(0);

    input_ = new QLineEdit;
    input_->setObjectName(QStringLiteral("superSearchInput"));
    refreshPlaceholder();
    auto* top = new QHBoxLayout;
    top->setContentsMargins(0,0,6,0);
    top->setSpacing(0);
    input_->setMinimumHeight(46);
    input_->setMinimumWidth(0);
    input_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    parameterTag_ = new QPushButton;
    parameterTag_->setObjectName("superSearchParameters");
    parameterTag_->setAutoDefault(false);
    parameterTag_->setFocusPolicy(Qt::NoFocus);
    parameterTag_->setToolTip(QStringLiteral("返回搜索结果 (Esc)"));
    parameterTag_->setStyleSheet("QPushButton {background:#e5f0ff; color:#1857ae; border:0; border-radius:5px; padding:6px 10px; margin-left:10px;}"
                                 "QPushButton:hover {background:#cfe4ff;}");
    parameterTag_->hide();
    connect(parameterTag_,&QPushButton::clicked,this,&SuperSearchWindow::leaveParameters);
    top->addWidget(parameterTag_);
    top->addWidget(input_,1);
    pin_ = new QPushButton;
    pin_->setObjectName("superSearchPin");
    pin_->setCheckable(true);
    pin_->setAutoDefault(false);
    pin_->setFixedSize(34,34);
    pin_->setIconSize(QSize(20,20));
    const auto updatePin = [this](bool pinned) {
        keepAfterMiddleClick_ = false;
        pin_->setIcon(searchPinIcon(pinned));
        pin_->setToolTip(pinned ? QStringLiteral("取消钉住搜索框") : QStringLiteral("钉住搜索框"));
        pin_->setAccessibleName(pin_->toolTip());
    };
    updatePin(false);
    connect(pin_,&QPushButton::toggled,this,updatePin);
    top->addWidget(pin_);
    groups_=new QTabBar;
    groups_->setObjectName("superSearchGroups");
    groups_->setAccessibleName(QStringLiteral("搜索结果分组"));
    groups_->setFocusPolicy(Qt::NoFocus);
    groups_->setDrawBase(false);
    groups_->setExpanding(false);
    groups_->setUsesScrollButtons(true);
    groups_->setElideMode(Qt::ElideNone);
    groups_->setStyleSheet(QStringLiteral(
        "QTabBar#superSearchGroups { background:transparent; }"
        "QTabBar#superSearchGroups::tab { background:white; color:#252525; font-size:12px; font-weight:normal;"
        " border:1px solid #d5d5d5; border-radius:4px; padding:4px 4px; margin-right:3px; }"
        "QTabBar#superSearchGroups::tab:hover { background:#f5f5f5; }"
        "QTabBar#superSearchGroups::tab:selected { background:white; border-color:#454545; }"));
    groups_->hide();
    auto* tabRow=new QHBoxLayout;
    tabRow->setContentsMargins(0,0,0,4);
    tabRow->addWidget(groups_);
    layout->addLayout(tabRow);
    connect(groups_,&QTabBar::tabBarClicked,this,[this](int index) {
        if (index>=0) selectGroup(index);
    });
    connect(groups_,&QTabBar::currentChanged,this,[this](int index) {
        if (index>=0 && index<groupKeys_.size() && activeGroup_!=groupKeys_.at(index))
            selectGroup(index);
    });
    layout->addLayout(top);

    dragPreview_ = new QLabel(this, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowTransparentForInput);
    dragPreview_->setObjectName("superSearchDragPreview");
    dragPreview_->setAttribute(Qt::WA_ShowWithoutActivating);
    dragPreview_->setTextFormat(Qt::PlainText);
    dragPreview_->setStyleSheet("background:#2b3240; color:white; border-radius:6px; padding:8px 12px;");
    auto* list = new SearchResultList(currentResults_);
    list->dragFinished=[this] {cancelResultPress();};
    results_ = list;
    results_->setObjectName(QStringLiteral("superSearchResults"));
    results_->setItemDelegate(new SearchFileDelegate(results_));
    connect(results_,&QListWidget::currentRowChanged,this,[this](int row) {
        if (!displayingGroup_ && row>=0) resultChosen_=true;
        if (row<0 || row>=currentResults_.size() || groupKeys_.isEmpty()) return;
        const QSignalBlocker block(groups_);
        const auto kind=currentResults_.at(row).kind;
        groups_->setCurrentIndex(groupKeys_.indexOf(groupOf(currentResults_.at(row))));
        if (rowStatus_.isEmpty() || realtime_ || !parameterAction_.isEmpty()) return;
        const auto hint=targetHint(kind);
        setSearchStatus(hint.isEmpty() ? rowStatus_ : hint);
    });
    results_->setVerticalScrollMode(QAbstractItemView::ScrollPerItem);
    results_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    input_->installEventFilter(this);
    results_->installEventFilter(this);
    results_->viewport()->installEventFilter(this);
    layout->addWidget(results_);
    hints_=new SearchHintOverlay(this);

    resultMenu_=new QMenu(this);
    resultMenu_->setObjectName("superSearchResultMenu");
    connect(resultMenu_,&QMenu::aboutToHide,this,&SuperSearchWindow::scheduleDeferredResults);
    resultMenu_->setStyleSheet(QStringLiteral(
        "QMenu { background:white; border:1px solid #ebebeb; padding:2px 7px; border-radius:4px; }"
        "QMenu::item { color:#222; padding:5px 26px 5px 11px; }"
        "QMenu::item:selected { background:#eee; color:#222; }"
        "QMenu::item:disabled { color:#999; }"
        "QMenu::separator { height:1px; background:#eee; margin:3px 0; }"));
    footer_ = new QLabel(QStringLiteral("↑↓ 选择 · Tab 传参 · Alt+序号 定位 · Ctrl+Tab 切组 · → 菜单 · 中键保留 · Esc 关闭"));
    footer_->setObjectName(QStringLiteral("superSearchFooter"));
    defaultFooter_ = footer_->text();
    const auto inputHelp=defaultFooter_+QStringLiteral("\nShift + 右键或 Ctrl + Shift + F10 限定搜索范围");
    input_->setAccessibleDescription(inputHelp);
    input_->setToolTip(inputHelp);
    footer_->setTextFormat(Qt::PlainText);
    footer_->setMinimumWidth(0);
    footer_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    connect(&browsers_,&BrowserSearch::changed,this,[this] {
        if (!isVisible() || !parameterAction_.isEmpty()) return;
        const auto query=parseScope(input_->text(),document_.panel.searchExtensions);
        for (const auto* key:{"browserTabs","browserHistory","bookmarks"}) {
            if (query.sources.contains(key) || (query.scope==SearchScope::Global &&
                document_.panel.searchExtensions.value(key).global)) {
                updateIndexedResults(key);
                break;
            }
        }
    });
    connect(&browsers_,&BrowserSearch::activationFinished,this,[this](bool success,const QString& message) {
        const auto activated=std::exchange(activationInput_,std::nullopt);
        if (!activated || *activated!=input_->text() || !parameterAction_.isEmpty()) return;
        if (!isVisible()) {
            if (!success) QToolTip::showText(QCursor::pos(),message);
            return;
        }
        if (!success) {cancelBrowserSearch();updateResults();}
        setSearchStatus(message);
    });
    suggestions_=new WebSuggestions(this);
    connect(suggestions_,&WebSuggestions::ready,this,&SuperSearchWindow::showReadySuggestions);
    debounce_.setSingleShot(true);
    debounce_.setInterval(150);
    deadline_.setSingleShot(true);
    deadline_.setInterval(5000);
    connect(&debounce_,&QTimer::timeout,this,[this] {
        if (!isVisible() || !realtime_) return;
        deadline_.start();
        emit realtimeSearchRequested(parameterAction_,input_->text(),generation_);
    });
    connect(&deadline_,&QTimer::timeout,this,[this] {
        invalidateRealtime();
        setSearchStatus(QStringLiteral("搜索超时，修改关键词重试  ·  Esc 返回"));
    });
    layout->addWidget(footer_);
    footer_->hide();
    windowMenu_ = new QMenu(this);
    windowMenu_->setObjectName("superSearchWindowMenu");
    auto menuFont=windowMenu_->font();
    menuFont.setFamilies({"Microsoft YaHei UI","Segoe UI"});
    menuFont.setPixelSize(12);
    windowMenu_->setFont(menuFont);
    windowMenu_->setStyleSheet(resultMenu_->styleSheet()+QStringLiteral(
        "QMenu#superSearchWindowMenu {padding:2px 8px;}"
        "QMenu#superSearchWindowMenu::item {min-height:17px; padding:4px 34px 4px 6px;}"
        "QMenu#superSearchWindowMenu::item:disabled {color:#a3a3a3;}"
        "QMenu#superSearchWindowMenu::separator {background:#f4f4f4; margin:4px 0;}"));
    windowMenu_->setMinimumWidth(251);
    auto* copy=windowMenu_->addAction(QStringLiteral("复制\tCtrl+C"),this,[this] {
        if (input_->hasSelectedText()) copySnippet(input_->selectedText());
    });
    copy->setObjectName("searchInputCopy");
    auto* cut=windowMenu_->addAction(QStringLiteral("剪切\tCtrl+X"),this,[this] {
        const auto text=input_->selectedText();
        if (!input_->isReadOnly() && !text.isEmpty() && copySnippet(text) && input_->selectedText()==text)
            input_->del();
    });
    cut->setObjectName("searchInputCut");
    auto* paste=windowMenu_->addAction(QStringLiteral("粘贴\tCtrl+V"),this,[this] { pasteSearchText(input_); });
    paste->setObjectName("searchInputPaste");
    connect(windowMenu_,&QMenu::aboutToShow,this,[this,copy,cut,paste] {
        const bool selected=input_->hasSelectedText();
        copy->setEnabled(selected);
        cut->setEnabled(selected && !input_->isReadOnly());
        const auto* data=QApplication::clipboard()->mimeData();
        paste->setEnabled(!input_->isReadOnly() && data && data->hasText() && !data->text().isEmpty());
    });
    // Switching scopes would discard the active action and its parameter.
    globalSearchEntries_=new QActionGroup(windowMenu_);
    globalSearchEntries_->setExclusive(false);
    globalSearchEntries_->addAction(windowMenu_->addSeparator());
    const auto recent = [this](const QString& prefix) {
        leaveParameters();
        input_->setText(prefix);
        input_->setFocus();
        input_->setCursorPosition(prefix.size());
    };
    auto* edited=windowMenu_->addAction(QStringLiteral("最后编辑的动作"),this,[recent] { recent("le:"); });
    edited->setObjectName("searchLastEdited");
    globalSearchEntries_->addAction(edited);
    auto* installed=windowMenu_->addAction(QStringLiteral("最后安装的动作"),this,[recent] { recent("li:"); });
    installed->setObjectName("searchLastInstalled");
    globalSearchEntries_->addAction(installed);
    const auto addShortcut=[this](const QString& key,const QString& label) {
        auto* entry=windowMenu_->addAction(label);
        entry->setObjectName("searchInput_"+key);
        globalSearchEntries_->addAction(entry);
        connect(entry,&QAction::triggered,this,[this,entry] {
            const auto prefix=entry->data().toString();
            if (prefix.isEmpty()) return;
            const auto term=parameterAction_.isEmpty()
                ? parseScope(input_->text(),document_.panel.searchExtensions).term : input_->text();
            if (!parameterAction_.isEmpty()) leaveParameters();
            input_->setText(prefix+term);
            input_->setCursorPosition(input_->text().size());
            input_->setFocus();
        });
    };
    addShortcut("documents",QStringLiteral("搜索Quicker文档"));
    addShortcut("textCommands",QStringLiteral("搜索文本指令"));
    addShortcut("calculator",QStringLiteral("计算公式并返回结果"));
    addShortcut("files",QStringLiteral("搜索文件或文件夹"));
    // Keep additional providers and index maintenance in their own popup.
    // The standard search menu stays at three groups even on small screens.
    scopeMenu_=new QMenu(QStringLiteral("限定搜索范围"),windowMenu_);
    scopeMenu_->setObjectName("searchWindowScopes");
    scopeMenu_->setStyleSheet(resultMenu_->styleSheet());
    globalSearchEntries_->addAction(scopeMenu_->menuAction());
    // Keep the commands alive when trigger edits rebuild the list of scopes.
    auto* refreshIndex=new QAction(QStringLiteral("刷新本地索引"),windowMenu_);
    refreshIndex->setObjectName("searchRefreshIndexes");
    connect(refreshIndex,&QAction::triggered,this,[this] {
        refreshIndexes();
        if (parameterAction_.isEmpty()) updateResults();
    });
    auto* clearRanking=new QAction(QStringLiteral("清除搜索排序记录"),windowMenu_);
    clearRanking->setObjectName("searchClearUsage");
    connect(clearRanking,&QAction::triggered,this,[this] {
        const bool saved=engine_.clearUsage();
        if (parameterAction_.isEmpty()) updateResults();
        if (!saved) setSearchStatus(QStringLiteral("已清除本次排序记录，未能写入本地文件"));
    });
    refreshSearchScopes();
    windowMenu_->addSeparator();
    windowMenu_->addAction(searchSettingsIcon(),QStringLiteral("设置"),this,[this] {
        if (!pin_->isChecked()) hide();
        emit searchSettingsRequested();
    })->setObjectName("searchWindowSettings");
    windowMenu_->addAction(searchMenuIcon("M3 4v6h6 M3 10a9 9 0 1 1 2 8"),
                           QStringLiteral("恢复默认位置和宽度"),this,&SuperSearchWindow::resetPlacement)
        ->setObjectName("searchWindowReset");
    windowMenu_->addAction(searchMenuIcon("M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0 M9 9a3 3 0 1 1 5 2l-2 2v1 M12 17v.5"),
                           QStringLiteral("帮助"),this,[this] {
        emit openTargetRequested(QStringLiteral("https://getquicker.net/KC/Manual/Doc/searching"));
    })->setObjectName("searchWindowHelp");
    installEventFilter(this);
    setMouseTracking(true);
    footer_->installEventFilter(this);
    pin_->installEventFilter(this);
    parameterTag_->installEventFilter(this);


    connect(input_, &QLineEdit::textChanged, this, [this](const QString& query) {
        resultChosen_=false;
        activationInput_.reset();
        activeGroup_.reset();
        if (!selectActionWord(query)) updateResults();
    });
    connect(input_, &QLineEdit::textEdited, this, [this] { historyIndex_ = -1; });
    connect(results_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        results_->setCurrentItem(item);
        activateCurrent();
    });
}

void SuperSearchWindow::refreshPlaceholder()
{
    defaultPlaceholder_=hintKey()>0 ? QStringLiteral("开始搜索(F%1查看提示)...").arg(document_.panel.searchHintKey)
                                     : QStringLiteral("开始搜索...");
    if (parameterAction_.isEmpty()) input_->setPlaceholderText(defaultPlaceholder_);
}

void SuperSearchWindow::refreshSearchScopes()
{
    auto* menu=scopeMenu_;
    menu->hide();
    menu->clear();
    QMap<QString,QStringList> names;
    QMap<QString,QStringList> conditions;
    QStringList global{QStringLiteral("全局搜索"),{}};
    QStringList features{QStringLiteral("功能"),{}};
    QStringList triggers{QStringLiteral("触发词"),{}};
    const auto& settings=document_.panel.searchExtensions;
    const bool actions=settings.value("actions").enabled;
    windowMenu_->findChild<QAction*>("searchLastEdited")->setEnabled(actions);
    windowMenu_->findChild<QAction*>("searchLastInstalled")->setEnabled(actions);
    const auto firstPrefix=[&settings](const QString& key) {
        const auto config=settings.value(key);
        if (config.enabled) {
            for (const auto& rule:config.triggers)
                if (!rule.prefix.isEmpty()) return rule.prefix;
        }
        return QString();
    };
    for (const auto& key:QStringList{"documents","textCommands","calculator","files"}) {
        auto* entry=windowMenu_->findChild<QAction*>("searchInput_"+key);
        auto prefix=firstPrefix(key);
        if (key=="files" && prefix.isEmpty()) prefix=firstPrefix("everything");
        entry->setData(prefix);
        entry->setEnabled(!prefix.isEmpty());
    }
    const auto withCondition=[](QString title,const QString& value) {
        if (!value.isEmpty()) title+="["+value+"]";
        return title;
    };
    for (const auto& source:searchSources()) {
        const auto config=settings.value(source.key);
        if (!config.enabled) continue;
        if (config.global) {
            auto label=withCondition(source.title,config.condition);
            if (config.priority!=100) label+="("+QString::number(config.priority/100.0)+")";
            global.append(label);
        }
        QStringList keys;
        for (const auto& rule:config.triggers) {
            const auto key=rule.prefix.toCaseFolded();
            names[key].append(source.title);
            conditions[key].append(withCondition(source.title,rule.condition));
            keys.append(visibleTrigger(rule.prefix));
        }
        if (!keys.isEmpty()) features.append(source.title+QStringLiteral("：")+keys.join("  "));
    }
    if (actions) global<<QString()<<QStringLiteral("搜索动作")<<QString()
                       <<QStringLiteral("“le:” 最后编辑的动作")<<QStringLiteral("“li:” 最后安装的动作");
    global<<QString()<<QStringLiteral("快捷键")<<QString()
          <<QStringLiteral("Alt + ← 向前一条搜索历史")<<QStringLiteral("Alt + → 向后一条搜索历史")
          <<QStringLiteral("Ctrl + Tab 切换显示的结果组")<<QStringLiteral("Ctrl + C 复制")
          <<QStringLiteral("Ctrl + Shift + C 复制文件")<<QStringLiteral("Ctrl + G 填写路径");
    features<<QString()<<QStringLiteral("⎵ 表示空格")<<QStringLiteral("首空格执行默认处理");
    for (auto it=names.cbegin();it!=names.cend();++it) {
        triggers.append(visibleTrigger(it.key())+QStringLiteral("：")+conditions.value(it.key()).join("、"));
        auto* entry=menu->addAction(it->join(" / ")+"\t"+visibleTrigger(it.key()).replace("&","&&"));
        entry->setData(it.key());
        connect(entry,&QAction::triggered,this,[this,key=it.key()] {
            if (!parameterAction_.isEmpty()) leaveParameters();
            input_->setText(key+parseScope(input_->text(),document_.panel.searchExtensions).term);
            input_->setFocus();
        });
    }
    hints_->setSections(global,features,triggers);
    if (!names.isEmpty()) menu->addSeparator();
    menu->addAction(windowMenu_->findChild<QAction*>("searchRefreshIndexes"));
    menu->addAction(windowMenu_->findChild<QAction*>("searchClearUsage"));
}

void SuperSearchWindow::setDocument(const Document& doc)
{
    const auto* before = findAction(document_,parameterAction_);
    const auto* after = findAction(doc,parameterAction_);
    // Pinned requests and callbacks still refer to the same action ID after a
    // rename. Invalidate them only if the executable definition has changed.
    const bool changed = realtime_ && (!before || !after ||
        (doc.publicSubprograms!=document_.publicSubprograms &&
         referencedPublicSubprograms(document_,*before)!=referencedPublicSubprograms(doc,*after)) || (pin_->isChecked()
        ? before->steps!=after->steps || before->variables!=after->variables ||
          before->subprograms!=after->subprograms
        : *before!=*after));
    const bool hintChanged=doc.panel.searchHintKey!=document_.panel.searchHintKey;
    if (hintChanged) showHints(false);
    const bool updated=doc.panel.searchExtensions!=document_.panel.searchExtensions;
    const bool bookmarksChanged=updated && doc.panel.searchExtensions.value("bookmarks")!=
                                           document_.panel.searchExtensions.value("bookmarks");
    const bool programsChanged=updated && doc.panel.searchExtensions.value("programs")!=
                                          document_.panel.searchExtensions.value("programs");
    const bool snippetsChanged=updated && doc.panel.searchExtensions.value("snippets")!=
                                          document_.panel.searchExtensions.value("snippets");
    const bool filesChanged=updated && doc.panel.searchExtensions.value("files")!=
                                       document_.panel.searchExtensions.value("files");
    document_ = doc;
    if (hintChanged) refreshPlaceholder();
    if (updated) { cancelBrowserSearch(); cancelEverything(); refreshSearchScopes(); }
    if (indexed_ && snippetsChanged) refreshSnippets();
    if (indexed_ && filesChanged) refreshFileIndex();
    if (indexed_ && programsChanged) refreshPrograms();
    if (indexed_ && bookmarksChanged) refreshBookmarks();
    fitResultRows();
    if (!parameterAction_.isEmpty()) {
        const auto* selected = findAction(document_,parameterAction_);
        if (!selected || changed || selected->supportsRealtimeSearch!=realtime_) leaveParameters();
        else parameterTag_->setText(parameterTag_->fontMetrics().elidedText(selected->title,Qt::ElideRight,155)
                                    .replace("&","&&") + QStringLiteral("   ×"));
        return;
    }
    if (isVisible()) updateResults();
}

void SuperSearchWindow::refreshBookmarks()
{
    const auto generation=++bookmarkGeneration_;
    loadingBookmarks_=false;
    engine_.setBookmarks({});
    const auto config=document_.panel.searchExtensions.value("bookmarks");
    QVector<BookmarkFile> files;
    QString error;
    if (!config.enabled || !config.readBookmarkFiles ||
        !parseBookmarkFiles(config.bookmarkBrowsers,qEnvironmentVariable("LOCALAPPDATA"),files,error) ||
        files.isEmpty()) return;
    loadingBookmarks_=true;
    auto* watcher=new QFutureWatcher<QVector<BookmarkEntry>>(this);
    connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher,generation] {
        watcher->deleteLater();
        if (generation!=bookmarkGeneration_) return;
        loadingBookmarks_=false;
        engine_.setBookmarks(watcher->result());
        updateIndexedResults("bookmarks");
    });
    watcher->setFuture(QtConcurrent::run(&SuperSearchEngine::scanBookmarks,files));
}

void SuperSearchWindow::refreshPrograms()
{
    const auto generation=++programGeneration_;
    engine_.setPrograms({});
    const auto config=document_.panel.searchExtensions.value("programs");
    if (!config.enabled) return;
    QStringList menus;
    for (const auto* variable:{"APPDATA","ProgramData"}) {
        const auto base=qEnvironmentVariable(variable);
        if (!base.isEmpty()) menus.append(QDir::fromNativeSeparators(base)+"/Microsoft/Windows/Start Menu/Programs");
    }
    auto* watcher=new QFutureWatcher<QVector<LocalFileEntry>>(this);
    connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher,generation] {
        watcher->deleteLater();
        if (generation!=programGeneration_) return;
        engine_.setPrograms(watcher->result());
        updateIndexedResults("programs");
    });
    watcher->setFuture(QtConcurrent::run(&SuperSearchEngine::scanPrograms,config,menus,qEnvironmentVariable("PATH")));
}

void SuperSearchWindow::updateIndexedResults(const QString& source)
{
    if (!isVisible() || !parameterAction_.isEmpty() || input_->text().startsWith(' ')) return;
    const auto query=parseScope(input_->text(),document_.panel.searchExtensions);
    if (!query.sources.contains(source) &&
        !(query.scope==SearchScope::Global && document_.panel.searchExtensions.value(source).global)) return;
    const int row=results_->currentRow();
    const auto selected=currentResults_.value(row);
    if ((resultMenu_->isVisible() || resultPressRow_>=0) &&
        (source=="browserTabs" || source=="browserHistory" || source=="bookmarks")) {
        // Defer additions only. If any listed tab has been withdrawn, remove
        // it immediately, even if a different browser is being selected.
        const auto& hits=browsers_.hits();
        const auto stillListed=[&hits](const SearchResultItem& item) {
            const auto& target=item.browserHit;
            return target.peer<=0 || std::any_of(hits.cbegin(),hits.cend(),[&](const BrowserHit& hit) {
                return hit.peer==target.peer && hit.source==target.source && hit.tab==target.tab &&
                       hit.url==target.url && hit.folder==target.folder;
            });
        };
        if (std::all_of(allResults_.cbegin(),allResults_.cend(),stillListed)) {
            deferredBrowserSource_=source;
            return;
        }
    }
    const bool followFirst=!resultChosen_ && browserLink(selected.kind);
    updateResults();
    // A slow browser can provide a better match. Keep following the top
    // result only while the user hasn't chosen a target.
    if (followFirst) return;
    // Preserve a deliberate selection. A default command is only a placeholder
    // while the index is loading and must yield to an actual match.
    if (row<0 || selected.kind==SearchResultKind::DefaultCommand ||
        selected.kind==SearchResultKind::DefaultAction) return;
    for (int i=0;i<currentResults_.size();++i) {
        const auto& candidate=currentResults_.at(i);
        if (sameSearchTarget(candidate,selected)) {
            results_->setCurrentRow(i);
            return;
        }
    }
    if (selected.kind==SearchResultKind::BrowserTab && !currentResults_.isEmpty()) {
        results_->setCurrentRow(qMin(row,results_->count()-1));
        activationInput_.reset();
    }
}

void SuperSearchWindow::refreshFileIndex()
{
    if (fileScan_) fileScan_->store(true);
    fileScan_.reset();
    engine_.setIndexedFiles({});
    const auto config=document_.panel.searchExtensions.value("files");
    FileIndexFilter filter;
    QString error;
    if (!config.enabled || !parseFileIndex(config,filter,error)) return;
    if (filter.roots.isEmpty()) {
        QVector<LocalFileEntry> filtered;
        for (const auto& file:engine_.localFiles()) {
            const auto path=QDir::fromNativeSeparators(file.path);
            bool excluded=false;
            const auto relative=path.section('/',0,file.isDir ? -1 : -2);
            const auto parts=relative.split('/',Qt::SkipEmptyParts);
            for (const auto& part:parts) if (filter.excluded.contains(part.toCaseFolded())) {
                excluded=true;
                break;
            }
            if (excluded) continue;
            if (file.isDir ? filter.folders : filter.allFiles || filter.suffixes.contains(QFileInfo(file.name).suffix().toCaseFolded()))
                filtered.append(file);
        }
        engine_.setIndexedFiles(std::move(filtered));
        return;
    }
    fileScan_=std::make_shared<std::atomic_bool>(false);
    const auto cancelled=fileScan_;
    auto* watcher=new QFutureWatcher<QVector<LocalFileEntry>>(this);
    connect(watcher,&QObject::destroyed,[cancelled]{cancelled->store(true);});
    connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher,cancelled] {
        watcher->deleteLater();
        if (cancelled!=fileScan_ || cancelled->load()) return;
        fileScan_.reset();
        engine_.setIndexedFiles(watcher->result());
        updateIndexedResults("files");
    });
    watcher->setFuture(QtConcurrent::run(&SuperSearchEngine::scanFileIndex,filter,cancelled));
}

namespace {
struct SnippetIndex {
    QVector<SearchSnippet> rows;
    QString error;
};

SnippetIndex loadSnippets(const QString& path)
{
    SnippetIndex result;
    SnippetFile file;
    if (!file.open(path,false,result.error)) return result;
    for (const auto& row:file.rows()) {
        const auto label=(row.title.isEmpty() ? row.body.trimmed() : row.title).left(256);
        result.rows.append({label,row.body,pinyinInitials(label),row.description});
    }
    return result;
}

SnippetIndex loadSnippetFiles(const QStringList& paths)
{
    SnippetIndex all;
    QStringList errors;
    for (const auto& path:paths) {
        const auto name=QFileInfo(path).fileName();
        auto index=loadSnippets(path);
        if (!index.error.isEmpty()) {
            errors.append(index.error+" · "+name);
            continue;
        }
        if (all.rows.size()+index.rows.size()>10000) {
            errors.append(QStringLiteral("文本片段合计超过 1 万条，已跳过 ")+name);
            continue;
        }
        for (auto& snippet:index.rows) snippet.sourceName=name;
        all.rows.append(std::move(index.rows));
    }
    all.error=errors.join(QStringLiteral("  ·  "));
    return all;
}
}

void SuperSearchWindow::refreshSnippets()
{
    const auto generation=++snippetGeneration_;
    loadingSnippets_=false;
    snippetError_.clear();
    engine_.setSnippets({});
    const auto config=document_.panel.searchExtensions.value("snippets");
    if (!config.enabled || config.snippetFile.isEmpty() ||
        !validSearchExtension("snippets",config,snippetError_)) return;
    loadingSnippets_=true;
    auto* watcher=new QFutureWatcher<SnippetIndex>(this);
    connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher,generation] {
        watcher->deleteLater();
        if (generation!=snippetGeneration_) return;
        loadingSnippets_=false;
        auto index=watcher->result();
        snippetError_=index.error;
        engine_.setSnippets(std::move(index.rows));
        updateIndexedResults("snippets");
    });
    watcher->setFuture(QtConcurrent::run(loadSnippetFiles,config.snippetPaths()));
}

void SuperSearchWindow::setExplorerTarget(platform::Window target)
{
    cancelEverything();
    explorerTarget_=target;
}

void SuperSearchWindow::setEverythingInstance(const QString& instance)
{
    cancelEverything();
    everythingInstance_=instance;
}

void SuperSearchWindow::cancelBrowserSearch()
{
    deferredBrowserSource_.clear();
    browsers_.cancel();
    engine_.setBrowserHits({},{});
}

void SuperSearchWindow::cancelEverything()
{
    if (everythingRequest_) everythingRequest_->store(true);
    everythingRequest_.reset();
    everythingInput_.clear();
    everythingError_.clear();
    everythingFiles_.clear();
}

void SuperSearchWindow::startEverything(const QString& term,const QString& condition,const SearchExtension& config)
{
    everythingInput_=input_->text();
    const auto request=everythingRequest_=std::make_shared<std::atomic_bool>(false);
    QTimer::singleShot(100,this,[this,request,term,condition,config] {
        if (request!=everythingRequest_) return;
        auto* watcher=new QFutureWatcher<EverythingReply>(this);
        connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher,request] {
            watcher->deleteLater();
            if (request!=everythingRequest_) return;
            everythingRequest_.reset();
            auto result=watcher->result();
            everythingFiles_=std::move(result.files);
            everythingError_=std::move(result.error);
            updateIndexedResults("everything");
        });
        watcher->setFuture(QtConcurrent::run(queryEverything,term,condition,config,explorerTarget_,request,everythingInstance_));
    });
}

void SuperSearchWindow::refreshIndexes()
{
    cancelBrowserSearch();
    cancelEverything();
    refreshSnippets();
    refreshPrograms();
    refreshBookmarks();
    engine_.reloadLocalFiles();
    refreshFileIndex();
    indexed_ = true;
}

void SuperSearchWindow::applyOpeningIme()
{
    if (!pendingIme_ || !isVisible() || !input_->hasFocus()) return;
    if (QGuiApplication::platformName()!="windows") {pendingIme_.reset();return;}
    // The Qt line edit normally shares the dialog's native window. Never
    // change the context of another window when activation is delayed.
    const auto window=reinterpret_cast<HWND>(input_->effectiveWinId());
    if (!window || window!=GetFocus()) return;
    const bool requested=*pendingIme_;
    pendingIme_.reset();
    const auto context=ImmGetContext(window);
    if (!context) return;
    const bool previous=ImmGetOpenStatus(context)!=FALSE;
    if (previous!=requested && ImmSetOpenStatus(context,requested) &&
        (ImmGetOpenStatus(context)!=FALSE)==requested) {
        previousIme_=previous;
        imeContext_=reinterpret_cast<quintptr>(context);
        imeLayout_=reinterpret_cast<quintptr>(GetKeyboardLayout(0));
    }
    ImmReleaseContext(window,context);
}

void SuperSearchWindow::restoreOpeningIme()
{
    pendingIme_.reset();
    if (addedLatinHint_) {
        input_->setInputMethodHints(input_->inputMethodHints().setFlag(Qt::ImhPreferLatin,false));
        addedLatinHint_=false;
    }
    if (!previousIme_) return;
    const bool original=*previousIme_;
    previousIme_.reset();
    const auto window=reinterpret_cast<HWND>(input_->effectiveWinId());
    if (!window || imeLayout_!=reinterpret_cast<quintptr>(GetKeyboardLayout(0))) return;
    const auto context=ImmGetContext(window);
    if (!context) return;
    if (imeContext_==reinterpret_cast<quintptr>(context) && (ImmGetOpenStatus(context)!=FALSE)!=original)
        ImmSetOpenStatus(context,original);
    ImmReleaseContext(window,context);
}

void SuperSearchWindow::presentCentered(const QString& preset)
{
    presentSearch(preset,nullptr,true);
}

bool SuperSearchWindow::presentFromWorkflow(const QString& providerId,const QString& query,QString& error)
{
    error.clear();
    const auto* provider=providerId.isEmpty() ? nullptr : findAction(document_,providerId);
    if (!providerId.isEmpty() && (!provider || !provider->supportsRealtimeSearch)) {
        error=QStringLiteral("指定的动作不可用于实时搜索。");
        return false;
    }
    presentSearch(query,provider,false);
    return true;
}

void SuperSearchWindow::presentSearch(const QString& preset,const Action* provider,bool preservePinned)
{
    if (!isVisible()) {
        const auto& mode=document_.panel.searchImeMode;
        if (mode=="on" || mode=="off") pendingIme_=mode=="on";
        addedLatinHint_=mode=="off" && !input_->inputMethodHints().testFlag(Qt::ImhPreferLatin);
        if (addedLatinHint_) input_->setInputMethodHints(input_->inputMethodHints() | Qt::ImhPreferLatin);
    }
    if (!indexed_) refreshIndexes();
    if (isVisible() && pin_->isChecked()) {
        if (!isActiveWindow()) {
            raise();
            activateWindow();
        }
        input_->setFocus();
        if (preservePinned && preset.isEmpty()) {
            input_->selectAll();
            return;
        }
    }
    activeGroup_.reset();
    historyIndex_ = -1;
    keepAfterMiddleClick_ = false;
    if (provider) {
        // A provider query is literal input, even when it starts with a plugin trigger.
        selectParameterAction(*provider,{},preset);
    } else {
        leaveParameters();
        {
            const QSignalBlocker block(input_);
            input_->setText(preset);
            input_->setCursorPosition(input_->text().size());
        }
        updateResults();
    }
    adjustSize();
    applyPlacement();
    show();
    raise();
    activateWindow();
    input_->setFocus(Qt::OtherFocusReason);
    if (pendingIme_) {
        applyOpeningIme();
        if (pendingIme_) QTimer::singleShot(0,this,&SuperSearchWindow::applyOpeningIme);
    }
    if (!preset.isEmpty()) {
        if (!provider) selectActionWord(preset);
        input_->deselect();
        input_->setCursorPosition(input_->text().size());
    }
}

void SuperSearchWindow::setPlacementFile(const QString& fileName)
{
    placementFile_ = fileName;
    savedWidth_ = 640;
    savedPosition_.reset();
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly) || file.size()>4096) return;
    const auto obj = QJsonDocument::fromJson(file.readAll()).object();
    const int width = obj.value("width").toInt();
    if (width<360 || width>32768) return;
    savedWidth_ = width;
    const auto x = obj.value("x").toInt(1000000);
    const auto y = obj.value("y").toInt(1000000);
    if (x>=-100000 && x<=100000 && y>=-100000 && y<=100000) savedPosition_ = QPoint(x,y);
}

bool SuperSearchWindow::storePlacement(int width, std::optional<QPoint> position)
{
    if (!placementFile_.isEmpty()) {
        QJsonObject obj{{"width",width}};
        if (position) {
            obj.insert("x",position->x());
            obj.insert("y",position->y());
        }
        const auto bytes = QJsonDocument(obj).toJson(QJsonDocument::Compact);
        QSaveFile file(placementFile_);
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit()) {
            emit placementSaveFailed(file.errorString());
            return false;
        }
    }
    savedWidth_ = width;
    savedPosition_ = position;
    return true;
}

void SuperSearchWindow::applyPlacement()
{
    QScreen* screen = savedPosition_ ? QGuiApplication::screenAt(*savedPosition_) : nullptr;
    const bool fixed = screen!=nullptr;
    if (!screen) screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen) screen = QGuiApplication::primaryScreen();
    if (!screen) return;
    const auto area = screen->availableGeometry();
    setFixedWidth(std::min(savedWidth_,area.width()));
    const auto desired = fixed ? *savedPosition_ : area.center()-QPoint(width()/2,height()/2);
    move(platform::clampWindowToScreen(desired,size(),area));
}

void SuperSearchWindow::resetPlacement()
{
    cancelWindowDrag();
    if (storePlacement(640,std::nullopt)) applyPlacement();
}

void SuperSearchWindow::cancelWindowDrag()
{
    if (windowDrag_==DragMode::None) return;
    windowDrag_ = DragMode::None;
    setFixedWidth(startRect_.width());
    move(startRect_.topLeft());
    unsetCursor();
}

bool SuperSearchWindow::handleWindowDrag(QObject* watched, QEvent* event)
{
    if (event->type()==QEvent::KeyPress && windowDrag_!=DragMode::None &&
        static_cast<QKeyEvent*>(event)->key()==Qt::Key_Escape) {
        cancelWindowDrag();
        return true;
    }
    if (event->type()==QEvent::ContextMenu && (watched==this || watched==footer_ || watched==input_)) {
        const auto* context=static_cast<QContextMenuEvent*>(event);
        const bool keyboard=context->reason()==QContextMenuEvent::Keyboard;
        const auto where=keyboard ? input_->mapToGlobal(input_->rect().bottomLeft()) : context->globalPos();
        const bool extended=!keyboard && context->modifiers().testFlag(Qt::ShiftModifier);
        auto* menu=extended && parameterAction_.isEmpty() ? scopeMenu_ : windowMenu_;
        menu->popup(where);
        return true;
    }
    if (event->type()!=QEvent::MouseButtonPress && event->type()!=QEvent::MouseButtonRelease &&
        event->type()!=QEvent::MouseMove) return false;
    auto* mouse = static_cast<QMouseEvent*>(event);
    const auto point = mouse->globalPosition().toPoint();
    const auto x = mapFromGlobal(point).x();
    const bool left = x>=0 && x<6;
    const bool right = x>=width()-6 && x<width();
    if (windowDrag_==DragMode::None) {
        if (event->type()==QEvent::MouseMove && watched==this) {
            if (right) setCursor(Qt::SizeHorCursor);
            else if (left) setCursor(Qt::SizeAllCursor);
            else unsetCursor();
        }
        if (event->type()!=QEvent::MouseButtonPress || mouse->button()!=Qt::LeftButton ||
            (!left && !right && !mouse->modifiers().testFlag(Qt::ControlModifier))) return false;
        windowDrag_ = right ? DragMode::Resize : DragMode::Move;
        startRect_ = geometry();
        startPointer_ = point;
        cancelResultPress();
        setCursor(right ? Qt::SizeHorCursor : Qt::SizeAllCursor);
        return true;
    }
    const bool released = event->type()==QEvent::MouseButtonRelease && mouse->button()==Qt::LeftButton;
    if (!released && !(mouse->buttons() & Qt::LeftButton)) { cancelWindowDrag(); return true; }
    const auto delta = point-startPointer_;
    auto* screen = QGuiApplication::screenAt(windowDrag_==DragMode::Resize ? startRect_.topLeft() : point);
    if (!screen) screen = this->screen();
    if (screen) {
        const auto area = screen->availableGeometry();
        if (windowDrag_==DragMode::Resize) {
            const auto maximum = std::min(32768,std::max(360,area.right()-startRect_.x()+1));
            setFixedWidth(std::clamp(startRect_.width()+delta.x(),360,maximum));
        } else {
            setFixedWidth(std::min(savedWidth_,area.width()));
            move(platform::clampWindowToScreen(startRect_.topLeft()+delta,size(),area));
        }
    }
    if (released) {
        const bool moved = windowDrag_==DragMode::Move;
        windowDrag_ = DragMode::None;
        unsetCursor();
        if (geometry()!=startRect_) {
            const bool saved = storePlacement(moved ? savedWidth_ : width(),
                                              moved ? std::optional<QPoint>(pos()) : savedPosition_);
            if (!saved) {
                setFixedWidth(startRect_.width());
                move(startRect_.topLeft());
            }
        }
    }
    return true;
}

void SuperSearchWindow::beginParameters(int row)
{
    if (row<0 || row>=currentResults_.size() || currentResults_[row].kind!=SearchResultKind::Action) return;
    if (const auto* action = findAction(document_,currentResults_.at(row).payload))
        selectParameterAction(*action,input_->text(),{});
}

bool SuperSearchWindow::selectActionWord(const QString& query)
{
    if (!parameterAction_.isEmpty() || document_.panel.searchActionWords.isEmpty()) return false;
    const auto space=query.indexOf(' ');
    if (space<=0) return false;
    const auto word=query.left(space);
    const auto id=document_.panel.searchActionWords.value(word.toCaseFolded());
    if (id.isEmpty()) return false;
    const auto* action=findAction(document_,id);
    if (!action) return false;
    selectParameterAction(*action,word,query.mid(space+1));
    return true;
}

void SuperSearchWindow::selectParameterAction(const Action& action,const QString& previous,const QString& initial)
{
    cancelResultPress();
    if (resultMenu_->isVisible()) resultMenu_->hide();
    showHints(false);
    suggestionsReady_=false;
    suggestions_->cancel();
    cancelBrowserSearch();
    cancelEverything();
    previousQuery_ = previous;
    realtime_ = action.supportsRealtimeSearch;
    parameterAction_ = action.id;
    scopeMenu_->hide();
    globalSearchEntries_->setVisible(false);
    parameterTag_->setText(parameterTag_->fontMetrics().elidedText(action.title,Qt::ElideRight,155)
                           .replace("&","&&") + QStringLiteral("   ×"));
    parameterTag_->show();
    groups_->hide();
    groupKeys_.clear();
    activeGroup_.reset();
    allResults_.clear();
    results_->setVisible(realtime_);
    results_->clear();
    currentResults_.clear();
    {
        QSignalBlocker block(input_);
        input_->setText(initial);
    }
    if (realtime_) {
        input_->setPlaceholderText(QStringLiteral("输入关键词实时搜索"));
        updateResults();
    } else {
        input_->setPlaceholderText(QStringLiteral("输入动作参数，按回车运行"));
        footer_->setText(QStringLiteral("Enter 运行动作  ·  Esc 返回搜索结果"));
        footer_->show();
    }
    input_->setFocus();
    adjustSize();
}

void SuperSearchWindow::leaveParameters()
{
    if (parameterAction_.isEmpty()) return;
    const auto id = parameterAction_;
    if (realtime_) invalidateRealtime();
    realtime_ = false;
    showHints(false);
    parameterAction_.clear();
    globalSearchEntries_->setVisible(true);
    parameterTag_->hide();
    input_->setPlaceholderText(defaultPlaceholder_);
    footer_->setText(defaultFooter_);
    results_->show();
    if (input_->text()==previousQuery_) updateResults();
    else input_->setText(previousQuery_);
    previousQuery_.clear();
    for (int i=0;i<currentResults_.size();++i) {
        if (currentResults_[i].kind==SearchResultKind::Action && currentResults_[i].payload==id) {
            results_->setCurrentRow(i);
            break;
        }
    }
    input_->setFocus();
    adjustSize();
}

void SuperSearchWindow::updateResults()
{
    deferredBrowserSource_.clear();
    if (realtime_) {
        invalidateRealtime();
        setSearchStatus(QStringLiteral("正在搜索…  ·  Esc 返回"));
        if (isVisible()) debounce_.start();
        return;
    }
    if (!parameterAction_.isEmpty()) return;
    cancelResultPress();
    if (resultMenu_->isVisible()) resultMenu_->hide();
    const auto query=parseScope(input_->text(),document_.panel.searchExtensions);
    const auto scope=query.scope;
    const bool forced=input_->text().startsWith(' ');
    const auto everything=document_.panel.searchExtensions.value("everything");
    const bool scopedEverything=query.sources.contains("everything");
    const bool wantsEverything=everything.enabled && !forced && (scopedEverything ||
        (scope==SearchScope::Global && everything.global && !query.term.startsWith('>') &&
         !query.term.isEmpty() && query.term.size()>=everything.minimum));
    if (!wantsEverything || everythingInput_!=input_->text()) cancelEverything();
    if (wantsEverything && everythingInput_.isEmpty() && isVisible())
        startEverything(query.term,scopedEverything ? query.sources.value("everything").condition :
                                                     everything.condition,everything);
    QStringList browserSources,allowedBookmarks;
    if (isVisible() && !forced) {
        for (const auto* key:{"browserTabs","browserHistory","bookmarks"}) {
            const auto config=document_.panel.searchExtensions.value(key);
            if (config.enabled && (query.sources.contains(key) ||
                (scope==SearchScope::Global && config.global && !query.term.startsWith('>') &&
                 !query.term.isEmpty() && query.term.size()>=config.minimum))) browserSources.append(key);
        }
        if (browserSources.contains("bookmarks")) {
            for (const auto& line:document_.panel.searchExtensions.value("bookmarks").bookmarkBrowsers.split('\n')) {
                const auto name=line.section(':',0,0).trimmed().toLower();
                if (name=="chrome" || name=="msedge") allowedBookmarks.append(name);
            }
        }
    }
    int historyDays=0;
    QStringList excludedDomains;
    if (browserSources.contains("browserHistory")) {
        const auto config=document_.panel.searchExtensions.value("browserHistory");
        historyDays=historySearchDays(query.sources.contains("browserHistory")
            ? query.sources.value("browserHistory").condition : config.condition);
        excludedDomains=historyDomainFilters(config.historyExclusions);
    }
    browsers_.search(query.term,browserSources,allowedBookmarks,historyDays,excludedDomains);
    engine_.setBrowserHits(browsers_.hits(),browsers_.bookmarksWithLiveQuery());
    QString lookupError;
    currentResults_ = engine_.search(document_,input_->text(),SuperSearchEngine::DefaultLimit,everythingFiles_,&lookupError);
    if (isVisible()) updateSuggestions();
    const auto files=document_.panel.searchExtensions.value("files");
    const bool waiting=fileScan_ && !forced && (query.sources.contains("files") ||
        (scope==SearchScope::Global && files.global && !query.term.startsWith('>') &&
         !query.term.isEmpty() && query.term.size()>=files.minimum));
    const auto snippets=document_.panel.searchExtensions.value("snippets");
    const bool wantsSnippets=snippets.enabled && !forced && (query.sources.contains("snippets") ||
        (scope==SearchScope::Global && snippets.global && !query.term.startsWith('>') &&
         !query.term.isEmpty() && query.term.size()>=snippets.minimum));
    const bool pending=wantsSnippets && loadingSnippets_;
    const bool missing=wantsSnippets && !snippetError_.isEmpty();
    const auto bookmarks=document_.panel.searchExtensions.value("bookmarks");
    const bool scopedBookmarks=query.sources.contains("bookmarks");
    const bool reading=loadingBookmarks_ && !forced && (scopedBookmarks ||
        (scope==SearchScope::Global && bookmarks.global && !query.term.startsWith('>') &&
         !query.term.isEmpty() && query.term.size()>=bookmarks.minimum));
    if (everythingRequest_ || browsers_.pending()) {
        currentResults_.removeIf([](const auto& row) {
            return row.kind==SearchResultKind::DefaultAction || row.kind==SearchResultKind::DefaultCommand ||
                   row.kind==SearchResultKind::DefaultOperation || (row.kind==SearchResultKind::WebSearch && !row.score);
        });
    }
    if ((waiting || pending || reading) && !currentResults_.isEmpty() && (currentResults_.first().kind==SearchResultKind::DefaultAction ||
                                                currentResults_.first().kind==SearchResultKind::DefaultCommand))
        currentResults_.clear();
    if (waiting) setSearchStatus(QStringLiteral("正在索引文件，完成后自动刷新搜索结果"));
    else if (everythingRequest_) setSearchStatus(QStringLiteral("正在使用 Everything 搜索文件…"));
    else if (scopedEverything && currentResults_.isEmpty() && !everythingError_.isEmpty()) setSearchStatus(everythingError_);
    else if (currentResults_.isEmpty() && !lookupError.isEmpty()) setSearchStatus(lookupError);
    else if (currentResults_.isEmpty() && query.sources.contains("dictionary"))
        setSearchStatus(query.term.isEmpty() ? QStringLiteral("输入英文单词或短语，例如 computer 或 look up") :
                        QStringLiteral("离线词典没有匹配项，请检查英文拼写"));
    else if (currentResults_.isEmpty() && query.sources.contains("documents"))
        setSearchStatus(QStringLiteral("未找到相关文档，可输入标题、拼音首字母或页面标识"));
    else if (!currentResults_.isEmpty() && currentResults_.first().kind==SearchResultKind::ManualTopic)
        setSearchStatus(QStringLiteral("Enter 打开在线文档  ·  Ctrl+C 复制网址  ·  → 更多操作"));
    else if (!currentResults_.isEmpty() && currentResults_.first().kind==SearchResultKind::DictionaryEntry)
        setSearchStatus(QStringLiteral("Enter 或 Ctrl+C 复制释义  ·  → 复制单词"));
    else if (browsers_.pending()) setSearchStatus(QStringLiteral("正在搜索浏览器…"));
    else if (pending) setSearchStatus(QStringLiteral("正在加载文本片段…"));
    else if (reading) setSearchStatus(QStringLiteral("正在加载浏览器书签…"));
    else if (browsers_.timedOut() && (query.sources.contains("browserTabs") ||
             query.sources.contains("browserHistory") || scopedBookmarks))
        setSearchStatus(QStringLiteral("浏览器搜索超时，部分结果可能缺失，请检查扩展连接"));
    else if (currentResults_.isEmpty() && query.sources.contains("browserHistory") &&
             !browsers_.available("browserHistory") && !query.sources.contains("browserTabs"))
        setSearchStatus(browsers_.available("browserTabs") ?
            QStringLiteral("已连接浏览器，请在扩展中开启历史记录权限") :
            QStringLiteral("请连接 ActionPanel 浏览器扩展并开启历史记录权限"));
    else if (currentResults_.isEmpty() && query.sources.contains("browserTabs") && !browsers_.available("browserTabs"))
        setSearchStatus(QStringLiteral("请连接 ActionPanel 浏览器扩展以搜索标签页"));
    else if (!currentResults_.isEmpty() && !targetHint(currentResults_.first().kind).isEmpty())
        setSearchStatus(targetHint(currentResults_.first().kind));
    else if (scopedBookmarks && currentResults_.isEmpty() && !bookmarks.readBookmarkFiles && browsers_.liveBookmarks().isEmpty())
        setSearchStatus(QStringLiteral("本地书签读取已关闭，可在浏览器书签设置中开启"));
    else if (missing && (query.sources.contains("snippets") || currentResults_.isEmpty())) setSearchStatus(snippetError_);
    else if (query.sources.contains("snippets") && snippets.snippetFile.isEmpty() && currentResults_.isEmpty())
        setSearchStatus(QStringLiteral("请在搜索设置中选择文本片段数据文件"));
    else if (!currentResults_.isEmpty() && currentResults_.first().kind==SearchResultKind::WebSearch)
        setSearchStatus(QStringLiteral("Enter 打开网址  ·  Ctrl+C 复制网址  ·  → 更多操作"));
    else if (!currentResults_.isEmpty() && currentResults_.first().kind==SearchResultKind::TextCommand)
        setSearchStatus(QStringLiteral("Enter 执行文本指令  ·  Ctrl+C 复制缩写  ·  → 更多操作"));
    else if (currentResults_.isEmpty() && query.sources.contains("textCommands"))
        setSearchStatus(QStringLiteral("没有可用的文本指令，请检查缩写、启用状态和进程限制"));
    else if (!currentResults_.isEmpty() && currentResults_.first().kind==SearchResultKind::Snippet)
        setSearchStatus(snippetTargetAvailable_ ?
            QStringLiteral("Enter 粘贴到原输入框  ·  Ctrl+C 复制  ·  拖动可传递文本") :
            QStringLiteral("Enter 复制片段正文  ·  Ctrl+C 复制  ·  拖动可传递文本"));
    else if (!currentResults_.isEmpty() && currentResults_.first().isDefaultOperation() && !forced)
        setSearchStatus(defaultFooter_);
    else if (!currentResults_.isEmpty() && (currentResults_.first().kind==SearchResultKind::DefaultAction ||
                                     currentResults_.first().kind==SearchResultKind::DefaultCommand))
        setSearchStatus(forced ? QStringLiteral("已跳过匹配  ·  Enter 执行默认处理") :
                                 QStringLiteral("没有匹配项  ·  Enter 执行默认处理  ·  ↓ 选择其他操作"));
    else if (forced && document_.panel.searchDefaultMode=="none")
        setSearchStatus(QStringLiteral("默认处理已停用  ·  可在搜索框设置中开启"));
    else if (forced && input_->text().trimmed().isEmpty())
        setSearchStatus(QStringLiteral("输入内容后按 Enter 执行默认处理"));
    else if (currentResults_.isEmpty() && scope==SearchScope::Global && document_.panel.searchDefaultMode=="none")
        setSearchStatus(QStringLiteral("没有匹配项  ·  默认处理已停用"));
    else if (currentResults_.isEmpty() && (forced || (scope==SearchScope::Global && !input_->text().startsWith('>'))))
        setSearchStatus(document_.panel.searchDefaultMode=="action" ? QStringLiteral("默认动作已失效，请重新选择") :
                                                                     QStringLiteral("命令过长或为空，请检查默认处理设置"));
    else if (currentResults_.isEmpty() && (scope==SearchScope::Edited || scope==SearchScope::Added))
        setSearchStatus(QStringLiteral("没有匹配的动作记录  ·  仅记录本机启用此功能后的变化"));
    else if (currentResults_.isEmpty() && scope!=SearchScope::Global)
        setSearchStatus(QStringLiteral("此范围内没有匹配项  ·  右键可切换范围或刷新本地索引"));
    else setSearchStatus(defaultFooter_);
    // Keep progress, timeouts and empty-state messages until the query settles.
    rowStatus_.clear();
    if (!waiting && !everythingRequest_ && !pending && !reading && !browsers_.pending() && !browsers_.timedOut() &&
        std::any_of(currentResults_.cbegin(),currentResults_.cend(),[](const auto& item) {
            return !targetHint(item.kind).isEmpty();
        })) {
        rowStatus_=targetHint(currentResults_.first().kind).isEmpty() ? searchStatus_ : defaultFooter_;
    }
    renderResults();
}

void SuperSearchWindow::showReadySuggestions()
{
    if (!isVisible() || !parameterAction_.isEmpty()) return;
    if (resultMenu_->isVisible() || resultPressRow_>=0) {
        suggestionsReady_=true;
        return;
    }
    const auto selected=currentResults_.value(results_->currentRow());
    currentResults_=allResults_;
    updateSuggestions();
    renderResults();
    for (int i=0;i<currentResults_.size();++i) {
        if (sameSearchTarget(currentResults_.at(i),selected)) {
            results_->setCurrentRow(i);
            break;
        }
    }
}

void SuperSearchWindow::updateSuggestions()
{
    // Full refreshes also use the cached reply, so only merge it once.
    suggestionsReady_=false;
    for (int i=0;i<currentResults_.size();++i) {
        if (currentResults_.at(i).webKeyword.isEmpty()) continue;
        const auto base=currentResults_.at(i);
        const auto web=document_.panel.searchExtensions.value("web");
        for (const auto& engine:web.engines) {
            if (base.webKeyword!=engine.keyword) continue;
            suggestions_->schedule(QUrl(webSearchTarget(engine.suggestUrl,base.title)),engine.suggestPath,base.title);
            for (const auto& term:suggestions_->values()) {
                const auto url=webSearchTarget(engine.pattern,term);
                if (url.isEmpty()) continue;
                SearchResultItem row{SearchResultKind::WebSearch,term,QStringLiteral("%1 搜索 “%2”").arg(engine.name,term),
                                     url,base.badge,base.score};
                row.icon=base.icon;
                currentResults_.insert(++i,row);
            }
            return;
        }
    }
    suggestions_->cancel();
}

void SuperSearchWindow::invalidateRealtime()
{
    ++generation_;
    debounce_.stop();
    deadline_.stop();
    cancelResultPress();
    resultMenu_->hide();
    results_->clear();
    currentResults_.clear();
    emit realtimeSearchCancelled();
}

void SuperSearchWindow::setSearchStatus(const QString& text)
{
    searchStatus_ = text;
    if (!showingHints_) {
        const auto message=activeGroup_ && text==defaultFooter_
            ? QStringLiteral("Ctrl+Tab 切组    Ctrl+0 显示全部    → 菜单")
            : activeGroup_ ? QStringLiteral("Ctrl+0 显示全部    ")+text.simplified() : text.simplified();
        const auto metrics=footer_->fontMetrics();
        auto visible=metrics.elidedText(message,Qt::ElideRight,width()-46);
        if (activeGroup_ && visible!=message && !rowStatus_.isEmpty() &&
            results_->currentRow()>=0 && results_->currentRow()<currentResults_.size() &&
            text==targetHint(currentResults_.at(results_->currentRow()).kind)) {
            const auto primary=text.section(QStringLiteral("  ·  "),0,0);
            visible=metrics.elidedText(primary+QStringLiteral("    Ctrl+0 显示全部"),Qt::ElideRight,width()-46);
        }
        footer_->setText(visible);
        footer_->setToolTip(visible==message ? QString() : message);
        footer_->setVisible(activeGroup_.has_value() || text!=defaultFooter_);
    }
}

void SuperSearchWindow::setRealtimeResults(quint64 generation, const QString& value, const QString& error)
{
    if (!realtime_ || !isVisible() || generation!=generation_ || !deadline_.isActive()) return;
    deadline_.stop();
    QString problem = error;
    if (problem.isEmpty()) currentResults_ = SuperSearchEngine::parseRealtimeResults(value,problem);
    renderResults();
    if (!problem.isEmpty()) setSearchStatus(QStringLiteral("搜索失败 · ")+problem);
    else if (currentResults_.isEmpty()) setSearchStatus(QStringLiteral("没有匹配结果  ·  Esc 返回"));
    else setSearchStatus(QStringLiteral("%1 项结果  ·  ↑↓ 选择  ·  Enter 执行  ·  → 菜单  ·  Esc 返回").arg(currentResults_.size()));
}

void SuperSearchWindow::renderResults()
{
    // Keep the source order intact. Row-based activation, dragging and copying
    // always use currentResults_, the same vector the visible list uses.
    allResults_=currentResults_;
    groupKeys_.clear();
    const QSignalBlocker block(groups_);
    while (groups_->count()) groups_->removeTab(groups_->count()-1);
    if (!realtime_) {
        QHash<ResultGroup,int> counts;
        QMap<ResultGroup,int> firstRows;
        for (int i=0;i<allResults_.size();++i) {
            const auto key=groupOf(allResults_.at(i));
            if (!counts[key]++) {
                firstRows.insert(key,i);
                groupKeys_.append(key);
            }
        }
        // Use tab, history, bookmark order for the group strip only. Keep
        // the actual mixed list and the positions of other plugins unchanged.
        QVector<ResultGroup> browserGroups;
        for (const auto kind:{SearchResultKind::BrowserTab,SearchResultKind::BrowserHistory,SearchResultKind::Bookmark}) {
            const ResultGroup key{kind,false};
            if (counts.contains(key)) browserGroups.append(key);
        }
        int browserIndex=0;
        for (auto& key:groupKeys_)
            if (browserLink(key.first)) key=browserGroups.at(browserIndex++);
        for (const auto& key:std::as_const(groupKeys_)) {
            const auto& item=allResults_.at(firstRows.value(key));
            const auto count=counts.value(key);
            auto name=item.badge;
            if (item.kind==SearchResultKind::LocalFile) name=item.program ? QStringLiteral("程序") : QStringLiteral("文件");
            if (item.kind==SearchResultKind::Action) name=QStringLiteral("动作");
            if (item.kind==SearchResultKind::OpenWindow) name=QStringLiteral("窗口");
            if (browserLink(item.kind)) name=item.browserGroup();
            if (item.isDefaultOperation()) name=QStringLiteral("默认操作");
            const int tab=groups_->addTab(name);
            const auto quantity=QString::number(count);
            auto* number=new QLabel(quantity,groups_);
            number->setAttribute(Qt::WA_TransparentForMouseEvents);
            number->setStyleSheet("color:#1676cc; background:transparent; font-size:13px; padding:0; border:none;");
            number->adjustSize();
            groups_->setTabButton(tab,QTabBar::RightSide,number);
            groups_->setTabData(tab,int(count));
            groups_->setAccessibleTabName(tab,name+" "+quantity);
            groups_->setTabToolTip(tab,QStringLiteral("%1 · %2 项    Ctrl+Tab 切组，Ctrl+0 显示全部").arg(name,quantity));
        }
    }
    if (groupKeys_.size()<2 || (activeGroup_ && !groupKeys_.contains(*activeGroup_))) activeGroup_.reset();
    groups_->setVisible(!groupKeys_.isEmpty());
    displayGroup();
}

namespace {
QHash<QString,QStringList> actionLocations(const Document& doc,const QVector<SearchResultItem>& rows)
{
    QHash<QString,QStringList> locations;
    for (const auto& row:rows)
        if (row.kind==SearchResultKind::Action) locations.insert(row.payload,QStringList{});
    if (locations.isEmpty()) return locations;

    QHash<QString,const Page*> pages;
    for (const auto& page:doc.pages) pages.insert(page.id,&page);
    for (const auto& profile:doc.profiles) {
        const bool global=profile.id=="global";
        const auto name=global ? QStringLiteral("全局面板") : profile.title.simplified();
        for (int i=0;i<profile.pageIds.size();++i) {
            const auto* page=pages.value(profile.pageIds.at(i));
            if (!page) continue;
            const auto label=QStringLiteral("[%1 #%2]").arg(name.isEmpty() ? page->title : name,QString::number(i+1));
            const int limit=global ? GlobalSlots : PageSlots;
            for (int slot=0;slot<limit && slot<page->actionIds.size();++slot) {
                auto it=locations.find(page->actionIds.at(slot));
                if (it!=locations.end() && !it->contains(label)) it->append(label);
            }
        }
    }
    return locations;
}

// All list items share a snapshot. Qt may query the previous rows during a
// refresh, after the window has already selected a different result vector.
struct SearchRowSource {
    const Document doc;
    const QVector<SearchResultItem> rows;
    const QString term;
    const QHash<QString,QStringList> locations;
    QHash<QString,const Action*> actions;

    SearchRowSource(const Document& document,const QVector<SearchResultItem>& results,const QString& query)
        : doc(document),rows(results),term(query),locations(actionLocations(doc,rows))
    {
        if (!locations.isEmpty())
            for (const auto& action:doc.actions) actions.insert(action.id,&action);
    }
    void populate(QListWidgetItem* lw,int index) const
    {
        const auto& item=rows.at(index);
        const int number=index+1;
        const QString line = item.subtitle.isEmpty()
            ? QStringLiteral("[%1]  %2").arg(item.badge, item.title)
            : QStringLiteral("[%1]  %2   —   %3").arg(item.badge, item.title, item.subtitle);
        const QString prefix = number <= 9 ? QString::number(number) + "   " : QStringLiteral("     ");
        lw->setText(prefix + line);
        if (item.kind==SearchResultKind::Realtime) {
            lw->setIcon(searchResultIcon(item,doc));
            SearchFileDelegate::populate(*lw,item,{},number);
        } else if (item.kind == SearchResultKind::Action) {
            const auto* action=actions.value(item.payload);
            auto icon=action ? actionIcon(action->iconFile,action->icon,doc.panel.iconColor) : QIcon();
            if (icon.isNull()) icon=actionIcon({},QStringLiteral("✦"));
            lw->setIcon(icon);
            const auto labels=locations.value(item.payload);
            auto display=item;
            if (action && action->supportsRealtimeSearch)
                display.subtitle=display.subtitle.isEmpty() ? QStringLiteral("Tab 实时搜索")
                    : QStringLiteral("Tab 实时搜索 · ")+display.subtitle;
            SearchFileDelegate::populate(*lw,display,term,number,labels.value(0));
            QStringList lines{display.title};
            if (!display.subtitle.isEmpty()) lines.append(display.subtitle);
            lines.append(labels);
            lines.append(QStringLiteral("拖出搜索框可悬浮到桌面"));
            lw->setToolTip("<qt>"+lines.join('\n').toHtmlEscaped().replace("\n","<br>")+"</qt>");
            lines.append(lw->data(Qt::AccessibleDescriptionRole).toString());
            lw->setData(Qt::AccessibleDescriptionRole,lines.join("  ").trimmed());
        } else if (item.kind==SearchResultKind::SystemCommand && item.payload.startsWith("settings/")) {
            lw->setIcon(searchSettingsIcon());
            SearchFileDelegate::populate(*lw,item,term,number);
            lw->setToolTip("<qt>"+item.title.toHtmlEscaped()+"<br>"+item.subtitle.toHtmlEscaped()+"</qt>");
            lw->setData(Qt::AccessibleDescriptionRole,(item.subtitle+"  "+lw->data(Qt::AccessibleDescriptionRole).toString()).trimmed());
        } else if (item.kind==SearchResultKind::ManualTopic || item.kind==SearchResultKind::DictionaryEntry) {
            const bool manual=item.kind==SearchResultKind::ManualTopic;
            lw->setIcon(lookupIcon(manual));
            SearchFileDelegate::populate(*lw,item,term,number);
            const auto detail=manual ? item.subtitle+"\n"+item.payload : item.title+"\n"+item.payload;
            lw->setToolTip("<qt>"+detail.toHtmlEscaped().replace("\n","<br>")+"</qt>");
            lw->setData(Qt::AccessibleDescriptionRole,detail);
        } else if (item.kind==SearchResultKind::WebSearch) {
            lw->setIcon(searchSymbol(item.icon,doc));
            SearchFileDelegate::populate(*lw,item,{},number);
        } else if (item.kind==SearchResultKind::Bookmark || item.kind==SearchResultKind::BrowserTab ||
                   item.kind==SearchResultKind::BrowserHistory) {
            lw->setIcon(browserRowIcon(item));
            SearchFileDelegate::populate(*lw,item,term,number);
        } else if (item.kind==SearchResultKind::Snippet) {
            lw->setIcon(snippetIcon());
            SearchFileDelegate::populate(*lw,item,term,number);
        } else if (item.isDefaultOperation()) {
            lw->setIcon(operationIcon(item,doc));
            SearchFileDelegate::populate(*lw,item,{},number);
        } else if (item.kind==SearchResultKind::LocalFile || item.kind==SearchResultKind::OpenWindow) {
            SearchFileDelegate::populate(*lw,item,term,number);
        } else lw->setToolTip(item.subtitle);
    }
};

// QListView requests size hints for *every* row. Supply the title cheaply for
// two-line rows, and defer icons, formatted tooltips and details until needed.
class SearchListItem final : public QListWidgetItem {
public:
    SearchListItem(const std::shared_ptr<const SearchRowSource>& source,int index)
        : source_(source),index_(index)
    {
        if (source_->rows.at(index).kind==SearchResultKind::Action)
            setFlags(flags() & ~Qt::ItemIsDragEnabled);
    }
    QVariant data(int role) const override
    {
        if (role==SearchFileDelegate::NameRole) {
            const auto& item=source_->rows.at(index_);
            using Kind=SearchResultKind;
            switch (item.kind) {
            case Kind::Action: case Kind::OpenWindow: case Kind::LocalFile: case Kind::ManualTopic:
            case Kind::DictionaryEntry: case Kind::WebSearch: case Kind::Bookmark:
            case Kind::BrowserTab: case Kind::BrowserHistory: case Kind::Snippet:
            case Kind::DefaultOperation: case Kind::Realtime:
                return item.title;
            default:
                if (item.isDefaultOperation() || (item.kind==Kind::SystemCommand &&
                    item.payload.startsWith("settings/"))) return item.title;
                return {};
            }
        }
        if (!details_) {
            details_=std::make_unique<QListWidgetItem>();
            source_->populate(details_.get(),index_);
        }
        return details_->data(role);
    }

private:
    std::shared_ptr<const SearchRowSource> source_;
    int index_;
    mutable std::unique_ptr<QListWidgetItem> details_;
};
}

void SuperSearchWindow::displayGroup()
{
    const QScopedValueRollback<bool> refreshing(displayingGroup_,true);
    currentResults_=allResults_;
    if (activeGroup_) {
        currentResults_.removeIf([this](const auto& item){return groupOf(item)!=*activeGroup_;});
        const QSignalBlocker block(groups_);
        groups_->setCurrentIndex(groupKeys_.indexOf(*activeGroup_));
    }
    results_->clear();
    const auto source=std::make_shared<SearchRowSource>(document_,currentResults_,
        parseScope(input_->text(),document_.panel.searchExtensions).term);
    for (int i=0;i<currentResults_.size();++i)
        results_->addItem(new SearchListItem(source,i));
    if (results_->count() > 0) {
        results_->setCurrentRow(0);
        results_->scrollToTop();
    }
    if (!realtime_ && !searchStatus_.isEmpty()) setSearchStatus(searchStatus_);
    fitResultRows();
}

bool SuperSearchWindow::copySnippet(const QString& text)
{
    auto* clipboard=QApplication::clipboard();
    const auto sequence=GetClipboardSequenceNumber();
    // On Windows a clipboard listener can briefly lock the previous value.
    // Retry only while that value is unchanged. Never paste after a failed write.
    for (int attempt=0;attempt<6;++attempt) {
        if (attempt) QThread::msleep(5);
        if (GetClipboardSequenceNumber()!=sequence) break;
        if (GetOpenClipboardWindow()) continue;
        clipboard->setText(text);
        if (clipboard->text()==text) return true;
    }
    const auto reason=QStringLiteral("剪贴板不可用或已变化，请重新复制");
    if (isVisible()) setSearchStatus(reason);
    else QToolTip::showText(QCursor::pos(),reason);
    return false;
}

void SuperSearchWindow::activateCurrent(bool keepOpen)
{
    const int row = results_->currentRow();
    if (row < 0 || row >= currentResults_.size()) return;
    const auto item = currentResults_[row];
    if (item.kind==SearchResultKind::Realtime) {
        activateRealtime(item,keepOpen);
        return;
    }
    if (item.kind==SearchResultKind::BrowserTab) activationInput_=input_->text();
    if (item.kind==SearchResultKind::BrowserTab && !browsers_.activate(item.browserHit)) {
        cancelBrowserSearch();
        updateResults();
        setSearchStatus(QStringLiteral("浏览器已断开，请重新连接扩展"));
        return;
    }
    if (item.kind==SearchResultKind::OpenWindow) {
        keepAfterMiddleClick_ = keepOpen;
        if (!activateSearchWindow(item)) {
            keepAfterMiddleClick_ = false;
            updateResults();
            setSearchStatus(QStringLiteral("窗口已关闭或无法切换，已刷新列表"));
            return;
        }
    }
    TextCommandMatch command;
    if (item.kind==SearchResultKind::TextCommand) {
        const auto term=parseScope(input_->text(),document_.panel.searchExtensions).term;
        if (!engine_.resolveTextCommand(item,term,command)) {
            updateResults();
            setSearchStatus(QStringLiteral("指令已更新或正则未匹配，请输入完整内容后重试"));
            return;
        }
    }
    rememberResult(item.kind,item.payload);
    rememberQuery(input_->text());
    keepAfterMiddleClick_ = keepOpen;
    if (!pin_->isChecked() && !keepOpen) hide();
    switch (item.kind) {
    case SearchResultKind::OpenWindow:
    case SearchResultKind::BrowserTab:
    case SearchResultKind::Realtime: break;
    case SearchResultKind::DefaultAction:
        emit actionParametersRequested(item.payload,item.subtitle);
        break;
    case SearchResultKind::Action:
        emit actionActivated(item.payload);
        break;
    case SearchResultKind::TextCommand:
        emit textCommandRequested(command);
        break;
    case SearchResultKind::Snippet:
        if (!copySnippet(item.payload)) break;
        if (snippetTargetAvailable_) emit snippetPasteRequested(item.payload);
        else if (isVisible()) setSearchStatus(QStringLiteral("已复制文本片段"));
        break;
    case SearchResultKind::DictionaryEntry:
        if (copySnippet(item.payload) && isVisible()) setSearchStatus(QStringLiteral("已复制中文释义"));
        break;
    case SearchResultKind::Calculator:
        QApplication::clipboard()->setText(item.payload);
        emit copyResultRequested(item.payload);
        break;
    case SearchResultKind::SystemCommand:
        if (item.payload.startsWith("settings/")) emit settingsPageRequested(item.payload.mid(9));
        else emit commandActivated(item.payload);
        break;
    case SearchResultKind::WindowsSetting:
    case SearchResultKind::Bookmark:
    case SearchResultKind::BrowserHistory:
    case SearchResultKind::ManualTopic:
    case SearchResultKind::LocalFile:
    case SearchResultKind::DefaultCommand:
    case SearchResultKind::DefaultOperation:
    case SearchResultKind::WebSearch:
    case SearchResultKind::Url:
        emit openTargetRequested(item.payload);
        break;
    }
}

void SuperSearchWindow::rememberResult(SearchResultKind kind,const QString& payload)
{
    if (!engine_.recordUse(kind,payload))
        setSearchStatus(QStringLiteral("本次排序记录仅在内存中生效，未能写入本地文件"));
}

void SuperSearchWindow::rememberQuery(const QString& query)
{
    if (query.trimmed().isEmpty()) return;
    history_.removeAll(query);
    history_.append(query);
    if (history_.size()>50) history_.removeFirst();
    historyIndex_ = -1;
    historyDraft_.clear();
}

void SuperSearchWindow::browseHistory(int direction)
{
    if (history_.isEmpty()) return;
    if (historyIndex_<0) {
        if (direction>0) return;
        historyDraft_ = input_->text();
        historyIndex_ = static_cast<int>(history_.size());
    }
    historyIndex_ = std::max(0,historyIndex_+direction);
    if (historyIndex_>=history_.size()) {
        historyIndex_ = -1;
        input_->setText(historyDraft_);
        historyDraft_.clear();
    } else {
        input_->setText(history_.at(historyIndex_));
    }
    input_->setFocus();
    input_->selectAll();
}

namespace {
// Publish a fully rendered Windows format. A clipboard monitor can read it
// immediately, without waiting for this thread to service delayed OLE data.
bool publishFileResult(HWND owner, const QString& value, bool file)
{
    if (!owner || value.isEmpty()) return false;
    const HWND previous=GetClipboardOwner();
    const DWORD sequence=GetClipboardSequenceNumber();
    // Rendering a delayed Shell format can advance the sequence while the
    // same OLE owner is serving a reader on our own thread.
    const bool localOwner=previous && GetWindowThreadProcessId(previous,nullptr)==GetCurrentThreadId();
    const auto unchanged=[=] {
        return previous==GetClipboardOwner() && (localOwner || sequence==GetClipboardSequenceNumber());
    };
    const size_t prefix=file ? sizeof(DROPFILES) : 0;
    const size_t bytes=size_t(value.size())*sizeof(wchar_t);
    HGLOBAL memory=GlobalAlloc(GHND,prefix+bytes+(file ? 2 : 1)*sizeof(wchar_t));
    if (!memory) return false;
    auto* data=static_cast<char*>(GlobalLock(memory));
    if (!data) { GlobalFree(memory); return false; }
    if (file) {
        auto* drop=reinterpret_cast<DROPFILES*>(data);
        drop->pFiles=sizeof(DROPFILES);
        drop->fWide=TRUE;
    }
    std::memcpy(data+prefix,value.utf16(),bytes);
    GlobalUnlock(memory);

    const auto start=GetTickCount64();
    do {
        if (!unchanged()) break;
        if (OpenClipboard(owner)) {
            // Recheck after taking the lock. A competing copy wins.
            if (unchanged() && EmptyClipboard() &&
                SetClipboardData(file ? CF_HDROP : CF_UNICODETEXT,memory))
                memory=nullptr; // Windows owns the allocation.
            CloseClipboard();
            break;
        }
        // Deliver synchronous clipboard rendering messages without dispatching
        // application input, timers or other queued copy commands.
        if (localOwner && MsgWaitForMultipleObjectsEx(0,nullptr,5,QS_SENDMESSAGE,MWMO_INPUTAVAILABLE)==WAIT_OBJECT_0) {
            MSG msg{};
            PeekMessageW(&msg,nullptr,WM_NULL,WM_NULL,PM_NOREMOVE);
        } else if (!localOwner) QThread::msleep(5);
    } while (GetTickCount64()-start<350);
    if (!memory) return true;
    GlobalFree(memory);
    return false;
}
}

void SuperSearchWindow::copyFileToClipboard(const QString& path, const QString& text)
{
    if (!QFileInfo::exists(path)) {
        setSearchStatus(QStringLiteral("目标已不存在，未复制。"));
        return;
    }
    if (QGuiApplication::platformName()=="windows") {
        const auto value=text.isNull() ? QDir::toNativeSeparators(path) : text;
        if (!publishFileResult(reinterpret_cast<HWND>(winId()),value,text.isNull()))
            setSearchStatus(QStringLiteral("剪贴板不可用或已变化，请重新复制"));
    } else if (!text.isNull()) {
        QApplication::clipboard()->setText(text);
    } else {
        auto* mime=new QMimeData;
        mime->setUrls({QUrl::fromLocalFile(path)});
        QApplication::clipboard()->setMimeData(mime);
    }
}

void SuperSearchWindow::copySelection(bool file)
{
    if (input_->hasSelectedText()) {
        if (!file) input_->copy();
        return;
    }
    const int row = results_->currentRow();
    if (row<0 || row>=currentResults_.size()) return;
    const auto item = currentResults_[row];
    if (file) {
        if (item.isPath()) copyFileToClipboard(item.payload);
        return;
    }
    const auto text = item.kind==SearchResultKind::Action || item.kind==SearchResultKind::SystemCommand
        ? item.title : item.isPath() ? QDir::toNativeSeparators(item.payload) : item.payload;
    if (browserLink(item.kind)) QApplication::clipboard()->setMimeData(browserLinkData(text));
    else if (item.kind==SearchResultKind::Snippet) copySnippet(text);
    else QApplication::clipboard()->setText(text);
}

int SuperSearchWindow::hintKey() const
{
    const int key = document_.panel.searchHintKey;
    return key>=1 && key<=12 ? Qt::Key_F1+key-1 : -1;
}

void SuperSearchWindow::fitResultRows()
{
    results_->ensurePolished();
    const auto margin = results_->contentsMargins();
    const int extra=groups_->isHidden() ? 0 : groups_->sizeHint().height();
    const int available = screen() ? screen()->availableGeometry().height()-110-extra : 800;
    const int limit = std::clamp(document_.panel.searchVisibleRows,1,16);
    const int rows=std::min(limit,results_->count());
    int height=margin.top()+margin.bottom();
    for (int i=0;i<rows;++i)
        height+=std::max(1,results_->sizeHintForRow(i));
    const int desired = showingHints_ ? std::max(height,510) : height;
    const int bounded = std::min(desired,std::max(50,available));
    if (results_->minimumHeight()!=bounded || results_->maximumHeight()!=bounded)
        results_->setFixedHeight(bounded);
    if (isVisible() && !results_->isHidden()) {
        layout()->activate();
        adjustSize();
        update();
    }
    if (showingHints_) hints_->setGeometry(rect().adjusted(5,5,-5,-5));
}

void SuperSearchWindow::showHints(bool show)
{
    if (showingHints_==show) return;
    showingHints_ = show;
    if (show) {
        beforeHints_=pos();
        cancelResultPress();
        footer_->setText(QStringLiteral("Alt+← / → 历史    Ctrl+C 复制    Ctrl+Shift+C 复制文件    Ctrl+G 填写路径"));
        footer_->show();
    } else {
        hints_->hide();
        setSearchStatus(searchStatus_.isEmpty() ? defaultFooter_ : searchStatus_);
    }
    fitResultRows();
    if (show) {
        hints_->show();
        hints_->raise();
        hints_->verticalScrollBar()->setValue(0);
    } else if (isVisible() && screen()) {
        move(platform::clampWindowToScreen(beforeHints_,size(),screen()->availableGeometry()));
    }
}

SuperSearchWindow::ResultGroup SuperSearchWindow::groupOf(const SearchResultItem& item)
{
    if (item.isDefaultOperation()) return {SearchResultKind::DefaultOperation,false};
    // Local settings pages and built-in commands share a dispatch type.
    if (item.kind==SearchResultKind::SystemCommand)
        return {item.kind,item.payload.startsWith("settings/")};
    return {item.kind,item.program};
}

void SuperSearchWindow::selectGroup(int index)
{
    if (groupKeys_.size()<2 || index < -1 || index>=groupKeys_.size()) return;
    // Filtering only removes rows, it never changes their order. Map by
    // position so that two snippets with identical bodies stay distinct.
    const int current=results_->currentRow();
    int restore=-1;
    if (current>=0 && current<currentResults_.size()) {
        if (index<0 && activeGroup_) {
            int ordinal=0;
            for (int i=0;i<allResults_.size();++i) {
                if (groupOf(allResults_.at(i))!=*activeGroup_) continue;
                if (ordinal++==current) {restore=i;break;}
            }
        } else if (index>=0 && groupOf(currentResults_.at(current))==groupKeys_.at(index)) {
            const auto key=groupKeys_.at(index);
            restore=int(std::count_if(currentResults_.cbegin(),currentResults_.cbegin()+current,
                                  [key](const auto& item){return groupOf(item)==key;}));
        }
    }
    resultChosen_=true;
    if (index<0) activeGroup_.reset();
    else activeGroup_=groupKeys_.at(index);
    cancelResultPress();
    resultMenu_->hide();
    displayGroup();
    if (restore>0 && restore<results_->count()) {
        results_->setCurrentRow(restore);
        results_->scrollToItem(results_->currentItem());
    }
    input_->setFocus();
}

void SuperSearchWindow::selectNextGroup(bool backwards)
{
    const int size=groups_->count();
    if (size<2 || groups_->isHidden()) return;
    selectGroup((groups_->currentIndex()+(backwards ? -1 : 1)+size)%size);
}

namespace {
struct FileMoveProgress {
    std::atomic_bool cancelled{false};
    std::atomic_int percent{0};
};

DWORD CALLBACK fileMoveProgress(LARGE_INTEGER total,LARGE_INTEGER copied,LARGE_INTEGER,LARGE_INTEGER,
                                DWORD,DWORD,HANDLE,HANDLE,LPVOID context)
{
    auto& progress=*static_cast<FileMoveProgress*>(context);
    if (progress.cancelled.load()) return PROGRESS_CANCEL;
    if (total.QuadPart>0)
        progress.percent.store(std::clamp(int(100.0*copied.QuadPart/total.QuadPart),0,100));
    return PROGRESS_CONTINUE;
}

class FileMoveDialog final : public QDialog {
public:
    explicit FileMoveDialog(QWidget* parent) : QDialog(parent)
    {
        setObjectName("searchFileMoveProgress");
        setWindowTitle(QStringLiteral("移动文件"));
        auto* layout=new QVBoxLayout(this);
        label_=new QLabel(this);
        label_->setTextFormat(Qt::PlainText);
        layout->addWidget(label_);
        bar_=new QProgressBar(this);
        bar_->setRange(0,100);
        bar_->setValue(0);
        layout->addWidget(bar_);
        cancel_=new QPushButton(QStringLiteral("取消"),this);
        cancel_->setObjectName("cancelFileMove");
        connect(cancel_,&QPushButton::clicked,this,&FileMoveDialog::reject);
        layout->addWidget(cancel_,0,Qt::AlignRight);
        setFixedWidth(420);
    }

    DWORD moveFile(const QString& from,const QString& to)
    {
        label_->setText(fontMetrics().elidedText(QStringLiteral("正在移动 %1").arg(QFileInfo(from).fileName()),
                                                 Qt::ElideMiddle,380));
        label_->setToolTip(to);
        QFutureWatcher<DWORD> job;
        QTimer timer;
        connect(&timer,&QTimer::timeout,this,[this] {bar_->setValue(progress_->percent.load());});
        connect(&job,&QFutureWatcherBase::finished,this,&QDialog::accept);
        timer.start(80);
        QTimer::singleShot(0,&job,[this,&job,from,to] {
            job.setFuture(QtConcurrent::run([state=progress_,from,to]() -> DWORD {
                if (state->cancelled.load()) return ERROR_REQUEST_ABORTED;
                const auto src=from.toStdWString(),dst=to.toStdWString();
                // COPY_ALLOWED leaves the original intact if source removal fails.
                // Never pass REPLACE_EXISTING, even after checking the target.
                if (!MoveFileWithProgressW(src.c_str(),dst.c_str(),fileMoveProgress,state.get(),
                                           MOVEFILE_COPY_ALLOWED | MOVEFILE_WRITE_THROUGH))
                    return GetLastError();
                return ERROR_SUCCESS;
            }));
        });
        exec();
        if (!job.isStarted()) return ERROR_REQUEST_ABORTED;
        return job.result();
    }

    void reject() override
    {
        // Keep the dialog alive until Windows has acknowledged the request.
        progress_->cancelled.store(true);
        cancel_->setEnabled(false);
        label_->setText(QStringLiteral("正在取消…"));
    }
private:
    std::shared_ptr<FileMoveProgress> progress_=std::make_shared<FileMoveProgress>();
    QLabel* label_=nullptr;
    QProgressBar* bar_=nullptr;
    QPushButton* cancel_=nullptr;
};

QString fileDigests(const QString& path, const std::shared_ptr<std::atomic_bool>& cancelled)
{
    const QFileInfo before(path);
    if (!before.isFile()) return QStringLiteral("文件已不存在或不是普通文件。");
    const auto size=before.size();
    const auto modified=before.lastModified();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return QStringLiteral("打开失败，%1").arg(file.errorString());
    QCryptographicHash md5(QCryptographicHash::Md5),sha1(QCryptographicHash::Sha1),sha256(QCryptographicHash::Sha256);
    QByteArray buffer(1024*1024,Qt::Uninitialized);
    qint64 total=0;
    while (!cancelled->load() && total<size) {
        const auto count=file.read(buffer.data(),qMin<qint64>(buffer.size(),size-total));
        if (count<0) return QStringLiteral("读取失败，%1").arg(file.errorString());
        if (!count) break;
        const QByteArrayView chunk(buffer.constData(),count);
        md5.addData(chunk);
        sha1.addData(chunk);
        sha256.addData(chunk);
        total+=count;
    }
    if (cancelled->load()) return {};
    const QFileInfo after(path);
    if (total!=size || !after.isFile() || size!=after.size() || modified!=after.lastModified())
        return QStringLiteral("文件已变化，请重新计算。");
    return QStringLiteral("MD5      %1\nSHA-1    %2\nSHA-256  %3")
        .arg(QString::fromLatin1(md5.result().toHex()),QString::fromLatin1(sha1.result().toHex()),
             QString::fromLatin1(sha256.result().toHex()));
}

void showFileDigests(QWidget* owner,const QString& path)
{
    QDialog dialog(owner);
    dialog.setObjectName("searchFileHashDialog");
    dialog.setWindowTitle(QStringLiteral("文件哈希值"));
    auto* layout=new QVBoxLayout(&dialog);
    auto* label=new QLabel(QDir::toNativeSeparators(path),&dialog);
    label->setTextFormat(Qt::PlainText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    label->setWordWrap(true);
    auto* output=new QPlainTextEdit(&dialog);
    output->setObjectName("searchFileHashes");
    output->setReadOnly(true);
    output->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    output->setLineWrapMode(QPlainTextEdit::NoWrap);
    output->setPlainText(QStringLiteral("正在计算…"));
    auto* close=new QPushButton(QStringLiteral("取消"),&dialog);
    QObject::connect(close,&QPushButton::clicked,&dialog,&QDialog::reject);
    layout->addWidget(label);
    layout->addWidget(output,1);
    layout->addWidget(close,0,Qt::AlignRight);
    dialog.resize(650,210);
    const auto cancelled=std::make_shared<std::atomic_bool>(false);
    QFutureWatcher<QString> job;
    QObject::connect(&job,&QFutureWatcherBase::finished,&dialog,[&] {
        output->setPlainText(job.result());
        close->setText(QStringLiteral("关闭"));
    });
    job.setFuture(QtConcurrent::run(fileDigests,path,cancelled));
    dialog.exec();
    cancelled->store(true);
}
}

void SuperSearchWindow::addFileMenu(const SearchResultItem& item)
{
    const QFileInfo info(item.payload);
    const auto path=info.absoluteFilePath();
    const auto native=QDir::toNativeSeparators(path);
    const auto name=info.fileName().isEmpty() ? native : info.fileName();
    const auto stem=info.isDir() || info.completeBaseName().isEmpty() ? name : info.completeBaseName();
    const auto parent=QDir::toNativeSeparators(info.absolutePath());
    const auto folder=searchMenuIcon("M2 17V5h7l2 2h8v3 M2 19l4-9h16l-4 9Z");
    const bool realtimePath=item.kind==SearchResultKind::Realtime;
    const auto valid=[this,realtimePath,token=generation_] {
        return !realtimePath || (realtime_ && generation_==token && isVisible());
    };
    resultMenu_->actions().first()->setIcon(folder);
    resultMenu_->addAction(folder,
        QStringLiteral("打开所在位置"),this,[this,path,valid,keep=item.noHide] {
            if (!valid()) return;
            if (!QFileInfo::exists(path)) {
                setSearchStatus(QStringLiteral("目标已不存在，无法定位。"));
                return;
            }
            if (keep) keepAfterMiddleClick_=true;
            else if (!pin_->isChecked()) hide();
            emit revealFileRequested(path);
        })->setObjectName("searchMenuReveal");
    addSearchShellMenu(resultMenu_,this,path,[this](const QString& error) {
        if (isVisible()) setSearchStatus(error);
        else QToolTip::showText(QCursor::pos(),error);
    },[this,path] { copyFileToClipboard(path); });
    resultMenu_->actions().last()->setIcon(searchMenuIcon("M3 4h8v7H3z M13 4h8v7h-8z M3 13h8v7H3z M13 13h8v7h-8z"));
    const auto pages=searchMenuIcon("M8 2h9l4 4v12H8z M16 2v5h5 M5 6H3v16h13v-1");
    auto* copy=resultMenu_->addMenu(pages,
                                    QStringLiteral("复制"));
    copy->setObjectName("searchFileCopyMenu");
    copy->menuAction()->setObjectName("searchMenuCopy");
    copy->addAction(searchMenuIcon("M4 2h11l5 5v15H4z M14 2v6h6 M8 14l3 3 5-6"),QStringLiteral("复制文件"),this,
        [this,path,valid] { if (valid()) copyFileToClipboard(path); })->setObjectName("searchMenuCopyFile");
    const auto addText=[this,copy,path,valid](const QString& label,const QString& key,const QString& value) {
        auto* action=copy->addAction(label,this,[this,path,value,valid] {
            if (valid()) copyFileToClipboard(path,value);
        });
        action->setObjectName(key);
    };
    addText(QStringLiteral("完整路径和文件名"),"searchMenuValue",native);
    addText(QStringLiteral("带引号的完整路径和文件名"),"searchMenuQuotedPath",'"'+native+'"');
    addText(QStringLiteral("文件名"),"searchMenuTitle",name);
    addText(QStringLiteral("去除扩展名的文件名"),"searchMenuStem",stem);
    addText(QStringLiteral("所在文件夹路径"),"searchMenuParent",parent);
    copy->addSeparator();
    copy->addAction(pages,QStringLiteral("复制为动作"),this,[this,item,valid] {
        if (!valid()) return;
        const QFileInfo info(item.payload);
        const auto report = [this](const QString& message) {
            QToolTip::showText(input_->mapToGlobal(input_->rect().bottomLeft()),message,input_);
        };
        if (!info.exists()) { report(QStringLiteral("目标已不存在")); return; }
        const auto type = info.isDir() ? StepType::OpenFolder :
            info.suffix().compare("exe",Qt::CaseInsensitive)==0 ? StepType::OpenProgram : StepType::OpenFile;
        Action action;
        action.id = newId();
        action.title = item.title;
        action.steps = {{type, QDir::toNativeSeparators(info.absoluteFilePath()), {}, {}}};
        QString error = validateAction(action);
        if (!error.isEmpty() || !ActionClipboard::copy(action,error)) { report(error); return; }
        report(QStringLiteral("已复制为动作，可在面板空位粘贴"));
    })->setObjectName("searchMenuCopyAction");

    auto* move=resultMenu_->addMenu(searchMenuIcon("M14 18v3H3V3h8l4 4v2 M10 3v5h5 M8 14h14 M18 10l4 4-4 4"),
                                    QStringLiteral("移动到..."));
    move->setObjectName("searchFileMoveMenu");
    move->menuAction()->setObjectName("searchMenuMove");
    move->addAction(QStringLiteral("选择路径..."),this,[this,path,valid,realtimePath] {
        if (!valid()) return;
        const auto report=[this](const QString& message) {
            if (isVisible()) setSearchStatus(message);
            else QToolTip::showText(QCursor::pos(),message);
        };
        const QFileInfo original(path);
        if (!original.exists()) return report(QStringLiteral("目标已不存在，未移动。"));
        if (original.isRoot() || original.fileName().isEmpty())
            return report(QStringLiteral("不能移动根目录。"));
        const auto query=input_->text();
        QScopedValueRollback<bool> keep(keepAfterMiddleClick_,true);
        QFileDialog picker(this,QStringLiteral("选择要移动到的文件夹"),original.absolutePath());
        picker.setObjectName("searchMoveDestination");
        picker.setFileMode(QFileDialog::Directory);
        picker.setOption(QFileDialog::ShowDirsOnly);
        if (picker.exec()!=QDialog::Accepted || !valid()) return;
        const auto selected=picker.selectedFiles().value(0);
        if (selected.isEmpty()) return;
        const QFileInfo source(path),destination(selected);
        if (!source.exists()) return report(QStringLiteral("目标已不存在，未移动。"));
        if (!destination.isDir()) return report(QStringLiteral("目标文件夹已不存在。"));
        const auto folder=destination.canonicalFilePath();
        const auto canonical=source.canonicalFilePath();
        if (folder.isEmpty() || canonical.isEmpty())
            return report(QStringLiteral("无法确认目标路径，未移动。"));
        if (source.absoluteDir().canonicalPath().compare(folder,Qt::CaseInsensitive)==0)
            return report(QStringLiteral("目标已在此文件夹中。"));
        if (source.isDir() && (folder.compare(canonical,Qt::CaseInsensitive)==0 ||
                               folder.startsWith(canonical+'/',Qt::CaseInsensitive)))
            return report(QStringLiteral("不能将文件夹移入自身或其子目录。"));
        const auto target=QDir(folder).filePath(source.fileName());
        if (QFileInfo::exists(target)) return report(QStringLiteral("目标文件夹存在同名项目，未覆盖。"));
        const auto from=QDir::toNativeSeparators(path).toStdWString();
        const auto nativeTarget=QDir::toNativeSeparators(target);
        const auto to=nativeTarget.toStdWString();
        // Preserve the fast, atomic same-volume rename.
        bool sourceRetained=false;
        if (!MoveFileExW(from.c_str(),to.c_str(),0)) {
            DWORD error=GetLastError();
            if (error==ERROR_NOT_SAME_DEVICE) {
                const auto attributes=GetFileAttributesW(from.c_str());
                if (attributes==INVALID_FILE_ATTRIBUTES)
                    return report(QStringLiteral("无法读取源文件属性，未移动。"));
                if (attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))
                    return report(QStringLiteral("跨卷移动仅支持普通文件，文件夹或链接未移动。"));
                FileMoveDialog progress(this);
                error=progress.moveFile(QDir::toNativeSeparators(path),nativeTarget);
                if (error==ERROR_SUCCESS) {
                    const auto remaining=GetFileAttributesW(from.c_str());
                    sourceRetained=remaining!=INVALID_FILE_ATTRIBUTES || GetLastError()!=ERROR_FILE_NOT_FOUND;
                }
            }
            if (error==ERROR_ALREADY_EXISTS || error==ERROR_FILE_EXISTS)
                return report(QStringLiteral("目标文件夹存在同名项目，未覆盖。"));
            if (error==ERROR_REQUEST_ABORTED || error==ERROR_CANCELLED || error==ERROR_OPERATION_ABORTED)
                return report(QStringLiteral("已取消移动。"));
            if (error!=ERROR_SUCCESS)
                return report(QStringLiteral("移动失败，Windows 错误 %1。").arg(error));
        }
        cancelEverything();
        if (indexed_) {
            engine_.reloadLocalFiles();
            refreshFileIndex();
            refreshPrograms();
        }
        if (!valid()) return;
        if (realtimePath && !sourceRetained) {
            // The query belongs to the provider. Do not resubmit it or replace
            // it with a path. Refresh matching payloads and retire old menu callbacks.
            ++generation_;
            const auto row=results_->currentRow();
            for (auto& hit:currentResults_) {
                if (hit.isPath() && QDir::cleanPath(QDir::fromNativeSeparators(hit.payload))==QDir::cleanPath(path))
                    hit.payload=nativeTarget;
            }
            renderResults();
            results_->setCurrentRow(row);
            return report(QStringLiteral("已移动到 %1").arg(nativeTarget));
        }
        if (sourceRetained) {
            if (!realtimePath) updateResults();
            return report(QStringLiteral("已复制到 %1，未确认源文件已删除。").arg(nativeTarget));
        }
        if (input_->text()==query && QDir::fromNativeSeparators(query).compare(path,Qt::CaseInsensitive)==0)
            input_->setText(nativeTarget);
        else updateResults();
        report(QStringLiteral("已移动到 %1").arg(nativeTarget));
    })->setObjectName("searchMenuMoveChoose");
    auto* tools=resultMenu_->addMenu(searchMenuIcon("M3 3l4 1 1 3 13 13-2 2L6 9 3 8z M3 20l6-6 2 2-6 6z M14 10l2-2a5 5 0 0 1 5-6l-3 4 1 2 3-1a5 5 0 0 1-6 4"),
                                     QStringLiteral("工具"));
    tools->setObjectName("searchFileToolsMenu");
    tools->menuAction()->setObjectName("searchMenuTools");
    auto* hash=tools->addAction(QStringLiteral("计算文件哈希值"),this,[this,path,valid] {
        if (!valid()) return;
        if (!QFileInfo(path).isFile()) {
            setSearchStatus(QStringLiteral("文件已不存在，未计算。"));
            return;
        }
        QScopedValueRollback<bool> keep(keepAfterMiddleClick_,true);
        showFileDigests(this,path);
    });
    hash->setObjectName("searchMenuHash");
    hash->setEnabled(info.isFile());
}

void SuperSearchWindow::showResultMenu(int row, const QPoint& globalPoint)
{
    if (row < 0 || row >= currentResults_.size()) return;
    resultChosen_=true;
    results_->setCurrentRow(row);
    const auto item = currentResults_[row];
    resultMenu_->clear();
    // QMenu::clear removes the menu action but the nested QMenu owns that action.
    qDeleteAll(resultMenu_->findChildren<QMenu*>(QString(),Qt::FindDirectChildrenOnly));
    if (item.kind==SearchResultKind::Realtime) {
        showRealtimeMenu(item,globalPoint);
        return;
    }
    const bool operationCommand=item.isDefaultOperation() &&
        !item.payload.startsWith("https://",Qt::CaseInsensitive) && !item.payload.startsWith("http://",Qt::CaseInsensitive);
    const auto execute = operationCommand ? QStringLiteral("执行命令") :
                         item.kind == SearchResultKind::DefaultAction ? QStringLiteral("传参运行动作") :
                         item.kind == SearchResultKind::DefaultCommand ? QStringLiteral("执行命令") :
                         item.kind == SearchResultKind::TextCommand ? QStringLiteral("执行文本指令") :
                         item.kind == SearchResultKind::Snippet ? (snippetTargetAvailable_ ?
                             QStringLiteral("粘贴到原输入框") : QStringLiteral("复制文本片段")) :
                         item.kind == SearchResultKind::ManualTopic ? QStringLiteral("打开在线文档") :
                         item.kind == SearchResultKind::DictionaryEntry ? QStringLiteral("复制释义") :
                         item.kind == SearchResultKind::Calculator ? QStringLiteral("复制计算结果") :
                         item.kind == SearchResultKind::Action ? QStringLiteral("运行动作") :
                         item.kind == SearchResultKind::SystemCommand ? QStringLiteral("执行命令") :
                         item.kind == SearchResultKind::OpenWindow ? QStringLiteral("切换到窗口") :
                         item.kind == SearchResultKind::BrowserTab ? QStringLiteral("切换到标签页") :
                         item.kind == SearchResultKind::BrowserHistory ? QStringLiteral("打开历史网址") :
                         item.kind == SearchResultKind::Bookmark ? QStringLiteral("打开书签") :
                         QStringLiteral("打开");
    const auto run=[this,row,item](bool keepOpen) {
        if (!isVisible() || row>=currentResults_.size() ||
            !sameSearchTarget(currentResults_.at(row),item)) return;
        results_->setCurrentRow(row);
        activateCurrent(keepOpen);
    };
    auto* primary = resultMenu_->addAction(execute,this,[run] {run(false);});
    primary->setObjectName("searchMenuRun");
    if (item.kind==SearchResultKind::LocalFile) {
        addFileMenu(item);
        resultMenu_->addSeparator();
    }
    resultMenu_->addAction(item.kind==SearchResultKind::Bookmark ? QStringLiteral("打开并保留搜索框") :
                           QStringLiteral("执行并保留搜索框"),this,[run] {run(true);})
        ->setObjectName("searchMenuKeep");
    if (item.kind==SearchResultKind::LocalFile) {
        const auto gear=searchSettingsIcon();
        resultMenu_->addAction(gear,QStringLiteral("设置..."),this,[this] {
            if (!pin_->isChecked()) hide();
            emit searchSettingsRequested();
        })->setObjectName("searchMenuFileSettings");
        resultMenu_->popup(globalPoint);
        resultMenu_->setActiveAction(primary);
        return;
    }
    resultMenu_->addSeparator();
    resultMenu_->addAction(item.kind==SearchResultKind::DictionaryEntry ? QStringLiteral("复制单词") :
                           QStringLiteral("复制标题"),this,[this,kind=item.kind,title=item.title] {
        if (kind==SearchResultKind::Snippet) copySnippet(title);
        else QApplication::clipboard()->setText(title);
    })->setObjectName("searchMenuTitle");
    if (item.kind==SearchResultKind::Bookmark && !item.bookmarkFolder.isEmpty()) {
        resultMenu_->addAction(QStringLiteral("复制书签文件夹路径"),this,[folder=item.bookmarkFolder] {
            QApplication::clipboard()->setText(folder);
        })->setObjectName("searchMenuBookmarkFolder");
    }
    if (item.kind == SearchResultKind::OpenWindow) {
        resultMenu_->addAction(QStringLiteral("复制进程名称"),this,[process=item.subtitle] {
            QApplication::clipboard()->setText(process);
        })->setObjectName("searchMenuProcess");
    } else if (item.kind != SearchResultKind::Calculator && item.kind != SearchResultKind::DictionaryEntry) {
        const auto copy = (operationCommand || item.kind == SearchResultKind::DefaultCommand) ? QStringLiteral("复制命令") :
                          item.kind == SearchResultKind::DefaultAction ? QStringLiteral("复制动作 ID") :
                          item.kind == SearchResultKind::Action ? QStringLiteral("复制动作 ID") :
                          item.kind == SearchResultKind::SystemCommand ? QStringLiteral("复制命令") :
                          item.kind == SearchResultKind::WindowsSetting ? QStringLiteral("复制设置地址") :
                          item.kind == SearchResultKind::TextCommand ? QStringLiteral("复制缩写") :
                          item.kind == SearchResultKind::Snippet ? QStringLiteral("复制片段正文") :
                          QStringLiteral("复制网址");
        resultMenu_->addAction(copy,this,[this,kind=item.kind,value=item.payload] {
            if (browserLink(kind)) QApplication::clipboard()->setMimeData(browserLinkData(value));
            else if (kind==SearchResultKind::Snippet) copySnippet(value);
            else QApplication::clipboard()->setText(value);
        })->setObjectName("searchMenuValue");
    }
    if (item.kind==SearchResultKind::Bookmark) {
        resultMenu_->addSeparator();
        const auto source=item.browserHit.peer>0 ? QStringLiteral("浏览器扩展") : QStringLiteral("本地文件");
        auto* origin=resultMenu_->addAction(QStringLiteral("书签来源  ·  %1  ·  %2").arg(item.badge,source));
        origin->setObjectName("searchMenuBookmarkSource");
        origin->setEnabled(false);
        resultMenu_->addAction(QStringLiteral("刷新书签"),this,[this] {
            cancelBrowserSearch();
            refreshBookmarks();
            updateResults();
        })->setObjectName("searchMenuRefreshBookmarks");
    }
    resultMenu_->popup(globalPoint);
    resultMenu_->setActiveAction(primary);
}

void SuperSearchWindow::activateRealtime(const SearchResultItem& item, bool keepOpen)
{
    const auto id = parameterAction_;
    if (!realtime_ || !findAction(document_,id)) return;
    const auto& op = item.operation;
    static const QMap<QString,QuickActionType> inputs{
        {"paste",QuickActionType::PasteText},{"sendkeys",QuickActionType::SendKeys},{"inputtext",QuickActionType::InputText}
    };
    if (!inputs.contains(op) && op!="copy" && op!="run" && op!="callback") {
        setSearchStatus(QStringLiteral("未指定或不支持的结果操作  ·  可按 Ctrl+C 复制内容"));
        return;
    }
    rememberResult(SearchResultKind::Action,id);
    rememberQuery(previousQuery_);
    keepAfterMiddleClick_ = keepOpen || item.noHide;
    if (!pin_->isChecked() && !keepAfterMiddleClick_) hide();
    if (op=="copy") QApplication::clipboard()->setText(item.payload);
    else if (op=="run") emit openTargetRequested(item.payload);
    else if (op=="callback") emit realtimeCallbackRequested(id,item.payload);
    else emit realtimeInputRequested(inputs.value(op),item.payload);
}

void SuperSearchWindow::showRealtimeMenu(const SearchResultItem& item, const QPoint& point)
{
    const auto token = generation_;
    const auto add = [this,token,item](QMenu* menu, const QString& label, const QString& name,
                                      const QString& op, const QString& payload) {
        auto* command = menu->addAction(label);
        command->setObjectName(name);
        connect(command,&QAction::triggered,this,[this,token,item,op,payload] {
            if (!realtime_ || generation_!=token || !isVisible()) return;
            if (op=="run" && item.isPath() && !QFileInfo::exists(item.payload)) {
                setSearchStatus(QStringLiteral("目标已不存在，未打开。"));
                return;
            }
            auto selected = item;
            selected.operation = op;
            selected.payload = payload;
            activateRealtime(selected,false);
        });
        return command;
    };
    const auto append = [&](auto&& self,QMenu* menu,const QVector<SearchMenuItem>& entries) -> void {
        for (const auto& entry : entries) {
            if (entry.separator) { menu->addSeparator(); continue; }
            const auto title = QString(entry.title).replace("&","&&");
            QAction* action = nullptr;
            if (!entry.children.isEmpty()) {
                auto* group = menu->addMenu(title);
                self(self,group,entry.children);
                action = group->menuAction();
            } else {
                action = add(menu,title,"searchCustomMenu","callback","menu:"+entry.data+":"+item.payload);
            }
            if (!entry.description.isEmpty()) {
                const auto tip=entry.description.toHtmlEscaped().replace("\n","<br>");
                action->setToolTip(tip==entry.description ? tip : "<qt>"+tip+"</qt>");
            }
            action->setIcon(searchSymbol(entry.icon,document_));
        }
        menu->setToolTipsVisible(true);
    };
    // Relative paths are provider data. Do not turn them into file operations
    // on the application's working directory.
    const auto path=QDir::fromNativeSeparators(item.payload);
    const bool fileMenu=item.isPath() && path.size()>=3 && path[0].isLetter() &&
                        path[1]==':' && path[2]=='/' && !path.contains(QChar::Null) &&
                        QFileInfo::exists(path);
    if (fileMenu) {
        add(resultMenu_,QStringLiteral("打开"),"searchOpenPath","run",item.payload);
        addFileMenu(item);
        if (!item.contextMenu.isEmpty()) resultMenu_->addSeparator();
    }
    append(append,resultMenu_,item.contextMenu);
    if (!fileMenu && item.dataType!="custom") {
        if (!resultMenu_->isEmpty()) resultMenu_->addSeparator();
        if (item.isPath()) {
            const QFileInfo file(item.payload);
            add(resultMenu_,QStringLiteral("打开"),"searchOpenPath","run",item.payload)->setEnabled(file.exists());
            add(resultMenu_,QStringLiteral("打开所在文件夹"),"searchParent","run",file.absolutePath())->setEnabled(file.exists());
            add(resultMenu_,QStringLiteral("复制完整路径"),"searchCopyPath","copy",QDir::toNativeSeparators(item.payload));
            add(resultMenu_,QStringLiteral("复制文件名"),"searchCopyName","copy",file.fileName());
        } else {
            add(resultMenu_,QStringLiteral("复制文本"),"searchCopyText","copy",item.payload);
            add(resultMenu_,QStringLiteral("粘贴文本"),"searchPasteText","paste",item.payload);
            add(resultMenu_,QStringLiteral("输入文本"),"searchInputText","inputtext",item.payload);
        }
    }
    if (resultMenu_->isEmpty()) return;
    resultMenu_->popup(point);
    for (auto* action : resultMenu_->actions()) {
        if (action->isEnabled() && !action->isSeparator()) { resultMenu_->setActiveAction(action); break; }
    }
}

void SuperSearchWindow::scheduleDeferredResults()
{
    if (deferredBrowserSource_.isEmpty() && !suggestionsReady_) return;
    // Let QListWidget::itemClicked or QAction::triggered finish on the
    // original list. A right-button release may open another menu first.
    QTimer::singleShot(0,this,[this] {
        if (resultMenu_->isVisible() || resultPressRow_>=0) return;
        if (!deferredBrowserSource_.isEmpty())
            updateIndexedResults(std::exchange(deferredBrowserSource_,QString{}));
        if (suggestionsReady_) showReadySuggestions();
    });
}

void SuperSearchWindow::cancelResultPress()
{
    resultPressRow_=-1;
    resultPressButton_=Qt::NoButton;
    if (dragPreview_) dragPreview_->hide();
    scheduleDeferredResults();
}

void SuperSearchWindow::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    // Paint the body below the tabs, leaving the area beside them transparent.
    const int top=groups_->isHidden() ? 8 : groups_->geometry().bottom()+5;
    const QRectF body(8,top,width()-16,height()-top-8);
    painter.setPen(Qt::NoPen);
    for (int spread=8;spread>=1;--spread) {
        painter.setBrush(QColor(0,0,0,2+(8-spread)*2));
        painter.drawRoundedRect(body.adjusted(-spread,-spread,spread,spread),6+spread,6+spread);
    }
    painter.setBrush(Qt::white);
    painter.drawRoundedRect(body,6,6);
    if (!groups_->isHidden()) {
        painter.setClipRect(groups_->geometry().adjusted(-4,-4,4,4));
        for (int i=0;i<groups_->count();++i) {
            const auto tab=groups_->tabRect(i).translated(groups_->pos()).adjusted(0,0,-3,0);
            for (int spread=4;spread>=1;--spread) {
                painter.setBrush(QColor(0,0,0,5+(4-spread)*3));
                painter.drawRoundedRect(tab.adjusted(-spread,-spread,spread,spread),4+spread,4+spread);
            }
        }
    }
}

void SuperSearchWindow::showEvent(QShowEvent* event)
{
    activationInput_.reset();
    QDialog::showEvent(event);
    if (realtime_) debounce_.start();
    else if (parameterAction_.isEmpty()) updateResults();
}

void SuperSearchWindow::hideEvent(QHideEvent* event)
{
    restoreOpeningIme();
    activeGroup_.reset();
    cancelWindowDrag();
    deferredBrowserSource_.clear();
    resultMenu_->hide();
    scopeMenu_->hide();
    windowMenu_->hide();
    cancelResultPress();
    showHints(false);
    if (realtime_) leaveParameters();
    suggestionsReady_=false;
    suggestions_->cancel();
    cancelBrowserSearch();
    cancelEverything();
    QDialog::hideEvent(event);
}

bool SuperSearchWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched==input_ && pendingIme_) {
        if (event->type()==QEvent::FocusIn)
            QTimer::singleShot(0,this,&SuperSearchWindow::applyOpeningIme);
        else if (event->type()==QEvent::KeyPress || event->type()==QEvent::InputMethod)
            pendingIme_.reset();
    }
    if (watched==this && event->type()==QEvent::Resize) {
        if (showingHints_) hints_->setGeometry(rect().adjusted(5,5,-5,-5));
        else if ((parameterAction_.isEmpty() || realtime_) && !searchStatus_.isEmpty())
            setSearchStatus(searchStatus_);
        // Expanding a short result set near the bottom must not strand later
        // rows off screen. Only a deliberate drag persists new coordinates.
        if (isVisible() && windowDrag_==DragMode::None && screen()) {
            const auto point=platform::clampWindowToScreen(pos(),size(),screen()->availableGeometry());
            if (point!=pos()) move(point);
        }
    }
    if (showingHints_ && event->type()==QEvent::KeyPress) {
        const auto key=static_cast<QKeyEvent*>(event)->key();
        auto* bar=hints_->verticalScrollBar();
        if (key==Qt::Key_PageUp || key==Qt::Key_PageDown) {
            bar->triggerAction(key==Qt::Key_PageUp ? QAbstractSlider::SliderPageStepSub : QAbstractSlider::SliderPageStepAdd);
            return true;
        }
    }
    if (showingHints_ && watched==this && event->type()==QEvent::WindowDeactivate) showHints(false);
    if (showingHints_ && watched==results_->viewport() && event->type()==QEvent::Wheel) return true;
    if (handleWindowDrag(watched,event)) return true;
    if (showingHints_ && (event->type()==QEvent::KeyRelease || event->type()==QEvent::FocusOut)) {
        if (event->type()==QEvent::FocusOut) showHints(false);
        else {
            const auto* key = static_cast<QKeyEvent*>(event);
            if (key->key()==hintKey() && !key->isAutoRepeat()) showHints(false);
        }
    }
    if (resultPressRow_>=0) {
        if (event->type()==QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key()==Qt::Key_Escape) {
            cancelResultPress();
            return true;
        }
        if ((watched==this && event->type()==QEvent::WindowDeactivate) ||
            (watched==results_->viewport() && event->type()==QEvent::UngrabMouse))
            cancelResultPress();
    }
    if (results_ && watched==results_->viewport() &&
        (event->type()==QEvent::MouseButtonPress || event->type()==QEvent::MouseButtonRelease ||
         event->type()==QEvent::MouseButtonDblClick || event->type()==QEvent::MouseMove)) {
        auto* mouse=static_cast<QMouseEvent*>(event);
        const auto point=mouse->globalPosition().toPoint();
        const auto isActionDrag=[this] {
            return resultPressButton_==Qt::LeftButton && resultPressRow_>=0 &&
                   resultPressRow_<currentResults_.size() && currentResults_[resultPressRow_].kind==SearchResultKind::Action;
        };
        if (event->type()==QEvent::MouseMove) {
            if (resultPressRow_>=0 && !mouse->buttons().testFlag(resultPressButton_)) {
                cancelResultPress();
            } else if (isActionDrag()) {
                if ((point-actionPressPoint_).manhattanLength()>=QApplication::startDragDistance() || dragPreview_->isVisible()) {
                    const auto& item=currentResults_.at(resultPressRow_);
                    dragPreview_->setText(dragPreview_->fontMetrics().elidedText(item.title,Qt::ElideRight,220));
                    dragPreview_->adjustSize();
                    dragPreview_->move(point+QPoint(14,16));
                    dragPreview_->show();
                }
                return true;
            }
        } else if (mouse->button()==Qt::LeftButton || mouse->button()==Qt::MiddleButton || mouse->button()==Qt::RightButton) {
            const int row=results_->indexAt(mouse->position().toPoint()).row();
            if (event->type()!=QEvent::MouseButtonRelease) {
                cancelResultPress();
                if (row<0 || row>=currentResults_.size()) return mouse->button()!=Qt::LeftButton;
                resultPressButton_=mouse->button();
                resultPressRow_=row;
                resultChosen_=true;
                if (isActionDrag()) {
                    actionPressPoint_=point;
                    results_->setCurrentRow(row);
                    return true;
                }
                // Keep Qt's normal left-button click and native file/URL drag.
                return mouse->button()!=Qt::LeftButton;
            }
            if (mouse->button()!=resultPressButton_) return true;
            const int pressed=resultPressRow_;
            const bool action=isActionDrag();
            const bool dragged=action && (dragPreview_->isVisible() ||
                (point-actionPressPoint_).manhattanLength()>=QApplication::startDragDistance());
            cancelResultPress();
            if (dragged && !frameGeometry().contains(point)) {
                const auto id=currentResults_.at(pressed).payload;
                if (!pin_->isChecked()) hide();
                emit floatActionRequested(id,point);
            } else if (mouse->button()==Qt::LeftButton && !action) {
                return false;
            } else if (!dragged && row==pressed && row>=0 && row<currentResults_.size()) {
                if (mouse->button()==Qt::RightButton) showResultMenu(row,point);
                else {
                    results_->setCurrentRow(row);
                    activateCurrent(mouse->button()==Qt::MiddleButton);
                }
            }
            return true;
        }
    }
    if ((watched == input_ || watched == results_) && event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (watched==input_ && ke->matches(QKeySequence::Paste)) {
            pasteSearchText(input_);
            return true;
        }
        if (!parameterAction_.isEmpty()) {
            if (ke->key()==Qt::Key_Escape || (ke->key()==Qt::Key_Backspace && input_->text().isEmpty())) {
                leaveParameters();
                return true;
            }
            if (realtime_) {
                if (ke->key()==Qt::Key_Tab || ke->key()==Qt::Key_Backtab ||
                    (ke->modifiers()==Qt::AltModifier && (ke->key()==Qt::Key_Left || ke->key()==Qt::Key_Right)) ||
                    (ke->isAutoRepeat() && (ke->key()==Qt::Key_Return || ke->key()==Qt::Key_Enter))) return true;
            } else if (ke->key()==Qt::Key_Return || ke->key()==Qt::Key_Enter) {
                if (ke->isAutoRepeat()) return true;
                const auto id = parameterAction_;
                const auto value = input_->text();
                if (!findAction(document_,id)) { leaveParameters(); return true; }
                rememberResult(SearchResultKind::Action,id);
                rememberQuery(previousQuery_);
                if (pin_->isChecked()) input_->selectAll();
                else { hide(); leaveParameters(); }
                emit actionParametersRequested(id,value);
                return true;
            }
            if (!realtime_) return QDialog::eventFilter(watched,event);
        }
        if (ke->key()==Qt::Key_Tab && ke->modifiers()==Qt::NoModifier) {
            const int row = results_->currentRow();
            if (row>=0 && row<currentResults_.size() && currentResults_[row].kind==SearchResultKind::Action) {
                beginParameters(row);
                return true;
            }
        }
        if (ke->key() == Qt::Key_Escape) {
            hide();
            return true;
        }
        const auto key=ke->key();
        const auto mods=ke->modifiers();
        if (key==Qt::Key_F10 && mods==(Qt::ControlModifier|Qt::ShiftModifier) && parameterAction_.isEmpty()) {
            if (!ke->isAutoRepeat()) scopeMenu_->popup(input_->mapToGlobal(input_->rect().bottomLeft()));
            return true;
        }
        if (key==Qt::Key_0 && mods==Qt::ControlModifier && activeGroup_) {
            selectGroup(-1);
            return true;
        }
        if ((key==Qt::Key_Tab || key==Qt::Key_Backtab) && mods.testFlag(Qt::ControlModifier)) {
            selectNextGroup(key==Qt::Key_Backtab || mods.testFlag(Qt::ShiftModifier));
            return true;
        }
        if (key==hintKey() && hintKey()>0 && mods==Qt::NoModifier) {
            showHints(true);
            return true;
        }
        if (mods==Qt::AltModifier && (key==Qt::Key_Left || key==Qt::Key_Right)) {
            browseHistory(key==Qt::Key_Left ? -1 : 1);
            return true;
        }
        if (key==Qt::Key_G && mods==Qt::ControlModifier) {
            const int row = results_->currentRow();
            if (ke->isAutoRepeat() || row<0 || row>=currentResults_.size()) return true;
            const auto item = currentResults_.at(row);
            if (!item.isPath()) {
                setSearchStatus(QStringLiteral("Ctrl+G 需要选中文件或文件夹"));
                return true;
            }
            QString error;
            if (!platform::fillFileDialog(fileDialog_,winId(),item.payload,error)) setSearchStatus(error);
            else if (pin_->isChecked()) setSearchStatus(QStringLiteral("已填写路径，请在原对话框确认"));
            else hide();
            return true;
        }
        if (key==Qt::Key_C && (mods==Qt::ControlModifier || mods==(Qt::ControlModifier|Qt::ShiftModifier))) {
            copySelection(mods.testFlag(Qt::ShiftModifier));
            return true;
        }
        if (mods==Qt::AltModifier && key>=Qt::Key_1 && key<=Qt::Key_9) {
            const int row=key-Qt::Key_1;
            if (row<results_->count()) {
                resultChosen_=true;
                results_->setCurrentRow(row);
            }
            return true;
        }
        if (mods==Qt::NoModifier && (key==Qt::Key_Home || key==Qt::Key_End)) {
            if (results_->count()) {
                resultChosen_=true;
                results_->setCurrentRow(key==Qt::Key_Home ? 0 : results_->count()-1);
            }
            return true;
        }
        if ((key==Qt::Key_Right && mods==Qt::NoModifier &&
             (watched!=input_ || (!input_->hasSelectedText() && input_->cursorPosition()==input_->text().size()))) ||
            key==Qt::Key_Menu || (key==Qt::Key_F10 && mods==Qt::ShiftModifier)) {
            if (auto* current=results_->currentItem()) {
                const auto local=results_->visualItemRect(current).bottomLeft()+QPoint(36,0);
                showResultMenu(results_->currentRow(),results_->viewport()->mapToGlobal(local));
                return true;
            }
        }
        if (ke->key() == Qt::Key_Down) {
            if (results_->count()>0) resultChosen_=true;
            if (results_->count() > 0) results_->setCurrentRow((results_->currentRow() + 1) % results_->count());
            return true;
        }
        if (ke->key() == Qt::Key_Up) {
            if (results_->count()>0) resultChosen_=true;
            if (results_->count() > 0) results_->setCurrentRow((results_->currentRow() - 1 + results_->count()) % results_->count());
            return true;
        }
        if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
            if (!ke->isAutoRepeat()) activateCurrent();
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void SuperSearchWindow::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::ActivationChange) {
        if (isActiveWindow()) keepAfterMiddleClick_=false;
        else if (pin_ && !pin_->isChecked() && !keepAfterMiddleClick_ &&
                 !(results_ && static_cast<SearchResultList*>(results_)->draggingLink()) &&
                 !(resultMenu_ && resultMenu_->isVisible())
                 && !(windowMenu_ && windowMenu_->isVisible())
                 && !(scopeMenu_ && scopeMenu_->isVisible())) hide();
    }
    QDialog::changeEvent(event);
}

} // namespace ap
