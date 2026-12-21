#pragma once
#include "model.h"
#include <QObject>
#include <QPoint>
#include <functional>

class QWidget;
class QMimeData;
namespace ap {
class ActionSlotDrag : public QObject {
public:
    using Read = std::function<const Document&()>;
    using Commit = std::function<void(Document)>;
    using Allowed = std::function<bool()>;
    static void attach(QWidget* widget, QString pageId, int slot, Read read, Commit commit, bool draggable = true, Allowed allowed = {});
    static QMimeData* mimeData(const Document& document,const QString& pageId,int slot);
    static QString referencedAction(const Document& document,const QMimeData* mime);
protected:
    bool eventFilter(QObject* watched,QEvent* event) override;
private:
    ActionSlotDrag(QWidget* widget,QString pageId,int slot,Read read,Commit commit,bool draggable,Allowed allowed);
    QString pageId_;
    int slot_;
    Read read_;
    Commit commit_;
    Allowed allowed_;
    QPoint press_;
    bool pressed_ = false;
    bool draggable_;
};
}
