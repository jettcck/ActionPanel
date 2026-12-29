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
    Name = SearchFileDelegate::NameRole, Path, Folder, FileSize, Modified, Shortcut, Term, Location, SourceLabel, BrowserRow, BrowserFolder, BrowserUrl, RealtimeRow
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
    QList<QTextLayout::FormatRange> ranges;
    qsizetype next=0;
    for (const auto& word:words) {
        const auto span=matchPinyin(name,word,next);
        if (!span) return {};
        ranges.append({int(span.start),int(span.end-span.start),bold});
        next=span.end;
    }
    return ranges;
}

// Browser terms can match different fields. Only emphasize text visible
// in this field, and never transliterate the URL in the second line.
QList<QTextLayout::FormatRange> browserHighlights(const QString& value,const QString& query,bool detail)
{
    QList<QTextLayout::FormatRange> ranges;
    const auto split=detail ? value.lastIndexOf(QStringLiteral("  ·  ")) : value.size();
    const auto words=query.split(' ',Qt::SkipEmptyParts);
    for (const auto& word:words) {
        const auto pos=value.indexOf(word,0,Qt::CaseInsensitive);
        if (pos>=0) {
            QTextCharFormat bold;
            bold.setFontWeight(QFont::Bold);
            ranges.append({int(pos),int(word.size()),bold});
        } else if (split>0) {
            ranges.append(highlights(value.left(split),word));
        }
    }
    return ranges;
}

// Obtain only a copy of a window-owned icon. An unresponsive application
// must not block a search indefinitely or contribute a stale handle.
QImage windowImage(const SearchResultItem& item)
{
    const auto hwnd=reinterpret_cast<HWND>(item.window);
    DWORD pid=0;
    if (!hwnd || !GetWindowThreadProcessId(hwnd,&pid) || pid!=item.processId) return {};
    DWORD_PTR handle=0;
    if (!SendMessageTimeoutW(hwnd,WM_GETICON,ICON_BIG,0,
                             SMTO_ABORTIFHUNG|SMTO_BLOCK|SMTO_ERRORONEXIT,20,&handle))
        handle=0;
    if (!handle) handle=GetClassLongPtrW(hwnd,GCLP_HICON);
    if (!handle) handle=GetClassLongPtrW(hwnd,GCLP_HICONSM);
    if (!handle || !GetWindowThreadProcessId(hwnd,&pid) || pid!=item.processId) return {};
    const auto copy=CopyIcon(reinterpret_cast<HICON>(handle));
    if (!copy) return {};
    const auto image=QImage::fromHICON(copy);
    DestroyIcon(copy);
    return image;
}

QIcon windowIcon(const SearchResultItem& item)
{
    const auto app=windowImage(item);
    QPixmap canvas(96,96);
    canvas.fill(Qt::transparent);
    QPainter p(&canvas);
    p.scale(3,3);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const auto drawWindow=[&](QRectF box,QColor accent) {
        p.setPen(Qt::NoPen);
        p.setBrush(accent);
        p.drawRoundedRect(box,1,1);
        p.fillRect(box.adjusted(0.8,box.height()*0.29,-0.8,-0.8),Qt::white);
        const qreal r=box.height()*0.055;
        p.setBrush(Qt::white);
        for (int i=1;i<=3;++i) p.drawEllipse(QPointF(box.left()+r*3*i,box.top()+r*2.7),r,r);
    };
    if (app.isNull()) drawWindow({1,4,29,23},QColor("#607c98"));
    else p.drawImage(QRectF(0,0,31,31),app);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawRoundedRect(QRectF(18,19,14,13),3,3);
    drawWindow({20,21,10,9},QColor("#1687ef"));
    p.end();
    return QIcon(canvas);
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
    if (item.kind==SearchResultKind::Realtime) {
        row.setData(RealtimeRow,true);
        row.setData(Path,item.subtitle.simplified());
        QStringList lines{item.title};
        if (!item.subtitle.isEmpty()) lines.append(item.subtitle);
        row.setToolTip("<qt>"+lines.join('\n').toHtmlEscaped().replace("\n","<br>")+"</qt>");
        row.setData(Qt::AccessibleTextRole,item.title);
        row.setData(Qt::AccessibleDescriptionRole,(item.badge+"  "+item.subtitle+"  "+shortcut).simplified());
        return;
    }
    if (item.kind==SearchResultKind::BrowserTab || item.kind==SearchResultKind::BrowserHistory ||
        item.kind==SearchResultKind::Bookmark) {
        const auto browser=item.badge=="Edge" ? QStringLiteral("msedge") : item.badge.toLower();
        row.setData(BrowserRow,true);
        row.setData(SourceLabel,browser);
        auto detail=item.payload;
        if (!item.bookmarkFolder.isEmpty()) detail=item.bookmarkFolder+QStringLiteral("  ·  ")+detail;
        row.setData(Path,detail);
        row.setData(BrowserUrl,item.payload);
        if (!item.bookmarkFolder.isEmpty()) row.setData(BrowserFolder,item.bookmarkFolder);
        auto info=item.browserGroup()+"  "+item.badge;
        if (item.kind==SearchResultKind::Bookmark)
            info+=item.browserHit.peer>0 ? QStringLiteral(" · 浏览器扩展") : QStringLiteral(" · 本地文件");
        if (item.kind==SearchResultKind::BrowserHistory && item.browserHit.lastVisitMs>0) {
            const auto stamp=QDateTime::fromMSecsSinceEpoch(item.browserHit.lastVisitMs)
                .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
            row.setData(Modified,stamp);
            info+=QStringLiteral("  最近访问 ")+stamp;
        }
        info+="  "+detail;
        row.setToolTip("<qt>"+item.title.toHtmlEscaped()+"<br>"+info.toHtmlEscaped()+"</qt>");
        row.setData(Qt::AccessibleDescriptionRole,(info+"  "+shortcut).trimmed());
        return;
    }
    if (item.kind==SearchResultKind::OpenWindow) {
        row.setIcon(windowIcon(item));
        row.setData(SourceLabel,QStringLiteral("窗口"));
        const auto info=item.badge+"  "+item.subtitle;
        row.setToolTip("<qt>"+item.title.toHtmlEscaped()+"<br>"+info.toHtmlEscaped()+"</qt>");
        row.setData(Qt::AccessibleDescriptionRole,(info+"  "+shortcut).trimmed());
        return;
    }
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
    const auto term=index.data(Term).toString();
    const bool browser=index.data(BrowserRow).toBool();
    auto icon=qvariant_cast<QIcon>(index.data(Qt::DecorationRole));
    if (icon.isNull()) icon=fileIcon(path,index.data(Folder).toBool());
    icon.paint(painter,QRect(rect.left()+9,rect.top()+(rect.height()-32)/2,32,32));
    auto titleFont=rowFont(option.font,16);
    if (selected && index.data(RealtimeRow).toBool()) titleFont.setBold(true);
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
    const int labelSize=browser ? 13 : 12;
    const auto label=QFontMetrics(rowFont(option.font,labelSize)).elidedText(
        index.data(SourceLabel).toString(),Qt::ElideRight,qMax(0,detail.width()/3));
    if (!label.isEmpty() && detail.width()>QFontMetrics(rowFont(option.font,labelSize)).horizontalAdvance(label)+56) {
        const auto font=rowFont(option.font,labelSize);
        const int width=QFontMetrics(font).horizontalAdvance(label)+8;
        const QRect chip(detail.left(),detail.top(),width,detail.height());
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(selected ? "#dfdfdf" : "#ededed"));
        painter->drawRoundedRect(chip,3,3);
        painter->setFont(font);
        painter->setPen(QColor("#424242"));
        painter->drawText(chip,Qt::AlignCenter,label);
        painter->restore();
        detail.adjust(width+3,0,0,0);
    }
    painter->setPen(QColor("#909090"));
    if (label.isEmpty()) {
        painter->drawText(detail,Qt::AlignLeft|Qt::AlignVCenter|Qt::TextSingleLine,
                          detailMetrics.elidedText(path,Qt::ElideMiddle,detail.width()));
    } else {
        auto strong=detailFont;
        strong.setBold(true);
        const QFontMetrics metrics(strong);
        QString visibleDetail;
        const auto folder=index.data(BrowserFolder).toString();
        if (browser && !folder.isEmpty() && metrics.horizontalAdvance(path)>detail.width()) {
            // Give the URL its own width budget so an elided folder never
            // consumes the hostname. The unabridged value stays in the model.
            const auto separator=QStringLiteral("  ·  ");
            const int room=detail.width();
            const int folderWidth=qMin(room/3,room-metrics.horizontalAdvance(separator)-170);
            if (folderWidth>=50)
                visibleDetail=metrics.elidedText(folder,Qt::ElideMiddle,folderWidth)+separator;
            const int urlWidth=qMax(0,room-metrics.horizontalAdvance(visibleDetail));
            visibleDetail+=metrics.elidedText(index.data(BrowserUrl).toString(),Qt::ElideRight,urlWidth);
        } else {
            visibleDetail=metrics.elidedText(path,browser ? Qt::ElideRight : Qt::ElideMiddle,detail.width());
        }
        QTextLayout detailText(visibleDetail,detailFont);
        detailText.setFormats(browser ? browserHighlights(visibleDetail,term,true) : highlights(visibleDetail,term));
        detailText.beginLayout();
        const auto detailLine=detailText.createLine();
        detailText.endLayout();
        painter->save();
        painter->setClipRect(detail,Qt::IntersectClip);
        if (detailLine.isValid()) detailLine.draw(painter,detail.topLeft());
        painter->restore();
    }
    const auto name=index.data(Name).toString();
    auto bold=titleFont;
    bold.setBold(true);
    const auto visible=QFontMetrics(bold).elidedText(name,Qt::ElideMiddle,title.width());
    QTextLayout layout(visible,titleFont);
    layout.setFormats(browser ? browserHighlights(visible,term,false) : highlights(visible,term));
    layout.beginLayout();
    const auto line=layout.createLine();
    layout.endLayout();
    painter->setClipRect(title,Qt::IntersectClip);
    painter->setPen(QColor("#151515"));
    if (line.isValid()) line.draw(painter,title.topLeft());
    painter->restore();
}
} // namespace ap
