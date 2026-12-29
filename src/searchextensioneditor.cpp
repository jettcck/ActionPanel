#include "searchextensioneditor.h"
#include "snippeteditor.h"
#include <QCheckBox>
#include <QComboBox>
#include <QShortcut>
#include <algorithm>
#include <optional>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFileDialog>
#include <QDir>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QRadioButton>
#include <QScrollArea>
#include <QGridLayout>
#include <QSignalBlocker>
#include <QStyleOptionButton>
#include <QStyleOptionGroupBox>
#include <QStyleOptionSpinBox>
#include <QStyle>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

namespace ap {
namespace {
QPixmap sourceIcon(const QString& key)
{
    QPixmap result(48,48);
    result.setDevicePixelRatio(2);
    result.fill(Qt::transparent);
    QPainter p(&result);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor ink("#71767c");
    p.setPen(QPen(ink,1.4,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    if (key=="actions") {
        p.drawPolygon(QPolygonF{{8,2},{15,2},{12,9},{18,9},{9,22},{11,13},{6,13}});
    } else if (key=="settings") {
        p.translate(12,12);
        p.drawEllipse(QPointF(),3,3);
        p.drawEllipse(QPointF(),7.3,7.3);
        p.setPen(QPen(ink,2.5));
        for (int i=0;i<8;++i) {p.drawLine(0,-7,0,-10);p.rotate(45);}
    } else if (key=="system" || key=="programs") {
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawPolygon(QPolygonF{{3,5},{10,4},{10,11},{3,11}});
        p.drawPolygon(QPolygonF{{12,4},{21,2.5},{21,11},{12,11}});
        p.drawPolygon(QPolygonF{{3,13},{10,13},{10,20},{3,19}});
        p.drawPolygon(QPolygonF{{12,13},{21,13},{21,21.5},{12,20}});
    } else if (key=="documents") {
        p.drawRoundedRect(QRectF(3,2,18,20),2,2);
        p.drawLine(8,3,8,21);
        for (int y:{7,11,15}) p.drawLine(11,y,18,y);
    } else if (key=="dictionary") {
        p.drawRoundedRect(QRectF(1,5,22,14),1,1);
        p.drawLine(12,6,12,18);
        p.drawPolyline(QPolygonF{{3,16},{6.5,8},{10,16}});
        p.drawLine(5,13,8,13);
        p.drawLine(14,10,21,10);
        p.drawLine(17,8,17,10);
        p.drawLine(15,10,20,16);
        p.drawLine(20,10,15,16);
    } else if (key=="windows" || key=="browserTabs") {
        p.drawRoundedRect(QRectF(2,4,20,16),1.5,1.5);
        p.drawLine(2,10,22,10);
        if (key=="windows") {
            for (int x:{11,15,19}) p.drawEllipse(QPointF(x,7),.65,.65);
        } else p.drawLine(10,4,10,10);
    } else if (key=="browserHistory") {
        p.drawArc(QRectF(3,3,18,18),-130*16,286*16);
        p.drawPolyline(QPolygonF{{3,4},{3,9},{9,9}});
        p.drawPolyline(QPolygonF{{12,7},{12,12},{16,15}});
    } else if (key=="bookmarks") {
        p.drawPolygon(QPolygonF{{5,3},{19,3},{19,22},{12,17},{5,22}});
    } else if (key=="calculator") {
        p.drawRoundedRect(QRectF(4,2,16,20),1.5,1.5);
        p.drawLine(4,9,20,9);
        p.drawRect(7,12,10,7);
        p.drawLine(12,12,12,19);
        p.drawLine(7,15,17,15);
    } else if (key=="web") {
        p.drawEllipse(QRectF(2,2,20,20));
        p.drawEllipse(QRectF(7,2,10,20));
        for (int y:{9,15}) p.drawLine(3,y,21,y);
    } else if (key=="defaultOperations") {
        p.drawPolygon(QPolygonF{{4,2},{21,12},{4,22}});
    } else if (key=="snippets") {
        p.drawRoundedRect(QRectF(2,3,20,15),6,6);
        p.drawPolyline(QPolygonF{{6,18},{4,22},{11,18}});
        for (int x:{7,12,17}) p.drawEllipse(QPointF(x,10),.6,.6);
    } else if (key=="textCommands") {
        p.drawRoundedRect(QRectF(2,5,20,14),1.5,1.5);
        p.drawPolyline(QPolygonF{{5,9},{9,12},{5,15}});
        p.drawLine(12,15,18,15);
    } else {
        if (key=="everything") p.setPen(QPen(ink,2,Qt::SolidLine,Qt::RoundCap));
        p.drawEllipse(QRectF(2,2,14,14));
        p.drawLine(14,14,21,21);
    }
    p.end();
    return result;
}

// Keep the trigger text literal, including "<", even when it resembles markup.
class PluginText final : public QLabel {
public:
    PluginText(const QString& value,const QString& color,bool title=false):QLabel(value)
    {
        setTextFormat(Qt::PlainText);
        setStyleSheet(QString("font-size:%1px;color:%2;").arg(title ? 14 : 12).arg(color));
        setSizePolicy(title ? QSizePolicy::Preferred : QSizePolicy::Ignored,QSizePolicy::Preferred);
        setMinimumWidth(title ? 48 : 0);
    }
protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setPen(palette().color(QPalette::WindowText));
        const auto area=contentsRect();
        painter.drawText(area,Qt::AlignLeft|Qt::AlignVCenter|Qt::TextSingleLine,
                         fontMetrics().elidedText(text(),Qt::ElideRight,area.width()));
    }
};

class SearchSwitch final : public QCheckBox {
public:
    SearchSwitch() { setFixedSize(38,24); setCursor(Qt::PointingHandCursor); }
protected:
    bool hitButton(const QPoint& pos) const override { return rect().contains(pos); }
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(hasFocus() ? QPen(QColor("#223b81"),1.5) : QPen(Qt::NoPen));
        painter.setBrush(QColor(isChecked() ? "#3269ee" : "#a7b5c8"));
        painter.drawRoundedRect(QRectF(2,3,34,18),9,9);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::white);
        painter.drawEllipse(QPointF(isChecked() ? 27 : 11,12),7,7);
    }
};

// Keep the native checkable controls for keyboard input, focus and accessibility.
// Only replace their indicator painting in the bookmark settings dialog.
class BookmarkCheck final : public QCheckBox {
public:
    using QCheckBox::QCheckBox;
protected:
    void paintEvent(QPaintEvent* event) override
    {
        QCheckBox::paintEvent(event);
        QStyleOptionButton option;
        initStyleOption(&option);
        const auto rect=style()->subElementRect(QStyle::SE_CheckBoxIndicator,&option,this);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor(hasFocus() ? "#244998" : isChecked() ? "#3269ee" : "#b5c3d6"),1));
        p.setBrush(isChecked() ? QColor("#3269ee") : QColor(Qt::white));
        p.drawRoundedRect(QRectF(rect).adjusted(0.5,0.5,-0.5,-0.5),2,2);
        if (!isChecked()) return;
        p.translate(rect.topLeft());
        p.scale(rect.width()/16.0,rect.height()/16.0);
        p.setPen(QPen(Qt::white,2.1,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.drawPolyline(QPolygonF{{3,8},{6.5,11.5},{13,5}});
    }
};

class ExtensionGlobalGroup final : public QGroupBox {
public:
    using QGroupBox::QGroupBox;
protected:
    void paintEvent(QPaintEvent* event) override
    {
        QGroupBox::paintEvent(event);
        QStyleOptionGroupBox option;
        initStyleOption(&option);
        const auto rect=style()->subControlRect(QStyle::CC_GroupBox,&option,QStyle::SC_GroupBoxCheckBox,this);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.translate(rect.center()+QPointF(0.5,0.5));
        p.setPen(QPen(QColor(hasFocus() ? "#244998" : "#cbd5df"),1));
        p.setBrush(QColor(isChecked() ? "#3269ee" : "#eeeeee"));
        p.drawRoundedRect(QRectF(-15,-8.5,30,17),8.5,8.5);
        p.setBrush(Qt::white);
        p.drawEllipse(QPointF(isChecked() ? 6 : -6,0),8,8);
    }
};

template<class Base>
class ExtensionNumber final : public Base {
protected:
    void paintEvent(QPaintEvent* event) override
    {
        Base::paintEvent(event);
        QStyleOptionSpinBox option;
        this->initStyleOption(&option);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor(this->isEnabled() ? "#8395ae" : "#d5dce6"),1.2,
                            Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        for (auto part:{QStyle::SC_SpinBoxUp,QStyle::SC_SpinBoxDown}) {
            const auto area=this->style()->subControlRect(QStyle::CC_SpinBox,&option,part,this);
            if (area.isEmpty()) continue;
            painter.save();
            painter.translate(area.center());
            if (part==QStyle::SC_SpinBoxDown) painter.scale(1,-1);
            painter.drawPolyline(QPolygonF{{-4,2},{0,-2},{4,2}});
            painter.restore();
        }
    }
};

QDoubleSpinBox* weightBox(int value,bool chevrons=false)
{
    QDoubleSpinBox* box=chevrons ? new ExtensionNumber<QDoubleSpinBox> : new QDoubleSpinBox;
    box->setRange(0.01,100);
    box->setDecimals(2);
    box->setSingleStep(0.1);
    box->setValue(value/100.0);
    box->setMinimumWidth(94);
    return box;
}

bool editWebEngine(QWidget* parent,WebEngine& engine,const QVector<WebEngine>& entries,int editing)
{
    QDialog dialog(parent);
    dialog.setObjectName("webEngineEditor");
    dialog.setWindowTitle(QStringLiteral("添加/编辑搜索引擎条目"));
    dialog.setStyleSheet(QStringLiteral(
        "QDialog#webEngineEditor{background:white;}"
        "QLineEdit:focus{border:1px solid #3269ee;}"
        "QPushButton{padding:6px 12px;background:white;border:1px solid #cbd5e1;border-radius:5px;}"));
    dialog.resize(qMin(580,parent->screen()->availableGeometry().width()-40),410);
    auto* rows=new QVBoxLayout(&dialog);
    rows->setContentsMargins(18,16,18,16);
    auto* form=new QFormLayout;
    form->setLabelAlignment(Qt::AlignRight|Qt::AlignVCenter);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setVerticalSpacing(5);
    rows->addLayout(form);
    const auto field=[&](const QString& label,const QString& name,const QString& value,const QString& hint) {
        auto* box=new QLineEdit(value);
        box->setObjectName(name);
        box->setAccessibleName(label.simplified());
        box->setCursorPosition(0);
        form->addRow(label,box);
        auto* note=new QLabel(hint);
        note->setWordWrap(true);
        note->setStyleSheet("color:#69788c;font-size:12px;padding-bottom:4px;");
        form->addRow("",note);
        return box;
    };
    auto* name=field(QStringLiteral("名称"),"webName",engine.name,QStringLiteral("搜索引擎名称。"));
    auto* word=field(QStringLiteral("触发词"),"webKeyword",engine.keyword,QStringLiteral("例如设置为 bd 后，在搜索框输入 bd 空格 关键词。"));
    auto* pattern=field(QStringLiteral("搜索网址"),"webPattern",engine.pattern,
        QStringLiteral("用 %[s] 插入 UTF-8 编码的关键词，%s 插入原文，%{s} 插入 GBK 编码的关键词。"));
    auto* request=field(QStringLiteral("补全请求网址"),"webSuggestUrl",engine.suggestUrl,
        QStringLiteral("可选。指定此引擎搜索时会将关键词发给该网址。支持上述占位符，返回 JSON 或 JSONP。"));
    auto* path=field(QStringLiteral("补全提取\nJSONPath"),"webSuggestPath",engine.suggestPath,
        QStringLiteral("例如 .s、$[1] 或 $.items[*].name。返回字符串数组时可留空。"));
    auto* error=new QLabel;
    error->setObjectName("webEngineError");
    error->setStyleSheet("color:#bd3636;");
    error->setWordWrap(true);
    rows->addWidget(error);
    auto* buttons=new QHBoxLayout;
    auto* save=new QPushButton(QStringLiteral("保存(&S)"));
    auto* cancel=new QPushButton(QStringLiteral("取消(&C)"));
    save->setObjectName("webEngineSave");
    save->setDefault(true);
    save->setStyleSheet("background:#3269ee;color:white;");
    buttons->addStretch();
    buttons->addWidget(save);
    buttons->addWidget(cancel);
    buttons->addStretch();
    rows->addLayout(buttons);
    QObject::connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    QObject::connect(save,&QPushButton::clicked,&dialog,[&] {
        WebEngine next{name->text().trimmed(),word->text().trimmed(),pattern->text().trimmed(),
                       request->text().trimmed(),path->text().trimmed()};
        QString message;
        if (!validWebEngine(next,message)) { error->setText(message); return; }
        for (int i=0;i<entries.size();++i) {
            if (i!=editing && entries.at(i).keyword.compare(next.keyword,Qt::CaseInsensitive)==0) {
                error->setText(QStringLiteral("触发词已被其他引擎使用。"));
                return;
            }
        }
        engine=next;
        dialog.accept();
    });
    return dialog.exec()==QDialog::Accepted;
}

struct CatalogEntry {
    QString category;
    WebEngine engine;
};

const QVector<CatalogEntry>& searchCatalog()
{
    static const QVector<CatalogEntry> catalog=[] {
        QVector<CatalogEntry> items;
        const auto general=QStringLiteral("综合");
        const auto media=QStringLiteral("图片与视频");
        const auto community=QStringLiteral("社区");
        const auto knowledge=QStringLiteral("知识");
        const auto development=QStringLiteral("开发");
        const QMap<QString,QString> categories{
            {"bili",media},{"yt",media},{"pin",media},{"dy",media},
            {"zhihu",community},{"douban",community},
            {"tb",QStringLiteral("购物")},{"jd",QStringLiteral("购物")}
        };
        for (const auto& engine:webEngineCatalog())
            items.append({categories.value(engine.keyword,general),engine});
        items.append({community,{QStringLiteral("微博"),"wb","https://s.weibo.com/weibo?q=%[s]"}});
        items.append({knowledge,{QStringLiteral("维基百科"),"wiki","https://zh.wikipedia.org/w/index.php?search=%[s]"}});
        items.append({knowledge,{QStringLiteral("百度百科"),"baike","https://baike.baidu.com/search/word?word=%[s]"}});
        items.append({development,{"GitHub","gh","https://github.com/search?q=%[s]"}});
        items.append({development,{"MDN","mdn","https://developer.mozilla.org/zh-CN/search?q=%[s]"}});
        items.append({development,{"Stack Overflow","stack","https://stackoverflow.com/search?q=%[s]"}});
        return items;
    }();
    return catalog;
}

std::optional<WebEngine> chooseEngine(QWidget* owner,const QVector<WebEngine>& installed)
{
    QDialog dialog(owner);
    dialog.setWindowTitle(QStringLiteral("选择搜索引擎"));
    dialog.setObjectName("webPresetsDialog");
    const auto available=owner->screen()->availableGeometry();
    dialog.resize(qMin(620,available.width()-40),qMin(458,available.height()-64));
    auto* rows=new QVBoxLayout(&dialog);
    rows->setContentsMargins(16,14,16,14);
    rows->setSpacing(10);
    const auto& catalog=searchCatalog();
    auto* filters=new QHBoxLayout;
    filters->addWidget(new QLabel(QStringLiteral("类别")));
    auto* category=new QComboBox;
    category->setAccessibleName(QStringLiteral("搜索引擎类别"));
    category->setObjectName("webPresetCategory");
    category->addItem(QStringLiteral("*所有*"));
    for (const auto& item:catalog)
        if (category->findText(item.category)<0) category->addItem(item.category);
    filters->addWidget(category);
    auto* filter=new QLineEdit;
    filter->setObjectName("webPresetFilter");
    filter->setClearButtonEnabled(true);
    filter->setPlaceholderText(QStringLiteral("搜索名称、触发词或网址"));
    filter->setAccessibleName(filter->placeholderText());
    filters->addWidget(filter,1);
    rows->addLayout(filters);
    auto* table=new QTableWidget(0,4);
    table->setObjectName("webPresetsTable");
    table->setHorizontalHeaderLabels({QStringLiteral("搜索引擎"),QStringLiteral("网址"),
                                      QStringLiteral("补全"),QStringLiteral("触发词")});
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(28);
    table->setColumnWidth(0,123);
    table->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Stretch);
    table->setColumnWidth(2,48);
    table->setColumnWidth(3,70);
    table->setShowGrid(false);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    rows->addWidget(table,1);
    auto* hint=new QLabel;
    hint->setObjectName("webPresetStatus");
    hint->setTextFormat(Qt::PlainText);
    hint->setWordWrap(true);
    hint->setStyleSheet("color:#61728a;font-size:12px;");
    rows->addWidget(hint);
    auto* buttons=new QHBoxLayout;
    auto* confirm=new QPushButton(QStringLiteral("确定(&S)"));
    auto* cancel=new QPushButton(QStringLiteral("取消(&C)"));
    confirm->setObjectName("webPresetConfirm");
    cancel->setObjectName("webPresetCancel");
    confirm->setDefault(true);
    confirm->setStyleSheet("QPushButton{background:#3269ee;color:white;} QPushButton:disabled{background:#bfc9da;}");
    buttons->addStretch();
    buttons->addWidget(confirm);
    buttons->addWidget(cancel);
    buttons->addStretch();
    rows->addLayout(buttons);
    const auto selection=[&]() -> int {
        const auto* first=table->item(table->currentRow(),0);
        return first ? first->data(Qt::UserRole).toInt() : -1;
    };
    const auto update=[&] {
        const auto index=selection();
        confirm->setEnabled(index>=0);
        if (index<0) {
            hint->setText(QStringLiteral("没有匹配的引擎，请更换类别或关键词。"));
            return;
        }
        const auto& engine=catalog.at(index).engine;
        const auto found=std::find_if(installed.cbegin(),installed.cend(),[&](const auto& existing) {
            return existing.keyword.compare(engine.keyword,Qt::CaseInsensitive)==0;
        });
        hint->setText(found==installed.cend() ?
            QStringLiteral("内置仓库 · %1 项    添加后输入 %2 和空格即可搜索").arg(table->rowCount()).arg(engine.keyword) :
            QStringLiteral("内置仓库 · %1 项    触发词 %2 已使用，确定后定位到已有引擎。").arg(table->rowCount()).arg(engine.keyword));
    };
    const auto refresh=[&] {
        const QSignalBlocker block(table);
        table->setRowCount(0);
        const auto text=filter->text().trimmed();
        for (int i=0;i<catalog.size();++i) {
            const auto& item=catalog.at(i);
            if (category->currentIndex()>0 && category->currentText()!=item.category) continue;
            const auto& e=item.engine;
            if (!text.isEmpty() && !(e.name+' '+e.keyword+' '+e.pattern).contains(text,Qt::CaseInsensitive)) continue;
            const int row=table->rowCount();
            table->insertRow(row);
            auto* name=new QTableWidgetItem(e.name);
            name->setData(Qt::UserRole,i);
            table->setItem(row,0,name);
            table->setItem(row,1,new QTableWidgetItem(e.pattern));
            table->item(row,1)->setToolTip(e.pattern.toHtmlEscaped());
            table->setItem(row,2,new QTableWidgetItem(e.suggestUrl.isEmpty() ? QStringLiteral("否") : QStringLiteral("是")));
            table->item(row,2)->setTextAlignment(Qt::AlignCenter);
            table->setItem(row,3,new QTableWidgetItem(e.keyword));
        }
        if (table->rowCount()) table->setCurrentCell(0,0);
        update();
    };
    QObject::connect(category,&QComboBox::currentIndexChanged,&dialog,refresh);
    QObject::connect(filter,&QLineEdit::textChanged,&dialog,refresh);
    QObject::connect(table,&QTableWidget::currentCellChanged,&dialog,update);
    QObject::connect(confirm,&QPushButton::clicked,&dialog,&QDialog::accept);
    QObject::connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    QObject::connect(table,&QTableWidget::cellDoubleClicked,&dialog,&QDialog::accept);
    refresh();
    if (dialog.exec()!=QDialog::Accepted || selection()<0) return std::nullopt;
    return catalog.at(selection()).engine;
}

class EngineList final : public QGroupBox {
public:
    EngineList() : QGroupBox(QStringLiteral("扩展设置"))
    {
        auto* layout=new QVBoxLayout(this);
        auto* buttons=new QHBoxLayout;
        auto* add=new QPushButton(QStringLiteral("＋ 添加搜索引擎"));
        add->setObjectName("webEngineAdd");
        add->setAutoDefault(false);
        auto* presets=new QPushButton(QStringLiteral("＋ 从仓库添加"));
        presets->setObjectName("webEnginePresets");
        presets->setAutoDefault(false);
        buttons->addWidget(add);
        buttons->addWidget(presets);
        buttons->addStretch();
        up_=new QPushButton(QStringLiteral("上移"));
        down_=new QPushButton(QStringLiteral("下移"));
        up_->setObjectName("webEngineUp");
        down_->setObjectName("webEngineDown");
        up_->setToolTip(QStringLiteral("上移选中引擎  Alt+↑"));
        down_->setToolTip(QStringLiteral("下移选中引擎  Alt+↓"));
        for (auto* button:{up_,down_}) {
            button->setAutoDefault(false);
            buttons->addWidget(button);
        }
        layout->addLayout(buttons);
        grid_=new QTableWidget(0,4);
        grid_->setObjectName("webEngineGrid");
        grid_->setHorizontalHeaderLabels({QStringLiteral("搜索引擎"),QStringLiteral("触发词"),QStringLiteral("网址"),QStringLiteral("操作")});
        grid_->verticalHeader()->hide();
        grid_->verticalHeader()->setDefaultSectionSize(36);
        grid_->setColumnWidth(0,104);
        grid_->setColumnWidth(1,65);
        grid_->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
        grid_->setColumnWidth(3,112);
        grid_->setShowGrid(false);
        grid_->setMinimumHeight(190);
        grid_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        grid_->setSelectionBehavior(QAbstractItemView::SelectRows);
        grid_->setSelectionMode(QAbstractItemView::SingleSelection);
        layout->addWidget(grid_);
        connect(grid_,&QTableWidget::currentCellChanged,this,[this] {updateMoves();});
        connect(up_,&QPushButton::clicked,this,[this] {moveEngine(-1);});
        connect(down_,&QPushButton::clicked,this,[this] {moveEngine(1);});
        for (int delta:{-1,1}) {
            auto* key=new QShortcut(QKeySequence(Qt::ALT | (delta<0 ? Qt::Key_Up : Qt::Key_Down)),grid_);
            key->setContext(Qt::WidgetWithChildrenShortcut);
            connect(key,&QShortcut::activated,this,[this,delta] {moveEngine(delta);});
        }
        connect(grid_,&QTableWidget::cellDoubleClicked,this,[this](int row,int){edit(row);});
        connect(add,&QPushButton::clicked,this,[this]{edit(-1);});
        connect(presets,&QPushButton::clicked,this,[this] {
            const auto choice=chooseEngine(this,entries);
            if (!choice) return;
            const auto& entry=*choice;
            for (int i=0;i<entries.size();++i) {
                if (entries.at(i).keyword.compare(entry.keyword,Qt::CaseInsensitive)==0) {
                    grid_->setCurrentCell(i,0);
                    grid_->scrollToItem(grid_->item(i,0));
                    return;
                }
            }
            entries.append(entry);
            refresh(static_cast<int>(entries.size())-1);
        });
    }

    QVector<WebEngine> entries;
    void refresh(int selected=0)
    {
        grid_->setRowCount(0);
        for (int row=0;row<entries.size();++row) {
            const auto& engine=entries.at(row);
            grid_->insertRow(row);
            grid_->setItem(row,0,new QTableWidgetItem(engine.name));
            grid_->setItem(row,1,new QTableWidgetItem(engine.keyword));
            grid_->setItem(row,2,new QTableWidgetItem(engine.pattern));
            grid_->item(row,2)->setToolTip(engine.pattern.toHtmlEscaped());
            auto* cell=new QWidget;
            auto* line=new QHBoxLayout(cell);
            line->setContentsMargins(0,0,0,0);
            line->setSpacing(0);
            auto* change=new QPushButton(QStringLiteral("编辑"));
            auto* remove=new QPushButton(QStringLiteral("删除"));
            change->setObjectName("webEngineEdit");
            remove->setObjectName("webEngineDelete");
            change->setAutoDefault(false);
            remove->setAutoDefault(false);
            change->setStyleSheet("color:#3269ee;border:none;padding:1px;");
            remove->setStyleSheet("color:#bd3636;border:none;padding:1px;");
            line->addWidget(change);
            line->addWidget(remove);
            grid_->setCellWidget(row,3,cell);
            connect(change,&QPushButton::clicked,this,[this,row]{edit(row);});
            connect(remove,&QPushButton::clicked,this,[this,row]{
                entries.removeAt(row);
                refresh(qMin(row,static_cast<int>(entries.size())-1));
            });
        }
        if (selected>=0 && selected<entries.size()) {
            grid_->setCurrentCell(selected,0);
            grid_->scrollToItem(grid_->item(selected,0));
        }
        updateMoves();
        findChild<QPushButton*>("webEngineAdd")->setEnabled(entries.size()<64);
        findChild<QPushButton*>("webEnginePresets")->setEnabled(entries.size()<64);
    }
private:
    QPushButton *up_, *down_;
    void updateMoves()
    {
        const int index=grid_->currentRow();
        up_->setEnabled(index>0);
        down_->setEnabled(index>=0 && index+1<entries.size());
    }
    void moveEngine(int delta)
    {
        const int index=grid_->currentRow();
        const int target=index+delta;
        if (index<0 || target<0 || target>=entries.size()) return;
        entries.move(index,target);
        refresh(target);
        grid_->setFocus();
    }
    void edit(int row)
    {
        WebEngine engine=row<0 ? WebEngine{} : entries.at(row);
        if (!editWebEngine(this,engine,entries,row)) return;
        if (row<0) {
            row=static_cast<int>(entries.size());
            entries.append(engine);
        } else entries[row]=engine;
        refresh(row);
    }
    QTableWidget* grid_;
};

bool configure(QWidget* owner,const SearchSource& source,SearchExtension& settings)
{
    QDialog dialog(owner);
    dialog.setObjectName("searchExtensionDialog");
    dialog.setStyleSheet(QStringLiteral(
        "QDialog#searchExtensionDialog{background:white;}"
        "QGroupBox{border:1px solid #d4deec;border-radius:4px;margin-top:10px;padding-top:12px;}"
        "QGroupBox::title{subcontrol-origin:margin;left:9px;padding:0px 5px;}"
        "QDoubleSpinBox,QSpinBox,QLineEdit{border:1px solid #cbd5e1;border-radius:5px;padding:5px 8px;}"
        "QTableWidget{border:1px solid #d4deec;background:white;}"
        "QTableWidget QLineEdit,QTableWidget QDoubleSpinBox,QTableWidget QPushButton{margin:3px;}"
        "QHeaderView::section{background:white;color:#25364d;font-weight:normal;border:0;border-bottom:1px solid #e6ebf2;}"
        "QPushButton#extensionSave{color:white;background:#3269ee;border:1px solid #3269ee;}"));
    dialog.setWindowTitle(source.title+QStringLiteral(" - 搜索插件设置"));
    const bool files=source.key=="files";
    const bool operations=source.key=="defaultOperations";
    const bool web=source.key=="web";
    const bool bookmarks=source.key=="bookmarks";
    const bool snippets=source.key=="snippets";
    const bool everything=source.key=="everything";
    const bool history=source.key=="browserHistory";
    const bool browser=source.key=="browserTabs" || history;
    const bool lookup=source.key=="documents" || source.key=="dictionary";
    const bool grouped=bookmarks || everything || browser || lookup;
    const bool hasConditions=files || snippets || everything || history;
    const auto available=owner->screen()->availableGeometry();
    dialog.resize(qMin(grouped ? 590 : 610,available.width()-36),qMin(history ? 725 : (browser || lookup) ? 526 : everything ? 906 : files ? 860 : web ? 780 : snippets ? 750 : bookmarks ? 643 : 680,available.height()-80));
    auto* outer=new QVBoxLayout(&dialog);
    auto* contents=new QWidget;
    if (hasConditions || operations || web || bookmarks || browser || lookup) {
        auto* scroll=new QScrollArea;
        scroll->setObjectName("extensionScroll");
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidget(contents);
        scroll->setStyleSheet("QScrollArea#extensionScroll,QWidget#extensionContent{background:white;}");
        contents->setObjectName("extensionContent");
        outer->addWidget(scroll,1);
    } else outer->addWidget(contents,1);
    auto* layout=new QVBoxLayout(contents);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(10);
    QGroupBox* group=grouped ? new ExtensionGlobalGroup : new QGroupBox;
    group->setTitle(QStringLiteral("包含在全局搜索中"));
    if (grouped) {
        outer->setContentsMargins(16,12,16,13);
        layout->setContentsMargins(1,2,1,0);
        layout->setSpacing(12);
        dialog.setStyleSheet(dialog.styleSheet()+QStringLiteral(
            "QGroupBox#extensionGlobal::indicator{width:32px;height:19px;border:0;background:transparent;}"
            "QCheckBox#extensionReadBookmarks::indicator{width:16px;height:16px;border:0;background:transparent;}"
            "QDoubleSpinBox:disabled,QSpinBox:disabled{color:#96a4b5;border-color:#e4e9ef;}"
            "QDoubleSpinBox::up-button,QSpinBox::up-button{border:0;subcontrol-origin:border;subcontrol-position:top right;width:22px;background:transparent;}"
            "QDoubleSpinBox::down-button,QSpinBox::down-button{border:0;subcontrol-origin:border;subcontrol-position:bottom right;width:22px;background:transparent;}"
            "QDoubleSpinBox::up-arrow,QSpinBox::up-arrow,QDoubleSpinBox::down-arrow,QSpinBox::down-arrow{width:0;height:0;}"
            "QHeaderView{background:white;}"
            "QTableWidget#extensionTriggers{border:0;border-radius:0;}"
            "QHeaderView::section{background:#fafafa;border:1px solid #eceff3;padding:2px;}"
            "QPlainTextEdit#extensionBookmarkBrowsers{border:1px solid #cbd5e1;border-radius:4px;padding:3px 5px;}"
            "QPushButton{border-radius:4px;padding:5px 10px;}"));
    }
    group->setObjectName("extensionGlobal");
    group->setCheckable(true);
    auto* form=new QFormLayout(group);
    auto* weight=weightBox(settings.priority,grouped);
    weight->setObjectName("extensionPriority");
    QSpinBox* minimum=grouped ? new ExtensionNumber<QSpinBox> : new QSpinBox;
    minimum->setObjectName("extensionMinimum");
    minimum->setRange(0,64);
    auto* condition=new QLineEdit;
    condition->setObjectName("extensionCondition");
    condition->setPlaceholderText(QStringLiteral("可留空，如 ext:docx;pdf"));
    auto addNumber=[&](const QString& label,QWidget* box,const QString& description) {
        auto* line=new QHBoxLayout;
        if (everything) line->setSpacing(10);
        box->setFixedWidth(everything ? 70 : 96);
        line->addWidget(box);
        auto* tip=new QLabel(description);
        tip->setStyleSheet(everything ? "QLabel{color:#708097;font-size:12px;}QLabel:disabled{color:#a4a9b1;}" :
                                        "color:#708097;font-size:12px;");
        tip->setWordWrap(true);
        line->addWidget(tip,1);
        form->addRow(label,line);
    };
    addNumber(QStringLiteral("排序优先级"),weight,QStringLiteral("1.00 为标准值，数值越大排序越靠前。"));
    addNumber(QStringLiteral("最少字符数"),minimum,QStringLiteral("输入达到此长度后才参与全局搜索。"));
    if (everything) {
        form->setHorizontalSpacing(18);
        auto* line=new QHBoxLayout;
        line->setSpacing(10);
        condition->setFixedWidth(150);
        condition->setPlaceholderText({});
        auto* tip=new QLabel(QStringLiteral("全局搜索时的条件参数。"));
        tip->setStyleSheet("color:#96a4b5;font-size:12px;");
        tip->setWordWrap(true);
        line->addWidget(condition);
        line->addWidget(tip,1);
        form->addRow(QStringLiteral("条件参数"),line);
        dialog.setStyleSheet(dialog.styleSheet()+QStringLiteral(
            "QRadioButton{spacing:6px;margin-left:8px;}"
            "QRadioButton::indicator{width:14px;height:14px;border:1px solid #c2cddc;border-radius:8px;background:white;}"
            "QRadioButton::indicator:checked{width:8px;height:8px;border:4px solid #3269ee;}"
            "QRadioButton:focus{color:#244998;}"
            "QGroupBox#extensionGlobal QLabel:disabled{color:#a4a9b1;}"
            "QPlainTextEdit#everythingExclusions{border:1px solid #9ca3af;border-radius:4px;padding:1px 4px;}"
            "QPushButton#extensionRemove{margin:3px 5px;padding:2px;}"));
    } else {
        form->addRow(QStringLiteral("条件参数"),condition);
        form->setRowVisible(condition,hasConditions);
    }
    if (history) condition->setPlaceholderText(QStringLiteral("留空使用最近 4 天，或填写 full maxdays:10"));
    if (snippets) condition->setPlaceholderText(QStringLiteral("文件名关键词:匹配方式，如 C#:1"));
    layout->addWidget(group);
    QCheckBox* indexPath=nullptr;
    QPlainTextEdit* folders=nullptr;
    if (source.key=="programs") {
        auto* programs=new QGroupBox(QStringLiteral("Windows 应用程序"));
        auto* rows=new QVBoxLayout(programs);
        indexPath=new QCheckBox(QStringLiteral("索引 PATH 环境变量中的路径"));
        indexPath->setObjectName("extensionIndexPath");
        rows->addWidget(indexPath);
        auto* label=new QLabel(QStringLiteral("绿色软件文件夹    每行填写 目录路径|扫描深度，0 表示仅当前目录。"));
        label->setWordWrap(true);
        rows->addWidget(label);
        folders=new QPlainTextEdit;
        folders->setObjectName("extensionProgramFolders");
        folders->setAccessibleName(QStringLiteral("绿色软件文件夹"));
        folders->setPlaceholderText(QStringLiteral("D:\\Tools|2\nE:\\Portable|0"));
        folders->setTabChangesFocus(true);
        folders->setFixedHeight(86);
        rows->addWidget(folders);
        layout->addWidget(programs);
    }
    auto* info=new QLabel(QStringLiteral("触发词    ⎵ 表示空格。同一触发词可以启用多个扩展，优先级越大，排名越靠前。"));
    info->setWordWrap(true);
    auto* triggerLayout=layout;
    if (grouped) {
        auto* triggers=new QGroupBox(QStringLiteral("触发词"));
        triggers->setObjectName(lookup ? "lookupTriggerGroup" : everything ? "everythingTriggerGroup" : browser ? "browserTriggerGroup" : "bookmarkTriggerGroup");
        triggerLayout=new QVBoxLayout(triggers);
        triggerLayout->setSpacing(5);
        info->setText((everything || browser || lookup) ? QStringLiteral("搜索框中输入触发词+关键词即可得到本扩展的搜索结果。⎵ 表示空格。") :
                                  QStringLiteral("在搜索框输入触发词和关键词即可搜索书签。⎵ 表示空格。"));
        info->setStyleSheet("color:#708097;font-size:12px;");
        layout->addWidget(triggers);
    }
    triggerLayout->addWidget(info);
    auto* table=new QTableWidget(0,4);
    table->setObjectName("extensionTriggers");
    table->setHorizontalHeaderLabels({QStringLiteral("触发词"),QStringLiteral("条件参数"),QStringLiteral("排序优先级"),QStringLiteral("操作")});
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(36);
    table->horizontalHeader()->setSectionResizeMode(0,hasConditions ? QHeaderView::Interactive : QHeaderView::Stretch);
    table->setColumnWidth(0,118);
    table->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Stretch);
    table->setColumnHidden(1,!hasConditions);
    table->setColumnWidth(2,110);
    table->setColumnWidth(3,76);
    table->setSelectionMode(QAbstractItemView::NoSelection);
    table->setShowGrid(false);
    table->setMinimumHeight(files ? 144 : 100);
    if (snippets || web || bookmarks) table->setMaximumHeight(123);
    if (bookmarks || browser || lookup) {
        table->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Interactive);
        table->setColumnWidth(0,132);
        table->setColumnWidth(2,108);
        table->setColumnWidth(3,70);
        table->horizontalHeader()->setFixedHeight(23);
        table->setFixedHeight(history ? 134 : 100);
        if (history) {
            table->setColumnWidth(0,110);
            table->setColumnWidth(2,94);
        }
    }
    if (everything) {
        table->setColumnWidth(0,120);
        table->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Interactive);
        table->setColumnWidth(1,180);
        table->setColumnWidth(2,90);
        table->setColumnWidth(3,60);
        table->horizontalHeader()->setFixedHeight(21);
        table->verticalHeader()->setDefaultSectionSize(34);
        table->setFixedHeight(262);
    }
    triggerLayout->addWidget(table,1);
    auto* error=new QLabel;
    auto addRow=[&](const SearchTrigger& rule) {
        const auto row=table->rowCount();
        table->insertRow(row);
        auto* prefix=new QLineEdit(visibleTrigger(rule.prefix));
        prefix->setObjectName("extensionPrefix");
        QObject::connect(prefix,&QLineEdit::textEdited,prefix,[prefix](const QString& text) {
            if (!text.contains(' ')) return;
            const auto pos=prefix->cursorPosition();
            prefix->setText(visibleTrigger(text));
            prefix->setCursorPosition(pos);
        });
        table->setCellWidget(row,0,prefix);
        auto* filter=new QLineEdit(rule.condition);
        table->setCellWidget(row,1,filter);
        if (history) QObject::connect(filter,&QLineEdit::textChanged,error,&QLabel::clear);
        table->setCellWidget(row,2,weightBox(rule.priority,grouped));
        auto* remove=new QPushButton(QStringLiteral("删除"));
        remove->setObjectName("extensionRemove");
        remove->setAutoDefault(false);
        remove->setStyleSheet("color:#bd3636;");
        table->setCellWidget(row,3,remove);
        QObject::connect(remove,&QPushButton::clicked,table,[table,remove] {
            for (int i=0;i<table->rowCount();++i)
                if (table->cellWidget(i,3)==remove) {table->removeRow(i);break;}
        });
    };
    auto* add=new QPushButton(QStringLiteral("添加触发词"));
    add->setObjectName("extensionAdd");
    add->setAutoDefault(false);
    triggerLayout->addWidget(add,0,Qt::AlignLeft);
    if (lookup) {
        auto* help=new QLabel(source.key=="documents" ?
            QStringLiteral("在本机按标题、分类、页面标识和全拼与首字母混输检索 Quicker 手册目录。按 Enter 在浏览器打开原文。") :
            QStringLiteral("使用本地 ECDICT 词库查英文单词和短语。优先显示完全匹配的单词。按 Enter 复制中文释义。"));
        help->setWordWrap(true);
        help->setObjectName("lookupHelp");
        help->setStyleSheet("color:#62748c;font-size:12px;");
        layout->addWidget(help);
        layout->addStretch();
    }
    QPlainTextEdit* historyExclusions=nullptr;
    if (history) {
        auto* sample=new QLabel(QStringLiteral("留空时模糊匹配最近 4 天内最多 1000 条记录。full maxdays:10 使用浏览器文本搜索查找最近 10 天的记录。"));
        sample->setWordWrap(true);
        sample->setStyleSheet("color:#708097;font-size:12px;");
        triggerLayout->addWidget(sample);
        auto* options=new QGroupBox(QStringLiteral("扩展设置"));
        options->setObjectName("historyOptions");
        auto* rows=new QVBoxLayout(options);
        auto* title=new QLabel(QStringLiteral("域名黑名单"));
        historyExclusions=new QPlainTextEdit;
        historyExclusions->setObjectName("extensionHistoryExclusions");
        historyExclusions->setAccessibleName(title->text());
        historyExclusions->setFixedHeight(68);
        historyExclusions->setTabChangesFocus(true);
        historyExclusions->setStyleSheet("QPlainTextEdit{border:1px solid #cbd5e1;border-radius:5px;padding:3px 5px;}"
                                         "QPlainTextEdit:focus{border-color:#3269ee;}");
        title->setBuddy(historyExclusions);
        rows->addWidget(title);
        rows->addWidget(historyExclusions);
        auto* tip=new QLabel(QStringLiteral("从历史结果中排除域名。每行一条，只需输入域名的一部分，如 sina。"));
        tip->setWordWrap(true);
        tip->setStyleSheet("color:#708097;font-size:12px;");
        rows->addWidget(tip);
        layout->addWidget(options);
    }
    if (browser) {
        auto* help=new QLabel(source.key=="browserTabs" ?
            QStringLiteral("连接 ActionPanel 浏览器扩展后，可搜索 Chrome 和 Edge 的标签页。按 Enter 切换到原标签页。") :
            QStringLiteral("连接 ActionPanel 浏览器扩展并在扩展弹窗中开启历史记录权限。按 Enter 打开访问过的网址。"));
        help->setWordWrap(true);
        help->setStyleSheet("color:#708097;font-size:12px;");
        layout->addWidget(help);
        layout->addStretch();
    }
    QPlainTextEdit* excludedPaths=nullptr;
    QRadioButton* byName=nullptr;
    QRadioButton* newest=nullptr;
    if (everything) {
        auto* help=new QLabel(QStringLiteral(
            "条件参数会原样插入到搜索内容前。例如，ext:docx;doc;xlsx;xls 只搜索 Word 和 Excel 文件。\n"
            "folder: 只搜索文件夹。_current_ 限定到呼出搜索框前的资源管理器目录。"));
        help->setStyleSheet("color:#708097;font-size:12px;");
        help->setWordWrap(true);
        layout->addWidget(help);
        auto* box=new QGroupBox(QStringLiteral("扩展设置"));
        auto* rows=new QVBoxLayout(box);
        rows->setSpacing(5);
        auto* label=new QLabel(QStringLiteral("排除的文件夹名称"));
        excludedPaths=new QPlainTextEdit;
        excludedPaths->setObjectName("everythingExclusions");
        excludedPaths->setAccessibleName(label->text());
        excludedPaths->setFixedHeight(68);
        excludedPaths->setTabChangesFocus(true);
        label->setBuddy(excludedPaths);
        rows->addWidget(label);
        rows->addWidget(excludedPaths);
        auto* hint=new QLabel(QStringLiteral("填写需要排除的路径或路径的一部分，每行一个。"));
        hint->setStyleSheet("color:#708097;font-size:12px;");
        rows->addWidget(hint);
        rows->addSpacing(5);
        rows->addWidget(new QLabel(QStringLiteral("结果排序方式")));
        byName=new QRadioButton(QStringLiteral("按文件名正序"));
        newest=new QRadioButton(QStringLiteral("按最后修改时间倒序"));
        byName->setObjectName("everythingByName");
        newest->setObjectName("everythingNewest");
        rows->addWidget(byName);
        rows->addWidget(newest);
        layout->addWidget(box);
    }
    if (files) {
        auto* hint=new QLabel(QStringLiteral("folder 仅目录，file 仅文件，ext:docx;pdf 指定类型。前面加 pinyin 和空格可匹配全拼与首字母混输。"));
        hint->setWordWrap(true);
        layout->addWidget(hint);
    }
    error->setTextFormat(Qt::PlainText);
    auto* engines=web ? new EngineList : nullptr;
    if (engines) layout->addWidget(engines,2);
    QCheckBox* readBookmarks=nullptr;
    QPlainTextEdit* browsers=nullptr;
    if (bookmarks) {
        auto* box=new QGroupBox(QStringLiteral("扩展设置"));
        auto* rows=new QVBoxLayout(box);
        rows->setSpacing(5);
        readBookmarks=new BookmarkCheck(QStringLiteral("未连接浏览器扩展时，尝试读取 Bookmarks 文件"));
        readBookmarks->setObjectName("extensionReadBookmarks");
        rows->addWidget(readBookmarks);
        auto* label=new QLabel(QStringLiteral("包含的浏览器"));
        browsers=new QPlainTextEdit;
        browsers->setObjectName("extensionBookmarkBrowsers");
        browsers->setAccessibleName(label->text());
        browsers->setTabChangesFocus(true);
        browsers->setFixedHeight(72);
        browsers->setPlaceholderText(QStringLiteral("chrome\n#msedge\nvivaldi:%LOCALAPPDATA%\\Vivaldi\\User Data\\Default\\Bookmarks"));
        label->setBuddy(browsers);
        rows->addWidget(label);
        rows->addWidget(browsers);
        auto* hint=new QLabel(QStringLiteral(
            "每行填写一个进程名，省略 .exe。# 开头的行不生效。留空不搜索书签。\n"
            "已内置 chrome、msedge、brave、vivaldi 和 360chromex 的默认路径。\n"
            "指定文件可填写 进程名:完整路径，如 chrome:%LOCALAPPDATA%\\Google\\Chrome\\User Data\\Profile 1\\Bookmarks。已授权的扩展优先，断开或查询失败时按开关使用本地文件。"));
        hint->setWordWrap(true);
        hint->setStyleSheet("font-size:12px;color:#68778c;");
        rows->addWidget(hint);
        rows->addStretch();
        layout->addWidget(box,1);
    }
    QTableWidget* paths=nullptr;
    const auto addPath=[&](const QString& value) {
        const int row=paths->rowCount();
        paths->insertRow(row);
        auto* field=new QLineEdit(value);
        field->setObjectName("extensionSnippetFile");
        field->setAccessibleName(QStringLiteral("文本数据文件"));
        field->setPlaceholderText(QStringLiteral("填写本地 .txt 或 .tsv 文件路径"));
        paths->setCellWidget(row,0,field);
        auto* browse=new QPushButton(QStringLiteral("浏览…"));
        browse->setObjectName("extensionBrowseSnippets");
        browse->setAutoDefault(false);
        paths->setCellWidget(row,1,browse);
        QObject::connect(browse,&QPushButton::clicked,&dialog,[&dialog,field] {
            const auto selected=QFileDialog::getOpenFileName(&dialog,QStringLiteral("选择文本数据文件"),
                field->text(),QStringLiteral("文本文件 (*.txt *.tsv)"));
            if (!selected.isEmpty()) field->setText(QDir::toNativeSeparators(selected));
        });
        auto* edit=new QPushButton(QStringLiteral("编辑"));
        edit->setObjectName("extensionEditSnippet");
        edit->setAutoDefault(false);
        paths->setCellWidget(row,3,edit);
        QObject::connect(edit,&QPushButton::clicked,&dialog,[&dialog,error,field] {
            const auto path=field->text().trimmed();
            if (path.isEmpty()) { error->setText(QStringLiteral("请先选择文件。")); return; }
            QString problem;
            editSnippetFile(&dialog,path,false,problem);
            error->setText(problem);
        });
        auto* remove=new QPushButton(QStringLiteral("移除"));
        remove->setAutoDefault(false);
        remove->setObjectName("extensionRemoveSnippet");
        remove->setToolTip(QStringLiteral("仅从搜索列表中移除，保留磁盘文件"));
        remove->setStyleSheet("color:#bd3636;");
        paths->setCellWidget(row,2,remove);
        QObject::connect(remove,&QPushButton::clicked,paths,[paths,remove,field] {
            if (paths->rowCount()==1) { field->clear(); return; }
            for (int i=0;i<paths->rowCount();++i)
                if (paths->cellWidget(i,2)==remove) { paths->removeRow(i); break; }
        });
    };
    if (snippets) {
        auto* box=new QGroupBox(QStringLiteral("文本数据文件"));
        auto* rows=new QVBoxLayout(box);
        paths=new QTableWidget(0,4);
        paths->horizontalHeader()->moveSection(3,2);
        paths->setObjectName("extensionSnippetFiles");
        paths->verticalHeader()->hide();
        paths->horizontalHeader()->hide();
        paths->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
        paths->verticalHeader()->setDefaultSectionSize(38);
        paths->setColumnWidth(1,76);
        paths->setColumnWidth(2,68);
        paths->setColumnWidth(3,68);
        paths->setSelectionMode(QAbstractItemView::NoSelection);
        paths->setShowGrid(false);
        paths->setFixedHeight(82);
        auto* actions=new QHBoxLayout;
        auto* existing=new QPushButton(QStringLiteral("添加已有文件"));
        auto* create=new QPushButton(QStringLiteral("创建新文件"));
        auto* addFile=new QPushButton(QStringLiteral("添加路径"));
        existing->setObjectName("extensionExistingSnippet");
        create->setObjectName("extensionCreateSnippet");
        addFile->setObjectName("extensionAddSnippet");
        for (auto* button:{existing,create,addFile}) {
            button->setAutoDefault(false);
            actions->addWidget(button);
        }
        actions->addStretch();
        rows->addLayout(actions);
        rows->addWidget(paths);
        const auto insertPath=[&,paths,error](const QString& value) {
            if (!value.isEmpty()) {
                for (int i=0;i<paths->rowCount();++i) {
                    auto* field=static_cast<QLineEdit*>(paths->cellWidget(i,0));
                    if (field->text().trimmed().isEmpty()) {
                        field->setText(value);
                        field->setFocus();
                        return;
                    }
                }
            }
            if (paths->rowCount()>=16) {
                error->setText(QStringLiteral("最多添加 16 个文件。"));
                return;
            }
            addPath(value);
            paths->scrollToBottom();
            paths->cellWidget(paths->rowCount()-1,0)->setFocus();
        };
        QObject::connect(addFile,&QPushButton::clicked,&dialog,[insertPath] {insertPath({});});
        QObject::connect(existing,&QPushButton::clicked,&dialog,[&dialog,insertPath,error] {
            const auto selected=QFileDialog::getOpenFileNames(&dialog,QStringLiteral("添加已有文件"),{},
                QStringLiteral("文本文件 (*.txt *.tsv)"));
            error->clear();
            for (const auto& path:selected) insertPath(QDir::toNativeSeparators(path));
        });
        QObject::connect(create,&QPushButton::clicked,&dialog,[&dialog,paths,insertPath,error] {
            int count=0;
            for (int i=0;i<paths->rowCount();++i)
                if (!static_cast<QLineEdit*>(paths->cellWidget(i,0))->text().trimmed().isEmpty()) ++count;
            if (count>=16) { error->setText(QStringLiteral("最多添加 16 个文件。")); return; }
            QFileDialog choose(&dialog,QStringLiteral("创建常用文本文件"));
            choose.setAcceptMode(QFileDialog::AcceptSave);
            choose.setNameFilter(QStringLiteral("文本文件 (*.txt *.tsv)"));
            choose.setDefaultSuffix("txt");
            choose.setOption(QFileDialog::DontConfirmOverwrite);
            if (choose.exec()!=QDialog::Accepted || choose.selectedFiles().isEmpty()) return;
            const auto path=QDir::toNativeSeparators(choose.selectedFiles().first());
            QString problem;
            if (editSnippetFile(&dialog,path,true,problem)) insertPath(path);
            error->setText(problem);
        });
        auto* hint=new QLabel(QStringLiteral("最多 16 个 UTF-8 文件，每个最多 2 MiB，合计 1 万条。每行填写纯文本、Tab 分隔的标题和正文，或 标题|说明|格式|正文。格式留空表示原文，E 表示 URL 编码。"));
        hint->setWordWrap(true);
        hint->setStyleSheet("color:#60728a;font-size:12px;");
        rows->addWidget(hint);
        info->setText(QStringLiteral("触发词中 ⎵ 表示空格。条件填写 文件名关键词:匹配方式，如 C#:1。0 支持分词和全拼与首字母混输，1 只匹配连续原文，留空搜索全部文件。"));
        layout->addWidget(box);
    }
    QCheckBox* runCommand=nullptr;
    QCheckBox* openWebsite=nullptr;
    QPlainTextEdit* extraCommands=nullptr;
    if (operations) {
        info->setText(QStringLiteral("默认操作只参与全局搜索，无需触发词。无匹配时的首项由「默认处理」单独设置。"));
        table->hide();
        add->hide();
        auto* options=new QGroupBox(QStringLiteral("扩展设置"));
        auto* rows=new QVBoxLayout(options);
        rows->addWidget(new QLabel(QStringLiteral("内置命令")));
        runCommand=new QCheckBox(QStringLiteral("作为命令运行"));
        runCommand->setObjectName("extensionRunCommand");
        openWebsite=new QCheckBox(QStringLiteral("作为网址打开"));
        openWebsite->setObjectName("extensionOpenWebsite");
        rows->addWidget(runCommand);
        rows->addWidget(openWebsite);
        rows->addSpacing(8);
        auto* label=new QLabel(QStringLiteral("附加命令"));
        rows->addWidget(label);
        extraCommands=new QPlainTextEdit;
        extraCommands->setObjectName("extensionExtraCommands");
        extraCommands->setAccessibleName(label->text());
        label->setBuddy(extraCommands);
        extraCommands->setTabChangesFocus(true);
        extraCommands->setMinimumHeight(105);
        extraCommands->setPlaceholderText(QStringLiteral("[fa:search]百度搜索 %s|https://www.baidu.com/s?wd=%[s]"));
        rows->addWidget(extraCommands,1);
        auto* tip=new QLabel(QStringLiteral("每行一条，格式为 [图标]标题|命令模板。图标可省略，最多 32 行。\n%s 表示输入原文，%[s] 表示 URL 编码后的内容。"));
        tip->setStyleSheet("color:#60728a;font-size:12px;");
        tip->setWordWrap(true);
        rows->addWidget(tip);
        layout->addWidget(options,1);
    }
    QPlainTextEdit* roots=nullptr;
    QPlainTextEdit* exclusions=nullptr;
    QLineEdit* types=nullptr;
    QCheckBox* includeFolders=nullptr;
    if (files) {
        auto* options=new QGroupBox(QStringLiteral("扩展设置"));
        auto* grid=new QGridLayout(options);
        grid->setHorizontalSpacing(12);
        const auto field=[&](const QString& name,const QString& title,const QString& tip,int column) {
            auto* editor=new QPlainTextEdit;
            editor->setObjectName(name);
            editor->setAccessibleName(title);
            editor->setTabChangesFocus(true);
            editor->setFixedHeight(72);
            auto* label=new QLabel(title);
            label->setBuddy(editor);
            auto* description=new QLabel(tip);
            description->setWordWrap(true);
            description->setStyleSheet("font-size:12px;color:#708097;");
            grid->addWidget(label,0,column);
            grid->addWidget(editor,1,column);
            grid->addWidget(description,2,column,Qt::AlignTop);
            grid->setColumnStretch(column,1);
            return editor;
        };
        roots=field("extensionIndexFolders",QStringLiteral("索引目录"),
                    QStringLiteral("每行一个完整路径。留空沿用桌面、文档、下载和开始菜单。"),0);
        roots->setPlaceholderText(QStringLiteral("D:\\Work\nE:\\CloudStation"));
        exclusions=field("extensionExcludedFolders",QStringLiteral("排除的文件夹名称"),
                         QStringLiteral("跳过这些目录和子目录，用分号或换行分隔。"),1);
        auto* entries=new QGroupBox(QStringLiteral("索引的条目"));
        auto* fields=new QVBoxLayout(entries);
        includeFolders=new QCheckBox(QStringLiteral("文件夹"));
        includeFolders->setObjectName("extensionIncludeFolders");
        fields->addWidget(includeFolders);
        fields->addWidget(new QLabel(QStringLiteral("指定扩展名的文件")));
        types=new QLineEdit;
        types->setObjectName("extensionFileTypes");
        types->setAccessibleName(QStringLiteral("指定扩展名的文件"));
        types->setPlaceholderText(QStringLiteral(".docx;.xlsx;.pdf"));
        fields->addWidget(types);
        auto* tip=new QLabel(QStringLiteral("扩展名用半角分号分隔。输入 * 收录全部文件，留空仅收录文件夹。"));
        tip->setWordWrap(true);
        tip->setStyleSheet("font-size:12px;color:#708097;");
        fields->addWidget(tip);
        grid->addWidget(entries,3,0,1,2);
        layout->addWidget(options);
    }
    error->setObjectName("extensionError");
    error->setStyleSheet("color:#bd3636;");
    error->setWordWrap(true);
    outer->addWidget(error);
    auto* buttons=new QHBoxLayout;
    auto* reset=new QPushButton(QStringLiteral("恢复默认值(&R)"));
    auto* save=new QPushButton(QStringLiteral("保存(&S)"));
    auto* cancel=new QPushButton(QStringLiteral("取消(&C)"));
    reset->setObjectName("extensionReset");
    save->setObjectName("extensionSave");
    cancel->setObjectName("extensionCancel");
    save->setProperty("accentRole","primary");
    save->setDefault(true);
    buttons->addWidget(reset);
    buttons->addStretch();
    buttons->addWidget(save);
    buttons->addWidget(cancel);
    outer->addLayout(buttons);
    bool enabled=settings.enabled;
    const auto populate=[&](const SearchExtension& config) {
        if (history) historyExclusions->setPlainText(config.historyExclusions);
        if (bookmarks) {
            readBookmarks->setChecked(config.readBookmarkFiles);
            browsers->setPlainText(config.bookmarkBrowsers);
        }
        if (everything) {
            excludedPaths->setPlainText(config.everythingExclusions);
            (config.everythingNewest ? newest : byName)->setChecked(true);
        }
        enabled=config.enabled;
        group->setChecked(config.global);
        weight->setValue(config.priority/100.0);
        minimum->setValue(config.minimum);
        condition->setText(config.condition);
        if (engines) {
            engines->entries=config.engines;
            engines->refresh();
        }
        if (operations) {
            runCommand->setChecked(config.runCommand);
            openWebsite->setChecked(config.openWebsite);
            extraCommands->setPlainText(config.extraCommands);
        }
        if (paths) {
            // Keep the first editor alive when restoring the default empty list.
            if (!paths->rowCount()) addPath({});
            paths->setRowCount(1);
            static_cast<QLineEdit*>(paths->cellWidget(0,0))->setText(config.snippetFile);
            for (const auto& path:config.additionalSnippetFiles) addPath(path);
        }
        if (indexPath) {
            indexPath->setChecked(config.indexPath);
            folders->setPlainText(config.programFolders);
        }
        if (files) {
            roots->setPlainText(config.indexFolders);
            exclusions->setPlainText(config.excludedFolders);
            types->setText(config.fileTypes);
            includeFolders->setChecked(config.includeFolders);
        }
        table->setRowCount(0);
        for (const auto& rule:config.triggers) addRow(rule);
        error->clear();
    };
    if (history) {
        QObject::connect(condition,&QLineEdit::textChanged,error,&QLabel::clear);
        QObject::connect(historyExclusions,&QPlainTextEdit::textChanged,error,&QLabel::clear);
    }
    populate(settings);
    QObject::connect(add,&QPushButton::clicked,&dialog,[&] {
        if (table->rowCount()>=32) {error->setText(QStringLiteral("触发词最多 32 个。"));return;}
        addRow({});
        table->scrollToBottom();
        table->cellWidget(table->rowCount()-1,0)->setFocus();
    });
    QObject::connect(reset,&QPushButton::clicked,&dialog,[&] {populate(source.defaults);});
    QObject::connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    QObject::connect(save,&QPushButton::clicked,&dialog,[&] {
        SearchExtension next{enabled,group->isChecked(),qRound(weight->value()*100),minimum->value(),condition->text().trimmed()};
        for (int i=0;i<table->rowCount();++i) {
            const auto prefix=static_cast<QLineEdit*>(table->cellWidget(i,0))->text().replace(QChar(0x23B5),' ');
            const auto filter=static_cast<QLineEdit*>(table->cellWidget(i,1))->text().trimmed();
            const int priority=qRound(static_cast<QDoubleSpinBox*>(table->cellWidget(i,2))->value()*100);
            next.triggers.append({prefix,filter,priority});
        }
        if (indexPath) {
            next.indexPath=indexPath->isChecked();
            next.programFolders=folders->toPlainText().trimmed();
        }
        if (files) {
            next.indexFolders=roots->toPlainText().trimmed();
            next.excludedFolders=exclusions->toPlainText().trimmed();
            next.includeFolders=includeFolders->isChecked();
            next.fileTypes=types->text().trimmed();
        }
        if (everything) {
            next.everythingExclusions=excludedPaths->toPlainText().trimmed();
            next.everythingNewest=newest->isChecked();
        }
        if (history) next.historyExclusions=historyExclusions->toPlainText().trimmed();
        if (bookmarks) {
            next.readBookmarkFiles=readBookmarks->isChecked();
            next.bookmarkBrowsers=browsers->toPlainText();
        }
        if (engines) next.engines=engines->entries;
        if (operations) {
            next.runCommand=runCommand->isChecked();
            next.openWebsite=openWebsite->isChecked();
            next.extraCommands=extraCommands->toPlainText().trimmed();
        }
        if (paths) {
            for (int i=0;i<paths->rowCount();++i) {
                const auto path=static_cast<QLineEdit*>(paths->cellWidget(i,0))->text().trimmed();
                if (path.isEmpty()) continue;
                if (next.snippetFile.isEmpty()) next.snippetFile=path;
                else next.additionalSnippetFiles.append(path);
            }
        }
        QString problem;
        if (!validSearchExtension(source.key,next,problem)) {error->setText(problem);return;}
        settings=next;
        dialog.accept();
    });
    return dialog.exec()==QDialog::Accepted;
}
} // namespace

SearchExtensionEditor::SearchExtensionEditor(QWidget* parent):QWidget(parent)
{
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    for (const auto& source:searchSources()) {
        auto* row=new QWidget;
        row->setObjectName("extensionRow");
        row->setStyleSheet("QWidget#extensionRow{background:white;border-bottom:1px solid #e4eaf2;}");
        auto* line=new QHBoxLayout(row);
        line->setContentsMargins(12,6,6,6);
        line->setSpacing(9);
        auto* icon=new QLabel;
        icon->setObjectName("extensionIcon_"+source.key);
        icon->setFixedSize(24,24);
        icon->setPixmap(sourceIcon(source.key));
        icon->setAlignment(Qt::AlignCenter);
        line->addWidget(icon);
        auto* names=new QVBoxLayout;
        names->setSpacing(2);
        auto* top=new QHBoxLayout;
        top->setSpacing(9);
        auto* title=new PluginText(source.title,"#1c293a",true);
        title->setObjectName("extensionTitle_"+source.key);
        title->setToolTip(source.title);
        top->addWidget(title);
        auto* global=new QLabel(QStringLiteral("全局"));
        global->setObjectName("extensionGlobal_"+source.key);
        global->setStyleSheet("color:#237be0;font-size:12px;");
        top->addWidget(global);
        auto* weight=new QLabel;
        weight->setObjectName("extensionWeight_"+source.key);
        weight->setStyleSheet("color:#788493;font-size:12px;");
        top->addWidget(weight);
        auto* summary=new PluginText({},"#d84216");
        summary->setMinimumWidth(32);
        summary->setObjectName("extensionTriggers_"+source.key);
        summaries_.insert(source.key,summary);
        top->addWidget(summary,1);
        names->addLayout(top);
        auto* info=new PluginText(source.description,"#727e8e");
        info->setObjectName("extensionDescription_"+source.key);
        info->setToolTip(source.description);
        names->addWidget(info);
        line->addLayout(names,1);
        auto* toggle=new SearchSwitch;
        toggle->setAccessibleName(QStringLiteral("启用")+source.title);
        toggle->setObjectName("extensionEnabled_"+source.key);
        toggles_.insert(source.key,toggle);
        auto* edit=new QPushButton(QStringLiteral("…"));
        edit->setObjectName("extensionEdit_"+source.key);
        edit->setToolTip(source.title+QStringLiteral("设置"));
        edit->setAccessibleName(edit->toolTip());
        edit->setFixedWidth(38);
        edit->setStyleSheet("QPushButton{color:#5c687b;border:none;background:transparent;font-weight:bold;}"
                            "QPushButton:hover{background:#eaf1fc;}");
        edit->setAutoDefault(false);
        line->addWidget(toggle);
        line->addWidget(edit);
        layout->addWidget(row);
        connect(toggle,&QCheckBox::toggled,this,[this,source](bool enabled){
            settings_[source.key].enabled=enabled;
            refresh(source);
        });
        connect(edit,&QPushButton::clicked,this,[this,source] {
            auto current=settings_.value(source.key);
            if (!configure(this,source,current)) return;
            settings_[source.key]=current;
            refresh(source);
        });
        refresh(source);
    }
    auto* reset=new QPushButton(QStringLiteral("还原默认设置"));
    reset->setObjectName("extensionResetAll");
    reset->setAutoDefault(false);
    reset->setToolTip(QStringLiteral("还原所有搜索插件，不改变动作直达词和基础设置"));
    layout->addSpacing(6);
    layout->addWidget(reset,0,Qt::AlignLeft);
    connect(reset,&QPushButton::clicked,this,[this] {
        QMessageBox dialog(QMessageBox::Question,QStringLiteral("还原搜索插件"),
            QStringLiteral("还原所有搜索插件的默认设置？\n自定义触发词、权重、搜索引擎和文件路径等设置将被替换，原文件不受影响。"),
            QMessageBox::NoButton,this);
        dialog.setObjectName("extensionResetConfirm");
        auto* restore=dialog.addButton(QStringLiteral("还原默认设置"),QMessageBox::AcceptRole);
        auto* cancel=dialog.addButton(QStringLiteral("取消"),QMessageBox::RejectRole);
        dialog.setDefaultButton(cancel);
        dialog.setEscapeButton(cancel);
        dialog.exec();
        if (dialog.clickedButton()==restore) setSettings(defaultSearchExtensions());
    });
}

void SearchExtensionEditor::setSettings(const SearchExtensions& settings)
{
    settings_=settings;
    for (const auto& source:searchSources()) refresh(source);
}

void SearchExtensionEditor::refresh(const SearchSource& source)
{
    const auto config=settings_.value(source.key);
    auto* toggle=toggles_.value(source.key);
    const QSignalBlocker block(toggle);
    toggle->setChecked(config.enabled);
    auto* label=summaries_.value(source.key);
    auto* row=toggle->parentWidget();
    auto* global=row->findChild<QLabel*>("extensionGlobal_"+source.key);
    auto* weight=row->findChild<QLabel*>("extensionWeight_"+source.key);
    const bool active=config.enabled && config.global;
    global->setVisible(active);
    weight->setVisible(active);
    weight->setText(QString::number(config.priority/100.0));
    QStringList tags;
    for (const auto& trigger:config.triggers) tags.append(visibleTrigger(trigger.prefix));
    const auto words=tags.join("   ");
    label->setText(config.enabled ? words : QStringLiteral("已停用"));
    label->setStyleSheet(config.enabled ? "font-size:12px;color:#d84216;" : "font-size:12px;color:#727e8e;");
    const auto details=(config.global ? QStringLiteral("全局 %1   ").arg(weight->text()) : QString())+words;
    label->setToolTip("<qt>"+details.trimmed().toHtmlEscaped()+"</qt>");
    toggle->setAccessibleDescription(details.trimmed());
    row->findChild<QLabel*>("extensionIcon_"+source.key)->setEnabled(config.enabled);
}
} // namespace ap
