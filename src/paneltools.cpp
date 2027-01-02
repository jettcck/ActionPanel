#include "paneltools.h"
#include "actionicon.h"
#include "pinyinsearch.h"

#include <QDirIterator>
#include <QFileIconProvider>
#include <QCache>
#include <QStyledItemDelegate>
#include <QApplication>
#include <QFileDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QPushButton>
#include <QScreen>
#include <QSet>
#include <QStandardPaths>
#include <QStyle>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>

namespace ap {
namespace {
constexpr auto ToolMime = "application/x-actionpanel-tool-entry";
constexpr int DragKey = Qt::UserRole + 1;
constexpr int SearchText = Qt::UserRole + 2;

// Ask the Windows shell for icons only for rows that actually get painted.
class ApplicationIconDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QStyleOptionViewItem item(option);
        initStyleOption(&item, index);
        const auto path = index.data(Qt::UserRole).toString();
        auto* icon = cache_.object(path);
        if (!icon) {
            icon = new QIcon(provider_.icon(QFileInfo(path)));
            cache_.insert(path, icon);
        }
        if (!icon->isNull()) item.icon = *icon;
        auto* style = item.widget ? item.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &item, painter, item.widget);
    }
    void clear() { cache_.clear(); }
private:
    mutable QFileIconProvider provider_;
    mutable QCache<QString, QIcon> cache_{128};
};

class ToolList final : public QListWidget {
public:
    using QListWidget::QListWidget;
protected:
    QStringList mimeTypes() const override { return {QString::fromLatin1(ToolMime)}; }
    Qt::DropActions supportedDropActions() const override { return Qt::CopyAction; }
    QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override
    {
        if (!isEnabled() || items.size() != 1 || items.first()->isHidden()) return nullptr;
        const auto key = items.first()->data(DragKey).toByteArray();
        if (key.isEmpty()) return nullptr;
        // The receiver resolves this opaque row id against its current window.
        // Raw text and URLs on panel buttons have a separate drop-to-run meaning.
        auto* mime = new QMimeData;
        mime->setData(ToolMime, key);
        return mime;
    }
};
}

PanelToolsWindow::PanelToolsWindow(Source source, QWidget* parent)
    : QDialog(parent, source == Source::Picker ? Qt::Dialog : Qt::Tool), source_(source)
{
    const bool picker = source == Source::Picker;
    const bool apps = source != Source::Toolbox;
    setObjectName(picker ? "applicationPicker" : (apps ? "panelApplications" : "panelToolbox"));
    setWindowTitle(apps ? QStringLiteral("已安装的软件") : QStringLiteral("工具箱"));
    setWindowModality(picker ? Qt::WindowModal : Qt::NonModal);
    setSizeGripEnabled(true);
    if (picker) resize(500, 540);
    else resize(330, 465);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(7);
    auto* row = new QHBoxLayout;
    search_ = new QLineEdit(this);
    search_->setObjectName("toolSearch");
    search_->setPlaceholderText(apps ? QStringLiteral("搜索已安装的软件") : QStringLiteral("搜索动作"));
    search_->setAccessibleName(search_->placeholderText());
    search_->setClearButtonEnabled(true);
    row->addWidget(search_, 1);
    refresh_ = new QPushButton(QStringLiteral("刷新"), this);
    refresh_->setObjectName("refreshApplications");
    refresh_->setAutoDefault(false);
    refresh_->setVisible(apps);
    if (apps) {
        auto* browse = new QPushButton(QStringLiteral("浏览…"), this);
        browse->setObjectName("browseApplication");
        browse->setAutoDefault(false);
        row->addWidget(browse);
        connect(browse, &QPushButton::clicked, this, [this] {
            const auto path = QFileDialog::getOpenFileName(this, QStringLiteral("选择启动项"), {},
                QStringLiteral("程序与快捷方式 (*.exe *.lnk *.appref-ms *.url)"), nullptr,
                QFileDialog::DontResolveSymlinks);
            if (!path.isEmpty() && !includeApplication(path))
                status_->setText(QStringLiteral("启动项不可用，请重新选择。"));
        });
    }
    row->addWidget(refresh_);
    root->addLayout(row);
    auto* tip = new QLabel(apps ? QStringLiteral("将启动项拖到面板上的动作按钮")
                                : QStringLiteral("拖到面板添加动作，按住 Ctrl 复制已有动作"), this);
    if (picker) tip->setText(QStringLiteral("选择应用后保存，或浏览本地程序和快捷方式。"));
    tip->setWordWrap(true);
    root->addWidget(tip);
    list_ = new ToolList(this);
    list_->setObjectName("toolItems");
    list_->setAccessibleName(windowTitle());
    list_->setSelectionMode(QAbstractItemView::SingleSelection);
    list_->setDragDropMode(picker ? QAbstractItemView::NoDragDrop : QAbstractItemView::DragOnly);
    list_->setDefaultDropAction(Qt::CopyAction);
    list_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setTextElideMode(Qt::ElideRight);
    list_->setIconSize(QSize(24, 24));
    list_->setUniformItemSizes(true);
    if (apps) list_->setItemDelegate(new ApplicationIconDelegate(list_));
    list_->setAlternatingRowColors(true);
    list_->setStyleSheet(QStringLiteral("QListWidget::item { padding: 5px 4px; }"));
    root->addWidget(list_, 1);
    status_ = new QLabel(this);
    status_->setObjectName("toolStatus");
    status_->setWordWrap(true);
    root->addWidget(status_);
    if (picker) {
        selectedPath_ = new QLineEdit(this);
        selectedPath_->setObjectName("selectedApplicationPath");
        selectedPath_->setAccessibleName(QStringLiteral("启动项路径"));
        selectedPath_->setPlaceholderText(QStringLiteral("尚未选择启动项"));
        selectedPath_->setReadOnly(true);
        root->addWidget(selectedPath_);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
        save_ = buttons->button(QDialogButtonBox::Save);
        save_->setText(QStringLiteral("保存"));
        save_->setObjectName("saveApplication");
        save_->setDefault(true);
        save_->setEnabled(false);
        auto* cancel = buttons->button(QDialogButtonBox::Cancel);
        cancel->setText(QStringLiteral("取消"));
        cancel->setObjectName("cancelApplication");
        cancel->setAutoDefault(false);
        root->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::accepted, this, &PanelToolsWindow::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(list_, &QListWidget::itemSelectionChanged, this, &PanelToolsWindow::updateSelection);
        connect(list_, &QListWidget::currentItemChanged, this, &PanelToolsWindow::updateSelection);
        connect(list_, &QListWidget::itemDoubleClicked, this, [this] { accept(); });
        search_->setFocus();
        refreshApplications();
    }
    connect(search_, &QLineEdit::textChanged, this, &PanelToolsWindow::filterResults);
    connect(refresh_, &QPushButton::clicked, this, &PanelToolsWindow::refreshApplications);
}

void PanelToolsWindow::present(const Document& document, bool busy)
{
    if (!isVisible()) {
        search_->clear();
        const QRect area = parentWidget()->screen()->availableGeometry();
        const QRect panel = parentWidget()->frameGeometry();
        resize(std::min(width(), area.width()), std::min(height(), std::max(180, area.height() - 45)));
        int x = panel.right() + 8;
        if (x + width() + 8 > area.right()) x = panel.left() - width() - 8;
        move(std::clamp(x, area.left(), std::max(area.left(), area.right() - width() - 8)),
             std::clamp(panel.top(), area.top(), std::max(area.top(), area.bottom() - height() - 38)));
        if (source_ == Source::Applications) refreshApplications();
        else refreshActions(document);
    }
    setBusy(busy);
    showNormal();
    raise();
    activateWindow();
    search_->setFocus();
    search_->selectAll();
}

void PanelToolsWindow::refreshActions(const Document& document)
{
    if (source_ != Source::Toolbox) return;
    QList<PanelToolEntry> entries;
    entries.append(PanelToolEntry{PanelToolEntry::Composite, "composite", QStringLiteral("组合动作"), {}});
    for (auto type : {StepType::OpenProgram, StepType::OpenFile, StepType::OpenFolder, StepType::SendKeys,
                      StepType::OpenUrl, StepType::CopyText, StepType::PasteText, StepType::Wait,
                      StepType::RunScript, StepType::LoadPage}) {
        entries.append(PanelToolEntry{PanelToolEntry::Basic, stepTypeKey(type), stepTypeLabel(type), {}, type});
    }
    for (const auto& action : document.actions)
        entries.append(PanelToolEntry{PanelToolEntry::Existing, action.id, action.title, action.description});
    populate(entries, &document);
}

QList<PanelToolEntry> PanelToolsWindow::applicationsIn(const QStringList& roots)
{
    QList<PanelToolEntry> result;
    QSet<QString> seen;
    for (const auto& root : roots) {
        if (root.isEmpty() || !QFileInfo(root).isDir()) continue;
        QDirIterator files(root, {"*.lnk", "*.exe", "*.appref-ms", "*.url"},
                           QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
        while (files.hasNext()) {
            const QFileInfo file(files.next());
            const auto path = file.absoluteFilePath();
            const auto key = path.toCaseFolded();
            if (!file.isFile() || seen.contains(key)) continue;
            seen.insert(key);
            const bool exe = file.suffix().compare("exe", Qt::CaseInsensitive) == 0;
            result.append(PanelToolEntry{PanelToolEntry::Application, path, file.completeBaseName(),
                                         QDir::toNativeSeparators(path), exe ? StepType::OpenProgram : StepType::OpenFile});
        }
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        const int order = a.title.localeAwareCompare(b.title);
        return order ? order < 0 : a.key < b.key;
    });
    return result;
}

void PanelToolsWindow::refreshApplications()
{
    if (loading_ || source_ == Source::Toolbox) return;
    loading_ = true;
    static_cast<ApplicationIconDelegate*>(list_->itemDelegate())->clear();
    refresh_->setEnabled(false);
    findChild<QPushButton*>("browseApplication")->setEnabled(false);
    list_->clear();
    entries_.clear();
    filterResults();
    auto roots = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    // Include per-machine programs on Qt builds returning only the user folder.
    for (const auto* name : {"APPDATA", "ProgramData"}) {
        const auto base = qEnvironmentVariable(name);
        if (base.isEmpty()) continue;
        const auto path = QDir::fromNativeSeparators(base) + "/Microsoft/Windows/Start Menu/Programs";
        if (!roots.contains(path, Qt::CaseInsensitive)) roots.append(path);
    }
    auto* watcher = new QFutureWatcher<QList<PanelToolEntry>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        loading_ = false;
        refresh_->setEnabled(true);
        findChild<QPushButton*>("browseApplication")->setEnabled(true);
        populate(watcher->result(), nullptr);
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run([roots] { return applicationsIn(roots); }));
}

void PanelToolsWindow::populate(const QList<PanelToolEntry>& entries, const Document* document)
{
    list_->setUpdatesEnabled(false);
    list_->clear();
    entries_.clear();
    for (const auto& entry : entries) addEntry(entry, document, list_->count());
    filterResults();
    list_->setUpdatesEnabled(true);
}

void PanelToolsWindow::addEntry(const PanelToolEntry& entry, const Document* document, int row)
{
    const auto token = newId().toUtf8();
    entries_.insert(token, entry);
    auto* item = new QListWidgetItem(entry.title);
    item->setData(Qt::UserRole, entry.key);
    item->setData(DragKey, token);
    item->setData(SearchText, (entry.title + ' ' + entry.detail + ' ' + pinyinInitials(entry.title)).toCaseFolded());
    item->setToolTip(entry.detail.isEmpty() ? entry.title : entry.title + '\n' + entry.detail);
    if (entry.kind == PanelToolEntry::Application) {
        item->setIcon(style()->standardIcon(QStyle::SP_FileIcon));
    } else if (entry.kind == PanelToolEntry::Existing && document) {
        const auto* action = findAction(*document, entry.key);
        if (action) item->setIcon(actionIcon(action->iconFile,action->icon,document->panel.iconColor));
    } else {
        item->setIcon(style()->standardIcon(entry.kind == PanelToolEntry::Composite
                                          ? QStyle::SP_FileDialogListView : QStyle::SP_FileIcon));
        item->setText(entry.title + QStringLiteral("   ·   新建"));
    }
    list_->insertItem(row, item);
}

bool PanelToolsWindow::includeApplication(const QString& path)
{
    const QFileInfo file(path);
    const auto suffix = file.suffix().toLower();
    if (source_ == Source::Toolbox || loading_ || !file.isFile() || !file.isReadable() ||
        !QStringList{"exe", "lnk", "appref-ms", "url"}.contains(suffix)) return false;
    const auto absolute = file.absoluteFilePath();
    search_->clear();
    for (int i = 0; i < list_->count(); ++i) {
        if (list_->item(i)->data(Qt::UserRole).toString().compare(absolute, Qt::CaseInsensitive) == 0) {
            list_->setCurrentRow(i);
            list_->scrollToItem(list_->item(i));
            return true;
        }
    }
    addEntry({PanelToolEntry::Application, absolute, file.completeBaseName(), QDir::toNativeSeparators(absolute),
              suffix == "exe" ? StepType::OpenProgram : StepType::OpenFile}, nullptr, 0);
    list_->setCurrentRow(0);
    list_->scrollToTop();
    filterResults();
    return true;
}

void PanelToolsWindow::invalidateDrags()
{
    for (int i = 0; i < list_->count(); ++i) {
        auto* item = list_->item(i);
        const auto token = newId().toUtf8();
        auto entry = entries_.take(item->data(DragKey).toByteArray());
        entries_.insert(token, std::move(entry));
        item->setData(DragKey, token);
    }
}

void PanelToolsWindow::setBusy(bool busy)
{
    if (busy && !busy_) invalidateDrags();
    busy_ = busy;
    list_->setEnabled(!busy);
    filterResults();
}

void PanelToolsWindow::filterResults()
{
    const auto query = search_->text().trimmed().toCaseFolded();
    int count = 0;
    for (int i = 0; i < list_->count(); ++i) {
        auto* item = list_->item(i);
        const auto entry = entries_.constFind(item->data(DragKey).toByteArray());
        const bool match = item->data(SearchText).toString().contains(query)
            || (entry != entries_.cend() && (matchSearchWords(entry->title, query)
                || (entry->kind == PanelToolEntry::Existing && matchSearchWords(entry->detail, query))));
        item->setHidden(!match);
        if (match) ++count;
    }
    if (loading_) status_->setText(QStringLiteral("正在读取启动项…"));
    else if (busy_) status_->setText(QStringLiteral("动作运行中，暂时不能拖放"));
    else if (!count) status_->setText(list_->count() ? QStringLiteral("没有匹配的项目") : QStringLiteral("未找到启动项"));
    else status_->setText(QStringLiteral("共 %1 项").arg(count));
    if (save_) {
        if (list_->currentItem() && list_->currentItem()->isHidden())
            list_->setCurrentRow(-1, QItemSelectionModel::Clear);
        updateSelection();
    }
}

std::optional<PanelToolEntry> PanelToolsWindow::selectedApplication() const
{
    if (!save_ || loading_ || busy_) return {};
    const auto* item = list_->currentItem();
    if (!item || !item->isSelected() || item->isHidden()) return {};
    const auto entry = entries_.constFind(item->data(DragKey).toByteArray());
    if (entry == entries_.cend() || entry->kind != PanelToolEntry::Application) return {};
    const QFileInfo file(entry->key);
    if (!file.isFile() || !file.isReadable()) return {};
    return *entry;
}

void PanelToolsWindow::updateSelection()
{
    if (!save_) return;
    const auto entry = selectedApplication();
    save_->setEnabled(entry.has_value());
    selectedPath_->setText(entry ? entry->detail : QString());
    selectedPath_->setToolTip(selectedPath_->text());
    selectedPath_->setCursorPosition(0);
}

void PanelToolsWindow::accept()
{
    if (save_ && !selectedApplication()) {
        updateSelection();
        status_->setText(QStringLiteral("启动项不可用，请刷新列表或重新选择。"));
        return;
    }
    QDialog::accept();
}

bool PanelToolsWindow::isToolDrag(const QMimeData* mime)
{
    return mime && mime->hasFormat(ToolMime);
}

std::optional<PanelToolEntry> PanelToolsWindow::resolve(const QMimeData* mime) const
{
    if (!isVisible() || busy_ || loading_ || !isToolDrag(mime)) return {};
    const auto key = mime->data(ToolMime);
    if (key.isEmpty() || key.size() > 64 || !entries_.contains(key)) return {};
    for (int i = 0; i < list_->count(); ++i) {
        const auto* item = list_->item(i);
        if (!item->isHidden() && item->data(DragKey).toByteArray() == key)
            return entries_.value(key);
    }
    return {};
}
} // namespace ap
