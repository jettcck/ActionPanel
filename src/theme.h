#pragma once
#include <QIcon>
class QApplication;
namespace ap {
void applyTheme(QApplication& application);
QIcon appIcon();
QIcon trayIcon(const QString& color);
}
