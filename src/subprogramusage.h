#pragma once
#include "workflowrefactor.h"
#include <optional>

class QWidget;
namespace ap {
std::optional<SubprogramUsage> chooseSubprogramUsage(QWidget* parent,const QString& name,
                                                     const QVector<SubprogramUsage>& usages);
}
