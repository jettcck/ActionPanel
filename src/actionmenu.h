#pragma once
#include <QString>
#include <QVector>
#include <functional>

class QAbstractButton;
class QPlainTextEdit;
class QMenu;
class QWidget;
namespace ap {
struct Document;

struct ActionMenuItem {
    QString title;
    QString description;
    QString data;
    QString icon;
    bool separator = false;
    QVector<ActionMenuItem> children;
};

void parseMenuCaption(QString text,QString& icon,QString& title,QString& description);
// Search providers use tolerant parsing. An editor supplies an error for strict validation.
QVector<ActionMenuItem> parseActionMenu(const QString& raw,QString* error=nullptr);
using ActionMenuRun=std::function<void(const QString&,bool)>;
bool appendActionMenu(QMenu& menu,const QString& raw,const Document& doc,const ActionMenuRun& run,QString& error,
                      const QString& extra={});
void enableMenuIconInsertion(QPlainTextEdit* edit,QAbstractButton* expand=nullptr);
bool editActionMenu(QWidget* owner,QString& raw,const Document& doc);
} // namespace ap
