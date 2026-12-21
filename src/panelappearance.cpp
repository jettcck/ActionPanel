#include "panelappearance.h"
#include <QFileInfo>
#include <QImageReader>
namespace ap {
QImage loadPanelBackground(const QString& path, QString* error)
{
    const auto fail=[&](const QString& message){if(error)*error=message;return QImage();};
    if(path.isEmpty()){if(error)error->clear();return {};}
    const QFileInfo file(path);
    if(!file.isFile()||file.size()>32*1024*1024)return fail(QStringLiteral("背景图片不存在或超过 32 MB。"));
    QImageReader reader(file.absoluteFilePath());reader.setAutoTransform(true);const auto size=reader.size();
    if(!size.isValid()||size.width()>16384||size.height()>16384||static_cast<qint64>(size.width())*size.height()>64000000)
        return fail(QStringLiteral("背景图片格式或尺寸无效。"));
    if(size.width()>2048||size.height()>2048)reader.setScaledSize(size.scaled(2048,2048,Qt::KeepAspectRatio));
    auto image=reader.read();if(image.isNull())return fail(QStringLiteral("读取背景图片失败：%1").arg(reader.errorString()));
    if(error)error->clear();return image;
}
}
