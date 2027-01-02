#include "searchicon.h"
#include "actionadornment.h"
#include "actionicon.h"
#include "model.h"
#include <QApplication>
#include <QCache>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QStyle>
#include <QUrl>
#include <QFontMetricsF>
#include <QHash>
#include <QPainter>
#include <QRegularExpression>
#include <algorithm>
#include <windows.h>
#include <shellapi.h>

namespace ap {
QIcon searchFileTypeIcon(const QString& path,bool folder)
{
    // Query the association without accessing the file or resolving a shortcut.
    static QCache<QString,QIcon> icons(128);
    const auto suffix=folder ? QString() : QFileInfo(path).suffix().toLower();
    const auto key=folder ? QStringLiteral("/") : "."+suffix;
    if (const auto* cached=icons.object(key)) return *cached;
    const auto sample=(folder || suffix.isEmpty() ? QStringLiteral("item") : "item"+key).toStdWString();
    SHFILEINFOW info{};
    QIcon icon;
    if (SHGetFileInfoW(sample.c_str(),folder ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL,
                       &info,sizeof(info),SHGFI_ICON|SHGFI_LARGEICON|SHGFI_USEFILEATTRIBUTES) && info.hIcon) {
        icon=QIcon(QPixmap::fromImage(QImage::fromHICON(info.hIcon)));
        DestroyIcon(info.hIcon);
    }
    if (icon.isNull()) icon=QApplication::style()->standardIcon(folder ? QStyle::SP_DirIcon : QStyle::SP_FileIcon);
    icons.insert(key,new QIcon(icon));
    return icon;
}

namespace {
// Provider icon names can contain local paths. Do not pass URLs, device paths or
// network shares to file or shell APIs from a result's paint path.
QString localIconPath(QString path)
{
    if (path.isEmpty() || path.size()>32767 || path.contains(QChar::Null)) return {};
    if (path.startsWith("file:",Qt::CaseInsensitive)) {
        const QUrl url(path,QUrl::StrictMode);
        if (!url.isLocalFile() || !url.host().isEmpty()) return {};
        path=url.toLocalFile();
    }
    if (path.startsWith('%')) {
        const auto input=path.toStdWString();
        const auto size=ExpandEnvironmentStringsW(input.c_str(),nullptr,0);
        if (!size || size>32768) return {};
        std::wstring expanded(size,0);
        const auto written=ExpandEnvironmentStringsW(input.c_str(),expanded.data(),size);
        if (!written || written>size) return {};
        path=QString::fromWCharArray(expanded.c_str());
    }
    path=QDir::fromNativeSeparators(path);
    if (path.size()<3 || !path.at(0).isLetter() || path.mid(1,2)!=":/" ||
        path.indexOf(':',2)>=0 || path.contains(QChar::Null)) return {};
    const auto drive=GetDriveTypeW(path.left(3).replace('/','\\').toStdWString().c_str());
    if (drive!=DRIVE_FIXED && drive!=DRIVE_REMOVABLE && drive!=DRIVE_RAMDISK) return {};
    return QDir::cleanPath(path);
}

QIcon systemSymbol(const QString& spec)
{
    if (spec.isEmpty() || spec.contains(QChar::Null)) return {};
    static const QRegularExpression indexed(R"(^(.+\.(?:dll|exe|icl))\s*,\s*(-?\d+)$)",
                                             QRegularExpression::CaseInsensitiveOption);
    const auto index=indexed.match(spec);
    const auto path=localIconPath(index.hasMatch() ? index.captured(1) : spec);
    if (path.isEmpty()) {
        if (spec.contains('/') || spec.contains('\\') || spec.contains(':') || index.hasMatch()) return {};
        return searchFileTypeIcon(spec,false);
    }
    const QFileInfo file(path);
    if (file.isDir()) return searchFileTypeIcon(path,true);
    if (index.hasMatch()) {
        bool ok=false;
        const int number=index.captured(2).toInt(&ok);
        if (!ok || !file.isFile()) return {};
        HICON icon=nullptr;
        ExtractIconExW(QDir::toNativeSeparators(path).toStdWString().c_str(),number,&icon,nullptr,1);
        if (!icon) return {};
        const auto image=QImage::fromHICON(icon);
        DestroyIcon(icon);
        return QIcon(QPixmap::fromImage(image));
    }
    const auto suffix=file.suffix().toLower();
    if (suffix=="exe" || suffix=="lnk" || suffix=="dll" || suffix=="icl") {
        const auto icon=actionIcon(path,{});
        if (!icon.isNull()) return icon;
    }
    return searchFileTypeIcon(path,false);
}

QIcon imageSymbol(const QString& source,bool preview)
{
    const auto path=localIconPath(source);
    if (path.isEmpty()) return {};
    const QFileInfo file(path);
    if (!file.isFile()) return {};
    const auto suffix=file.suffix().toLower();
    if (suffix=="lnk" || suffix=="url" || suffix=="appref-ms" ||
        suffix=="exe" || suffix=="dll" || suffix=="icl") return {};
    if (!preview || suffix=="svg") return actionIcon(path,{});
    // Read a snapshot, not a file-backed QIcon. Rows already cache the resulting pixmap.
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const auto size=reader.size();
    if (size.isEmpty() || size.width()>16384 || size.height()>16384 ||
        qint64(size.width())*size.height()>64000000) return {};
    if (size.width()>128 || size.height()>128) {
        const auto scaled=size.scaled(128,128,Qt::KeepAspectRatio);
        reader.setScaledSize(scaled.expandedTo(QSize(1,1)));
    }
    const auto image=reader.read();
    return image.isNull() ? QIcon() : QIcon(QPixmap::fromImage(image));
}

QIcon vectorSymbol(const QString& spec,const PanelSettings& panel)
{
    const auto fields=spec.split(':');
    if (fields.size()>3) return {};
    const auto color=fields.size()==3 ? fields.at(2) : QColor(panel.iconColor).name();
    auto name=fields.at(1);
    static QCache<QString,QIcon> icons(128);
    const auto direct="fa:"+name+":"+color;
    if(const auto* cached=icons.object(direct))return *cached;
    if(validBadgeIcon(direct)){
        const auto image=badgeIcon(direct,96);
        if(!image.isNull()){
            const QIcon icon(QPixmap::fromImage(image));
            icons.insert(direct,new QIcon(icon));
            return icon;
        }
    }
    const auto style=name.section('_',0,0).toLower();
    const bool outline=style=="light" || style=="regular" || style=="thin";
    if (outline || style=="solid" || style=="brands" || style=="duotone")
        name=name.section('_',1);

    // Convert the provider's "Light_UserCircle" to the bundled FA 4 names.
    static const QRegularExpression boundary("([a-z0-9])([A-Z])");
    name=name.replace(boundary,"\\1-\\2").replace('_','-').toLower();
    static const QHash<QString,QString> aliases{
        {"pen","pencil"},{"pen-to-square","pencil-square-o"},{"file-alt","file-text"},
        {"trash-alt","trash"},{"clock","clock-o"},{"rotate-left","undo"},
        {"circle-user","user-circle"},{"square-plus","plus-square"},{"arrow-up-right-from-square","external-link"},
        {"magnifying-glass","search"},{"gear","cog"},{"xmark","times"},{"triangle-exclamation","exclamation-triangle"}
    };
    name=aliases.value(name,name);
    const auto key=[&](const QString& glyph){return "fa:"+glyph+":"+color;};
    if (outline && validBadgeIcon(key(name+"-o"))) name+="-o";
    const auto iconSpec=key(name);
    if (!validBadgeIcon(iconSpec)) return {};
    if (const auto* cached=icons.object(iconSpec)) return *cached;
    const QIcon icon(QPixmap::fromImage(badgeIcon(iconSpec,96)));
    if (!icon.isNull()) icons.insert(iconSpec,new QIcon(icon));
    return icon;
}

QIcon textSymbol(const QString& spec)
{
    static const QRegularExpression pattern(
        R"(^text:(.{1,64}):(#[0-9a-fA-F]{6})(?::([^:]{1,128}))?$)",QRegularExpression::CaseInsensitiveOption);
    const auto match=pattern.match(spec);
    if (!match.hasMatch()) return {};
    const QString text=match.captured(1);
    // Numeric references are used by symbol fonts. Never interpret the value as rich text.
    static const QRegularExpression entity(R"(&#([xX][0-9a-fA-F]+|[0-9]+);)");
    auto references=entity.globalMatch(text);
    QString decoded;
    qsizetype from=0;
    while (references.hasNext()) {
        const auto ref=references.next();
        const auto value=ref.captured(1);
        bool ok=false;
        const char32_t code=value.startsWith('x',Qt::CaseInsensitive)
            ? value.mid(1).toUInt(&ok,16) : value.toUInt(&ok);
        if (!ok || !code || code>0x10ffff || (code>=0xd800 && code<=0xdfff)) return {};
        decoded+=text.mid(from,ref.capturedStart()-from)+QString::fromUcs4(&code,1);
        from=ref.capturedEnd();
    }
    decoded+=text.mid(from);
    QFont font;
    if (match.hasCaptured(3)) font.setFamily(match.captured(3));
    font.setPixelSize(80);
    const QFontMetricsF metrics(font);
    const auto bounds=metrics.tightBoundingRect(decoded);
    if (bounds.isEmpty()) return {};
    QPixmap image(96,96);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::TextAntialiasing);
    painter.setFont(font);
    painter.setPen(QColor(match.captured(2)));
    painter.translate(48,48);
    const auto scale=std::min(88.0/bounds.width(),88.0/bounds.height());
    painter.scale(scale,scale);
    painter.drawText(-bounds.center(),decoded);
    painter.end();
    return QIcon(image);
}
} // namespace

QIcon searchSymbol(const QString& specification,const Document& document)
{
    const auto name=specification.trimmed();
    if (name.isEmpty()) return {};
    if (name.startsWith("icon:",Qt::CaseInsensitive)) return systemSymbol(name.mid(5).trimmed());
    if (name.startsWith("previmg:",Qt::CaseInsensitive)) return imageSymbol(name.mid(8).trimmed(),true);
    if (name.startsWith("url:",Qt::CaseInsensitive)) return imageSymbol(name.mid(4).trimmed(),false);
    if (name.startsWith("action:",Qt::CaseInsensitive)) {
        QString error;
        const auto id=resolveActionSelector(document,name.mid(7).trimmed(),error);
        if (id.isEmpty()) return {};
        const auto* action=findAction(document,id);
        return action ? actionIcon(action->iconFile,action->icon,document.panel.iconColor) : QIcon();
    }
    if (name.startsWith("fa:",Qt::CaseInsensitive) && name.size()<=128)
        return vectorSymbol(name,document.panel);
    if (name.startsWith("text:",Qt::CaseInsensitive)) return textSymbol(name);
    if (name.size()<=4) return actionIcon({},name);
    return {};
}
} // namespace ap
