#include "datamodules.h"
#include "utilitymodules.h"
#include "explorerselection.h"
#include "systemmodules.h"
#include "networkmodules.h"
#include "visionmodules.h"
#include "hostmodules.h"
#include "uiamodules.h"
#include "datetimevalue.h"
#include "inputrecord.h"
#include "variablestate.h"
#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QColor>
#include <QCollator>
#include <QCryptographicHash>
#include <QCursor>
#include <QDataStream>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFileDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>
#include <QGuiApplication>
#include <QImageReader>
#include <QJsonDocument>
#include <QMimeData>
#include <QMimeDatabase>
#include <QPixmap>
#include <QPainter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QUuid>
#include <QScreen>
#include <QStringDecoder>
#include <QStringEncoder>
#include <QTextDocumentFragment>
#include <QUrl>
#include <QUrlQuery>
#include <QTimeZone>
#include <QTimer>
#include <QVariantMap>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>
#include <windows.h>
#include <roapi.h>
#include <winrt/Windows.ApplicationModel.DataTransfer.h>
#include <winrt/base.h>
#include <tlhelp32.h>
#include <comdef.h>
#include <exdisp.h>
#include <shldisp.h>
#include <oleauto.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <servprov.h>
#include <wrl/client.h>

namespace ap {
namespace {
using Kind=ModuleFieldKind;

QString filePickerOperation(const Step& step)
{
    return step.parameters.value("operation",step.parameters.value("multiple","false")=="true"?QStringLiteral("openMultiple"):QStringLiteral("open"));
}

bool filePickerFilters(const QString& source,QStringList& filters,QString& error)
{
    filters.clear();if(source.trimmed().isEmpty())return true;
    if(!source.contains('|')){filters=source.split(";;",Qt::SkipEmptyParts);return true;}
    const auto parts=source.split('|');
    if(parts.size()%2!=0){error=QStringLiteral("文件筛选器需要成对的标题和扩展名。" );return false;}
    for(qsizetype i=0;i<parts.size();i+=2){
        const auto label=parts[i].trimmed();const auto patterns=parts[i+1].split(QRegularExpression("[;\\s]+"),Qt::SkipEmptyParts);
        if(label.isEmpty()||patterns.isEmpty()){error=QStringLiteral("文件筛选器标题和扩展名不能为空。" );return false;}
        const auto joined=patterns.join(' ');
        filters.append(label.endsWith(')')?label:QStringLiteral("%1 (%2)").arg(label,joined));
        // Use the extension field even when the label already contains a pattern.
        if(label.endsWith(')')){
            const auto at=label.lastIndexOf('(');
            filters.last()=QStringLiteral("%1 (%2)").arg(at>=0?label.left(at).trimmed():label,joined);
        }
    }
    return true;
}

QString zipToolPath()
{
    const auto configured=qEnvironmentVariable("ACTIONPANEL_7Z").trimmed();
    if(!configured.isEmpty()&&QFileInfo::exists(configured))return configured;
    const auto found=QStandardPaths::findExecutable(QStringLiteral("7z.exe"));
    if(!found.isEmpty())return found;
    const auto programFiles=qEnvironmentVariable("ProgramW6432").isEmpty()?qEnvironmentVariable("ProgramFiles"):qEnvironmentVariable("ProgramW6432");
    const auto candidate=QDir(programFiles).filePath(QStringLiteral("7-Zip/7z.exe"));
    return QFileInfo::exists(candidate)?candidate:QString();
}

bool runZipProcess(const QString& program,const QStringList& arguments,const std::function<bool()>& cancelled,QString& output)
{
    if(cancelled&&cancelled()){output=QStringLiteral("操作已取消。");return false;}
    QProcess process;process.setProgram(program);process.setArguments(arguments);process.setProcessChannelMode(QProcess::MergedChannels);
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args){args->flags|=CREATE_NO_WINDOW;});
    process.start();
    if(!process.waitForStarted(3000)){output=process.errorString();return false;}
    while(!process.waitForFinished(50)){
        if(cancelled&&cancelled()){process.kill();process.waitForFinished(1000);output=QStringLiteral("操作已取消。");return false;}
    }
    output=QString::fromLocal8Bit(process.readAll());
    return process.exitStatus()==QProcess::NormalExit&&process.exitCode()==0;
}

bool setZipComment(const QString& path,const QByteArray& comment,QString& error)
{
    if(comment.size()>65535){error=QStringLiteral("Zip 备注超过 65535 字节。");return false;}
    QFile file(path);
    if(!file.open(QIODevice::ReadWrite)){error=file.errorString();return false;}
    QByteArray bytes=file.readAll();
    const QByteArray signature("PK\x05\x06",4);
    const qsizetype position=bytes.lastIndexOf(signature);
    if(position<0||position+22>bytes.size()){error=QStringLiteral("Zip 文件缺少结束记录。");return false;}
    const quint16 oldLength=static_cast<quint16>(static_cast<quint8>(bytes[position+20])
        |(static_cast<quint16>(static_cast<quint8>(bytes[position+21]))<<8));
    if(position+22+oldLength>bytes.size()){error=QStringLiteral("Zip 结束记录无效。");return false;}
    QByteArray output=bytes.left(position+22);
    output[position+20]=static_cast<char>(comment.size()&0xff);
    output[position+21]=static_cast<char>((comment.size()>>8)&0xff);
    output.append(comment);
    if(!file.resize(output.size())||!file.seek(0)||file.write(output)!=output.size()){error=file.errorString();return false;}
    return file.flush();
}

QImage captureDesktopRect(const QRect& rect)
{
    if(rect.width()<=0||rect.height()<=0)return {};
    const HDC desktop=GetDC(nullptr);if(!desktop)return {};
    const HDC memory=CreateCompatibleDC(desktop);if(!memory){ReleaseDC(nullptr,desktop);return {};}
    const HBITMAP bitmap=CreateCompatibleBitmap(desktop,rect.width(),rect.height());
    if(!bitmap){DeleteDC(memory);ReleaseDC(nullptr,desktop);return {};}
    const HGDIOBJ previous=SelectObject(memory,bitmap);
    const BOOL copied=BitBlt(memory,0,0,rect.width(),rect.height(),desktop,rect.left(),rect.top(),SRCCOPY|CAPTUREBLT);
    QImage image;
    if(copied){
        image=QImage(rect.size(),QImage::Format_ARGB32);
        BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=rect.width();info.bmiHeader.biHeight=-rect.height();
        info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
        if(GetDIBits(memory,bitmap,0,static_cast<UINT>(rect.height()),image.bits(),&info,DIB_RGB_COLORS)!=static_cast<int>(rect.height()))image={};
        else for(int y=0;y<image.height();++y){auto* pixels=reinterpret_cast<QRgb*>(image.scanLine(y));for(int x=0;x<image.width();++x)pixels[x]|=0xff000000u;}
    }
    SelectObject(memory,previous);DeleteObject(bitmap);DeleteDC(memory);ReleaseDC(nullptr,desktop);return image;
}
QImage gaussianBlurImage(const QImage& source,int radius)
{
    if(radius<=0||source.isNull())return source;
    radius=std::min(radius,50);
    const double sigma=std::max(0.5,radius/3.0);
    QVector<double> kernel(2*radius+1);double total=0;
    for(int i=-radius;i<=radius;++i){const double weight=std::exp(-(i*i)/(2*sigma*sigma));kernel[i+radius]=weight;total+=weight;}
    for(auto& weight:kernel)weight/=total;
    QImage horizontal(source.size(),QImage::Format_ARGB32);horizontal.fill(Qt::transparent);
    for(int y=0;y<source.height();++y)for(int x=0;x<source.width();++x){
        double red=0,green=0,blue=0,alpha=0;
        for(int offset=-radius;offset<=radius;++offset){
            const int sampleX=qBound(0,x+offset,source.width()-1);const auto color=source.pixelColor(sampleX,y);
            const double weight=kernel[offset+radius];red+=color.red()*weight;green+=color.green()*weight;blue+=color.blue()*weight;alpha+=color.alpha()*weight;
        }
        horizontal.setPixelColor(x,y,QColor(qBound(0,qRound(red),255),qBound(0,qRound(green),255),qBound(0,qRound(blue),255),qBound(0,qRound(alpha),255)));
    }
    QImage result(source.size(),QImage::Format_ARGB32);result.fill(Qt::transparent);
    for(int y=0;y<source.height();++y)for(int x=0;x<source.width();++x){
        double red=0,green=0,blue=0,alpha=0;
        for(int offset=-radius;offset<=radius;++offset){
            const int sampleY=qBound(0,y+offset,source.height()-1);const auto color=horizontal.pixelColor(x,sampleY);
            const double weight=kernel[offset+radius];red+=color.red()*weight;green+=color.green()*weight;blue+=color.blue()*weight;alpha+=color.alpha()*weight;
        }
        result.setPixelColor(x,y,QColor(qBound(0,qRound(red),255),qBound(0,qRound(green),255),qBound(0,qRound(blue),255),qBound(0,qRound(alpha),255)));
    }
    return result;
}
QImage gaussianSharpenImage(const QImage& source,int radius)
{
    const auto blurred=gaussianBlurImage(source,radius);QImage result(source.size(),QImage::Format_ARGB32);
    for(int y=0;y<source.height();++y)for(int x=0;x<source.width();++x){
        const auto original=source.pixelColor(x,y);const auto smooth=blurred.pixelColor(x,y);
        result.setPixelColor(x,y,QColor(qBound(0,original.red()+(original.red()-smooth.red()),255),
            qBound(0,original.green()+(original.green()-smooth.green()),255),
            qBound(0,original.blue()+(original.blue()-smooth.blue()),255),original.alpha()));
    }
    return result;
}
QImage vignetteImage(const QImage& source,const QColor& baseColor)
{
    if(!baseColor.isValid())return {};
    QImage result=source.convertToFormat(QImage::Format_ARGB32);
    const double centerX=(result.width()-1)/2.0,centerY=(result.height()-1)/2.0;
    const double maxDistance=std::max(1.0,std::sqrt(centerX*centerX+centerY*centerY));
    const double strength=baseColor.alpha()/255.0;
    for(int y=0;y<result.height();++y)for(int x=0;x<result.width();++x){
        const double distance=std::sqrt((x-centerX)*(x-centerX)+(y-centerY)*(y-centerY))/maxDistance;
        const double factor=qBound(0.0,distance*distance*strength,1.0);const auto color=result.pixelColor(x,y);
        result.setPixelColor(x,y,QColor(qRound(color.red()*(1-factor)+baseColor.red()*factor),
            qRound(color.green()*(1-factor)+baseColor.green()*factor),qRound(color.blue()*(1-factor)+baseColor.blue()*factor),color.alpha()));
    }
    return result;
}
QPoint imagePoint(const QString& text,bool* ok=nullptr)
{
    const auto parts=text.split(QRegularExpression(QStringLiteral("[,;，； ]+")),Qt::SkipEmptyParts);
    bool valid=parts.size()==2;int x=0,y=0;bool xOk=false,yOk=false;
    if(valid){x=parts[0].toInt(&xOk);y=parts[1].toInt(&yOk);valid=xOk&&yOk;}
    if(ok)*ok=valid;
    return valid?QPoint(x,y):QPoint();
}
QImage roundedCornersImage(const QImage& source,int radius,const std::array<bool,4>& corners)
{
    QImage result=source.convertToFormat(QImage::Format_ARGB32);
    const int r=qBound(0,std::min(radius,std::min(result.width(),result.height())/2),std::min(result.width(),result.height())/2);
    if(r==0)return result;
    for(int y=0;y<result.height();++y)for(int x=0;x<result.width();++x){
        bool outside=false;
        if(corners[0]&&x<r&&y<r){const int dx=r-1-x,dy=r-1-y;outside=dx*dx+dy*dy>=r*r;}
        if(corners[1]&&x>=result.width()-r&&y<r){const int dx=x-(result.width()-r),dy=r-1-y;outside=dx*dx+dy*dy>=r*r;}
        if(corners[2]&&x>=result.width()-r&&y>=result.height()-r){const int dx=x-(result.width()-r),dy=y-(result.height()-r);outside=dx*dx+dy*dy>=r*r;}
        if(corners[3]&&x<r&&y>=result.height()-r){const int dx=r-1-x,dy=y-(result.height()-r);outside=dx*dx+dy*dy>=r*r;}
        if(outside){auto color=result.pixelColor(x,y);color.setAlpha(0);result.setPixelColor(x,y,color);}
    }
    return result;
}
QImage replaceColorImage(const QImage& source,const QColor& from,const QColor& to,int tolerance)
{
    QImage result=source.convertToFormat(QImage::Format_ARGB32);
    for(int y=0;y<result.height();++y)for(int x=0;x<result.width();++x){
        auto color=result.pixelColor(x,y);
        if(std::max({std::abs(color.red()-from.red()),std::abs(color.green()-from.green()),std::abs(color.blue()-from.blue())})<=tolerance){
            color.setRed(to.red());color.setGreen(to.green());color.setBlue(to.blue());
            if(to.alpha()!=255)color.setAlpha(to.alpha());
            result.setPixelColor(x,y,color);
        }
    }
    return result;
}
QImage tintImage(const QImage& source,const QColor& tint)
{
    QImage result=source.convertToFormat(QImage::Format_ARGB32);
    for(int y=0;y<result.height();++y)for(int x=0;x<result.width();++x){
        auto color=result.pixelColor(x,y);const int gray=qGray(color.rgb());
        color.setRgb(qBound(0,qRound(gray*tint.red()/255.0),255),qBound(0,qRound(gray*tint.green()/255.0),255),
            qBound(0,qRound(gray*tint.blue()/255.0),255),color.alpha());result.setPixelColor(x,y,color);
    }
    return result;
}
QImage detectEdgesImage(const QImage& source,int filter,bool grayscale)
{
    Q_UNUSED(grayscale)
    static const std::array<std::array<int,9>,9> kernels{{
        {{-1,-1,-1,-1,8,-1,-1,-1,-1}},{{-1,-1,-1,0,0,0,1,1,1}},{{-1,0,1,-1,0,1,-1,0,1}},
        {{0,0,0,0,1,0,0,0,0}},{{0,1,0,1,-4,1,0,1,0}},{{-1,0,1,-1,0,1,-1,0,1}},
        {{1,0,-1,0,0,0,-1,0,1}},{{-3,-1,-3,-1,0,-1,-3,-1,-3}},{{-1,0,1,-2,0,2,-1,0,1}}
    }};
    const auto& kernel=kernels[std::clamp(filter,0,8)];QImage result(source.size(),QImage::Format_ARGB32);
    for(int y=0;y<source.height();++y)for(int x=0;x<source.width();++x){
        int value=0;
        for(int ky=-1;ky<=1;++ky)for(int kx=-1;kx<=1;++kx){
            const auto color=source.pixelColor(qBound(0,x+kx,source.width()-1),qBound(0,y+ky,source.height()-1));
            value+=qGray(color.rgb())*kernel[(ky+1)*3+kx+1];
        }
        const int edge=qBound(0,std::abs(value),255);const auto original=source.pixelColor(x,y);
        result.setPixelColor(x,y,QColor(edge,edge,edge,original.alpha()));
    }
    return result;
}
QImage entropyCropImage(const QImage& source,int threshold)
{
    if(source.isNull()||source.width()<2||source.height()<2)return source;
    const auto cornerA=source.pixelColor(0,0),cornerB=source.pixelColor(source.width()-1,0),
        cornerC=source.pixelColor(0,source.height()-1),cornerD=source.pixelColor(source.width()-1,source.height()-1);
    const QColor background((cornerA.red()+cornerB.red()+cornerC.red()+cornerD.red())/4,
        (cornerA.green()+cornerB.green()+cornerC.green()+cornerD.green())/4,
        (cornerA.blue()+cornerB.blue()+cornerC.blue()+cornerD.blue())/4);
    QRect bounds;const int distanceThreshold=qBound(0,threshold,255);
    for(int y=0;y<source.height();++y)for(int x=0;x<source.width();++x){
        const auto color=source.pixelColor(x,y);const int distance=std::max({std::abs(color.red()-background.red()),
            std::abs(color.green()-background.green()),std::abs(color.blue()-background.blue())});
        if(distance>distanceThreshold)bounds|=QRect(x,y,1,1);
    }
    return bounds.isValid()?source.copy(bounds):source;
}
QImage overlayImage(const QImage& source,const QString& value,bool mask)
{
    const auto parts=value.split(QRegularExpression(QStringLiteral("[;；]")),Qt::KeepEmptyParts);
    if(parts.isEmpty()||parts[0].trimmed().isEmpty())return {};
    QImage layer(parts[0].trimmed());if(layer.isNull())return {};
    bool positionOk=true;const QPoint position=parts.size()>1&&!parts[1].trimmed().isEmpty()?imagePoint(parts[1],&positionOk):QPoint();
    if(!positionOk)return {};
    bool sizeOk=true;QImage scaled=layer;
    if(parts.size()>2&&!parts[2].trimmed().isEmpty()){
        const auto size=imagePoint(parts[2],&sizeOk);if(!sizeOk||size.x()<=0||size.y()<=0)return {};
        scaled=layer.scaled(QSize(size.x(),size.y()),Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    }
    bool opacityOk=true;int opacity=100;if(parts.size()>3&&!parts[3].trimmed().isEmpty())opacity=parts[3].toInt(&opacityOk);
    if(!opacityOk||opacity<0||opacity>100)return {};
    QImage result=source.convertToFormat(QImage::Format_ARGB32);
    if(mask){
        for(int y=0;y<result.height();++y)for(int x=0;x<result.width();++x){
            const int lx=x-position.x(),ly=y-position.y();if(lx<0||ly<0||lx>=scaled.width()||ly>=scaled.height())continue;
            const auto sourceColor=result.pixelColor(x,y),maskColor=scaled.pixelColor(lx,ly);
            const int alpha=qRound(sourceColor.alpha()*qGray(maskColor.rgb())/255.0*maskColor.alpha()/255.0);
            auto color=sourceColor;color.setAlpha(alpha);result.setPixelColor(x,y,color);
        }
        return result;
    }
    QPainter painter(&result);painter.setOpacity(opacity/100.0);painter.drawImage(position,scaled);painter.end();return result;
}
QImage watermarkImage(const QImage& source,const QString& value)
{
    const auto parts=value.split(QLatin1Char(';'),Qt::KeepEmptyParts);if(parts.size()<10||parts[9].isEmpty())return {};
    QImage result=source.convertToFormat(QImage::Format_ARGB32);QPainter painter(&result);QFont font(parts[0].trimmed().isEmpty()?QStringLiteral("Arial"):parts[0]);
    if(!parts[1].trimmed().isEmpty())font.setPointSize(std::max(1,parts[1].toInt()));
    const auto style=parts[3].split(QLatin1Char(','),Qt::SkipEmptyParts);for(const auto& item:style){
        if(item.compare("Bold",Qt::CaseInsensitive)==0)font.setBold(true);else if(item.compare("Italic",Qt::CaseInsensitive)==0)font.setItalic(true);
        else if(item.compare("Underline",Qt::CaseInsensitive)==0)font.setUnderline(true);else if(item.compare("Strikeout",Qt::CaseInsensitive)==0)font.setStrikeOut(true);
    }
    painter.setFont(font);QColor color=QColor(parts[2]);if(!color.isValid())color=Qt::white;int opacity=100;
    if(!parts[4].trimmed().isEmpty())opacity=qBound(0,parts[4].toInt(),100);color.setAlpha(qRound(color.alpha()*opacity/100.0));painter.setPen(color);
    QPoint position;bool positionOk=true;if(!parts[5].trimmed().isEmpty())position=imagePoint(parts[5].section(QLatin1Char(','),0,1),&positionOk);if(!positionOk){painter.end();return {};}
    QString text=parts[9];text.replace("\\r\\n","\r\n");
    if(parts[6].compare("true",Qt::CaseInsensitive)==0){painter.setPen(QColor(0,0,0,color.alpha()));painter.drawText(position+QPoint(2,2),text);painter.setPen(color);}
    painter.drawText(position,text);painter.end();return result;
}
ModuleField field(const char* key,const QString& label,Kind kind=Kind::Text,const QString& initial={},bool required=false)
{return {QString::fromLatin1(key),label,kind,initial,{},required};}
ModuleField choices(const char* key,const QString& label,QVector<QPair<QString,QString>> values)
{return {QString::fromLatin1(key),label,Kind::Choice,values.isEmpty()?QString():values.first().second,values,true};}
QVector<QPair<QString,QString>> textOperations()
{
    return {{QStringLiteral("转大写"),"upper"},{QStringLiteral("转小写"),"lower"},{QStringLiteral("前后反转"),"reverse"},
        {QStringLiteral("截取"),"substring"},{QStringLiteral("去除前面空白"),"trimStart"},{QStringLiteral("去除后面空白"),"trimEnd"},
        {QStringLiteral("去除前后空白"),"trim"},{QStringLiteral("URL 编码"),"urlEncode"},{QStringLiteral("URL 解码"),"urlDecode"},
        {QStringLiteral("HTML 编码"),"htmlEncode"},{QStringLiteral("HTML 解码"),"htmlDecode"},{QStringLiteral("驼峰词拆分"),"splitCamel"},
        {QStringLiteral("Base64 编码"),"base64Encode"},{QStringLiteral("Base64 解码"),"base64Decode"},
        {QStringLiteral("去除空行"),"removeEmpty"},{QStringLiteral("合并多个空行"),"collapseEmpty"},
        {QStringLiteral("排序多行 A-Z"),"sort"},{QStringLiteral("排序多行 Z-A"),"sortDescending"},{QStringLiteral("翻转多行"),"reverseLines"},
        {QStringLiteral("首字母大写"),"title"},{QStringLiteral("格式化 JSON"),"formatJson"},{QStringLiteral("MD5"),"md5"},
        {QStringLiteral("SHA256"),"sha256"},{QStringLiteral("SHA1"),"sha1"},{QStringLiteral("转义为 JSON 值"),"jsonEscape"},
        {QStringLiteral("解码 Unicode 字串"),"unicodeDecode"},{QStringLiteral("替换环境变量"),"environment"},
        {QStringLiteral("从左侧补齐"),"padLeft"},{QStringLiteral("从右侧补齐"),"padRight"},{QStringLiteral("插入内容"),"insert"},
        {QStringLiteral("追加内容"),"append"},{QStringLiteral("移除内容"),"remove"}};
}
QVector<QPair<QString,QString>> listOperations()
{
    return {{QStringLiteral("无操作（获取信息）"),"info"},{QStringLiteral("读取某位置元素"),"get"},{QStringLiteral("添加到末尾"),"add"},
        {QStringLiteral("插入元素"),"insert"},{QStringLiteral("设置元素"),"set"},{QStringLiteral("去除指定值"),"removeValue"},
        {QStringLiteral("去除指定位置"),"removeAt"},{QStringLiteral("去除匹配正则的项"),"removeRegex"},
        {QStringLiteral("去除不匹配正则的项"),"keepRegex"},{QStringLiteral("清空列表"),"clear"},
        {QStringLiteral("排序 A-Z（输出）"),"sort"},{QStringLiteral("排序 Z-A（输出）"),"sortDescending"},
        {QStringLiteral("自然排序（输出）"),"naturalSort"},{QStringLiteral("倒置"),"reverse"},{QStringLiteral("截取（输出）"),"slice"},
        {QStringLiteral("拼接（输出）"),"concat"},{QStringLiteral("去重（输出）"),"distinct"},{QStringLiteral("获取值的序号"),"indexOf"},
        {QStringLiteral("正则筛选（输出）"),"filterRegex"},{QStringLiteral("文本筛选（输出）"),"filter"}};
}
QVector<QPair<QString,QString>> dictionaryOperations()
{
    return {{QStringLiteral("取值"),"get"},{QStringLiteral("设置值（文本）"),"setText"},{QStringLiteral("设置值（原始类型）"),"set"},
        {QStringLiteral("删除值"),"remove"},{QStringLiteral("获取键列表"),"keys"},{QStringLiteral("获取值列表"),"values"},
        {QStringLiteral("翻转键值"),"invert"},{QStringLiteral("查询字符串转词典"),"fromQuery"},{QStringLiteral("词典转查询字符串"),"toQuery"}};
}
QString processExecutablePath(DWORD pid)
{
    const auto process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!process)return {};
    wchar_t buffer[32768]{};DWORD length=static_cast<DWORD>(std::size(buffer));
    const auto ok=QueryFullProcessImageNameW(process,0,buffer,&length);CloseHandle(process);
    return ok?QString::fromWCharArray(buffer,static_cast<int>(length)):QString();
}
QDateTime processStartTime(DWORD pid)
{
    const auto process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!process)return {};
    FILETIME creation{},exitTime{},kernel{},user{};const bool ok=GetProcessTimes(process,&creation,&exitTime,&kernel,&user)!=FALSE;CloseHandle(process);
    if(!ok)return {};
    ULARGE_INTEGER ticks{};ticks.LowPart=creation.dwLowDateTime;ticks.HighPart=creation.dwHighDateTime;
    constexpr quint64 windowsEpochOffset=116444736000000000ULL;
    if(ticks.QuadPart<windowsEpochOffset)return {};
    return QDateTime::fromMSecsSinceEpoch(static_cast<qint64>((ticks.QuadPart-windowsEpochOffset)/10000ULL),QTimeZone::UTC).toLocalTime();
}
QString windowTitle(HWND hwnd)
{
    if(!hwnd)return {};
    const auto length=GetWindowTextLengthW(hwnd);
    if(length<=0)return {};
    std::wstring title(static_cast<size_t>(length)+1,L'\0');
    const auto written=GetWindowTextW(hwnd,title.data(),static_cast<int>(title.size()));
    return QString::fromWCharArray(title.data(),written);
}
QString windowClass(HWND hwnd)
{
    wchar_t buffer[512]{};const auto length=GetClassNameW(hwnd,buffer,static_cast<int>(std::size(buffer)));
    return length?QString::fromWCharArray(buffer,length):QString();
}
QRect windowRect(HWND hwnd)
{
    RECT rect{};return GetWindowRect(hwnd,&rect)?QRect(rect.left,rect.top,rect.right-rect.left,rect.bottom-rect.top):QRect();
}
QString hwndText(HWND hwnd)
{
    return QString::number(static_cast<qulonglong>(reinterpret_cast<quintptr>(hwnd)));
}
QVector<HWND> childWindows(HWND parent)
{
    QVector<HWND> result;
    if(!parent)return result;
    struct Data { QVector<HWND>* result; } data{&result};
    EnumChildWindows(parent,[](HWND hwnd,LPARAM parameter)->BOOL {
        auto* data=reinterpret_cast<Data*>(parameter);data->result->append(hwnd);return TRUE;
    },reinterpret_cast<LPARAM>(&data));
    return result;
}
QString shellLocationUrl(IDispatch* dispatch)
{
    if(!dispatch)return {};
    IWebBrowser2* browser=nullptr;
    if(FAILED(dispatch->QueryInterface(IID_PPV_ARGS(&browser)))||!browser)return {};
    BSTR location=nullptr;const auto result=browser->get_LocationURL(&location);browser->Release();
    if(FAILED(result)||!location)return {};
    const auto value=QString::fromWCharArray(location);SysFreeString(location);
    const QUrl url(value);if(url.isValid()&&url.scheme().compare(QStringLiteral("file"),Qt::CaseInsensitive)==0)return url.toLocalFile();
    return QUrl::fromPercentEncoding(value.toUtf8());
}
QVector<QString> openedExplorerPaths()
{
    QVector<QString> result;
    const auto init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    const bool uninitialize=SUCCEEDED(init);
    IShellWindows* windows=nullptr;
    if(SUCCEEDED(CoCreateInstance(CLSID_ShellWindows,nullptr,CLSCTX_LOCAL_SERVER,IID_PPV_ARGS(&windows)))&&windows){
        long count=0;if(SUCCEEDED(windows->get_Count(&count)))for(long i=0;i<count;++i){
            VARIANT index;VariantInit(&index);V_VT(&index)=VT_I4;V_I4(&index)=i;IDispatch* dispatch=nullptr;
            if(SUCCEEDED(windows->Item(index,&dispatch))&&dispatch){
                IWebBrowserApp* browser=nullptr;
                if(SUCCEEDED(dispatch->QueryInterface(IID_PPV_ARGS(&browser)))&&browser){
                    BSTR fullName=nullptr;SHANDLE_PTR hwndValue=0;
                    const bool explorer=SUCCEEDED(browser->get_FullName(&fullName))&&fullName&&QString::fromWCharArray(fullName).contains(QStringLiteral("explorer.exe"),Qt::CaseInsensitive);
                    if(fullName)SysFreeString(fullName);
                    if(explorer&&SUCCEEDED(browser->get_HWND(&hwndValue))){
                        const auto path=shellLocationUrl(dispatch);if(!path.isEmpty())result.append(path);
                    }
                    browser->Release();
                }
                dispatch->Release();
            }
            VariantClear(&index);
        }
        windows->Release();
    }
    if(uninitialize)CoUninitialize();
    std::sort(result.begin(),result.end(),[](const QString& a,const QString& b){return a.toCaseFolded()<b.toCaseFolded();});
    result.erase(std::unique(result.begin(),result.end()),result.end());
    return result;
}
bool selectedExplorerPaths(platform::Window target,QStringList& paths,QString& error)
{
    using Microsoft::WRL::ComPtr;
    paths.clear();error.clear();
    const auto hwnd=reinterpret_cast<HWND>(target);
    if(!hwnd||!IsWindow(hwnd))return false;
    const auto root=GetAncestor(hwnd,GA_ROOT);
    const auto surface=platform::windowSurface(reinterpret_cast<platform::Window>(root));
    const auto className=windowClass(root);
    if(surface!="desktop"&&className!="CabinetWClass"&&className!="ExploreWClass")return false;
    const auto initialized=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if(FAILED(initialized)&&initialized!=RPC_E_CHANGED_MODE)return false;
    struct Apartment { bool release;~Apartment(){if(release)CoUninitialize();} } apartment{SUCCEEDED(initialized)};
    ComPtr<IShellWindows> windows;
    if(FAILED(CoCreateInstance(CLSID_ShellWindows,nullptr,CLSCTX_LOCAL_SERVER,IID_PPV_ARGS(&windows))))return false;
    ComPtr<IDispatch> selected;
    if(surface=="desktop"){
        VARIANT location,unused;VariantInit(&location);VariantInit(&unused);
        V_VT(&location)=VT_I4;V_I4(&location)=CSIDL_DESKTOP;long desktop=0;
        windows->FindWindowSW(&location,&unused,SWC_DESKTOP,&desktop,SWFO_NEEDDISPATCH,&selected);
    }else{
        long count=0;windows->get_Count(&count);
        for(long index=0;index<count;++index){
            VARIANT item;VariantInit(&item);V_VT(&item)=VT_I4;V_I4(&item)=index;
            ComPtr<IDispatch> dispatch;
            if(FAILED(windows->Item(item,&dispatch))||!dispatch)continue;
            ComPtr<IWebBrowser2> browser;
            if(FAILED(dispatch.As(&browser)))continue;
            SHANDLE_PTR value=0;
            if(SUCCEEDED(browser->get_HWND(&value))&&reinterpret_cast<HWND>(value)==root){selected=dispatch;break;}
        }
    }
    if(!selected)return false;
    ComPtr<IServiceProvider> provider;ComPtr<IShellBrowser> browser;ComPtr<IShellView> view;ComPtr<IFolderView2> folderView;
    if(FAILED(selected.As(&provider))||FAILED(provider->QueryService(SID_STopLevelBrowser,IID_PPV_ARGS(&browser)))
        ||FAILED(browser->QueryActiveShellView(&view))||FAILED(view.As(&folderView)))return false;
    ComPtr<IShellItemArray> items;
    const auto status=folderView->Items(SVGIO_SELECTION,IID_PPV_ARGS(&items));
    if(status==S_FALSE||status==HRESULT_FROM_WIN32(ERROR_NOT_FOUND))return true;
    if(FAILED(status)){error=QStringLiteral("读取资源管理器选区失败（0x%1）。").arg(static_cast<quint32>(status),8,16,QChar('0'));return false;}
    DWORD count=0;
    if(!items)return true;
    if(FAILED(items->GetCount(&count)))return false;
    for(DWORD index=0;index<count;++index){
        ComPtr<IShellItem> item;
        if(FAILED(items->GetItemAt(index,&item)))continue;
        PWSTR path=nullptr;
        if(SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&path))&&path){
            paths.append(QDir::fromNativeSeparators(QString::fromWCharArray(path)));CoTaskMemFree(path);
        }
    }
    return true;
}
QString lastExplorerPath()
{
    const auto hwnd=FindWindowW(L"CabinetWClass",nullptr);if(!hwnd)return {};
    const auto paths=openedExplorerPaths();
    for(const auto& path:paths){Q_UNUSED(hwnd);return path;}
    return {};
}
QVariantMap describeWindow(HWND hwnd)
{
    const auto rect=windowRect(hwnd);DWORD pid=0;GetWindowThreadProcessId(hwnd,&pid);const auto parent=GetParent(hwnd);
    const auto root=GetAncestor(hwnd,GA_ROOT);const auto rootOwner=GetAncestor(hwnd,GA_ROOTOWNER);
    QVariantMap children;for(const auto child:childWindows(hwnd))children.insert(hwndText(child),windowTitle(child));
    QVariantMap value{{"handle",static_cast<qulonglong>(reinterpret_cast<quintptr>(hwnd))},{"title",windowTitle(hwnd)},
        {"className",windowClass(hwnd)},{"pid",static_cast<qulonglong>(pid)},{"procName",pid?QFileInfo(processExecutablePath(pid)).completeBaseName():QString()},
        {"path",pid?processExecutablePath(pid):QString()},{"isVisible",IsWindowVisible(hwnd)!=FALSE},
        {"rect",QStringLiteral("%1,%2,%3,%4,%5,%6").arg(rect.left()).arg(rect.top()).arg(rect.right()).arg(rect.bottom()).arg(rect.width()).arg(rect.height())},
        {"rectNoSize",QStringLiteral("%1,%2,%3,%4").arg(rect.left()).arg(rect.top()).arg(rect.right()).arg(rect.bottom())},
        {"showState",IsIconic(hwnd)?2:(IsZoomed(hwnd)?3:1)},{"isTopmost",(GetWindowLongPtrW(hwnd,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0},
        {"parent",static_cast<qulonglong>(reinterpret_cast<quintptr>(parent))},{"root",static_cast<qulonglong>(reinterpret_cast<quintptr>(root))},
        {"rootOwner",static_cast<qulonglong>(reinterpret_cast<quintptr>(rootOwner))},{"allChildWindows",children},{"alpha",255},{"borderColor",QString()}};
    return value;
}
struct WindowSearchData { QVector<HWND>* result; bool visibleOnly; const QString* title; const QString* className; bool regex; };
struct ProcessSearchData { const QVector<DWORD>* pids; HWND* result; };
BOOL CALLBACK collectTopLevelWindow(HWND hwnd,LPARAM parameter)
{
    auto* data=reinterpret_cast<WindowSearchData*>(parameter);
    if(data->visibleOnly&&!IsWindowVisible(hwnd))return TRUE;
    const auto actualTitle=windowTitle(hwnd),actualClass=windowClass(hwnd);
    const bool titleMatch=data->title->isEmpty()||(data->regex?QRegularExpression(*data->title).match(actualTitle).hasMatch():actualTitle.contains(*data->title,Qt::CaseInsensitive));
    const bool classMatch=data->className->isEmpty()||(data->regex?QRegularExpression(*data->className).match(actualClass).hasMatch():actualClass.compare(*data->className,Qt::CaseInsensitive)==0);
    if(titleMatch&&classMatch)data->result->append(hwnd);return TRUE;
}
BOOL CALLBACK collectProcessWindow(HWND hwnd,LPARAM parameter)
{
    auto* data=reinterpret_cast<ProcessSearchData*>(parameter);DWORD pid=0;GetWindowThreadProcessId(hwnd,&pid);
    if(*data->result==nullptr&&std::find(data->pids->cbegin(),data->pids->cend(),pid)!=data->pids->cend()&&GetWindow(hwnd,GW_OWNER)==nullptr&&IsWindowVisible(hwnd))*data->result=hwnd;
    return TRUE;
}
QVector<HWND> topLevelWindows(bool visibleOnly, const QString& title, const QString& className, bool regex)
{
    QVector<HWND> result;WindowSearchData data{&result,visibleOnly,&title,&className,regex};EnumWindows(collectTopLevelWindow,reinterpret_cast<LPARAM>(&data));return result;
}
QString unescape(const QString& input)
{
    QString result;
    for(qsizetype i=0;i<input.size();++i){
        if(input[i]=='\\'&&i+1<input.size()){
            const auto next=input[++i];if(next=='n')result+='\n';else if(next=='r')result+='\r';else if(next=='t')result+='\t';
            else{if(next!='\\')result+='\\';result+=next;}
        }else result+=input[i];
    }return result;
}
QString decodeHtmlEntity(const QString& entity)
{
    if(entity.size()>3&&entity[1]=='#'){
        bool ok=false;uint codePoint=0;
        if(entity.size()>4&&(entity[2]=='x'||entity[2]=='X'))
            codePoint=entity.mid(3,entity.size()-4).toUInt(&ok,16);
        else
            codePoint=entity.mid(2,entity.size()-3).toUInt(&ok,10);
        if(ok&&codePoint<=0x10ffffu&&(codePoint<0xd800u||codePoint>0xdfffu)){
            if(codePoint<=0xffffu)return QString(QChar(static_cast<ushort>(codePoint)));
            const uint adjusted=codePoint-0x10000u;
            QString result;
            result.append(QChar(static_cast<ushort>(0xd800u+(adjusted>>10))));
            result.append(QChar(static_cast<ushort>(0xdc00u+(adjusted&0x3ffu))));
            return result;
        }
        return entity;
    }
    const auto decoded=QTextDocumentFragment::fromHtml(entity).toPlainText();
    return decoded==entity?entity:decoded;
}
QString decodeHtml(const QString& input)
{
    QString result;
    qsizetype position=0;
    while(position<input.size()){
        const auto ampersand=input.indexOf('&',position);
        if(ampersand<0){result+=input.mid(position);break;}
        result+=input.mid(position,ampersand-position);
        const auto semicolon=input.indexOf(';',ampersand+1);
        if(semicolon<0){result+=input.mid(ampersand);break;}
        const auto entity=input.mid(ampersand,semicolon-ampersand+1);
        const auto decoded=decodeHtmlEntity(entity);
        if(decoded==entity){result+='&';position=ampersand+1;}
        else{result+=decoded;position=semicolon+1;}
    }
    return result;
}
bool decodeText(QByteArray bytes,const QString& encoding,QString& result,QString& error)
{
    if(encoding=="auto"){
        if(bytes.startsWith("\xff\xfe"))return decodeText(bytes.mid(2),"utf16le",result,error);
        if(bytes.startsWith("\xfe\xff"))return decodeText(bytes.mid(2),"utf16be",result,error);
        return decodeText(bytes,"utf8",result,error);
    }
    if(encoding=="utf8"||encoding=="utf8bom"||encoding=="utf16le"||encoding=="utf16be"){
        const auto codec=encoding=="utf16le"?QStringConverter::Utf16LE:encoding=="utf16be"?QStringConverter::Utf16BE:QStringConverter::Utf8;
        QStringDecoder decoder(codec);result=decoder(bytes);if(!decoder.hasError())return true;
    }else{
        const UINT cp=encoding=="gb18030"?54936:CP_ACP;
        const int count=MultiByteToWideChar(cp,MB_ERR_INVALID_CHARS,bytes.constData(),static_cast<int>(bytes.size()),nullptr,0);
        if(bytes.isEmpty()){result.clear();return true;}
        if(count>0){result.resize(count);if(MultiByteToWideChar(cp,MB_ERR_INVALID_CHARS,bytes.constData(),static_cast<int>(bytes.size()),reinterpret_cast<wchar_t*>(result.data()),count)>0)return true;}
    }
    error=QStringLiteral("文件内容与所选编码不匹配。");return false;
}
bool encodeText(const QString& text,const QString& encoding,QByteArray& bytes,QString& error)
{
    if(encoding=="utf8"||encoding=="utf8bom"){bytes=text.toUtf8();if(encoding=="utf8bom")bytes.prepend("\xef\xbb\xbf");return true;}
    if(encoding=="utf16le"||encoding=="utf16be"){
        QStringEncoder encoder(encoding=="utf16le"?QStringConverter::Utf16LE:QStringConverter::Utf16BE,QStringConverter::Flag::WriteBom);bytes=encoder(text);return !encoder.hasError();
    }
    const UINT cp=encoding=="gb18030"?54936:CP_ACP;BOOL substituted=false;
    const int count=WideCharToMultiByte(cp,cp==54936?0:WC_NO_BEST_FIT_CHARS,reinterpret_cast<const wchar_t*>(text.utf16()),static_cast<int>(text.size()),nullptr,0,nullptr,cp==54936?nullptr:&substituted);
    if(text.isEmpty()){bytes.clear();return true;}
    if(count>0){bytes.resize(count);if(WideCharToMultiByte(cp,cp==54936?0:WC_NO_BEST_FIT_CHARS,reinterpret_cast<const wchar_t*>(text.utf16()),static_cast<int>(text.size()),bytes.data(),count,nullptr,cp==54936?nullptr:&substituted)>0&&!substituted)return true;}
    error=QStringLiteral("文本无法使用所选编码表示。");return false;
}
class Operation {
public:
    Operation(const Step& step,ExecutionContext& context,QString& error):step(step),context(context),error(error){}
    QString raw(const QString& key)const{
        if(step.parameters.contains(key))return step.parameters.value(key);
        for(const auto& f:dataModuleFields(step.type))if(f.key==key)return f.initial;return {};
    }
    QVariant value(const QString& key){if(!ok)return {};QVariant value;if(!context.resolve(raw(key),value,error))ok=false;return value;}
    QString text(const QString& key){return ExecutionContext::text(value(key));}
    bool flag(const QString& key){bool result=false;if(!ExecutionContext::boolean(value(key),result))fail(QStringLiteral("选项需要布尔值：%1").arg(key));return result;}
    bool fail(const QString& message){if(error.isEmpty())error=message;ok=false;return false;}
    bool output(const QString& key,const QVariant& value){if(!ok)return false;const auto name=raw(key);if(!name.isEmpty()&&!context.assign(name,value,error))ok=false;return ok;}
    bool index(const QString& key,qsizetype size,qsizetype& result,bool allowEnd=false){
        bool valid=false;const double n=value(key).toDouble(&valid);
        if(!ok||!valid||!std::isfinite(n)||std::floor(n)!=n||n< -size||n>size)return fail(QStringLiteral("序号无效或超出范围。"));
        result=static_cast<qsizetype>(n);if(result<0)result+=size;
        if(result>=size&&!allowEnd)return fail(QStringLiteral("序号超出范围。"));return true;
    }
    bool count(const QString& key,qsizetype& result){
        bool valid=false;const double n=value(key).toDouble(&valid);
        if(!ok||!valid||!std::isfinite(n)||std::floor(n)!=n||n<0||n>10000000)return fail(QStringLiteral("长度需为 0–10000000 的整数。"));result=static_cast<qsizetype>(n);return true;
    }
    const Step& step;ExecutionContext& context;QString& error;bool ok=true;
};

bool parseFloatPosition(const QString& value,QPoint& point)
{
    const auto parts=value.split(',');
    if(parts.size()!=2)return false;
    bool xOk=false,yOk=false;
    const int x=parts.first().trimmed().toInt(&xOk);
    const int y=parts.last().trimmed().toInt(&yOk);
    if(!xOk || !yOk)return false;
    point=QPoint(x,y);
    return true;
}

const QMap<QString,QString>& operationAliases()
{
    static const QMap<QString,QString> aliases{
        {"panel","showPanel"},{"show","showSearch"},{"close","closeSearch"},
        {"circle","showCircleMenu"},{"manager","showExeSettingWindow"},
        {"specified","SearchWithCertainAction"},{"lockedScene","loadExeProfiles"}
    };
    return aliases;
}
}

QString applicationOperationCode(const QString& key)
{
    return operationAliases().value(key,key);
}

QString applicationOperationKey(const QString& code)
{
    return operationAliases().key(code,code);
}

bool isDynamicOperation(const QString& value)
{
    return (value.size()>2 && (value.startsWith("$=") || value.startsWith("$$") ||
           (value.startsWith('{') && value.endsWith('}') && !value.mid(1,value.size()-2).contains('{'))));
}

bool runActionFieldActive(const QString& operation,const QString& key,bool wait)
{
    const bool running=operation=="run" || operation=="runCurrent";
    if(key=="selector")return operation!="runCurrent" && operation!="stopOthers";
    if(key=="arguments" || key=="wait" || key=="debug" || key=="actionName")return running;
    if(key=="result")return running && wait;
    if(key=="silent")return operation=="stop";
    if(key=="customOnly")return operation=="menu";
    if(key=="count")return operation=="count";
    return true;
}

bool stateStorageFieldActive(const QString& operation,const QString& key,bool prompt)
{
    if(key=="operation" || key=="success")return true;
    if(operation=="setExtraMenu")return key=="extraMenu";
    if(operation=="setBadgeIcon")return key=="badgeIcon";
    if(operation=="setBadgeText")return key=="badgeText" || key=="badgeBackground" || key=="badgeForeground";
    if(operation.startsWith("write"))return key=="key" || key=="value";
    return key=="key" || key=="default" || key=="prompt" || (key=="title" && prompt) ||
           key=="result" || key=="empty";
}

bool isDataModule(StepType type)
{
    switch(type){
    case StepType::SplitText: case StepType::JoinList: case StepType::ReplaceText: case StepType::ProcessText:
    case StepType::ListOperation: case StepType::DictionaryOperation: case StepType::ReadTextFile: case StepType::WriteTextFile:
    case StepType::GetDateTime: case StepType::StateStorage: case StepType::ScreenCapture:
    case StepType::RecordInput: case StepType::PlayInput: case StepType::CheckPathExists:
    case StepType::CheckProcessExists: case StepType::GetActiveProcessInfo: case StepType::GetExplorerPath:
    case StepType::GetWindowTitle: case StepType::GetClipboardText: case StepType::GetClipboardImage:
    case StepType::GetClipboardFiles: case StepType::GetSelectedFiles: case StepType::WriteClipboard: case StepType::FileToClipboard: case StepType::ReadFile:
    case StepType::GetImageInfo: case StepType::WriteImageFile: case StepType::ImageBase64: case StepType::ImageProcess:
    case StepType::SearchControl: case StepType::RunAction:
    case StepType::ZipArchive: case StepType::SelectFileInExplorer: case StepType::SelectFile: case StepType::SelectFolder:return true;
    default:return isUtilityModule(type)||isSystemModule(type)||isNetworkModule(type)||isVisionModule(type)||isHostModule(type)||isUiAutomationModule(type);
    }
}
QVector<ModuleField> dataModuleFields(StepType type)
{
    if(isUtilityModule(type))return utilityModuleFields(type);
    if(isSystemModule(type))return systemModuleFields(type);
    if(isNetworkModule(type))return networkModuleFields(type);
    if(isVisionModule(type))return visionModuleFields(type);
    if(isHostModule(type))return hostModuleFields(type);
    if(isUiAutomationModule(type))return uiAutomationModuleFields(type);
    const auto input=field("input",QStringLiteral("输入"),Kind::Multiline);
    const auto result=field("result",QStringLiteral("结果"),Kind::Output);
    if(type==StepType::ZipArchive)return {
        choices("operation",QStringLiteral("操作"),{{QStringLiteral("创建 Zip 文件"),"create"},{QStringLiteral("解压缩 Zip 文件"),"extract"}}),
        field("source",QStringLiteral("源路径（每行一个文件或目录）"),Kind::Multiline),
        field("zipPath",QStringLiteral("Zip 文件路径")),field("targetPath",QStringLiteral("目标路径")),
        field("includeFolder",QStringLiteral("单个目录时包含目录本身"),Kind::Boolean,"false"),
        field("password",QStringLiteral("密码")),field("comment",QStringLiteral("备注"),Kind::Multiline),
        field("level",QStringLiteral("压缩级别"),Kind::Text,"5"),field("overwrite",QStringLiteral("自动覆盖文件"),Kind::Boolean,"true"),
        field("ignoreOverwriteFailure",QStringLiteral("覆盖失败时忽略"),Kind::Boolean,"false"),
        field("showProgress",QStringLiteral("显示进度条"),Kind::Boolean,"false"),
        field("stopIfFail",QStringLiteral("失败后停止"),Kind::Boolean,"true"),
        field("isSuccess",QStringLiteral("是否成功"),Kind::Output),field("result",QStringLiteral("结果路径"),Kind::Output)};
    if(type==StepType::RunAction)return {
        choices("operation",QStringLiteral("类型"),{{QStringLiteral("运行动作"),"run"},
            {QStringLiteral("停止动作"),"stop"},
            {QStringLiteral("显示动作右键菜单"),"menu"},
            {QStringLiteral("运行当前动作（注意避免产生循环或递归）"),"runCurrent"},
            {QStringLiteral("停止当前动作的其它实例"),"stopOthers"},
            {QStringLiteral("获取动作运行个数"),"count"}}),
        field("selector",QStringLiteral("目标动作"),Kind::Text),
        field("arguments",QStringLiteral("命令参数"),Kind::Multiline),
        field("wait",QStringLiteral("等待运行结束"),Kind::Boolean,"true"),
        field("debug",QStringLiteral("调试模式运行"),Kind::Boolean,"false"),
        field("silent",QStringLiteral("不显示提示消息"),Kind::Boolean,"false"),
        field("customOnly",QStringLiteral("仅显示动作的自定义菜单"),Kind::Boolean,"false"),
        field("stopIfFail",QStringLiteral("失败后停止"),Kind::Boolean,"true"),
        field("isSuccess",QStringLiteral("是否成功"),Kind::Output),
        field("errorMessage",QStringLiteral("错误消息"),Kind::Output),
        field("actionName",QStringLiteral("动作名称"),Kind::Output),
        field("result",QStringLiteral("动作输出"),Kind::Output),
        field("count",QStringLiteral("运行个数"),Kind::Output)};
    if(type==StepType::SearchControl)return {
        // List order follows the manual. Missing operation keys retain the legacy search default.
        {QStringLiteral("operation"),QStringLiteral("操作类型"),Kind::Choice,"show",{
            {QStringLiteral("显示面板"),"panel"},
            {QStringLiteral("显示搜索框"),"show"},
            {QStringLiteral("关闭搜索框"),"close"},
            {QStringLiteral("显示轮盘菜单（点击）"),"circle"},
            {QStringLiteral("禁用/启用"),"togglePause"},
            {QStringLiteral("运行最后使用的动作"),"runLastAction"},
            {QStringLiteral("停止运行中的动作"),"stopAllActions"},
            {QStringLiteral("重置键盘状态"),"ResetKeyboard"},
            {QStringLiteral("显示仪表盘窗口"),"showDashboardWindow"},
            {QStringLiteral("开启/关闭文本悬浮窗功能"),"toggleTextFloatWindow"},
            {QStringLiteral("显示配置窗口"),"settings"},
            {QStringLiteral("显示场景与动作管理窗口"),"manager"},
            {QStringLiteral("关闭所有悬浮按钮"),"closeFloatButtons"},
            {QStringLiteral("加载动作页"),"page"},
            {QStringLiteral("加载指定应用程序的所有动作页（锁定切换）"),"lockedScene"},
            {QStringLiteral("加载指定应用程序的所有动作页（不锁定切换）"),"scene"},
            {QStringLiteral("锁定/解锁动作页自动切换"),"toggleLock"},
            {QStringLiteral("编辑动作"),"editAction"},
            {QStringLiteral("使用当前动作进行实时搜索"),"current"},
            {QStringLiteral("使用指定动作进行实时搜索"),"specified"},
            {QStringLiteral("显示剪贴板上下文菜单"),"clipboardMenu"},
            {QStringLiteral("悬浮动作"),"FloatAction"},
            {QStringLiteral("切换所有悬浮按钮显示"),"ToggleFloatButtons"},
            {QStringLiteral("根据ID获取动作信息"),"GetActionInfo"}},true},
        {QStringLiteral("visibility"),QStringLiteral("显示状态"),Kind::Choice,"auto",{
            {QStringLiteral("隐藏全部"),"hide"},
            {QStringLiteral("自动(按关联进程切换)"),"auto"},
            {QStringLiteral("显示全部"),"show"},
            {QStringLiteral("切换隐藏和自动"),"toggle"}},true},
        field("selector",QStringLiteral("动作 ID 或名称")),
        field("position",QStringLiteral("位置")),
        field("input",QStringLiteral("搜索词")),
        field("activateWindow",QStringLiteral("自动激活鼠标位置窗口"),Kind::Boolean,"false"),
        field("atCursor",QStringLiteral("跟随鼠标位置"),Kind::Boolean,"true"),
        field("profile",QStringLiteral("场景标识")),
        field("pageId",QStringLiteral("动作页 ID")),
        field("stopIfFail",QStringLiteral("失败后停止"),Kind::Boolean,"true"),
        field("isSuccess",QStringLiteral("步骤是否成功"),Kind::Output),
        field("actionTitle",QStringLiteral("动作标题"),Kind::Output),
        field("actionIcon",QStringLiteral("动作图标"),Kind::Output),
        field("errorMessage",QStringLiteral("错误消息"),Kind::Output)};
    if(type==StepType::SelectFileInExplorer)return {
        field("path",QStringLiteral("文件或文件夹路径"),Kind::Text,{},true),
        field("selectFile",QStringLiteral("选中文件而非打开文件夹"),Kind::Boolean,"true"),
        field("isSuccess",QStringLiteral("是否成功"),Kind::Output)};
    if(type==StepType::SelectFile||type==StepType::SelectFolder){
        QVector<ModuleField> fields{field("title",QStringLiteral("对话框标题")),field("initialPath",QStringLiteral("初始路径"))};
        if(type==StepType::SelectFile){
            fields.prepend(choices("operation",QStringLiteral("操作类型"),{{QStringLiteral("打开单个文件"),"open"},{QStringLiteral("打开多个文件"),"openMultiple"},{QStringLiteral("保存文件"),"save"}}));
            fields.append(field("filter",QStringLiteral("文件类型筛选器（标题|扩展名）")));
            fields.append(field("defaultExtension",QStringLiteral("默认扩展名（如 .txt）")));
            fields.append(field("initialFileName",QStringLiteral("初始文件名")));
            fields.append(field("outputList",QStringLiteral("路径列表（打开多个文件）"),Kind::Output));
        }else {
            fields.append(field("showOpenFolders",QStringLiteral("显示已打开的文件夹"),Kind::Boolean,"false"));
            fields.append(field("cancelStops",QStringLiteral("取消后停止"),Kind::Boolean,"false"));
        }
        fields.append(field("output",QStringLiteral("路径"),Kind::Output));
        fields.append(field("isSuccess",QStringLiteral("是否成功"),Kind::Output));
        return fields;
    }
    if(type==StepType::WriteClipboard)return {
        choices("type",QStringLiteral("剪贴板类型"),{{QStringLiteral("自动识别"),"auto"},{QStringLiteral("文本"),"text"},{QStringLiteral("HTML"),"html"},
            {QStringLiteral("图片"),"image"},{QStringLiteral("CSV"),"csv"},{QStringLiteral("RTF"),"rtf"},{QStringLiteral("自定义格式"),"custom"},
            {QStringLiteral("清空"),"clear"},{QStringLiteral("清除剪贴板历史"),"clearHistory"}}),
        field("input",QStringLiteral("自动识别输入"),Kind::Multiline),field("text",QStringLiteral("文本内容"),Kind::Multiline),
        field("html",QStringLiteral("HTML 内容"),Kind::Multiline),field("customFormat",QStringLiteral("自定义剪贴板格式")),field("imageVar",QStringLiteral("图片变量"),Kind::Variable),
        field("stopIfFail",QStringLiteral("失败后停止"),Kind::Boolean,"true"),
        field("isSuccess",QStringLiteral("是否成功"),Kind::Output)};
    if(type==StepType::FileToClipboard)return {
        field("file",QStringLiteral("文件路径")),field("fileList",QStringLiteral("文件路径列表"),Kind::Multiline)};
    if(type==StepType::ReadFile)return {
        choices("type",QStringLiteral("读取类型"),{{QStringLiteral("自动检测"),"auto"},{QStringLiteral("文本"),"text"},{QStringLiteral("图片"),"image"}}),
        field("path",QStringLiteral("文件路径"),Kind::Text,{},true),field("output",QStringLiteral("文件内容"),Kind::Output),
        field("isSuccess",QStringLiteral("是否成功"),Kind::Output)};
    if(type==StepType::GetImageInfo)return {
        choices("sourceType",QStringLiteral("图片来源"),{{QStringLiteral("图片变量"),"var"},{QStringLiteral("图片文件"),"file"}}),
        field("bmpVar",QStringLiteral("图片变量"),Kind::Variable),field("bmpFile",QStringLiteral("图片文件路径")),
        field("autoRotate",QStringLiteral("计算旋转后的宽高"),Kind::Boolean,"false"),
        field("stopIfFail",QStringLiteral("失败后停止"),Kind::Boolean,"true"),
        field("isSuccess",QStringLiteral("是否成功"),Kind::Output),field("width",QStringLiteral("宽度"),Kind::Output),
        field("height",QStringLiteral("高度"),Kind::Output),field("fileTypeFromData",QStringLiteral("图片格式"),Kind::Output),
        field("rawExifData",QStringLiteral("原始 EXIF 数据"),Kind::Output),field("rotateDegree",QStringLiteral("旋转角度"),Kind::Output),
        field("dateTimeOriginal",QStringLiteral("拍摄时间"),Kind::Output)};
    if(type==StepType::WriteImageFile)return {
        field("content",QStringLiteral("图片"),Kind::Variable,{},true),
        field("filePath",QStringLiteral("文件路径"),Kind::Text,{},true),
        field("quality",QStringLiteral("图片质量（JPG）"),Kind::Text,"95",true),
        field("stopIfFail",QStringLiteral("失败后停止"),Kind::Boolean,"true"),
        field("isSuccess",QStringLiteral("是否成功"),Kind::Output)};
    if(type==StepType::ImageBase64)return {
        choices("operation",QStringLiteral("转换方向"),{{QStringLiteral("图片或文件转 Base64"),"imgToBase64"},{QStringLiteral("Base64 转图片"),"base64ToImg"}}),
        field("img",QStringLiteral("图片变量或文件路径")),field("base64",QStringLiteral("Base64 字符串"),Kind::Multiline),
        field("addHeader",QStringLiteral("添加 data URI 头"),Kind::Boolean,"true"),
        field("code",QStringLiteral("Base64 输出"),Kind::Output),field("imgOutput",QStringLiteral("图片输出"),Kind::Output)};
    if(type==StepType::ImageProcess)return {
        choices("type",QStringLiteral("处理方式"),{{QStringLiteral("复制图片"),"Clone"},{QStringLiteral("反色"),"Invert"},
            {QStringLiteral("灰度"),"GrayScale"},{QStringLiteral("旋转"),"Rotate"},
            {QStringLiteral("按百分比缩放"),"resize_percent"},{QStringLiteral("限制最大宽高"),"resize_pixel"},
            {QStringLiteral("亮度"),"Brightness"},{QStringLiteral("对比度"),"Contrast"},
            {QStringLiteral("饱和度"),"Saturation"},{QStringLiteral("透明度"),"Alpha"},
            {QStringLiteral("水平翻转"),"Flip"},{QStringLiteral("滤镜效果"),"Filter"},
            {QStringLiteral("滤镜步骤"),"Filters"},{QStringLiteral("生成 ICO 图标"),"GenerateIco"}}),
        field("img",QStringLiteral("图片变量"),Kind::Variable,{},true),
        field("rotation",QStringLiteral("旋转方式（0–3 旋转，4–7 旋转并镜像，99 按 EXIF）"),Kind::Text,"0"),
        field("resizePercent",QStringLiteral("缩放百分比"),Kind::Text,"50"),
        field("maxWidth",QStringLiteral("最大宽度（0 为不限）"),Kind::Text,"0"),
        field("maxHeight",QStringLiteral("最大高度（0 为不限）"),Kind::Text,"0"),
        field("adjustment",QStringLiteral("调整量（-100 至 100）"),Kind::Text,"0"),
        field("alpha",QStringLiteral("不透明度（0 至 100）"),Kind::Text,"100"),
        choices("filterIndex",QStringLiteral("内置滤镜"),
            {{QStringLiteral("黑白"),"0"},{QStringLiteral("漫画"),"1"},{QStringLiteral("哥譚"),"2"},
             {QStringLiteral("灰度"),"3"},{QStringLiteral("高饱和"),"4"},{QStringLiteral("反色"),"5"},
             {QStringLiteral("复古"),"6"},{QStringLiteral("低饱和"),"7"},{QStringLiteral("拍立得"),"8"},
             {QStringLiteral("棕褐色"),"9"}}),
        field("flipHorizontal",QStringLiteral("水平翻转"),Kind::Boolean,"true"),
        field("filterParams",QStringLiteral("滤镜步骤（每行一个名称:参数）"),Kind::Multiline,
            "Brightness:0\nContrast:0\nSaturation:0"),
        field("iconSize",QStringLiteral("图标尺寸（逗号分隔）"),Kind::Text,"256,48,32,16"),
        field("iconFilePath",QStringLiteral("图标文件完整路径")),
        field("stopIfFail",QStringLiteral("失败后停止"),Kind::Boolean,"true"),
        field("isSuccess",QStringLiteral("是否成功"),Kind::Output),field("result",QStringLiteral("处理后图片"),Kind::Output)};
    if(type==StepType::ScreenCapture)return {
        choices("source",QStringLiteral("截图来源"),{{QStringLiteral("当前屏幕"),"screen"},{QStringLiteral("活动窗口"),"window"},{QStringLiteral("指定区域"),"region"},{QStringLiteral("快速截图上下文"),"captureContext"}}),
        field("x",QStringLiteral("区域 X"),Kind::Text,"0"),field("y",QStringLiteral("区域 Y"),Kind::Text,"0"),
        field("width",QStringLiteral("区域宽度"),Kind::Text,"800"),field("height",QStringLiteral("区域高度"),Kind::Text,"600"),
        field("path",QStringLiteral("保存路径")),field("clipboard",QStringLiteral("写入剪贴板"),Kind::Boolean,"false"),result};
    if(type==StepType::RecordInput)return {
        field("recordMouseMove",QStringLiteral("录制鼠标移动过程"),Kind::Boolean,"true"),
        field("prepareSeconds",QStringLiteral("准备时间（秒）"),Kind::Text,"2"),
        field("autoStart",QStringLiteral("自动开始录制"),Kind::Boolean,"true"),
        field("stopIfFail",QStringLiteral("失败后停止"),Kind::Boolean,"true"),
        field("isSuccess",QStringLiteral("是否成功"),Kind::Output),
        field("output",QStringLiteral("录制数据"),Kind::Output)};
    if(type==StepType::PlayInput)return {
        field("data",QStringLiteral("录制数据"),Kind::Multiline,{},true),
        field("speed",QStringLiteral("重放速度"),Kind::Text,"2",true),
        field("stopIfFail",QStringLiteral("失败后停止"),Kind::Boolean,"true"),
        field("isSuccess",QStringLiteral("是否成功"),Kind::Output)};
    if(type==StepType::GetSelectedFiles)return {
        choices("operation",QStringLiteral("操作类型"),{{QStringLiteral("获取选择的文件"),"get"},{QStringLiteral("设置选择的文件"),"set"}}),
        field("paths",QStringLiteral("路径或文件名（每行一条，支持 regex: 和 pinyin:）"),Kind::Multiline),
        field("hWnd",QStringLiteral("指定窗口句柄")),
        field("waitClipboardMs",QStringLiteral("等待剪贴板时间（毫秒）"),Kind::Text,"300"),
        choices("sortBy",QStringLiteral("排序文件列表"),{{QStringLiteral("不排序"),"none"},{QStringLiteral("文件名升序"),"nameAsc"},
            {QStringLiteral("文件名降序"),"nameDesc"},{QStringLiteral("完整路径升序"),"pathAsc"},{QStringLiteral("完整路径降序"),"pathDesc"}}),
        field("stopIfFail",QStringLiteral("失败后停止"),Kind::Boolean,"true"),
        field("isSuccess",QStringLiteral("是否成功"),Kind::Output),
        field("elapsedMs",QStringLiteral("耗时（毫秒）"),Kind::Output),
        field("output",QStringLiteral("路径列表"),Kind::Output),field("firstPath",QStringLiteral("首个路径"),Kind::Output),
        field("names",QStringLiteral("文件(夹)名列表"),Kind::Output),field("firstName",QStringLiteral("单个文件(夹)名"),Kind::Output),
        field("count",QStringLiteral("文件个数"),Kind::Output)};
    if(type==StepType::GetClipboardText||type==StepType::GetClipboardImage||type==StepType::GetClipboardFiles)return {
        field("stopIfFail",QStringLiteral("失败后停止"),Kind::Boolean,"true"),
        field("isSuccess",QStringLiteral("是否成功"),Kind::Output),
        field("elapsedMs",QStringLiteral("耗时（毫秒）"),Kind::Output),
        field("output",type==StepType::GetClipboardText?QStringLiteral("文本结果"):
              type==StepType::GetClipboardImage?QStringLiteral("图片结果"):QStringLiteral("文件路径列表"),Kind::Output)};
    if(type==StepType::StateStorage)return {
        choices("operation",QStringLiteral("操作类型"),{{QStringLiteral("读取动作状态"),"readAction"},{QStringLiteral("写入动作状态"),"writeAction"},
            {QStringLiteral("读取全局状态"),"readGlobal"},{QStringLiteral("写入全局状态"),"writeGlobal"},
            {QStringLiteral("设置徽标文字"),"setBadgeText"},{QStringLiteral("设置徽标图标"),"setBadgeIcon"},
            {QStringLiteral("设置附加的右键菜单项"),"setExtraMenu"}}),
        field("key",QStringLiteral("名称 / 键")),field("default",QStringLiteral("默认值"),Kind::Multiline),
        field("prompt",QStringLiteral("为空时请用户输入"),Kind::Boolean,"false"),field("title",QStringLiteral("用户输入提示")),
        field("value",QStringLiteral("写入值"),Kind::Multiline),field("success",QStringLiteral("是否成功"),Kind::Output),
        field("result",QStringLiteral("值"),Kind::Output),field("empty",QStringLiteral("是否为空"),Kind::Output),
        field("badgeText",QStringLiteral("徽标文字")),field("badgeBackground",QStringLiteral("徽标颜色"),Kind::Text,"#ff0000"),
        field("badgeForeground",QStringLiteral("徽标文字颜色"),Kind::Text,"#ffffff"),field("badgeIcon",QStringLiteral("徽标图标")),
        field("extraMenu",QStringLiteral("附加的右键菜单项"),Kind::Multiline)};
    if(type==StepType::GetDateTime)return {
        choices("source",QStringLiteral("时间来源"),{{QStringLiteral("当前时间"),"now"},{QStringLiteral("从文本转换"),"text"},
            {QStringLiteral("从 Unix 时间戳转换（秒）"),"unixSeconds"},{QStringLiteral("从 Unix 时间戳转换（毫秒）"),"unixMilliseconds"},{QStringLiteral("时间变量"),"variable"}}),
        field("utc",QStringLiteral("使用 UTC 时间"),Kind::Boolean,"false"),field("input",QStringLiteral("待解析文本 / 时间戳"),Kind::Multiline),
        field("variable",QStringLiteral("时间变量"),Kind::Variable),field("parseFormat",QStringLiteral("数据格式")),field("parseCulture",QStringLiteral("语言文化")),
        field("months",QStringLiteral("增加月数"),Kind::Text,"0"),field("days",QStringLiteral("增加天数"),Kind::Text,"0"),
        field("hours",QStringLiteral("增加小时数"),Kind::Text,"0"),field("minutes",QStringLiteral("增加分钟数"),Kind::Text,"0"),field("seconds",QStringLiteral("增加秒数"),Kind::Text,"0"),
        field("format",QStringLiteral("输出文本值格式"),Kind::Text,"yyyy-MM-dd HH:mm:ss"),field("culture",QStringLiteral("输出语言文化")),
        choices("timestampUnit",QStringLiteral("时间戳单位"),{{QStringLiteral("秒"),"seconds"},{QStringLiteral("毫秒"),"milliseconds"}}),
        field("result",QStringLiteral("原始值"),Kind::Output),field("textResult",QStringLiteral("文本值"),Kind::Output),field("timestamp",QStringLiteral("Unix 时间戳"),Kind::Output),
        field("year",QStringLiteral("年"),Kind::Output),field("month",QStringLiteral("月"),Kind::Output),field("day",QStringLiteral("日"),Kind::Output),
        field("hour",QStringLiteral("时"),Kind::Output),field("minute",QStringLiteral("分"),Kind::Output),field("second",QStringLiteral("秒"),Kind::Output),
        field("dayOfWeek",QStringLiteral("周第几天"),Kind::Output),field("dayOfYear",QStringLiteral("年第几天"),Kind::Output)};
    if(type==StepType::SplitText||type==StepType::JoinList){
        QVector<ModuleField> fields{input,field("separator",QStringLiteral("分隔文本"),Kind::Multiline,"\\r\\n"),field("escape",QStringLiteral("转义分隔文本"),Kind::Boolean,"true")};
        if(type==StepType::SplitText)fields.append(field("skipEmpty",QStringLiteral("滤除空值"),Kind::Boolean,"false"));fields.append(result);return fields;
    }
    if(type==StepType::ReplaceText)return {input,choices("operation",QStringLiteral("操作类型"),{{QStringLiteral("普通"),"single"},{QStringLiteral("批量"),"batch"}}),
        field("find",QStringLiteral("查找内容"),Kind::Multiline),field("replacement",QStringLiteral("替换为"),Kind::Multiline),field("pairs",QStringLiteral("批量查找和替换"),Kind::Multiline),
        field("escapeFind",QStringLiteral("转义查找内容"),Kind::Boolean,"false"),field("escapeReplacement",QStringLiteral("转义替换内容"),Kind::Boolean,"false"),
        field("regex",QStringLiteral("使用正则表达式"),Kind::Boolean,"false"),field("ignoreCase",QStringLiteral("忽略大小写"),Kind::Boolean,"false"),
        field("multiline",QStringLiteral("正则多行模式"),Kind::Boolean,"false"),field("singleline",QStringLiteral("正则单行模式"),Kind::Boolean,"false"),result};
    if(type==StepType::ProcessText)return {input,choices("operation",QStringLiteral("处理"),textOperations()),field("index",QStringLiteral("开始位置"),Kind::Text,"0"),
        field("length",QStringLiteral("长度"),Kind::Text,"0"),field("content",QStringLiteral("内容 / 补齐字符"),Kind::Multiline),result};
    if(type==StepType::ListOperation)return {field("list",QStringLiteral("列表变量"),Kind::Variable,{},true),choices("operation",QStringLiteral("操作类型"),listOperations()),
        field("index",QStringLiteral("序号"),Kind::Text,"0"),field("length",QStringLiteral("长度"),Kind::Text,"0"),field("value",QStringLiteral("值"),Kind::Multiline),
        field("list2",QStringLiteral("列表 2"),Kind::Multiline),field("pattern",QStringLiteral("正则表达式")),result,
        field("empty",QStringLiteral("是否为空"),Kind::Output),field("count",QStringLiteral("列表长度"),Kind::Output)};
    if(type==StepType::DictionaryOperation)return {field("dictionary",QStringLiteral("词典变量"),Kind::Variable),choices("operation",QStringLiteral("操作类型"),dictionaryOperations()),
        field("key",QStringLiteral("键")),field("value",QStringLiteral("值 / 查询字符串"),Kind::Multiline),field("ignoreCase",QStringLiteral("忽略键的大小写"),Kind::Boolean,"false"),
        result,field("success",QStringLiteral("是否成功"),Kind::Output)};
    if(type==StepType::ReadTextFile||type==StepType::WriteTextFile){
        auto codecs=QVector<QPair<QString,QString>>{{"UTF-8","utf8"},{"UTF-8 BOM","utf8bom"},{"UTF-16 LE","utf16le"},{"UTF-16 BE","utf16be"},{"GB18030","gb18030"},{QStringLiteral("系统 ANSI"),"system"}};
        if(type==StepType::ReadTextFile)codecs.prepend({QStringLiteral("自动识别 BOM（默认 UTF-8）"),"auto"});
        QVector<ModuleField> fields{field("path",QStringLiteral("文件路径"),Kind::Text,{},true),choices("encoding",QStringLiteral("文件编码"),codecs)};
        fields.append(type==StepType::ReadTextFile?result:field("content",QStringLiteral("内容"),Kind::Multiline));return fields;
    }
    if(type==StepType::CheckPathExists)return {
        field("path",QStringLiteral("路径"),Kind::Text,{},true),field("isExists",QStringLiteral("是否存在"),Kind::Output),
        field("isFile",QStringLiteral("是否为文件"),Kind::Output),field("isFolder",QStringLiteral("是否为文件夹"),Kind::Output),
        field("fileLength",QStringLiteral("文件大小"),Kind::Output),field("createTime",QStringLiteral("创建时间"),Kind::Output),
        field("editTime",QStringLiteral("修改时间"),Kind::Output),field("isHidden",QStringLiteral("是否隐藏"),Kind::Output),
        field("isReadonly",QStringLiteral("是否只读"),Kind::Output),field("fileCount",QStringLiteral("文件数量"),Kind::Output),
        field("lnkTarget",QStringLiteral("快捷方式目标"),Kind::Output),field("lnkArguments",QStringLiteral("快捷方式参数"),Kind::Output),
        field("crc32hash",QStringLiteral("CRC32"),Kind::Output),field("md5hash",QStringLiteral("MD5"),Kind::Output),field("sha1hash",QStringLiteral("SHA1"),Kind::Output),
        field("sha256hash",QStringLiteral("SHA256"),Kind::Output),field("metaData",QStringLiteral("元数据"),Kind::Output)};
    if(type==StepType::CheckProcessExists)return {
        field("process",QStringLiteral("进程名"),Kind::Text,{},true),field("stopIfFail",QStringLiteral("失败后停止"),Kind::Boolean,"true"),
        field("isExists",QStringLiteral("是否存在"),Kind::Output),field("isSuccess",QStringLiteral("是否成功"),Kind::Output),
        field("pid",QStringLiteral("进程 PID"),Kind::Output),field("pidList",QStringLiteral("PID 列表"),Kind::Output),
        field("mainwinTitle",QStringLiteral("主窗口标题"),Kind::Output),field("mainWinHandle",QStringLiteral("主窗口句柄"),Kind::Output),
        field("path",QStringLiteral("程序路径"),Kind::Output),field("startTime",QStringLiteral("启动时间"),Kind::Output)};
    if(type==StepType::GetActiveProcessInfo)return {
        field("stopIfFail",QStringLiteral("失败后停止"),Kind::Boolean,"true"),field("pid",QStringLiteral("进程 PID"),Kind::Output),
        field("procName",QStringLiteral("进程名"),Kind::Output),field("path",QStringLiteral("程序路径"),Kind::Output),
        field("isSuccess",QStringLiteral("是否成功"),Kind::Output)};
    if(type==StepType::GetExplorerPath)return {
        choices("operation",QStringLiteral("操作类型"),{{QStringLiteral("获取路径"),"getPath"},{QStringLiteral("设置路径"),"setPath"}}),
        field("path",QStringLiteral("路径"),Kind::Text),field("output",QStringLiteral("路径列表"),Kind::Output),
        field("lastPath",QStringLiteral("最近访问路径"),Kind::Output),field("isSuccess",QStringLiteral("是否成功"),Kind::Output),
        field("stopIfFail",QStringLiteral("失败后停止"),Kind::Boolean,"true")};
    if(type==StepType::GetWindowTitle)return {
        choices("which",QStringLiteral("目标窗口"),{{QStringLiteral("前台窗口"),"foreground"},{QStringLiteral("查找顶层窗口"),"findWindow"},
            {QStringLiteral("所有顶层窗口"),"top_windows"},{QStringLiteral("句柄指定的窗口"),"fromHwnd"}}),
        field("hWnd",QStringLiteral("窗口句柄")),field("windowName",QStringLiteral("窗口标题")),field("classFilter",QStringLiteral("窗口类名")),
        field("procIdOrName",QStringLiteral("进程名/PID")),field("useRegex",QStringLiteral("使用正则匹配"),Kind::Boolean,"false"),
        field("onlyVisible",QStringLiteral("仅可见窗口"),Kind::Boolean,"true"),field("winRectIncludeInvisibleBorder",QStringLiteral("包含不可见边框"),Kind::Boolean,"false"),
        field("stopIfFail",QStringLiteral("失败后停止"),Kind::Boolean,"true"),field("output",QStringLiteral("输出"),Kind::Output),
        field("handle",QStringLiteral("句柄"),Kind::Output),field("className",QStringLiteral("类名"),Kind::Output),
        field("procName",QStringLiteral("进程名"),Kind::Output),field("pid",QStringLiteral("PID"),Kind::Output),field("path",QStringLiteral("程序路径"),Kind::Output),
        field("isVisible",QStringLiteral("是否可见"),Kind::Output),field("rect",QStringLiteral("窗口位置"),Kind::Output),
        field("rectNoSize",QStringLiteral("窗口位置（不含尺寸）"),Kind::Output),field("showState",QStringLiteral("显示状态"),Kind::Output),
        field("isTopmost",QStringLiteral("是否置顶"),Kind::Output),field("parent",QStringLiteral("父窗口句柄"),Kind::Output),
        field("root",QStringLiteral("根窗口句柄"),Kind::Output),field("rootOwner",QStringLiteral("根所有者句柄"),Kind::Output),
        field("alpha",QStringLiteral("透明度"),Kind::Output),
        field("borderColor",QStringLiteral("边框颜色"),Kind::Output),field("allChildWindows",QStringLiteral("所有子窗口"),Kind::Output)};
    return {};
}
QString validateDataModule(const Step& step)
{
    if(isUtilityModule(step.type))return validateUtilityModule(step);
    if(isSystemModule(step.type))return validateSystemModule(step);
    if(isNetworkModule(step.type))return validateNetworkModule(step);
    if(isVisionModule(step.type))return validateVisionModule(step);
    if(isHostModule(step.type))return validateHostModule(step);
    if(isUiAutomationModule(step.type))return validateUiAutomationModule(step);
    if(step.type==StepType::ScreenCapture){
        const auto source=step.parameters.value("source","screen");
        if(!QStringList{"screen","window","region","captureContext"}.contains(source))return QStringLiteral("截图来源无效。");
        if(!QStringList{"true","false"}.contains(step.parameters.value("clipboard","false")))return QStringLiteral("写入剪贴板选项无效。");
        if(step.parameters.value("path").trimmed().isEmpty()&&step.parameters.value("clipboard","false")!="true")return QStringLiteral("请填写保存路径或选择写入剪贴板。");
        if(source=="region"){
            for(const auto& key:{QStringLiteral("width"),QStringLiteral("height")}){bool ok=false;const auto value=step.parameters.value(key).toInt(&ok);if(!ok||value<=0||value>32768)return QStringLiteral("区域尺寸应为 1–32768 像素。");}
        }
        for(const auto& key:{QStringLiteral("x"),QStringLiteral("y")}){bool ok=false;step.parameters.value(key,"0").toInt(&ok);if(!ok)return QStringLiteral("区域坐标必须是整数。");}
    }
    if(step.type==StepType::StateStorage && stateStorageFieldActive(step.parameters.value("operation","readAction"),"key") &&
       step.parameters.value("key").isEmpty())
        return QStringLiteral("请填写名称 / 键。");
    if(step.type==StepType::RecordInput){
        bool ok=false;const auto seconds=step.parameters.value("prepareSeconds","2").toDouble(&ok);
        if(!ok||!std::isfinite(seconds)||seconds<0||seconds>60)return QStringLiteral("准备时间应为 0–60 秒。");
    }
    if(step.type==StepType::PlayInput){
        bool ok=false;const auto speed=step.parameters.value("speed","2").toDouble(&ok);
        if(!ok||!std::isfinite(speed)||speed<=0||speed>100)return QStringLiteral("重放速度应大于 0 且不超过 100。");
        QVector<InputRecordEvent> ignored;QString parseError;
        if(!decodeInputRecord(step.parameters.value("data"),ignored,parseError))return parseError;
    }
    if(step.type==StepType::ZipArchive){
        const auto operation=step.parameters.value("operation","create");
        if(!QStringList{"create","extract"}.contains(operation))return QStringLiteral("Zip 操作无效。");
        for(const auto& key:{QStringLiteral("includeFolder"),QStringLiteral("overwrite"),QStringLiteral("ignoreOverwriteFailure"),QStringLiteral("showProgress"),QStringLiteral("stopIfFail")})
            if(!QStringList{"true","false"}.contains(step.parameters.value(key,key=="overwrite"?QStringLiteral("true"):key=="stopIfFail"?QStringLiteral("true"):QStringLiteral("false"))))return QStringLiteral("Zip 选项无效：%1").arg(key);
        bool levelOk=false;const int level=step.parameters.value("level","5").toInt(&levelOk);
        if(!levelOk||level<0||level>9)return QStringLiteral("压缩级别应为 0–9。");
        if(step.parameters.value("password").size()>256||step.parameters.value("comment").size()>65536)return QStringLiteral("Zip 密码或备注过长。");
        if(operation=="create"){
            const auto lines=step.parameters.value("source").split(QRegularExpression(QStringLiteral("[\\r\\n]+")),Qt::SkipEmptyParts);
            if(lines.isEmpty())return QStringLiteral("请填写至少一个源路径。");
            for(const auto& raw:lines)if(!QFileInfo::exists(raw.trimmed()))return QStringLiteral("源路径不存在：%1").arg(raw.trimmed());
        }else{
            const auto zip=step.parameters.value("zipPath").trimmed();
            if(zip.isEmpty()||!QFileInfo(zip).isFile())return QStringLiteral("请填写存在的 Zip 文件路径。");
            if(step.parameters.value("targetPath").trimmed().isEmpty())return QStringLiteral("请填写解压目标路径。");
        }
    }
    if(step.type==StepType::RunAction){
        const auto op=step.parameters.value("operation","run");
        if(runActionFieldActive(op,"selector") && step.parameters.value("selector").trimmed().isEmpty())
            return QStringLiteral("请填写目标动作。");
        QStringList outputs;
        for(const auto& f:dataModuleFields(step.type)){
            const auto value=step.parameters.value(f.key,f.initial);
            if(f.kind==Kind::Boolean && value!="true" && value!="false")
                return QStringLiteral("选项需要布尔值：%1").arg(f.label);
            if(f.kind==Kind::Output && !value.isEmpty()){
                if(!runActionFieldActive(op,f.key,step.parameters.value("wait")!="false"))
                    return QStringLiteral("当前操作不支持输出：%1").arg(f.label);
                outputs.append(value);
            }
        }
        if(outputs.removeDuplicates())return QStringLiteral("每个输出需要使用不同的变量。");
    }
    if(step.type==StepType::SearchControl){
        const auto mode=applicationOperationKey(step.parameters.value("operation","show"));
        const bool dynamic=isDynamicOperation(mode);
        if(mode=="FloatAction"){
            const auto pos=step.parameters.value("position").trimmed();
            QPoint point;
            if(!pos.startsWith('{') && !pos.startsWith("$$") && !pos.startsWith("$=") && !parseFloatPosition(pos,point))
                return QStringLiteral("请按 left,top 格式填写整数坐标。");
        }
        if((mode=="specified" || mode=="editAction" || mode=="GetActionInfo" || mode=="FloatAction") &&
           step.parameters.value("selector").trimmed().isEmpty())
            return mode=="GetActionInfo" ? QStringLiteral("请填写动作 ID。") : QStringLiteral("请填写动作 ID 或名称。");
        if(mode=="page" && step.parameters.value("pageId").trimmed().isEmpty())
            return QStringLiteral("请填写动作页 ID。");
        if((mode=="scene" || mode=="lockedScene") && step.parameters.value("profile").trimmed().isEmpty())
            return QStringLiteral("请填写场景标识。");
        if(!QStringList{"true","false"}.contains(step.parameters.value("stopIfFail","true")))
            return QStringLiteral("失败后停止选项无效。");
        QStringList bindings{step.parameters.value("isSuccess"),step.parameters.value("errorMessage")};
        if(dynamic || mode=="GetActionInfo")bindings << step.parameters.value("actionTitle") << step.parameters.value("actionIcon");
        bindings.removeAll(QString());
        if(bindings.removeDuplicates())return QStringLiteral("每个输出需要使用不同的变量。");
        if(dynamic || mode=="panel") for(const auto* key:{"atCursor","activateWindow"})
            if(step.parameters.contains(key) && !QStringList{"true","false"}.contains(step.parameters.value(key)))
                return QStringLiteral("显示面板选项无效。");
    }
    if(step.type==StepType::SelectFileInExplorer){
        if(!QStringList{"true","false"}.contains(step.parameters.value("selectFile","true")))return QStringLiteral("选中文件选项无效。");
        const auto path=step.parameters.value("path").trimmed();
        if(path.isEmpty()||!QFileInfo::exists(path))return QStringLiteral("文件或文件夹不存在：%1").arg(path);
    }
    if(step.type==StepType::SelectFile||step.type==StepType::SelectFolder){
        if(!QStringList{"true","false"}.contains(step.parameters.value("multiple","false")))return QStringLiteral("多选选项无效。");
        if(step.type==StepType::SelectFolder&&step.parameters.value("multiple","false")=="true")return QStringLiteral("文件夹选择不支持多选。");
        if(step.type==StepType::SelectFile){
            if(!QStringList{"open","openMultiple","save"}.contains(filePickerOperation(step)))return QStringLiteral("文件选择操作无效。");
            const auto filter=step.parameters.value("filter");
            if(!filter.startsWith("$$")&&!filter.startsWith("$=")&&!filter.startsWith('{')){
                QStringList filters;QString filterError;if(!filePickerFilters(filter,filters,filterError))return filterError;
            }
        }else {
            if(!QStringList{"true","false"}.contains(step.parameters.value("cancelStops","false")))return QStringLiteral("取消后停止选项无效。");
            if(!QStringList{"true","false"}.contains(step.parameters.value("showOpenFolders","false")))return QStringLiteral("显示已打开文件夹选项无效。");
        }
    }
    if(step.type==StepType::GetClipboardText||step.type==StepType::GetClipboardImage||step.type==StepType::GetClipboardFiles||step.type==StepType::GetSelectedFiles){
        if(!QStringList{"true","false"}.contains(step.parameters.value("stopIfFail","true")))
            return QStringLiteral("失败后停止选项需要 true 或 false。");
    }
    if(step.type==StepType::GetSelectedFiles){
        if(!QStringList{"none","nameAsc","nameDesc","pathAsc","pathDesc"}.contains(step.parameters.value("sortBy","none")))
            return QStringLiteral("文件列表排序方式无效。");
    }
    if(step.type==StepType::WriteClipboard&&!QStringList{"auto","html","text","image","clear","clearHistory","custom","csv","rtf"}.contains(step.parameters.value("type","auto")))
        return QStringLiteral("剪贴板类型无效。");
    if(step.type==StepType::ReadFile&&!QStringList{"auto","text","image"}.contains(step.parameters.value("type","auto")))
        return QStringLiteral("读取类型无效。");
    if(step.type==StepType::GetImageInfo){
        if(!QStringList{"var","file"}.contains(step.parameters.value("sourceType","var")))return QStringLiteral("图片来源无效。");
        if(step.parameters.value("sourceType","var")=="file"&&step.parameters.value("bmpFile").trimmed().isEmpty())return QStringLiteral("请填写图片文件路径。");
        if(!QStringList{"true","false"}.contains(step.parameters.value("autoRotate","false")))return QStringLiteral("自动旋转选项无效。");
        if(!QStringList{"true","false"}.contains(step.parameters.value("stopIfFail","true")))return QStringLiteral("失败后停止选项无效。");
    }
    if(step.type==StepType::WriteImageFile){
        bool ok=false;const int quality=step.parameters.value("quality","95").toInt(&ok);
        if(!ok||quality<10||quality>100)return QStringLiteral("图片质量应为 10–100 的整数。");
        if(!QStringList{"true","false"}.contains(step.parameters.value("stopIfFail","true")))return QStringLiteral("失败后停止选项无效。");
    }
    if(step.type==StepType::ImageBase64){
        const auto operation=step.parameters.value("operation","imgToBase64");
        if(!QStringList{"imgToBase64","base64ToImg"}.contains(operation))return QStringLiteral("转换方向无效。");
        if(operation=="base64ToImg"&&step.parameters.value("base64").trimmed().isEmpty())return QStringLiteral("请填写 Base64 字符串。");
        if(operation=="imgToBase64"&&step.parameters.value("img").trimmed().isEmpty())return QStringLiteral("请填写图片变量或文件路径。");
        if(!QStringList{"true","false"}.contains(step.parameters.value("addHeader","true")))return QStringLiteral("data URI 头选项无效。");
    }
    if(step.type==StepType::ImageProcess){
        const auto type=step.parameters.value("type","Clone");
        if(!QStringList{"Clone","Invert","GrayScale","Rotate","resize_percent","resize_pixel", "Brightness", "Contrast",
                "Saturation", "Alpha", "Flip", "Filter", "Filters", "GenerateIco"}.contains(type))return QStringLiteral("图片处理方式无效。");
        if(type=="Rotate"){
            bool ok=false;const auto degree=step.parameters.value("rotation","0").toInt(&ok);
            if(!ok||!((degree>=0&&degree<=7)||degree==99||degree%90==0))
                return QStringLiteral("旋转方式应为 0–7 或 99，也支持旧项目的 90° 整数倍角度。");
        }
        if(type=="resize_percent"){
            bool ok=false;const auto percent=step.parameters.value("resizePercent","50").toDouble(&ok);
            if(!ok||!std::isfinite(percent)||percent<1||percent>10000)return QStringLiteral("缩放百分比应为 1–10000。");
        }
        if(type=="resize_pixel")for(const auto& key:{QStringLiteral("maxWidth"),QStringLiteral("maxHeight")}){
            bool ok=false;const auto dimension=step.parameters.value(key,"0").toInt(&ok);
            if(!ok||dimension<0||dimension>32768)return QStringLiteral("最大宽高应为 0–32768 像素。");
        }
        if(type=="Brightness"||type=="Contrast"||type=="Saturation"){
            bool ok=false;const int adjustment=step.parameters.value("adjustment","0").toInt(&ok);
            if(!ok||adjustment<-100||adjustment>100)return QStringLiteral("调整量应为 -100 至 100 的整数。");
        }
        if(type=="Alpha"){
            bool ok=false;const int alpha=step.parameters.value("alpha","100").toInt(&ok);
            if(!ok||alpha<0||alpha>100)return QStringLiteral("不透明度应为 0 至 100 的整数。");
        }
        if(type=="Filters"){
            const auto lines=step.parameters.value("filterParams",
                QStringLiteral("Brightness:0\nContrast:0\nSaturation:0")).split(
                    QRegularExpression(QStringLiteral("[\\r\\n]+")),Qt::SkipEmptyParts);
            const QMap<QString,QString> names{{"filter","Filter"},{"brightness","Brightness"},
                {"contrast","Contrast"},{"saturation","Saturation"},{"alpha","Alpha"},
                {"flip","Flip"},{"load","Load"},{"reset","Reset"},{"save","Save"},
                {"autorotate","AutoRotate"},{"constrain","Constrain"},{"resize","Resize"},
                {"resizeex","ResizeEx"},{"rotate","Rotate"},{"crop","Crop"},
                {"pixelate","Pixelate"},{"hue","Hue"},{"threshold","Threshold"},
                {"whitethreshold","WhiteThreshold"},{"backgroundcolor","BackgroundColor"},
                {"format","Format"},{"quality","Quality"},{"gamma","Gamma"},
                {"clearmetadata","ClearMetaData"},{"detectedges","DetectEdges"},
                {"entropycrop","EntropyCrop"},{"gaussianblur","GaussianBlur"},
                {"gaussiansharpen","GaussianSharpen"},{"roundedcorners","RoundedCorners"},
                {"replacecolor","ReplaceColor"},{"mask","Mask"},{"tint","Tint"},
                {"resolution","Resolution"},{"overlay","Overlay"},{"vignette","Vignette"},
                {"watermark","Watermark"},{"deskew","Deskew"}};
            for(const auto& rawLine:lines){
                const auto line=rawLine.trimmed();
                if(line.isEmpty()||line.startsWith("//"))continue;
                const auto separator=line.indexOf(QLatin1Char(':'));
                if(separator<=0)return QStringLiteral("滤镜步骤格式无效，应为名称:参数。");
                const auto name=line.left(separator).trimmed().toLower();
                const auto value=line.mid(separator+1).trimmed();const auto method=names.value(name);
                if(method.isEmpty())return QStringLiteral("滤镜步骤名称无效：%1").arg(name);
                bool ok=false;
                if(method=="Flip"){
                    bool direction=false;
                    if(!ExecutionContext::boolean(value,direction))return QStringLiteral("Flip 参数需要布尔值。");
                }else if(method=="Filter"){
                    const int index=value.toInt(&ok);
                    if(!ok||index<0||index>9)return QStringLiteral("Filter 参数必须为 0 至 9。");
                }else if(method=="Alpha"){
                    const double alpha=value.toDouble(&ok);
                    if(!ok||!std::isfinite(alpha)||alpha<0||alpha>100)return QStringLiteral("Alpha 参数必须为 0 至 100。");
                }else if(method=="AutoRotate"||method=="ClearMetaData"){
                    bool enabled=false;
                    if(!value.isEmpty()&&!ExecutionContext::boolean(value,enabled))return QStringLiteral("%1 参数需要布尔值。").arg(method);
                }else if(method=="Brightness"||method=="Contrast"||method=="Saturation"){
                    const double number=value.toDouble(&ok);
                    if(!ok||!std::isfinite(number)||number<-100||number>100)
                        return QStringLiteral("%1 参数必须为 -100 至 100。").arg(method);
                }else if(method=="Gamma"){
                    const double number=value.toDouble(&ok);
                    if(!ok||!std::isfinite(number)||number<.1||number>5)
                        return QStringLiteral("Gamma 参数必须为 0.1 至 5。");
                }else if(method=="Quality"||method=="Threshold"||method=="WhiteThreshold"){
                    const int number=value.toInt(&ok);
                    if(!ok||number<0||number>100)return QStringLiteral("%1 参数必须为 0 至 100 的整数。").arg(method);
                }else if(method=="Format"){
                    if(!QStringList{"png","jpg","jpeg","bmp","gif","tiff"}.contains(value.toLower()))
                        return QStringLiteral("不支持的图片格式：%1").arg(value);
                }else if(method=="Rotate"){
                    const double number=value.toDouble(&ok);
                    if(!ok||!std::isfinite(number))return QStringLiteral("Rotate 参数必须为数字。");
                }else if(method=="Crop"){
                    const auto parts=value.split(QRegularExpression(QStringLiteral("[,，;； ]+")),Qt::SkipEmptyParts);
                    if(parts.size()!=4||std::any_of(parts.cbegin(),parts.cend(),[](const QString& part){bool valid=false;const int n=part.toInt(&valid);return !valid||n<0;}))
                        return QStringLiteral("Crop 参数需要 x,y,width,height。");
                }else if(method=="Pixelate"){
                    const int block=value.section(QRegularExpression(QStringLiteral("[;；]")),0,0).toInt(&ok);
                    if(!ok||block<1||block>512)return QStringLiteral("Pixelate 参数必须为 1 至 512 的整数。");
                }else if(method=="Hue"){
                    const int degrees=value.section(QRegularExpression(QStringLiteral("[,，;；]")),0,0).toInt(&ok);
                    if(!ok||degrees<-360||degrees>360)return QStringLiteral("Hue 参数必须为 -360 至 360 的整数。");
                }else if(method=="BackgroundColor"){
                    if(!QColor(value).isValid())return QStringLiteral("背景颜色无效。");
                }else if(method=="Deskew"){
                    if(!value.isEmpty())return QStringLiteral("Deskew 不接受参数。");
                }else if(method=="EntropyCrop"){
                    if(!value.isEmpty()){
                        const int threshold=value.toInt(&ok);if(!ok||threshold<0||threshold>255)return QStringLiteral("EntropyCrop 参数必须为 0 至 255。");
                    }
                }else if(method=="DetectEdges"){
                    const auto parts=value.split(QRegularExpression(QStringLiteral("[,;，； ]+")),Qt::SkipEmptyParts);
                    const int filter=parts.value(0).toInt(&ok);bool gray=false;
                    if(parts.size()!=2||!ok||filter<0||filter>8||!ExecutionContext::boolean(parts[1],gray))return QStringLiteral("DetectEdges 参数需要 filter,grayscale。");
                }else if(method=="RoundedCorners"){
                    const auto parts=value.split(QRegularExpression(QStringLiteral("[,;，； ]+")),Qt::SkipEmptyParts);
                    if(parts.size()!=1&&parts.size()!=5)return QStringLiteral("RoundedCorners 参数需要 radius 或 radius,四个角。");
                    const int radius=parts.value(0).toInt(&ok);if(!ok||radius<0)return QStringLiteral("RoundedCorners 半径无效。");
                    for(int index=1;index<parts.size();++index){bool corner=false;if(!ExecutionContext::boolean(parts[index],corner))return QStringLiteral("RoundedCorners 角选项需要布尔值。");}
                }else if(method=="ReplaceColor"){
                    const auto parts=value.split(QRegularExpression(QStringLiteral("[;；]")),Qt::KeepEmptyParts);
                    if(parts.size()<2||!QColor(parts[0]).isValid()||!QColor(parts[1]).isValid())return QStringLiteral("ReplaceColor 参数需要 源颜色;目标颜色;容差。");
                    if(parts.size()>2&&!parts[2].trimmed().isEmpty()){const int tolerance=parts[2].toInt(&ok);if(!ok||tolerance<0||tolerance>255)return QStringLiteral("ReplaceColor 容差应为 0 至 255。");}
                }else if(method=="Tint"){
                    if(!QColor(value).isValid())return QStringLiteral("Tint 颜色无效。");
                }else if(method=="Resolution"){
                    bool pointOk=false;imagePoint(value,&pointOk);if(!pointOk)return QStringLiteral("Resolution 参数需要水平和垂直分辨率。");
                }else if(method=="Overlay"||method=="Mask"){
                    if(value.section(QRegularExpression(QStringLiteral("[;；]")),0,0).trimmed().isEmpty())return QStringLiteral("%1 需要图片路径。").arg(method);
                }else if(method=="Watermark"){
                    if(value.split(QLatin1Char(';'),Qt::KeepEmptyParts).size()<10)return QStringLiteral("Watermark 参数需要 10 个分号分隔字段。");
                }else if(method=="GaussianBlur"||method=="GaussianSharpen"||method=="Vignette"){
                    if(value.isEmpty())return QStringLiteral("%1 需要参数。").arg(method);
                }else if(method=="Load"||method=="Save"){
                    if(value.isEmpty())return QStringLiteral("%1 需要文件路径。").arg(method);
                }else if(method=="Reset"){
                    if(!value.isEmpty())return QStringLiteral("Reset 不接受参数。");
                }else if(method=="Resize"||method=="Constrain"||method=="ResizeEx"){
                    const auto dimensions=value.split(QRegularExpression(QStringLiteral("[,，xX ]+")),Qt::SkipEmptyParts);
                    bool validWidth=false,validHeight=dimensions.size()==1;
                    const int width=dimensions.value(0).toInt(&validWidth);
                    const int height=dimensions.size()>1?dimensions.value(1).toInt(&validHeight):0;
                    if(dimensions.isEmpty()||dimensions.size()>2||!validWidth||width<=0
                        ||(dimensions.size()>1&&(!validHeight||height<=0))
                        ||((method=="Constrain"||method=="ResizeEx")&&dimensions.size()!=2))
                        return QStringLiteral("%1 尺寸参数无效。").arg(method);
                }
            }
        }
        if(type=="Filter"){
            bool ok=false;const int filter=step.parameters.value("filterIndex","0").toInt(&ok);
            if(!ok||filter<0||filter>9)return QStringLiteral("内置滤镜序号应为 0 至 9。");
        }
        if(type=="Flip"&&!QStringList{"true","false"}.contains(step.parameters.value("flipHorizontal","true")))
            return QStringLiteral("翻转方向选项无效。");
        if(type=="Filters"&&step.parameters.value("filterParams",QStringLiteral("Brightness:0\nContrast:0\nSaturation:0")).trimmed().isEmpty())
            return QStringLiteral("请填写至少一个滤镜步骤。");
        if(type=="GenerateIco"){
            if(step.parameters.value("iconFilePath").trimmed().isEmpty())return QStringLiteral("请填写图标文件完整路径。");
            if(step.parameters.value("iconSize","256,48,32,16").trimmed().isEmpty())return QStringLiteral("请填写图标尺寸。");
        }
        if(!QStringList{"true","false"}.contains(step.parameters.value("stopIfFail","true")))return QStringLiteral("失败后停止选项无效。");
    }
    if(step.type==StepType::GetWindowTitle&&step.parameters.value("useRegex","false")=="true"){
        for(const auto& key:{QStringLiteral("windowName"),QStringLiteral("classFilter"),QStringLiteral("procIdOrName")}){
            const auto pattern=step.parameters.value(key);if(pattern.isEmpty())continue;
            const QRegularExpression expression(pattern);if(!expression.isValid())return QStringLiteral("正则表达式无效：%1").arg(expression.errorString());
        }
    }
    for(const auto& f:dataModuleFields(step.type)){
        const auto value=step.parameters.value(f.key,f.initial);
        if(f.required&&value.isEmpty())return QStringLiteral("请填写%1。").arg(f.label);
        if(f.kind==Kind::Variable||f.kind==Kind::Output){if(!value.isEmpty()&&!validVariableName(value))return QStringLiteral("变量名称无效：%1").arg(value);}
        if(f.kind==Kind::Choice){
            const bool operation=step.type==StepType::SearchControl && f.key=="operation";
            if(operation && isDynamicOperation(value))continue;
            const auto key=operation ? applicationOperationKey(value) : value;
            bool valid=false;
            for(const auto& choice:f.choices)if(choice.second==key){valid=true;break;}
            if(!valid)return QStringLiteral("选项无效：%1").arg(f.label);
        }
    }return {};
}
bool executeDataModule(const Step& step,ExecutionContext& context,QString& error,const ModuleServices& services)
{
    if(isUtilityModule(step.type))return executeUtilityModule(step,context,error,services);
    if(isSystemModule(step.type))return executeSystemModule(step,context,error,services);
    if(isNetworkModule(step.type))return executeNetworkModule(step,context,error,services);
    if(isVisionModule(step.type))return executeVisionModule(step,context,error,services);
    if(isHostModule(step.type))return executeHostModule(step,context,error,services);
    if(isUiAutomationModule(step.type))return executeUiAutomationModule(step,context,error,services);
    error.clear();Operation op(step,context,error);QVariant result;const auto kind=step.type;
    if(kind==StepType::RunAction)return op.fail(QStringLiteral("请在组合动作执行器中运行此步骤。"));
    if(kind==StepType::ZipArchive){
        const auto validation=validateDataModule(step);if(!validation.isEmpty())return op.fail(validation);
        const auto operation=op.raw("operation");const auto tool=zipToolPath();
        if(tool.isEmpty())return op.fail(QStringLiteral("未找到 7z.exe，无法执行 Zip 压缩打包。"));
        QStringList args;QString zipPath=op.text("zipPath").trimmed();QString targetPath=op.text("targetPath").trimmed();
        const auto password=op.text("password");const auto comment=op.text("comment");
        const bool stopIfFail=op.flag("stopIfFail");if(!op.ok)return false;
        const auto finishFailure=[&](const QString& message,const QString& outputPath=QString()){
            if(stopIfFail)return op.fail(message);
            auto next=context;
            const auto successTarget=op.raw("isSuccess");
            if(!successTarget.isEmpty()&&!next.assign(successTarget,false,error))return false;
            const auto resultTarget=op.raw("result");
            if(!resultTarget.isEmpty()&&!outputPath.isEmpty()&&!next.assign(resultTarget,outputPath,error))return false;
            context=std::move(next);error.clear();return true;
        };
        if(operation=="create"){
            const auto sourceLines=op.text("source").split(QRegularExpression(QStringLiteral("[\\r\\n]+")),Qt::SkipEmptyParts);
            if(zipPath.isEmpty()||zipPath==QStringLiteral(".")){
                const auto first=QFileInfo(sourceLines.first().trimmed());
                const auto base=zipPath==QStringLiteral(".")?first.absolutePath():QDir::tempPath();
                const auto stem=first.completeBaseName().isEmpty()?QStringLiteral("archive"):first.completeBaseName();
                zipPath=QDir(base).filePath(stem+QStringLiteral(".zip"));
            }
            if(QFileInfo(zipPath).isDir())return finishFailure(QStringLiteral("Zip 文件路径不能是目录。"),zipPath);
            if(!QDir().mkpath(QFileInfo(zipPath).absolutePath()))return finishFailure(QStringLiteral("无法创建 Zip 文件所在目录。"),zipPath);
            args={QStringLiteral("a"),QStringLiteral("-tzip"),QStringLiteral("-mx%1").arg(op.raw("level"))};
            if(!password.isEmpty())args.append(QStringLiteral("-p%1").arg(password));
            args.append(QDir::toNativeSeparators(zipPath));
            const bool includeFolder=op.flag("includeFolder");
            for(const auto& raw:sourceLines){const auto source=QDir::toNativeSeparators(raw.trimmed());
                if(sourceLines.size()==1&&QFileInfo(source).isDir()&&!includeFolder)args.append(QDir(source).filePath(QStringLiteral("*")));
                else args.append(source);
            }
        }else{
            const auto rawTarget=targetPath;
            if(rawTarget==QStringLiteral("."))targetPath=QFileInfo(zipPath).absolutePath();
            else if(rawTarget==QStringLiteral("*"))targetPath=QDir(QFileInfo(zipPath).absolutePath()).filePath(QFileInfo(zipPath).completeBaseName());
            if(!QDir().mkpath(targetPath))return finishFailure(QStringLiteral("无法创建解压目标目录：%1").arg(targetPath),targetPath);
            const bool overwrite=op.raw("overwrite")==QStringLiteral("true");
            const bool ignoreOverwriteFailure=op.raw("ignoreOverwriteFailure")==QStringLiteral("true");
            args={QStringLiteral("x"),QDir::toNativeSeparators(zipPath),QStringLiteral("-o%1").arg(QDir::toNativeSeparators(targetPath)),
                overwrite&&!ignoreOverwriteFailure?QStringLiteral("-aoa"):QStringLiteral("-aos")};
            if(!password.isEmpty())args.append(QStringLiteral("-p%1").arg(password));
        }
        if(op.raw("showProgress")!=QStringLiteral("true")){args.append(QStringLiteral("-bso0"));args.append(QStringLiteral("-bsp0"));}
        QString processOutput;bool ok=runZipProcess(tool,args,services.cancelled,processOutput);
        if(ok&&operation=="create"&&!comment.isEmpty()){
            QString commentError;
            if(!setZipComment(zipPath,comment.toUtf8(),commentError)){ok=false;processOutput=commentError;}
        }
        if(!ok){
            const auto message=processOutput.trimmed().isEmpty()?QStringLiteral("Zip 操作失败。"):QStringLiteral("Zip 操作失败：%1").arg(processOutput.trimmed().left(700));
            return finishFailure(message,operation=="create"?zipPath:targetPath);
        }
        auto next=context;const auto successTarget=op.raw("isSuccess");
        if(!successTarget.isEmpty()&&!next.assign(successTarget,true,error))return false;
        const auto resultTarget=op.raw("result");const auto outputPath=operation=="create"?zipPath:targetPath;
        if(!resultTarget.isEmpty()&&!next.assign(resultTarget,outputPath,error))return false;
        context=std::move(next);return true;
    }
    if(kind==StepType::SearchControl){
        const auto validation=validateDataModule(step);
        if(!validation.isEmpty())return op.fail(validation);
        if(services.cancelled && services.cancelled())return op.fail(QStringLiteral("已取消。"));
        ApplicationControlResult details;
        auto operation=op.raw("operation");
        const auto invoke=[&]() -> bool {
            if(!services.controlApplication) return op.fail(QStringLiteral("当前执行环境不支持控制应用，请在普通动作或结果回调中使用。"));
            using Mode=ApplicationControlRequest::Mode;
            static const QMap<QString,Mode> modes{
                {"show",Mode::Show},{"close",Mode::Close},{"current",Mode::Current},{"specified",Mode::Specified},
                {"panel",Mode::Panel},{"circle",Mode::Circle},{"settings",Mode::Settings},{"manager",Mode::Manager},
                {"page",Mode::Page},{"scene",Mode::Scene},{"lockedScene",Mode::LockedScene},{"toggleLock",Mode::ToggleLock},
                {"editAction",Mode::EditAction},{"GetActionInfo",Mode::GetActionInfo},{"ToggleFloatButtons",Mode::ToggleFloatButtons},
                {"FloatAction",Mode::FloatAction},{"closeFloatButtons",Mode::CloseFloatButtons},
                {"togglePause",Mode::TogglePause},{"stopAllActions",Mode::StopAllActions},{"clipboardMenu",Mode::ClipboardMenu},
                {"ResetKeyboard",Mode::ResetKeyboard},{"showDashboardWindow",Mode::Dashboard},
                {"toggleTextFloatWindow",Mode::ToggleTextFloat},{"runLastAction",Mode::RunLastAction}
            };
            // A literal key always wins over a workflow variable of the same name.
            if(isDynamicOperation(operation)){
                operation=op.text("operation").trimmed();
                if(!op.ok)return false;
            }
            operation=applicationOperationKey(operation);
            const auto found=modes.constFind(operation);
            if(found==modes.cend())return op.fail(QStringLiteral("应用操作无效。"));
            ApplicationControlRequest request;
            request.target=services.targetWindow;
            request.mode=found.value();
            switch(request.mode){
            case Mode::RunLastAction:
                request.callerId=services.actionId;
                request.cancelled=services.cancelled;
                break;
            case Mode::ToggleFloatButtons: {
                using Visibility=ApplicationControlRequest::FloatVisibility;
                const auto value=op.raw("visibility");
                if(value=="hide")request.visibility=Visibility::Hidden;
                else if(value=="show")request.visibility=Visibility::Shown;
                else if(value=="toggle")request.visibility=Visibility::Toggle;
                break;
            }
            case Mode::Panel:
                request.atCursor=op.flag("atCursor");
                request.activateWindow=op.flag("activateWindow");
                break;
            case Mode::Page:
                request.selector=op.text("pageId").trimmed();
                if(request.selector.isEmpty())return op.fail(QStringLiteral("请填写动作页 ID。"));
                break;
            case Mode::Scene: case Mode::LockedScene: case Mode::Manager: case Mode::Circle: case Mode::Dashboard:
                request.selector=op.text("profile").trimmed();
                if(request.selector.isEmpty() && (request.mode==Mode::Scene || request.mode==Mode::LockedScene))
                    return op.fail(QStringLiteral("请填写场景标识。"));
                break;
            case Mode::FloatAction:
                if(!parseFloatPosition(op.text("position"),request.position))
                    return op.fail(QStringLiteral("请按 left,top 格式填写整数坐标。"));
                [[fallthrough]];
            case Mode::EditAction: case Mode::GetActionInfo:
                request.selector=op.text("selector").trimmed();
                if(request.selector.isEmpty())return op.fail(request.mode==Mode::GetActionInfo
                    ? QStringLiteral("请填写动作 ID。") : QStringLiteral("请填写动作 ID 或名称。"));
                break;
            case Mode::Current: case Mode::Specified: case Mode::Show:
                if(request.mode==Mode::Current) request.selector=services.actionId;
                if(request.mode==Mode::Specified){
                    request.selector=op.text("selector").trimmed();
                    if(request.selector.isEmpty())return op.fail(QStringLiteral("请填写实时搜索动作 ID 或名称。"));
                }
                request.query=op.text("input");
                break;
            case Mode::TogglePause: case Mode::StopAllActions: case Mode::ClipboardMenu: case Mode::ResetKeyboard: case Mode::ToggleTextFloat:
            case Mode::Close: case Mode::Settings: case Mode::ToggleLock: case Mode::CloseFloatButtons:
                break;
            }
            if(!op.ok)return false;
            return services.controlApplication(request,details,error);
        };
        const bool success=invoke();
        if(services.cancelled && services.cancelled())return op.fail(QStringLiteral("已取消。"));
        if(!success && error.isEmpty())error=QStringLiteral("应用操作失败。");
        if(!success && op.raw("stopIfFail")=="true")return false;
        const auto message=success ? QString() : error;
        error.clear();
        auto next=context;
        Operation outputs(step,next,error);
        if(!outputs.output("isSuccess",success) || !outputs.output("errorMessage",message))return false;
        if(operation=="GetActionInfo" &&
           (!outputs.output("actionTitle",success ? details.actionTitle : QString()) ||
            !outputs.output("actionIcon",success ? details.actionIcon : QString())))return false;
        context=std::move(next);
        return true;
    }
    if(kind==StepType::SelectFileInExplorer){
        const auto path=op.text("path");if(!op.ok)return false;
        const bool selectFile=op.flag("selectFile");if(!op.ok)return false;
        const QFileInfo target(path);
        if(path.trimmed().isEmpty() || !target.exists()){
            if(!op.output("isSuccess",false))return false;
            return op.fail(QStringLiteral("文件或文件夹不存在：%1").arg(path));
        }
        QStringList args;
        if(selectFile && target.isFile())
            args.append(QStringLiteral("/select,%1").arg(QDir::toNativeSeparators(target.absoluteFilePath())));
        else
            args.append(QDir::toNativeSeparators(target.isDir()?target.absoluteFilePath():target.absolutePath()));
        QString failure;
        bool launched=false;
        if(services.launchExplorer) launched=services.launchExplorer(args,failure);
        else {
            QProcess process;
            process.setProgram(QStringLiteral("explorer.exe"));
            process.setArguments(args);
            launched=process.startDetached();
            if(!launched) failure=process.errorString();
        }
        if(!launched){
            if(!op.output("isSuccess",false))return false;
            return op.fail(failure.isEmpty()?QStringLiteral("无法启动资源管理器。"):failure);
        }
        return op.output("isSuccess",true);
    }
    if(kind==StepType::SelectFile||kind==StepType::SelectFolder){
        const auto validation=validateDataModule(step);if(!validation.isEmpty())return op.fail(validation);
        const bool folder=kind==StepType::SelectFolder;
        const auto operation=folder?QStringLiteral("open"):filePickerOperation(step);
        const bool multiple=operation=="openMultiple",save=operation=="save";
        const auto title=op.text("title"),initial=op.text("initialPath");
        QString filter,extension,initialFile;
        if(!folder){filter=op.text("filter");extension=op.text("defaultExtension").trimmed();initialFile=op.text("initialFileName");}
        const bool cancelStops=folder?op.flag("cancelStops"):op.raw("isSuccess").isEmpty();if(!op.ok)return false;
        QStringList filters;if(!filePickerFilters(filter,filters,error))return false;
        if(extension.startsWith('.'))extension.remove(0,1);
        if(extension.contains(QRegularExpression("[\\\\/:*?\"<>|\\s]")))return op.fail(QStringLiteral("默认扩展名无效。"));
        if(services.cancelled&&services.cancelled())return op.fail(QStringLiteral("操作已取消。"));
        bool cancelled=false;
        auto execPicker=[&](QDialog& dialog){
            QTimer cancellationTimer;
            if(services.cancelled){
                QObject::connect(&cancellationTimer,&QTimer::timeout,&dialog,[&]{
                    if(services.cancelled()){cancelled=true;dialog.reject();}
                });
                cancellationTimer.start(50);
            }
            return dialog.exec();
        };
        QStringList selected;
        bool accepted=false,browse=true;
        if(folder&&op.flag("showOpenFolders")){
            const auto candidates=services.openedFolders?services.openedFolders():openedExplorerPaths();
            QStringList paths;
            for(const auto& candidate:candidates){
                const QFileInfo info(candidate);
                if(!info.isAbsolute()||!info.isDir())continue;
                const auto path=QDir::cleanPath(info.absoluteFilePath());
                if(!paths.contains(path,Qt::CaseInsensitive))paths.append(path);
            }
            if(!paths.isEmpty()){
                QDialog dialog;dialog.setObjectName("openedFolderPicker");
                dialog.setWindowTitle(title.isEmpty()?QStringLiteral("选择文件夹"):title);
                dialog.resize(640,360);
                auto* layout=new QVBoxLayout(&dialog);
                auto* prompt=new QLabel(QStringLiteral("选择已在 Windows 资源管理器中打开的文件夹，或浏览其他文件夹。"));
                prompt->setWordWrap(true);layout->addWidget(prompt);
                auto* list=new QListWidget;list->setObjectName("openedFolderList");layout->addWidget(list);
                for(const auto& path:paths){
                    auto* item=new QListWidgetItem(QDir::toNativeSeparators(path),list);
                    item->setData(Qt::UserRole,path);item->setToolTip(item->text());
                }
                list->setCurrentRow(0);
                for(int row=0;row<list->count();++row)
                    if(paths[row].compare(QDir::cleanPath(initial),Qt::CaseInsensitive)==0)list->setCurrentRow(row);
                auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
                buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("选择"));
                buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
                auto* browseButton=buttons->addButton(QStringLiteral("浏览其他文件夹…"),QDialogButtonBox::ActionRole);
                browseButton->setObjectName("browseOtherFolder");layout->addWidget(buttons);
                auto choose=[&]{
                    const auto* item=list->currentItem();if(!item)return;
                    const auto path=item->data(Qt::UserRole).toString();
                    if(!QFileInfo(path).isDir()){prompt->setText(QStringLiteral("文件夹已不存在，请选择其他文件夹或浏览。"));return;}
                    selected={path};dialog.accept();
                };
                QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,choose);
                QObject::connect(list,&QListWidget::itemDoubleClicked,&dialog,[&](QListWidgetItem*){choose();});
                QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
                QObject::connect(browseButton,&QPushButton::clicked,&dialog,[&]{dialog.done(2);});
                const auto dialogResult=execPicker(dialog);
                browse=dialogResult==2;accepted=dialogResult==QDialog::Accepted;
            }
        }
        if(browse&&!cancelled&&!(services.cancelled&&services.cancelled())){
            QFileDialog picker(nullptr,title,initial);
            picker.setAcceptMode(save?QFileDialog::AcceptSave:QFileDialog::AcceptOpen);
            picker.setFileMode(folder?QFileDialog::Directory:save?QFileDialog::AnyFile:multiple?QFileDialog::ExistingFiles:QFileDialog::ExistingFile);
            if(folder)picker.setOption(QFileDialog::ShowDirsOnly,true);
            else {
                if(!filters.isEmpty())picker.setNameFilters(filters);
                if(!extension.isEmpty())picker.setDefaultSuffix(extension);
                if(!initialFile.isEmpty())picker.selectFile(initialFile);
            }
            accepted=execPicker(picker)==QDialog::Accepted;
            selected=picker.selectedFiles();
        }
        if(cancelled||(services.cancelled&&services.cancelled()))return op.fail(QStringLiteral("操作已取消。"));
        const bool success=accepted&&!selected.isEmpty()&&!selected.first().isEmpty();
        if(!success&&cancelStops)return op.fail(QStringLiteral("用户取消选择。"));
        auto next=context;
        if(success){
            QVariantList paths;for(const auto& path:selected)paths.append(path);
            const bool legacyMultiple=multiple&&!step.parameters.contains("operation");
            const QVariant picked=legacyMultiple?QVariant(paths):QVariant(selected.first());
            if(!op.raw("output").isEmpty()&&!next.assign(op.raw("output"),picked,error))return false;
            if(multiple&&!op.raw("outputList").isEmpty()&&!next.assign(op.raw("outputList"),paths,error))return false;
        }
        if(!op.raw("isSuccess").isEmpty()&&!next.assign(op.raw("isSuccess"),success,error))return false;
        context=std::move(next);return true;
    }
    if(kind==StepType::GetSelectedFiles){
        const auto validation=validateDataModule(step);if(!validation.isEmpty())return op.fail(validation);
        if(op.raw("operation")=="set"){
            const auto rules=op.text("paths");const auto window=op.text("hWnd").trimmed();if(!op.ok)return false;
            auto target=services.targetWindow?services.targetWindow:platform::foregroundWindow();
            if(!window.isEmpty()){
                bool valid=false;const auto value=window.toULongLong(&valid,window.startsWith("0x",Qt::CaseInsensitive)?16:10);
                if(!valid||value==0||value>std::numeric_limits<platform::Window>::max())return op.fail(QStringLiteral("指定窗口句柄无效。"));
                target=static_cast<platform::Window>(value);
            }
            if(services.cancelled&&services.cancelled())return op.fail(QStringLiteral("操作已取消。"));
            QStringList validated;if(!matchExplorerSelectionRules(rules,{},validated,error,services.cancelled))return false;
            // Validate the output before changing any external selection.
            auto next=context;const auto output=op.raw("count");
            if(!output.isEmpty()&&!next.assign(output,0,error))return false;
            int count=0;
            const bool success=services.setSelectedFiles?services.setSelectedFiles(target,rules,count,error,services.cancelled):
                setExplorerSelection(target,rules,count,error,services.cancelled);
            if(!success)return op.fail(error.isEmpty()?QStringLiteral("设置选择的文件失败。"):error);
            if(!output.isEmpty()&&!next.assign(output,count,error))return false;
            context=std::move(next);return true;
        }
        bool validWait=false;const auto waitValue=op.value("waitClipboardMs").toDouble(&validWait);
        if(!op.ok)return false;
        if(!validWait||!std::isfinite(waitValue)||std::floor(waitValue)!=waitValue||waitValue<0||waitValue>60000)
            return op.fail(QStringLiteral("等待剪贴板时间需要 0–60000 的整数。"));
        const int wait=static_cast<int>(waitValue);
        const auto sort=op.raw("sortBy");const bool stop=op.flag("stopIfFail");if(!op.ok)return false;
        if(services.cancelled&&services.cancelled())return op.fail(QStringLiteral("操作已取消。"));
        const auto target=services.targetWindow?services.targetWindow:platform::foregroundWindow();
        QElapsedTimer timer;timer.start();QStringList paths;QString nativeError;
        const bool available=services.selectedFiles?services.selectedFiles(target,paths,nativeError):selectedExplorerPaths(target,paths,nativeError);
        if(services.cancelled&&services.cancelled())return op.fail(QStringLiteral("操作已取消。"));
        if(!available){
            const auto managerDirectory=[&]()->QString{
                if(platform::processName(target).compare("7zFM",Qt::CaseInsensitive)!=0)return {};
                const auto title=windowTitle(reinterpret_cast<HWND>(target));
                const QFileInfo info(title);
                return info.isAbsolute()&&info.isDir()?QDir::cleanPath(info.absoluteFilePath()):QString();
            };
            const auto directory=managerDirectory();
            platform::SelectionCaptureResult capture;
            if(services.copySelectedFiles)capture=services.copySelectedFiles(target,static_cast<int>(wait),services.cancelled);
            else if(platform::restoreWindow(target))capture=platform::captureSelectedContent(target,{},static_cast<int>(wait),services.cancelled);
            const auto stableDirectory=directory==managerDirectory()?directory:QString();
            paths=copiedSelectionPaths(capture,stableDirectory);
        }
        if(services.cancelled&&services.cancelled())return op.fail(QStringLiteral("操作已取消。"));
        paths.erase(std::remove_if(paths.begin(),paths.end(),[](const QString& path){return path.isEmpty();}),paths.end());
        if(sort!="none"){
            QCollator collator;collator.setCaseSensitivity(Qt::CaseInsensitive);collator.setNumericMode(true);
            const bool namesOnly=sort.startsWith("name"),descending=sort.endsWith("Desc");
            std::stable_sort(paths.begin(),paths.end(),[&](const QString& a,const QString& b){
                const int compared=collator.compare(namesOnly?QFileInfo(a).fileName():a,namesOnly?QFileInfo(b).fileName():b);
                return descending?compared>0:compared<0;
            });
        }
        const bool success=!paths.isEmpty();
        if(!success&&stop)return op.fail(nativeError.isEmpty()?QStringLiteral("没有获取到选中的文件或文件夹。"):nativeError);
        QVariantList values,names;for(const auto& path:paths){values.append(path);names.append(QFileInfo(path).fileName());}
        auto next=context;
        const auto assign=[&](const QString& key,const QVariant& value){const auto name=op.raw(key);return name.isEmpty()||next.assign(name,value,error);};
        if(!assign("isSuccess",success)||!assign("elapsedMs",timer.elapsed())||!assign("count",paths.size()))return false;
        if(success&&(!assign("output",values)||!assign("firstPath",paths.first())||!assign("names",names)||!assign("firstName",names.first())))return false;
        context=std::move(next);error.clear();return true;
    }
    if(kind==StepType::GetClipboardText||kind==StepType::GetClipboardImage||kind==StepType::GetClipboardFiles){
        const auto validation=validateDataModule(step);if(!validation.isEmpty())return op.fail(validation);
        QElapsedTimer timer;timer.start();
        const auto* mime=QApplication::clipboard()->mimeData();
        QVariant output;bool success=false;
        if(kind==StepType::GetClipboardText){
            success=mime&&mime->hasText();
            if(success)output=QApplication::clipboard()->text();
        }else if(kind==StepType::GetClipboardImage){
            const auto image=QApplication::clipboard()->image();
            success=!image.isNull();
            if(success)output=QVariant::fromValue(image);
        }else{
            QVariantList paths;
            if(mime&&mime->hasUrls())for(const auto& url:mime->urls()){
                const auto path=url.isLocalFile()?url.toLocalFile():url.toString();
                if(!path.isEmpty())paths.append(path);
            }
            success=!paths.isEmpty();output=paths;
        }
        const auto elapsed=timer.elapsed();const bool stop=op.flag("stopIfFail");if(!op.ok)return false;
        auto next=context;
        const auto assign=[&](const QString& key,const QVariant& value){
            const auto target=op.raw(key);return target.isEmpty()||next.assign(target,value,error);
        };
        if(!assign("isSuccess",success)||!assign("elapsedMs",elapsed))return false;
        if(success&&!assign("output",output))return false;
        if(!success&&stop)return op.fail(QStringLiteral("剪贴板中没有可用的%1。")
            .arg(kind==StepType::GetClipboardText?QStringLiteral("文本"):kind==StepType::GetClipboardImage?QStringLiteral("图片"):QStringLiteral("文件")));
        context=std::move(next);error.clear();return true;
    }
    if(kind==StepType::WriteClipboard){
        const auto validation=validateDataModule(step);if(!validation.isEmpty())return op.fail(validation);
        const auto type=op.raw("type");
        auto* mime=new QMimeData;
        if(type=="clear"){
            QApplication::clipboard()->clear();
        }else if(type=="clearHistory"){
            delete mime;mime=nullptr;
            bool cleared=false;
            const HRESULT apartmentResult=RoInitialize(RO_INIT_SINGLETHREADED);
            try{
                if(FAILED(apartmentResult)&&apartmentResult!=RPC_E_CHANGED_MODE)winrt::check_hresult(apartmentResult);
                cleared=winrt::Windows::ApplicationModel::DataTransfer::Clipboard::ClearHistory();
            }catch(const winrt::hresult_error& exception){
                error=QString::fromWCharArray(exception.message().c_str());
            }
            if(SUCCEEDED(apartmentResult))RoUninitialize();
            const auto successTarget=op.raw("isSuccess");
            if(!successTarget.isEmpty()&&!context.assign(successTarget,cleared,error))return false;
            if(!cleared){const bool stop=op.flag("stopIfFail");if(!op.ok)return false;if(stop)return op.fail(error.isEmpty()?QStringLiteral("Windows 剪贴板历史记录清除失败。"):error);error.clear();}
            return true;
        }else if(type=="image"){
            const auto name=op.raw("imageVar");
            const auto image=name.isEmpty()?QImage():context.values().value(name).value<QImage>();
            if(image.isNull()){delete mime;return op.fail(QStringLiteral("图片变量无效或为空。"));}
            QApplication::clipboard()->setImage(image);
        }else{
            const auto input=op.text(type=="auto"?"input":type=="text"||type=="csv"?"text":type=="html"?"html":"text");
            if(!op.ok){delete mime;return false;}
            if(type=="html")mime->setHtml(input);
            else if(type=="rtf")mime->setData(QStringLiteral("text/rtf"),input.toUtf8());
            else if(type=="custom"){const auto format=op.text("customFormat");if(!op.ok||format.trimmed().isEmpty()){delete mime;return op.fail(QStringLiteral("请填写自定义剪贴板格式名。"));}mime->setData(format,input.toUtf8());}
            else if(type=="csv")mime->setData(QStringLiteral("text/csv"),input.toUtf8());
            else mime->setText(input);
            QApplication::clipboard()->setMimeData(mime);mime=nullptr;
        }
        delete mime;
        return op.output("isSuccess",true);
    }
    if(kind==StepType::FileToClipboard){
        const auto validation=validateDataModule(step);if(!validation.isEmpty())return op.fail(validation);
        QStringList paths;
        const auto file=op.text("file");if(!op.ok)return false;
        if(!file.trimmed().isEmpty())paths.append(file.trimmed());
        const auto listValue=op.value("fileList");if(!op.ok)return false;
        if(listValue.metaType().id()==QMetaType::QVariantList){for(const auto& item:listValue.toList())if(!ExecutionContext::text(item).trimmed().isEmpty())paths.append(ExecutionContext::text(item).trimmed());}
        else for(const auto& item:ExecutionContext::text(listValue).split(QRegularExpression("\\r?\\n"),Qt::SkipEmptyParts))if(!item.trimmed().isEmpty())paths.append(item.trimmed());
        if(paths.isEmpty())return op.fail(QStringLiteral("请提供至少一个文件路径。"));
        QList<QUrl> urls;
        for(const auto& path:paths){const QFileInfo info(path);if(!info.exists())return op.fail(QStringLiteral("文件不存在：%1").arg(path));urls.append(QUrl::fromLocalFile(info.absoluteFilePath()));}
        auto* mime=new QMimeData;mime->setUrls(urls);QApplication::clipboard()->setMimeData(mime);return true;
    }
    if(kind==StepType::ReadFile){
        const auto path=op.text("path");if(!op.ok)return false;
        QFile file(path);if(!file.open(QIODevice::ReadOnly))return op.fail(file.errorString());
        if(file.size()>64*1024*1024)return op.fail(QStringLiteral("文件超过 64 MB。"));
        const auto bytes=file.readAll();const auto type=op.raw("type");QVariant output;
        if(type=="image"||(type=="auto"&&QImage::fromData(bytes).isNull()==false)){
            const auto image=QImage::fromData(bytes);if(image.isNull())return op.fail(QStringLiteral("文件不是有效图片。"));output=image;
        }else if(type=="text"){
            QString text;if(!decodeText(bytes,"auto",text,error))return false;output=text;
        }else output=bytes;
        auto next=context;const auto target=op.raw("output");if(!target.isEmpty()&&!next.assign(target,output,error))return false;
        const auto successTarget=op.raw("isSuccess");if(!successTarget.isEmpty()&&!next.assign(successTarget,true,error))return false;
        context=std::move(next);return true;
    }
    if(kind==StepType::GetImageInfo){
        const auto validation=validateDataModule(step);if(!validation.isEmpty())return op.fail(validation);
        const auto sourceType=op.raw("sourceType");
        const auto autoRotate=op.flag("autoRotate");
        const auto stopIfFail=op.flag("stopIfFail");
        if(!op.ok)return false;
        const auto failImageInfo=[&](const QString& message){
            if(stopIfFail)return op.fail(message);
            auto next=context;const auto target=op.raw("isSuccess");
            if(!target.isEmpty()&&!next.assign(target,false,error))return false;
            context=std::move(next);error.clear();return true;
        };
        QImage image;QByteArray imageData;QString format;QSize imageSize;int rotation=0;QVariantMap exif;QDateTime capturedAt;
        if(sourceType=="file"){
            const auto path=op.text("bmpFile");if(!op.ok)return false;
            QImageReader reader(path);reader.setAutoTransform(autoRotate);imageSize=reader.size();format=QString::fromLatin1(reader.format()).toLower();
            const auto transform=reader.transformation();
            if(autoRotate){
                const bool rotated90=transform.testFlag(QImageIOHandler::TransformationRotate90)
                    ||transform.testFlag(QImageIOHandler::TransformationRotate270)
                    ||transform.testFlag(QImageIOHandler::TransformationMirrorAndRotate90)
                    ||transform.testFlag(QImageIOHandler::TransformationFlipAndRotate90);
                if(rotated90)imageSize.transpose();
                if(transform.testFlag(QImageIOHandler::TransformationRotate90)||transform.testFlag(QImageIOHandler::TransformationMirrorAndRotate90))rotation=90;
                else if(transform.testFlag(QImageIOHandler::TransformationRotate180))rotation=180;
                else if(transform.testFlag(QImageIOHandler::TransformationRotate270)||transform.testFlag(QImageIOHandler::TransformationFlipAndRotate90))rotation=270;
            }
            if(!imageSize.isValid())return failImageInfo(reader.errorString().isEmpty()?QStringLiteral("无法读取图片尺寸。"):reader.errorString());
            image=reader.read();if(image.isNull())return failImageInfo(reader.errorString().isEmpty()?QStringLiteral("图片文件无法解码。"):reader.errorString());
            QFile input(path);if(input.open(QIODevice::ReadOnly))imageData=input.readAll();
            for(const auto& key:reader.textKeys())exif.insert(key,reader.text(key));
            const auto dateText=reader.text(QStringLiteral("DateTimeOriginal"));
            capturedAt=QDateTime::fromString(dateText,QStringLiteral("yyyy:MM:dd HH:mm:ss"));
            if(!capturedAt.isValid())capturedAt=QDateTime::fromString(dateText,Qt::ISODate);
        }else{
            const auto name=op.raw("bmpVar");const auto value=context.values().value(name);
            image=value.value<QImage>();
            if(image.isNull()&&value.metaType().id()==QMetaType::QByteArray){
                imageData=value.toByteArray();QBuffer source(&imageData);source.open(QIODevice::ReadOnly);
                QImageReader reader(&source);format=QString::fromLatin1(reader.format()).toLower();
                image=reader.read();
            }
            if(image.isNull())return failImageInfo(QStringLiteral("图片变量无效或为空。"));
            if(imageData.isEmpty()){QBuffer buffer(&imageData);if(buffer.open(QIODevice::WriteOnly))image.save(&buffer,"PNG");format=QStringLiteral("png");}
            imageSize=image.size();
        }
        const QMap<QString,QVariant> values{{"isSuccess",true},{"width",imageSize.width()},{"height",imageSize.height()},
            {"fileTypeFromData",format},{"rawExifData",exif},{"rotateDegree",rotation},{"dateTimeOriginal",capturedAt}};
        auto next=context;
        for(auto it=values.cbegin();it!=values.cend();++it){const auto target=op.raw(it.key());if(!target.isEmpty()&&!next.assign(target,it.value(),error))return false;}
        context=std::move(next);return true;
    }
    if(kind==StepType::WriteImageFile){
        const auto validation=validateDataModule(step);if(!validation.isEmpty())return op.fail(validation);
        const auto stopIfFail=op.flag("stopIfFail");const auto path=op.text("filePath");
        if(!op.ok)return false;
        const auto failed=[&](const QString& message){
            if(stopIfFail)return op.fail(message);
            auto next=context;const auto target=op.raw("isSuccess");
            if(!target.isEmpty()&&!next.assign(target,false,error))return false;
            context=std::move(next);error.clear();return true;
        };
        const auto imageValue=op.value("content");if(!op.ok)return false;
        const auto image=imageValue.value<QImage>();
        if(image.isNull())return failed(QStringLiteral("输入的内容不是图片，无法写入文件。"));
        const QFileInfo info(path);
        if(path.trimmed().isEmpty()||path.contains(QChar::Null))return failed(QStringLiteral("要写入的文件路径为空或无效。"));
        if(info.isDir())return failed(QStringLiteral("输入的文件路径是一个目录，无法写入文件。"));
        const auto format=info.suffix().toLatin1().toLower();
        if(format.isEmpty())return failed(QStringLiteral("文件路径需要包含受支持的图片扩展名。"));
        const auto quality=op.raw("quality").toInt();
        QSaveFile output(path);if(!output.open(QIODevice::WriteOnly))return failed(output.errorString());
        if(!image.save(&output,format.constData(),quality)||!output.commit())return failed(output.errorString().isEmpty()?QStringLiteral("图片写入失败。"):output.errorString());
        auto next=context;const auto target=op.raw("isSuccess");
        if(!target.isEmpty()&&!next.assign(target,true,error))return false;
        context=std::move(next);return true;
    }
    if(kind==StepType::ImageBase64){
        const auto validation=validateDataModule(step);if(!validation.isEmpty())return op.fail(validation);
        const auto operation=op.raw("operation");QImage image;QString code;
        if(operation=="imgToBase64"){
            const auto sourceName=op.raw("img");
            const auto source=context.values().contains(sourceName)?context.values().value(sourceName):op.value("img");
            if(!op.ok)return false;
            image=source.value<QImage>();
            QByteArray bytes;QByteArray mimeType="image/png";
            if(image.isNull()){
                const auto path=ExecutionContext::text(source);
                if(path.isEmpty())return op.fail(QStringLiteral("输入内容不是有效图片或文件路径。"));
                QFile file(path);if(!file.open(QIODevice::ReadOnly))return op.fail(file.errorString());
                bytes=file.readAll();mimeType=QMimeDatabase().mimeTypeForFile(path,QMimeDatabase::MatchExtension).name().toLatin1();
                image=QImage::fromData(bytes);
                if(image.isNull())return op.fail(QStringLiteral("指定文件不是有效图片。"));
            }
            if(bytes.isEmpty()){
                QBuffer buffer(&bytes);if(!buffer.open(QIODevice::WriteOnly)||!image.save(&buffer,"PNG"))return op.fail(QStringLiteral("图片编码为 PNG 失败。"));
            }
            code=QString::fromLatin1(bytes.toBase64());
            if(op.flag("addHeader"))code.prepend(QStringLiteral("data:%1;base64,").arg(QString::fromLatin1(mimeType)));
            if(!op.ok)return false;
            return op.output("code",code);
        }
        code=op.text("base64");if(!op.ok)return false;
        const auto comma=code.indexOf(QLatin1Char(','));
        if(code.startsWith(QStringLiteral("data:"),Qt::CaseInsensitive)&&comma>=0)code=code.mid(comma+1);
        code.remove(QRegularExpression(QStringLiteral("\\s")));
        const auto bytes=QByteArray::fromBase64Encoding(code.toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
        if(!bytes) return op.fail(QStringLiteral("Base64 字符串无效。"));
        image=QImage::fromData(*bytes);
        if(image.isNull())return op.fail(QStringLiteral("Base64 内容不是可识别的图片。"));
        return op.output("imgOutput",QVariant::fromValue(image));
    }
    if(kind==StepType::ImageProcess){
        const auto validation=validateDataModule(step);if(!validation.isEmpty())return op.fail(validation);
        const auto stop=op.flag("stopIfFail");const auto sourceName=op.raw("img");
        if(!op.ok)return false;
        const auto failed=[&](const QString& message){
            if(stop)return op.fail(message);
            auto next=context;const auto target=op.raw("isSuccess");
            if(!target.isEmpty()&&!next.assign(target,false,error))return false;
            context=std::move(next);error.clear();return true;
        };
        const auto operation=op.raw("type");
        const auto source=context.values().value(sourceName).value<QImage>();
        if(source.isNull()&&operation!="Filters")return failed(QStringLiteral("图片变量无效或为空。"));
        QImage image=source.isNull()?QImage():source.convertToFormat(QImage::Format_ARGB32);
        if(operation=="Invert"||operation=="GrayScale"||operation=="Brightness"||operation=="Contrast"
            ||operation=="Saturation"||operation=="Alpha"){
            const int adjustment=operation=="Brightness"||operation=="Contrast"||operation=="Saturation"
                ?op.raw("adjustment").toInt():0;
            const double intensity=1.0+adjustment/100.0;
            const double contrastOffset=(1.0-intensity)*127.5;
            const double redLuma=.3086;
            const double greenLuma=.6094;
            const double blueLuma=.082;
            for(int y=0;y<image.height();++y){
                auto* pixels=reinterpret_cast<QRgb*>(image.scanLine(y));
                for(int x=0;x<image.width();++x){
                    const auto pixel=pixels[x];const int alpha=qAlpha(pixel);
                    if(operation=="Invert")pixels[x]=qRgba(255-qRed(pixel),255-qGreen(pixel),255-qBlue(pixel),alpha);
                    else if(operation=="GrayScale"){const int gray=qGray(pixel);pixels[x]=qRgba(gray,gray,gray,alpha);}
                    else if(operation=="Alpha")pixels[x]=qRgba(qRed(pixel),qGreen(pixel),qBlue(pixel),static_cast<int>(std::nearbyint(alpha*op.raw("alpha").toInt()/100.0)));
                    else if(operation=="Brightness")pixels[x]=qRgba(qBound(0,qRound(qRed(pixel)+adjustment*255.0/100.0),255),
                        qBound(0,qRound(qGreen(pixel)+adjustment*255.0/100.0),255),
                        qBound(0,qRound(qBlue(pixel)+adjustment*255.0/100.0),255),alpha);
                    else if(operation=="Contrast")pixels[x]=qRgba(qBound(0,qRound(qRed(pixel)*intensity+contrastOffset),255),
                        qBound(0,qRound(qGreen(pixel)*intensity+contrastOffset),255),qBound(0,qRound(qBlue(pixel)*intensity+contrastOffset),255),alpha);
                    else{
                        const double red=qRed(pixel),green=qGreen(pixel),blue=qBlue(pixel);
                        const double redGray=red*redLuma+green*greenLuma+blue*blueLuma;
                        const double greenGray=redGray;
                        const double blueGray=redGray;
                        pixels[x]=qRgba(qBound(0,qRound(redGray*(1-intensity)+red*intensity),255),
                            qBound(0,qRound(greenGray*(1-intensity)+green*intensity),255),
                            qBound(0,qRound(blueGray*(1-intensity)+blue*intensity),255),alpha);
                    }
                }
            }
        }else if(operation=="Rotate"){
            const int rotation=op.raw("rotation").toInt();
            if(rotation==99)return failed(QStringLiteral("图片变量尚未保留 EXIF 方向信息。"));
            const int degree=rotation>=0&&rotation<=7?(rotation%4)*90:rotation;
            const int normalized=((degree%360)+360)%360;
            if(normalized!=0){QTransform transform;transform.rotate(normalized);image=image.transformed(transform,Qt::FastTransformation);}
            if(rotation>=4&&rotation<=7)image=image.mirrored(true,false);
        }else if(operation=="resize_percent"){
            const auto percent=op.raw("resizePercent").toDouble();
            const auto width=static_cast<int>(image.width()*percent/100.0);const auto height=static_cast<int>(image.height()*percent/100.0);
            if(width<=0||height<=0)return failed(QStringLiteral("缩放后的图片宽高必须大于零。"));
            if(width>32768||height>32768)return failed(QStringLiteral("缩放后的图片尺寸超过 32768 像素。"));
            image=image.scaled(width,height,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
        }else if(operation=="resize_pixel"){
            const int maxWidth=op.raw("maxWidth").toInt(),maxHeight=op.raw("maxHeight").toInt();
            if(maxWidth>0||maxHeight>0){
                const double widthRatio=maxWidth>0?static_cast<double>(maxWidth)/image.width():std::numeric_limits<double>::infinity();
                const double heightRatio=maxHeight>0?static_cast<double>(maxHeight)/image.height():std::numeric_limits<double>::infinity();
                const double ratio=qMin(widthRatio,heightRatio);
                const int width=static_cast<int>(image.width()*ratio),height=static_cast<int>(image.height()*ratio);
                if(width<=0||height<=0)return failed(QStringLiteral("缩放后的图片宽高必须大于零。"));
                image=image.scaled(width,height,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
            }
        }else if(operation=="Flip"){
            image=image.mirrored(op.flag("flipHorizontal"),!op.flag("flipHorizontal"));
        }else if(operation=="Filter"){
            const int filter=op.raw("filterIndex").toInt();
            for(int y=0;y<image.height();++y){
                auto* pixels=reinterpret_cast<QRgb*>(image.scanLine(y));
                for(int x=0;x<image.width();++x){
                    const auto pixel=pixels[x];const int alpha=qAlpha(pixel);const int red=qRed(pixel),green=qGreen(pixel),blue=qBlue(pixel);
                    switch(filter){
                    case 0:{const int gray=qBound(0,qRound((red+green+blue)*1.5-255),255);pixels[x]=qRgba(gray,gray,gray,alpha);break;}
                    case 1:{pixels[x]=qRgba(red,green,blue,alpha);break;}
                    case 2:{pixels[x]=qRgba(qBound(0,qRound(red*1.5-25.5),255),
                        qBound(0,qRound(green*1.45+12.75),255),
                        qBound(0,qRound(blue*1.09-20.4),255),alpha);break;}
                    case 3:{const int gray=qBound(0,qRound(red*.33+green*.59+blue*.11),255);pixels[x]=qRgba(gray,gray,gray,alpha);break;}
                    case 4:pixels[x]=qRgba(qBound(0,3*red-green-blue,255),qBound(0,3*green-red-blue,255),qBound(0,3*blue-red-green,255),alpha);break;
                    case 5:pixels[x]=qRgba(255-red,255-green,255-blue,alpha);break;
                    case 6:pixels[x]=qRgba(qBound(0,qRound(red*1.5-25.5),255),
                        qBound(0,qRound(green*1.45+12.75),255),
                        qBound(0,qRound(blue*1.09-20.4),255),alpha);break;
                    case 7:pixels[x]=qRgba(qMin(255,qRound(red+25.5)),qMin(255,qRound(green+25.5)),qMin(255,qRound(blue+25.5)),alpha);break;
                    case 8:pixels[x]=qRgba(qBound(0,qRound(red*1.638-green*.122+blue*1.016+15.3),255),
                        qBound(0,qRound(red*-.062+green*1.378-blue*.016-12.75),255),
                        qBound(0,qRound(red*-.262-green*.122+blue*1.383-12.75),255),alpha);break;
                    case 9:pixels[x]=qRgba(qBound(0,qRound(red*0.393+green*0.769+blue*0.189),255),qBound(0,qRound(red*0.349+green*0.686+blue*0.168),255),qBound(0,qRound(red*0.272+green*0.534+blue*0.131),255),alpha);break;
                    }
                }
            }
        }else if(operation=="Filters"){
            const auto commands=op.text("filterParams");
            if(!op.ok)return false;
            auto lines=commands.split(QRegularExpression(QStringLiteral("[\\r\\n]+")),Qt::SkipEmptyParts);
            lines.erase(std::remove_if(lines.begin(),lines.end(),[](const QString& line){return line.trimmed().startsWith("//");}),lines.end());
            const QMap<QString,QString> operations{{"brightness","Brightness"},{"contrast","Contrast"},
                {"saturation","Saturation"},{"alpha","Alpha"},{"flip","Flip"},{"filter","Filter"},
                {"load","Load"},{"reset","Reset"},{"save","Save"},{"autorotate","AutoRotate"},
                {"constrain","Constrain"},{"resize","Resize"},{"resizeex","ResizeEx"},
                {"detectedges","DetectEdges"},{"entropycrop","EntropyCrop"},{"gaussianblur","GaussianBlur"},
                {"gaussiansharpen","GaussianSharpen"},{"pixelate","Pixelate"},{"roundedcorners","RoundedCorners"},
                {"replacecolor","ReplaceColor"},{"hue","Hue"},{"mask","Mask"},{"whitethreshold","WhiteThreshold"},
                {"rotate","Rotate"},{"tint","Tint"},{"quality","Quality"},{"crop","Crop"},
                {"backgroundcolor","BackgroundColor"},{"threshold","Threshold"},{"gamma","Gamma"},
                {"format","Format"},{"clearmetadata","ClearMetaData"},{"deskew","Deskew"},{"resolution","Resolution"},{"overlay","Overlay"},
                {"vignette","Vignette"},{"watermark","Watermark"}};
            QImage originalImage=source;
            QString originalImagePath;
            QString outputFormat;
            int outputQuality=-1;
            const auto failFilter=[&](const QString& message){
                if(stop)return op.fail(message);
                auto next=context;const auto target=op.raw("isSuccess");
                if(!target.isEmpty()&&!next.assign(target,false,error))return false;
                context=std::move(next);error.clear();return true;
            };
            for(const auto& rawLine:lines){
                const auto line=rawLine.trimmed();
                if(line.isEmpty()||line.startsWith("//"))continue;
                const auto separator=line.indexOf(QLatin1Char(':'));
                if(separator<=0)return failed(QStringLiteral("滤镜步骤格式无效，应为名称:参数。"));
                const auto name=line.left(separator).trimmed().toLower();
                const auto value=line.mid(separator+1).trimmed();
                auto method=operations.value(name);
                if(method.isEmpty())return failFilter(QStringLiteral("滤镜步骤名称无效：%1").arg(name));
                if(method=="Load"||method=="Reset"){
                    if(method=="Reset"){
                        if(originalImage.isNull())return failFilter(QStringLiteral("Reset 之前没有加载过图片。"));
                        image=originalImage;continue;
                    }
                    QString loadedPath=value;
                    if(loadedPath.size()>=2&&loadedPath.startsWith(QLatin1Char('"'))
                        &&loadedPath.endsWith(QLatin1Char('"')))loadedPath=loadedPath.mid(1,loadedPath.size()-2);
                    QImageReader reader(loadedPath);const auto loaded=reader.read();
                    if(loaded.isNull())return failFilter(QStringLiteral("无法加载滤镜图片：%1").arg(reader.errorString()));
                    image=loaded.convertToFormat(QImage::Format_ARGB32);originalImage=image;originalImagePath=loadedPath;continue;
                }
                if(method=="Save"){
                    QString savedPath=value;
                    if(savedPath.size()>=2&&savedPath.startsWith(QLatin1Char('"'))
                        &&savedPath.endsWith(QLatin1Char('"')))savedPath=savedPath.mid(1,savedPath.size()-2);
                    const QFileInfo destination(savedPath);
                    const auto format=(outputFormat.isEmpty()?destination.suffix():outputFormat).toLatin1().toUpper();
                    if(format.isEmpty())return failFilter(QStringLiteral("Save 路径需要包含文件扩展名。"));
                    QSaveFile output(destination.absoluteFilePath());
                    if(!output.open(QIODevice::WriteOnly)||!image.save(&output,format.constData(),outputQuality)||!output.commit())
                        return failFilter(QStringLiteral("保存滤镜图片失败：%1").arg(output.errorString()));
                    continue;
                }
                if(method=="ClearMetaData"){
                    // QImage does not retain container metadata in this execution path.
                    continue;
                }
                if(method=="AutoRotate"){
                    bool enabled=false;if(!ExecutionContext::boolean(value,enabled))return failFilter(QStringLiteral("AutoRotate 参数需要布尔值."));
                    if(enabled&&!originalImagePath.isEmpty()){
                        QImageReader reader(originalImagePath);reader.setAutoTransform(true);const auto oriented=reader.read();
                        if(!oriented.isNull())image=oriented.convertToFormat(QImage::Format_ARGB32);
                    }
                    continue;
                }
                if(method=="Constrain"||method=="Resize"||method=="ResizeEx"){
                    const auto dimensions=value.split(QRegularExpression(QStringLiteral("[,，xX ]+")),Qt::SkipEmptyParts);
                    if(dimensions.isEmpty()||dimensions.size()>2)return failFilter(QStringLiteral("%1 尺寸参数无效。"));
                    bool validWidth=false;const int width=dimensions[0].toInt(&validWidth);
                    bool validHeight=true;int height=0;if(dimensions.size()==2)height=dimensions[1].toInt(&validHeight);
                    if(!validWidth||!validHeight||width<=0||height<0)return failFilter(QStringLiteral("%1 尺寸参数无效。"));
                    QSize size(width,height);
                    if(method=="Constrain"||method=="ResizeEx"){
                        if(height<=0)return failFilter(QStringLiteral("%1 需要宽度和高度。"));
                        size=QSize(width,height).scaled(image.size(),method=="Constrain"?Qt::KeepAspectRatio:Qt::IgnoreAspectRatio);
                    }else size=height==0?QSize(width,static_cast<int>(std::nearbyint(
                        static_cast<double>(image.height())*width/image.width()))):QSize(width,height);
                    if(size.width()<=0||size.height()<=0)return failFilter(QStringLiteral("%1 缩放结果无效。"));
                    image=image.scaled(size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);continue;
                }
                if(method=="Rotate"){
                    bool valid=false;const double degrees=value.toDouble(&valid);
                    if(!valid||!std::isfinite(degrees))return failFilter(QStringLiteral("Rotate 参数必须为数字。"));
                    QTransform transform;transform.rotate(degrees);image=image.transformed(transform,Qt::SmoothTransformation);continue;
                }
                if(method=="Crop"){
                    const auto parts=value.split(QRegularExpression(QStringLiteral("[,，;； ]+")),Qt::SkipEmptyParts);
                    if(parts.size()!=4)return failFilter(QStringLiteral("Crop 参数需要 x,y,width,height。"));
                    bool valid=true;QVector<int> values;
                    for(const auto& part:parts){bool partValid=false;values.append(part.toInt(&partValid));valid=valid&&partValid;}
                    const QRect rect(values[0],values[1],values[2],values[3]);
                    if(!valid||!rect.isValid()||!QRect(QPoint(0,0),image.size()).contains(rect))return failFilter(QStringLiteral("Crop 区域无效。"));
                    image=image.copy(rect);continue;
                }
                if(method=="Pixelate"){
                    const int block=value.section(QRegularExpression(QStringLiteral("[;；]")),0,0).toInt();
                    if(block<1)return failFilter(QStringLiteral("Pixelate 参数无效。"));
                    for(int top=0;top<image.height();top+=block)for(int left=0;left<image.width();left+=block){
                        const QRect area(left,top,std::min(block,image.width()-left),std::min(block,image.height()-top));
                        const QColor color=image.pixelColor(area.center());
                        for(int y=area.top();y<=area.bottom();++y)for(int x=area.left();x<=area.right();++x)image.setPixelColor(x,y,color);
                    }
                    continue;
                }
                if(method=="Hue"){
                    const int degrees=value.section(QRegularExpression(QStringLiteral("[,，;；]")),0,0).toInt();
                    const bool preserve=value.section(QRegularExpression(QStringLiteral("[,，;；]")),1,1).trimmed().compare("true",Qt::CaseInsensitive)==0;
                    for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){
                        QColor color=image.pixelColor(x,y);int h=0,s=0,v=0,a=color.alpha();color.getHsv(&h,&s,&v);
                        if(h<0)h=0;h=(h+degrees%360+360)%360;if(preserve)s=std::min(s,255);
                        color.setHsv(h,s,v,a);image.setPixelColor(x,y,color);
                    }
                    continue;
                }
                if(method=="Threshold"||method=="WhiteThreshold"){
                    const int threshold=value.toInt();
                    for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){
                        auto color=image.pixelColor(x,y);const int gray=qGray(color.rgb());
                        const bool white=method=="WhiteThreshold"?gray>=threshold:gray>threshold;
                        const int level=white?255:0;color.setRgb(level,level,level,color.alpha());image.setPixelColor(x,y,color);
                    }
                    continue;
                }
                if(method=="Gamma"){
                    const double gamma=value.toDouble();if(gamma<=0)return failFilter(QStringLiteral("Gamma 参数无效。"));
                    for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){
                        auto color=image.pixelColor(x,y);auto correct=[&](int channel){return qBound(0,qRound(std::pow(channel/255.0,1.0/gamma)*255.0),255);};
                        color.setRgb(correct(color.red()),correct(color.green()),correct(color.blue()),color.alpha());image.setPixelColor(x,y,color);
                    }
                    continue;
                }
                if(method=="BackgroundColor"){
                    const QColor background(value);if(!background.isValid())return failFilter(QStringLiteral("背景颜色无效。"));
                    QImage composed(image.size(),QImage::Format_ARGB32);composed.fill(background);QPainter painter(&composed);painter.drawImage(0,0,image);painter.end();image=composed;continue;
                }
                if(method=="GaussianBlur"||method=="GaussianSharpen"){
                    bool valid=false;const int radius=value.toInt(&valid);
                    if(!valid||radius<1||radius>50)return failFilter(QStringLiteral("%1 参数必须为 1 至 50 的整数。").arg(method));
                    image=method=="GaussianBlur"?gaussianBlurImage(image,radius):gaussianSharpenImage(image,radius);continue;
                }
                if(method=="Vignette"){
                    const QColor color(value);if(!color.isValid())return failFilter(QStringLiteral("晕影颜色无效。"));
                    image=vignetteImage(image,color);if(image.isNull())return failFilter(QStringLiteral("晕影处理失败。"));continue;
                }
                if(method=="EntropyCrop"){
                    const int threshold=value.isEmpty()?128:value.toInt();image=entropyCropImage(image,threshold);continue;
                }
                if(method=="DetectEdges"){
                    const auto parts=value.split(QRegularExpression(QStringLiteral("[,;，； ]+")),Qt::SkipEmptyParts);
                    bool gray=false;ExecutionContext::boolean(parts.value(1),gray);image=detectEdgesImage(image,parts.value(0).toInt(),gray);continue;
                }
                if(method=="RoundedCorners"){
                    const auto parts=value.split(QRegularExpression(QStringLiteral("[,;，； ]+")),Qt::SkipEmptyParts);std::array<bool,4> corners{true,true,true,true};
                    if(parts.size()==5)for(int index=0;index<4;++index)ExecutionContext::boolean(parts[index+1],corners[index]);
                    image=roundedCornersImage(image,parts.value(0).toInt(),corners);continue;
                }
                if(method=="ReplaceColor"){
                    const auto parts=value.split(QRegularExpression(QStringLiteral("[;；]")),Qt::KeepEmptyParts);const QColor from(parts.value(0)),to(parts.value(1));
                    const int tolerance=parts.value(2).trimmed().isEmpty()?0:parts.value(2).toInt();image=replaceColorImage(image,from,to,tolerance);continue;
                }
                if(method=="Tint"){
                    const QColor tint(value);image=tintImage(image,tint);continue;
                }
                if(method=="Resolution"){
                    // QImage stores resolution as dots per meter. ImageProcessor's values are DPI.
                    bool pointOk=false;const auto resolution=imagePoint(value,&pointOk);if(!pointOk)return failFilter(QStringLiteral("Resolution 参数无效。"));
                    image.setDotsPerMeterX(qRound(resolution.x()*39.3700787));image.setDotsPerMeterY(qRound(resolution.y()*39.3700787));continue;
                }
                if(method=="Overlay"||method=="Mask"){
                    image=overlayImage(image,value,method=="Mask");if(image.isNull())return failFilter(QStringLiteral("%1 参数或图片无效。").arg(method));continue;
                }
                if(method=="Watermark"){
                    image=watermarkImage(image,value);if(image.isNull())return failFilter(QStringLiteral("Watermark 参数无效。"));continue;
                }
                if(method=="Format"){outputFormat=value.toLower();continue;}
                if(method=="Quality"){outputQuality=value.toInt();continue;}
                if(method=="ClearMetaData")continue;
                if(method=="Deskew")
                    return failFilter(QStringLiteral("%1 暂未实现。").arg(method));
                Step filterStep;filterStep.type=StepType::ImageProcess;
                filterStep.parameters={{"type",method},{"img",sourceName},{"result",sourceName}};
                const auto key=name=="filter"?QStringLiteral("filterIndex"):
                    name=="alpha"?QStringLiteral("alpha"):QStringLiteral("adjustment");
                filterStep.parameters.insert(key,value);
                if(name=="flip"){
                    bool vertical=false;
                    if(!ExecutionContext::boolean(value,vertical))return failed(QStringLiteral("Flip 参数需要布尔值。"));
                    filterStep.parameters.insert("flipHorizontal",vertical?"false":"true");
                }
                auto filterContext=context;
                QString filterError;
                if(!filterContext.assign(sourceName,QVariant::fromValue(image),filterError)
                    ||!executeDataModule(filterStep,filterContext,filterError,services))return failFilter(filterError);
                image=filterContext.values().value(sourceName).value<QImage>();
            }
        }else if(operation=="GenerateIco"){
            const auto dimensions=op.text("iconSize");const auto path=op.text("iconFilePath");
            if(!op.ok)return false;
            const auto sizes=dimensions.split(QRegularExpression(QStringLiteral("[,，]")),Qt::KeepEmptyParts);
            if(sizes.isEmpty()||sizes.size()>65535)return failed(QStringLiteral("图标尺寸数量无效。"));
            QList<QByteArray> frames;QList<int> frameSizes;
            for(const auto& value:sizes){
                bool valid=false;const int size=value.trimmed().toInt(&valid);
                if(!valid||size<1||size>256)return failed(QStringLiteral("图标尺寸应为 1 至 256 的整数。"));
                QByteArray frame;QBuffer buffer(&frame);
                const auto resized=image.scaled(size,size,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
                if(!buffer.open(QIODevice::WriteOnly)||!resized.save(&buffer,"PNG"))return failed(QStringLiteral("图标图片编码失败。"));
                frames.append(frame);frameSizes.append(size);
            }
            QByteArray data;QDataStream stream(&data,QIODevice::WriteOnly);stream.setByteOrder(QDataStream::LittleEndian);
            stream<<quint16(0)<<quint16(1)<<quint16(frames.size());
            quint32 offset=6+16*static_cast<quint32>(frames.size());
            for(qsizetype index=0;index<frames.size();++index){
                const auto size=static_cast<quint8>(frameSizes[index]==256?0:frameSizes[index]);
                stream<<size<<size<<quint8(0)<<quint8(0)<<quint16(1)<<quint16(32)
                    <<static_cast<quint32>(frames[index].size())<<offset;
                offset+=static_cast<quint32>(frames[index].size());
            }
            for(const auto& frame:frames)stream.writeRawData(frame.constData(),static_cast<int>(frame.size()));
            auto next=context;const auto successOutput=op.raw("isSuccess");
            if(!successOutput.isEmpty()&&!next.assign(successOutput,true,error))return false;
            QSaveFile output(path);
            if(!output.open(QIODevice::WriteOnly)||output.write(data)!=data.size()||!output.commit())return failed(output.errorString());
            context=std::move(next);return true;
        }
        auto next=context;const auto imageOutput=op.raw("result");
        if(!imageOutput.isEmpty()&&!next.assign(imageOutput,QVariant::fromValue(image),error))return false;
        const auto successOutput=op.raw("isSuccess");
        if(!successOutput.isEmpty()&&!next.assign(successOutput,true,error))return false;
        context=std::move(next);return true;
    }
    if(kind==StepType::CheckPathExists){
        const auto path=op.text("path");if(!op.ok)return false;
        const QFileInfo info(path);const bool exists=info.exists(),file=exists&&info.isFile(),folder=exists&&info.isDir();
        qint64 totalLength=file?info.size():0;int fileCount=0;
        if(folder){QDirIterator iterator(path,QDir::Files,QDirIterator::Subdirectories);while(iterator.hasNext()){const auto item=iterator.next();totalLength+=QFileInfo(item).size();++fileCount;}}
        QVariantMap values{{"isExists",exists},{"isFile",file},{"isFolder",folder},{"fileLength",totalLength},
            {"createTime",exists?info.birthTime():QDateTime()},{"editTime",exists?info.lastModified():QDateTime()},
            {"isHidden",exists&&info.isHidden()},{"isReadonly",exists&&!(info.permissions()&QFileDevice::WriteUser)},
            {"isSystem",exists&&(GetFileAttributesW(reinterpret_cast<LPCWSTR>(path.utf16()))&FILE_ATTRIBUTE_SYSTEM)!=0},{"fileCount",fileCount},
            {"lnkTarget",QString()},{"lnkArguments",QString()},{"md5hash",QString()},{"sha1hash",QString()},{"sha256hash",QString()},{"metaData",QString()}};
        values["crc32hash"]=QString();
        if(file&&info.suffix().compare(QStringLiteral("lnk"),Qt::CaseInsensitive)==0){
            QString lnkTarget,lnkArgs,lnkDir,lnkDesc,lnkErr;
            if(resolveWindowsShortcut(path,lnkTarget,lnkArgs,lnkDir,lnkDesc,lnkErr)){
                values["lnkTarget"]=lnkTarget;values["lnkArguments"]=lnkArgs;
            }
        }
        if(file){QFile input(path);if(input.open(QIODevice::ReadOnly)){
            const auto bytes=input.readAll();values["md5hash"]=QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Md5).toHex());
            values["sha1hash"]=QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha1).toHex());
            values["sha256hash"]=QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
            quint32 crc=0xffffffffu;for(const auto byte:bytes){crc^=static_cast<quint8>(byte);for(int bit=0;bit<8;++bit)crc=(crc>>1)^((crc&1u)?0xedb88320u:0u);}
            values["crc32hash"]=QString::number(crc^0xffffffffu,16).rightJustified(8,QLatin1Char('0'));
        }}
        auto next=context;for(auto it=values.cbegin();it!=values.cend();++it){const auto target=op.raw(it.key());if(!target.isEmpty()&&!next.assign(target,it.value(),error))return false;}
        context=std::move(next);return true;
    }
    if(kind==StepType::CheckProcessExists){
        const auto name=op.text("process");const bool stop=op.flag("stopIfFail");if(!op.ok)return false;
        QString normalized=name;normalized.replace(QRegularExpression("\\.exe$"),"");QVector<DWORD> pids;
        HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(snapshot!=INVALID_HANDLE_VALUE){PROCESSENTRY32W entry{sizeof(entry)};
            if(Process32FirstW(snapshot,&entry))do{auto executable=QString::fromWCharArray(entry.szExeFile);if(executable.endsWith(".exe",Qt::CaseInsensitive))executable.chop(4);if(executable.compare(normalized,Qt::CaseInsensitive)==0)pids.append(entry.th32ProcessID);}while(Process32NextW(snapshot,&entry));CloseHandle(snapshot);}
        QVariantList pidList;for(const auto pid:pids)pidList.append(static_cast<qulonglong>(pid));
        HWND mainWindow=nullptr;if(!pids.isEmpty()){ProcessSearchData search{&pids,&mainWindow};EnumWindows(collectProcessWindow,reinterpret_cast<LPARAM>(&search));}
        QVariantMap values{{"isExists",!pids.isEmpty()},{"isSuccess",true},{"pidList",pidList},{"pid",pids.isEmpty()?0:static_cast<qulonglong>(pids.first())},
            {"mainwinTitle",windowTitle(mainWindow)},{"mainWinHandle",static_cast<qulonglong>(reinterpret_cast<quintptr>(mainWindow))},{"path",pids.isEmpty()?QString():processExecutablePath(pids.first())},{"startTime",pids.isEmpty()?QDateTime():processStartTime(pids.first())}};
        auto next=context;for(auto it=values.cbegin();it!=values.cend();++it){const auto target=op.raw(it.key());if(!target.isEmpty()&&!next.assign(target,it.value(),error))return false;}
        if(pids.isEmpty()&&stop)return op.fail(QStringLiteral("未找到进程：%1").arg(name));context=std::move(next);return true;
    }
    if(kind==StepType::GetActiveProcessInfo){
        const bool stop=op.flag("stopIfFail");if(!op.ok)return false;DWORD pid=0;const auto hwnd=GetForegroundWindow();GetWindowThreadProcessId(hwnd,&pid);const auto path=processExecutablePath(pid);
        const bool success=pid!=0&&!path.isEmpty();QVariantMap values{{"pid",static_cast<qulonglong>(pid)},{"procName",QFileInfo(path).completeBaseName()},{"path",path},{"isSuccess",success}};
        auto next=context;for(auto it=values.cbegin();it!=values.cend();++it){const auto target=op.raw(it.key());if(!target.isEmpty()&&!next.assign(target,it.value(),error))return false;}
        if(!success&&stop)return op.fail(QStringLiteral("无法获取前台进程信息。"));context=std::move(next);return true;
    }
    if(kind==StepType::GetWindowTitle){
        const auto which=op.raw("which");const bool stop=op.flag("stopIfFail"),regex=op.flag("useRegex"),visible=op.flag("onlyVisible");if(!op.ok)return false;
        HWND hwnd=nullptr;QVector<HWND> windows;
        if(which=="foreground")hwnd=GetForegroundWindow();
        else if(which=="fromHwnd"){bool ok=false;const auto raw=op.value("hWnd");const auto value=raw.toULongLong(&ok);if(ok)hwnd=reinterpret_cast<HWND>(static_cast<quintptr>(value));}
        else if(which=="findWindow"){
            const auto className=op.raw("className").isEmpty()?op.text("classFilter"):op.text("className");
            windows=topLevelWindows(visible,op.text("windowName"),className,regex);
            const auto processFilter=op.text("procIdOrName");
            if(!processFilter.isEmpty()){
                bool pidOk=false;const auto wantedPid=processFilter.toULongLong(&pidOk);
                windows.erase(std::remove_if(windows.begin(),windows.end(),[&](HWND candidate){
                    DWORD pid=0;GetWindowThreadProcessId(candidate,&pid);const auto path=processExecutablePath(pid);
                    return pidOk?pid!=wantedPid:QFileInfo(path).completeBaseName().compare(processFilter,Qt::CaseInsensitive)!=0;
                }),windows.end());
            }
        }
        else if(which=="top_windows")windows=topLevelWindows(visible,{}, {},false);
        if(!windows.isEmpty())hwnd=windows.first();
        if(which=="top_windows"){
            QVariantMap all;for(const auto item:windows)all.insert(QString::number(reinterpret_cast<quintptr>(item)),windowTitle(item));
            if(!op.raw("output").isEmpty()){auto next=context;if(!next.assign(op.raw("output"),all,error))return false;context=std::move(next);return true;}
        }
        const bool success=hwnd&&IsWindow(hwnd);if(!success&&stop)return op.fail(QStringLiteral("未找到目标窗口。"));
        const auto values=describeWindow(hwnd);auto next=context;for(auto it=values.cbegin();it!=values.cend();++it){const auto target=op.raw(it.key());if(!target.isEmpty()&&!next.assign(target,it.value(),error))return false;}
        if(!op.raw("output").isEmpty()&&!next.assign(op.raw("output"),windowTitle(hwnd),error))return false;context=std::move(next);return true;
    }
    if(kind==StepType::GetExplorerPath){
        const auto operation=op.raw("operation"),path=op.text("path");const bool stop=op.flag("stopIfFail");if(!op.ok)return false;
        if(operation=="setPath"){QString openError;if(!platform::openTarget(path,openError)){if(stop)return op.fail(openError);return op.output("isSuccess",false);}return op.output("isSuccess",true);}
        const auto paths=openedExplorerPaths();const auto foreground=GetForegroundWindow();const auto cls=windowClass(foreground);const bool explorer=cls=="CabinetWClass"||cls=="ExploreWClass";
        if(paths.isEmpty()&&!explorer&&stop)return op.fail(QStringLiteral("无法获取当前路径，请在资源管理器中执行本操作。"));
        QVariantList pathList;for(const auto& item:paths)pathList.append(item);
        auto next=context;if(!op.raw("output").isEmpty()&&!next.assign(op.raw("output"),pathList,error))return false;
        if(!op.raw("lastPath").isEmpty()&&!next.assign(op.raw("lastPath"),paths.isEmpty()?QString():paths.first(),error))return false;
        if(!op.raw("isSuccess").isEmpty()&&!next.assign(op.raw("isSuccess"),!paths.isEmpty()||explorer,error))return false;context=std::move(next);return true;
    }
    if(kind==StepType::RecordInput){
        const auto validation=validateDataModule(step);if(!validation.isEmpty())return op.fail(validation);
        const bool recordMouseMove=op.flag("recordMouseMove"),autoStart=op.flag("autoStart"),stopIfFail=op.flag("stopIfFail");
        const auto prepare=op.text("prepareSeconds").toDouble();if(!op.ok)return false;
        QString data;QString recordError;
        const bool success=recordInputSequence(recordMouseMove,prepare,autoStart,data,recordError);
        auto next=context;
        if(!op.raw("isSuccess").isEmpty()&&!next.assign(op.raw("isSuccess"),success,error))return false;
        if(success&&!op.raw("output").isEmpty()&&!next.assign(op.raw("output"),data,error))return false;
        if(!success){
            if(stopIfFail)return op.fail(recordError.isEmpty()?QStringLiteral("键鼠录制失败。"):recordError);
            context=std::move(next);error.clear();return true;
        }
        context=std::move(next);return true;
    }
    if(kind==StepType::PlayInput){
        const auto validation=validateDataModule(step);if(!validation.isEmpty())return op.fail(validation);
        const auto data=op.text("data");const auto speed=op.text("speed").toDouble();const bool stopIfFail=op.flag("stopIfFail");if(!op.ok)return false;
        QString replayError;
        const bool success=replayInputSequence(data,speed,services.cancelled,replayError);
        auto next=context;
        if(!op.raw("isSuccess").isEmpty()&&!next.assign(op.raw("isSuccess"),success,error))return false;
        if(!success){
            if(stopIfFail)return op.fail(replayError.isEmpty()?QStringLiteral("键鼠重放失败。"):replayError);
            context=std::move(next);error.clear();return true;
        }
        context=std::move(next);return true;
    }
    if(kind==StepType::ScreenCapture){
        const auto validation=validateDataModule(step);if(!validation.isEmpty())return op.fail(validation);
        const auto source=op.raw("source");QPixmap pixmap;
        if(source=="captureContext"){
            if(!services.extraContext||!services.extraContext->hasCapture())return op.fail(QStringLiteral("当前动作没有快速截图上下文。"));
            pixmap=QPixmap::fromImage(services.extraContext->captureImage);
        }else if(source=="window"){
            auto window=services.targetWindow;if(!window)window=platform::foregroundWindow();
            if(!window||!platform::isExternalWindow(window))return op.fail(QStringLiteral("未找到可截图的活动窗口。"));
            RECT rect{};if(!GetWindowRect(reinterpret_cast<HWND>(window),&rect))return op.fail(QStringLiteral("无法读取活动窗口区域。"));
            const auto image=captureDesktopRect(QRect(QPoint(rect.left,rect.top),QPoint(rect.right-1,rect.bottom-1)));
            if(image.isNull())return op.fail(QStringLiteral("活动窗口截图失败。"));
            pixmap=QPixmap::fromImage(image);
        }else if(source=="region"){
            bool xOk=false,yOk=false,wOk=false,hOk=false;const int x=op.text("x").toInt(&xOk),y=op.text("y").toInt(&yOk),width=op.text("width").toInt(&wOk),height=op.text("height").toInt(&hOk);
            if(!xOk||!yOk||!wOk||!hOk||width<=0||height<=0)return op.fail(QStringLiteral("截图区域参数无效。"));
            pixmap=QPixmap::fromImage(captureDesktopRect(QRect(x,y,width,height)));
        }else{
            auto* screen=QGuiApplication::screenAt(QCursor::pos());if(!screen)screen=QGuiApplication::primaryScreen();
            if(!screen)return op.fail(QStringLiteral("未找到可用显示器。"));
            pixmap=QPixmap::fromImage(captureDesktopRect(screen->geometry()));
        }
        if(pixmap.isNull())return op.fail(QStringLiteral("截图失败，系统未返回图像。"));
        const auto image=pixmap.toImage();const auto path=op.text("path");const bool clipboard=op.flag("clipboard");if(!op.ok)return false;
        if(!path.isEmpty()){
            const QFileInfo info(path);if(!QDir().mkpath(info.absolutePath()))return op.fail(QStringLiteral("无法创建截图目录。"));
            if(!image.save(path))return op.fail(QStringLiteral("截图保存失败：%1").arg(path));
        }
        if(clipboard){QApplication::clipboard()->setImage(image,QClipboard::Clipboard);if(QApplication::clipboard()->image().isNull())return op.fail(QStringLiteral("截图写入剪贴板失败。"));}
        return op.output("result",path);
    }
    if(kind==StepType::StateStorage){
        const auto validation=validateDataModule(step);if(!validation.isEmpty())return op.fail(validation);
        const auto method=op.raw("operation");
        if(method=="setBadgeText"||method=="setBadgeIcon"||method=="setExtraMenu"){
            if(!services.adornmentStore)return op.fail(QStringLiteral("动作修饰服务未配置。"));
            auto next=context;const auto target=op.raw("success");
            if(!target.isEmpty()&&!next.assign(target,true,error))return false;
            ActionAdornment adornment;bool success=false;
            if(method=="setExtraMenu"){
                const auto menu=op.text("extraMenu");if(!op.ok)return false;
                success=services.adornmentStore->setExtraMenu(services.actionId,menu,adornment,error);
            }else if(method=="setBadgeText"){
                const auto text=op.text("badgeText"),background=op.text("badgeBackground"),foreground=op.text("badgeForeground");if(!op.ok)return false;
                success=services.adornmentStore->setText(services.actionId,text,background,foreground,adornment,error);
            }else{
                const auto icon=op.text("badgeIcon");if(!op.ok)return false;
                success=services.adornmentStore->setIcon(services.actionId,icon,adornment,error);
            }
            if(!success){if(target.isEmpty())return false;error.clear();next=context;if(!next.assign(target,false,error))return false;}
            context=std::move(next);
            if(success&&services.adornmentChanged)services.adornmentChanged(adornment);return true;
        }
        if(!services.stateStore)return op.fail(QStringLiteral("状态存储服务未配置。"));
        const bool write=method.startsWith("write"),global=method.endsWith("Global");
        const auto key=op.text("key");if(!op.ok)return false;
        if(key.isEmpty()||key.contains(QChar::Null))return op.fail(QStringLiteral("状态名称 / 键不能为空或包含空字符。"));
        auto next=context;
        const auto outputs=[&](bool success,const QString& text){
            const QVector<QPair<QString,QVariant>> values=write?QVector<QPair<QString,QVariant>>{{"success",success}}:
                QVector<QPair<QString,QVariant>>{{"result",text},{"empty",text.isEmpty()},{"success",success}};
            for(const auto& pair:values){const auto target=op.raw(pair.first);if(!target.isEmpty()&&!next.assign(target,pair.second,error))return false;}return true;
        };
        const auto failed=[&]{
            if(op.raw("success").isEmpty())return false;
            const auto failure=error;error.clear();next=context;
            if(!outputs(false,{}))return false;
            if(services.cancelled&&services.cancelled()){error=failure;return false;}
            context=std::move(next);error.clear();return true;
        };
        if(write){
            const auto input=op.value("value");if(!op.ok)return false;
            const auto text=input.metaType().id()==QMetaType::QDateTime?input.toDateTime().toString(Qt::ISODateWithMs):ExecutionContext::text(input);
            if(!outputs(true,{}))return false;
            if(services.cancelled&&services.cancelled())return op.fail(QStringLiteral("状态操作已取消。"));
            if(!services.stateStore->write(services.actionId,global,key,text,error))return failed();
        }else{
            QString text;bool found=false;
            if(!services.stateStore->read(services.actionId,global,key,text,found,error))return failed();
            if(!found){text=op.text("default");if(!op.ok)return false;}
            const bool prompt=op.flag("prompt");if(!op.ok)return false;
            bool entered=false;
            if(!found&&text.isEmpty()&&prompt){
                const auto title=op.text("title");if(!op.ok)return false;
                if(!services.promptState)return op.fail(QStringLiteral("状态输入窗口未配置。"));
                if(!services.promptState(title,text))return op.fail(QStringLiteral("状态输入已取消。"));entered=true;
            }
            if(!outputs(true,text))return false;
            if(services.cancelled&&services.cancelled())return op.fail(QStringLiteral("状态操作已取消。"));
            if(entered&&!services.stateStore->write(services.actionId,global,key,text,error))return failed();
        }
        context=std::move(next);return true;
    }
    if(kind==StepType::GetDateTime){
        const auto validation=validateDataModule(step);if(!validation.isEmpty())return op.fail(validation);
        const auto source=op.raw("source");const bool utc=op.flag("utc");QDateTime date;
        if(source=="now")date=utc?QDateTime::currentDateTimeUtc():QDateTime::currentDateTime();
        else if(source=="text"){
            const auto input=op.text("input"),format=op.text("parseFormat"),culture=op.text("parseCulture");
            if(!op.ok||!parseDateTimeText(input,format,culture,date,error))return false;
            if(utc){const auto rawDate=date;if(rawDate.timeSpec()==Qt::LocalTime)date=QDateTime(rawDate.date(),rawDate.time(),QTimeZone::UTC);else date=rawDate.toUTC();}
        }else if(source=="variable"){
            const auto name=op.raw("variable");if(!context.values().contains(name)||context.values().value(name).metaType().id()!=QMetaType::QDateTime)return op.fail(QStringLiteral("请选择日期时间变量。"));
            date=context.values().value(name).toDateTime();
        }else {
            bool numeric=false;const auto raw=op.value("input");const auto input=raw.toDouble(&numeric);const double ms=input*(source=="unixSeconds"?1000:1);
            if(!op.ok||!numeric||!std::isfinite(ms)||std::abs(ms)>9007199254740991.0||std::floor(ms)!=ms||raw.metaType().id()==QMetaType::Bool)return op.fail(QStringLiteral("Unix 时间戳无效或超出范围。"));
            const auto offset=static_cast<qint64>(ms);date=QDateTime::fromMSecsSinceEpoch(offset,QTimeZone::UTC);
            if(!utc)date=QDateTime(date.date(),date.time());
        }
        for(const auto& pair:QVector<QPair<QString,QString>>{{"months","AddMonths"},{"days","AddDays"},{"hours","AddHours"},{"minutes","AddMinutes"},{"seconds","AddSeconds"}}){
            const auto amount=op.value(pair.first);if(!op.ok)return false;const auto next=temporalMethod(date,pair.second,{amount},error);if(!error.isEmpty())return false;date=next.toDateTime();
        }
        if(!date.isValid()||date.date().year()<1||date.date().year()>9999)return op.fail(QStringLiteral("日期超出 1–9999 年范围。"));
        QString formatted;if(!op.raw("textResult").isEmpty()){
            const auto format=op.text("format"),culture=op.text("culture");if(!op.ok)return false;formatted=formatDateTimeText(date,format,culture,error);if(!error.isEmpty())return false;
        }
        const qint64 milliseconds=utc?date.toMSecsSinceEpoch():QDateTime(date.date(),date.time(),QTimeZone::UTC).toMSecsSinceEpoch();
        const QVariant timestamp=op.raw("timestampUnit")=="milliseconds"?QVariant(milliseconds):QVariant(milliseconds/1000);
        const QMap<QString,QVariant> outputs{{"result",date},{"textResult",formatted},{"timestamp",timestamp},{"year",date.date().year()},
            {"month",date.date().month()},{"day",date.date().day()},{"hour",date.time().hour()},{"minute",date.time().minute()},{"second",date.time().second()},
            {"dayOfWeek",date.date().dayOfWeek()%7},{"dayOfYear",date.date().dayOfYear()}};
        auto next=context;for(auto it=outputs.cbegin();it!=outputs.cend();++it){const auto target=op.raw(it.key());if(!target.isEmpty()&&!next.assign(target,it.value(),error))return false;}
        context=std::move(next);return true;
    }
    if(kind==StepType::SplitText||kind==StepType::JoinList){
        const auto input=op.value("input");auto separator=op.text("separator");if(op.flag("escape"))separator=unescape(separator);
        if(kind==StepType::SplitText){QVariantList list;const auto source=ExecutionContext::text(input);const bool skip=op.flag("skipEmpty");
            if(separator.isEmpty()){for(const auto& c:source)list.append(QString(c));}
            else for(const auto& part:source.split(separator,skip?Qt::SkipEmptyParts:Qt::KeepEmptyParts))list.append(part);result=list;
        }else{if(input.metaType().id()!=QMetaType::QVariantList)return op.fail(QStringLiteral("输入需要列表变量。"));QStringList parts;for(const auto& item:input.toList())parts.append(ExecutionContext::text(item));result=parts.join(separator);}
    }else if(kind==StepType::ReplaceText){
        auto source=op.text("input");QVector<QPair<QString,QString>> pairs;
        if(op.raw("operation")=="batch"){
            auto lines=op.text("pairs").split('\n',Qt::SkipEmptyParts);QString separator="|";
            if(!lines.isEmpty()&&lines[0].startsWith("|=")){separator=lines.takeFirst().mid(2).trimmed();if(separator.isEmpty())return op.fail(QStringLiteral("批量分隔符不能为空。"));}
            for(auto line:lines){if(line.endsWith('\r'))line.chop(1);const auto delimiter=separator=="|"&&line.contains("|||")?QString("|||"):separator;const auto at=line.indexOf(delimiter);if(at<0)return op.fail(QStringLiteral("批量替换行缺少分隔符。"));pairs.append({line.left(at),line.mid(at+delimiter.size())});}
        }else pairs.append({op.text("find"),op.text("replacement")});
        const bool regex=op.flag("regex"),ignoreCase=op.flag("ignoreCase"),escapeFind=op.flag("escapeFind"),escapeReplacement=op.flag("escapeReplacement");
        QRegularExpression::PatternOptions options=QRegularExpression::UseUnicodePropertiesOption;
        if(ignoreCase)options|=QRegularExpression::CaseInsensitiveOption;if(op.flag("multiline"))options|=QRegularExpression::MultilineOption;if(op.flag("singleline"))options|=QRegularExpression::DotMatchesEverythingOption;
        for(auto pair:pairs){if(escapeFind)pair.first=unescape(pair.first);if(escapeReplacement)pair.second=unescape(pair.second);
            if(pair.first.isEmpty())return op.fail(QStringLiteral("查找内容不能为空。"));
            if(regex){QRegularExpression pattern(pair.first,options);if(!pattern.isValid())return op.fail(pattern.errorString());
                QString replaced;qsizetype pos=0;auto matches=pattern.globalMatch(source);
                while(matches.hasNext()){const auto match=matches.next();replaced+=source.mid(pos,match.capturedStart()-pos);QString replacement;
                    for(qsizetype i=0;i<pair.second.size();++i){if(pair.second[i]!='$'||i+1>=pair.second.size()){replacement+=pair.second[i];continue;}
                        const auto c=pair.second[++i];if(c=='$'){replacement+='$';continue;}
                        if(c=='&'){replacement+=match.captured();continue;}
                        if(c=='{'){const auto close=pair.second.indexOf('}',i+1);if(close>=0){replacement+=match.captured(pair.second.mid(i+1,close-i-1));i=close;continue;}}
                        if(c.isDigit()){QString group=c;while(i+1<pair.second.size()&&pair.second[i+1].isDigit())group+=pair.second[++i];replacement+=match.captured(group.toInt());}
                        else{replacement+='$';replacement+=c;}
                    }replaced+=replacement;pos=match.capturedEnd();
                }source=replaced+source.mid(pos);
            }else source.replace(pair.first,pair.second,ignoreCase?Qt::CaseInsensitive:Qt::CaseSensitive);
        }result=source;
    }else if(kind==StepType::ProcessText){
        auto source=op.text("input");const auto method=op.raw("operation");
        if(method=="upper")source=source.toUpper();else if(method=="lower")source=source.toLower();else if(method=="trim")source=source.trimmed();
        else if(method=="trimStart"){qsizetype i=0;while(i<source.size()&&source[i].isSpace())++i;source.remove(0,i);}
        else if(method=="trimEnd"){while(!source.isEmpty()&&source.back().isSpace())source.chop(1);}
        else if(method=="reverse"){auto codepoints=source.toStdU32String();std::reverse(codepoints.begin(),codepoints.end());source=QString::fromUcs4(codepoints.data(),codepoints.size());}
        else if(method=="urlEncode")source=QString::fromLatin1(QUrl::toPercentEncoding(source));else if(method=="urlDecode")source=QUrl::fromPercentEncoding(source.toUtf8().replace('+',' '));
        else if(method=="htmlEncode")source=source.toHtmlEscaped();else if(method=="htmlDecode")source=decodeHtml(source);
        else if(method=="splitCamel"){source.replace(QRegularExpression("([a-z0-9])([A-Z])"),"\\1 \\2");source.replace(QRegularExpression("([A-Z])([A-Z][a-z])"),"\\1 \\2");}
        else if(method=="base64Encode")source=QString::fromLatin1(source.toUtf8().toBase64());
        else if(method=="base64Decode"){const auto decoded=QByteArray::fromBase64Encoding(source.toLatin1(),QByteArray::AbortOnBase64DecodingErrors);if(!decoded)return op.fail(QStringLiteral("Base64 内容无效。"));if(!decodeText(decoded.decoded,"utf8",source,error))return false;}
        else if(method=="md5"||method=="sha1"||method=="sha256")source=QString::fromLatin1(QCryptographicHash::hash(source.toUtf8(),method=="md5"?QCryptographicHash::Md5:method=="sha1"?QCryptographicHash::Sha1:QCryptographicHash::Sha256).toHex());
        else if(method=="formatJson"){const auto json=QJsonDocument::fromJson(source.toUtf8());if(json.isNull())return op.fail(QStringLiteral("JSON 内容无效。"));source=QString::fromUtf8(json.toJson(QJsonDocument::Indented));}
        else if(method=="jsonEscape"){const auto json=QJsonDocument(QJsonArray{source}).toJson(QJsonDocument::Compact);source=QString::fromUtf8(json.mid(1,json.size()-2));}
        else if(method=="unicodeDecode"){QRegularExpression pattern("\\\\u([0-9a-fA-F]{4})");auto matches=pattern.globalMatch(source);QString decoded;qsizetype pos=0;while(matches.hasNext()){const auto m=matches.next();decoded+=source.mid(pos,m.capturedStart()-pos);decoded+=QChar(m.captured(1).toUShort(nullptr,16));pos=m.capturedEnd();}source=decoded+source.mid(pos);}
        else if(method=="environment"){const auto count=ExpandEnvironmentStringsW(reinterpret_cast<const wchar_t*>(source.utf16()),nullptr,0);if(!count||count>10000000)return op.fail(QStringLiteral("环境变量展开失败。"));QString expanded(count,Qt::Uninitialized);ExpandEnvironmentStringsW(reinterpret_cast<const wchar_t*>(source.utf16()),reinterpret_cast<wchar_t*>(expanded.data()),count);expanded.chop(1);source=expanded;}
        else if(method=="title"){bool word=true;for(auto& c:source){if(c.isLetter()){c=word?c.toUpper():c.toLower();word=false;}else word=!c.isDigit();}}
        else if(method=="substring"||method=="insert"||method=="remove"){
            qsizetype index=0,length=0;if(!op.index("index",source.size(),index,true)||!op.count("length",length))return false;
            if(method=="substring")source=source.mid(index,length==0?-1:length);else if(method=="insert")source.insert(index,op.text("content"));else{if(length>source.size()-index)return op.fail(QStringLiteral("移除长度超出范围。"));source.remove(index,length);}
        }else if(method=="append")source+=op.text("content");
        else if(method=="padLeft"||method=="padRight"){qsizetype length=0;if(!op.count("length",length))return false;const auto content=op.text("content");if(content.size()!=1)return op.fail(QStringLiteral("补齐字符需为一个字符。"));source=method=="padLeft"?source.rightJustified(length,content[0]):source.leftJustified(length,content[0]);}
        else{
            const bool crlf=source.contains("\r\n");auto lines=source.split(QRegularExpression("\\r\\n|\\n|\\r"),Qt::KeepEmptyParts);
            if(method=="sort"||method=="sortDescending"){std::stable_sort(lines.begin(),lines.end());if(method=="sortDescending")std::reverse(lines.begin(),lines.end());}
            else if(method=="reverseLines")std::reverse(lines.begin(),lines.end());
            else if(method=="removeEmpty"||method=="collapseEmpty"){QStringList filtered;bool previousEmpty=false;for(const auto& line:lines){const bool empty=line.trimmed().isEmpty();if(!empty||(method=="collapseEmpty"&&!previousEmpty))filtered.append(line);previousEmpty=empty;}lines=filtered;}
            else return op.fail(QStringLiteral("文本操作尚未实现。"));source=lines.join(crlf?"\r\n":"\n");
        }result=source;
    }else if(kind==StepType::ListOperation){
        const auto name=op.raw("list");const auto input=context.values().value(name);if(input.metaType().id()!=QMetaType::QVariantList)return op.fail(QStringLiteral("请选择列表变量。"));
        auto list=input.toList();const auto method=op.raw("operation");bool mutate=false;qsizetype index=0;result=list;
        if(method=="get"||method=="insert"||method=="set"||method=="removeAt"||method=="slice")if(!op.index("index",list.size(),index,method=="insert"||method=="slice"))return false;
        if(method=="get")result=list[index];else if(method=="indexOf")result=list.indexOf(op.value("value"));
        else if(method=="add"){list.append(op.value("value"));mutate=true;}else if(method=="insert"){list.insert(index,op.value("value"));mutate=true;}
        else if(method=="set"){list[index]=op.value("value");mutate=true;}else if(method=="removeAt"){list.removeAt(index);mutate=true;}
        else if(method=="removeValue"){list.removeAll(op.value("value"));mutate=true;}else if(method=="clear"){list.clear();mutate=true;}
        else if(method=="reverse"){std::reverse(list.begin(),list.end());mutate=true;}
        else if(method=="sort"||method=="sortDescending"||method=="naturalSort"){
            QCollator collator;collator.setNumericMode(method=="naturalSort");std::stable_sort(list.begin(),list.end(),[&](const QVariant& a,const QVariant& b){return collator.compare(ExecutionContext::text(a),ExecutionContext::text(b))<0;});if(method=="sortDescending")std::reverse(list.begin(),list.end());result=list;
        }else if(method=="slice"){qsizetype length=0;if(!op.count("length",length))return false;list=list.mid(index,length);result=list;}
        else if(method=="concat"){const auto other=op.value("list2");if(other.metaType().id()!=QMetaType::QVariantList)return op.fail(QStringLiteral("列表 2 需要列表变量或 JSON 数组。"));list.append(other.toList());result=list;}
        else if(method=="distinct"){QVariantList unique;for(const auto& v:list)if(!unique.contains(v))unique.append(v);list=unique;result=list;}
        else if(method=="removeRegex"||method=="keepRegex"||method=="filterRegex"||method=="filter"){
            const auto pattern=op.text(method=="filter"?"value":"pattern");QRegularExpression regex(pattern,QRegularExpression::UseUnicodePropertiesOption);if(method!="filter"&&!regex.isValid())return op.fail(regex.errorString());QVariantList filtered;
            for(const auto& item:list){const auto text=ExecutionContext::text(item);const bool match=method=="filter"?text.contains(pattern,Qt::CaseInsensitive):regex.match(text).hasMatch();if(match!=(method=="removeRegex"))filtered.append(item);}
            list=filtered;result=list;mutate=method=="removeRegex"||method=="keepRegex";
        }else if(method!="info")return op.fail(QStringLiteral("列表操作无效。"));
        if(mutate){
            if(!op.ok||!context.mutateCollection(name,list,error))return false;
            result=list;
        }
        if(!op.ok)return false;
        return ((mutate && op.raw("result")==name) || op.output("result",result)) &&
               op.output("empty",list.isEmpty()) && op.output("count",list.size());
    }else if(kind==StepType::DictionaryOperation){
        const auto method=op.raw("operation"),name=op.raw("dictionary");QVariantMap map;bool success=true;
        if(method=="fromQuery"){
            for(const auto& item:QUrlQuery(op.text("value")).queryItems(QUrl::FullyDecoded))map.insert(item.first,item.second);result=map;
        }else{
            const auto input=context.values().value(name);if(input.metaType().id()!=QMetaType::QVariantMap)return op.fail(QStringLiteral("请选择词典变量。"));map=input.toMap();
            auto key=op.text("key");if(op.flag("ignoreCase")){for(auto it=map.cbegin();it!=map.cend();++it)if(it.key().compare(key,Qt::CaseInsensitive)==0){key=it.key();break;}}
            if(method=="get"){success=map.contains(key);result=map.value(key);}
            else if(method=="set"||method=="setText"||method=="remove"){
                if(method=="remove")success=map.remove(key)>0;
                else{
                    const auto value=op.value("value");
                    map.insert(key,method=="setText"?QVariant(ExecutionContext::text(value)):value);
                }
                if(!op.ok||!context.mutateCollection(name,map,error))return false;
                result=map;
            }
            else if(method=="keys"){QVariantList keys;for(const auto& k:map.keys())keys.append(k);result=keys;}
            else if(method=="values"){QVariantList values;for(const auto& v:map)values.append(v);result=values;}
            else if(method=="invert"){QVariantMap inverted;for(auto it=map.cbegin();it!=map.cend();++it){if(it.value().metaType().id()!=QMetaType::QString||inverted.contains(it.value().toString())){success=false;break;}inverted.insert(it.value().toString(),it.key());}if(success)result=inverted;}
            else if(method=="toQuery"){QUrlQuery query;for(auto it=map.cbegin();it!=map.cend();++it)query.addQueryItem(it.key(),ExecutionContext::text(it.value()));result=query.toString(QUrl::FullyEncoded);}
            else return op.fail(QStringLiteral("词典操作无效。"));
        }
        if(!op.ok)return false;
        if(!success){if(op.raw("success").isEmpty())return op.fail(QStringLiteral("词典键不存在或键值无法翻转。"));return op.output("success",false);}
        const bool inPlace=method=="set" || method=="setText" || method=="remove";
        return ((inPlace && op.raw("result")==name) || op.output("result",result)) && op.output("success",true);
    }else if(kind==StepType::ReadTextFile||kind==StepType::WriteTextFile){
        const auto path=op.text("path"),encoding=op.raw("encoding");if(!op.ok)return false;
        if(path.isEmpty()||path.contains(QChar::Null))return op.fail(QStringLiteral("文件路径无效。"));
        if(kind==StepType::ReadTextFile){QFile file(path);if(!file.open(QIODevice::ReadOnly))return op.fail(file.errorString());if(file.size()>64*1024*1024)return op.fail(QStringLiteral("文本文件超过 64 MB。"));QString text;if(!decodeText(file.readAll(),encoding,text,error))return false;result=text;}
        else{const auto text=op.text("content");if(!op.ok)return false;QByteArray bytes;if(!encodeText(text,encoding,bytes,error))return false;QSaveFile file(path);if(!file.open(QIODevice::WriteOnly))return op.fail(file.errorString());if(file.write(bytes)!=bytes.size()||!file.commit())return op.fail(file.errorString());return true;}
    }else return op.fail(QStringLiteral("模块未实现。"));
    return op.ok&&op.output("result",result);
}
} // namespace ap
