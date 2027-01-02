#pragma once
#include <QColor>
#include <QImage>
#include <QStringList>

class QWidget;
namespace ap {
struct VectorGlyph {
    QString name;
    QStringList aliases;
    QChar code;
};
const QList<VectorGlyph>& vectorGlyphs();
const VectorGlyph* vectorGlyph(const QString& name);
QImage renderVectorGlyph(const VectorGlyph& glyph,const QColor& color,int pixels);

// An empty override follows the caller's default color.
struct VectorChoice {
    QString name;
    QString color;
    QString spec() const;
};
bool chooseVectorIcon(QWidget* owner,VectorChoice& choice,const QColor& defaultColor=QColor("#008000"));
} // namespace ap
