#include "actionicon.h"
#include "actionadornment.h"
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
QImage loadActionIcon(const QString& path,QString* error)
{
    const auto fail=[&](const QString& text){if(error)*error=text;return QImage();};
    if(path.isEmpty()){if(error)error->clear();return {};}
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
