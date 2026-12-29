#pragma once

#include <QString>
#include <functional>

class QMenu;
class QWidget;

namespace ap {
void addSearchShellMenu(QMenu* parent, QWidget* owner, const QString& path,
                        const std::function<void(const QString&)>& report,
                        const std::function<void()>& copyFallback);
}
