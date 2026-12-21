#include "clipboardhistory.h"
#include "model.h"
#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QComboBox>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QPixmap>
#include <QPushButton>
#include <QSaveFile>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

namespace ap {

namespace {
QString normalizeProc(QString p)
{
    p = p.trimmed().toLower();
    if (p.endsWith(QStringLiteral(".exe"))) p.chop(4);
    return p;
}
} // namespace

void ClipboardHistoryModel::setExcludedProcesses(const QString& semicolonList)
{
    excludedProcesses_.clear();
    for (const auto& part : semicolonList.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString norm = normalizeProc(part);
        if (!norm.isEmpty() && !excludedProcesses_.contains(norm))
            excludedProcesses_.append(norm);
    }
}

QString ClipboardHistoryModel::excludedProcessesString() const
{
    return excludedProcesses_.join(QLatin1Char(';'));
}

bool ClipboardHistoryModel::isProcessExcluded(const QString& sourceProcess) const
{
    const QString norm = normalizeProc(sourceProcess);
    if (norm.isEmpty()) return false;
    for (const auto& ex : excludedProcesses_) {
        if (norm == ex || norm.contains(ex))
            return true;
    }
    return false;
}

bool ClipboardHistoryModel::isMimeDataSensitive(const QMimeData* mime)
{
    if (!mime) return false;
    const QStringList formats = mime->formats();
    for (const auto& fmt : formats) {
        if (fmt.contains(QStringLiteral("ExcludeClipboardContentFromMonitorProcessing"), Qt::CaseInsensitive)
            || fmt.contains(QStringLiteral("Clipboard Viewer Ignore"), Qt::CaseInsensitive)) {
            return true;
        }
        if (fmt.contains(QStringLiteral("CanIncludeInClipboardHistory"), Qt::CaseInsensitive)) {
            const QByteArray bytes = mime->data(fmt);
            if (!bytes.isEmpty() && bytes.at(0) == 0) {
                return true;
            }
        }
    }
    return false;
}

void ClipboardHistoryModel::trimOverflow()
{
    while (items_.size() > MaxItems) {
        int dropIdx = -1;
        for (int i = items_.size() - 1; i >= 0; --i) {
            if (!items_[i].pinned) { dropIdx = i; break; }
        }
        if (dropIdx < 0) break;
        items_.removeAt(dropIdx);
    }
}

void ClipboardHistoryModel::record(const QString& text, const QString& sourceProcess)
{
    if (text.isEmpty() || isProcessExcluded(sourceProcess))
        return;
    bool wasPinned = false;
    for (int i = 0; i < items_.size(); ++i) {
        if (items_[i].kind == ClipboardItemKind::Text && items_[i].text == text) {
            wasPinned = items_[i].pinned;
            items_.removeAt(i);
            break;
        }
    }
    ClipboardHistoryItem item;
    item.id = newId();
    item.kind = ClipboardItemKind::Text;
    item.text = text;
    item.sourceProcess = sourceProcess;
    item.capturedAt = QDateTime::currentDateTimeUtc();
    item.pinned = wasPinned;
    items_.prepend(item);
    trimOverflow();
}

void ClipboardHistoryModel::recordImage(const QImage& image, const QString& sourceProcess)
{
    if (image.isNull() || isProcessExcluded(sourceProcess))
        return;
    QImage scaled = image;
    if (scaled.width() > 1600 || scaled.height() > 1600) {
        scaled = scaled.scaled(1600, 1600, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    QByteArray png;
    QBuffer buf(&png);
    buf.open(QIODevice::WriteOnly);
    if (!scaled.save(&buf, "PNG") || png.isEmpty() || png.size() > MaxImageBytes)
        return;
    const QString hash = QString::fromLatin1(QCryptographicHash::hash(png, QCryptographicHash::Sha256).toHex());
    bool wasPinned = false;
    for (int i = 0; i < items_.size(); ++i) {
        if (items_[i].kind == ClipboardItemKind::Image && items_[i].imageHash == hash) {
            wasPinned = items_[i].pinned;
            items_.removeAt(i);
            break;
        }
    }
    ClipboardHistoryItem item;
    item.id = newId();
    item.kind = ClipboardItemKind::Image;
    item.text = QStringLiteral("图片 %1×%2 (%3 KB)").arg(image.width()).arg(image.height()).arg(std::max<qsizetype>(1, png.size() / 1024));
    item.imagePng = std::move(png);
    item.imageHash = hash;
    item.sourceProcess = sourceProcess;
    item.capturedAt = QDateTime::currentDateTimeUtc();
    item.pinned = wasPinned;
    items_.prepend(item);
    trimOverflow();
}

void ClipboardHistoryModel::recordFiles(const QStringList& files, const QString& sourceProcess)
{
    if (files.isEmpty() || isProcessExcluded(sourceProcess))
        return;
    QStringList cleaned;
    for (const auto& f : files) {
        const QString t = f.trimmed();
        if (!t.isEmpty()) cleaned.append(t);
    }
    if (cleaned.isEmpty()) return;
    const QString joined = cleaned.join(QLatin1Char('\n'));
    bool wasPinned = false;
    for (int i = 0; i < items_.size(); ++i) {
        if (items_[i].kind == ClipboardItemKind::Files && items_[i].files == cleaned) {
            wasPinned = items_[i].pinned;
            items_.removeAt(i);
            break;
        }
    }
    ClipboardHistoryItem item;
    item.id = newId();
    item.kind = ClipboardItemKind::Files;
    item.files = cleaned;
    item.text = joined;
    item.sourceProcess = sourceProcess;
    item.capturedAt = QDateTime::currentDateTimeUtc();
    item.pinned = wasPinned;
    items_.prepend(item);
    trimOverflow();
}

bool ClipboardHistoryModel::recordFromMime(const QMimeData* mime, const QString& sourceProcess)
{
    if (!mime || isProcessExcluded(sourceProcess) || isMimeDataSensitive(mime))
        return false;
    if (mime->hasUrls()) {
        QStringList localFiles;
        for (const auto& u : mime->urls()) {
            if (u.isLocalFile()) localFiles.append(u.toLocalFile());
        }
        if (!localFiles.isEmpty()) {
            recordFiles(localFiles, sourceProcess);
            return true;
        }
    }
    if (mime->hasImage()) {
        const QImage img = qvariant_cast<QImage>(mime->imageData());
        if (!img.isNull()) {
            recordImage(img, sourceProcess);
            return true;
        }
    }
    if (mime->hasText()) {
        const QString txt = mime->text();
        if (!txt.isEmpty()) {
            record(txt, sourceProcess);
            return true;
        }
    }
    return false;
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

QVector<ClipboardHistoryItem> ClipboardHistoryModel::search(const QString& query, int kindFilter) const
{
    const QString q = query.trimmed();
    QVector<ClipboardHistoryItem> pinned, normal;
    for (const auto& item : items_) {
        if (kindFilter >= 0 && static_cast<int>(item.kind) != kindFilter)
            continue;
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
        QJsonObject obj{
            {"id", item.id},
            {"kind", static_cast<int>(item.kind)},
            {"text", item.text},
            {"sourceProcess", item.sourceProcess},
            {"capturedAt", item.capturedAt.toString(Qt::ISODate)},
            {"pinned", item.pinned}
        };
        if (item.kind == ClipboardItemKind::Image && !item.imagePng.isEmpty()) {
            obj.insert(QStringLiteral("imagePngBase64"), QString::fromLatin1(item.imagePng.toBase64()));
            obj.insert(QStringLiteral("imageHash"), item.imageHash);
        }
        if (item.kind == ClipboardItemKind::Files && !item.files.isEmpty()) {
            QJsonArray fa;
            for (const auto& f : item.files) fa.append(f);
            obj.insert(QStringLiteral("files"), fa);
        }
        arr.append(obj);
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
        const int k = o.value(QStringLiteral("kind")).toInt(0);
        item.kind = (k == 1) ? ClipboardItemKind::Image : (k == 2 ? ClipboardItemKind::Files : ClipboardItemKind::Text);
        item.text = o.value(QStringLiteral("text")).toString();
        item.sourceProcess = o.value(QStringLiteral("sourceProcess")).toString();
        item.capturedAt = QDateTime::fromString(o.value(QStringLiteral("capturedAt")).toString(), Qt::ISODate);
        item.pinned = o.value(QStringLiteral("pinned")).toBool(false);
        if (item.kind == ClipboardItemKind::Image) {
            item.imagePng = QByteArray::fromBase64(o.value(QStringLiteral("imagePngBase64")).toString().toLatin1());
            item.imageHash = o.value(QStringLiteral("imageHash")).toString();
            if (item.imagePng.isEmpty()) continue;
        } else if (item.kind == ClipboardItemKind::Files) {
            for (const auto& fv : o.value(QStringLiteral("files")).toArray()) {
                const QString fs = fv.toString();
                if (!fs.isEmpty()) item.files.append(fs);
            }
            if (item.files.isEmpty()) continue;
        } else {
            if (item.text.isEmpty()) continue;
        }
        items_.append(item);
    }
    return true;
}

void ClipboardHistoryWindow::restoreItemToClipboard(const ClipboardHistoryItem& item)
{
    auto* cb = QApplication::clipboard();
    if (!cb) return;
    if (item.kind == ClipboardItemKind::Image && !item.imagePng.isEmpty()) {
        QImage img;
        if (img.loadFromData(item.imagePng, "PNG")) {
            cb->setImage(img);
            return;
        }
    } else if (item.kind == ClipboardItemKind::Files && !item.files.isEmpty()) {
        auto* mime = new QMimeData;
        QList<QUrl> urls;
        for (const auto& f : item.files) urls.append(QUrl::fromLocalFile(f));
        mime->setUrls(urls);
        mime->setText(item.files.join(QLatin1Char('\n')));
        cb->setMimeData(mime);
        return;
    }
    cb->setText(item.text);
}

ClipboardHistoryWindow::ClipboardHistoryWindow(ClipboardHistoryModel* model, QWidget* parent)
    : QDialog(parent), model_(model)
{
    setWindowTitle(QStringLiteral("ActionPanel · 剪贴板历史"));
    setObjectName(QStringLiteral("clipboardHistoryWindow"));
    resize(620, 500);

    auto* layout = new QVBoxLayout(this);
    auto* topRow = new QHBoxLayout;
    search_ = new QLineEdit;
    search_->setObjectName(QStringLiteral("clipboardHistorySearch"));
    search_->setPlaceholderText(QStringLiteral("🔍 搜索剪贴板文本、文件路径或来源程序…"));
    search_->setClearButtonEnabled(true);
    topRow->addWidget(search_, 1);

    kindFilter_ = new QComboBox;
    kindFilter_->setObjectName(QStringLiteral("clipboardHistoryFilter"));
    kindFilter_->addItem(QStringLiteral("全部类型"), -1);
    kindFilter_->addItem(QStringLiteral("纯文本"), static_cast<int>(ClipboardItemKind::Text));
    kindFilter_->addItem(QStringLiteral("图片"), static_cast<int>(ClipboardItemKind::Image));
    kindFilter_->addItem(QStringLiteral("文件列表"), static_cast<int>(ClipboardItemKind::Files));
    topRow->addWidget(kindFilter_);
    layout->addLayout(topRow);

    list_ = new QListWidget;
    list_->setObjectName(QStringLiteral("clipboardHistoryList"));
    list_->setIconSize(QSize(44, 44));
    list_->setAlternatingRowColors(true);
    layout->addWidget(list_, 1);

    auto* bar = new QHBoxLayout;
    auto* copyBtn = new QPushButton(QStringLiteral("写回剪贴板"));
    auto* pinBtn = new QPushButton(QStringLiteral("📌 置顶 / 取消置顶"));
    auto* delBtn = new QPushButton(QStringLiteral("删除"));
    auto* clearBtn = new QPushButton(QStringLiteral("清空未置顶"));
    bar->addWidget(copyBtn);
    bar->addWidget(pinBtn);
    bar->addWidget(delBtn);
    bar->addStretch();
    bar->addWidget(clearBtn);
    layout->addLayout(bar);

    connect(search_, &QLineEdit::textChanged, this, &ClipboardHistoryWindow::refreshList);
    connect(kindFilter_, &QComboBox::currentIndexChanged, this, &ClipboardHistoryWindow::refreshList);

    const auto findById = [this](const QString& id, ClipboardHistoryItem& out) -> bool {
        if (!model_) return false;
        for (const auto& it : model_->items()) {
            if (it.id == id) { out = it; return true; }
        }
        return false;
    };

    const auto activateCurrent = [this, findById] {
        auto* item = list_->currentItem();
        if (!item) return;
        ClipboardHistoryItem entry;
        if (!findById(item->data(Qt::UserRole).toString(), entry)) return;
        restoreItemToClipboard(entry);
        emit itemRestored(entry);
        emit itemActivated(entry.text);
        accept();
    };
    connect(list_, &QListWidget::itemDoubleClicked, this, [activateCurrent](QListWidgetItem*) { activateCurrent(); });
    connect(copyBtn, &QPushButton::clicked, this, activateCurrent);
    connect(pinBtn, &QPushButton::clicked, this, [this] {
        if (!model_ || !list_->currentItem()) return;
        model_->togglePin(list_->currentItem()->data(Qt::UserRole).toString());
        refreshList();
        emit modelChanged();
    });
    connect(delBtn, &QPushButton::clicked, this, [this] {
        if (!model_ || !list_->currentItem()) return;
        model_->remove(list_->currentItem()->data(Qt::UserRole).toString());
        refreshList();
        emit modelChanged();
    });
    connect(clearBtn, &QPushButton::clicked, this, [this] {
        if (!model_) return;
        model_->clearUnpinned();
        refreshList();
        emit modelChanged();
    });

    refreshList();
}

void ClipboardHistoryWindow::refreshList()
{
    list_->clear();
    if (!model_) return;
    const int filter = kindFilter_ ? kindFilter_->currentData().toInt() : -1;
    for (const auto& entry : model_->search(search_->text(), filter)) {
        QString badge;
        if (entry.kind == ClipboardItemKind::Image) badge = QStringLiteral("[图片] ");
        else if (entry.kind == ClipboardItemKind::Files) badge = QStringLiteral("[文件×%1] ").arg(entry.files.size());
        QString preview = entry.text;
        preview.replace(QLatin1Char('\n'), QStringLiteral(" ↵ "));
        if (preview.size() > 110) preview = preview.left(110) + QStringLiteral("…");
        const QString prefix = entry.pinned ? QStringLiteral("📌 ") : QString();
        const QString meta = entry.sourceProcess.isEmpty()
            ? QString()
            : QStringLiteral("  [%1]").arg(entry.sourceProcess);
        auto* lw = new QListWidgetItem(prefix + badge + preview + meta, list_);
        lw->setData(Qt::UserRole, entry.id);
        lw->setData(Qt::UserRole + 1, entry.text);
        lw->setToolTip(entry.text.left(800));
        if (entry.kind == ClipboardItemKind::Image && !entry.imagePng.isEmpty()) {
            QPixmap px;
            if (px.loadFromData(entry.imagePng, "PNG")) {
                lw->setIcon(QIcon(px.scaled(44, 44, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
            }
        }
    }
}

} // namespace ap
