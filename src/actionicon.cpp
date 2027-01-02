#include "actionicon.h"
#include "actionadornment.h"
#include "actionstore.h"
#include "searchicon.h"
#include <QBuffer>
#include <QRegularExpression>
#include <QFile>
#include <QJsonDocument>
#include <QMimeData>
#include <QUrl>
#include <QXmlStreamReader>
#include <QFileInfo>
#include <QDir>
#include <QImageReader>
#include <QDateTime>
#include <QCache>
#include <QPainter>
#include <QSvgRenderer>
#include <algorithm>
#include <windows.h>
#include <shellapi.h>

namespace ap {
namespace {
constexpr auto PngPrefix="data:image/png;base64,";
constexpr auto SvgPrefix="data:image/svg+xml;base64,";
constexpr int SvgLimit=3*1024;
constexpr int RasterLimit=8*1024*1024;
constexpr int InlineLimit=32767;

QImage svgIcon(const QByteArray& bytes)
{
    if(bytes.isEmpty() || bytes.size()>SvgLimit)return {};
    // The clipboard format is a self-contained, static icon.
    QXmlStreamReader xml(bytes);
    int depth=0;
    while(!xml.atEnd()){
        xml.readNext();
        if(xml.isDTD() || xml.isEntityReference() || xml.isProcessingInstruction())return {};
        if(xml.isEndElement())--depth;
        if(!xml.isStartElement())continue;
        const auto name=xml.name().toString().toLower();
        if(++depth>32 || (depth==1 && name!="svg") || name=="image" || name=="use" ||
           name=="script" || name=="foreignobject" || name.startsWith("animate") ||
           name=="set" || name=="style" || name=="video" || name=="audio")return {};
        for(const auto& attr:xml.attributes()){
            const auto key=attr.name().toString().toLower();
            const auto value=attr.value().trimmed().toString().toLower();
            if(key=="href" || key.startsWith("on") || value.contains("@import"))return {};
            // Local gradient and clip references are the only supported URL targets.
            auto refs=value;
            static const QRegularExpression internal(QStringLiteral(R"(url\(\s*['"]?#[\w.:-]+['"]?\s*\))"));
            refs.remove(internal);
            if(refs.contains("url("))return {};
        }
    }
    if(xml.hasError())return {};
    QSvgRenderer renderer;
    renderer.setOptions(QtSvg::Tiny12FeaturesOnly);
    if(!renderer.load(bytes) || !renderer.isValid() || renderer.animated())return {};
    const auto bounds=renderer.viewBoxF();
    if(!bounds.isValid() || !qIsFinite(bounds.x()) || !qIsFinite(bounds.y()) ||
       !(bounds.width()>=1e-6 && bounds.width()<=1e8 && bounds.height()>=1e-6 && bounds.height()<=1e8))return {};
    const auto size=bounds.size().scaled(256,256,Qt::KeepAspectRatio).toSize().expandedTo(QSize(1,1));
    QImage image(size,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);renderer.render(&painter);
    return image;
}

bool supportedSize(const QSize& size)
{
    return !size.isEmpty() && size.width()<=16384 && size.height()<=16384 &&
           qint64(size.width())*size.height()<=64000000;
}

QImage rasterIcon(QByteArray bytes,bool embedded=false,int maxEdge=256)
{
    if(bytes.isEmpty() || bytes.size()>RasterLimit)return {};
    QBuffer buffer(&bytes);if(!buffer.open(QIODevice::ReadOnly))return {};
    QImageReader reader(&buffer);
    const auto format=reader.format().toLower();
    if(format!="png" && (embedded || (format!="jpeg" && format!="bmp" && format!="gif" && format!="ico")))return {};
    reader.setAutoTransform(true);
    const auto size=reader.size();
    if(!supportedSize(size) || (embedded && (size.width()>256 || size.height()>256)))return {};
    if(size.width()>maxEdge || size.height()>maxEdge)
        reader.setScaledSize(size.scaled(maxEdge,maxEdge,Qt::KeepAspectRatio).expandedTo(QSize(1,1)));
    return reader.read();
}

QImage unpackIcon(const QString& path)
{
    if(path.size()>InlineLimit)return {};
    const bool svg=path.startsWith(SvgPrefix);
    const auto bytes=QByteArray::fromBase64(path.section(',',1).toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
    return svg?svgIcon(bytes):rasterIcon(bytes,true);
}

bool hasPixels(const QImage& image)
{
    if(image.isNull())return false;
    if(!image.hasAlphaChannel())return true;
    for(int y=0;y<image.height();++y)
        for(int x=0;x<image.width();++x)
            if(qAlpha(image.pixel(x,y))>0)return true;
    return false;
}

QString packBitmap(const QImage& image)
{
    if(!supportedSize(image.size()))return {};
    auto clean=image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if(clean.width()>256 || clean.height()>256)
        clean=clean.scaled(clean.size().scaled(256,256,Qt::KeepAspectRatio).expandedTo(QSize(1,1)),
                           Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    if(!hasPixels(clean))return {};
    for(const int edge:{256,192,128,96,72,64}){
        const auto size=clean.size().boundedTo(QSize(edge,edge));
        const auto target=clean.size().scaled(size,Qt::KeepAspectRatio).expandedTo(QSize(1,1));
        QImage pixels(target,QImage::Format_ARGB32_Premultiplied);
        pixels.fill(Qt::transparent);
        {
            QPainter painter(&pixels);painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.drawImage(pixels.rect(),clean);
        }
        QByteArray bytes;
        QBuffer out(&bytes);out.open(QIODevice::WriteOnly);
        if(!pixels.save(&out,"PNG"))return {};
        const auto path=QString::fromLatin1(PngPrefix)+QString::fromLatin1(bytes.toBase64());
        if(path.size()<=InlineLimit)return path;
    }
    return {};
}

QString fileIconPath(const QMimeData* mime)
{
    if(!mime || !mime->hasUrls())return {};
    const auto urls=mime->urls();
    if(urls.size()!=1 || !urls.first().isLocalFile() || !urls.first().host().isEmpty())return {};
    const auto path=QDir::fromNativeSeparators(urls.first().toLocalFile());
    if(!QDir::isAbsolutePath(path) || path.startsWith("//"))return {};
    const auto suffix=QFileInfo(path).suffix().toLower();
    static const QStringList images{"png","svg","jpeg","jpg","gif","bmp","ico"};
    return images.contains(suffix)?path:QString();
}
} // namespace

bool embeddedActionIcon(const QString& path)
{
    return path.startsWith(PngPrefix) || path.startsWith(SvgPrefix);
}

QString packIconBitmap(const QImage& image)
{
    return packBitmap(image);
}

bool croppableIcon(const QString& path)
{
    if(path.startsWith(PngPrefix))return true;
    if(path.isEmpty() || embeddedActionIcon(path))return false;
    static const QStringList images{"png","jpg","jpeg","bmp","gif","ico"};
    return images.contains(QFileInfo(path).suffix().toLower());
}

QImage cropIconSource(const QString& path)
{
    if(!croppableIcon(path))return {};
    if(path.startsWith(PngPrefix))return loadActionIcon(path);
    const QFileInfo info(path);
    if(!info.isFile() || info.size()>RasterLimit)return {};
    QFile input(path);
    if(!input.open(QIODevice::ReadOnly))return {};
    const auto bytes=input.read(RasterLimit+1);
    return input.error()==QFileDevice::NoError?rasterIcon(bytes,false,2048):QImage();
}

bool canPasteActionIcon(const QMimeData* mime)
{
    if(!mime)return false;
    if(mime->hasUrls() && mime->urls().size()!=1)return false;
    return mime->hasImage() || mime->hasFormat("image/svg+xml") ||
           mime->hasFormat("image/png") || !fileIconPath(mime).isEmpty();
}

QString pastedActionIcon(const QMimeData* mime,QString& error)
{
    error.clear();
    const auto fail=[&](const QString& reason){error=reason;return QString();};
    if(!canPasteActionIcon(mime))return fail(QStringLiteral("请先复制图片或一个本地图标文件。"));
    const auto path=fileIconPath(mime);
    QByteArray bytes;
    bool svg=false;
    if(!path.isEmpty()){
        svg=path.endsWith(".svg",Qt::CaseInsensitive);
        QFile file(path);
        if(!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly))
            return fail(QStringLiteral("无法读取复制的图标文件。"));
        bytes=file.read((svg?SvgLimit:RasterLimit)+1);
        if(bytes.isEmpty() || file.error()!=QFileDevice::NoError)return fail(QStringLiteral("图标文件为空或读取失败。"));
    }else if(mime->hasFormat("image/svg+xml")){
        bytes=mime->data("image/svg+xml");svg=true;
    }else if(mime->hasFormat("image/png")){
        bytes=mime->data("image/png");
    }
    if(svg){
        if(bytes.size()>SvgLimit)return fail(QStringLiteral("SVG 图标请限制在 3 KB 以内。"));
        if(!hasPixels(svgIcon(bytes)))return fail(QStringLiteral("请选择有可见内容的独立静态 SVG 图标。"));
        return QString::fromLatin1(SvgPrefix)+QString::fromLatin1(bytes.toBase64());
    }
    if(bytes.size()>RasterLimit)return fail(QStringLiteral("图标图片超过 8 MB。"));
    const auto image=bytes.isEmpty()?qvariant_cast<QImage>(mime->imageData()):rasterIcon(bytes);
    const auto result=packBitmap(image);
    if(result.isEmpty())return fail(QStringLiteral("图像格式、尺寸无效或没有可见内容。"));
    return result;
}

QString fileActionIcon(const QString& value,bool folder,QString& error)
{
    error.clear();
    const auto path=QDir::fromNativeSeparators(value.trimmed());
    if(path.isEmpty() || path.contains(QChar::Null) || path.startsWith("//") || !QDir::isAbsolutePath(path)){
        error=QStringLiteral("请选择本地文件或文件夹。");
        return {};
    }
    const QFileInfo file(path);
    if(folder?!file.isDir():!file.isFile()){
        error=folder?QStringLiteral("文件夹已不存在。"):QStringLiteral("文件已不存在。");
        return {};
    }
    QImage image;
    const auto suffix=file.suffix().toLower();
    static const QStringList ownIcon{"exe","dll","icl","lnk","url","appref-ms","ico"};
    if(!folder && ownIcon.contains(suffix))image=loadActionIcon(file.absoluteFilePath());
    if(image.isNull())image=searchFileTypeIcon(file.absoluteFilePath(),folder).pixmap(48,48).toImage();
    const auto packed=packBitmap(image);
    if(packed.isEmpty())error=QStringLiteral("没有可用的系统图标，已保留原图标。");
    return packed;
}

QString programActionIcon(const QString& path,QString& error)
{
    const QFileInfo file(path);
    static const QStringList programs{"exe","lnk","url","appref-ms"};
    if(file.isFile() && programs.contains(file.suffix().toLower())){
        error.clear();
        return file.absoluteFilePath();
    }
    return fileActionIcon(path,file.isDir(),error);
}

bool fitsActionIcon(const Document& document,const QString& actionId,const QString& path,QString& error)
{
    auto candidate=document;
    for(auto& action:candidate.actions)if(action.id==actionId){
        action.iconFile=path;
        if(QJsonDocument(serialize(candidate)).toJson(QJsonDocument::Indented).size()>ActionStore::MaxBytes){
            error=QStringLiteral("更换图标后配置将超过 8 MB，已保留原图标。");
            return false;
        }
        error.clear();
        return true;
    }
    error=QStringLiteral("目标动作已更改，请重新打开。");
    return false;
}

QImage loadActionIcon(const QString& path,QString* error)
{
    const auto fail=[&](const QString& text){if(error)*error=text;return QImage();};
    if(path.isEmpty()){if(error)error->clear();return {};}
    if(embeddedActionIcon(path)){
        if(error)error->clear();
        static QCache<QString,QImage> embedded(8*1024);
        if(const auto* cached=embedded.object(path))return *cached;
        const auto image=unpackIcon(path);
        if(!hasPixels(image))return fail(QStringLiteral("嵌入的图标无效。"));
        embedded.insert(path,new QImage(image),qMax(1,int((image.sizeInBytes()+path.size()*2)/1024)));
        return image;
    }
    const QFileInfo file(path);
    if(!file.isFile())return fail(QStringLiteral("图标文件不存在。"));
    static QCache<QString,QImage> cache(16*1024);
    const auto key=file.absoluteFilePath()+QChar(0)+QString::number(file.size())+QChar(0)+QString::number(file.lastModified().toMSecsSinceEpoch());
    if(const auto* cached=cache.object(key)){if(error)error->clear();return *cached;}
    const auto success=[&](const QImage& image){if(error)error->clear();cache.insert(key,new QImage(image),std::max(1,int(image.sizeInBytes()/1024)));return image;};
    const auto suffix=file.suffix().toLower();
    if(suffix=="lnk"||suffix=="url"||suffix=="appref-ms"){
        SHFILEINFOW shell{};
        const auto native=QDir::toNativeSeparators(file.absoluteFilePath()).toStdWString();
        if(!SHGetFileInfoW(native.c_str(),0,&shell,sizeof(shell),SHGFI_ICON|SHGFI_LARGEICON)||!shell.hIcon)
            return fail(QStringLiteral("无法读取启动项图标。"));
        const auto image=QImage::fromHICON(shell.hIcon);
        DestroyIcon(shell.hIcon);
        if(image.isNull())return fail(QStringLiteral("启动项图标无效。"));
        return success(image);
    }
    if(suffix=="exe"||suffix=="dll"||suffix=="icl"){
        const auto native=file.absoluteFilePath().toStdWString();HICON large=nullptr,small=nullptr;
        ExtractIconExW(native.c_str(),0,&large,&small,1);
        QImage result;if(large||small)result=QImage::fromHICON(large?large:small);
        if(large)DestroyIcon(large);if(small)DestroyIcon(small);
        if(result.isNull())return fail(QStringLiteral("文件中没有可读取的图标。"));
        return success(result);
    }
    if(file.size()>8*1024*1024)return fail(QStringLiteral("图标图片超过 8 MB。"));
    if(suffix=="svg"){
        QSvgRenderer renderer(file.absoluteFilePath());if(!renderer.isValid())return fail(QStringLiteral("SVG 图标格式无效。"));
        auto size=renderer.defaultSize();if(size.isEmpty())size=QSize(256,256);size.scale(256,256,Qt::KeepAspectRatio);
        QImage result(size,QImage::Format_ARGB32_Premultiplied);result.fill(Qt::transparent);QPainter painter(&result);renderer.render(&painter);painter.end();return success(result);
    }
    QImageReader reader(file.absoluteFilePath());reader.setAutoTransform(true);const auto size=reader.size();
    if(!size.isValid()||size.width()>16384||size.height()>16384||qint64(size.width())*size.height()>64000000)
        return fail(QStringLiteral("图标图片格式或尺寸无效。"));
    if(size.width()>256||size.height()>256)reader.setScaledSize(size.scaled(256,256,Qt::KeepAspectRatio));
    auto result=reader.read();if(result.isNull())return fail(QStringLiteral("读取图标失败：%1").arg(reader.errorString()));
    return success(result);
}
bool isVectorIcon(const QString& symbol)
{
    return symbol.startsWith("fa:",Qt::CaseInsensitive);
}

QImage actionImage(const QString& path,const QString& symbol,const QString& defaultColor,QString* error)
{
    auto image=loadActionIcon(path,error);
    if(!image.isNull() || !isVectorIcon(symbol))return image;
    const bool follows=symbol.count(':')==1;
    const auto color=follows?QColor(defaultColor):QColor(symbol.section(':',2,2));
    const auto spec=symbol.size()<=128 && color.isValid() ?
        "fa:"+symbol.mid(3)+(follows?":"+color.name():QString()) : QString();
    const bool known=!spec.isEmpty() && validBadgeIcon(spec);
    if(!known && error && error->isEmpty())*error=QStringLiteral("图标名称或颜色无效，请重新选择。");
    const auto source=known?spec:QStringLiteral("fa:Solid_CircleQuestion:#808080");
    const int alpha=known && follows?color.alpha():255;
    const auto key=source+":"+QString::number(alpha);
    static QCache<QString,QImage> cache(384);
    if(const auto* cached=cache.object(key))return *cached;
    image=badgeIcon(source,96);
    if(!image.isNull() && alpha!=255){
        QPainter tint(&image);
        tint.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        tint.fillRect(image.rect(),QColor(0,0,0,alpha));
    }
    if(!image.isNull())cache.insert(key,new QImage(image));
    return image;
}

QIcon actionIcon(const QString& path,const QString& symbol,const QString& defaultColor)
{
    auto image=actionImage(path,symbol,defaultColor);
    if(image.isNull()&&!symbol.isEmpty()&&!isVectorIcon(symbol)){
        image=QImage(40,40,QImage::Format_ARGB32_Premultiplied);image.fill(Qt::transparent);
        QPainter painter(&image);painter.setPen(QColor(defaultColor));painter.setFont(QFont("Segoe UI Symbol",23));
        painter.drawText(image.rect(),Qt::AlignCenter,symbol);
    }
    return QIcon(QPixmap::fromImage(image));
}
}
