#include "snippeteditor.h"
#include "snippetfile.h"
#include "searchextensions.h"

#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>

namespace ap {
SnippetChanges& snippetChanges()
{
    static SnippetChanges changes;
    return changes;
}

namespace {
class BodyDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QWidget* createEditor(QWidget* parent,const QStyleOptionViewItem&,const QModelIndex&) const override
    {
        auto* edit=new QPlainTextEdit(parent);
        edit->setObjectName("snippetBody");
        edit->setTabChangesFocus(true);
        edit->setAccessibleName(QStringLiteral("内容"));
        return edit;
    }

    void setEditorData(QWidget* widget,const QModelIndex& index) const override
    {
        auto* edit=static_cast<QPlainTextEdit*>(widget);
        edit->setPlainText(index.data(Qt::EditRole).toString());
        edit->selectAll();
        edit->setProperty("original",edit->toPlainText());
    }

    void setModelData(QWidget* widget,QAbstractItemModel* model,const QModelIndex& index) const override
    {
        auto* edit=static_cast<QPlainTextEdit*>(widget);
        if (edit->property("original").toString()!=edit->toPlainText())
            model->setData(index,edit->toPlainText(),Qt::EditRole);
    }

    void updateEditorGeometry(QWidget* widget,const QStyleOptionViewItem& option,const QModelIndex&) const override
    {
        const auto area=widget->parentWidget()->rect();
        auto rect=option.rect;
        rect.setHeight(qMin(area.height(),qMax(100,rect.height())));
        if (rect.bottom()>area.bottom()) rect.moveBottom(area.bottom());
        widget->setGeometry(rect);
        widget->raise();
    }
};

enum class Tool { Save, Ascending, Descending, Help };

QIcon toolIcon(Tool tool)
{
    QPixmap pixmap(60,60);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(3,3);
    painter.setPen(QPen(QColor("#48525e"),1.25,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    if (tool==Tool::Save) {
        painter.drawPolygon(QPolygonF{{3,2.5},{14,2.5},{17.5,6},{17.5,17.5},{3,17.5}});
        painter.drawPolyline(QPolygonF{{6,3},{6,7.5},{13,7.5},{13,3}});
        painter.drawLine(11,4,11,6);
        painter.drawEllipse(QPointF(10.25,12.5),2.6,2.6);
    } else if (tool==Tool::Help) {
        painter.drawEllipse(QPointF(10,10),8,8);
        painter.drawArc(QRectF(7.4,5.2,5.2,5.2),180*16,-270*16);
        painter.drawLine(10,10,10,12);
        painter.drawPoint(10,15);
    } else {
        painter.drawLine(4,3,4,17);
        painter.drawPolyline(QPolygonF{{1,14},{4,17},{7,14}});
        auto font=painter.font();
        font.setPixelSize(10);
        font.setBold(true);
        painter.setFont(font);
        const bool asc=tool==Tool::Ascending;
        painter.drawText(QRectF(8,0,12,10),Qt::AlignCenter,asc ? "A" : "Z");
        painter.drawText(QRectF(8,10,12,10),Qt::AlignCenter,asc ? "Z" : "A");
    }
    painter.end();
    return QIcon(pixmap);
}

class Editor final : public QDialog {
public:
    Editor(QWidget* parent,const QString& path,SnippetFile& file,bool create)
        : QDialog(parent),path_(path),file_(file),dirty_(create)
    {
        setObjectName("snippetEditor");
        setWindowTitle(QDir::toNativeSeparators(path)+"[*]");
        setWindowFlag(Qt::WindowMaximizeButtonHint);
        const auto available=screen()->availableGeometry();
        resize(qMin(790,available.width()-46),qMin(465,available.height()-74));
        setStyleSheet(QStringLiteral(
            "QDialog#snippetEditor{background:white;}"
            "QTableWidget#snippetGrid{border:1px solid #bcc8d6;gridline-color:#dedede;"
            "background:white;alternate-background-color:#fafafa;selection-background-color:#dbeafe;selection-color:#111827;}"
            "QTableWidget#snippetGrid QLineEdit,QPlainTextEdit#snippetBody{margin:0;padding:2px;border:1px solid #3269ee;border-radius:0;}"
            "QHeaderView::section{background:#f6f7f9;border:0;border-right:1px solid #dadde2;padding:4px;}"
            "QPushButton{background:white;border:1px solid #cbd5e1;border-radius:4px;padding:5px 9px;}"
            "QPushButton:hover{background:#eef4ff;}QPushButton:disabled{color:#a4aeba;}"
            "QPushButton#snippetSave:enabled{border-color:#a6bfdb;}"));
        auto* layout=new QVBoxLayout(this);
        layout->setContentsMargins(6,5,6,5);
        layout->setSpacing(5);
        auto* bar=new QHBoxLayout;
        layout->addLayout(bar);
        const auto button=[&](const QString& name,const QString& label,const QString& tip) {
            auto* b=new QPushButton(label);
            b->setObjectName(name);
            b->setAutoDefault(false);
            b->setToolTip(tip);
            bar->addWidget(b);
            return b;
        };
        auto* saveButton=button("snippetSave",QStringLiteral("保存"),QStringLiteral("保存到磁盘 (Ctrl+S)"));
        auto* sort=button("snippetSort",QStringLiteral("标题 ↑"),QStringLiteral("按标题升序排列，再次点击切换顺序"));
        auto* help=button("snippetHelp",QStringLiteral("帮助"),QStringLiteral("显示编辑说明"));
        const auto iconButton=[](QPushButton* b,Tool tool) {
            b->setAccessibleName(b->text());
            b->setText({});
            b->setIcon(toolIcon(tool));
            b->setIconSize(QSize(18,18));
            b->setFixedSize(38,30);
        };
        iconButton(saveButton,Tool::Save);
        iconButton(sort,Tool::Ascending);
        iconButton(help,Tool::Help);
        bar->setSpacing(3);
        bar->addStretch();
        auto* add=button("snippetNewRow",QStringLiteral("新增"),QStringLiteral("新增一行 (Ctrl+N)"));
        auto* remove=button("snippetDelete",QStringLiteral("删除"),QStringLiteral("删除所选行，保存后生效"));
        auto* hint=new QLabel(QStringLiteral("双击单元格或按 F2 编辑。正文按回车换行，Tab 完成编辑，Esc 取消本次修改。保存会直接写入文件，多行内容自动编码。"));
        hint->setObjectName("snippetHelpText");
        hint->setWordWrap(true);
        hint->setStyleSheet("color:#405679;background:#edf4ff;padding:6px;");
        hint->hide();
        layout->addWidget(hint);
        grid_=new QTableWidget(0,3);
        grid_->setObjectName("snippetGrid");
        grid_->setAccessibleName(QStringLiteral("常用文本"));
        grid_->setHorizontalHeaderLabels({QStringLiteral("标题"),QStringLiteral("说明"),QStringLiteral("内容")});
        grid_->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft|Qt::AlignVCenter);
        grid_->horizontalHeader()->setStretchLastSection(true);
        grid_->setColumnWidth(0,160);
        grid_->setColumnWidth(1,160);
        grid_->verticalHeader()->hide();
        grid_->verticalHeader()->setMinimumSectionSize(21);
        grid_->verticalHeader()->setDefaultSectionSize(23);
        grid_->setAlternatingRowColors(true);
        grid_->setSelectionBehavior(QAbstractItemView::SelectRows);
        grid_->setEditTriggers(QAbstractItemView::DoubleClicked|QAbstractItemView::EditKeyPressed|QAbstractItemView::AnyKeyPressed);
        grid_->setItemDelegateForColumn(2,new BodyDelegate(grid_));
        grid_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        layout->addWidget(grid_,1);
        status_=new QLabel;
        status_->setObjectName("snippetStatus");
        status_->setTextFormat(Qt::PlainText);
        status_->setWordWrap(true);
        layout->addWidget(status_);
        populate(file.rows());
        changed(create);
        connect(grid_,&QTableWidget::cellChanged,this,[this](int row,int column) {
            if (column==2) fit(row);
            if (row==grid_->rowCount()-1 && !empty(row)) append({});
            changed(true);
        });
        connect(saveButton,&QPushButton::clicked,this,[this]{save();});
        connect(new QShortcut(QKeySequence::Save,this),&QShortcut::activated,this,[this]{save();});
        connect(help,&QPushButton::clicked,this,[hint]{hint->setVisible(hint->isHidden());});
        connect(add,&QPushButton::clicked,this,[this] {
            grid_->setCurrentCell(grid_->rowCount()-1,0);
            grid_->scrollToBottom();
            grid_->editItem(grid_->currentItem());
        });
        add->setShortcut(QKeySequence::New);
        connect(remove,&QPushButton::clicked,this,[this] {
            const auto selected=grid_->selectionModel()->selectedRows();
            QList<int> indices;
            for (const auto& index:selected)
                if (index.row()<grid_->rowCount()-1) indices.append(index.row());
            if (indices.isEmpty()) return;
            std::sort(indices.begin(),indices.end(),std::greater<int>());
            for (int row:indices) grid_->removeRow(row);
            changed(true);
        });
        connect(sort,&QPushButton::clicked,this,[this,sort,ascending=true]() mutable {
            auto records=collect();
            std::stable_sort(records.begin(),records.end(),[ascending](const auto& a,const auto& b) {
                const int order=QString::localeAwareCompare(a.title,b.title);
                return ascending ? order<0 : order>0;
            });
            populate(records);
            ascending=!ascending;
            sort->setIcon(toolIcon(ascending ? Tool::Ascending : Tool::Descending));
            sort->setToolTip(ascending ? QStringLiteral("按标题升序排列") : QStringLiteral("按标题降序排列"));
            sort->setAccessibleName(sort->toolTip());
            changed(true);
        });
    }

    bool written=false;

    void reject() override
    {
        commitCell();
        if (dirty_) {
            const auto choice=QMessageBox::question(this,QStringLiteral("常用文本"),
                QStringLiteral("是否保存对文本文件的修改？"),
                QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,QMessageBox::Save);
            if (choice==QMessageBox::Cancel || (choice==QMessageBox::Save && !save())) return;
        }
        QDialog::reject();
    }

private:
    void commitCell()
    {
        auto* focus=QApplication::focusWidget();
        if (focus && grid_->isAncestorOf(focus)) grid_->setFocus();
    }

    void fit(int row)
    {
        const auto body=grid_->item(row,2)->text();
        const auto lines=qMin<qsizetype>(6,1+body.count('\n'));
        grid_->setRowHeight(row,qMax(23,static_cast<int>(lines)*grid_->fontMetrics().lineSpacing()+4));
    }

    void append(const SnippetRow& record)
    {
        const QSignalBlocker block(grid_);
        const int row=grid_->rowCount();
        grid_->insertRow(row);
        auto* title=new QTableWidgetItem(record.title);
        title->setData(Qt::UserRole,record.source);
        grid_->setItem(row,0,title);
        grid_->setItem(row,1,new QTableWidgetItem(record.description));
        grid_->setItem(row,2,new QTableWidgetItem(record.body));
        fit(row);
    }

    void populate(const QVector<SnippetRow>& records)
    {
        const QSignalBlocker block(grid_);
        grid_->setRowCount(0);
        for (const auto& row:records) append(row);
        append({});
    }

    bool empty(int index) const
    {
        for (int i=0;i<3;++i) if (!grid_->item(index,i)->text().isEmpty()) return false;
        return true;
    }

    QVector<SnippetRow> collect() const
    {
        QVector<SnippetRow> rows;
        for (int n=0;n<grid_->rowCount();++n) {
            if (empty(n)) continue;
            auto* first=grid_->item(n,0);
            rows.append({first->text(),grid_->item(n,1)->text(),grid_->item(n,2)->text(),
                         first->data(Qt::UserRole).toInt()});
        }
        return rows;
    }

    void changed(bool value)
    {
        dirty_=value;
        setWindowModified(value);
        status_->setStyleSheet("color:#5d7089;");
        status_->setText(value ? QStringLiteral("有未保存的更改  ·  Ctrl+S 保存到文件") :
                                  QStringLiteral("%1 条  ·  双击单元格编辑，在末行新增").arg(file_.rows().size()));
    }

    bool save()
    {
        commitCell();
        if (!dirty_) return true;
        QString problem;
        if (!file_.save(collect(),problem)) {
            status_->setStyleSheet("color:#ba3030;");
            status_->setText(problem);
            return false;
        }
        written=true;
        populate(file_.rows());
        changed(false);
        emit snippetChanges().saved(path_);
        return true;
    }

    QString path_;
    SnippetFile& file_;
    bool dirty_;
    QTableWidget* grid_;
    QLabel* status_;
};
}

bool editSnippetFile(QWidget* parent,const QString& path,bool create,QString& error)
{
    SearchExtension config;
    config.snippetFile=path;
    if (path.isEmpty() || !validSearchExtension("snippets",config,error)) return false;
    SnippetFile file;
    if (!file.open(path,create,error)) return false;
    Editor editor(parent,path,file,create);
    editor.exec();
    return editor.written;
}
} // namespace ap
