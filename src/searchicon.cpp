#include "searchicon.h"
#include "actionadornment.h"
#include "actionicon.h"
#include "model.h"
#include <QCache>
#include <QFontMetricsF>
#include <QHash>
#include <QPainter>
#include <QRegularExpression>
#include <algorithm>

namespace ap {
namespace {
QIcon vectorSymbol(const QString& spec,const PanelSettings& panel)
{
    const auto fields=spec.split(':');
    if (fields.size()>3) return {};
    const auto color=fields.size()==3 ? fields.at(2) : QColor(panel.iconColor).name();
    auto name=fields.at(1);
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
    static QCache<QString,QIcon> icons(128);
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
    if (name.startsWith("action:",Qt::CaseInsensitive)) {
        QString error;
        const auto id=resolveActionSelector(document,name.mid(7).trimmed(),error);
        if (id.isEmpty()) return {};
        const auto* action=findAction(document,id);
        return action ? actionIcon(action->iconFile,action->icon) : QIcon();
    }
    if (name.startsWith("fa:",Qt::CaseInsensitive) && name.size()<=128)
        return vectorSymbol(name,document.panel);
    if (name.startsWith("text:",Qt::CaseInsensitive)) return textSymbol(name);
    if (name.size()<=4) return actionIcon({},name);
    return {};
}
} // namespace ap
