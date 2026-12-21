#pragma once

#include <QPair>
#include <QString>
#include <QVector>

namespace ap {

struct GuideSection {
    QString anchor;
    QString badge;
    QString title;
};

// Built-in, zero-database configuration & usage guide rendered directly in the frontend UI.
QVector<GuideSection> configGuideSections();
QString configGuideHtml(const QString& dataFolderPath = {});

} // namespace ap
