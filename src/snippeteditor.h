#pragma once

#include <QObject>

class QWidget;

namespace ap {
class SnippetChanges final : public QObject {
    Q_OBJECT
signals:
    void saved(const QString& path);
};

SnippetChanges& snippetChanges();
bool editSnippetFile(QWidget* parent,const QString& path,bool create,QString& error);
} // namespace ap
