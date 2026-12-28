#include "snippetfile.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryFile>
#include <QUrl>

namespace ap {
namespace {
const QByteArray bom=QByteArray::fromHex("efbbbf");

bool readBytes(const QString& path,QByteArray& bytes)
{
    QFile input(path);
    if (!QFileInfo(path).isFile() || !input.open(QIODevice::ReadOnly)) return false;
    bytes=input.read(SnippetFile::MaxBytes+1);
    return input.error()==QFileDevice::NoError;
}
}

bool SnippetFile::open(const QString& path,bool create,QString& error)
{
    error.clear();
    SnippetFile next;
    next.path_=path;
    next.creating_=create;
    if (create && QFileInfo::exists(path)) {
        error=QStringLiteral("文件已存在，请选择新名称或使用编辑按钮。");
        return false;
    }
    QByteArray bytes;
    if (!create && !readBytes(path,bytes)) {
        error=QStringLiteral("无法读取文本片段文件，请检查路径后刷新本地索引");
        return false;
    }
    if (!next.parse(bytes,error)) return false;
    *this=std::move(next);
    return true;
}

bool SnippetFile::parse(const QByteArray& bytes,QString& error)
{
    if (bytes.size()>MaxBytes) {
        error=QStringLiteral("文本片段文件超过 2 MiB");
        return false;
    }
    if (bytes.contains('\0') || !bytes.isValidUtf8()) {
        error=QStringLiteral("文本片段需要 UTF-8 编码的纯文本文件");
        return false;
    }
    original_=bytes;
    newline_=bytes.contains("\r\n") || !bytes.contains('\n') ? "\r\n" : "\n";
    qsizetype start=bytes.startsWith(bom) ? bom.size() : 0;
    int lineNumber=0;
    QByteArray gap;
    while (start<bytes.size()) {
        ++lineNumber;
        const auto end=bytes.indexOf('\n',start);
        const auto length=end<0 ? bytes.size()-start : end-start+1;
        const auto raw=bytes.mid(start,length);
        start+=length;
        const auto text=QString::fromUtf8(raw);
        auto line=QStringView(text);
        if (line.endsWith('\n')) line=line.chopped(1);
        if (line.endsWith('\r')) line=line.chopped(1);
        if (line.trimmed().isEmpty()) { gap+=raw; continue; }
        const auto tab=line.indexOf('\t');
        const auto first=line.indexOf('|');
        const auto second=first<0 ? -1 : line.indexOf('|',first+1);
        const auto third=second<0 ? -1 : line.indexOf('|',second+1);
        const auto format=third<0 ? QStringView() : line.sliced(second+1,third-second-1).trimmed();
        const bool encoded=format.compare(u"E",Qt::CaseInsensitive)==0;
        QString title,description,body;
        if (third>=0 && (tab<0 || third<tab) && (format.isEmpty() || encoded)) {
            title=line.first(first).trimmed().toString();
            description=line.sliced(first+1,second-first-1).trimmed().toString();
            body=line.sliced(third+1).toString();
            if (encoded) {
                static const QRegularExpression badEscape(QStringLiteral("%(?![0-9a-fA-F]{2})"));
                const auto decoded=QByteArray::fromPercentEncoding(body.toUtf8());
                if (badEscape.match(body).hasMatch() || decoded.contains('\0') || !decoded.isValidUtf8()) {
                    error=QStringLiteral("文本片段第 %1 行的 E 格式需要有效的 UTF-8 URL 编码").arg(lineNumber);
                    return false;
                }
                body=QString::fromUtf8(decoded);
            }
        } else {
            if (tab>=0) title=line.first(tab).trimmed().toString();
            body=line.sliced(tab+1).toString();
        }
        if (body.trimmed().isEmpty()) { gap+=raw; continue; }
        if (rows_.size()>=MaxRows) {
            error=QStringLiteral("文本片段超过 1 万条，请拆分文件");
            return false;
        }
        gaps_.append(gap);
        gap.clear();
        lines_.append(raw);
        rows_.append({title,description,body,static_cast<int>(rows_.size())});
    }
    gaps_.append(gap);
    return true;
}

bool SnippetFile::save(const QVector<SnippetRow>& rows,QString& error)
{
    error.clear();
    if (path_.isEmpty() || rows.size()>MaxRows) {
        error=QStringLiteral("请先选择文件，最多保存 1 万条。");
        return false;
    }
    QByteArray bytes;
    if (original_.startsWith(bom)) bytes=bom;
    const auto append=[&](const QByteArray& line) {
        if (line.isEmpty()) return;
        if (!bytes.isEmpty() && bytes!=bom && !bytes.endsWith('\n')) bytes+=newline_;
        bytes+=line;
    };
    for (int n=0;n<rows.size();++n) {
        if (n<rows_.size()) append(gaps_.at(n));
        const auto& row=rows.at(n);
        if (row.source>=0 && row.source<rows_.size()) {
            const auto& old=rows_.at(row.source);
            if (row.title==old.title && row.description==old.description && row.body==old.body) {
                append(lines_.at(row.source));
                continue;
            }
        }
        static const QRegularExpression invalid(QStringLiteral(R"([|\t\r\n\x00])"));
        if (row.title.contains(invalid) || row.description.contains(invalid)) {
            error=QStringLiteral("第 %1 行的标题和说明不能包含竖线、制表符或换行。").arg(n+1);
            return false;
        }
        if (row.body.trimmed().isEmpty() || row.body.contains(QChar::Null)) {
            error=QStringLiteral("第 %1 行需要有效的正文。").arg(n+1);
            return false;
        }
        const bool encode=row.body.contains('\n') || row.body.contains('\r');
        const auto text=encode ? QUrl::toPercentEncoding(row.body) : row.body.toUtf8();
        append(row.title.trimmed().toUtf8()+'|'+row.description.trimmed().toUtf8()+
               (encode ? "|E|" : "||")+text+newline_);
        if (bytes.size()>MaxBytes) {
            error=QStringLiteral("保存后的文件超过 2 MiB。");
            return false;
        }
    }
    for (auto n=qMin(rows.size(),rows_.size());n<gaps_.size();++n) append(gaps_.at(n));
    SnippetFile next;
    next.path_=path_;
    if (!next.parse(bytes,error)) return false;
    if (creating_) {
        // Rename within the destination directory. QFile refuses an existing name.
        QTemporaryFile temp(path_+".XXXXXX");
        if (!temp.open() || temp.write(bytes)!=bytes.size() || !temp.flush() || !temp.rename(path_)) {
            error=QStringLiteral("新文件创建失败，请检查名称是否已存在和目录写入权限。");
            return false;
        }
        temp.setAutoRemove(false);
    } else {
        QSaveFile output(path_);
        if (!output.open(QIODevice::WriteOnly) || output.write(bytes)!=bytes.size()) {
            error=QStringLiteral("写入失败，请检查文件权限和可用空间。");
            return false;
        }
        QByteArray current;
        if (!readBytes(path_,current) || original_!=current) {
            error=QStringLiteral("文件已在外部修改或移除，请重新打开后再编辑。");
            return false;
        }
        if (!output.commit()) {
            error=QStringLiteral("保存失败，原文件已保留。");
            return false;
        }
    }
    *this=std::move(next);
    return true;
}
} // namespace ap
