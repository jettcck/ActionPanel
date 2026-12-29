#pragma once
#include <QIcon>

namespace ap {
struct Document;
QIcon searchFileTypeIcon(const QString& path,bool folder);
QIcon searchSymbol(const QString& specification,const Document& document);
} // namespace ap
