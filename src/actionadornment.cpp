#include "actionadornment.h"
#include "actionmenu.h"
#include "vectoricon.h"
#include <QApplication>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QLockFile>
#include <QPainter>
#include <QRegularExpression>
#include <QSaveFile>
#include <algorithm>

static void initializeBadgeResources() { Q_INIT_RESOURCE(badge_icons); }
namespace ap {
namespace {
constexpr qint64 MaximumBytes=8*1024*1024;
const QJsonObject& icons()
{
    static const auto mapping=[]{initializeBadgeResources();QFile file(":/badges/fontawesome-icons.json");
        if(!file.open(QIODevice::ReadOnly))return QJsonObject();return QJsonDocument::fromJson(file.readAll()).object();}();
    return mapping;
}
bool colorValid(const QString& color)
{
    static const QRegularExpression pattern("^#[0-9a-fA-F]{6}$");return pattern.match(color).hasMatch();
}
bool read(const QString& path,QJsonObject& data,QString& error)
{
    if(path.isEmpty()){error=QStringLiteral("动作修饰存储目录未配置。");return false;}
    QFile file(path);if(!file.exists())return true;
    if(!file.open(QIODevice::ReadOnly)){error=file.errorString();return false;}
    if(file.size()>MaximumBytes){error=QStringLiteral("动作修饰文件超过 8 MB。");return false;}
    QJsonParseError parse;const auto doc=QJsonDocument::fromJson(file.readAll(),&parse);
    if(parse.error!=QJsonParseError::NoError||!doc.isObject()){error=QStringLiteral("动作修饰文件格式无效。");return false;}
    data=doc.object();return true;
}
bool decode(const QJsonObject& fields,ActionAdornment& result,QString& error)
{
    for(const auto& name:{"text","background","foreground","icon"})if(fields.contains(name)&&!fields.value(name).isString()){
        error=QStringLiteral("动作徽标字段必须为文本。");return false;
    }
    ActionAdornment next;next.text=fields.value("text").toString();next.icon=fields.value("icon").toString();
    if(fields.contains("extraMenu") && !fields.value("extraMenu").isString()){
        error=QStringLiteral("附加的右键菜单项必须为文本。");return false;
    }
    next.extraMenu=fields.value("extraMenu").toString();
    if(!next.extraMenu.isEmpty()){
        parseActionMenu(next.extraMenu,&error);
        if(!error.isEmpty())return false;
    }
    next.background=fields.value("background").toString("#ff0000");next.foreground=fields.value("foreground").toString("#ffffff");
    if(!colorValid(next.background)||!colorValid(next.foreground)){error=QStringLiteral("徽标颜色需为 #RRGGBB。");return false;}
    if(!validBadgeIcon(next.icon)){error=QStringLiteral("徽标图标需为 fa:名称:#RRGGBB，且名称存在。");return false;}
    result=std::move(next);return true;
}
}
bool validBadgeIcon(const QString& specification)
{
    if(specification.isEmpty())return true;
    const auto parts=specification.split(':');
    return parts.size()==3 && parts[0]=="fa" && colorValid(parts[2]) &&
           (icons().contains(parts[1]) || vectorGlyph(parts[1]));
}
QImage badgeIcon(const QString& specification,int size)
{
    if(specification.isEmpty()||size<1||size>1024||!validBadgeIcon(specification))return {};
    const auto parts=specification.split(':');
    if(const auto* glyph=vectorGlyph(parts[1]))return renderVectorGlyph(*glyph,QColor(parts[2]),size);
    static const auto family=[]{initializeBadgeResources();const auto id=QFontDatabase::addApplicationFont(":/badges/fontawesome-webfont.ttf");
        const auto families=QFontDatabase::applicationFontFamilies(id);return families.isEmpty()?QString():families.first();}();
    if(family.isEmpty())return {};
    QImage image(size,size,QImage::Format_ARGB32_Premultiplied);image.fill(Qt::transparent);
    QPainter painter(&image);painter.setRenderHint(QPainter::TextAntialiasing);painter.setPen(QColor(parts[2]));
    QFont font(family);font.setPixelSize(std::max(1,size-2));painter.setFont(font);
    painter.drawText(image.rect(),Qt::AlignCenter,QString(QChar(icons().value(parts[1]).toInt())));return image;
}
void paintActionBadges(QPainter& painter,const QRect& bounds,const ActionAdornment& value,int iconOffset)
{
    if(bounds.isEmpty() || (value.icon.isEmpty() && value.text.isEmpty()))return;
    painter.save();
    painter.setClipRect(bounds,Qt::IntersectClip);
    if(!value.icon.isEmpty()){
        const int side=std::min({18,bounds.width()/3,bounds.height()/3});
        const int pixels=qRound(side*painter.device()->devicePixelRatioF());
        if(pixels>0)painter.drawImage(QRect(bounds.left()+2,bounds.top()+iconOffset,side,side),badgeIcon(value.icon,pixels));
    }
    if(!value.text.isEmpty()){
        QFont font=QApplication::font();font.setPixelSize(10);font.setBold(true);painter.setFont(font);
        const int width=std::clamp(painter.fontMetrics().horizontalAdvance(value.text)+6,14,std::max(14,bounds.width()/2));
        const QRect badge(bounds.right()-width-1,bounds.top()+2,width,15);
        painter.setPen(Qt::NoPen);painter.setBrush(QColor(value.background));painter.drawRoundedRect(badge,3,3);
        painter.setPen(QColor(value.foreground));
        painter.drawText(badge.adjusted(2,0,-2,0),Qt::AlignCenter,painter.fontMetrics().elidedText(value.text,Qt::ElideRight,width-4));
    }
    painter.restore();
}
AdornmentStore::AdornmentStore(QString directory):directory_(std::move(directory)){}
QString AdornmentStore::filePath() const
{return directory_.isEmpty()?QString():QDir(directory_).filePath("_action_adorn.json");}
bool AdornmentStore::load(QMap<QString,ActionAdornment>& adornments,QString& error) const
{
    error.clear();QJsonObject data;if(!read(filePath(),data,error))return false;QMap<QString,ActionAdornment> next;
    for(auto it=data.constBegin();it!=data.constEnd();++it){
        if(!it.value().isObject()){error=QStringLiteral("动作修饰条目格式无效。");return false;}
        ActionAdornment value;if(!decode(it.value().toObject(),value,error))return false;next.insert(it.key(),value);
    }adornments=std::move(next);return true;
}
bool AdornmentStore::update(const QString& actionId,const QJsonObject& fields,ActionAdornment& result,QString& error) const
{
    error.clear();const auto path=filePath();
    if(path.isEmpty()){error=QStringLiteral("动作修饰存储目录未配置。");return false;}
    if(actionId.isEmpty()){error=QStringLiteral("动作 ID 不能为空。");return false;}
    if(!QDir().mkpath(directory_)){error=QStringLiteral("创建动作修饰目录失败。");return false;}
    QLockFile lock(path+".lock");if(!lock.tryLock(1000)){error=QStringLiteral("动作修饰文件正被其他实例使用。");return false;}
    QJsonObject data;if(!read(path,data,error))return false;
    if(data.contains(actionId)&&!data.value(actionId).isObject()){error=QStringLiteral("动作修饰条目格式无效。");return false;}
    auto entry=data.value(actionId).toObject();for(auto it=fields.constBegin();it!=fields.constEnd();++it)entry.insert(it.key(),it.value());
    ActionAdornment next;if(!decode(entry,next,error))return false;data.insert(actionId,entry);
    const auto bytes=QJsonDocument(data).toJson(QJsonDocument::Indented);if(bytes.size()>MaximumBytes){error=QStringLiteral("动作修饰文件超过 8 MB。");return false;}
    QSaveFile file(path);if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit()){error=file.errorString();return false;}
    result=std::move(next);return true;
}
bool AdornmentStore::setText(const QString& id,const QString& text,const QString& background,const QString& foreground,ActionAdornment& result,QString& error) const
{
    error.clear();const auto bg=background.isEmpty()?QStringLiteral("#ff0000"):background,fg=foreground.isEmpty()?QStringLiteral("#ffffff"):foreground;
    if(!colorValid(bg)||!colorValid(fg)){error=QStringLiteral("徽标颜色需为 #RRGGBB。");return false;}
    return update(id,{{"text",text},{"background",bg},{"foreground",fg}},result,error);
}
bool AdornmentStore::setIcon(const QString& id,const QString& icon,ActionAdornment& result,QString& error) const
{
    error.clear();if(!validBadgeIcon(icon)){error=QStringLiteral("徽标图标需为 fa:名称:#RRGGBB，且名称存在。");return false;}
    return update(id,{{"icon",icon}},result,error);
}
bool AdornmentStore::setExtraMenu(const QString& id,const QString& menu,ActionAdornment& result,QString& error) const
{
    return update(id,{{"extraMenu",menu}},result,error);
}
}
