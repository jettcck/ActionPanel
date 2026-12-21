#include "clipboardhistory.h"
#include "model.h"
#include <QApplication>
#include <QClipboard>
#include <QFile>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSaveFile>
#include <QVBoxLayout>
#include <algorithm>

namespace ap {

void ClipboardHistoryModel::record(const QString& text, const QString& sourceProcess)
{
    if (text.isEmpty())
        return;
    // Deduplicate existing unpinned/pinned item and move to top (preserving pin state)
    bool wasPinned = false;
    for (int i = 0; i < items_.size(); ++i) {
        if (items_[i].text == text) {
            wasPinned = items_[i].pinned;
            items_.removeAt(i);
            break;
        }
    }
    ClipboardHistoryItem item;
    item.id = newId();
    item.text = text;
    item.sourceProcess = sourceProcess;
    item.capturedAt = QDateTime::currentDateTimeUtc();
    item.pinned = wasPinned;
    items_.prepend(item);

    // Keep pinned items ahead when sorting display, trim excess unpinned items
    while (items_.size() > MaxItems) {
        int dropIdx = -1;
        for (int i = items_.size() - 1; i >= 0; --i) {
            if (!items_[i].pinned) { dropIdx = i; break; }
        }
        if (dropIdx < 0) break;
        items_.removeAt(dropIdx);
    }
}

void ClipboardHistoryModel::togglePin(const QString& id)
{
    for (auto& item : items_) {
        if (item.id == id) {
            item.pinned = !item.pinned;
            break;
        }
    }
}

void ClipboardHistoryModel::remove(const QString& id)
{
    items_.removeIf([&id](const ClipboardHistoryItem& i) { return i.id == id; });
}

void ClipboardHistoryModel::clearUnpinned()
{
    items_.removeIf([](const ClipboardHistoryItem& i) { return !i.pinned; });
}

QVector<ClipboardHistoryItem> ClipboardHistoryModel::search(const QString& query) const
{
    const QString q = query.trimmed();
    QVector<ClipboardHistoryItem> pinned, normal;
    for (const auto& item : items_) {
        if (!q.isEmpty() && !item.text.contains(q, Qt::CaseInsensitive)
            && !item.sourceProcess.contains(q, Qt::CaseInsensitive))
            continue;
        if (item.pinned) pinned.append(item);
        else normal.append(item);
    }
    pinned += normal;
    return pinned;
}

bool ClipboardHistoryModel::saveToFile(const QString& path) const
{
    QJsonArray arr;
    for (const auto& item : items_) {
        arr.append(QJsonObject{
            {"id", item.id},
            {"text", item.text},
            {"sourceProcess", item.sourceProcess},
            {"capturedAt", item.capturedAt.toString(Qt::ISODate)},
            {"pinned", item.pinned}
        });
    }
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) return false;
    out.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
    return out.commit();
}

bool ClipboardHistoryModel::loadFromFile(const QString& path)
{
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly)) return false;
    const auto doc = QJsonDocument::fromJson(in.readAll());
    if (!doc.isArray()) return false;
    items_.clear();
    for (const auto& v : doc.array()) {
        const auto o = v.toObject();
        ClipboardHistoryItem item;
        item.id = o.value(QStringLiteral("id")).toString();
        if (item.id.isEmpty()) item.id = newId();
        item.text = o.value(QStringLiteral("text")).toString();
        item.sourceProcess = o.value(QStringLiteral("sourceProcess")).toString();
        item.capturedAt = QDateTime::fromString(o.value(QStringLiteral("capturedAt")).toString(), Qt::ISODate);
        item.pinned = o.value(QStringLiteral("pinned")).toBool(false);
        if (!item.text.isEmpty()) items_.append(item);
    }
    return true;
}

ClipboardHistoryWindow::ClipboardHistoryWindow(ClipboardHistoryModel* model, QWidget* parent)
    : QDialog(parent), model_(model)
{
    setObjectName(QStringLiteral("clipboardHistoryWindow"));
    setWindowTitle(QStringLiteral("剪贴板历史"));
    resize(480, 520);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(14, 14, 14, 14);
    root->setSpacing(10);

    auto* header = new QLabel(QStringLiteral("📋 剪贴板历史（双击复制，置顶项永不自动清理）"), this);
    header->setStyleSheet(QStringLiteral("font-weight: 700; font-size: 13px;"));
    root->addWidget(header);

    search_ = new QLineEdit(this);
    search_->setObjectName(QStringLiteral("clipboardHistorySearch"));
    search_->setPlaceholderText(QStringLiteral("搜索剪贴板历史内容或来源进程…"));
    connect(search_, &QLineEdit::textChanged, this, &ClipboardHistoryWindow::refreshList);
    root->addWidget(search_);

    list_ = new QListWidget(this);
    list_->setObjectName(QStringLiteral("clipboardHistoryList"));
    list_->setWordWrap(true);
    connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        if (!item) return;
        const QString text = item->data(Qt::UserRole + 1).toString();
        QApplication::clipboard()->setText(text);
        emit itemActivated(text);
        hide();
    });
    root->addWidget(list_, 1);

    auto* bar = new QHBoxLayout;
    auto* pinBtn = new QPushButton(QStringLiteral("📌 置顶/取消置顶"), this);
    pinBtn->setObjectName(QStringLiteral("clipboardHistoryPin"));
    connect(pinBtn, &QPushButton::clicked, this, [this] {
        auto* item = list_->currentItem();
        if (!item || !model_) return;
        model_->togglePin(item->data(Qt::UserRole).toString());
        refreshList();
        emit modelChanged();
    });
    auto* delBtn = new QPushButton(QStringLiteral("删除选中"), this);
    connect(delBtn, &QPushButton::clicked, this, [this] {
        auto* item = list_->currentItem();
        if (!item || !model_) return;
        model_->remove(item->data(Qt::UserRole).toString());
        refreshList();
        emit modelChanged();
    });
    auto* clearBtn = new QPushButton(QStringLiteral("清空未置顶"), this);
    clearBtn->setObjectName(QStringLiteral("clipboardHistoryClear"));
    connect(clearBtn, &QPushButton::clicked, this, [this] {
        if (!model_) return;
        model_->clearUnpinned();
        refreshList();
        emit modelChanged();
    });
    bar->addWidget(pinBtn);
    bar->addWidget(delBtn);
    bar->addStretch();
    bar->addWidget(clearBtn);
    root->addLayout(bar);

    refreshList();
}

void ClipboardHistoryWindow::refreshList()
{
    list_->clear();
    if (!model_) return;
    for (const auto& entry : model_->search(search_->text())) {
        QString preview = entry.text;
        preview.replace(QLatin1Char('\r'), QLatin1Char(' '));
        preview.replace(QLatin1Char('\n'), QStringLiteral(" ↵ "));
        if (preview.size() > 140)
            preview = preview.left(140) + QStringLiteral("…");
        const QString prefix = entry.pinned ? QStringLiteral("📌 ") : QString();
        const QString meta = entry.sourceProcess.isEmpty()
            ? entry.capturedAt.toLocalTime().toString(QStringLiteral("HH:mm:ss"))
            : QStringLiteral("%1 · %2").arg(entry.sourceProcess, entry.capturedAt.toLocalTime().toString(QStringLiteral("HH:mm:ss")));
        auto* item = new QListWidgetItem(QStringLiteral("%1%2\n[%3]").arg(prefix, preview, meta), list_);
        item->setData(Qt::UserRole, entry.id);
        item->setData(Qt::UserRole + 1, entry.text);
    }
}

} // namespace ap
