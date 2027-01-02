#include "actioncaption.h"
#include <QFontMetrics>
#include <QStringList>

namespace ap {
QString actionCaption(const QString& value)
{
    QString display;
    display.reserve(value.size());
    for(qsizetype i=0;i<value.size();++i){
        if(value[i]=='\\' && i+1<value.size()){
            if(value[i+1]=='n'){
                display+='\n';++i;continue;
            }
            if(value[i+1]=='\\' && i+2<value.size() && value[i+2]=='n'){
                display+=QStringLiteral("\\n");i+=2;continue;
            }
        }
        if(value[i]=='\r'){
            if(i+1<value.size() && value[i+1]=='\n')++i;
            display+='\n';
        }else display+=value[i];
    }
    return display;
}

CaptionLayout fitCaption(const QString& value,const QSize& area,QFont font,bool shrink)
{
    if(area.isEmpty() || value.isEmpty())return {{},font,0};
    auto lines=actionCaption(value).split('\n',Qt::KeepEmptyParts);
    if(font.pixelSize()<=0)font.setPixelSize(qMax(1,QFontMetrics(font).height()-3));
    while(shrink && font.pixelSize()>9){
        const QFontMetrics metrics(font);
        bool fits=metrics.height()+(lines.size()-1)*metrics.lineSpacing()<=area.height();
        if(fits)for(const auto& line:lines)if(metrics.horizontalAdvance(line)>area.width()){fits=false;break;}
        if(fits)break;
        font.setPixelSize(font.pixelSize()-1);
    }
    const QFontMetrics metrics(font);
    const int count=1+qMax(0,area.height()-metrics.height())/qMax(1,metrics.lineSpacing());
    if(lines.size()>count){
        lines.resize(count);
        lines.last()+=QChar(0x2026);
    }
    for(auto& line:lines)line=metrics.elidedText(line,Qt::ElideRight,area.width());
    return {lines.join('\n'),font,metrics.height()+(int(lines.size())-1)*metrics.lineSpacing()};
}
}
