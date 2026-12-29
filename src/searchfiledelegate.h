#pragma once

#include <QStyledItemDelegate>

class QListWidgetItem;

namespace ap {
struct SearchResultItem;

class SearchFileDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    static constexpr int NameRole=Qt::UserRole+1;
    static void populate(QListWidgetItem& row,const SearchResultItem& result,const QString& term,int number,
                         const QString& location = {});
    QSize sizeHint(const QStyleOptionViewItem& option,const QModelIndex& index) const override;
    void paint(QPainter* painter,const QStyleOptionViewItem& option,const QModelIndex& index) const override;
};
} // namespace ap
