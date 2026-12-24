#pragma once
#include "platform.h"
namespace ap {
QStringList copiedSelectionPaths(const platform::SelectionCaptureResult& capture,const QString& directory = {});
bool matchExplorerSelectionRules(const QString& rules,const QStringList& available,QStringList& matched,
                                QString& error,const std::function<bool()>& cancelled = {});
QString explorerWorkingDirectory(platform::Window target);
bool setExplorerSelection(platform::Window target,const QString& rules,int& count,QString& error,
                          const std::function<bool()>& cancelled = {});
}
