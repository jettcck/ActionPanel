#include "searchfiledelegate.h"
#include "supersearch.h"
#include "pinyinsearch.h"
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QListWidgetItem>
#include <QPainter>
#include <QStyle>
#include <QTextLayout>
#include <windows.h>
#include <shellapi.h>

namespace ap {
namespace {
enum FileRole {
    Name = SearchFileDelegate::NameRole, Path, Folder, FileSize, Modified, Shortcut, Term, Location
};

QString fileSize(qint64 bytes)
{
    if (bytes<0) return {};
    if (bytes<1024) return QString::number(bytes)+" B";
    double value=static_cast<double>(bytes);
    for (const auto* unit:{" KB"," MB"," GB"," TB"," PB"," EB"}) {
        value/=1024;
        if (value<1024) {
            auto text=QString::number(value,'f',1);
            if (text.endsWith(".0")) text.chop(2);
            return text+unit;
        }
    }
    return {};
}

// Translate pinyin offsets back to the original name, skipping punctuation.
QList<QTextLayout::FormatRange> highlights(const QString& name,const QString& query)
{
    const auto words=query.split(' ',Qt::SkipEmptyParts);
    if (words.isEmpty()) return {};
    QTextCharFormat bold;
    bold.setFontWeight(QFont::Bold);
    for (const bool initials:{false,true}) {
        QString text;
        QList<int> offsets;
        if (initials) {
            for (int i=0;i<name.size();++i) {
                const auto letter=pinyinInitials(name.mid(i,1));
                if (letter.isEmpty()) continue;
                offsets.append(i);
                text+=letter;
            }
        } else text=name;
        QList<QTextLayout::FormatRange> ranges;
        qsizetype next=0;
        for (const auto& word:words) {
            const auto pos=text.indexOf(word,next,Qt::CaseInsensitive);
            if (pos<0) { ranges.clear(); break; }
            next=pos+word.size();
            const int start=initials ? offsets.at(pos) : static_cast<int>(pos);
            const int end=initials ? offsets.at(next-1)+1 : static_cast<int>(next);
            ranges.append({start,end-start,bold});
        }
        if (!ranges.isEmpty()) return ranges;
    }
    return {};
}

QFont rowFont(QFont font,int pixels)
{
    font.setPixelSize(pixels);
    return font;
}
}

void SearchFileDelegate::populate(QListWidgetItem& row,const SearchResultItem& item,const QString& term,int number,
                                  const QString& location)
{
    const auto path=item.kind==SearchResultKind::LocalFile ? QDir::toNativeSeparators(item.payload) : item.subtitle;
    const auto size=fileSize(item.file.bytes);
    const auto modified=item.file.modified.toString("yyyy/M/d HH:mm:ss");
    const auto shortcut=number<=9 ? QStringLiteral("Alt + %1").arg(number) : QString();
    row.setData(Name,item.title);
    row.setData(Path,path);
    row.setData(Folder,item.file.folder);
    row.setData(FileSize,size);
    row.setData(Modified,modified);
    row.setData(Shortcut,shortcut);
    row.setData(Term,term);
    if (!location.isEmpty()) row.setData(Location,location);
    const auto details=(size+"  "+modified).trimmed();
    row.setToolTip(item.kind!=SearchResultKind::LocalFile ? item.payload : path+(details.isEmpty() ? QString() : "\n"+details));
    row.setData(Qt::AccessibleDescriptionRole,(details+"  "+shortcut).trimmed());
}

QIcon SearchFileDelegate::fileIcon(const QString& path,bool folder) const
{
    // Query the association without accessing the file or resolving a shortcut.
    const auto suffix=folder ? QString() : QFileInfo(path).suffix().toLower();
    const auto key=folder ? QStringLiteral("/") : "."+suffix;
    if (const auto* cached=icons_.object(key)) return *cached;
    const auto sample=(folder || suffix.isEmpty() ? QStringLiteral("item") : "item"+key).toStdWString();
    SHFILEINFOW info{};
    QIcon icon;
    if (SHGetFileInfoW(sample.c_str(),folder ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL,
                       &info,sizeof(info),SHGFI_ICON|SHGFI_LARGEICON|SHGFI_USEFILEATTRIBUTES) && info.hIcon) {
        icon=QIcon(QPixmap::fromImage(QImage::fromHICON(info.hIcon)));
        DestroyIcon(info.hIcon);
    }
    if (icon.isNull()) icon=QApplication::style()->standardIcon(folder ? QStyle::SP_DirIcon : QStyle::SP_FileIcon);
    icons_.insert(key,new QIcon(icon));
    return icon;
}

QSize SearchFileDelegate::sizeHint(const QStyleOptionViewItem& option,const QModelIndex& index) const
{
    if (!index.data(Name).isValid()) return QStyledItemDelegate::sizeHint(option,index);
    return {1,std::max(54,QFontMetrics(rowFont(option.font,16)).height()+
                          QFontMetrics(rowFont(option.font,13)).height()+10)};
}

void SearchFileDelegate::paint(QPainter* painter,const QStyleOptionViewItem& option,const QModelIndex& index) const
{
    if (!index.data(Name).isValid()) {
        QStyledItemDelegate::paint(painter,option,index);
        return;
    }
    painter->save();
    const auto rect=option.rect;
    painter->setClipRect(rect,Qt::IntersectClip);
    const bool selected=option.state.testFlag(QStyle::State_Selected);
    painter->fillRect(rect,selected ? QColor("#efefef") : QColor(Qt::white));
    const auto path=index.data(Path).toString();
    auto icon=qvariant_cast<QIcon>(index.data(Qt::DecorationRole));
    if (icon.isNull()) icon=fileIcon(path,index.data(Folder).toBool());
    icon.paint(painter,QRect(rect.left()+9,rect.top()+(rect.height()-32)/2,32,32));
    const auto titleFont=rowFont(option.font,16);
    const auto detailFont=rowFont(option.font,13);
    const auto keyFont=rowFont(option.font,11);
    const QFontMetrics detailMetrics(detailFont);
    const int titleHeight=QFontMetrics(titleFont).height();
    const int detailHeight=detailMetrics.height();
    const int top=rect.top()+(rect.height()-titleHeight-detailHeight)/2;
    QRect title(rect.left()+51,top,std::max(0,rect.width()-61),titleHeight);
    QRect detail(title.left(),top+titleHeight,title.width(),detailHeight);
    const auto right=[&](QRect& line,const QString& text,const QFont& font,int reserve) {
        if (text.isEmpty()) return false;
        const int width=QFontMetrics(font).horizontalAdvance(text)+2;
        if (line.width()<width+reserve+12) return false;
        painter->setFont(font);
        painter->setPen(font==keyFont ? QColor("#ababab") : QColor("#949494"));
        painter->drawText(line,Qt::AlignRight|Qt::AlignVCenter|Qt::TextSingleLine,text);
        line.adjust(0,0,-width-12,0);
        return true;
    };
    const auto size=index.data(FileSize).toString();
    const auto date=index.data(Modified).toString();
    const auto meta=(size+"  "+date).trimmed();
    const auto location=index.data(Location).toString();
    if (!location.isEmpty()) {
        const auto label=detailMetrics.elidedText(location,Qt::ElideMiddle,title.width()*2/5);
        right(title,label,detailFont,90);
    } else if (!right(title,meta,detailFont,160)) right(title,size,detailFont,90);
    right(detail,index.data(Shortcut).toString(),keyFont,50);
    painter->setFont(detailFont);
    painter->setPen(QColor("#909090"));
    painter->drawText(detail,Qt::AlignLeft|Qt::AlignVCenter|Qt::TextSingleLine,
                      detailMetrics.elidedText(path,Qt::ElideMiddle,detail.width()));
    const auto name=index.data(Name).toString();
    auto bold=titleFont;
    bold.setBold(true);
    const auto visible=QFontMetrics(bold).elidedText(name,Qt::ElideMiddle,title.width());
    QTextLayout layout(visible,titleFont);
    layout.setFormats(highlights(visible,index.data(Term).toString()));
    layout.beginLayout();
    const auto line=layout.createLine();
    layout.endLayout();
    painter->setClipRect(title,Qt::IntersectClip);
    painter->setPen(QColor("#151515"));
    if (line.isValid()) line.draw(painter,title.topLeft());
    painter->restore();
}
} // namespace ap
