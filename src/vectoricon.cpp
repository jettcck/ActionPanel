#include "vectoricon.h"
#include <QFile>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QRawFont>

static void initializeVectorResources() { Q_INIT_RESOURCE(badge_icons); }

namespace ap {
namespace {
QString folded(QString value)
{
    return value.remove('-').remove('_').remove(' ').toLower();
}

struct Catalog {
    QList<VectorGlyph> glyphs;
    QHash<QString,qsizetype> exact;
    QHash<QString,qsizetype> normalized;

    Catalog()
    {
        initializeVectorResources();
        QFile file(":/badges/icons/catalog.tsv");
        if(!file.open(QIODevice::ReadOnly))return;
        while(!file.atEnd()){
            const auto fields=QString::fromUtf8(file.readLine().trimmed()).split('\t');
            if(fields.size()<2)continue;
            const auto& name=fields[0];
            const auto style=name.section('_',0,0)+'_';
            auto aliases=fields.value(2).split(',',Qt::SkipEmptyParts);
            const auto add=[&](const QString& key){
                exact.insert(key,glyphs.size());
                const auto normalizedKey=folded(key);
                if(!normalized.contains(normalizedKey))normalized.insert(normalizedKey,glyphs.size());
            };
            add(name);
            for(const auto& alias:aliases)add(style+alias);
            glyphs.append({name,aliases,QChar(fields[1].toUShort())});
        }
    }
};
const Catalog& catalog()
{
    static const Catalog data;
    return data;
}
} // namespace

const QList<VectorGlyph>& vectorGlyphs()
{
    return catalog().glyphs;
}

const VectorGlyph* vectorGlyph(const QString& name)
{
    if(name.size()>112 || !name.contains('_'))return nullptr;
    const auto& data=catalog();
    auto index=data.exact.value(name,-1);
    if(index<0)index=data.normalized.value(folded(name),-1);
    return index<0?nullptr:&data.glyphs.at(index);
}

QImage renderVectorGlyph(const VectorGlyph& glyph,const QColor& color,int pixels)
{
    if(!color.isValid() || pixels<1 || pixels>1024)return {};
    // Keep the faces separate even when Windows registers Regular and Solid
    // under the same family. QRawFont objects belong to the creating thread.
    thread_local QHash<QString,QRawFont> fonts;
    const auto style=glyph.name.section('_',0,0);
    if(!fonts.contains(style)){
        QFile file(":/badges/icons/"+style+".ttf");
        if(!file.open(QIODevice::ReadOnly))return {};
        fonts.insert(style,QRawFont(file.readAll(),64,QFont::PreferNoHinting));
    }
    const auto font=fonts.value(style);
    if(!font.isValid())return {};
    const auto index=font.glyphIndexesForString(QString(glyph.code)).value(0);
    if(!index)return {};
    const auto path=font.pathForGlyph(index);
    const auto bounds=path.boundingRect();
    if(bounds.isEmpty())return {};
    QImage image(pixels,pixels,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate(pixels/2.,pixels/2.);
    const auto scale=pixels*.92/qMax(bounds.width(),bounds.height());
    painter.scale(scale,scale);
    painter.translate(-bounds.center());
    painter.fillPath(path,color);
    return image;
}

QString VectorChoice::spec() const
{
    return "fa:"+name+(color.isEmpty()?QString():":"+color);
}
} // namespace ap
