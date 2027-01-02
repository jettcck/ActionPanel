#include "vectoricon.h"
#include "model.h"
#include <QApplication>
#include <QClipboard>
#include <QMenu>
#include <QShortcut>
#include <QHideEvent>
#include <QMimeData>
#include <QPointer>
#include <QUuid>
#include <optional>
#include <QAbstractListModel>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

namespace ap {
namespace {
class StyleCombo final : public QComboBox {
protected:
    void paintEvent(QPaintEvent* event) override
    {
        QComboBox::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor("#596066"),1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        painter.translate(width()-12,height()/2);
        painter.drawPolyline(QPolygonF{{-3,-1},{0,2},{3,-1}});
    }
};

constexpr auto IconMime="application/x-actionpanel-vector-icon";

class LibraryDrag {
public:
    IconDocument read;
    QPointer<QListView> grid;
    QString color;
    bool valid=false;
    struct Offer {
        QByteArray token;
        QString spec;
        Document document;
    };
    mutable std::optional<Offer> offer;

    void invalidate() {offer.reset();}
    QMimeData* create(const VectorGlyph& glyph) const
    {
        offer.reset();
        if(!read || !valid || !grid || !grid->isVisible() || !grid->isEnabled())return nullptr;
        const auto spec=VectorChoice{glyph.name,color}.spec();
        offer.emplace(Offer{QUuid::createUuid().toRfc4122(),spec,read()});
        auto* mime=new QMimeData;
        mime->setData(IconMime,offer->token);
        return mime;
    }
    QString resolve(const QByteArray& token,const Document& target,bool consume)
    {
        if(!offer || offer->token!=token || !valid || !grid || !grid->isVisible() || !grid->isEnabled() ||
           !read || read()!=offer->document || target!=offer->document)return {};
        const auto spec=offer->spec;
        if(consume)invalidate();
        return spec;
    }
};

class IconLibrary final : public QDialog {
public:
    explicit IconLibrary(QWidget* owner):QDialog(owner,Qt::Tool){}
    LibraryDrag source;
protected:
    void hideEvent(QHideEvent* event) override
    {
        source.invalidate();
        QDialog::hideEvent(event);
    }
};

class GlyphList final : public QAbstractListModel {
public:
    LibraryDrag* source=nullptr;
    Qt::ItemFlags flags(const QModelIndex& index) const override
    {
        const auto flags=QAbstractListModel::flags(index);
        return index.isValid() && source && source->valid?flags|Qt::ItemIsDragEnabled:flags;
    }
    Qt::DropActions supportedDragActions() const override{return Qt::CopyAction;}
    QStringList mimeTypes() const override{return source?QStringList{IconMime}:QStringList{};}
    QMimeData* mimeData(const QModelIndexList& indexes) const override
    {
        if(!source || indexes.size()!=1 || indexes.first().model()!=this)return nullptr;
        const auto* item=glyph(indexes.first().row());
        return item?source->create(*item):nullptr;
    }
    explicit GlyphList(QObject* owner):QAbstractListModel(owner){}
    int rowCount(const QModelIndex& parent={}) const override
    {
        return parent.isValid()?0:int(visible_.size());
    }
    QVariant data(const QModelIndex& index,int role) const override
    {
        const auto* glyph=visible_.value(index.row());
        if(!glyph)return {};
        if(role==Qt::DisplayRole || role==Qt::ToolTipRole || role==Qt::AccessibleTextRole)return glyph->name;
        return {};
    }
    const VectorGlyph* glyph(int row) const {return visible_.value(row);}
    int filter(const QString& style,QString query,const VectorGlyph* current)
    {
        query.remove('-').remove('_').remove(' ');
        beginResetModel();
        visible_.clear();
        int best=-1;
        for(const auto& glyph:vectorGlyphs()){
            if(!glyph.name.startsWith(style+'_'))continue;
            const auto name=glyph.name.section('_',1);
            bool match=name.contains(query,Qt::CaseInsensitive);
            bool exact=!query.isEmpty() && !name.compare(query,Qt::CaseInsensitive);
            for(const auto& alias:glyph.aliases){
                match|=alias.contains(query,Qt::CaseInsensitive);
                exact|=!query.isEmpty() && !alias.compare(query,Qt::CaseInsensitive);
            }
            if(!match)continue;
            if(&glyph==current || (exact && (best<0 || name==query)))best=int(visible_.size());
            visible_.append(&glyph);
        }
        endResetModel();
        return best<0 && !visible_.isEmpty()?0:best;
    }
private:
    QList<const VectorGlyph*> visible_;
};

class GlyphDelegate final : public QStyledItemDelegate {
public:
    explicit GlyphDelegate(QListView* owner):QStyledItemDelegate(owner){}
    QColor color=QColor("#0096ad");
    QSize sizeHint(const QStyleOptionViewItem&,const QModelIndex&) const override{return {64,58};}
    void paint(QPainter* painter,const QStyleOptionViewItem& option,const QModelIndex& index) const override
    {
        const auto* glyph=static_cast<const GlyphList*>(index.model())->glyph(index.row());
        if(!glyph)return;
        painter->save();
        if(option.state & (QStyle::State_Selected|QStyle::State_MouseOver)){
            painter->setPen(QColor("#52b9fa"));
            painter->setBrush(option.state & QStyle::State_Selected?QColor("#dbf0ff"):QColor("#eff9ff"));
            painter->drawRect(option.rect.adjusted(0,0,-1,-1));
        }
        const auto image=renderVectorGlyph(*glyph,color,qRound(40*painter->device()->devicePixelRatioF()));
        QRect bounds(0,0,40,40);
        bounds.moveCenter(option.rect.center());
        painter->drawImage(bounds,image);
        painter->restore();
    }
};

void setupPicker(QDialog& dialog,const VectorChoice& choice,const QColor& defaultColor,LibraryDrag* source)
{
    dialog.setObjectName("vectorIconDialog");
    dialog.setWindowTitle(QStringLiteral("内置图标选择器"));
    const auto space=dialog.screen()->availableGeometry().size();
    dialog.resize(qMin(588,space.width()-32),qMin(680,space.height()-60));
    dialog.setMinimumSize(380,268);
    dialog.setStyleSheet(QStringLiteral(
        "QDialog#vectorIconDialog{background:white;color:#20262c;}"
        "QDialog#vectorIconDialog QComboBox{border-radius:0;border:1px solid #aaa;padding:2px 8px;"
        "background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #fafafa,stop:1 #e5e5e5);}"
        "QDialog#vectorIconDialog QComboBox::down-arrow{image:none;}"
        "QDialog#vectorIconDialog QComboBox:focus{border-color:#2196ff;}"
        "QDialog#vectorIconDialog QLineEdit,QDialog#vectorIconDialog QPushButton{border-radius:0;}"
        "QDialog#vectorIconDialog QListView{background:#fff;border:1px solid #adb5bd;}"
        "QDialog#vectorIconDialog QLineEdit{background:#fff;color:#24282e;padding:3px;border:1px solid #adb5bd;}"
        "QDialog#vectorIconDialog QLineEdit:focus{border:1px solid #2196ff;}"
        "QDialog#vectorIconDialog QPushButton{color:#141d26;background:#fff;border:1px solid #84b9e9;padding:4px 10px;}"
        "QDialog#vectorIconDialog QPushButton:hover,QDialog#vectorIconDialog QPushButton:default{background:#e7f5ff;}"
        "QDialog#vectorIconDialog QPushButton:disabled{color:#989fa7;border-color:#ddd;}"
        "QDialog#vectorIconDialog QLabel{color:#485565;}"));
    auto* layout=new QVBoxLayout(&dialog);
    layout->setContentsMargins(12,12,12,12);layout->setSpacing(7);
    auto* top=new QHBoxLayout;top->setSpacing(0);
    auto* style=new StyleCombo;
    style->setObjectName("vectorStyle");style->setAccessibleName(QStringLiteral("图标风格"));
    style->addItem(QStringLiteral("细"),"Light");style->addItem(QStringLiteral("常规"),"Regular");
    style->addItem(QStringLiteral("实心"),"Solid");style->addItem(QStringLiteral("品牌"),"Brands");
    const auto* original=vectorGlyph(choice.name);
    if(original)style->setCurrentIndex(style->findData(original->name.section('_',0,0)));
    style->setMinimumSize(96,28);
    auto* query=new QLineEdit;
    query->setObjectName("vectorSearch");query->setClearButtonEnabled(true);
    query->setPlaceholderText(QStringLiteral("按图标名筛选"));query->setAccessibleName(query->placeholderText());
    query->setMaxLength(128);query->setMinimumHeight(28);query->setMaximumWidth(225);
    auto* filter=new QPushButton(QStringLiteral("筛选"));filter->setObjectName("vectorFilter");
    filter->setMinimumHeight(28);filter->setAutoDefault(false);
    top->addWidget(style);top->addSpacing(10);top->addWidget(query,1);top->addWidget(filter);top->addStretch();
    layout->addLayout(top);
    auto* grid=new QListView;
    grid->setObjectName("vectorGrid");grid->setAccessibleName(QStringLiteral("内置图标"));
    auto* model=new GlyphList(grid);
    model->source=source;
    if(source)source->grid=grid;
    auto* delegate=new GlyphDelegate(grid);
    grid->setViewMode(QListView::IconMode);grid->setMovement(QListView::Static);
    grid->setUniformItemSizes(true);grid->setResizeMode(QListView::Adjust);
    grid->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    grid->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    grid->setSelectionMode(QAbstractItemView::SingleSelection);grid->setMouseTracking(true);
    grid->setGridSize(QSize(64,58));grid->setModel(model);grid->setItemDelegate(delegate);
    layout->addWidget(grid,1);
    auto* info=new QHBoxLayout;
    auto* label=new QLabel;
    label->setObjectName("vectorName");label->setMinimumWidth(32);
    label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    info->addWidget(label,1);
    auto* custom=new QPushButton(QStringLiteral("颜色…"));
    custom->setObjectName("vectorCustom");custom->setAutoDefault(false);
    custom->setToolTip(QStringLiteral("选择图标颜色"));
    auto* color=new QLineEdit(choice.color);
    color->setObjectName("vectorColor");color->setAccessibleName(QStringLiteral("自定义颜色"));
    color->setMaxLength(7);color->setPlaceholderText(defaultColor.name());color->setFixedWidth(84);
    color->setToolTip(QStringLiteral("使用 #RRGGBB 格式，留空跟随默认颜色。"));
    auto* reset=new QPushButton(QStringLiteral("默认"));
    reset->setObjectName("vectorDefault");reset->setAutoDefault(false);
    info->addWidget(custom);info->addWidget(color);info->addWidget(reset);layout->addLayout(info);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    buttons->setCenterButtons(true);
    auto* ok=buttons->button(QDialogButtonBox::Ok);
    ok->setText(QStringLiteral("确定(&O)"));ok->setMinimumSize(108,34);ok->setDefault(true);
    auto* cancel=buttons->button(QDialogButtonBox::Cancel);
    cancel->setText(QStringLiteral("取消"));cancel->setMinimumSize(78,34);

    const auto sync=[=]{
        const auto* item=model->glyph(grid->currentIndex().row());
        static const QRegularExpression rgb("^#[0-9A-Fa-f]{6}$");
        const bool valid=color->text().isEmpty() || rgb.match(color->text()).hasMatch();
        ok->setEnabled(item && valid);
        if(source){
            source->invalidate();
            source->valid=item && valid;
            source->color=color->text();
        }
        label->setText(!valid?QStringLiteral("颜色需为 #RRGGBB"):item?item->name:QStringLiteral("未找到匹配的图标"));
        label->setToolTip(label->text());
        if(valid){
            const bool follow=color->text().isEmpty();
            delegate->color=follow?(source?QColor(color->placeholderText()):QColor("#0096ad")):QColor(color->text());
            QPixmap sample(16,16);sample.fill(follow?QColor(color->placeholderText()):delegate->color);
            custom->setIcon(QIcon(sample));
        }
        grid->viewport()->update();
    };
    const auto apply=[=]{
        auto text=query->text().trimmed();
        if(text.startsWith("fa:",Qt::CaseInsensitive))text=text.section(':',1,1);
        if(text.contains('_')){
            const auto prefix=text.section('_',0,0);
            for(int i=0;i<style->count();++i){
                if(style->itemData(i).toString().compare(prefix,Qt::CaseInsensitive))continue;
                const QSignalBlocker guard(style);
                style->setCurrentIndex(i);text=text.section('_',1);
                break;
            }
        }
        const auto row=model->filter(style->currentData().toString(),text,text.isEmpty()?original:nullptr);
        const auto index=model->index(row,0);
        grid->setCurrentIndex(index);
        if(index.isValid())grid->scrollTo(index,QAbstractItemView::EnsureVisible);
        sync();
    };
    QObject::connect(style,&QComboBox::currentIndexChanged,&dialog,[=]{
        const auto text=query->text().trimmed();
        const auto prefix=text.section('_',0,0).section(':',-1);
        for(int i=0;text.contains('_') && i<style->count();++i){
            if(style->itemData(i).toString().compare(prefix,Qt::CaseInsensitive))continue;
            const QSignalBlocker guard(query);
            query->setText(text.section('_',1).section(':',0,0));
            break;
        }
        apply();
    });
    QObject::connect(query,&QLineEdit::textChanged,&dialog,apply);
    QObject::connect(filter,&QPushButton::clicked,&dialog,[=]{apply();grid->setFocus();});
    QObject::connect(color,&QLineEdit::textChanged,&dialog,sync);
    QObject::connect(reset,&QPushButton::clicked,color,&QLineEdit::clear);
    QObject::connect(custom,&QPushButton::clicked,&dialog,[&dialog,color]{
        const auto selected=QColorDialog::getColor(QColor::isValidColorName(color->text())?QColor(color->text()):QColor(color->placeholderText()),
                                                    &dialog,QStringLiteral("图标颜色"),QColorDialog::DontUseNativeDialog);
        if(selected.isValid())color->setText(selected.name());
    });
    QObject::connect(grid->selectionModel(),&QItemSelectionModel::currentChanged,&dialog,sync);
    if(source){
        auto* hint=new QLabel(QStringLiteral("拖到动作上设置图标，右键复制图标名。"));
        auto* shortcut=new QShortcut(QKeySequence::Copy,grid);
        shortcut->setContext(Qt::WidgetShortcut);
        QObject::connect(shortcut,&QShortcut::activated,grid,[grid]{
            if(grid->currentIndex().isValid())QApplication::clipboard()->setText(grid->currentIndex().data().toString());
        });
        grid->setContextMenuPolicy(Qt::CustomContextMenu);
        QObject::connect(grid,&QWidget::customContextMenuRequested,grid,[grid](const QPoint& point){
            const auto index=grid->indexAt(point);
            if(!grid->isEnabled() || !index.isValid())return;
            grid->setCurrentIndex(index);
            const auto name=index.data().toString();
            QMenu menu(grid);menu.setObjectName("vectorCopyMenu");
            menu.addAction(QStringLiteral("复制图标名"),&menu,[grid,name]{
                if(grid->isVisible() && grid->isEnabled() && grid->currentIndex().data().toString()==name)
                    QApplication::clipboard()->setText(name);
            });
            menu.exec(grid->viewport()->mapToGlobal(point));
        });
        hint->setWordWrap(true);hint->setObjectName("vectorDragHint");
        ok->hide();cancel->setText(QStringLiteral("关闭"));
        auto* footer=new QHBoxLayout;
        footer->addWidget(hint,1);footer->addWidget(buttons);layout->addLayout(footer);
        grid->setDragDropMode(QAbstractItemView::DragOnly);
        grid->setDefaultDropAction(Qt::CopyAction);
        QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    }else{
        layout->addWidget(buttons);
        QObject::connect(grid,&QListView::doubleClicked,&dialog,[&dialog,ok](const QModelIndex& index){
            if(index.isValid() && ok->isEnabled())dialog.accept();
        });
        QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    }
    apply();query->setFocus();
}
} // namespace

bool chooseVectorIcon(QWidget* owner,VectorChoice& choice,const QColor& defaultColor)
{
    QDialog dialog(owner);
    setupPicker(dialog,choice,defaultColor,nullptr);
    if(dialog.exec()!=QDialog::Accepted)return false;
    const auto* grid=dialog.findChild<QListView*>("vectorGrid");
    const auto* buttons=dialog.findChild<QDialogButtonBox*>();
    const auto* color=dialog.findChild<QLineEdit*>("vectorColor");
    if(!buttons->button(QDialogButtonBox::Ok)->isEnabled() || !grid->currentIndex().isValid())return false;
    choice={grid->currentIndex().data().toString(),color->text()};
    return true;
}

QDialog* createVectorLibrary(QWidget* owner,IconDocument read)
{
    auto* library=new IconLibrary(owner);
    library->source.read=std::move(read);
    setupPicker(*library,{},QColor(library->source.read().panel.iconColor),&library->source);
    return library;
}

void refreshVectorLibrary(QDialog* dialog,bool busy)
{
    auto* library=dynamic_cast<IconLibrary*>(dialog);
    if(!library)return;
    library->source.invalidate();
    library->source.grid->setEnabled(!busy);
    const auto color=QColor(library->source.read().panel.iconColor);
    auto* input=library->findChild<QLineEdit*>("vectorColor");
    input->setPlaceholderText(color.name());
    if(input->text().isEmpty()){
        auto* grid=library->source.grid.data();
        static_cast<GlyphDelegate*>(grid->itemDelegate())->color=color;
        grid->viewport()->update();
        QPixmap sample(16,16);sample.fill(color);
        library->findChild<QPushButton*>("vectorCustom")->setIcon(QIcon(sample));
    }
}

bool isVectorIconDrag(const QMimeData* mime)
{
    return mime && mime->hasFormat(IconMime);
}
QString vectorIconDrop(const QMimeData* mime,const Document& document,bool consume)
{
    if(!isVectorIconDrag(mime) || mime->formats().size()!=1)return {};
    const auto token=mime->data(IconMime);
    if(token.size()!=16)return {};
    for(auto* window:QApplication::topLevelWidgets()){
        auto* library=dynamic_cast<IconLibrary*>(window);
        if(!library)continue;
        const auto spec=library->source.resolve(token,document,consume);
        if(!spec.isEmpty())return spec;
    }
    return {};
}
} // namespace ap
