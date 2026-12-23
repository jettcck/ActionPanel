#pragma once
#include "platform.h"
namespace ap {
bool matchExplorerSelectionRules(const QString& rules,const QStringList& available,QStringList& matched,
                                QString& error,const std::function<bool()>& cancelled = {});
bool setExplorerSelection(platform::Window target,const QString& rules,int& count,QString& error,
                          const std::function<bool()>& cancelled = {});
}
