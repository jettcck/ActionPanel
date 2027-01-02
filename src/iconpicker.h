#pragma once
#include <QString>
class QWidget;
namespace ap {
struct Document;
struct PickedIcon {
    QString symbol;
    QString path;
};
bool chooseActionIcon(QWidget* owner,const Document& source,PickedIcon& choice);
}
