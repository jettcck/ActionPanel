#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

namespace ap {
struct SnippetRow {
    QString title, description, body;
    // The source index lets a sorted, unmodified row keep its original spelling.
    int source=-1;
};

class SnippetFile {
public:
    static constexpr int MaxBytes=2*1024*1024;
    static constexpr int MaxRows=10000;
    bool open(const QString& path,bool create,QString& error);
    bool save(const QVector<SnippetRow>& rows,QString& error);
    const QVector<SnippetRow>& rows() const { return rows_; }

private:
    bool parse(const QByteArray& bytes,QString& error);
    QString path_;
    QByteArray original_;
    bool creating_=false;
    QVector<SnippetRow> rows_;
    QVector<QByteArray> lines_,gaps_;
    QByteArray newline_;
};
} // namespace ap
