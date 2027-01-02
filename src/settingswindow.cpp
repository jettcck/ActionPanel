#include "settingswindow.h"
#include "appversion.h"
#include "actionicon.h"
#include "theme.h"
#include "platform.h"
#include "searchextensioneditor.h"
#include "websocketidentity.h"
#include "websocketservice.h"
#include <QDir>
#include <QCryptographicHash>
#include <QSaveFile>
#include <QSslCertificate>
#include <QClipboard>
#include "quickcapture.h"
#include "hotkey.h"
#include "panelappearance.h"
#include "circleeditor.h"
#include "gesturesettingseditor.h"
#include "gesturemodel.h"
#include "guidecontent.h"
#include <QApplication>
#include <QCheckBox>
#include <QTabBar>
#include <QButtonGroup>
#include <QGridLayout>
#include <QPainter>
#include <QSvgRenderer>
#include <QComboBox>
#include <QCloseEvent>
#include <QColor>
#include <QColorDialog>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFontComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QToolButton>
#include <QToolTip>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStyledItemDelegate>
#include <QStyleOptionButton>
#include <QStackedWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QMouseEvent>
#include <QGroupBox>
#include <QTableWidget>
#include <QTextBrowser>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QCompleter>
#include <QMenu>
#include <QPlainTextEdit>
#include <QMessageBox>
#include <QUuid>
#include "quickactioneditor.h"
#include <algorithm>
#include <iterator>
namespace ap {
namespace {
QString selectedSearchActionId(const QComboBox* box)
{
    const int row=box->currentIndex();
    if (row>=0 && box->currentText()==box->itemText(row)) return box->itemData(row).toString();
    return box->currentText().trimmed();
}

QString quickActionToSettingsText(const QuickAction& action)
{
    if (action.type == QuickActionType::None) return QStringLiteral("none");
    return quickActionTypeKey(action.type) + QLatin1Char(':') + action.content;
}

bool quickActionFromSettingsText(const QString& text, const QSet<QString>& actionIds,
                                 QuickAction& action, QString& error)
{
    const auto value = text.trimmed();
    if (value.isEmpty() || value.compare(QStringLiteral("none"), Qt::CaseInsensitive) == 0) {
        action = {};
        error.clear();
        return true;
    }
    const auto separator = value.indexOf(QLatin1Char(':'));
    if (separator <= 0) {
        error = QStringLiteral("左键辅助操作需使用 类型:内容 格式。");
        return false;
    }
    const auto typeText = value.left(separator);
    const auto content = value.mid(separator + 1);
    QuickAction next;
    for (const auto candidate : quickActionTypes()) {
        if (quickActionTypeKey(candidate).compare(typeText, Qt::CaseInsensitive) == 0) {
            next = {candidate, content, {}};
            error = validateQuickAction(next, actionIds);
            if (error.isEmpty()) action = next;
            return error.isEmpty();
        }
    }
    error = QStringLiteral("左键辅助操作类型无效：%1").arg(typeText);
    return false;
}

struct PageInfo { const char* title;int category;const char* help;const char* subtitle; };
enum TextCommandColumn { Keyword, ActionId, Replacement, Process, Enabled, TriggerKey, Parameters,
                         CaseSensitive, Regex, FirstCapture, Description, Group, Shortcut, InputScript, QuickOperation, ImeBackspace,
                         TextCommandColumnCount };

constexpr auto captureKeyItem = "__capture_key__";

// Use the viewport width so a previously wide page can always shrink again.
class SearchSettingsPage final : public QScrollArea {
public:
    SearchSettingsPage()
    {
        setObjectName("searchSettingsPage");
        setWidgetResizable(true);
        auto* body=new QWidget(this);
        columns_=new QBoxLayout(QBoxLayout::BottomToTop,body);
        columns_->setContentsMargins(12,14,12,14);
        columns_->setSpacing(20);
        auto* primary=new QWidget;
        primary->setObjectName("searchSettingsMain");
        mainForm=new QFormLayout(primary);
        mainForm->setContentsMargins(0,0,0,0);
        mainForm->setVerticalSpacing(10);
        mainForm->setHorizontalSpacing(10);
        mainForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        auto* side=new QWidget;
        side->setObjectName("searchSettingsBasics");
        side->setMaximumWidth(166);
        basics=new QVBoxLayout(side);
        basics->setContentsMargins(0,0,0,0);
        basics->setSpacing(7);
        columns_->addWidget(primary);
        columns_->addWidget(side,0,Qt::AlignTop);
    }
    void finishLayout()
    {
        // Install the scroll widget only once its children have their actual size hints.
        auto* body=columns_->parentWidget();
        body->ensurePolished();
        body->layout()->activate();
        setWidget(body);
    }
    QFormLayout* mainForm;
    QVBoxLayout* basics;

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QScrollArea::resizeEvent(event);
        // Leave room for extension names and switches before adding the basics column.
        const int needed=columns_->contentsMargins().left()+columns_->contentsMargins().right()+
            columns_->spacing()+qMax(460,mainForm->minimumSize().width())+
            qMax(166,basics->minimumSize().width());
        const bool wide=viewport()->width()>=needed;
        const auto direction=wide ? QBoxLayout::LeftToRight : QBoxLayout::BottomToTop;
        if (columns_->direction()==direction) return;
        columns_->setDirection(direction);
        columns_->setStretch(0,wide ? 1 : 0);
        columns_->invalidate();
        columns_->activate();
        columns_->parentWidget()->updateGeometry();
    }
private:
    QBoxLayout* columns_;
};

class ApplicationPicker final : public QPushButton {
public:
    ApplicationPicker(const QString& title,std::function<void(const QString&)> picked)
        : QPushButton(title),picked_(std::move(picked))
    {
        setAutoDefault(false);
        setToolTip(QStringLiteral("按住左键拖到目标窗口后松开，按 Esc 取消。"));
    }
protected:
    void mousePressEvent(QMouseEvent* event) override
    {
        if(event->button()!=Qt::LeftButton)return;
        picking_=true;
        setFocus(Qt::MouseFocusReason);
        setDown(true);
        grabMouse(QCursor(Qt::CrossCursor));
        event->accept();
    }
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if(!picking_ || event->button()!=Qt::LeftButton)return;
        const auto process=platform::processFileName(platform::pointedApplicationWindow());
        finish();
        if(!process.isEmpty())picked_(process);
        event->accept();
    }
    void keyPressEvent(QKeyEvent* event) override
    {
        if(picking_ && event->key()==Qt::Key_Escape){finish();event->accept();return;}
        QPushButton::keyPressEvent(event);
    }
    void hideEvent(QHideEvent* event) override {finish();QPushButton::hideEvent(event);}
private:
    void finish()
    {
        if(!picking_)return;
        picking_=false;
        setDown(false);
        if(QWidget::mouseGrabber()==this)releaseMouse();
    }
    bool picking_=false;
    std::function<void(const QString&)> picked_;
};

class PanelOption final : public QCheckBox {
public:
    explicit PanelOption(const QString& text):QCheckBox(text)
    {
        setStyleSheet("QCheckBox {spacing:6px;color:#222;}"
            "QCheckBox::indicator {width:15px;height:15px;border:1px solid #bec6cd;border-radius:2px;background:white;}"
            "QCheckBox::indicator:hover {border-color:#346bec;}"
            "QCheckBox::indicator:checked {background:#346bec;border-color:#346bec;}"
            "QCheckBox::indicator:checked:disabled {background:#999;border-color:#999;}");
    }
protected:
    void paintEvent(QPaintEvent* event) override
    {
        QCheckBox::paintEvent(event);
        if(!isChecked())return;
        QStyleOptionButton option;
        initStyleOption(&option);
        const auto rect=style()->subElementRect(QStyle::SE_CheckBoxIndicator,&option,this);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.translate(rect.center());
        painter.setPen(QPen(Qt::white,1.9,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        const QPointF tick[]={{-4.5,0},{-1.2,3.3},{5,-3.3}};
        painter.drawPolyline(tick,3);
    }
};

class MouseTestArea final : public QLabel {
public:
    MouseTestArea():QLabel(QStringLiteral("按键测试区"))
    {
        setObjectName("settingsMouseTestArea");
        setAccessibleName(QStringLiteral("鼠标按键测试区"));
        setAlignment(Qt::AlignCenter);
        setFixedSize(194,66);
        setContextMenuPolicy(Qt::PreventContextMenu);
        setToolTip(QStringLiteral("在框内按下鼠标键或滚动滚轮，查看按键名称。"));
        setStyleSheet("QLabel {border:1px solid #bdbdbd;background:white;color:#222;}");
    }
protected:
    void mousePressEvent(QMouseEvent* event) override
    {
        QString name;
        switch(event->button()){
        case Qt::LeftButton: name=QStringLiteral("左键");break;
        case Qt::RightButton: name=QStringLiteral("右键");break;
        case Qt::MiddleButton: name=QStringLiteral("中键");break;
        case Qt::BackButton: name=QStringLiteral("X1 键");break;
        case Qt::ForwardButton: name=QStringLiteral("X2 键");break;
        default: name=QStringLiteral("其他鼠标键");break;
        }
        if(event->modifiers().testFlag(Qt::ControlModifier))name.prepend("Ctrl + ");
        setText(name);
        event->accept();
    }
    void mouseDoubleClickEvent(QMouseEvent* event) override {mousePressEvent(event);}
    void mouseReleaseEvent(QMouseEvent* event) override {event->accept();}
    void wheelEvent(QWheelEvent* event) override
    {
        const auto delta=event->angleDelta().isNull()?event->pixelDelta():event->angleDelta();
        if(delta.isNull())return;
        if(qAbs(delta.x())>qAbs(delta.y()))
            setText(delta.x()<0?QStringLiteral("滚轮左击"):QStringLiteral("滚轮右击"));
        else
            setText(delta.y()<0?QStringLiteral("滚轮向下"):QStringLiteral("滚轮向上"));
        event->accept();
    }
};

class FunctionKeyField final : public QLineEdit {
public:
    FunctionKeyField()
    {
        setClearButtonEnabled(true);
        setAlignment(Qt::AlignCenter);
        setMinimumWidth(135);
        setMaximumWidth(260);
        setMaxLength(128);
        setContextMenuPolicy(Qt::NoContextMenu);
        setAcceptDrops(false);
        setAttribute(Qt::WA_InputMethodEnabled,false);
    }
protected:
    bool event(QEvent* event) override
    {
        if(event->type()==QEvent::ShortcutOverride){event->accept();return true;}
        if(event->type()!=QEvent::KeyPress)return QLineEdit::event(event);
        const auto* press=static_cast<QKeyEvent*>(event);
        const int key=press->key();
        const auto mods=press->modifiers();
        if(!mods || mods==Qt::ShiftModifier){
            if(key==Qt::Key_Tab || key==Qt::Key_Backtab || (!mods && key==Qt::Key_Escape))
                return QLineEdit::event(event);
            if(!mods && (key==Qt::Key_Delete || key==Qt::Key_Backspace)){
                if(isClearButtonEnabled())clear();
                return true;
            }
        }
        if(press->isAutoRepeat() || key==Qt::Key_Control || key==Qt::Key_Shift ||
           key==Qt::Key_Meta || key==Qt::Key_Alt || key==Qt::Key_AltGr)return true;
        QStringList parts;
        if(mods & Qt::ControlModifier)parts<<"Ctrl";
        if(mods & Qt::AltModifier)parts<<"Alt";
        if(mods & Qt::ShiftModifier)parts<<"Shift";
        if(mods & Qt::MetaModifier)parts<<"Win";
        auto name=QKeySequence(key).toString(QKeySequence::PortableText);
        if(key==Qt::Key_Pause || key==Qt::Key_Cancel)name="Break";
        else if(key==Qt::Key_PageUp)name="PageUp";
        else if(key==Qt::Key_PageDown)name="PageDown";
        else if(key==Qt::Key_Insert)name="Insert";
        else if(key==Qt::Key_Delete)name="Delete";
        else if(key==Qt::Key_Slash)name="/";
        parts.append(name);
        HotkeySpec spec;
        QString error;
        if(parseHotkey(parts.join('+'),spec,error))setText(spec.text);
        else QToolTip::showText(mapToGlobal(rect().bottomLeft()),error,this);
        return true;
    }
};

class TextCommandKeyField final : public QLineEdit {
public:
    explicit TextCommandKeyField(QDialog& dialog) : QLineEdit(&dialog), dialog_(dialog)
    {
        setObjectName("settingsTextCommandKeyCaptureField");
        setAccessibleName(QStringLiteral("录入触发键"));
        setPlaceholderText(QStringLiteral("按下一个键"));
        setReadOnly(true);
    }
    QString key;
protected:
    bool event(QEvent* event) override
    {
        if (event->type() == QEvent::ShortcutOverride) {
            event->accept();
            return true;
        }
        if (event->type() != QEvent::KeyPress) return QLineEdit::event(event);
        const auto* press = static_cast<QKeyEvent*>(event);
        if (press->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier | Qt::MetaModifier))
            return true;
        if (press->key() != Qt::Key_Backspace) {
            key = textCommandVirtualKeyName(press->nativeVirtualKey());
            if (key.isEmpty() && !press->nativeVirtualKey()) {
                const auto name = QKeySequence(press->key()).toString(QKeySequence::PortableText);
                key = normalizeTextCommandTriggerKey(name == QStringLiteral("Esc") ? QStringLiteral("Escape") : name);
            }
            if (key.isEmpty()) return true;
        }
        dialog_.accept();
        return true;
    }
private:
    QDialog& dialog_;
};

void selectTextCommandKey(QComboBox& box, const QString& key)
{
    const int existing = box.findData(key);
    if (existing >= 0) {
        box.setCurrentIndex(existing);
        return;
    }
    box.insertItem(box.findData(QLatin1StringView(captureKeyItem).toString()), key, key);
    box.setCurrentIndex(box.findData(key));
}

void enableTextCommandKeyCapture(QComboBox& box, const QString& fallback)
{
    const auto capture = QString::fromLatin1(captureKeyItem);
    box.addItem(QStringLiteral("录入单键…"), capture);
    QObject::connect(&box, &QComboBox::currentIndexChanged, &box, [&box, capture] {
        if (box.currentData().toString() != capture)
            box.setProperty("previousTextCommandKey", box.currentData().toString());
    });
    box.setProperty("previousTextCommandKey", box.currentData().toString());
    QObject::connect(&box, &QComboBox::activated, &box, [&box, capture, fallback] {
        if (box.currentData().toString() != capture) return;
        const auto previous = box.property("previousTextCommandKey").toString();
        selectTextCommandKey(box, previous);
        QDialog dialog(&box);
        dialog.setObjectName("settingsTextCommandKeyCapture");
        dialog.setWindowTitle(QStringLiteral("录入文本指令触发键"));
        auto* layout = new QVBoxLayout(&dialog);
        layout->addWidget(new QLabel(QStringLiteral("按下一个键以确认。按退格键恢复默认设置。")));
        auto* field = new TextCommandKeyField(dialog);
        layout->addWidget(field);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
        layout->addWidget(buttons);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        field->setFocus();
        if (dialog.exec() == QDialog::Accepted)
            selectTextCommandKey(box, field->key.isEmpty() ? fallback : field->key);
    });
}

class ServiceSwitch final : public QCheckBox {
public:
    explicit ServiceSwitch(const QString& label) : QCheckBox(label)
    {
        setStyleSheet("QCheckBox::indicator { width: 36px; height: 22px; border: none; background: transparent; }");
    }
private:
    void paintEvent(QPaintEvent* event) override
    {
        QCheckBox::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(isChecked() ? QColor("#3669ff") : QColor("#a9b2c0"));
        const int y = (height() - 22) / 2;
        painter.drawRoundedRect(QRectF(0,y,36,22),11,11);
        painter.setBrush(Qt::white);
        painter.drawEllipse(QRectF(isChecked() ? 16 : 2,y + 2,18,18));
    }
};

QIcon navigationIcon(const QByteArray& path)
{
    const auto svg=QByteArrayLiteral("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'>"
        "<path stroke='#858585' fill='none' stroke-width='1.55' stroke-linecap='round' stroke-linejoin='round' d='")
        +path+"'/></svg>";
    QSvgRenderer renderer(svg);
    QIcon result;
    for(const int size:{16,24,32,48}){
        QPixmap bitmap(size,size);
        bitmap.fill(Qt::transparent);
        QPainter painter(&bitmap);
        renderer.render(&painter);
        painter.end();
        result.addPixmap(bitmap);
        result.addPixmap(bitmap,QIcon::Selected);
    }
    return result;
}

class SettingsCategoryDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem&,const QModelIndex&) const override {return {46,42};}
    void paint(QPainter* painter,const QStyleOptionViewItem& option,const QModelIndex& index) const override
    {
        painter->save();
        if(option.state & QStyle::State_Selected)
            painter->fillRect(option.rect,Qt::white);
        else if(option.state & QStyle::State_MouseOver)
            painter->fillRect(option.rect,QColor("#efefef"));
        auto area=QRect(0,0,24,24);
        area.moveCenter(option.rect.center());
        qvariant_cast<QIcon>(index.data(Qt::DecorationRole)).paint(painter,area);
        if(option.state & QStyle::State_HasFocus){
            painter->setPen(QPen(QColor("#606060"),1,Qt::DotLine));
            painter->drawRect(option.rect.adjusted(2,2,-3,-3));
        }
        painter->restore();
    }
};

const PageInfo pageInfo[]={
    {"弹出面板",0,"settings-panelpopupsettings","通过中键、侧键、Ctrl 组合键、长按、按右键移动、画圈或滚轮左击呼出面板。可在按键测试区查看鼠标键名，或切换到“动作触发按键”设置每个位置的触发键。"},
    {"面板窗口外观",1,"settings-uisettingspage","自定义按钮尺寸、圆角、配色方案、背景图与 Win11 毛玻璃"},
    {"本地数据",2,"view-log","所有动作与配置以纯本地 JSON 保存，零数据库即开即用"},
    {"关于 ActionPanel",3,"define-quicker","桌面效率动作面板与 76 类组合工作流引擎"},
    {"动作快捷键",0,"settings-actionhotkeyssettingpage","为每个动作绑定最多 64 组全局快捷键与进程范围"},
    {"轮盘菜单",0,"settings-circlemenusettingpage","按住触发键滑动呼出内圈 / 外圈快捷轮盘"},
    {"鼠标手势",0,"gestures","自定义鼠标轨迹与按软件进程继承的手势规则"},
    {"快速截图",0,"settings-quickcapture","一键区域截图、标注涂鸦、置顶贴图与联动动作"},
    {"自动化触发",0,"textcommand","文本指令、扩展热键及启动/定时/窗口/剪贴板自动触发"},
    {"悬浮窗管理",0,"floating","创建桌面悬浮动作按钮、文本便签、多键宫格与进程绑定浮标"},
    {"备份与维护",2,"backup","开机自启、校验备份、动作回收站与 .apkg.json 动作包"},
    {"使用与配置指南",3,"guide","内置零数据库配置教程、配色推荐、模块速查与排错指南"},
    {"增强与同步",0,"ecosystem","划词菜单、侧键/热角触发、剪贴板隐私与局域网遥控"},
    {"手机APP/WebSocket",0,"websocketservice","App 连接与 WebSocket 服务"},
    {"数据同步",2,"data-sync","通过共享文件夹手动同步动作与设置。拉取新配置前会备份本机数据。"},
    {"搜索框",0,"settings-searchsettings","搜索扩展、动作直达词、默认处理与基础设置"},
    {"功能快捷键",0,"settings-functionhotkeys","设置全局快捷键，快速停止动作、暂停触发或打开常用窗口"},
    {"黑名单",0,"settings-blacklistsettings","按应用或全屏状态禁用面板、轮盘和鼠标手势。功能快捷键仍然可用。"},
    {"常规",0,"settings-basicinfo","开机启动、显示启动完成提示、网络和数据、编辑组合动作时定时自动备份动作定义、循环翻页、创建场景提示、空白按钮菜单、隐藏上下文进程图标、滑动触发距离、长按触发时间、自动恢复悬浮按钮和动作页、悬浮动作和动作页默认绑定到当前进程、文本悬浮窗、托盘图标颜色、记住设置窗口最后打开的页面与软件更新"}};

// Keep the content stack and external page IDs stable when changing the order in the sidebar.
struct NavigationRow { int page; const char* path; };
constexpr auto keyboardPath="M2 5h20v14H2Z M5 9h1m3 0h1m3 0h1m3 0h1M5 12h1m3 0h1m3 0h1m3 0h1M8 15h8";
constexpr NavigationRow navigationRows[]={
    {18,"M2 6h4m3 0h13M6 3h3v6H6Z M2 12h13m3 0h4M15 9h3v6h-3Z M2 18h6m3 0h11M8 15h3v6H8Z"},
    {0,"M5 2h14v20H5Z M10 19h4"},
    {2,"M3 7V4h7l2 2h9v14H3Z M3 9h18"},
    {16,keyboardPath},
    {17,"M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0 M5 5l14 14"},
    {4,keyboardPath},
    {1,"M8 3a4 4 0 0 0 8 0l6 3-2 5-3-1v11H7V10l-3 1-2-5Z"},
    {5,"M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0 M16 12a4 4 0 1 1-8 0 4 4 0 1 1 8 0 M12 2v6m0 8v6M2 12h6m8 0h6"},
    {6,"M5 14V9a7 7 0 0 1 14 0v6a7 7 0 0 1-14 0Z M12 2v7M5 10h14"},
    {7,"M3 7V3h5m8 0h5v5m0 8v5h-5m-8 0H3v-5 M7 8h10v8H7Z"},
    {8,"M6 3l14 9-14 9Z"},
    {9,"M2 4h14v10H2Z M9 17v3h13V10h-3"},
    {10,"M4 7a10 10 0 1 1-1 9 M4 2v6h6 M12 7v6l4 2"},
    {3,"M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0 M12 11v6m0-10v1"},
    {12,"M3 7h16l-4-4M21 17H5l4 4M19 7l-4 4M5 17l4-4"},
    {13,"M6 2h12v20H6Z M10 5h4M11 19h2"},
    {14,"M3 10a9 9 0 0 1 16-4l2 3m0-6v6h-6M21 14a9 9 0 0 1-16 4l-2-3m0 6v-6h6"},
    {15,"M17 10a7 7 0 1 1-14 0 7 7 0 1 1 14 0 M15 15l7 7"},
    {11,"M2 4q5-2 10 1 5-3 10-1v16q-5-2-10 1-5-3-10-1Z M12 5v16"}
};
static_assert([]{
    bool seen[std::size(pageInfo)]{};
    for(const auto& row:navigationRows){
        if(row.page<0 || row.page>=int(std::size(pageInfo)) || seen[row.page])return false;
        seen[row.page]=true;
    }
    return std::size(navigationRows)==std::size(pageInfo);
}());
}
// The display caption can be duplicated or contain template tokens. Accepting
// a completion inserts its stable ID so the line edit never parses a caption.
class DefaultActionCompleter final : public QCompleter {
public:
    using QCompleter::QCompleter;
    QString pathFromIndex(const QModelIndex& index) const override
    {
        return index.data(Qt::UserRole).toString();
    }
};

class SearchDefaultEditor final : public QWidget {
public:
    explicit SearchDefaultEditor(QAbstractItemModel* choices)
    {
        setObjectName("searchDefaultEditor");
        auto* form=new QVBoxLayout(this);
        form->setContentsMargins(0,0,0,0);
        form->setSpacing(5);
        auto* heading=new QHBoxLayout;
        auto* caption=new QLabel(QStringLiteral("动作或命令模板"));
        heading->addWidget(caption);
        heading->addStretch();
        disabled_=new QCheckBox(QStringLiteral("停用默认处理"));
        disabled_->setObjectName("settingsSearchDefaultDisabled");
        heading->addWidget(disabled_);
        form->addLayout(heading);
        input_=new QLineEdit;
        input_->setObjectName("settingsSearchDefault");
        input_->setAccessibleName(caption->text());
        input_->setClearButtonEnabled(true);
        input_->setPlaceholderText(QStringLiteral("留空按 %s 直接执行搜索内容"));
        caption->setBuddy(input_);
        setFocusProxy(input_);
        auto* completer=new DefaultActionCompleter(choices,input_);
        completer->setCaseSensitivity(Qt::CaseInsensitive);
        completer->setFilterMode(Qt::MatchContains);
        completer->setCompletionMode(QCompleter::PopupCompletion);
        input_->setCompleter(completer);
        form->addWidget(input_);
        auto* tip=new QLabel(QStringLiteral("无匹配时按回车，或先输入空格再输入内容。\n"
            "填写动作名或 ID，可将搜索内容作为参数传入。\n"
            "命令模板中，%s 表示原文，%[s] 表示网址编码。"));
        tip->setStyleSheet("color:#68788b;font-size:12px;");
        tip->setWordWrap(true);
        form->addWidget(tip);
        preview_=new QLabel;
        preview_->setObjectName("settingsSearchDefaultPreview");
        preview_->setTextFormat(Qt::PlainText);
        preview_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        preview_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        form->addWidget(preview_);
        connect(input_,&QLineEdit::textChanged,this,[this] {
            boundId_.clear();
            updatePreview();
        });
        connect(disabled_,&QCheckBox::toggled,this,[this](bool checked) {
            input_->setEnabled(!checked);
            updatePreview();
        });
    }

    void setActions(const QVector<Action>& actions)
    {
        actions_=actions;
        if (!boundId_.isEmpty()) showAction(boundId_);
        else updatePreview();
    }

    void load(const PanelSettings& settings)
    {
        disabled_->setChecked(settings.searchDefaultMode=="none");
        if (settings.searchDefaultMode=="action") {
            showAction(settings.searchDefaultAction);
        } else {
            boundId_.clear();
            input_->setText(settings.searchDefaultTemplate=="%s" ? QString() : settings.searchDefaultTemplate);
            updatePreview();
        }
    }

    // Preserve the last command template when switching to an action or disabling.
    void readInto(PanelSettings& settings) const
    {
        settings.searchDefaultAction.clear();
        const auto raw=input_->text();
        const auto key=raw.trimmed();
        if (disabled_->isChecked()) {
            settings.searchDefaultMode="none";
        } else if (boundId_.isEmpty() && (key.isEmpty() || raw.contains("%s") || raw.contains("%[s]"))) {
            settings.searchDefaultMode="command";
            settings.searchDefaultTemplate=key.isEmpty() ? QStringLiteral("%s") : raw;
        } else {
            settings.searchDefaultMode="action";
            settings.searchDefaultAction=boundId_.isEmpty() ? key : boundId_;
        }
    }

    bool validate(PanelSettings& settings,QString& error) const
    {
        Document doc;
        doc.actions=actions_;
        if (settings.searchDefaultMode=="action" && !boundId_.isEmpty() && !findAction(doc,boundId_)) {
            error=QStringLiteral("默认动作已失效，请重新选择或停用。");
            return false;
        }
        return validateSearchDefault(settings,doc,error);
    }

    void showAction(const QString& id)
    {
        boundId_=id;
        Document doc;
        doc.actions=actions_;
        const auto* action=findAction(doc,id);
        QString error;
        // Only shorten to the title if typing it would resolve to exactly this action.
        const bool unique=action && !action->title.contains("%s") && !action->title.contains("%[s]") &&
            resolveActionSelector(doc,action->title.trimmed(),error)==id;
        const QSignalBlocker block(input_);
        input_->setText(unique ? action->title : id);
        updatePreview();
    }

private:
    void updatePreview()
    {
        PanelSettings draft;
        readInto(draft);
        QString error;
        QString text;
        const bool valid=validate(draft,error);
        if (!valid) {
            text=error;
        } else if (draft.searchDefaultMode=="none") {
            text=QStringLiteral("已停用，不会执行命令或调用动作。");
        } else {
            Document doc;
            doc.actions=actions_;
            doc.panel=draft;
            if (draft.searchDefaultMode=="action") {
                const auto* action=findAction(doc,draft.searchDefaultAction);
                text=QStringLiteral("传参给动作 · %1").arg(action->title);
            } else {
                const auto rows=SuperSearchEngine().search(doc,QStringLiteral(" 示例 A&B"),1);
                text=rows.isEmpty() ? QStringLiteral("示例展开后超出长度限制。") :
                    QStringLiteral("预览 · ")+rows.first().payload;
            }
        }
        preview_->setStyleSheet(valid ? "color:#315c92;font-size:12px;" : "color:#b8392b;font-size:12px;");
        preview_->setText(text);
        preview_->setToolTip(text.toHtmlEscaped().prepend("<qt>").append("</qt>"));
    }

    QVector<Action> actions_;
    QString boundId_;
    QLineEdit* input_;
    QCheckBox* disabled_;
    QLabel* preview_;
};

namespace {
constexpr auto triggerPageId="settings-paneltriggerkeysettings";

bool isTriggerPage(const QString& id)
{
    return id.compare(triggerPageId,Qt::CaseInsensitive)==0 || id==QStringLiteral("动作触发按键");
}

int settingsPageIndex(const QString& id)
{
    if(isTriggerPage(id))return 0;
    for(int i=0;i<int(std::size(pageInfo));++i)
        if(id.compare(QString::fromUtf8(pageInfo[i].help),Qt::CaseInsensitive)==0 ||
           id==QString::fromUtf8(pageInfo[i].title))return i;
    return -1;
}
}

class PanelTriggerEditor final : public QWidget {
public:
    PanelTriggerEditor()
    {
        setObjectName("panelTriggerEditor");
        auto* body=new QVBoxLayout(this);
        body->setContentsMargins(14,14,14,12);
        auto* title=new QLabel(QStringLiteral("触发键"));
        title->setStyleSheet("color:#242424;font-size:16px;font-weight:600;");
        body->addWidget(title);
        auto* main=new QHBoxLayout;
        main->setSpacing(14);
        main->addStretch(1);
        auto* grids=new QVBoxLayout;
        grids->setSpacing(4);
        cells_=new QButtonGroup(this);
        for(const bool global:{true,false}){
            const auto area=global ? QStringLiteral("全局面板区") : QStringLiteral("上下文面板区");
            grids->addWidget(new QLabel(area));
            auto* grid=new QGridLayout;
            grid->setSpacing(0);
            for(int i=0;i<(global?GlobalSlots:PageSlots);++i){
                const int position=(global?0:GlobalSlots)+i;
                auto* cell=new QPushButton;
                cell->setObjectName("triggerSlot"+QString::number(position));
                cell->setAccessibleName(QStringLiteral("%1第 %2 格").arg(area).arg(i+1));
                cell->setCheckable(true);
                cell->setAutoDefault(false);
                cell->setFixedSize(54,54);
                cell->setStyleSheet(QStringLiteral(
                    "QPushButton{font:13px 'Segoe UI';color:#161616;background:white;padding:0;border:0;border-radius:0;"
                    "border-right:1px solid #aaa;border-bottom:1px solid #aaa;%1%2}"
                    "QPushButton:hover{background:#eff8fc;}QPushButton:checked{background:#bbddec;}"
                    "QPushButton:focus{color:#005da0;}")
                    .arg(i%4==0?"border-left:1px solid #aaa;":"",i<4?"border-top:1px solid #aaa;":""));
                grid->addWidget(cell,i/4,i%4);
                cells_->addButton(cell,position);
            }
            grids->addLayout(grid);
        }
        cells_->button(0)->setChecked(true);
        main->addLayout(grids);
        auto* edit=new QVBoxLayout;
        edit->setSpacing(12);
        edit->addStretch();
        auto* heading=new QLabel(QStringLiteral("设置按键"));
        heading->setStyleSheet("color:#676767;font-weight:600;");
        edit->addWidget(heading,0,Qt::AlignHCenter);
        record_=new QPushButton;
        record_->setObjectName("recordTriggerKey");
        record_->setAutoDefault(false);
        record_->setFixedWidth(146);
        record_->installEventFilter(this);
        record_->setStyleSheet("QPushButton{padding:5px;border:1px solid #bfc9d1;border-radius:4px;}"
            "QPushButton:focus{border-color:#346bec;}");
        edit->addWidget(record_,0,Qt::AlignHCenter);
        auto* clear=new QPushButton(QStringLiteral("清除"));
        clear->setObjectName("clearTriggerKey");
        clear->setAutoDefault(false);
        clear->setStyleSheet("QPushButton{color:#db2727;padding:5px 13px;border:1px solid #bfc9d1;border-radius:4px;}");
        edit->addWidget(clear,0,Qt::AlignHCenter);
        hint_=new QLabel;
        hint_->setWordWrap(true);
        hint_->setMinimumHeight(62);
        hint_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        edit->addWidget(hint_);
        edit->addStretch();
        main->addLayout(edit,5);
        auto* info=new QLabel(QStringLiteral("用键盘弹出面板后，按动作左上角显示的键即可执行动作。\n\n方向键可用于翻页。上下键翻全局面板，左右键翻上下文面板。"));
        info->setWordWrap(true);
        info->setAlignment(Qt::AlignTop);
        info->setStyleSheet("color:#747474;");
        info->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        main->addWidget(info,5);
        body->addLayout(main);
        auto* options=new QGroupBox(QStringLiteral("选项"));
        auto* row=new QHBoxLayout(options);
        mouse_=new PanelOption(QStringLiteral("鼠标方式弹出面板时也启用触发键"));
        mouse_->setObjectName("settingsMousePanelTriggerKeys");
        row->addWidget(mouse_);
        options->setMaximumWidth(540);
        body->addWidget(options);
        body->addStretch();
        connect(cells_,&QButtonGroup::idClicked,this,[this]{stopRecording();});
        connect(clear,&QPushButton::clicked,this,[this]{assign({});});
        connect(record_,&QPushButton::clicked,this,[this]{
            if(recording_){stopRecording();return;}
            record_->setFocus();
            hint_->setStyleSheet("color:#747474;");
            recording_=true;
            record_->setText(QStringLiteral("请按下一个键"));
            hint_->setText(QStringLiteral("按一个不带修饰键的按键。按 Esc 取消录制。"));
        });
        stopRecording();
    }

    void load(const PanelSettings& panel)
    {
        stopRecording();
        mouse_->setChecked(panel.mousePanelTriggerKeys);
        keys_=panel.panelTriggerKeys;
        keys_.resize(GlobalSlots+PageSlots);
        for(int i=0;i<keys_.size();++i)display(i);
    }

    void save(PanelSettings& panel) const
    {
        panel.mousePanelTriggerKeys=mouse_->isChecked();
        panel.panelTriggerKeys=keys_;
    }

protected:
    bool eventFilter(QObject* watched,QEvent* event) override
    {
        if(watched!=record_ || !recording_)return false;
        if(event->type()==QEvent::FocusOut || event->type()==QEvent::Hide)stopRecording();
        if(event->type()==QEvent::ShortcutOverride){event->accept();return true;}
        if(event->type()!=QEvent::KeyPress)return false;
        const auto* pressed=static_cast<QKeyEvent*>(event);
        if(pressed->isAutoRepeat())return true;
        if(pressed->key()==Qt::Key_Escape){stopRecording();return true;}
        const auto key=panelTriggerKeyName(pressed->key());
        if((pressed->modifiers() & ~Qt::KeypadModifier) || key.isEmpty())
            warn(QStringLiteral("请单独按数字、字母、标点或功能键。方向键用于翻页。"));
        else assign(key);
        return true;
    }

private:
    void display(int i)
    {
        auto* button=cells_->button(i);
        button->setText(keys_[i]);
        button->setToolTip(button->accessibleName()+" · "+(keys_[i].isEmpty()?QStringLiteral("未设置"):keys_[i]));
    }
    void warn(const QString& message)
    {
        hint_->setStyleSheet("color:#b53822;");
        hint_->setText(message);
    }
    void assign(const QString& name)
    {
        const int id=cells_->checkedId();
        const int used=int(keys_.indexOf(name));
        if(!name.isEmpty() && used>=0 && used!=id){
            warn(QStringLiteral("%1 已用于%2。请先清除原按键，或按其它键。").arg(name,cells_->button(used)->accessibleName()));
            return;
        }
        keys_[id]=name;
        display(id);
        stopRecording();
    }
    void stopRecording()
    {
        recording_=false;
        record_->setText(QStringLiteral("点击开始录制"));
        hint_->setStyleSheet("color:#747474;");
        hint_->setText(QStringLiteral("选择左侧的按钮，点击“录制”，然后按下键盘上的按键。"));
    }
    QButtonGroup* cells_;
    QPushButton* record_;
    QLabel* hint_;
    QCheckBox* mouse_;
    bool recording_=false;
    QStringList keys_;
};

SettingsWindow::SettingsWindow(QWidget* parent):QDialog(parent)
{
    setObjectName("settingsWindow");
    setWindowTitle(QStringLiteral("ActionPanel 设置"));
    resize(960,660);
    setMinimumSize(860,590);
    auto* body=new QHBoxLayout(this);
    body->setContentsMargins(0,0,0,0);
    body->setSpacing(0);
    categories_=new QListWidget;
    categories_->setObjectName("settingsCategories");
    categories_->setAccessibleName(QStringLiteral("设置分类"));
    categories_->setFixedWidth(46);
    categories_->setItemDelegate(new SettingsCategoryDelegate(categories_));
    categories_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    categories_->setMouseTracking(true);
    const auto addCategory=[this](const QString& label,const char* path){
        auto* item=new QListWidgetItem(navigationIcon(path),label,categories_);
        item->setToolTip(label);
    };
    addCategory(QStringLiteral("常规"),"M2 6h4m3 0h13M6 3h3v6H6Z M2 12h13m3 0h4M15 9h3v6h-3Z M2 18h6m3 0h11M8 15h3v6H8Z");
    addCategory(QStringLiteral("外观"),"M9 3h6l7 4-3 5-3-2v11H8V10l-3 2-3-5Z M9 3a3 3 0 0 0 6 0");
    addCategory(QStringLiteral("维护"),"M14 3a6 6 0 0 0-7 8l-5 6 5 5 6-6a6 6 0 0 0 8-7l-5 4-5-5Z");
    addCategory(QStringLiteral("指南与关于"),"M2 4q5-2 10 1 5-3 10-1v16q-5-2-10 1-5-3-10-1Z M12 5v16");
    body->addWidget(categories_);
    auto* sidebar=new QFrame;
    sidebar->setObjectName("settingsSidebar");
    auto* navigation=new QVBoxLayout(sidebar);
    navigation->setContentsMargins(0,14,0,0);
    navigation->setSpacing(13);
    search_=new QLineEdit;
    search_->setObjectName("settingsSearch");
    search_->setPlaceholderText(QStringLiteral("筛选..."));
    search_->setAccessibleName(QStringLiteral("筛选设置页"));
    search_->setClearButtonEnabled(true);
    navigation->addWidget(search_,0,Qt::AlignHCenter);
    pages_=new QListWidget;
    pages_->setObjectName("settingsPages");
    pages_->setAccessibleName(QStringLiteral("设置页"));
    pages_->setIconSize({16,16});
    pages_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    for(auto* list:{categories_,pages_}){
        list->installEventFilter(this);
        list->viewport()->installEventFilter(this);
    }
    pages_->ensurePolished();
    auto selectedFont=pages_->font();
    selectedFont.setWeight(QFont::DemiBold);
    const QFontMetrics metrics(selectedFont);
    int pageWidth=164;
    for(const auto& row:navigationRows){
        const auto& info=pageInfo[row.page];
        const auto label=QString::fromUtf8(info.title);
        auto* entry=new QListWidgetItem(navigationIcon(row.path),label,pages_);
        entry->setData(Qt::UserRole,row.page);
        entry->setSizeHint({0,qMax(34,metrics.height()+10)});
        entry->setToolTip(QString::fromUtf8(info.subtitle));
        pageWidth=qMax(pageWidth,metrics.horizontalAdvance(label)+50);
    }
    sidebar->setFixedWidth(pageWidth);
    search_->setFixedWidth(pageWidth-28);
    navigation->addWidget(pages_,1);
    body->addWidget(sidebar);

    auto* detail=new QVBoxLayout;
    detail->setSpacing(0);
    body->addLayout(detail,1);
    auto* hero=new QFrame;
    hero->setObjectName("settingsHero");
    auto* titleBar=new QHBoxLayout(hero);
    titleBar->setContentsMargins(13,3,10,0);
    heading_=new QLabel;
    heading_->setObjectName("heroTitle");
    titleBar->addWidget(heading_);
    popupTabs_=new QTabBar;
    popupTabs_->setObjectName("panelPopupTabs");
    popupTabs_->setAccessibleName(QStringLiteral("弹出面板设置"));
    popupTabs_->addTab(QStringLiteral("弹出面板"));
    popupTabs_->addTab(QStringLiteral("动作触发按键"));
    popupTabs_->setExpanding(false);
    popupTabs_->setDrawBase(false);
    popupTabs_->setStyleSheet("QTabBar::tab{color:#222;background:white;border:0;border-radius:0;"
        "font-size:14px;padding:9px 13px 6px;margin:0;border-bottom:2px solid transparent;}"
        "QTabBar::tab:hover{background:#f5f9ff;}QTabBar::tab:selected{font-weight:400;border-bottom-color:#346bec;}");
    titleBar->addWidget(popupTabs_);
    titleBar->addStretch();
    auto* pageHelp=new QToolButton;
    pageHelp->setObjectName("settingsPageHelp");
    pageHelp->setText("?");
    pageHelp->setAccessibleName(QStringLiteral("当前设置页帮助"));
    pageHelp->setToolTip(QStringLiteral("显示或收起当前页说明"));
    pageHelp->setCheckable(true);
    pageHelp->setFixedSize(30,30);
    titleBar->addWidget(pageHelp);
    detail->addWidget(hero);
    headingSub_=new QLabel;
    headingSub_->setObjectName("heroSubtitle");
    headingSub_->setWordWrap(true);
    headingSub_->hide();
    detail->addWidget(headingSub_);
    connect(pageHelp,&QToolButton::toggled,headingSub_,&QLabel::setVisible);
    content_=new QStackedWidget;
    content_->setObjectName("settingsContent");
    detail->addWidget(content_,1);
    const auto page=[this](QStackedWidget* target=nullptr){
        auto* widget=new QWidget;
        auto* form=new QFormLayout(widget);
        form->setContentsMargins(12,14,12,14);
        form->setVerticalSpacing(16);
        auto* scroll=new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setWidget(widget);
        (target?target:content_)->addWidget(scroll);
        return form;
    };
    popupPages_=new QStackedWidget;
    content_->addWidget(popupPages_);
    auto* popup=page(popupPages_);
    triggerEditor_=new PanelTriggerEditor;
    auto* keyScroll=new QScrollArea;
    keyScroll->setWidgetResizable(true);
    keyScroll->setWidget(triggerEditor_);
    popupPages_->addWidget(keyScroll);
    connect(popupTabs_,&QTabBar::currentChanged,this,[this](int tab){
        if(!apply()){
            const QSignalBlocker guard(popupTabs_);
            popupTabs_->setCurrentIndex(popupPages_->currentIndex());
            return;
        }
        showPopupTab(tab);
    });
    popup->parentWidget()->setObjectName("panelPopupPage");
    popup->setVerticalSpacing(10);
    const auto heading=[](const QString& title){
        auto* label=new QLabel(title);
        label->setStyleSheet("font-size:16px;font-weight:600;color:#222;");
        return label;
    };
    auto* top=new QHBoxLayout;
    auto* buttons=new QVBoxLayout;
    buttons->setSpacing(5);
    buttons->addWidget(heading(QStringLiteral("鼠标方式")));
    buttons->addSpacing(8);
    const auto option=[buttons](const char* name,const QString& label){
        auto* box=new PanelOption(label);
        box->setObjectName(name);
        buttons->addWidget(box);
        return box;
    };
    middle_=option("settingsMiddle",QStringLiteral("按下中键"));
    x1Panel_=option("settingsPanelX1",QStringLiteral("按下 X1 键"));
    x2Panel_=option("settingsPanelX2",QStringLiteral("按下 X2 键"));
    ctrlMiddlePanel_=option("settingsPanelCtrlMiddle",QStringLiteral("Ctrl + 中键单击"));
    ctrlRightPanel_=option("settingsPanelCtrlRight",QStringLiteral("Ctrl + 右键单击"));
    holdMiddle_=option("settingsHoldMiddle",QStringLiteral("长按中键"));
    holdRight_=option("settingsHoldRight",QStringLiteral("长按右键"));
    dragRight_=option("settingsDragRight",QStringLiteral("按右键移动"));
    for(auto* field:{holdMiddle_,holdRight_,dragRight_})
        field->setToolTip(QStringLiteral("在“常规 → 操作触发参数”中设置滑动距离和长按时间。已匹配的轮盘和手势优先。"));
    connect(middle_,&QCheckBox::toggled,this,[this](bool on){if(on)holdMiddle_->setChecked(false);});
    connect(holdMiddle_,&QCheckBox::toggled,this,[this](bool on){if(on)middle_->setChecked(false);});
    freeCircle_=option("settingsFreeCircle",QStringLiteral("画圈（不按键）"));
    freeCircle_->setToolTip(QStringLiteral("先停顿片刻，然后不按鼠标键，连续画一个直径约 50～400 像素的圆。"));
    wheelLeftPanel_=option("settingsPanelWheelLeft",QStringLiteral("滚轮左击（需鼠标支持）"));
    top->addLayout(buttons,1);
    top->addWidget(new MouseTestArea,0,Qt::AlignTop);
    popup->addRow(top);
    auto* mouseOptions=new QGroupBox(QStringLiteral("鼠标弹出选项"));
    mouseOptions->setMaximumWidth(430);
    auto* mouseLayout=new QVBoxLayout(mouseOptions);
    runOnPanelRelease_=new PanelOption(QStringLiteral("在按钮上松开后执行动作"));
    runOnPanelRelease_->setObjectName("settingsRunOnPanelRelease");
    runOnPanelRelease_->setToolTip(QStringLiteral("按住呼出面板的鼠标键，移到动作按钮后松开。快速点按只打开面板。"));
    mouseLayout->addWidget(runOnPanelRelease_);
    popup->addRow(mouseOptions);
    auto* popupGap=new QWidget;
    popupGap->setFixedHeight(16);
    popup->addRow(popupGap);
    popup->addRow(heading(QStringLiteral("键盘方式")));
    ctrl_=new PanelOption(QStringLiteral("单击 Ctrl 键"));
    ctrl_->setObjectName("settingsCtrlTap");
    ctrl_->setToolTip(QStringLiteral("在 200 毫秒内按下并松开 Ctrl，同时按其他键或操作鼠标会取消触发。"));
    popup->addRow(ctrl_);
    hotkey_=new FunctionKeyField;
    hotkey_->setClearButtonEnabled(false);
    hotkey_->setToolTip(QStringLiteral("按下新的组合键替换全局快捷键。此项必填。"));
    hotkey_->setAccessibleName(QStringLiteral("弹出面板全局快捷键"));
    hotkey_->setObjectName("settingsHotkey");
    hotkey_->setMaximumWidth(220);
    hotkey_->setAlignment(Qt::AlignCenter);
    popup->addRow(QStringLiteral("全局快捷键"),hotkey_);
    auto* keyboardOptions=new QGroupBox(QStringLiteral("键盘弹出选项"));
    keyboardOptions->setMaximumWidth(430);
    auto* keyboardLayout=new QVBoxLayout(keyboardOptions);
    cursor_=new PanelOption(QStringLiteral("弹出位置跟随鼠标（默认在屏幕中间弹出）"));
    cursor_->setObjectName("settingsAtCursor");
    keyboardLayout->addWidget(cursor_);
    activateAtCursor_=new PanelOption(QStringLiteral("自动激活鼠标位置窗口"));
    activateAtCursor_->setObjectName("settingsActivateAtCursor");
    activateAtCursor_->setToolTip(QStringLiteral("用快捷键或单击 Ctrl 呼出面板时，优先激活鼠标所在的应用窗口。"));
    keyboardLayout->addWidget(activateAtCursor_);
    popup->addRow(keyboardOptions);
    textFloatAtStartup_=new PanelOption(QStringLiteral("启动时开启文本悬浮窗"));
    textFloatAtStartup_->setObjectName("settingsTextFloatAtStartup");
    textFloatAtStartup_->setToolTip(QStringLiteral("鼠标移入选字浮标后展开动作页。运行时可从托盘切换。"));
    auto* appearance=page();
    showPinButton_=new QCheckBox(QStringLiteral("在标题栏显示“钉住面板”按钮"));
    showPinButton_->setObjectName("settingsShowPinButton");
    showPinButton_->setToolTip(QStringLiteral("关闭后会解除当前面板的置顶状态。"));
    appearance->addRow(showPinButton_);
    const auto spin=[&](const char* name,int low,int high,const QString& label){auto* field=new QSpinBox;field->setObjectName(name);field->setRange(low,high);appearance->addRow(label,field);return field;};
    tileWidth_=spin("settingsTileWidth",64,128,QStringLiteral("动作按钮宽度"));tileHeight_=spin("settingsTileHeight",64,128,QStringLiteral("动作按钮高度"));
    buttonSpacing_=spin("settingsButtonSpacing",0,16,QStringLiteral("按钮间距"));frameWidth_=spin("settingsFrameWidth",0,12,QStringLiteral("面板边框宽度"));
    cornerRadius_=spin("settingsCornerRadius",0,32,QStringLiteral("按钮圆角半径"));
    fontFamily_=new QFontComboBox;fontFamily_->setObjectName("settingsFontFamily");appearance->addRow(QStringLiteral("动作名称字体"),fontFamily_);
    fontFamily2_=new QFontComboBox;fontFamily2_->setObjectName("settingsFontFamily2");fontFamily2_->lineEdit()->setPlaceholderText(QStringLiteral("可留空，按系统回退"));appearance->addRow(QStringLiteral("动作名称备用字体"),fontFamily2_);
    fontWeight_=spin("settingsFontWeight",100,900,QStringLiteral("动作名称字重"));fontWeight_->setSingleStep(100);
    fontSize_=spin("settingsFontSize",9,24,QStringLiteral("动作名称字号"));opacity_=spin("settingsOpacity",35,100,QStringLiteral("窗口不透明度"));opacity_->setSuffix(" %");
    const auto color=[&](const char* name,const QString& label){auto* row=new QWidget;auto* line=new QHBoxLayout(row);line->setContentsMargins(0,0,0,0);auto* field=new QLineEdit;field->setObjectName(name);line->addWidget(field,1);
        auto* choose=new QPushButton(QStringLiteral("选择…"));line->addWidget(choose);appearance->addRow(label,row);
        connect(choose,&QPushButton::clicked,this,[this,field]{const auto chosen=QColorDialog::getColor(QColor(field->text()),this,QStringLiteral("选择颜色"),QColorDialog::ShowAlphaChannel);if(chosen.isValid())field->setText(chosen.name(QColor::HexArgb));});return field;};
    background_=color("settingsBackground",QStringLiteral("面板背景颜色"));textColor_=color("settingsTextColor",QStringLiteral("动作名称颜色"));
    buttonColor_=color("settingsButtonColor",QStringLiteral("动作按钮颜色"));emptyButtonColor_=color("settingsEmptyButtonColor",QStringLiteral("空白按钮颜色"));toolbarColor_=color("settingsToolbarColor",QStringLiteral("工具栏颜色"));
    iconColor_=color("settingsIconColor",QStringLiteral("矢量图标色"));toolbarTextColor_=color("settingsToolbarTextColor",QStringLiteral("工具栏文字与图标颜色"));
    hoverColor_=color("settingsHoverColor",QStringLiteral("动作悬停颜色"));emptyHoverColor_=color("settingsEmptyHoverColor",QStringLiteral("空槽悬停颜色"));
    auto* imageRow=new QWidget;auto* imageLayout=new QHBoxLayout(imageRow);imageLayout->setContentsMargins(0,0,0,0);
    backgroundImage_=new QLineEdit;backgroundImage_->setObjectName("settingsBackgroundImage");imageLayout->addWidget(backgroundImage_,1);
    auto* chooseImage=new QPushButton(QStringLiteral("选择…"));chooseImage->setObjectName("settingsChooseBackground");imageLayout->addWidget(chooseImage);
    auto* clearImage=new QPushButton(QStringLiteral("清除"));clearImage->setObjectName("settingsClearBackground");imageLayout->addWidget(clearImage);appearance->addRow(QStringLiteral("背景图片"),imageRow);
    connect(chooseImage,&QPushButton::clicked,this,[this]{const auto path=QFileDialog::getOpenFileName(this,QStringLiteral("选择背景图片"),backgroundImage_->text(),QStringLiteral("图片 (*.png *.jpg *.jpeg *.bmp *.webp);;所有文件 (*)"));if(!path.isEmpty())backgroundImage_->setText(path);});
    connect(clearImage,&QPushButton::clicked,backgroundImage_,&QLineEdit::clear);
    backgroundImageOpacity_=spin("settingsBackgroundImageOpacity",0,100,QStringLiteral("背景图片不透明度"));backgroundImageOpacity_->setSuffix(" %");
    auto* imageHint=new QLabel(QStringLiteral("背景图片居中填满。将上层背景、按钮颜色设为半透明可显示图片。"));imageHint->setWordWrap(true);appearance->addRow(imageHint);
    iconShadow_=new QCheckBox(QStringLiteral("动作图标显示阴影"));iconShadow_->setObjectName("settingsIconShadow");appearance->addRow(iconShadow_);
    hoverZoom_=new QCheckBox(QStringLiteral("鼠标悬浮在按钮上时，放大显示按钮"));hoverZoom_->setObjectName("settingsHoverZoom");appearance->addRow(hoverZoom_);
    glass_=new QCheckBox(QStringLiteral("毛玻璃背景（Windows 11）"));glass_->setObjectName("settingsGlass");appearance->addRow(glass_);
    auto* glassHint=new QLabel(QStringLiteral("背景与按钮颜色保留透明度时可透出玻璃效果；系统不支持时使用普通透明背景。"));glassHint->setWordWrap(true);appearance->addRow(glassHint);
    shrink_=new QCheckBox(QStringLiteral("自动缩小较长的动作名称"));shrink_->setObjectName("settingsShrinkText");appearance->addRow(shrink_);
    hideNames_=new QCheckBox(QStringLiteral("设置图标后隐藏动作名称"));hideNames_->setObjectName("settingsHideNames");appearance->addRow(hideNames_);
    auto* presetRow=new QWidget;auto* presetLayout=new QHBoxLayout(presetRow);presetLayout->setContentsMargins(0,0,0,0);presetLayout->setSpacing(6);
    const auto addPreset=[&](const char* objName,const QString& label,const QString& bg,const QString& btn,const QString& emptyBtn,const QString& bar,const QString& hover,const QString& emptyHover,const QString& txt,const QString& iconCol,const QString& barTxt,int radius,int gap,bool useGlass){
        auto* b=new QPushButton(label);b->setObjectName(objName);b->setProperty("guidePill",true);presetLayout->addWidget(b);
        connect(b,&QPushButton::clicked,this,[this,bg,btn,emptyBtn,bar,hover,emptyHover,txt,iconCol,barTxt,radius,gap,useGlass]{
            background_->setText(bg);buttonColor_->setText(btn);emptyButtonColor_->setText(emptyBtn);toolbarColor_->setText(bar);
            hoverColor_->setText(hover);emptyHoverColor_->setText(emptyHover);textColor_->setText(txt);iconColor_->setText(iconCol);toolbarTextColor_->setText(barTxt);
            cornerRadius_->setValue(radius);buttonSpacing_->setValue(gap);glass_->setChecked(useGlass);hoverZoom_->setChecked(true);
            status_->setText(QStringLiteral("已套用活力配色预设，点击「应用设置」或切换页面立即生效"));
        });
    };
    addPreset("presetAurora",QStringLiteral("⚡ 极光靛蓝"),"#EEF2FF","#FFFFFF","#F8FAFF","#E0E7FF","#C7D2FE","#E0E7FF","#1E1B4B","#4F46E5","#312E81",10,3,false);
    addPreset("presetMint",QStringLiteral("🌿 薄荷晴空"),"#ECFEFF","#FFFFFF","#F0FDFA","#CCFBF1","#99F6E4","#CCFBF1","#134E4A","#0D9488","#115E59",10,3,false);
    addPreset("presetGlassDark",QStringLiteral("🌙 暗夜玻璃"),"#B01E293B","#C8334155","#801E293B","#D00F172A","#906366F1","#60475569","#F8FAFC","#38BDF8","#E2E8F0",10,3,true);
    presetLayout->addStretch();
    appearance->addRow(QStringLiteral("一键活力配色"),presetRow);
    auto* restore=new QPushButton(QStringLiteral("恢复默认外观"));restore->setObjectName("settingsResetAppearance");appearance->addRow(restore);
    connect(restore,&QPushButton::clicked,this,[this]{const PanelSettings defaults;tileWidth_->setValue(defaults.tileWidth);tileHeight_->setValue(defaults.tileHeight);fontSize_->setValue(defaults.fontSize);opacity_->setValue(defaults.opacity);
        background_->setText(defaults.backgroundColor);textColor_->setText(defaults.textColor);shrink_->setChecked(defaults.shrinkText);hideNames_->setChecked(defaults.hideNames);showPinButton_->setChecked(defaults.showPinButton);});
    connect(restore,&QPushButton::clicked,this,[this]{const PanelSettings defaults;buttonColor_->setText(defaults.buttonColor);emptyButtonColor_->setText(defaults.emptyButtonColor);toolbarColor_->setText(defaults.toolbarColor);
        buttonSpacing_->setValue(defaults.buttonSpacing);frameWidth_->setValue(defaults.frameWidth);cornerRadius_->setValue(defaults.cornerRadius);fontFamily_->setCurrentFont(QFont(defaults.fontFamily));fontFamily_->setEditText(defaults.fontFamily);fontWeight_->setValue(defaults.fontWeight);
        iconColor_->setText(defaults.iconColor);toolbarTextColor_->setText(defaults.toolbarTextColor);hoverColor_->setText(defaults.hoverColor);emptyHoverColor_->setText(defaults.emptyHoverColor);
        fontFamily2_->setEditText(defaults.fontFamily2);backgroundImage_->clear();backgroundImageOpacity_->setValue(defaults.backgroundImageOpacity);iconShadow_->setChecked(defaults.iconShadow);});
    connect(restore,&QPushButton::clicked,this,[this]{const PanelSettings defaults;hoverZoom_->setChecked(defaults.hoverZoom);glass_->setChecked(defaults.glass);});
    auto* dataForm=page();auto* dataText=new QLabel(QStringLiteral("动作与面板设置保存在本地 JSON 文件中。运行日志位于同一目录，配置修改会自动保存。"));dataText->setWordWrap(true);dataForm->addRow(dataText);
    auto* open=new QPushButton(QStringLiteral("打开应用数据文件夹"));open->setObjectName("settingsOpenData");dataForm->addRow(open);connect(open,&QPushButton::clicked,this,&SettingsWindow::openDataRequested);
    auto* about=page();about->addRow(new QLabel("ActionPanel "+QApplication::applicationVersion()));auto* aboutText=new QLabel(QStringLiteral("C++20 / Qt 6 / Win32\n桌面动作面板与组合动作编辑器"));aboutText->setWordWrap(true);about->addRow(aboutText);
    auto* hotkeysPage=page();
    auto* scopeHint=new QLabel(QStringLiteral("双击单元格修改；快捷键留空即停用。进程名用分号分隔，可带 .exe，忽略大小写。白名单优先；两项留空时全局生效。"));scopeHint->setWordWrap(true);hotkeysPage->addRow(scopeHint);
    actionHotkeySearch_=new QLineEdit;actionHotkeySearch_->setObjectName("settingsActionHotkeySearch");actionHotkeySearch_->setPlaceholderText(QStringLiteral("搜索动作、ID、快捷键或进程…"));actionHotkeySearch_->setClearButtonEnabled(true);hotkeysPage->addRow(actionHotkeySearch_);
    actionHotkeys_=new QTableWidget(0,7);actionHotkeys_->setObjectName("settingsActionHotkeys");
    actionHotkeys_->setHorizontalHeaderLabels({QStringLiteral("动作"),QStringLiteral("快捷键"),QStringLiteral("进程白名单"),QStringLiteral("进程黑名单"),QStringLiteral("当前状态"),QStringLiteral("等待抬键"),QStringLiteral("动作参数")});
    actionHotkeys_->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);actionHotkeys_->horizontalHeader()->setStretchLastSection(true);
    actionHotkeys_->setColumnWidth(0,120);actionHotkeys_->setColumnWidth(1,145);actionHotkeys_->setColumnWidth(2,110);actionHotkeys_->setColumnWidth(3,110);
    actionHotkeys_->setMinimumHeight(280);actionHotkeys_->setSelectionBehavior(QAbstractItemView::SelectRows);actionHotkeys_->setSelectionMode(QAbstractItemView::SingleSelection);hotkeysPage->addRow(actionHotkeys_);
    auto* clearHotkey=new QPushButton(QStringLiteral("停用所选快捷键"));clearHotkey->setObjectName("settingsClearActionHotkey");hotkeysPage->addRow(clearHotkey);
    connect(clearHotkey,&QPushButton::clicked,this,[this]{const int row=actionHotkeys_->currentRow();if(row>=0)actionHotkeys_->item(row,1)->setText({});});
    auto* bindingTools=new QWidget;auto* bindingLayout=new QHBoxLayout(bindingTools);bindingLayout->setContentsMargins(0,0,0,0);
    auto* addBinding=new QPushButton(QStringLiteral("为所选动作添加一组"));addBinding->setObjectName("settingsAddActionHotkey");bindingLayout->addWidget(addBinding);
    auto* removeBinding=new QPushButton(QStringLiteral("移除所选组"));removeBinding->setObjectName("settingsRemoveActionHotkey");bindingLayout->addWidget(removeBinding);hotkeysPage->addRow(bindingTools);
    connect(addBinding,&QPushButton::clicked,this,[this]{
        const int row=actionHotkeys_->currentRow();if(row<0)return;
        const auto key=actionHotkeys_->item(row,0)->data(Qt::UserRole).toString();auto target=rowTargets_.value(key);int count=0;
        for(const auto& entry:rowTargets_)if(entry.actionId==target.actionId)++count;
        if(count>=64){status_->setText(QStringLiteral("每个动作最多 64 组快捷键。"));return;}
        target.binding=rowBinding(row);target.binding.combination.clear();target.additionalId=newId();
        const auto newKey=actionHotkeyKey(target.actionId,target.additionalId);appendHotkeyRow(newKey,target);filterActionHotkeys();
        actionHotkeys_->setCurrentCell(actionHotkeys_->rowCount()-1,1);actionHotkeys_->scrollToItem(actionHotkeys_->currentItem());actionHotkeys_->setFocus();
    });
    connect(removeBinding,&QPushButton::clicked,this,[this]{
        const int row=actionHotkeys_->currentRow();if(row<0)return;const auto key=actionHotkeys_->item(row,0)->data(Qt::UserRole).toString();
        if(rowTargets_.value(key).additionalId.isEmpty()){actionHotkeys_->item(row,1)->setText({});return;}
        rowTargets_.remove(key);actionHotkeys_->removeRow(row);
    });
    connect(actionHotkeySearch_,&QLineEdit::textChanged,this,&SettingsWindow::filterActionHotkeys);
    connect(actionHotkeys_,&QTableWidget::itemChanged,this,[this](QTableWidgetItem* item){if(item->column()<4||item->column()==6)filterActionHotkeys();});
    auto* circlePage=page();circleEditor_=new CircleSettingsEditor;circlePage->addRow(circleEditor_);
    connect(circleEditor_,&CircleSettingsEditor::manageRequested,this,[this]{if(apply())emit manageCircleRequested();});
    auto* gesturePage=page();gestureEditor_=new GestureSettingsEditor;gesturePage->addRow(gestureEditor_);
    connect(gestureEditor_,&GestureSettingsEditor::manageRequested,this,[this]{if(apply())emit manageGesturesRequested();});
    auto* capturePage=page();
    auto* captureHint=new QLabel(QStringLiteral("使用全局快捷键进入屏幕选区。截图会保存到当前配置目录下的 ScreenShot 文件夹。"));captureHint->setWordWrap(true);capturePage->addRow(captureHint);
    quickCaptureEnabled_=new QCheckBox(QStringLiteral("启用快速截图"));quickCaptureEnabled_->setObjectName("settingsQuickCaptureEnabled");capturePage->addRow(quickCaptureEnabled_);
    quickCaptureTrigger_=new QComboBox;quickCaptureTrigger_->setObjectName("settingsQuickCaptureTrigger");
    quickCaptureTrigger_->addItem(QStringLiteral("无"),QStringLiteral("none"));
    quickCaptureTrigger_->addItem(QStringLiteral("鼠标中键"),QStringLiteral("middle"));
    quickCaptureTrigger_->addItem(QStringLiteral("鼠标右键"),QStringLiteral("right"));
    quickCaptureTrigger_->addItem(QStringLiteral("鼠标侧键 X1"),QStringLiteral("x1"));
    quickCaptureTrigger_->addItem(QStringLiteral("鼠标侧键 X2"),QStringLiteral("x2"));
    capturePage->addRow(QStringLiteral("截图触发键"),quickCaptureTrigger_);
    quickCaptureAutoCopy_=new QCheckBox(QStringLiteral("截图后自动复制到剪贴板"));quickCaptureAutoCopy_->setObjectName("settingsQuickCaptureAutoCopy");capturePage->addRow(quickCaptureAutoCopy_);
    quickCaptureAutoSave_=new QCheckBox(QStringLiteral("截图后自动保存 PNG"));quickCaptureAutoSave_->setObjectName("settingsQuickCaptureAutoSave");capturePage->addRow(quickCaptureAutoSave_);
    quickCapturePinImage_=new QCheckBox(QStringLiteral("预览窗口置顶"));quickCapturePinImage_->setObjectName("settingsQuickCapturePinImage");capturePage->addRow(quickCapturePinImage_);
    quickCaptureAutoShowMenu_=new QCheckBox(QStringLiteral("截图后显示预览窗口"));quickCaptureAutoShowMenu_->setObjectName("settingsQuickCaptureAutoShowMenu");capturePage->addRow(quickCaptureAutoShowMenu_);
    quickCaptureAutoRunAction_=new QCheckBox(QStringLiteral("截图后运行动作"));quickCaptureAutoRunAction_->setObjectName("settingsQuickCaptureAutoRunAction");capturePage->addRow(quickCaptureAutoRunAction_);
    quickCaptureAction_=new QComboBox;quickCaptureAction_->setObjectName("settingsQuickCaptureAction");capturePage->addRow(QStringLiteral("截图后运行的动作"),quickCaptureAction_);
    quickCaptureAdornKey_=new QLineEdit;quickCaptureAdornKey_->setObjectName("settingsQuickCaptureAdornKey");quickCaptureAdornKey_->setPlaceholderText(QStringLiteral("可选，例如 Ctrl、Shift、F8"));capturePage->addRow(QStringLiteral("装饰快捷键"),quickCaptureAdornKey_);

    // Page 8: Automation Triggers (Text Commands, Extended Hotkeys, Auto Triggers)
    auto* autoPage=page();
    auto* autoHint=new QLabel(QStringLiteral("配置文本指令、扩展热键（双击/长按/组合序列）以及启动、周期、窗口、文件、进程、网络、会话、电源和系统变化事件自动触发规则。"));autoHint->setWordWrap(true);autoPage->addRow(autoHint);
    textCommandsEnabled_ = new QCheckBox(QStringLiteral("启用文本指令"));
    textCommandsEnabled_->setObjectName("settingsTextCommandsEnabled");
    textCommandsEnabled_->setChecked(true);
    autoPage->addRow(textCommandsEnabled_);
    textCommandDefaultKey_ = new QComboBox;
    textCommandDefaultKey_->setObjectName("settingsTextCommandDefaultKey");
    for (const auto* key : {"Tab", "Enter", "Space"})
        textCommandDefaultKey_->addItem(QString::fromLatin1(key), QString::fromLatin1(key));
    enableTextCommandKeyCapture(*textCommandDefaultKey_, QStringLiteral("Tab"));
    autoPage->addRow(QStringLiteral("默认触发键"), textCommandDefaultKey_);
    textCommandExcludedProcesses_ = new QLineEdit;
    textCommandExcludedProcesses_->setObjectName("settingsTextCommandExcludedProcesses");
    textCommandExcludedProcesses_->setPlaceholderText(QStringLiteral("例：notepad.exe;code.exe"));
    autoPage->addRow(QStringLiteral("排除进程"), textCommandExcludedProcesses_);
    textCommandsTable_=new QTableWidget(0,TextCommandColumnCount);textCommandsTable_->setObjectName("settingsTextCommands");
    textCommandsTable_->setHorizontalHeaderLabels({QStringLiteral("缩写 / 正则"),QStringLiteral("动作 ID"),
        QStringLiteral("替换文本"),QStringLiteral("生效进程"),QStringLiteral("启用"),QStringLiteral("触发键"),
        QStringLiteral("动作参数"),QStringLiteral("区分大小写"),QStringLiteral("正则"),QStringLiteral("传入第 1 组"),
        QStringLiteral("说明"),QStringLiteral("分组"),QStringLiteral("发送快捷键"),
        QStringLiteral("键入内容（按键 B）"),QStringLiteral("快速操作"),QStringLiteral("输入法开启时退格")});
    textCommandsTable_->horizontalHeader()->setStretchLastSection(true);textCommandsTable_->setMinimumHeight(110);
    auto* textHeader = textCommandsTable_->horizontalHeader();
    textHeader->moveSection(textHeader->visualIndex(Description), 1);
    textHeader->moveSection(textHeader->visualIndex(Group), 2);
    textHeader->moveSection(textHeader->visualIndex(QuickOperation), 3);
    textHeader->resizeSection(QuickOperation, 190);
    textCommandsTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    textCommandsTable_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    auto* tcFilters = new QWidget;
    auto* tcFilterLayout = new QHBoxLayout(tcFilters);
    tcFilterLayout->setContentsMargins(0, 0, 0, 0);
    textCommandSearch_ = new QLineEdit;
    textCommandSearch_->setObjectName("settingsTextCommandSearch");
    textCommandSearch_->setPlaceholderText(QStringLiteral("搜索缩写、说明、进程或操作"));
    textCommandSearch_->setClearButtonEnabled(true);
    tcFilterLayout->addWidget(textCommandSearch_, 1);
    textCommandGroup_ = new QComboBox;
    textCommandGroup_->setObjectName("settingsTextCommandGroup");
    textCommandGroup_->setAccessibleName(QStringLiteral("文本指令分组"));
    textCommandGroup_->setMaximumWidth(180);
    tcFilterLayout->addWidget(textCommandGroup_);
    textCommandCount_ = new QLabel;
    textCommandCount_->setObjectName("settingsTextCommandCount");
    tcFilterLayout->addWidget(textCommandCount_);
    autoPage->addRow(QStringLiteral("筛选"), tcFilters);
    autoPage->addRow(QStringLiteral("文本指令"),textCommandsTable_);
    auto* textHint = new QLabel(QStringLiteral("新规则使用默认触发键。动作参数留空时传入匹配文字，填 *NULL* 时传入空值。正则可用 {$1} 引用捕获组。"));
    textHint->setWordWrap(true);
    autoPage->addRow(textHint);
    auto* tcTools=new QWidget;auto* tcLayout=new QHBoxLayout(tcTools);tcLayout->setContentsMargins(0,0,0,0);
    auto* addTc=new QPushButton(QStringLiteral("添加文本指令"));addTc->setObjectName("settingsAddTextCommand");tcLayout->addWidget(addTc);
    auto* editTc = new QPushButton(QStringLiteral("编辑文本指令…"));
    editTc->setObjectName("settingsEditTextCommandButton");
    tcLayout->addWidget(editTc);
    auto* delTc=new QPushButton(QStringLiteral("删除文本指令"));delTc->setObjectName("settingsRemoveTextCommand");tcLayout->addWidget(delTc);
    auto* moveTc = new QPushButton(QStringLiteral("移动到分组"));
    moveTc->setObjectName("settingsMoveTextCommands");
    tcLayout->addWidget(moveTc);
    autoPage->addRow(tcTools);
    auto* tcFiles = new QWidget;
    auto* tcFileLayout = new QHBoxLayout(tcFiles);
    tcFileLayout->setContentsMargins(0, 0, 0, 0);
    auto* exportTc = new QPushButton(QStringLiteral("导出选中规则…"));
    exportTc->setObjectName("settingsExportTextCommands");
    tcFileLayout->addWidget(exportTc);
    auto* importTc = new QPushButton(QStringLiteral("导入规则包…"));
    importTc->setObjectName("settingsImportTextCommands");
    tcFileLayout->addWidget(importTc);
    auto* shareTc = new QPushButton(QStringLiteral("分享…"));
    shareTc->setObjectName("settingsShareTextCommands");
    tcFileLayout->addWidget(shareTc);
    auto* downloadTc = new QPushButton(QStringLiteral("从链接下载…"));
    downloadTc->setObjectName("settingsDownloadTextCommands");
    tcFileLayout->addWidget(downloadTc);
    connect(shareTc, &QPushButton::clicked, this, [this] { transferTextCommands(true); });
    connect(downloadTc, &QPushButton::clicked, this, [this] { transferTextCommands(false); });
    tcFileLayout->addStretch();
    autoPage->addRow(tcFiles);
    connect(exportTc, &QPushButton::clicked, this, &SettingsWindow::exportTextCommandSelection);
    connect(importTc, &QPushButton::clicked, this, &SettingsWindow::importTextCommandSelection);
    connect(textCommandSearch_, &QLineEdit::textChanged, this, &SettingsWindow::filterTextCommands);
    connect(textCommandGroup_, &QComboBox::currentIndexChanged, this, &SettingsWindow::filterTextCommands);
    connect(textCommandsTable_, &QTableWidget::itemChanged, this, [this](const QTableWidgetItem* item) {
        if (item->column() == Group) refreshTextCommandGroups();
        filterTextCommands();
    });
    connect(addTc,&QPushButton::clicked,this,[this]{
        TextCommandRule rule;
        rule.id = newId();
        rule.keyword = QStringLiteral(";cmd");
        rule.triggerKey = QStringLiteral("Default");
        rule.group = textCommandGroup_->currentData().toString();
        {
            const QSignalBlocker blocked(textCommandsTable_);
            appendTextCommand(rule);
        }
        textCommandSearch_->clear();
        refreshTextCommandGroups();
        textCommandsTable_->setCurrentCell(textCommandsTable_->rowCount() - 1, Keyword);
    });
    connect(delTc, &QPushButton::clicked, this, &SettingsWindow::removeSelectedTextCommands);
    connect(editTc, &QPushButton::clicked, this, [this] {
        const auto rows = selectedTextCommandRows();
        if (rows.size() == 1) editTextCommand(rows.constFirst());
        else setAutomationStatus(QStringLiteral("请选择一条要编辑的文本指令。"));
    });
    connect(moveTc, &QPushButton::clicked, this, &SettingsWindow::moveSelectedTextCommands);
    textCommandsTable_->setEditTriggers(QAbstractItemView::EditKeyPressed | QAbstractItemView::SelectedClicked);
    connect(textCommandsTable_, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        editTextCommand(row);
    });
    textCommandsTable_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(textCommandsTable_, &QTableWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        const auto index = textCommandsTable_->indexAt(pos);
        if (index.isValid() && !textCommandsTable_->selectionModel()->isRowSelected(index.row(), {}))
            textCommandsTable_->selectRow(index.row());
        const auto rows = selectedTextCommandRows();
        if (rows.isEmpty()) return;
        QMenu menu(textCommandsTable_);
        menu.setObjectName("settingsTextCommandMenu");
        auto* edit = menu.addAction(QStringLiteral("编辑…"));
        edit->setEnabled(rows.size() == 1);
        auto* move = menu.addAction(QStringLiteral("移动到分组…"));
        auto* share = menu.addAction(QStringLiteral("分享…"));
        auto* exportRules = menu.addAction(QStringLiteral("导出选中规则…"));
        menu.addSeparator();
        auto* remove = menu.addAction(QStringLiteral("删除"));
        const auto* chosen = menu.exec(textCommandsTable_->viewport()->mapToGlobal(pos));
        if (chosen == edit) editTextCommand(rows.constFirst());
        else if (chosen == move) moveSelectedTextCommands();
        else if (chosen == share) transferTextCommands(true);
        else if (chosen == exportRules) exportTextCommandSelection();
        else if (chosen == remove) removeSelectedTextCommands();
    });
    refreshTextCommandGroups();

    extendedHotkeysTable_=new QTableWidget(0,6);extendedHotkeysTable_->setObjectName("settingsExtendedHotkeys");
    extendedHotkeysTable_->setHorizontalHeaderLabels({QStringLiteral("类型(doubleTap/holdKey/keySequence)"),QStringLiteral("主键"),QStringLiteral("次键"),QStringLiteral("阈值ms"),QStringLiteral("动作ID"),QStringLiteral("启用")});
    extendedHotkeysTable_->horizontalHeader()->setStretchLastSection(true);extendedHotkeysTable_->setMinimumHeight(110);
    autoPage->addRow(QStringLiteral("扩展热键"),extendedHotkeysTable_);
    auto* ehTools=new QWidget;auto* ehLayout=new QHBoxLayout(ehTools);ehLayout->setContentsMargins(0,0,0,0);
    auto* addEh=new QPushButton(QStringLiteral("添加扩展热键"));addEh->setObjectName("settingsAddExtendedHotkey");ehLayout->addWidget(addEh);
    auto* delEh=new QPushButton(QStringLiteral("删除扩展热键"));delEh->setObjectName("settingsRemoveExtendedHotkey");ehLayout->addWidget(delEh);
    autoPage->addRow(ehTools);
    connect(addEh,&QPushButton::clicked,this,[this]{
        const int r=extendedHotkeysTable_->rowCount();extendedHotkeysTable_->insertRow(r);
        extendedHotkeysTable_->setItem(r,0,new QTableWidgetItem(QStringLiteral("doubleTap")));
        extendedHotkeysTable_->setItem(r,1,new QTableWidgetItem(QStringLiteral("Ctrl")));
        extendedHotkeysTable_->setItem(r,2,new QTableWidgetItem(QString()));
        extendedHotkeysTable_->setItem(r,3,new QTableWidgetItem(QStringLiteral("350")));
        extendedHotkeysTable_->setItem(r,4,new QTableWidgetItem(QString()));
        auto* en=new QTableWidgetItem;en->setFlags((en->flags()|Qt::ItemIsUserCheckable)&~Qt::ItemIsEditable);en->setCheckState(Qt::Checked);extendedHotkeysTable_->setItem(r,5,en);
        extendedHotkeysTable_->item(r,0)->setData(Qt::UserRole,newId());
    });
    connect(delEh,&QPushButton::clicked,this,[this]{const int r=extendedHotkeysTable_->currentRow();if(r>=0)extendedHotkeysTable_->removeRow(r);});

    autoTriggersTable_=new QTableWidget(0,7);autoTriggersTable_->setObjectName("settingsAutoTriggers");
    autoTriggersTable_->setHorizontalHeaderLabels({QStringLiteral("名称"),QStringLiteral("类型(startup/interval/dailyTime/windowActivated/clipboardChanged/fileModified/processStarted/processExited/networkConnected/networkDisconnected/sessionSwitch/sessionLock/sessionUnlock/sessionLogon/sessionLogoff/powerResume/powerSuspend/sessionEnding/displaySettingsChanged/userPreferenceChanged)"),QStringLiteral("周期秒"),QStringLiteral("时间HH:mm"),QStringLiteral("匹配目标"),QStringLiteral("动作ID"),QStringLiteral("启用")});
    autoTriggersTable_->horizontalHeader()->setStretchLastSection(true);autoTriggersTable_->setMinimumHeight(110);
    autoPage->addRow(QStringLiteral("自动与事件触发"),autoTriggersTable_);
    auto* atTools=new QWidget;auto* atLayout=new QHBoxLayout(atTools);atLayout->setContentsMargins(0,0,0,0);
    auto* addAt=new QPushButton(QStringLiteral("添加自动触发"));addAt->setObjectName("settingsAddAutoTrigger");atLayout->addWidget(addAt);
    auto* delAt=new QPushButton(QStringLiteral("删除自动触发"));delAt->setObjectName("settingsRemoveAutoTrigger");atLayout->addWidget(delAt);
    auto* saveAuto=new QPushButton(QStringLiteral("保存并生效自动化规则"));saveAuto->setObjectName("settingsSaveAutomation");saveAuto->setProperty("accentRole","primary");atLayout->addWidget(saveAuto);
    autoPage->addRow(atTools);
    connect(addAt,&QPushButton::clicked,this,[this]{
        const int r=autoTriggersTable_->rowCount();autoTriggersTable_->insertRow(r);
        autoTriggersTable_->setItem(r,0,new QTableWidgetItem(QStringLiteral("新触发规则")));
        autoTriggersTable_->setItem(r,1,new QTableWidgetItem(QStringLiteral("sessionLock")));
        autoTriggersTable_->setItem(r,2,new QTableWidgetItem(QStringLiteral("60")));
        autoTriggersTable_->setItem(r,3,new QTableWidgetItem(QStringLiteral("09:00")));
        autoTriggersTable_->setItem(r,4,new QTableWidgetItem(QString()));
        autoTriggersTable_->setItem(r,5,new QTableWidgetItem(QString()));
        auto* en=new QTableWidgetItem;en->setFlags((en->flags()|Qt::ItemIsUserCheckable)&~Qt::ItemIsEditable);en->setCheckState(Qt::Checked);autoTriggersTable_->setItem(r,6,en);
        autoTriggersTable_->item(r,0)->setData(Qt::UserRole,newId());
    });
    connect(delAt,&QPushButton::clicked,this,[this]{const int r=autoTriggersTable_->currentRow();if(r>=0)autoTriggersTable_->removeRow(r);});
    connect(saveAuto,&QPushButton::clicked,this,[this]{
        const auto config = pendingAutomationConfig();
        for (const auto& rule : config.textCommands) {
            const auto error = validateTextCommand(rule);
            if (!error.isEmpty()) {
                setAutomationStatus(QStringLiteral("文本指令“%1”有误：%2").arg(rule.keyword, error));
                return;
            }
        }
        emit automationConfigChanged(config);
    });

    // Page 9: Floating Windows Manager
    auto* floatPage=page();
    auto* floatHint=new QLabel(QStringLiteral("管理桌面悬浮动作按钮、文本便签与触发浮标。可绑定目标进程、调整坐标尺寸与不透明度，拖动悬浮窗会自动保存位置。"));floatHint->setWordWrap(true);floatPage->addRow(floatHint);
    floatingTable_=new QTableWidget(0,8);floatingTable_->setObjectName("settingsFloatingWidgets");
    floatingTable_->setHorizontalHeaderLabels({QStringLiteral("标题"),QStringLiteral("类型(actionButton/textNote/triggerOrb/actionGrid)"),QStringLiteral("动作ID(宫格用;分隔,|列数)"),QStringLiteral("绑定进程"),QStringLiteral("位置X,Y"),QStringLiteral("尺寸W,H"),QStringLiteral("不透明度"),QStringLiteral("置顶")});
    floatingTable_->horizontalHeader()->setStretchLastSection(true);floatingTable_->setMinimumHeight(200);
    floatPage->addRow(floatingTable_);
    auto* flTools=new QWidget;auto* flLayout=new QHBoxLayout(flTools);flLayout->setContentsMargins(0,0,0,0);
    auto* addFl=new QPushButton(QStringLiteral("新建悬浮窗"));addFl->setObjectName("settingsAddFloating");flLayout->addWidget(addFl);
    auto* delFl=new QPushButton(QStringLiteral("删除悬浮窗"));delFl->setObjectName("settingsRemoveFloating");flLayout->addWidget(delFl);
    auto* saveFl=new QPushButton(QStringLiteral("保存并刷新悬浮窗"));saveFl->setObjectName("settingsSaveFloating");saveFl->setProperty("accentRole","primary");flLayout->addWidget(saveFl);
    floatPage->addRow(flTools);
    connect(addFl,&QPushButton::clicked,this,[this]{
        const int r=floatingTable_->rowCount();floatingTable_->insertRow(r);
        floatingTable_->setItem(r,0,new QTableWidgetItem(QStringLiteral("悬浮按钮")));
        floatingTable_->setItem(r,1,new QTableWidgetItem(QStringLiteral("actionButton")));
        floatingTable_->setItem(r,2,new QTableWidgetItem(QString()));
        floatingTable_->setItem(r,3,new QTableWidgetItem(QString()));
        floatingTable_->setItem(r,4,new QTableWidgetItem(QStringLiteral("120,120")));
        floatingTable_->setItem(r,5,new QTableWidgetItem(QStringLiteral("104,42")));
        floatingTable_->setItem(r,6,new QTableWidgetItem(QStringLiteral("92")));
        auto* top=new QTableWidgetItem;top->setFlags((top->flags()|Qt::ItemIsUserCheckable)&~Qt::ItemIsEditable);top->setCheckState(Qt::Checked);floatingTable_->setItem(r,7,top);
        floatingTable_->item(r,0)->setData(Qt::UserRole,newId());
    });
    connect(delFl,&QPushButton::clicked,this,[this]{const int r=floatingTable_->currentRow();if(r>=0)floatingTable_->removeRow(r);});
    connect(saveFl,&QPushButton::clicked,this,[this]{emit floatingConfigsChanged(pendingFloatingConfigs());});

    // Page 10: Backup, Recycle Bin, Action Packages & Auto-Start
    auto* maintPage=page();
    autoStart_=new QCheckBox(QStringLiteral("随 Windows 开机自动启动 ActionPanel（写入当前用户启动项）"));autoStart_->setObjectName("settingsAutoStart");maintPage->addRow(autoStart_);
    connect(autoStart_,&QCheckBox::toggled,this,[this](bool checked){if(!loading_)emit autoStartToggled(checked);});
    auto* pkgTools=new QWidget;auto* pkgLayout=new QHBoxLayout(pkgTools);pkgLayout->setContentsMargins(0,0,0,0);
    auto* exportPkg=new QPushButton(QStringLiteral("导出动作包 (.apkg.json)…"));exportPkg->setObjectName("settingsExportPackage");pkgLayout->addWidget(exportPkg);
    auto* importPkg=new QPushButton(QStringLiteral("导入动作包 (.apkg.json)…"));importPkg->setObjectName("settingsImportPackage");pkgLayout->addWidget(importPkg);
    maintPage->addRow(QStringLiteral("动作包"),pkgTools);
    connect(exportPkg,&QPushButton::clicked,this,&SettingsWindow::exportPackageRequested);
    connect(importPkg,&QPushButton::clicked,this,&SettingsWindow::importPackageRequested);

    backupList_=new QListWidget;backupList_->setObjectName("settingsBackupList");backupList_->setMinimumHeight(105);
    maintPage->addRow(QStringLiteral("配置备份列表"),backupList_);
    auto* bkTools=new QWidget;auto* bkLayout=new QHBoxLayout(bkTools);bkLayout->setContentsMargins(0,0,0,0);
    auto* createBk=new QPushButton(QStringLiteral("立即备份当前配置"));createBk->setObjectName("settingsCreateBackup");createBk->setProperty("accentRole","primary");bkLayout->addWidget(createBk);
    auto* restoreBk=new QPushButton(QStringLiteral("恢复所选备份"));restoreBk->setObjectName("settingsRestoreBackup");bkLayout->addWidget(restoreBk);
    maintPage->addRow(bkTools);
    connect(createBk,&QPushButton::clicked,this,&SettingsWindow::createBackupRequested);
    connect(restoreBk,&QPushButton::clicked,this,[this]{if(auto* item=backupList_->currentItem())emit restoreBackupRequested(item->data(Qt::UserRole).toString());});

    recycleList_=new QListWidget;recycleList_->setObjectName("settingsRecycleList");recycleList_->setMinimumHeight(105);
    maintPage->addRow(QStringLiteral("动作回收站"),recycleList_);
    auto* rcTools=new QWidget;auto* rcLayout=new QHBoxLayout(rcTools);rcLayout->setContentsMargins(0,0,0,0);
    auto* restoreRc=new QPushButton(QStringLiteral("恢复所选动作"));restoreRc->setObjectName("settingsRestoreRecycled");rcLayout->addWidget(restoreRc);
    auto* purgeRc=new QPushButton(QStringLiteral("清空回收站"));purgeRc->setObjectName("settingsPurgeRecycle");rcLayout->addWidget(purgeRc);
    maintPage->addRow(rcTools);
    connect(restoreRc,&QPushButton::clicked,this,[this]{if(auto* item=recycleList_->currentItem())emit restoreRecycledRequested(item->data(Qt::UserRole).toString());});
    connect(purgeRc,&QPushButton::clicked,this,&SettingsWindow::purgeRecycleRequested);

    // Page 11: Built-in Interactive Configuration & Usage Guide (zero-database)
    auto* guideWidget=new QWidget;guideWidget->setObjectName("settingsGuidePage");
    auto* guideLayout=new QVBoxLayout(guideWidget);guideLayout->setContentsMargins(6,4,6,4);guideLayout->setSpacing(8);
    auto* navRow=new QHBoxLayout;navRow->setSpacing(6);
    for(const auto& sec:configGuideSections()){
        auto* pill=new QPushButton(sec.badge+QLatin1Char(' ')+sec.title);
        pill->setObjectName(QStringLiteral("guideJump_")+sec.anchor);
        pill->setProperty("guidePill",true);
        connect(pill,&QPushButton::clicked,this,[this,anchor=sec.anchor]{if(guideBrowser_)guideBrowser_->scrollToAnchor(anchor);});
        navRow->addWidget(pill);
    }
    navRow->addStretch();
    guideLayout->addLayout(navRow);
    auto* guideToolRow=new QHBoxLayout;guideToolRow->setSpacing(8);
    guideSearch_=new QLineEdit;guideSearch_->setObjectName("settingsGuideSearch");
    guideSearch_->setPlaceholderText(QStringLiteral("🔍 在教程中检索关键词（如：毛玻璃、快捷键、备份、悬浮窗、回收站）…"));
    guideSearch_->setClearButtonEnabled(true);
    guideToolRow->addWidget(guideSearch_,1);
    auto* findNext=new QPushButton(QStringLiteral("查找下一处"));findNext->setObjectName("settingsGuideFind");
    guideToolRow->addWidget(findNext);
    auto* guideOpenData=new QPushButton(QStringLiteral("📂 打开配置目录"));guideOpenData->setObjectName("settingsGuideOpenData");guideOpenData->setProperty("accentRole","accent");
    guideToolRow->addWidget(guideOpenData);
    guideLayout->addLayout(guideToolRow);
    guideBrowser_=new QTextBrowser;guideBrowser_->setObjectName("settingsGuideBrowser");
    guideBrowser_->setOpenExternalLinks(true);
    guideBrowser_->setHtml(configGuideHtml());
    guideLayout->addWidget(guideBrowser_,1);
    const auto doGuideFind=[this]{
        const QString q=guideSearch_->text().trimmed();
        if(q.isEmpty())return;
        if(!guideBrowser_->find(q)){
            guideBrowser_->moveCursor(QTextCursor::Start);
            guideBrowser_->find(q);
        }
    };
    connect(findNext,&QPushButton::clicked,this,doGuideFind);
    connect(guideSearch_,&QLineEdit::returnPressed,this,doGuideFind);
    connect(guideOpenData,&QPushButton::clicked,this,&SettingsWindow::openDataRequested);
    content_->addWidget(guideWidget);

    // Page 12: Enhanced Triggers, Sync, Remote Dashboard, Privacy & Vault
    auto* ecoPage=page();
    selectionAssistEnabled_=new QCheckBox(QStringLiteral("启用划词菜单和左键快捷操作（拖选后按 C/X/V/A/S/D/R/B/Z/I/U、CapsLock 或 X1/X2）"));
    selectionAssistEnabled_->setObjectName("settingsSelectionAssist");ecoPage->addRow(selectionAssistEnabled_);
    auto* assistLabel = new QLabel(QStringLiteral("左键辅助规则支持按下操作、长按操作和进程覆盖。右键可用于复制或粘贴，侧键用于粘贴。"));
    assistLabel->setWordWrap(true); ecoPage->addRow(assistLabel);
    leftButtonAssistTable_ = new QTableWidget(0, 7);
    leftButtonAssistTable_->setObjectName("settingsLeftButtonAssistRules");
    leftButtonAssistTable_->setHorizontalHeaderLabels({QStringLiteral("启用"), QStringLiteral("按键"), QStringLiteral("按下操作"), QStringLiteral("长按操作"), QStringLiteral("长按毫秒"), QStringLiteral("进程覆盖"), QStringLiteral("保留原按键")});
    leftButtonAssistTable_->horizontalHeader()->setStretchLastSection(true);
    leftButtonAssistTable_->setItemDelegate(new QStyledItemDelegate(leftButtonAssistTable_));
    leftButtonAssistTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    leftButtonAssistTable_->setMinimumHeight(180); ecoPage->addRow(leftButtonAssistTable_);
    connect(leftButtonAssistTable_, &QTableWidget::cellDoubleClicked, this,
            [this](int row, int column) { editLeftButtonAssistAction(row, column); });
    auto* assistButtons = new QHBoxLayout;
    auto* addAssist = new QPushButton(QStringLiteral("添加辅助按键"));
    auto* removeAssist = new QPushButton(QStringLiteral("删除选中"));
    auto* resetAssist = new QPushButton(QStringLiteral("恢复默认"));
    assistButtons->addWidget(addAssist); assistButtons->addWidget(removeAssist); assistButtons->addWidget(resetAssist); assistButtons->addStretch();
    ecoPage->addRow(assistButtons);
    connect(addAssist, &QPushButton::clicked, this, [this] {
        const int row = leftButtonAssistTable_->rowCount(); leftButtonAssistTable_->insertRow(row);
        auto* enabled = new QCheckBox; enabled->setChecked(true); leftButtonAssistTable_->setCellWidget(row, 0, enabled);
        enabled->setProperty("leftButtonAssistRuleId", QStringLiteral("rule-") + QUuid::createUuid().toString(QUuid::WithoutBraces));
        auto* key = new QLineEdit(QStringLiteral("C")); leftButtonAssistTable_->setCellWidget(row, 1, key);
        auto* press = new QLineEdit(QStringLiteral("keystroke:Ctrl+C")); leftButtonAssistTable_->setCellWidget(row, 2, press);
        press->setProperty("leftButtonAssistActionColumn", 2); press->installEventFilter(this);
        auto* hold = new QLineEdit; leftButtonAssistTable_->setCellWidget(row, 3, hold);
        hold->setProperty("leftButtonAssistActionColumn", 3); hold->installEventFilter(this);
        auto* ms = new QSpinBox; ms->setRange(100, 5000); ms->setValue(700); leftButtonAssistTable_->setCellWidget(row, 4, ms);
        auto* process = new QLineEdit; process->setPlaceholderText(QStringLiteral("留空为全局，多个进程用 ; 分隔")); leftButtonAssistTable_->setCellWidget(row, 5, process);
        auto* preserve = new QCheckBox; leftButtonAssistTable_->setCellWidget(row, 6, preserve);
    });
    connect(removeAssist, &QPushButton::clicked, this, [this] { if (leftButtonAssistTable_->currentRow() >= 0) leftButtonAssistTable_->removeRow(leftButtonAssistTable_->currentRow()); });
    connect(resetAssist, &QPushButton::clicked, this, [this] { populateLeftButtonAssistRules(defaultLeftButtonAssistRules()); });
    leftButtonAssistExcludedProcesses_ = new QLineEdit;
    leftButtonAssistExcludedProcesses_->setObjectName("settingsLeftButtonAssistExcludedProcesses");
    leftButtonAssistExcludedProcesses_->setPlaceholderText(QStringLiteral("例如 Photoshop；多个进程用 ; 分隔"));
    ecoPage->addRow(QStringLiteral("左键辅助黑名单"), leftButtonAssistExcludedProcesses_);
    auto* panelLink=new QPushButton(QStringLiteral("设置鼠标侧键…"));
    panelLink->setObjectName("settingsPanelMouseLink");
    ecoPage->addRow(panelLink);
    connect(panelLink,&QPushButton::clicked,this,[this]{selectPageByIdentifier("settings-panelpopupsettings");});
    edgeHotCorner_=new QCheckBox(QStringLiteral("启用屏幕左边缘热角触碰唤出动作面板"));
    edgeHotCorner_->setObjectName("settingsEdgeHotCorner");ecoPage->addRow(edgeHotCorner_);
    auto* searchSettings = new QPushButton(QStringLiteral("搜索框设置…"));
    searchSettings->setObjectName("settingsSearchLink");
    ecoPage->addRow(QStringLiteral("超级搜索"),searchSettings);
    connect(searchSettings,&QPushButton::clicked,this,[this]{openSection(Section::SuperSearch);});
    clipboardExcludedProcesses_=new QLineEdit;clipboardExcludedProcesses_->setObjectName("settingsClipboardBlacklist");
    clipboardExcludedProcesses_->setPlaceholderText(QStringLiteral("keepass;keepassxc;1password;bitwarden"));
    ecoPage->addRow(QStringLiteral("剪贴板隐私排除进程"),clipboardExcludedProcesses_);
    auto* openSync = new QPushButton(QStringLiteral("数据同步与历史…"));
    openSync->setObjectName("settingsOpenSync");
    ecoPage->addRow(QStringLiteral("文件夹双向同步"),openSync);
    connect(openSync,&QPushButton::clicked,this,[this]{ openSection(Section::SyncFolder); });
    remoteDashboardEnabled_=new QCheckBox(QStringLiteral("启用局域网手机遥控服务（启动后手机浏览器访问本机 IP:端口 即可触控动作）"));
    remoteDashboardEnabled_->setObjectName("settingsRemoteEnabled");ecoPage->addRow(remoteDashboardEnabled_);
    auto* remoteRow=new QWidget;auto* remoteLayout=new QHBoxLayout(remoteRow);remoteLayout->setContentsMargins(0,0,0,0);
    remoteDashboardPort_=new QSpinBox;remoteDashboardPort_->setObjectName("settingsRemotePort");remoteDashboardPort_->setRange(1024,65535);remoteDashboardPort_->setValue(18688);
    remoteLayout->addWidget(new QLabel(QStringLiteral("端口")));remoteLayout->addWidget(remoteDashboardPort_);
    remoteDashboardToken_=new QLineEdit;remoteDashboardToken_->setObjectName("settingsRemoteToken");remoteDashboardToken_->setPlaceholderText(QStringLiteral("可选访问令牌 Token（留空免鉴权）"));
    remoteDashboardToken_->setEchoMode(QLineEdit::Password);
    remoteLayout->addWidget(remoteDashboardToken_,1);
    ecoPage->addRow(QStringLiteral("局域网遥控参数"),remoteRow);
    autoCheckUpdates_=new QCheckBox(QStringLiteral("启动时自动检测新版本（发现新版本后提示一键镜像下载并自动更新）"));
    autoCheckUpdates_->setObjectName("settingsAutoCheckUpdates");ecoPage->addRow(autoCheckUpdates_);
    auto* mirrorRow=new QWidget;auto* mirrorLayout=new QHBoxLayout(mirrorRow);mirrorLayout->setContentsMargins(0,0,0,0);
    updateMirrorMode_=new QComboBox;updateMirrorMode_->setObjectName("settingsUpdateMirrorMode");
    updateMirrorMode_->addItem(QStringLiteral("智能镜像加速（自动故障转移至直连）"),QStringLiteral("auto"));
    updateMirrorMode_->addItem(QStringLiteral("ghfast.top 镜像优先"),QStringLiteral("ghfast"));
    updateMirrorMode_->addItem(QStringLiteral("gh-proxy.com 镜像优先"),QStringLiteral("ghproxy"));
    updateMirrorMode_->addItem(QStringLiteral("GitHub 官方直连"),QStringLiteral("direct"));
    updateMirrorMode_->addItem(QStringLiteral("自定义镜像前缀"),QStringLiteral("custom"));
    mirrorLayout->addWidget(updateMirrorMode_);
    updateCustomMirror_=new QLineEdit;updateCustomMirror_->setObjectName("settingsUpdateCustomMirror");
    updateCustomMirror_->setPlaceholderText(QStringLiteral("自定义镜像前缀，如 https://mirror.example.com/"));
    mirrorLayout->addWidget(updateCustomMirror_,1);
    ecoPage->addRow(QStringLiteral("自动更新镜像源"),mirrorRow);
    auto* ecoTools=new QWidget;auto* ecoToolLayout=new QHBoxLayout(ecoTools);ecoToolLayout->setContentsMargins(0,0,0,0);
    auto* openVault=new QPushButton(QStringLiteral("🔐 凭据加密保险箱…"));openVault->setObjectName("settingsOpenVault");ecoToolLayout->addWidget(openVault);
    auto* openSuper=new QPushButton(QStringLiteral("🔎 打开超级搜索框"));openSuper->setObjectName("settingsOpenSuperSearch");ecoToolLayout->addWidget(openSuper);
    auto* checkUpd=new QPushButton(QStringLiteral("🔄 检查并自动更新"));checkUpd->setObjectName("settingsCheckUpdates");checkUpd->setProperty("accentRole","primary");ecoToolLayout->addWidget(checkUpd);
    ecoToolLayout->addStretch();
    ecoPage->addRow(QStringLiteral("快捷工具"),ecoTools);
    connect(openVault,&QPushButton::clicked,this,&SettingsWindow::openVaultRequested);
    connect(openSuper,&QPushButton::clicked,this,&SettingsWindow::openSuperSearchRequested);
    connect(checkUpd,&QPushButton::clicked,this,&SettingsWindow::checkUpdatesRequested);

    auto* wsPage = page();
    wsPage->setVerticalSpacing(10);
    auto* phoneTitle = new QLabel(QStringLiteral("手机浏览器遥控"));
    auto* wsTitle = new QLabel(QStringLiteral("WebSocket 服务"));
    auto wsFont = wsTitle->font();
    wsFont.setPointSize(14);
    wsFont.setBold(true);
    phoneTitle->setFont(wsFont);
    wsPage->addRow(phoneTitle);
    remoteStatus_ = new QLabel(QStringLiteral("遥控服务已停止"));
    remoteStatus_->setObjectName("settingsRemoteStatus");
    remoteStatus_->setTextFormat(Qt::PlainText);
    remoteStatus_->setWordWrap(true);
    wsPage->addRow(remoteStatus_);
    auto* phoneActions = new QHBoxLayout;
    remoteConnect_ = new QPushButton(QStringLiteral("扫码连接"));
    remoteConnect_->setObjectName("settingsRemoteConnect");
    remoteConnect_->setEnabled(false);
    connect(remoteConnect_,&QPushButton::clicked,this,&SettingsWindow::phoneConnectionRequested);
    phoneActions->addWidget(remoteConnect_);
    remoteCopy_ = new QPushButton(QStringLiteral("复制连接地址"));
    remoteCopy_->setObjectName("settingsRemoteCopy");
    remoteCopy_->setToolTip(QStringLiteral("如已设置访问令牌，复制的链接会包含令牌。"));
    remoteCopy_->setEnabled(false);
    connect(remoteCopy_,&QPushButton::clicked,this,&SettingsWindow::copyRemoteAddressRequested);
    phoneActions->addWidget(remoteCopy_);
    auto* configure = new QPushButton(QStringLiteral("遥控设置…"));
    configure->setObjectName("settingsRemoteConfigure");
    phoneActions->addWidget(configure);
    phoneActions->addStretch();
    wsPage->addRow(phoneActions);
    connect(configure,&QPushButton::clicked,this,[this] {
        if (!selectPageByIdentifier("ecosystem")) return;
        remoteDashboardEnabled_->setFocus();
        if (auto* scroll = qobject_cast<QScrollArea*>(content_->currentWidget()))
            scroll->ensureWidgetVisible(remoteDashboardPort_);
    });
    wsTitle->setFont(wsFont);
    wsPage->addRow(wsTitle);
    webSocketEnabled_ = new ServiceSwitch(QStringLiteral("启用 WebSocket 服务"));
    webSocketEnabled_->setObjectName("settingsWebSocketEnabled");
    wsPage->addRow(webSocketEnabled_);
    wsPage->addRow(new QLabel(QStringLiteral("端口")));
    webSocketPort_ = new QSpinBox;
    webSocketPort_->setObjectName("settingsWebSocketPort");
    webSocketPort_->setRange(1,65535);
    webSocketPort_->setFixedWidth(220);
    wsPage->addRow(webSocketPort_);
    auto* endpoint = new QLabel;
    endpoint->setObjectName("settingsWebSocketEndpoint");
    endpoint->setTextInteractionFlags(Qt::TextSelectableByMouse);
    endpoint->setWordWrap(true);
    wsPage->addRow(endpoint);
    wsPage->addRow(new QLabel(QStringLiteral("验证码")));
    webSocketCode_ = new QLineEdit;
    webSocketCode_->setObjectName("settingsWebSocketCode");
    webSocketCode_->setEchoMode(QLineEdit::Password);
    webSocketCode_->setPlaceholderText(QStringLiteral("本机客户端可留空"));
    webSocketCode_->setFixedWidth(220);
    wsPage->addRow(webSocketCode_);
    auto* codeHint = new QLabel(QStringLiteral("网页连接、局域网连接和写入剪贴板需要验证码。验证码保存在本地配置中，请勿使用账号密码。"));
    codeHint->setWordWrap(true);
    wsPage->addRow(codeHint);
    webSocketSecure_ = new ServiceSwitch(QStringLiteral("启用安全连接 (wss)"));
    webSocketSecure_->setObjectName("settingsWebSocketSecure");
    wsPage->addRow(webSocketSecure_);
    webSocketLan_ = new ServiceSwitch(QStringLiteral("允许局域网连接（监听所有 IPv4 网卡）"));
    webSocketLan_->setObjectName("settingsWebSocketLan");
    wsPage->addRow(webSocketLan_);
    webSocketClipboard_ = new ServiceSwitch(QStringLiteral("允许已验证的客户端写入剪贴板"));
    webSocketClipboard_->setObjectName("settingsWebSocketClipboard");
    webSocketClipboard_->setToolTip(QStringLiteral("需设置验证码。客户端可替换剪贴板中的内容。"));
    wsPage->addRow(webSocketClipboard_);
    webSocketPaste_ = new ServiceSwitch(QStringLiteral("允许粘贴文本和图片到当前窗口"));
    webSocketPaste_->setObjectName("settingsWebSocketPaste");
    webSocketPaste_->setToolTip(QStringLiteral("写入剪贴板后向当前前台窗口发送 Ctrl+V。"));
    wsPage->addRow(webSocketPaste_);
    webSocketPaste_->hide();
    connect(webSocketClipboard_,&QCheckBox::toggled,this,[this](bool enabled) {
        webSocketPaste_->setVisible(enabled);
        if (!enabled) webSocketPaste_->setChecked(false);
    });
    webSocketReceiveFiles_ = new ServiceSwitch(QStringLiteral("允许已验证的客户端发送文件"));
    webSocketReceiveFiles_->setObjectName("settingsWebSocketReceiveFiles");
    wsPage->addRow(webSocketReceiveFiles_);
    auto* receiveOptions = new QWidget;
    auto* receiveBox = new QVBoxLayout(receiveOptions);
    receiveBox->setContentsMargins(0,0,0,0);
    auto* receiveLine = new QHBoxLayout;
    receiveLine->addWidget(new QLabel(QStringLiteral("接收目录")));
    webSocketReceiveFolder_ = new QLineEdit;
    webSocketReceiveFolder_->setObjectName("settingsWebSocketReceiveFolder");
    webSocketReceiveFolder_->setPlaceholderText(QDir::toNativeSeparators(WebSocketService::defaultReceiveFolder()));
    receiveLine->addWidget(webSocketReceiveFolder_,1);
    auto* browse = new QPushButton(QStringLiteral("浏览…"));
    browse->setObjectName("settingsWebSocketBrowse");
    receiveLine->addWidget(browse);
    receiveBox->addLayout(receiveLine);
    auto* receiveHint = new QLabel(QStringLiteral("留空使用文档下的 ActionPanel/_recv。单个文件最多 200 MB，保存时自动添加时间戳。"));
    receiveHint->setWordWrap(true);
    receiveBox->addWidget(receiveHint);
    wsPage->addRow(receiveOptions);
    receiveOptions->hide();
    connect(webSocketReceiveFiles_,&QCheckBox::toggled,receiveOptions,&QWidget::setVisible);
    connect(browse,&QPushButton::clicked,this,[this] {
        const auto folder = QFileDialog::getExistingDirectory(this,QStringLiteral("选择文件接收目录"),
            webSocketReceiveFolder_->text().isEmpty() ? WebSocketService::defaultReceiveFolder()
                                                    : webSocketReceiveFolder_->text());
        if (!folder.isEmpty()) webSocketReceiveFolder_->setText(QDir::toNativeSeparators(folder));
    });
    auto* hint = new QLabel;
    hint->setWordWrap(true);
    wsPage->addRow(hint);
    webSocketStatus_ = new QLabel(QStringLiteral("服务已停止"));
    webSocketStatus_->setObjectName("settingsWebSocketStatus");
    webSocketStatus_->setWordWrap(true);
    wsPage->addRow(webSocketStatus_);
    auto* certRow = new QWidget;
    certRow->setObjectName("settingsWebSocketCertificate");
    auto* certBox = new QVBoxLayout(certRow);
    certBox->setContentsMargins(0,0,0,0);
    webSocketFingerprint_ = new QLabel;
    webSocketFingerprint_->setObjectName("settingsWebSocketFingerprint");
    webSocketFingerprint_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    webSocketFingerprint_->setWordWrap(true);
    certBox->addWidget(webSocketFingerprint_);
    auto* certButtons = new QHBoxLayout;
    auto* copy = new QPushButton(QStringLiteral("复制指纹"));
    copy->setObjectName("settingsWebSocketCopyFingerprint");
    auto* exportCert = new QPushButton(QStringLiteral("导出公钥证书…"));
    exportCert->setObjectName("settingsWebSocketExport");
    certButtons->addWidget(copy);
    certButtons->addWidget(exportCert);
    certButtons->addStretch();
    certBox->addLayout(certButtons);
    wsPage->addRow(certRow);
    certRow->hide();
    connect(copy,&QPushButton::clicked,this,[this] {
        if (webSocketCertificate_.isEmpty()) return;
        QApplication::clipboard()->setText(QString::fromLatin1(
            QSslCertificate(webSocketCertificate_).digest(QCryptographicHash::Sha256).toHex().toUpper()));
    });
    connect(exportCert,&QPushButton::clicked,this,[this] {
        const auto pem = webSocketCertificate_;
        if (pem.isEmpty()) return;
        const auto path = QFileDialog::getSaveFileName(this,QStringLiteral("导出 WSS 公钥证书"),
                                                       "ActionPanel.crt",QStringLiteral("PEM 证书 (*.crt *.pem)"));
        if (path.isEmpty()) return;
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(pem)!=pem.size() || !file.commit())
            status_->setText(QStringLiteral("证书导出失败，%1").arg(file.errorString()));
        else status_->setText(QStringLiteral("已导出公钥证书。"));
    });
    const auto updateEndpoint = [this,endpoint,hint] {
        const bool secure = webSocketSecure_->isChecked();
        const auto scheme = secure ? QStringLiteral("wss") : QStringLiteral("ws");
        QStringList urls;
        for (const auto& ip : webSocketAddresses(webSocketLan_->isChecked()))
            urls.append(QStringLiteral("%1://%2:%3/ws").arg(scheme,ip).arg(webSocketPort_->value()));
        endpoint->setText(urls.join('\n'));
        hint->setText(secure
            ? QStringLiteral("应用后自动生成本机证书。连接前请在客户端核对指纹并信任该证书。")
            : QStringLiteral("ws 使用明文传输。请仅在可信网络中使用。"));
    };
    connect(webSocketLan_, &QCheckBox::toggled, this, updateEndpoint);
    connect(webSocketSecure_, &QCheckBox::toggled, this, updateEndpoint);
    connect(webSocketPort_, &QSpinBox::valueChanged, this, updateEndpoint);
    updateEndpoint();

    auto* syncPage = page();
    auto* syncHeader = new QHBoxLayout;
    syncStatus_ = new QLabel(QStringLiteral("尚未同步"));
    syncStatus_->setTextFormat(Qt::PlainText);
    syncStatus_->setObjectName("settingsSyncStatus");
    syncStatus_->setWordWrap(true);
    syncHeader->addWidget(syncStatus_, 1);
    syncNow_ = new QPushButton(QStringLiteral("立即同步(&S)"));
    syncNow_->setObjectName("settingsSyncNow");
    syncNow_->setProperty("accentRole","primary");
    syncHeader->addWidget(syncNow_);
    syncPage->addRow(syncHeader);
    auto* syncLayout = new QHBoxLayout;
    syncFolder_ = new QLineEdit;
    syncFolder_->setObjectName("settingsSyncFolder");
    syncFolder_->setPlaceholderText(QStringLiteral("选择 OneDrive / 坚果云 / Syncthing 同步目录…"));
    syncLayout->addWidget(syncFolder_,1);
    auto* browseSync = new QPushButton(QStringLiteral("浏览…"));
    browseSync->setObjectName("settingsBrowseSync");
    syncLayout->addWidget(browseSync);
    syncPage->addRow(QStringLiteral("同步目录"),syncLayout);
    connect(browseSync,&QPushButton::clicked,this,[this] {
        const auto dir = QFileDialog::getExistingDirectory(this,QStringLiteral("选择同步目录"),syncFolder_->text());
        if (!dir.isEmpty()) syncFolder_->setText(dir);
    });
    connect(syncNow_,&QPushButton::clicked,this,[this] {
        if (syncFolder_->text().trimmed().isEmpty()) {
            syncFolder_->setFocus();
            setMaintenanceStatus(QStringLiteral("请先选择同步目录。"));
            return;
        }
        if (apply()) emit syncFolderNowRequested(syncFolder_->text().trimmed());
    });
    auto* historyTitle = new QLabel(QStringLiteral("同步历史记录  ·  本机最近 100 次"));
    syncHistory_ = new QPlainTextEdit;
    syncHistory_->setObjectName("settingsSyncHistory");
    syncHistory_->setAccessibleName(QStringLiteral("同步历史记录"));
    syncHistory_->setPlaceholderText(QStringLiteral("尚无记录。同步后，这里会显示时间、结果和失败原因。"));
    syncHistory_->setReadOnly(true);
    syncHistory_->setTabChangesFocus(true);
    syncHistory_->setMinimumHeight(226);
    syncHistory_->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
    syncPage->addRow(historyTitle);
    syncPage->addRow(syncHistory_);

    auto* searchPane=new SearchSettingsPage;
    auto* searchPage=searchPane->mainForm;
    auto* extensionTitle=new QLabel(QStringLiteral("插件"));
    extensionTitle->setFont(wsFont);
    searchPage->addRow(extensionTitle);
    extensions_=new SearchExtensionEditor;
    searchPage->addRow(extensions_);
    auto* wordTitle = new QLabel(QStringLiteral("动作直达词"));
    wordTitle->setFont(wsFont);
    searchPage->addRow(wordTitle);
    auto* wordTip=new QLabel(QStringLiteral("输入直达词和空格，将后面的文字作为参数传给动作。"));
    wordTip->setStyleSheet("color:#68788b;");
    wordTip->setWordWrap(true);
    searchPage->addRow(wordTip);
    auto* table=new QWidget;
    auto* tableLayout=new QVBoxLayout(table);
    tableLayout->setContentsMargins(0,0,0,0);
    tableLayout->setSpacing(0);
    auto* header=new QWidget;
    header->setObjectName("searchWordHeader");
    header->setStyleSheet("QWidget#searchWordHeader{background:#f4f7fb;border:1px solid #cbd5e1;}");
    auto* labels=new QHBoxLayout(header);
    labels->setContentsMargins(9,4,8,4);
    labels->setSpacing(6);
    auto* commandTitle=new QLabel(QStringLiteral("命令字符串"));
    commandTitle->setFixedWidth(96);
    labels->addWidget(commandTitle);
    labels->addWidget(new QLabel(QStringLiteral("动作")),1);
    tableLayout->addWidget(header);
    searchWords_=new QListWidget;
    searchWords_->setObjectName("settingsSearchWords");
    searchWords_->setAccessibleName(QStringLiteral("动作直达词"));
    searchWords_->setFixedHeight(152);
    searchWords_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    searchWords_->setStyleSheet(
        "QListWidget{background:white;border:1px solid #cbd5e1;border-top:none;}"
        "QListWidget::item{margin:0;padding:0;border:none;border-radius:0;background:white;}"
        "QListWidget::item:hover{background:#f1f6fd;}"
        "QListWidget::item:selected{background:#dceaff;color:#162c50;}");
    tableLayout->addWidget(searchWords_);
    searchPage->addRow(table);
    auto* wordRow=new QHBoxLayout;
    searchWord_=new QLineEdit;
    searchWord_->setObjectName("settingsSearchWord");
    searchWord_->setPlaceholderText(QStringLiteral("直达词，如 fy 或 >"));
    searchWord_->setMaxLength(32);
    searchWord_->setMinimumWidth(90);
    searchWord_->setAccessibleName(QStringLiteral("命令字符串"));
    searchAction_=new QComboBox;
    searchAction_->setObjectName("settingsSearchAction");
    searchAction_->setAccessibleName(QStringLiteral("绑定动作"));
    searchAction_->setEditable(true);
    searchAction_->setInsertPolicy(QComboBox::NoInsert);
    searchAction_->lineEdit()->setPlaceholderText(QStringLiteral("搜索动作名称或填写动作 ID"));
    searchAction_->completer()->setCaseSensitivity(Qt::CaseInsensitive);
    searchAction_->completer()->setCompletionMode(QCompleter::PopupCompletion);
    searchAction_->completer()->setFilterMode(Qt::MatchContains);
    connect(searchAction_,&QComboBox::currentTextChanged,this,[this] {
        searchAction_->setToolTip(selectedSearchActionId(searchAction_));
    });
    searchAction_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    wordRow->addWidget(searchWord_,1);
    wordRow->addWidget(searchAction_,2);
    searchPage->addRow(wordRow);
    auto* commands=new QHBoxLayout;
    commands->setSpacing(8);
    wordRow->setSpacing(8);
    saveSearchWord_=new QPushButton(QStringLiteral("添加命令"));
    saveSearchWord_->setObjectName("settingsAddSearchWord");
    cancelSearchWord_=new QPushButton(QStringLiteral("取消编辑"));
    cancelSearchWord_->setObjectName("settingsCancelSearchWord");
    removeSearchWord_=new QPushButton(QStringLiteral("删除所选"));
    removeSearchWord_->setObjectName("settingsRemoveSearchWord");
    for (auto* button:{saveSearchWord_,cancelSearchWord_,removeSearchWord_}) {
        button->setAutoDefault(false);
        commands->addWidget(button);
    }
    commands->addStretch();
    searchPage->addRow(commands);
    connect(cancelSearchWord_,&QPushButton::clicked,this,[this] { editSearchWord(-1); });
    connect(removeSearchWord_,&QPushButton::clicked,this,[this] { removeSearchWord(searchWords_->currentRow()); });
    connect(searchWords_,&QListWidget::currentRowChanged,this,[this](int row) {
        removeSearchWord_->setEnabled(row>=0);
    });
    connect(searchWords_,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem* item) {
        editSearchWord(searchWords_->row(item));
    });
    const auto shortcut=[this](Qt::Key key,void (SettingsWindow::*handler)(int)) {
        auto* keyBinding=new QShortcut(QKeySequence(key),searchWords_);
        keyBinding->setContext(Qt::WidgetShortcut);
        connect(keyBinding,&QShortcut::activated,this,[this,handler] {
            const int row=searchWords_->currentRow();
            if (row>=0) (this->*handler)(row);
        });
    };
    shortcut(Qt::Key_F2,&SettingsWindow::editSearchWord);
    shortcut(Qt::Key_Delete,&SettingsWindow::removeSearchWord);
    connect(saveSearchWord_,&QPushButton::clicked,this,[this] {
        const auto word=searchWord_->text().trimmed().toCaseFolded();
        if (!validSearchActionWord(word)) {
            status_->setText(QStringLiteral("可用单个 > 或字母、汉字、数字、下划线和短横线，请避开内置触发词。"));
            return;
        }
        Document choices;
        choices.actions=leftButtonAssistActions_;
        QString error;
        const auto id=resolveActionSelector(choices,selectedSearchActionId(searchAction_),error);
        if (id.isEmpty()) {
            status_->setText(error);
            searchAction_->setFocus();
            return;
        }
        const int row=editingSearchWord_.row();
        if (row<0 && searchWords_->count()>=256) { status_->setText(QStringLiteral("直达词最多 256 个。")); return; }
        for (int i=0;i<searchWords_->count();++i) {
            if (i!=row && searchWords_->item(i)->data(Qt::UserRole).toString()==word) {
                status_->setText(QStringLiteral("直达词已存在，请更换命令字符串。"));
                return;
            }
        }
        if (searchWordConflict(extensions_->settings(),{{word,id}},error)) {
            status_->setText(error);
            return;
        }
        const int selected=searchAction_->findData(id);
        searchAction_->setCurrentIndex(selected);
        searchAction_->setEditText(searchAction_->itemText(selected));
        auto* entry=row<0 ? new QListWidgetItem(searchWords_) : searchWords_->item(row);
        entry->setData(Qt::UserRole,word);
        entry->setData(Qt::UserRole+1,id);
        refreshSearchWords();
        searchWords_->setCurrentItem(entry);
        editSearchWord(-1);
        status_->setText(row<0 ? QStringLiteral("已添加直达词，应用设置后生效。") :
                                QStringLiteral("已修改直达词，应用设置后生效。"));
    });
    auto* defaultTitle = new QLabel(QStringLiteral("默认处理"));
    defaultTitle->setFont(wsFont);
    searchPage->addRow(defaultTitle);
    searchDefault_=new SearchDefaultEditor(searchAction_->model());
    searchPage->addRow(searchDefault_);
    auto* side=searchPane->basics;
    auto* basics=new QLabel(QStringLiteral("基础设置"));
    basics->setFont(wsFont);
    side->addWidget(basics);
    side->addWidget(new QLabel(QStringLiteral("搜索框输入法状态")));
    searchImeMode_=new QComboBox;
    searchImeMode_->setObjectName("settingsSearchImeMode");
    searchImeMode_->addItem(QStringLiteral("保持当前状态"),"keep");
    searchImeMode_->addItem(QStringLiteral("关闭输入法"),"off");
    searchImeMode_->addItem(QStringLiteral("开启输入法"),"on");
    searchImeMode_->setToolTip(QStringLiteral("只在打开搜索框时设置一次。习惯按拼音首字母搜索时，可选择关闭输入法。"));
    side->addWidget(searchImeMode_,0,Qt::AlignLeft);
    side->addSpacing(5);
    side->addWidget(new QLabel(QStringLiteral("最大结果显示行数")));
    searchVisibleRows_=new QSpinBox;
    searchVisibleRows_->setObjectName("settingsSearchVisibleRows");
    searchVisibleRows_->setRange(1,16);
    searchVisibleRows_->setSuffix(QStringLiteral(" 行"));
    side->addWidget(searchVisibleRows_,0,Qt::AlignLeft);
    side->addSpacing(5);
    side->addWidget(new QLabel(QStringLiteral("提示触发键")));
    searchHintKey_=new QComboBox;
    searchHintKey_->setObjectName("settingsSearchHintKey");
    searchHintKey_->addItem(QStringLiteral("禁用"),0);
    for (int key=1;key<=12;++key) searchHintKey_->addItem(QString("F%1").arg(key),key);
    side->addWidget(searchHintKey_,0,Qt::AlignLeft);
    auto* tip=new QLabel(QStringLiteral("按住此键显示提示。"));
    tip->setToolTip(QStringLiteral("⎵ 表示空格。松开提示触发键后返回结果。"));
    tip->setStyleSheet("color:#68788b;font-size:12px;");
    side->addWidget(tip);
    side->addSpacing(12);
    auto* resetSearch=new QPushButton(QStringLiteral("重置搜索框位置"));
    resetSearch->setObjectName("settingsResetSuperSearch");
    resetSearch->setToolTip(QStringLiteral("恢复自动位置和默认宽度"));
    side->addWidget(resetSearch,0,Qt::AlignLeft);
    connect(resetSearch,&QPushButton::clicked,this,&SettingsWindow::resetSuperSearchRequested);
    side->addSpacing(12);
    side->addWidget(new QLabel(QStringLiteral("全局快捷键")));
    superSearchHotkey_=new QLineEdit;
    superSearchHotkey_->setObjectName("settingsSuperSearchHotkey");
    superSearchHotkey_->setPlaceholderText(QStringLiteral("留空禁用全局热键"));
    side->addWidget(superSearchHotkey_);
    auto* sample=new QPushButton(QStringLiteral("打开搜索框"));
    sample->setObjectName("settingsSearchPreview");
    sample->setProperty("accentRole","primary");
    connect(sample,&QPushButton::clicked,this,[this]{if (apply()) emit openSuperSearchRequested();});
    side->addWidget(sample,0,Qt::AlignLeft);
    searchPane->finishLayout();
    content_->addWidget(searchPane);

    auto* functions=page();
    functions->parentWidget()->setObjectName("functionHotkeysPage");
    functions->setLabelAlignment(Qt::AlignLeft|Qt::AlignVCenter);
    functions->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    functions->setVerticalSpacing(9);
    functions->setHorizontalSpacing(22);
    const auto group=[&](const QString& title){
        auto* label=new QLabel(title);
        auto font=label->font();font.setBold(true);font.setPixelSize(16);
        label->setFont(font);
        functions->addRow(label);
    };
    group(QStringLiteral("主要"));
    for(const auto& entry:functionHotkeys){
        if(entry.field==&PanelSettings::settingsHotkey){
            auto* gap=new QWidget;
            gap->setFixedHeight(10);
            functions->addRow(gap);
            group(QStringLiteral("次要"));
        }
        auto* field=new FunctionKeyField;
        field->setObjectName(entry.editor);
        field->setAccessibleName(QString::fromUtf8(entry.label));
        field->setToolTip(QStringLiteral("按下组合键，按退格键清除"));
        functions->addRow(QString::fromUtf8(entry.label),field);
        functionKeys_.insert(entry.id,field);
    }
    auto* guidance=new QLabel(QStringLiteral("点击输入框后按下组合键。按退格键或点击 × 可清除绑定。建议为停止动作指定快捷键。"));
    guidance->setWordWrap(true);
    guidance->setStyleSheet("color:#68788b; font-size:12px; padding-top:4px;");
    functions->addRow(guidance);
    auto* searchKey=functionKeys_.value("__super_search__");
    connect(searchKey,&QLineEdit::textChanged,superSearchHotkey_,&QLineEdit::setText);
    connect(superSearchHotkey_,&QLineEdit::textChanged,searchKey,&QLineEdit::setText);

    auto* blacklist=page();
    blacklist->parentWidget()->setObjectName("settingsBlacklistPage");
    blacklist->setVerticalSpacing(8);
    blacklist->setFormAlignment(Qt::AlignLeft|Qt::AlignTop);
    blacklist->addRow(heading(QStringLiteral("禁用 ActionPanel 的应用程序")));
    blockedApps_=new QListWidget;
    blockedApps_->setObjectName("settingsBlockedApps");
    blockedApps_->setAccessibleName(QStringLiteral("禁用面板的应用"));
    blockedApps_->setFixedHeight(158);
    blockedApps_->setMaximumWidth(580);
    blockedApps_->setStyleSheet("QListWidget{background:white;border:1px solid #c6cbd0;}"
        "QListWidget::item{margin:0;padding:0;border:0;border-radius:0;}"
        "QListWidget::item:selected{background:#e9f3ff;}");
    blacklist->addRow(blockedApps_);
    auto* appButtons=new QHBoxLayout;
    auto* pickApp=new ApplicationPicker(QStringLiteral("拖动到要禁用的窗口上"),[this](const QString& name){appendBlockedApplication(name);});
    pickApp->setObjectName("settingsPickBlockedApp");
    pickApp->setIcon(navigationIcon("M20 12a8 8 0 1 1-16 0 8 8 0 1 1 16 0 M12 1v7m0 8v7M1 12h7m8 0h7"));
    appButtons->addWidget(pickApp);
    auto* addApp=new QPushButton(QStringLiteral("添加..."));
    addApp->setObjectName("settingsAddBlockedApp");
    connect(addApp,&QPushButton::clicked,this,[this]{
        const auto path=QFileDialog::getOpenFileName(this,QStringLiteral("选择应用程序"),{},QStringLiteral("应用程序 (*.exe)"));
        if(!path.isEmpty())appendBlockedApplication(QFileInfo(path).fileName());
    });
    appButtons->addWidget(addApp);
    appButtons->addStretch();
    blacklist->addRow(appButtons);
    auto* entry=new QLineEdit;
    entry->setObjectName("settingsBlockedProcessInput");
    entry->setPlaceholderText(QStringLiteral("也可输入进程名，按回车添加"));
    entry->setMaximumWidth(340);
    entry->setMaxLength(255);
    entry->setClearButtonEnabled(true);
    entry->setAccessibleName(QStringLiteral("添加黑名单进程"));
    for(const auto key:{Qt::Key_Return,Qt::Key_Enter}){
        auto* addShortcut=new QShortcut(QKeySequence(key),entry);
        addShortcut->setContext(Qt::WidgetShortcut);
        connect(addShortcut,&QShortcut::activated,this,[this,entry]{
            appendBlockedApplication(entry->text());
            entry->clear();
        });
    }
    blacklist->addRow(entry);
    auto* removeShortcut=new QShortcut(QKeySequence(Qt::Key_Delete),blockedApps_);
    removeShortcut->setContext(Qt::WidgetShortcut);
    connect(removeShortcut,&QShortcut::activated,this,[this]{
        if(blockedApps_->currentRow()>=0)delete blockedApps_->takeItem(blockedApps_->currentRow());
    });
    blacklist->addRow(heading(QStringLiteral("全屏状态禁用 ActionPanel")));
    blockFullscreen_=new PanelOption(QStringLiteral("开启全屏禁用功能"));
    blockFullscreen_->setObjectName("settingsBlockFullscreen");
    blacklist->addRow(blockFullscreen_);
    blacklist->addRow(new QLabel(QStringLiteral("这些进程即使全屏也启用 ActionPanel")));
    auto* exceptions=new QHBoxLayout;
    fullscreenExceptions_=new QLineEdit;
    fullscreenExceptions_->setObjectName("settingsFullscreenExceptions");
    fullscreenExceptions_->setMaxLength(4096);
    fullscreenExceptions_->setMaximumWidth(470);
    fullscreenExceptions_->setPlaceholderText(QStringLiteral("进程名用分号分隔"));
    exceptions->addWidget(fullscreenExceptions_,1);
    auto* pickException=new ApplicationPicker(QStringLiteral("选择窗口"),[this](const QString& process){
        auto names=triggerProcessNames(fullscreenExceptions_->text()+";"+process);
        const auto text=names.join(';');
        if(text.size()<=fullscreenExceptions_->maxLength())fullscreenExceptions_->setText(text);
        else status_->setText(QStringLiteral("全屏例外最多 4096 字符。"));
    });
    pickException->setObjectName("settingsPickFullscreenException");
    exceptions->addWidget(pickException);
    exceptions->addSpacing(4);
    blacklist->addRow(exceptions);
    blacklist->addRow(heading(QStringLiteral("选项")));
    blockExtended_=new PanelOption(QStringLiteral("将黑名单与全屏禁用设置应用于扩展热键功能"));
    blockExtended_->setObjectName("settingsBlockExtendedHotkeys");
    blacklist->addRow(blockExtended_);

    auto* general=page();
    auto* columns=new QHBoxLayout;
    columns->setSpacing(24);
    auto* options=new QVBoxLayout;
    auto* updates=new QVBoxLayout;
    for(auto* column:{options,updates})column->setSpacing(10);
    options->addWidget(heading(QStringLiteral("启动")));
    generalStartup_=new PanelOption(QStringLiteral("开机自动启动 ActionPanel"));
    generalStartup_->setObjectName("settingsGeneralStartup");
    generalStartup_->setToolTip(autoStart_->text());
    connect(generalStartup_,&QCheckBox::toggled,autoStart_,&QCheckBox::setChecked);
    connect(autoStart_,&QCheckBox::toggled,generalStartup_,[this]{
        QSignalBlocker guard(generalStartup_);
        generalStartup_->setChecked(autoStart_->isChecked());
    });
    options->addWidget(generalStartup_);
    showStartupNotice_=new PanelOption(QStringLiteral("显示启动完成提示"));
    showStartupNotice_->setObjectName("settingsShowStartupNotice");
    showStartupNotice_->setToolTip(QStringLiteral("下次启动完成后通过系统托盘发出通知，不会打开面板。"));
    options->addWidget(showStartupNotice_);
    options->addSpacing(18);
    options->addWidget(heading(QStringLiteral("网络和数据")));
    timedDefinitionBackup_=new PanelOption(QStringLiteral("编辑组合动作时，定时自动备份动作定义"));
    timedDefinitionBackup_->setObjectName("settingsTimedDefinitionBackup");
    timedDefinitionBackup_->setToolTip(QStringLiteral("每分钟检查一次，有变化才备份。关闭编辑窗口时始终另存一份。"));
    options->addWidget(timedDefinitionBackup_);
    auto* backups=new QPushButton(QStringLiteral("打开备份文件夹"));
    backups->setObjectName("settingsOpenDefinitionBackups");
    options->addWidget(backups,0,Qt::AlignLeft);
    connect(backups,&QPushButton::clicked,this,[this,backups]{
        if(dataFolderPath_.isEmpty())return;
        const auto folder=QDir(dataFolderPath_).filePath("_actionBackups");
        if(!QDir().mkpath(folder) || !QDesktopServices::openUrl(QUrl::fromLocalFile(folder)))
            backups->setText(QStringLiteral("打开失败，点击重试"));
        else backups->setText(QStringLiteral("打开备份文件夹"));
    });
    options->addSpacing(18);
    options->addWidget(heading(QStringLiteral("面板窗口")));
    wrapPanelPages_=new PanelOption(QStringLiteral("翻页使用循环模式"));
    wrapPanelPages_->setObjectName("settingsWrapPanelPages");
    wrapPanelPages_->setToolTip(QStringLiteral("使用方向键或滚轮时，允许在第一页和最后一页之间循环翻页。"));
    options->addWidget(wrapPanelPages_);
    showSceneHint_=new PanelOption(QStringLiteral("显示创建场景提示"));
    showSceneHint_->setObjectName("settingsShowSceneHint");
    showSceneHint_->setToolTip(QStringLiteral("为没有匹配动作页的应用显示底部提示条，可创建场景或加入黑名单。"));
    options->addWidget(showSceneHint_);
    emptySlotMenu_=new PanelOption(QStringLiteral("左键点击空白按钮时显示创建动作菜单"));
    emptySlotMenu_->setObjectName("settingsEmptySlotMenu");
    emptySlotMenu_->setToolTip(QStringLiteral("关闭后仍可右键打开菜单，或按住 Shift 单击空位新建组合动作。"));
    options->addWidget(emptySlotMenu_);
    hideContextProcessIcon_=new PanelOption(QStringLiteral("隐藏上下文进程图标"));
    hideContextProcessIcon_->setObjectName("settingsHideContextProcessIcon");
    hideContextProcessIcon_->setToolTip(QStringLiteral("隐藏腰栏动作页名称左侧的应用图标，保留场景自动切换。"));
    options->addWidget(hideContextProcessIcon_);
    options->addSpacing(18);
    options->addWidget(heading(QStringLiteral("操作触发参数")));
    const auto threshold=[options](const char* id,const QString& caption,int low,int high,const QString& unit){
        auto* row=new QHBoxLayout;
        auto* field=new QSpinBox;
        field->setObjectName(id);
        field->setAccessibleName(caption);
        field->setRange(low,high);
        field->setFixedWidth(90);
        auto* label=new QLabel(caption);
        label->setBuddy(field);
        row->addWidget(label);
        row->addWidget(field);
        row->addWidget(new QLabel(unit));
        row->addStretch();
        options->addLayout(row);
        return field;
    };
    triggerDistance_=threshold("settingsTriggerDistance",QStringLiteral("滑动触发距离"),1,100,QStringLiteral("像素"));
    triggerHoldMs_=threshold("settingsTriggerHoldMs",QStringLiteral("长按触发时间"),100,5000,QStringLiteral("毫秒"));
    triggerHoldMs_->setSingleStep(50);
    triggerHoldMs_->setToolTip(QStringLiteral("也作为按住鼠标滑动呼出面板、轮盘或手势的超时时间。"));
    options->addSpacing(18);
    options->addStretch();
    updates->addWidget(heading(QStringLiteral("悬浮功能")));
    restoreFloatingActions_=new PanelOption(QStringLiteral("自动恢复悬浮按钮和动作页"));
    restoreFloatingActions_->setObjectName("settingsRestoreFloatingActions");
    restoreFloatingActions_->setToolTip(QStringLiteral("关闭后下次启动时不显示已保存的悬浮动作，可在悬浮窗管理中手动恢复。便签与触发浮标不受影响。"));
    updates->addWidget(restoreFloatingActions_);
    bindFloatingToProcess_=new PanelOption(QStringLiteral("悬浮动作和动作页默认绑定到当前进程"));
    bindFloatingToProcess_->setObjectName("settingsBindFloatingToProcess");
    bindFloatingToProcess_->setToolTip(QStringLiteral("新建时关联到呼出面板的应用，切换到其它应用时自动隐藏。"));
    updates->addWidget(bindFloatingToProcess_);
    updates->addWidget(textFloatAtStartup_);
    updates->addSpacing(18);
    updates->addWidget(heading(QStringLiteral("软件更新")));
    updates->addWidget(new QLabel(QStringLiteral("当前版本：%1").arg(QStringLiteral(ACTIONPANEL_VERSION_STRING))));
    auto* check=new QPushButton(QStringLiteral("检查是否有更新"));
    check->setObjectName("settingsGeneralCheckUpdates");
    check->setAutoDefault(false);
    connect(check,&QPushButton::clicked,this,&SettingsWindow::checkUpdatesRequested);
    updates->addWidget(check,0,Qt::AlignLeft);
    auto* automatic=new PanelOption(QStringLiteral("启动时自动检查更新"));
    automatic->setObjectName("settingsGeneralAutoUpdate");
    connect(automatic,&QCheckBox::toggled,autoCheckUpdates_,&QCheckBox::setChecked);
    connect(autoCheckUpdates_,&QCheckBox::toggled,automatic,&QCheckBox::setChecked);
    updates->addWidget(automatic);
    updates->addSpacing(18);
    updates->addWidget(heading(QStringLiteral("其它")));
    auto* trayRow=new QHBoxLayout;
    auto* trayLabel=new QLabel(QStringLiteral("托盘图标颜色"));
    trayIconColor_=new QComboBox;
    trayIconColor_->setObjectName("settingsTrayIconColor");
    trayIconColor_->setAccessibleName(trayLabel->text());
    trayLabel->setBuddy(trayIconColor_);
    trayIconColor_->setIconSize(QSize(16,16));
    trayIconColor_->addItem(trayIcon("blue"),QStringLiteral("默认（蓝色）"),"blue");
    // Preview white on a dark swatch. The actual tray icon stays transparent.
    QPixmap whitePreview(32,32);
    whitePreview.fill(QColor("#374151"));
    {
        QPainter painter(&whitePreview);
        trayIcon("white").paint(&painter,QRect(2,2,28,28));
    }
    trayIconColor_->addItem(QIcon(whitePreview),QStringLiteral("白色"),"white");
    trayIconColor_->addItem(trayIcon("black"),QStringLiteral("黑色"),"black");
    trayRow->addWidget(trayLabel);
    trayRow->addWidget(trayIconColor_);
    trayRow->addStretch();
    updates->addLayout(trayRow);
    rememberSettingsPage_=new PanelOption(QStringLiteral("记住设置窗口最后打开的页面"));
    rememberSettingsPage_->setObjectName("settingsRememberPage");
    rememberSettingsPage_->setToolTip(QStringLiteral("关闭后再次打开设置时回到“常规”。指定设置页的入口仍会直接打开对应页面。"));
    updates->addWidget(rememberSettingsPage_);
    updates->addStretch();
    columns->addLayout(options,1);
    columns->addLayout(updates,1);
    general->addRow(columns);

    auto* footer=new QHBoxLayout;
    footer->setContentsMargins(14,6,12,8);
    footer->setSpacing(8);
    status_=new QLabel(QStringLiteral("切换页面或关闭窗口时自动保存"));
    status_->setObjectName("settingsStatus");
    status_->setWordWrap(true);
    footer->addWidget(status_,1);
    auto* help=new QPushButton(QStringLiteral("配置教程"));
    help->setObjectName("settingsGuideButton");
    help->setToolTip(QStringLiteral("查看内置配置与使用指南"));
    footer->addWidget(help);
    connect(help,&QPushButton::clicked,this,&SettingsWindow::showGuidePage);
    auto* close=new QPushButton(QStringLiteral("关闭"));
    close->setObjectName("settingsClose");
    footer->addWidget(close);
    connect(close,&QPushButton::clicked,this,&QWidget::close);
    auto* applyButton=new QPushButton(QStringLiteral("应用设置"));
    applyButton->setObjectName("settingsApply");
    applyButton->setIcon(navigationIcon("M3 12l6 6L21 5"));
    footer->addWidget(applyButton);
    connect(applyButton,&QPushButton::clicked,this,[this]{apply();});
    detail->addLayout(footer);
    connect(search_,&QLineEdit::textChanged,this,&SettingsWindow::filterPages);
    connect(categories_,&QListWidget::currentRowChanged,this,[this]{
        if(loading_)return;
        const QSignalBlocker block(search_);
        search_->clear();
        filterPages();
    });
    connect(pages_,&QListWidget::currentRowChanged,this,&SettingsWindow::selectPage);setSettings({},"Ctrl+Shift+Space");
}
bool SettingsWindow::canAppendBlockedApplication(const QString& name) const
{
    qsizetype length=name.size();
    for(int i=0;i<blockedApps_->count();++i){
        const auto current=blockedApps_->item(i)->data(Qt::UserRole).toString();
        if(current==name)return true;
        length+=current.size()+1;
    }
    return length<=4096;
}

void SettingsWindow::mergeBlockedApplication(const QString& name,const QString& savedNames)
{
    saved_.blockedApplications=savedNames;
    appendBlockedApplication(name);
}

void SettingsWindow::appendBlockedApplication(const QString& process)
{
    for(const auto& name:triggerProcessNames(process)){
        bool exists=false;
        for(int i=0;i<blockedApps_->count();++i){
            if(blockedApps_->item(i)->data(Qt::UserRole).toString()==name){exists=true;break;}
        }
        if(exists)continue;
        if(!canAppendBlockedApplication(name)){
            status_->setText(QStringLiteral("黑名单最多 4096 字符。"));
            break;
        }
        auto* item=new QListWidgetItem(blockedApps_);
        item->setData(Qt::UserRole,name);
        item->setData(Qt::AccessibleTextRole,name+".exe");
        item->setSizeHint({0,25});
        auto* row=new QWidget;
        auto* line=new QHBoxLayout(row);
        line->setContentsMargins(6,0,4,0);
        auto* label=new QLabel(name+".exe");
        label->setTextFormat(Qt::PlainText);
        label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        label->setToolTip(name+".exe");
        line->addWidget(label,1);
        auto* remove=new QToolButton;
        remove->setObjectName("removeBlockedApp");
        remove->setText(QStringLiteral("×"));
        remove->setAccessibleName(QStringLiteral("移除 ")+name);
        remove->setStyleSheet("QToolButton{border:none;color:#d83434;font-size:19px;}QToolButton:hover{background:#ffe9e9;}");
        line->addWidget(remove);
        const QPersistentModelIndex index=blockedApps_->indexFromItem(item);
        connect(remove,&QToolButton::clicked,this,[this,index]{if(index.isValid())delete blockedApps_->takeItem(index.row());});
        blockedApps_->setItemWidget(item,row);
    }
}

void SettingsWindow::populateSettings(const PanelSettings& panel,const QString& hotkey)
{
    auto displayPanel=panel;
    if(displayPanel.quickCaptureTrigger.contains(QLatin1Char('+'))){
        if(displayPanel.quickCaptureLegacyHotkey.isEmpty())displayPanel.quickCaptureLegacyHotkey=displayPanel.quickCaptureTrigger;
        displayPanel.quickCaptureTrigger=QStringLiteral("none");
    }
    saved_=displayPanel;savedHotkey_=hotkey;middle_->setChecked(displayPanel.middleButton);ctrl_->setChecked(displayPanel.ctrlTap);cursor_->setChecked(displayPanel.keyboardAtCursor);hotkey_->setText(hotkey);
    tileWidth_->setValue(panel.tileWidth);tileHeight_->setValue(panel.tileHeight);fontSize_->setValue(panel.fontSize);opacity_->setValue(panel.opacity);
    background_->setText(displayPanel.backgroundColor);textColor_->setText(displayPanel.textColor);shrink_->setChecked(displayPanel.shrinkText);hideNames_->setChecked(displayPanel.hideNames);
    showPinButton_->setChecked(displayPanel.showPinButton);
    showSceneHint_->setChecked(displayPanel.showSceneHint);
    showStartupNotice_->setChecked(displayPanel.showStartupNotice);
    timedDefinitionBackup_->setChecked(displayPanel.timedDefinitionBackup);
    hideContextProcessIcon_->setChecked(displayPanel.hideContextProcessIcon);
    trayIconColor_->setCurrentIndex(qMax(0,trayIconColor_->findData(displayPanel.trayIconColor)));
    wrapPanelPages_->setChecked(displayPanel.wrapPanelPages);
    emptySlotMenu_->setChecked(displayPanel.emptySlotMenu);
    rememberSettingsPage_->setChecked(!displayPanel.lastSettingsPage.isEmpty());
    triggerEditor_->load(displayPanel);
    buttonColor_->setText(displayPanel.buttonColor);emptyButtonColor_->setText(displayPanel.emptyButtonColor);toolbarColor_->setText(displayPanel.toolbarColor);
    buttonSpacing_->setValue(displayPanel.buttonSpacing);frameWidth_->setValue(displayPanel.frameWidth);cornerRadius_->setValue(displayPanel.cornerRadius);fontFamily_->setCurrentFont(QFont(displayPanel.fontFamily));fontFamily_->setEditText(displayPanel.fontFamily);fontWeight_->setValue(displayPanel.fontWeight);
    iconColor_->setText(displayPanel.iconColor);toolbarTextColor_->setText(displayPanel.toolbarTextColor);hoverColor_->setText(displayPanel.hoverColor);emptyHoverColor_->setText(displayPanel.emptyHoverColor);
    fontFamily2_->setEditText(displayPanel.fontFamily2);backgroundImage_->setText(displayPanel.backgroundImage);backgroundImageOpacity_->setValue(displayPanel.backgroundImageOpacity);iconShadow_->setChecked(displayPanel.iconShadow);
    hoverZoom_->setChecked(displayPanel.hoverZoom);glass_->setChecked(displayPanel.glass);
    quickCaptureEnabled_->setChecked(displayPanel.quickCaptureEnabled);quickCaptureTrigger_->setCurrentIndex(qMax(0,quickCaptureTrigger_->findData(displayPanel.quickCaptureTrigger)));
    quickCaptureAutoCopy_->setChecked(displayPanel.quickCaptureAutoCopy);quickCaptureAutoSave_->setChecked(displayPanel.quickCaptureAutoSave);
    quickCapturePinImage_->setChecked(displayPanel.quickCapturePinImage);quickCaptureAutoShowMenu_->setChecked(displayPanel.quickCaptureAutoShowMenu);
    quickCaptureAutoRunAction_->setChecked(displayPanel.quickCaptureAutoRunAction);quickCaptureAdornKey_->setText(displayPanel.quickCaptureAdornKey);
    quickCaptureAction_->setCurrentIndex(qMax(0,quickCaptureAction_->findData(displayPanel.quickCaptureActionId)));
    selectionAssistEnabled_->setChecked(displayPanel.selectionAssistEnabled);
    populateLeftButtonAssistRules(displayPanel.leftButtonAssistRules);
    leftButtonAssistExcludedProcesses_->setText(displayPanel.leftButtonAssistExcludedProcesses);
    x1Panel_->setChecked(displayPanel.x1PanelTrigger);
    x2Panel_->setChecked(displayPanel.x2PanelTrigger);
    ctrlMiddlePanel_->setChecked(displayPanel.ctrlMiddlePanelTrigger);
    ctrlRightPanel_->setChecked(displayPanel.ctrlRightPanelTrigger);
    holdMiddle_->setChecked(displayPanel.holdMiddlePanel);
    holdRight_->setChecked(displayPanel.holdRightPanel);
    dragRight_->setChecked(displayPanel.dragRightPanel);
    freeCircle_->setChecked(displayPanel.freeCirclePanel);
    triggerDistance_->setValue(displayPanel.triggerDistance);
    triggerHoldMs_->setValue(displayPanel.triggerHoldMs);
    wheelLeftPanel_->setChecked(displayPanel.wheelLeftPanelTrigger);
    activateAtCursor_->setChecked(displayPanel.keyboardActivateAtCursor);
    runOnPanelRelease_->setChecked(displayPanel.runOnPanelRelease);
    blockedApps_->clear();
    appendBlockedApplication(displayPanel.blockedApplications);
    blockFullscreen_->setChecked(displayPanel.blockFullscreen);
    fullscreenExceptions_->setText(displayPanel.fullscreenExceptions);
    blockExtended_->setChecked(displayPanel.blockExtendedHotkeys);
    edgeHotCorner_->setChecked(displayPanel.edgeHotCorner);
    syncFolder_->setText(displayPanel.syncFolder);
    remoteDashboardEnabled_->setChecked(displayPanel.remoteDashboardEnabled);
    remoteDashboardPort_->setValue(std::clamp(displayPanel.remoteDashboardPort,1024,65535));
    remoteDashboardToken_->setText(displayPanel.remoteDashboardToken);
    webSocketEnabled_->setChecked(displayPanel.webSocketEnabled);
    webSocketPort_->setValue(displayPanel.webSocketPort);
    webSocketCode_->setText(displayPanel.webSocketCode);
    webSocketLan_->setChecked(displayPanel.webSocketLan);
    webSocketSecure_->setChecked(displayPanel.webSocketSecure);
    webSocketClipboard_->setChecked(displayPanel.webSocketClipboard);
    webSocketPaste_->setChecked(displayPanel.webSocketClipboard && displayPanel.webSocketPaste);
    webSocketReceiveFiles_->setChecked(displayPanel.webSocketReceiveFiles);
    webSocketReceiveFolder_->setText(QDir::toNativeSeparators(displayPanel.webSocketReceiveFolder));
    clipboardExcludedProcesses_->setText(displayPanel.clipboardExcludedProcesses);
    for(const auto& entry:functionHotkeys)
        functionKeys_.value(entry.id)->setText(displayPanel.*entry.field);
    restoreFloatingActions_->setChecked(displayPanel.restoreFloatingActions);
    bindFloatingToProcess_->setChecked(displayPanel.bindFloatingToProcess);
    textFloatAtStartup_->setChecked(displayPanel.textFloatAtStartup);
    searchImeMode_->setCurrentIndex(searchImeMode_->findData(displayPanel.searchImeMode));
    searchHintKey_->setCurrentIndex(searchHintKey_->findData(displayPanel.searchHintKey));
    extensions_->setSettings(displayPanel.searchExtensions);
    searchVisibleRows_->setValue(displayPanel.searchVisibleRows);
    searchDefault_->load(displayPanel);
    searchWords_->clear();
    editSearchWord(-1);
    for (auto it=displayPanel.searchActionWords.cbegin();it!=displayPanel.searchActionWords.cend();++it) {
        auto* entry = new QListWidgetItem(searchWords_);
        entry->setData(Qt::UserRole,it.key());
        entry->setData(Qt::UserRole+1,it.value());
    }
    refreshSearchWords();
    autoCheckUpdates_->setChecked(displayPanel.autoCheckUpdates);
    updateMirrorMode_->setCurrentIndex(qMax(0,updateMirrorMode_->findData(displayPanel.updateMirrorMode)));
    updateCustomMirror_->setText(displayPanel.updateCustomMirror);
}
void SettingsWindow::setSettings(const PanelSettings& panel,const QString& hotkey)
{
    loading_=true;populateSettings(panel,hotkey);
    const int remembered=settingsPageIndex(panel.lastSettingsPage);
    const int page=remembered<0 ? settingsPageIndex("settings-basicinfo") : remembered;
    updatePageList(pageInfo[page].category,{});
    displayPage(page,isTriggerPage(panel.lastSettingsPage));
    loading_=false;
}

void SettingsWindow::populateLeftButtonAssistRules(const QVector<LeftButtonAssistRule>& rules)
{
    QSignalBlocker blocker(leftButtonAssistTable_);
    leftButtonAssistTable_->setRowCount(0);
    for (const auto& rule : rules) {
        const int row = leftButtonAssistTable_->rowCount();
        leftButtonAssistTable_->insertRow(row);
        auto* enabled = new QCheckBox;
        enabled->setChecked(rule.enabled);
        enabled->setProperty("leftButtonAssistRuleId", rule.id);
        leftButtonAssistTable_->setCellWidget(row, 0, enabled);
        auto* key = new QLineEdit(rule.key);
        key->setToolTip(QStringLiteral("字母、数字、F1–F24、Space、CapsLock、RightButton、X1 或 X2"));
        leftButtonAssistTable_->setCellWidget(row, 1, key);
        auto* press = new QLineEdit(quickActionToSettingsText(rule.pressAction));
        press->setProperty("quickActionParameters", rule.pressAction.parameters);
        press->setProperty("leftButtonAssistActionColumn", 2);
        press->installEventFilter(this);
        press->setToolTip(QStringLiteral("例如 keystroke:Ctrl+C、operation:operation_copy_or_paste、action:动作ID；none 表示无操作"));
        leftButtonAssistTable_->setCellWidget(row, 2, press);
        auto* hold = new QLineEdit(quickActionToSettingsText(rule.longPressAction));
        hold->setProperty("quickActionParameters", rule.longPressAction.parameters);
        hold->setProperty("leftButtonAssistActionColumn", 3);
        hold->installEventFilter(this);
        leftButtonAssistTable_->setCellWidget(row, 3, hold);
        auto* ms = new QSpinBox;
        ms->setRange(100, 5000);
        ms->setValue(rule.longPressMs);
        leftButtonAssistTable_->setCellWidget(row, 4, ms);
        auto* process = new QLineEdit(rule.processFilter);
        process->setPlaceholderText(QStringLiteral("留空为全局，多个进程用 ; 分隔"));
        leftButtonAssistTable_->setCellWidget(row, 5, process);
        auto* preserve = new QCheckBox;
        preserve->setChecked(rule.preserveOriginal);
        leftButtonAssistTable_->setCellWidget(row, 6, preserve);
    }
}

QVector<LeftButtonAssistRule> SettingsWindow::pendingLeftButtonAssistRules(QString* error) const
{
    QVector<LeftButtonAssistRule> rules;
    if (error) error->clear();
    QSet<QString> actionIds;
    for (auto it = actionTitles_.cbegin(); it != actionTitles_.cend(); ++it) actionIds.insert(it.key());
    for (int row = 0; row < leftButtonAssistTable_->rowCount(); ++row) {
        const auto* enabled = qobject_cast<QCheckBox*>(leftButtonAssistTable_->cellWidget(row, 0));
        const auto* key = qobject_cast<QLineEdit*>(leftButtonAssistTable_->cellWidget(row, 1));
        const auto* press = qobject_cast<QLineEdit*>(leftButtonAssistTable_->cellWidget(row, 2));
        const auto* hold = qobject_cast<QLineEdit*>(leftButtonAssistTable_->cellWidget(row, 3));
        const auto* ms = qobject_cast<QSpinBox*>(leftButtonAssistTable_->cellWidget(row, 4));
        const auto* process = qobject_cast<QLineEdit*>(leftButtonAssistTable_->cellWidget(row, 5));
        const auto* preserve = qobject_cast<QCheckBox*>(leftButtonAssistTable_->cellWidget(row, 6));
        if (!enabled || !key || !press || !hold || !ms || !process || !preserve) continue;
        LeftButtonAssistRule rule;
        rule.id = enabled->property("leftButtonAssistRuleId").toString();
        if (rule.id.isEmpty()) rule.id = QStringLiteral("rule-") + QString::number(row);
        rule.key = key->text().trimmed();
        rule.longPressMs = ms->value();
        rule.processFilter = process->text().trimmed();
        rule.preserveOriginal = preserve->isChecked();
        rule.enabled = enabled->isChecked();
        QString actionError;
        if (!quickActionFromSettingsText(press->text(), actionIds, rule.pressAction, actionError)) {
            if (error) *error = QStringLiteral("第 %1 行按下操作无效：%2").arg(row + 1).arg(actionError);
            return rules;
        }
        if (!quickActionFromSettingsText(hold->text(), actionIds, rule.longPressAction, actionError)) {
            if (error) *error = QStringLiteral("第 %1 行长按操作无效：%2").arg(row + 1).arg(actionError);
            return rules;
        }
        rule.pressAction.parameters = press->property("quickActionParameters").toString();
        rule.longPressAction.parameters = hold->property("quickActionParameters").toString();
        rules.append(rule);
    }
    return rules;
}

void SettingsWindow::editLeftButtonAssistAction(int row, int column)
{
    if (row < 0 || row >= leftButtonAssistTable_->rowCount() || (column != 2 && column != 3)) return;
    auto* field = qobject_cast<QLineEdit*>(leftButtonAssistTable_->cellWidget(row, column));
    if (!field) return;
    QSet<QString> actionIds;
    for (auto it = actionTitles_.cbegin(); it != actionTitles_.cend(); ++it) actionIds.insert(it.key());
    QuickAction current;
    QString error;
    if (!quickActionFromSettingsText(field->text(), actionIds, current, error)) {
        QMessageBox::warning(this, QStringLiteral("左键辅助操作"), error);
        return;
    }
    current.parameters = field->property("quickActionParameters").toString();
    Document document;
    document.actions = leftButtonAssistActions_;
    QDialog dialog(this);
    dialog.setWindowTitle(column == 2 ? QStringLiteral("编辑按下操作") : QStringLiteral("编辑长按操作"));
    dialog.resize(560, 420);
    auto* layout = new QVBoxLayout(&dialog);
    auto* editor = new QuickActionEditor(document, &dialog);
    editor->setAction(current);
    layout->addWidget(editor);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) return;
    const auto action = editor->action();
    error = validateQuickAction(action, actionIds);
    if (!error.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("左键辅助操作"), error);
        return;
    }
    field->setText(quickActionToSettingsText(action));
    field->setProperty("quickActionParameters", action.parameters);
}
void SettingsWindow::refreshSettings(const PanelSettings& panel,const QString& hotkey)
{
    loading_=true;populateSettings(panel,hotkey);loading_=false;
}
void SettingsWindow::setCircleSettings(const CircleSettings& settings)
{
    savedCircle_=settings;circleEditor_->setSettings(settings);
}
void SettingsWindow::setGestureSettings(const GestureSettings& settings)
{
    savedGesture_=settings;gestureEditor_->setSettings(settings);
}
void SettingsWindow::refreshCircleSettings(const CircleSettings& settings)
{
    circleEditor_->refreshSettings(savedCircle_,settings);
    savedCircle_=settings;
}
void SettingsWindow::refreshGestureSettings(const GestureSettings& settings)
{
    gestureEditor_->setSettings(settings);
    savedGesture_=settings;
}
PanelSettings SettingsWindow::pending()const
{
    auto panel=saved_;panel.middleButton=middle_->isChecked();panel.ctrlTap=ctrl_->isChecked();panel.keyboardAtCursor=cursor_->isChecked();
    panel.tileWidth=tileWidth_->value();panel.tileHeight=tileHeight_->value();panel.fontSize=fontSize_->value();panel.opacity=opacity_->value();
    panel.backgroundColor=background_->text().trimmed();panel.textColor=textColor_->text().trimmed();panel.shrinkText=shrink_->isChecked();panel.hideNames=hideNames_->isChecked();
    panel.showPinButton=showPinButton_->isChecked();
    panel.showSceneHint=showSceneHint_->isChecked();
    panel.showStartupNotice=showStartupNotice_->isChecked();
    panel.timedDefinitionBackup=timedDefinitionBackup_->isChecked();
    panel.hideContextProcessIcon=hideContextProcessIcon_->isChecked();
    panel.trayIconColor=trayIconColor_->currentData().toString();
    panel.wrapPanelPages=wrapPanelPages_->isChecked();
    panel.emptySlotMenu=emptySlotMenu_->isChecked();
    triggerEditor_->save(panel);
    if(rememberSettingsPage_->isChecked() && currentPage_>=0)
        panel.lastSettingsPage=currentPage_==0 && popupPages_->currentIndex()==1
            ? QString::fromLatin1(triggerPageId) : QString::fromUtf8(pageInfo[currentPage_].help);
    else panel.lastSettingsPage.clear();
    panel.buttonColor=buttonColor_->text().trimmed();panel.emptyButtonColor=emptyButtonColor_->text().trimmed();panel.toolbarColor=toolbarColor_->text().trimmed();
    panel.buttonSpacing=buttonSpacing_->value();panel.frameWidth=frameWidth_->value();panel.cornerRadius=cornerRadius_->value();panel.fontFamily=fontFamily_->currentText().trimmed();panel.fontWeight=fontWeight_->value();
    panel.iconColor=iconColor_->text().trimmed();panel.toolbarTextColor=toolbarTextColor_->text().trimmed();panel.hoverColor=hoverColor_->text().trimmed();panel.emptyHoverColor=emptyHoverColor_->text().trimmed();
    panel.fontFamily2=fontFamily2_->currentText().trimmed();panel.backgroundImage=backgroundImage_->text().trimmed();panel.backgroundImageOpacity=backgroundImageOpacity_->value();panel.iconShadow=iconShadow_->isChecked();
    panel.hoverZoom=hoverZoom_->isChecked();panel.glass=glass_->isChecked();
    panel.quickCaptureEnabled=quickCaptureEnabled_->isChecked();panel.quickCaptureTrigger=quickCaptureTrigger_->currentData().toString();
    panel.quickCaptureAutoCopy=quickCaptureAutoCopy_->isChecked();panel.quickCaptureAutoSave=quickCaptureAutoSave_->isChecked();
    panel.quickCapturePinImage=quickCapturePinImage_->isChecked();panel.quickCaptureAutoShowMenu=quickCaptureAutoShowMenu_->isChecked();
    panel.quickCaptureAutoRunAction=quickCaptureAutoRunAction_->isChecked();panel.quickCaptureAdornKey=quickCaptureAdornKey_->text().trimmed();
    panel.quickCaptureActionId=quickCaptureAction_->currentData().toString();
    panel.selectionAssistEnabled=selectionAssistEnabled_->isChecked();
    panel.leftButtonAssistRules=pendingLeftButtonAssistRules();
    panel.leftButtonAssistRulesConfigured=true;
    panel.leftButtonAssistExcludedProcesses=leftButtonAssistExcludedProcesses_->text().trimmed();
    panel.x1PanelTrigger=x1Panel_->isChecked();
    panel.x2PanelTrigger=x2Panel_->isChecked();
    panel.ctrlMiddlePanelTrigger=ctrlMiddlePanel_->isChecked();
    panel.ctrlRightPanelTrigger=ctrlRightPanel_->isChecked();
    panel.holdMiddlePanel=holdMiddle_->isChecked();
    panel.holdRightPanel=holdRight_->isChecked();
    panel.dragRightPanel=dragRight_->isChecked();
    panel.freeCirclePanel=freeCircle_->isChecked();
    panel.triggerDistance=triggerDistance_->value();
    panel.triggerHoldMs=triggerHoldMs_->value();
    panel.wheelLeftPanelTrigger=wheelLeftPanel_->isChecked();
    panel.keyboardActivateAtCursor=activateAtCursor_->isChecked();
    panel.runOnPanelRelease=runOnPanelRelease_->isChecked();
    QStringList blocked;
    for(int i=0;i<blockedApps_->count();++i)blocked.append(blockedApps_->item(i)->data(Qt::UserRole).toString());
    panel.blockedApplications=blocked.join(';');
    panel.blockFullscreen=blockFullscreen_->isChecked();
    panel.fullscreenExceptions=triggerProcessNames(fullscreenExceptions_->text()).join(';');
    panel.blockExtendedHotkeys=blockExtended_->isChecked();
    panel.edgeHotCorner=edgeHotCorner_->isChecked();
    panel.syncFolder=syncFolder_->text().trimmed();
    panel.remoteDashboardEnabled=remoteDashboardEnabled_->isChecked();
    panel.remoteDashboardPort=remoteDashboardPort_->value();
    panel.remoteDashboardToken=remoteDashboardToken_->text().trimmed();
    panel.webSocketEnabled = webSocketEnabled_->isChecked();
    panel.webSocketPort = webSocketPort_->value();
    panel.webSocketCode = webSocketCode_->text();
    panel.webSocketLan = webSocketLan_->isChecked();
    panel.webSocketSecure = webSocketSecure_->isChecked();
    panel.webSocketClipboard = webSocketClipboard_->isChecked();
    panel.webSocketPaste = panel.webSocketClipboard && webSocketPaste_->isChecked();
    panel.webSocketReceiveFiles = webSocketReceiveFiles_->isChecked();
    panel.webSocketReceiveFolder = QDir::fromNativeSeparators(webSocketReceiveFolder_->text().trimmed());
    panel.clipboardExcludedProcesses=clipboardExcludedProcesses_->text().trimmed();
    for(const auto& entry:functionHotkeys)
        panel.*entry.field=functionKeys_.value(entry.id)->text().trimmed();
    panel.restoreFloatingActions=restoreFloatingActions_->isChecked();
    panel.bindFloatingToProcess=bindFloatingToProcess_->isChecked();
    panel.textFloatAtStartup=textFloatAtStartup_->isChecked();
    panel.searchImeMode=searchImeMode_->currentData().toString();
    panel.searchHintKey=searchHintKey_->currentData().toInt();
    panel.searchExtensions=extensions_->settings();
    panel.searchVisibleRows=searchVisibleRows_->value();
    searchDefault_->readInto(panel);
    panel.searchActionWords.clear();
    for (int i=0;i<searchWords_->count();++i) {
        const auto* entry=searchWords_->item(i);
        const auto id=entry->data(Qt::UserRole+1).toString();
        if (actionTitles_.contains(id)) panel.searchActionWords.insert(entry->data(Qt::UserRole).toString(),id);
    }
    panel.autoCheckUpdates=autoCheckUpdates_->isChecked();
    panel.updateMirrorMode=updateMirrorMode_->currentData().toString();
    panel.updateCustomMirror=updateCustomMirror_->text().trimmed();
    return panel;
}
HotkeyBinding SettingsWindow::rowBinding(int row)const
{
    return {actionHotkeys_->item(row,1)->text(),actionHotkeys_->item(row,2)->text(),actionHotkeys_->item(row,3)->text(),actionHotkeys_->item(row,5)->checkState()==Qt::Checked,actionHotkeys_->item(row,6)->text()};
}
void SettingsWindow::appendHotkeyRow(const QString& key,const ActionHotkeyTarget& target)
{
    QSignalBlocker blocker(actionHotkeys_);rowTargets_.insert(key,target);const auto& draft=target.binding;
    const int row=actionHotkeys_->rowCount();actionHotkeys_->insertRow(row);
    const QStringList values{actionTitles_.value(target.actionId),draft.combination,draft.whitelist,draft.blacklist,QStringLiteral("未设置")};
    for(int column=0;column<values.size();++column){auto* item=new QTableWidgetItem(values[column]);if(column==0||column==4)item->setFlags(item->flags()&~Qt::ItemIsEditable);actionHotkeys_->setItem(row,column,item);}
    auto* wait=new QTableWidgetItem;wait->setFlags((wait->flags()|Qt::ItemIsUserCheckable)&~Qt::ItemIsEditable);wait->setCheckState(draft.waitForRelease?Qt::Checked:Qt::Unchecked);wait->setToolTip(QStringLiteral("等待 Ctrl / Alt / Shift 全部抬起后执行"));actionHotkeys_->setItem(row,5,wait);
    auto* parameters=new QTableWidgetItem(draft.parameters);parameters->setToolTip(QStringLiteral("原始文本通过 quicker_in_param 读取；write_to_vars=true 可将查询字符串或 URL 编码 JSON 写入已定义变量。"));actionHotkeys_->setItem(row,6,parameters);
    actionHotkeys_->item(row,0)->setData(Qt::UserRole,key);actionHotkeys_->item(row,0)->setToolTip(target.actionId+(target.additionalId.isEmpty()?QStringLiteral("\n主快捷键"):QStringLiteral("\n附加组 ")+target.additionalId));
}
void SettingsWindow::editSearchWord(int row)
{
    auto* item=searchWords_->item(row);
    editingSearchWord_=searchWords_->model()->index(row,0);
    saveSearchWord_->setText(item ? QStringLiteral("保存修改") : QStringLiteral("添加命令"));
    cancelSearchWord_->setVisible(item!=nullptr);
    removeSearchWord_->setVisible(!item);
    removeSearchWord_->setEnabled(searchWords_->currentRow()>=0);
    if (!item) {
        searchWord_->clear();
        return;
    }
    searchWords_->setCurrentItem(item);
    searchWord_->setText(item->data(Qt::UserRole).toString());
    const int target=searchAction_->findData(item->data(Qt::UserRole+1));
    searchAction_->setCurrentIndex(target);
    searchAction_->setEditText(searchAction_->itemText(target));
    searchWord_->setFocus();
    searchWord_->selectAll();
}

void SettingsWindow::removeSearchWord(int row)
{
    if (row<0) return;
    if (editingSearchWord_.row()==row) editSearchWord(-1);
    delete searchWords_->takeItem(row);
    status_->setText(QStringLiteral("已移除直达词，应用设置后生效。"));
}

void SettingsWindow::refreshSearchWords()
{
    for (int i=0;i<searchWords_->count();++i) {
        auto* entry=searchWords_->item(i);
        const auto word=entry->data(Qt::UserRole).toString();
        const auto id=entry->data(Qt::UserRole+1).toString();
        const auto title=actionTitles_.value(id,QStringLiteral("动作已失效"));
        entry->setData(Qt::AccessibleTextRole,word+QStringLiteral("，")+title);
        entry->setToolTip(word+QStringLiteral("  →  ")+title+"  ·  "+id);
        auto* cell=searchWords_->itemWidget(entry);
        if (!cell) {
            cell=new QWidget;
            auto* line=new QHBoxLayout(cell);
            line->setContentsMargins(8,0,6,0);
            line->setSpacing(6);
            auto* command=new QLabel;
            command->setObjectName("searchWordCommand");
            command->setFixedWidth(96);
            auto* target=new QLabel;
            target->setObjectName("searchWordTarget");
            target->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
            auto* icon=new QLabel;
            icon->setObjectName("searchWordIcon");
            icon->setFixedSize(16,16);
            for (auto* label:{command,icon,target}) {
                label->setTextFormat(Qt::PlainText);
                label->setAttribute(Qt::WA_TransparentForMouseEvents);
                line->addWidget(label);
            }
            const QPersistentModelIndex index(searchWords_->model()->index(i,0));
            for (bool edit:{true,false}) {
                auto* button=new QToolButton;
                button->setObjectName(edit ? "editWord" : "removeWord");
                button->setText(edit ? QStringLiteral("✎") : QStringLiteral("×"));
                button->setFixedSize(24,24);
                button->setStyleSheet(QString("QToolButton{color:%1;font-size:18px;border:none;background:transparent;}"
                    "QToolButton:hover,QToolButton:focus{background:#e1edff;}").arg(edit ? "#286cce" : "#cf3737"));
                line->addWidget(button);
                connect(button,&QToolButton::clicked,this,[this,index,edit] {
                    if (!index.isValid()) return;
                    if (edit) editSearchWord(index.row());
                    else removeSearchWord(index.row());
                });
            }
            entry->setSizeHint(QSize(0,qMax(30,cell->sizeHint().height())));
            searchWords_->setItemWidget(entry,cell);
        }
        cell->findChild<QLabel*>("searchWordCommand")->setText(word);
        cell->findChild<QLabel*>("searchWordTarget")->setText(title);
        const int choice=searchAction_->findData(id);
        auto* icon=cell->findChild<QLabel*>("searchWordIcon");
        icon->setPixmap(searchAction_->itemIcon(choice).pixmap(icon->size(),devicePixelRatioF()));
        for (auto* button:cell->findChildren<QToolButton*>()) {
            const auto text=(button->objectName()=="editWord" ? QStringLiteral("编辑 ") : QStringLiteral("删除 "))+word;
            button->setAccessibleName(text);
            button->setToolTip(text);
        }
    }
}

void SettingsWindow::setActions(const QVector<Action>& actions)
{
    leftButtonAssistActions_ = actions;
    const auto selectedCaptureAction=quickCaptureAction_->currentData().toString();
    {
        QSignalBlocker blocker(quickCaptureAction_);
        quickCaptureAction_->clear();
        quickCaptureAction_->addItem(QStringLiteral("不运行动作"), QString());
        for(const auto& action:actions)quickCaptureAction_->addItem(action.title, action.id);
        const auto index=quickCaptureAction_->findData(selectedCaptureAction);
        quickCaptureAction_->setCurrentIndex(index<0?0:index);
    }
    QSignalBlocker blocker(actionHotkeys_);
    QMap<QString, HotkeyBinding> drafts;
    QString selected;
    for(int row=0;row<actionHotkeys_->rowCount();++row){
        const auto id=actionHotkeys_->item(row,0)->data(Qt::UserRole).toString();
        drafts[id]=rowBinding(row);
        if(row==actionHotkeys_->currentRow())selected=id;
    }
    const auto previous=savedActionHotkeys_;const auto previousTargets=rowTargets_;savedActionHotkeys_.clear();rowTargets_.clear();actionTitles_.clear();actionHotkeys_->setRowCount(0);
    Document document;document.actions=actions;const auto incoming=actionHotkeyTargets(document);QStringList order;
    for(const auto& action:actions){actionTitles_.insert(action.id,action.title);order.append(action.id);}
    const auto previousChoice=selectedSearchActionId(searchAction_);
    searchAction_->clear();
    for (const auto& action : actions) {
        const auto label=action.title+"  ·  "+action.id.left(8);
        const auto icon=actionIcon(action.iconFile,action.icon,iconColor_->text());
        searchAction_->addItem(icon,label,action.id);
        searchAction_->setItemData(searchAction_->count()-1,action.id,Qt::ToolTipRole);
    }
    searchDefault_->setActions(actions);
    const int choice=searchAction_->findData(previousChoice);
    if (choice>=0 || (previousChoice.isEmpty() && !editingSearchWord_.isValid())) {
        searchAction_->setCurrentIndex(qMax(0,choice));
    } else {
        searchAction_->setCurrentIndex(-1);
        searchAction_->setEditText(previousChoice);
    }
    searchAction_->setToolTip(selectedSearchActionId(searchAction_));
    refreshSearchWords();
    for(const auto& action:actions)for(const auto& extra:action.additionalHotkeys)order.append(actionHotkeyKey(action.id,extra.id));
    for(const auto& key:order){
        auto target=incoming.value(key);const auto saved=target.binding;auto draft=saved;savedActionHotkeys_.insert(key,saved);
        if(!target.additionalId.isEmpty()&&previous.contains(key)&&!drafts.contains(key))continue;
        if(drafts.contains(key)&&previous.contains(key)){
            const auto old=previous.value(key),pending=drafts.value(key);
            if(pending.combination!=old.combination)draft.combination=pending.combination;
            if(pending.whitelist!=old.whitelist)draft.whitelist=pending.whitelist;
            if(pending.blacklist!=old.blacklist)draft.blacklist=pending.blacklist;
            if(pending.waitForRelease!=old.waitForRelease)draft.waitForRelease=pending.waitForRelease;
            if(pending.parameters!=old.parameters)draft.parameters=pending.parameters;
        }
        target.binding=draft;appendHotkeyRow(key,target);
        if(key==selected)actionHotkeys_->setCurrentCell(actionHotkeys_->rowCount()-1,0);
    }
    for(auto it=drafts.cbegin();it!=drafts.cend();++it)if(!previous.contains(it.key())&&!incoming.contains(it.key())){
        auto target=previousTargets.value(it.key());if(!actionTitles_.contains(target.actionId))continue;
        target.binding=it.value();appendHotkeyRow(it.key(),target);if(it.key()==selected)actionHotkeys_->setCurrentCell(actionHotkeys_->rowCount()-1,0);
    }
    filterActionHotkeys();
}
void SettingsWindow::filterActionHotkeys()
{
    const auto query=actionHotkeySearch_->text().trimmed();
    for(int row=0;row<actionHotkeys_->rowCount();++row){
        const auto key=actionHotkeys_->item(row,0)->data(Qt::UserRole).toString();QString text=rowTargets_.value(key).actionId+' '+key;
        for(int column=0;column<4;++column)if(auto* item=actionHotkeys_->item(row,column))text+=' '+item->text();
        text+=' '+actionHotkeys_->item(row,6)->text();
        actionHotkeys_->setRowHidden(row,!query.isEmpty()&&!text.contains(query,Qt::CaseInsensitive));
    }
}
void SettingsWindow::setHotkeyStates(const QMap<QString,QString>& states)
{
    for(auto it=functionKeys_.cbegin();it!=functionKeys_.cend();++it){
        const auto state=states.value(it.key(),QStringLiteral("未设置"));
        const auto tip=QStringLiteral("%1。按下组合键，按退格键清除。").arg(state);
        if(it.value()->toolTip()!=tip)it.value()->setToolTip(tip);
    }
    QSignalBlocker blocker(actionHotkeys_);
    for(int row=0;row<actionHotkeys_->rowCount();++row){
        const auto text=states.value(actionHotkeys_->item(row,0)->data(Qt::UserRole).toString(),QStringLiteral("未设置"));
        if(actionHotkeys_->item(row,4)->text()!=text)actionHotkeys_->item(row,4)->setText(text);
        actionHotkeys_->item(row,4)->setToolTip(text);
    }
}
bool SettingsWindow::selectActionHotkey(const QString& id)
{
    if(!selectPageByIdentifier("settings-actionhotkeyssettingpage"))return false;
    actionHotkeySearch_->clear();
    for(int row=0;row<actionHotkeys_->rowCount();++row)if(actionHotkeys_->item(row,0)->data(Qt::UserRole).toString()==id){
        actionHotkeys_->setCurrentCell(row,1);actionHotkeys_->scrollToItem(actionHotkeys_->item(row,1));actionHotkeys_->setFocus();return true;
    }
    return false;
}
void SettingsWindow::setRemoteDashboardStatus(const QString& text, bool running)
{
    remoteStatus_->setText(text);
    remoteCopy_->setEnabled(running);
    remoteConnect_->setEnabled(running);
}

void SettingsWindow::setWebSocketStatus(const QString& message, const QByteArray& certificate)
{
    webSocketStatus_->setText(message);
    if (webSocketCertificate_ == certificate) return;
    webSocketCertificate_ = certificate;
    const QSslCertificate cert(certificate);
    webSocketFingerprint_->setText(cert.isNull() ? QString()
        : QStringLiteral("当前证书 SHA-256 指纹（有效期至 %1）\n%2")
            .arg(cert.expiryDate().toLocalTime().date().toString(Qt::ISODate),
                 QString::fromLatin1(cert.digest(QCryptographicHash::Sha256).toHex(' ').toUpper())));
    webSocketFingerprint_->parentWidget()->setVisible(!cert.isNull());
}

bool SettingsWindow::apply()
{
    if(loading_)return true;auto next=pending();HotkeySpec hotkey;QString error;
    if (searchWordConflict(next.searchExtensions,next.searchActionWords,error)) {
        status_->setText(error);
        return false;
    }
    if (!searchDefault_->validate(next,error)) {
        status_->setText(error);
        searchDefault_->setFocus();
        return false;
    }
    QString leftButtonAssistError;
    const auto leftButtonAssistRules = pendingLeftButtonAssistRules(&leftButtonAssistError);
    if (!leftButtonAssistError.isEmpty()) { status_->setText(leftButtonAssistError); return false; }
    if (leftButtonAssistRules.size() > 128) { status_->setText(QStringLiteral("左键辅助规则最多 128 条。")); return false; }
    if (next.leftButtonAssistExcludedProcesses.size() > 4096) {
        status_->setText(QStringLiteral("左键辅助黑名单最多 4096 字符。"));
        return false;
    }
    QSet<QString> actionIds;
    for (auto it = actionTitles_.cbegin(); it != actionTitles_.cend(); ++it) actionIds.insert(it.key());
    QVector<LeftButtonAssistRule> normalizedAssist;
    if (!deserializeLeftButtonAssistRules(serializeLeftButtonAssistRules(leftButtonAssistRules), actionIds,
                                          normalizedAssist, error)) {
        status_->setText(error);
        return false;
    }
    next.leftButtonAssistRules = normalizedAssist;
    auto circle=circleEditor_->settings();CircleSettings normalizedCircle;
    if(!deserializeCircleSettings(serializeCircleSettings(circle),normalizedCircle,error)){status_->setText(error);return false;}
    circle=normalizedCircle;
    if(circle.backgroundImage!=savedCircle_.backgroundImage&&!circle.backgroundImage.isEmpty()){
        if(loadPanelBackground(circle.backgroundImage,&error).isNull()){status_->setText(error);return false;}
        circle.backgroundImage=QFileInfo(circle.backgroundImage).absoluteFilePath();
    }
    if (!next.webSocketReceiveFolder.isEmpty() &&
        (!QDir::isAbsolutePath(next.webSocketReceiveFolder) || next.webSocketReceiveFolder.startsWith(':') ||
         (next.webSocketReceiveFiles && QFileInfo::exists(next.webSocketReceiveFolder) &&
          !QFileInfo(next.webSocketReceiveFolder).isDir()))) {
        if (!next.webSocketReceiveFiles) {
            next.webSocketReceiveFolder.clear();
            webSocketReceiveFolder_->clear();
        } else {
            status_->setText(QStringLiteral("请选择文件接收目录或填写完整目录路径。"));
            webSocketReceiveFolder_->setFocus();
            return false;
        }
    }
    if (next.webSocketEnabled && next.webSocketClipboard && next.webSocketCode.trimmed().isEmpty()) {
        status_->setText(QStringLiteral("允许客户端写入剪贴板需要设置验证码。"));
        webSocketCode_->setFocus();
        return false;
    }
    if (next.webSocketEnabled && next.webSocketLan && next.webSocketCode.trimmed().isEmpty()) {
        status_->setText(QStringLiteral("局域网连接需要设置验证码。"));
        webSocketCode_->setFocus();
        return false;
    }
    if(!parseHotkey(hotkey_->text(),hotkey,error)){status_->setText(error);return false;}
    next.quickCaptureTrigger=normalizeQuickCaptureTrigger(next.quickCaptureTrigger);
    if(next.quickCaptureTrigger.isEmpty()){status_->setText(QStringLiteral("快速截图鼠标触发键无效。"));return false;}
    if(!next.quickCaptureAdornKey.isEmpty()){
        next.quickCaptureAdornKey=normalizeQuickCaptureAdornKey(next.quickCaptureAdornKey);
        if(next.quickCaptureAdornKey.isEmpty()){status_->setText(QStringLiteral("快速截图装饰快捷键无效。"));return false;}
    }
    if(!next.quickCaptureActionId.isEmpty()&&!actionTitles_.contains(next.quickCaptureActionId)){
        status_->setText(QStringLiteral("快速截图引用的动作不存在。"));return false;
    }
    if(next.fontFamily.size()>128){status_->setText(QStringLiteral("字体名称最多 128 字符。"));return false;}
    if(next.fontFamily2.size()>128){status_->setText(QStringLiteral("备用字体名称最多 128 字符。"));return false;}
    if(next.backgroundImage!=saved_.backgroundImage&&!next.backgroundImage.isEmpty()){
        if(loadPanelBackground(next.backgroundImage,&error).isNull()){status_->setText(error);return false;}
        next.backgroundImage=QFileInfo(next.backgroundImage).absoluteFilePath();
    }
    for(const auto& color:{next.backgroundColor,next.textColor,next.buttonColor,next.emptyButtonColor,next.toolbarColor,next.iconColor,next.toolbarTextColor,next.hoverColor,next.emptyHoverColor})
        if(!QColor::isValidColorName(color)){status_->setText(QStringLiteral("请输入有效颜色，例如 #cecece 或 #80ffffff（AARRGGBB）。"));return false;}
    QMap<QString,HotkeyBinding> bindings;QMap<QString,QString> combinations{{QString(),hotkey.text}},normalized;
    for(const auto& entry:functionHotkeys)combinations.insert(entry.id,next.*entry.field);
    if(next.quickCaptureEnabled && !next.quickCaptureLegacyHotkey.trimmed().isEmpty())
        combinations.insert("__quick_capture_legacy__",next.quickCaptureLegacyHotkey);
    for(int row=0;row<actionHotkeys_->rowCount();++row){
        const auto id=actionHotkeys_->item(row,0)->data(Qt::UserRole).toString();
        auto binding=rowBinding(row);binding.combination=binding.combination.trimmed();binding.whitelist=binding.whitelist.trimmed();binding.blacklist=binding.blacklist.trimmed();
        if(binding.combination.size()>128||binding.whitelist.size()>4096||binding.blacklist.size()>4096){status_->setText(QStringLiteral("快捷键最多 128 字符，进程列表最多 4096 字符。"));return false;}
        if(binding.parameters.size()>65536){status_->setText(QStringLiteral("动作参数最多 65536 字符。"));return false;}
        combinations.insert(id,binding.combination);bindings.insert(id,binding);
    }
    if(!normalizeHotkeyBindings(combinations,normalized,error)){status_->setText(error);return false;}
    for(const auto& entry:functionHotkeys)next.*entry.field=normalized.value(entry.id);
    for(auto it=bindings.begin();it!=bindings.end();++it)it->combination=normalized.value(it.key());
    const auto gesture=gestureEditor_->settings();GestureSettings normalizedGesture;
    if(!deserializeGestureSettings(serializeGestureSettings(gesture),normalizedGesture,error)){status_->setText(error);return false;}
    if(circle.mouseButton!="none" && circle.mouseButton==normalizedGesture.mouseButton){
        status_->setText(QStringLiteral("轮盘菜单和鼠标手势不能使用同一个触发键。"));return false;
    }
    if(next==saved_&&circle==savedCircle_&&gesture==savedGesture_&&hotkey.text==savedHotkey_&&bindings==savedActionHotkeys_)return true;
    auto targets=rowTargets_;for(auto it=targets.begin();it!=targets.end();++it)it->binding=bindings.value(it.key());
    if(gestureApplyHandler_){
        if(!gestureApplyHandler_(next,circle,normalizedGesture,hotkey.text,targets,error)){status_->setText(error);return false;}
    } else if(circleApplyHandler_){
        if(!circleApplyHandler_(next,circle,hotkey.text,targets,error)){status_->setText(error);return false;}
    }
    else if(circle!=savedCircle_){status_->setText(QStringLiteral("轮盘设置尚未连接到应用。"));return false;}
    else if(documentApplyHandler_){
        if(!documentApplyHandler_(next,hotkey.text,targets,error)){status_->setText(error);return false;}}
    else {
        if(!applyHandler_||bindings!=savedActionHotkeys_){status_->setText(QStringLiteral("设置尚未连接到应用。"));return false;}
        if(!applyHandler_(next,hotkey.text,error)){status_->setText(error);return false;}
    }
    if (next.searchDefaultMode=="action") searchDefault_->showAction(next.searchDefaultAction);
    savedActionHotkeys_=bindings;
    {QSignalBlocker blocker(actionHotkeys_);for(int row=0;row<actionHotkeys_->rowCount();++row)actionHotkeys_->item(row,1)->setText(bindings.value(actionHotkeys_->item(row,0)->data(Qt::UserRole).toString()).combination);}
    saved_=next;savedCircle_=circle;savedGesture_=normalizedGesture;savedHotkey_=hotkey.text;hotkey_->setText(hotkey.text);
    for(const auto& entry:functionHotkeys)
        functionKeys_.value(entry.id)->setText(next.*entry.field);
    status_->setText(QStringLiteral("设置已保存并应用"));return true;
}
int SettingsWindow::navigationRow(int page) const
{
    for(int i=0;i<pages_->count();++i)
        if(pages_->item(i)->data(Qt::UserRole).toInt()==page)return i;
    return -1;
}

void SettingsWindow::showPopupTab(int tab)
{
    const QSignalBlocker guard(popupTabs_);
    popupTabs_->setCurrentIndex(tab);
    popupPages_->setCurrentIndex(tab);
    headingSub_->setText(tab==0 ? QString::fromUtf8(pageInfo[0].subtitle)
        : QStringLiteral("选择全局或上下文面板中的一个位置，录制单键。按键跟随位置，翻页后执行新页面上的动作。"));
}

void SettingsWindow::displayPage(int page,bool triggerKeys)
{
    const QSignalBlocker block(pages_);
    const QSignalBlocker categoriesBlock(categories_);
    const auto& info=pageInfo[page];
    currentPage_=page;
    categories_->setCurrentRow(info.category);
    pages_->setCurrentRow(navigationRow(page));
    pages_->scrollToItem(pages_->currentItem());
    content_->setCurrentIndex(page);
    heading_->setText(QString::fromUtf8(info.title));
    headingSub_->setText(QString::fromUtf8(info.subtitle));
    heading_->setVisible(page!=0);
    popupTabs_->setVisible(page==0);
    if(page==0)showPopupTab(triggerKeys?1:0);
    if(status_->text()==QStringLiteral("没有匹配的设置页"))
        status_->setText(QStringLiteral("切换页面或关闭窗口时自动保存"));
}

void SettingsWindow::updatePageList(int category,const QString& query)
{
    const QSignalBlocker pagesBlock(pages_);
    const QSignalBlocker searchBlock(search_);
    activeFilter_=query;
    search_->setText(query);
    const auto text=query.trimmed();
    for(int i=0;i<pages_->count();++i){
        auto* item=pages_->item(i);
        const auto& info=pageInfo[item->data(Qt::UserRole).toInt()];
        const bool match=text.isEmpty() ? info.category==category :
            item->text().contains(text,Qt::CaseInsensitive) || item->toolTip().contains(text,Qt::CaseInsensitive);
        item->setHidden(!match);
    }
}

void SettingsWindow::filterPages()
{
    if(loading_)return;
    if(!apply()){
        const QSignalBlocker block(categories_);
        const QSignalBlocker searchBlock(search_);
        categories_->setCurrentRow(pageInfo[currentPage_].category);
        search_->setText(activeFilter_);
        return;
    }
    updatePageList(categories_->currentRow(),search_->text());
    int next=-1;
    for(int i=0;i<pages_->count();++i){
        auto* item=pages_->item(i);
        if(item->isHidden())continue;
        const int page=item->data(Qt::UserRole).toInt();
        if(next<0 || page==currentPage_)next=page;
    }
    if(next>=0){
        const auto text=activeFilter_.trimmed();
        const bool trigger=next==0 && ((!text.isEmpty() && QStringLiteral("动作触发按键").contains(text))
            || text.contains(QStringLiteral("触发键")) || (text.isEmpty() && currentPage_==0 && popupPages_->currentIndex()==1));
        displayPage(next,trigger);
    }
    else status_->setText(QStringLiteral("没有匹配的设置页"));
}

void SettingsWindow::selectPage(int row)
{
    if(loading_ || row<0)return;
    const int page=pages_->item(row)->data(Qt::UserRole).toInt();
    if(page==currentPage_)return;
    if(!apply()){
        const QSignalBlocker block(pages_);
        pages_->setCurrentRow(navigationRow(currentPage_));
        return;
    }
    displayPage(page);
}

bool SettingsWindow::selectPageByIdentifier(const QString& identifier, QString* error)
{
    if(error)error->clear();
    const auto value=identifier.trimmed();
    if(value.isEmpty())return true;
    const int targetRow=settingsPageIndex(value);
    if(targetRow<0){
        if(error)*error=QStringLiteral("未找到设置页：%1").arg(identifier);
        return false;
    }
    if(!apply()){
        if(error)*error=status_->text();
        return false;
    }
    updatePageList(pageInfo[targetRow].category,{});
    displayPage(targetRow,isTriggerPage(value));
    return true;
}
void SettingsWindow::closeEvent(QCloseEvent* event){if(apply())event->accept();else event->ignore();}
void SettingsWindow::reject(){close();}
bool SettingsWindow::eventFilter(QObject* watched,QEvent* event)
{
    if (event->type() == QEvent::MouseButtonDblClick && watched->property("leftButtonAssistActionColumn").isValid()) {
        const int column = watched->property("leftButtonAssistActionColumn").toInt();
        for (int row = 0; row < leftButtonAssistTable_->rowCount(); ++row) {
            if (leftButtonAssistTable_->cellWidget(row, column) == watched) {
                editLeftButtonAssistAction(row, column);
                return true;
            }
        }
    }
    if(event->type()==QEvent::Wheel&&(watched==categories_||watched==pages_||watched==categories_->viewport()||watched==pages_->viewport())){
        const int delta=static_cast<QWheelEvent*>(event)->angleDelta().y();if(!delta)return true;
        const int row=categories_->currentRow()+(delta>0?-1:1);if(row>=0&&row<categories_->count())categories_->setCurrentRow(row);return true;
    }return QDialog::eventFilter(watched,event);
}
void SettingsWindow::appendTextCommand(const TextCommandRule& rule)
{
    const int row = textCommandsTable_->rowCount();
    textCommandsTable_->insertRow(row);
    populateTextCommandRow(row, rule);
}

void SettingsWindow::populateTextCommandRow(int row, const TextCommandRule& rule)
{
    auto* table = textCommandsTable_;
    const auto put = [table, row](int column, const QString& value) {
        table->setItem(row, column, new QTableWidgetItem(value));
    };
    const auto check = [table, row](int column, bool checked) {
        auto* item = new QTableWidgetItem;
        item->setFlags((item->flags() | Qt::ItemIsUserCheckable) & ~Qt::ItemIsEditable);
        item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
        table->setItem(row, column, item);
    };
    put(Keyword, rule.keyword);
    table->item(row, Keyword)->setData(Qt::UserRole, rule.id.isEmpty() ? newId() : rule.id);
    put(ActionId, rule.actionId);
    table->item(row, ActionId)->setToolTip(actionTitles_.value(rule.actionId));
    put(Replacement, rule.replacementText);
    put(Process, rule.processFilter);
    put(Parameters, rule.parameters);
    put(Description, rule.description);
    put(Group, rule.group);
    put(Shortcut, rule.shortcut);
    put(InputScript, rule.inputScript);
    const auto& op = rule.operation;
    auto* summary = new QTableWidgetItem;
    summary->setFlags(summary->flags() & ~Qt::ItemIsEditable);
    summary->setData(Qt::UserRole, QVariant::fromValue(op));
    if (op.type != QuickActionType::None) {
        const auto label = quickActionTypeLabel(op.type);
        summary->setText(label.section(QStringLiteral("（"), 0, 0) + QStringLiteral(" · ")
                         + quickActionLabel(op, {}));
        summary->setToolTip(label + "\n" + op.content + "\n" + op.parameters);
    } else summary->setToolTip(QStringLiteral("双击编辑操作类型"));
    table->setItem(row, QuickOperation, summary);
    check(Enabled, rule.enabled);
    check(CaseSensitive, rule.caseSensitive);
    check(Regex, rule.regularExpression);
    check(FirstCapture, rule.passFirstCaptureAsParameter);
    check(ImeBackspace, rule.imeBackspace);
    table->item(row, ImeBackspace)->setToolTip(QStringLiteral(
        "缩写已上屏时勾选，用退格删除。缩写仍在候选框中时取消勾选，用 Esc 取消候选。"));
    auto* trigger = new QComboBox;
    trigger->addItem(QStringLiteral("即时"), QString());
    trigger->addItem(QStringLiteral("默认"), QStringLiteral("Default"));
    for (const auto* key : {"Tab", "Enter", "Space"})
        trigger->addItem(QString::fromLatin1(key), QString::fromLatin1(key));
    enableTextCommandKeyCapture(*trigger, QStringLiteral("Default"));
    const auto key = normalizeTextCommandTriggerKey(rule.triggerKey);
    selectTextCommandKey(*trigger, key.isEmpty() ? rule.triggerKey : key);
    table->setCellWidget(row, TriggerKey, trigger);
}

TextCommandRule SettingsWindow::textCommandAt(int row) const
{
    const auto item = [&](int column) { return textCommandsTable_->item(row, column); };
    const auto checked = [&](int column) { return item(column)->checkState() == Qt::Checked; };
    TextCommandRule rule;
    rule.id = item(Keyword)->data(Qt::UserRole).toString();
    rule.keyword = item(Keyword)->text();
    rule.actionId = item(ActionId)->text().trimmed();
    rule.replacementText = item(Replacement)->text();
    rule.processFilter = item(Process)->text().trimmed();
    rule.parameters = item(Parameters)->text();
    rule.description = item(Description)->text();
    rule.group = item(Group)->text().trimmed();
    rule.enabled = checked(Enabled);
    rule.caseSensitive = checked(CaseSensitive);
    rule.regularExpression = checked(Regex);
    rule.passFirstCaptureAsParameter = checked(FirstCapture);
    rule.imeBackspace = checked(ImeBackspace);
    rule.shortcut = item(Shortcut)->text().trimmed();
    rule.inputScript = item(InputScript)->text();
    rule.operation = item(QuickOperation)->data(Qt::UserRole).value<QuickAction>();
    rule.triggerKey = qobject_cast<QComboBox*>(textCommandsTable_->cellWidget(row, TriggerKey))->currentData().toString();
    return rule;
}

void SettingsWindow::editTextCommand(int row)
{
    if (row < 0 || row >= textCommandsTable_->rowCount() || textCommandsTable_->isRowHidden(row)) return;
    auto rule = textCommandAt(row);
    QDialog dialog(this);
    dialog.setObjectName("settingsEditTextCommand");
    dialog.setWindowTitle(QStringLiteral("编辑文本指令"));
    dialog.resize(550, 510);
    auto* form = new QFormLayout(&dialog);
    const auto line = [&](const QString& label, const QString& value, const char* name) {
        auto* field = new QLineEdit(value);
        field->setObjectName(QString::fromLatin1(name));
        form->addRow(label, field);
        return field;
    };
    const auto check = [&](const QString& label, bool value) {
        auto* field = new QCheckBox(label);
        field->setChecked(value);
        form->addRow(field);
        return field;
    };
    auto* keyword = line(QStringLiteral("缩写 / 正则"), rule.keyword, "textCommandEditKeyword");
    auto* enabled = check(QStringLiteral("启用"), rule.enabled);
    auto* regex = check(QStringLiteral("使用正则表达式"), rule.regularExpression);
    auto* first = check(QStringLiteral("取首个正则捕获组作为动作参数"), rule.passFirstCaptureAsParameter);
    first->setEnabled(regex->isChecked());
    connect(regex, &QCheckBox::toggled, first, &QWidget::setEnabled);
    auto* cs = check(QStringLiteral("区分大小写"), rule.caseSensitive);
    auto* ime = check(QStringLiteral("输入法开启时用退格删除缩写"), rule.imeBackspace);
    auto* description = line(QStringLiteral("说明"), rule.description, "textCommandEditDescription");
    auto* group = line(QStringLiteral("分组"), rule.group, "textCommandEditGroup");
    auto* process = line(QStringLiteral("生效进程"), rule.processFilter, "textCommandEditProcess");
    auto* trigger = new QComboBox;
    trigger->addItem(QStringLiteral("即时"), QString());
    trigger->addItem(QStringLiteral("默认"), QStringLiteral("Default"));
    for (const auto* key : {"Tab", "Enter", "Space"})
        trigger->addItem(QString::fromLatin1(key), QString::fromLatin1(key));
    enableTextCommandKeyCapture(*trigger, QStringLiteral("Default"));
    selectTextCommandKey(*trigger, rule.triggerKey);
    form->addRow(QStringLiteral("触发键"), trigger);
    auto* type = new QComboBox;
    type->setObjectName("textCommandEditType");
    type->addItem(QStringLiteral("- 无 -"), "none");
    type->addItem(quickActionTypeLabel(QuickActionType::Keystroke), "keystroke");
    type->addItem(quickActionTypeLabel(QuickActionType::SendKeys), "sendKeys");
    for (const auto kind : textCommandOperationTypes()) type->addItem(quickActionTypeLabel(kind), quickActionTypeKey(kind));
    type->addItem(QStringLiteral("运行 ActionPanel 动作"), "action");
    type->addItem(QStringLiteral("替换文本（支持正则捕获组）"), "replacement");
    type->addItem(QStringLiteral("替换文本并运行动作"), "combined");
    form->addRow(QStringLiteral("操作类型"), type);
    auto* action = new QComboBox;
    action->setObjectName("textCommandEditAction");
    action->setEditable(true);
    action->setInsertPolicy(QComboBox::NoInsert);
    action->lineEdit()->setPlaceholderText(QStringLiteral("搜索动作名称或填写动作 ID"));
    action->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    action->setMinimumContentsLength(20);
    QHash<QString, int> titleCounts;
    for (const auto& title : std::as_const(actionTitles_)) ++titleCounts[title];
    for (auto it = actionTitles_.cbegin(); it != actionTitles_.cend(); ++it) {
        const QString label = it.value().isEmpty() ? it.key() : titleCounts.value(it.value()) > 1
            ? it.value() + QStringLiteral(" · ") + it.key() : it.value();
        action->addItem(label, it.key());
        action->setItemData(action->count() - 1, it.key(), Qt::ToolTipRole);
    }
    action->model()->sort(0);
    action->completer()->setCompletionMode(QCompleter::PopupCompletion);
    action->completer()->setFilterMode(Qt::MatchContains);
    action->completer()->setCaseSensitivity(Qt::CaseInsensitive);
    const int currentAction = action->findData(rule.actionId);
    action->setCurrentIndex(currentAction);
    if (currentAction < 0) action->setEditText(rule.actionId);
    form->addRow(QStringLiteral("动作"), action);
    auto* params = line(QStringLiteral("动作参数"), rule.parameters, "textCommandEditParameters");
    auto* replacement = new QPlainTextEdit(rule.replacementText);
    replacement->setObjectName("textCommandEditReplacement");
    replacement->setMaximumHeight(80);
    form->addRow(QStringLiteral("替换文本"), replacement);
    const auto savedShortcut = rule.shortcut;
    const auto savedSequence = QKeySequence::fromString(savedShortcut, QKeySequence::PortableText);
    auto* shortcut = new QKeySequenceEdit(savedSequence);
    shortcut->setObjectName("textCommandEditShortcut");
    shortcut->setClearButtonEnabled(true);
    shortcut->setMaximumSequenceLength(4);
    shortcut->setFinishingKeyCombinations({});
    shortcut->setToolTip(QStringLiteral("按下按键组合，最多连续录入四组。点击右侧清除。"));
    form->addRow(QStringLiteral("按键组合"), shortcut);
    auto* inputScript = new QPlainTextEdit(rule.inputScript);
    inputScript->setObjectName("textCommandEditInputScript");
    inputScript->setPlaceholderText(QStringLiteral("例如 ^b 或 {HOME}+{END}，也可填写 FILE:文件路径"));
    inputScript->setMaximumHeight(74);
    form->addRow(QStringLiteral("键入内容（模拟按键 B）"), inputScript);
    auto* operation = new QComboBox;
    operation->setObjectName("textCommandEditOperation");
    for (const auto& entry : quickOperations()) operation->addItem(entry.second, entry.first);
    form->addRow(QStringLiteral("常用功能"), operation);
    auto* opParams = line(QStringLiteral("功能参数"), rule.operation.parameters, "textCommandEditOperationParams");
    auto* content = new QPlainTextEdit;
    content->setObjectName("textCommandEditContent");
    content->setMaximumHeight(110);
    form->addRow(QStringLiteral("内容"), content);
    QString selected = quickActionTypeKey(rule.operation.type);
    if (rule.operation.type == QuickActionType::Operation)
        operation->setCurrentIndex(operation->findData(rule.operation.content));
    else content->setPlainText(rule.operation.content);
    if (!rule.actionId.isEmpty()) selected = rule.replacementText.isEmpty() ? "action" : "combined";
    else if (!rule.replacementText.isEmpty()) selected = "replacement";
    else if (!rule.shortcut.isEmpty()) selected = "keystroke";
    else if (!rule.inputScript.isEmpty()) selected = "sendKeys";
    type->setCurrentIndex(type->findData(selected));
    const auto refreshOperation = [=] {
        const auto key = type->currentData().toString();
        const auto op = operation->currentData().toString();
        form->setRowVisible(action, key == "action" || key == "combined");
        form->setRowVisible(params, key == "action" || key == "combined");
        form->setRowVisible(replacement, key == "replacement" || key == "combined");
        form->setRowVisible(shortcut, key == "keystroke");
        form->setRowVisible(inputScript, key == "sendKeys");
        form->setRowVisible(operation, key == "operation");
        form->setRowVisible(opParams, key == "operation" && quickOperationSupportsParameters(op));
        opParams->setPlaceholderText(op == "quicker_show_search" ? QStringLiteral("预置搜索词") : QStringLiteral("场景标识"));
        const bool showContent = key == "inputText" || key == "pasteText" || key == "pasteHtml"
            || key == "inputScript" || key == "runOrOpen" || key == "inputRecord";
        form->setRowVisible(content, showContent);
        if (auto* label = qobject_cast<QLabel*>(form->labelForField(content)))
            label->setText(key == "inputRecord" ? QStringLiteral("录制数据") : QStringLiteral("内容"));
        if (key == "inputRecord") content->setPlaceholderText(inputRecordHint());
        else if (key == "inputScript") content->setPlaceholderText(QStringLiteral("input:示例\ndelay:100\nhotkey:End"));
        else if (key == "runOrOpen") content->setPlaceholderText(QStringLiteral("程序、文件、文件夹或网址"));
        else if (key == "pasteHtml") content->setPlaceholderText(QStringLiteral("<strong>示例</strong>"));
        else content->setPlaceholderText(QStringLiteral("可使用 FILE:文件路径、{cliptext}、{0:yyyy-MM-dd}"));
    };
    connect(type, &QComboBox::currentIndexChanged, &dialog, refreshOperation);
    connect(operation, &QComboBox::currentIndexChanged, &dialog, refreshOperation);
    refreshOperation();
    auto* status = new QLabel;
    status->setObjectName("textCommandEditStatus");
    status->setWordWrap(true);
    form->addRow(status);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        rule.keyword = keyword->text();
        rule.enabled = enabled->isChecked();
        rule.regularExpression = regex->isChecked();
        rule.passFirstCaptureAsParameter = first->isChecked();
        rule.caseSensitive = cs->isChecked();
        rule.imeBackspace = ime->isChecked();
        rule.description = description->text();
        rule.group = group->text().trimmed();
        rule.processFilter = process->text().trimmed();
        rule.triggerKey = trigger->currentData().toString();
        const auto key = type->currentData().toString();
        const bool run = key == "action" || key == "combined";
        const auto actionText = action->currentText().trimmed();
        int index = action->currentIndex();
        if (index < 0 || action->itemText(index) != actionText) index = action->findText(actionText);
        rule.actionId = !run ? QString() : index >= 0 ? action->itemData(index).toString() : actionText;
        rule.parameters = run || key == selected ? params->text() : QString();
        rule.replacementText = key == "replacement" || key == "combined" ? replacement->toPlainText() : QString();
        rule.shortcut = key != "keystroke" ? QString() : shortcut->keySequence() == savedSequence
            ? savedShortcut : shortcut->keySequence().toString(QKeySequence::PortableText);
        rule.inputScript = key == "sendKeys" ? inputScript->toPlainText() : QString();
        rule.operation = {};
        for (const auto kind : textCommandOperationTypes()) {
            if (key != quickActionTypeKey(kind)) continue;
            rule.operation.type = kind;
            if (kind == QuickActionType::Operation) {
                rule.operation.content = operation->currentData().toString();
                if (quickOperationSupportsParameters(rule.operation.content))
                    rule.operation.parameters = opParams->text();
            } else rule.operation.content = content->toPlainText();
        }
        if ((run && rule.actionId.isEmpty()) || (key == "keystroke" && rule.shortcut.isEmpty())
            || (key == "sendKeys" && rule.inputScript.isEmpty())
            || ((key == "replacement" || key == "combined") && rule.replacementText.isEmpty())) {
            status->setText(QStringLiteral("请填写所选操作的内容。"));
            return;
        }
        const auto error = validateTextCommand(rule);
        if (!error.isEmpty()) { status->setText(error); return; }
        dialog.accept();
    });
    if (dialog.exec() != QDialog::Accepted) return;
    {
        const QSignalBlocker blocked(textCommandsTable_);
        populateTextCommandRow(row, rule);
    }
    refreshTextCommandGroups();
    setAutomationStatus(QStringLiteral("文本指令草稿已更新。保存后生效。"));
}

void SettingsWindow::removeSelectedTextCommands()
{
    auto rows = selectedTextCommandRows();
    std::sort(rows.begin(), rows.end(), std::greater<int>());
    for (const auto row : rows) textCommandsTable_->removeRow(row);
    refreshTextCommandGroups();
}

void SettingsWindow::moveSelectedTextCommands()
{
    const auto rows = selectedTextCommandRows();
    if (rows.isEmpty()) return;
    QStringList groups{QString()};
    for (int i = 2; i < textCommandGroup_->count(); ++i)
        groups.append(textCommandGroup_->itemData(i).toString());
    bool accepted = false;
    const auto group = QInputDialog::getItem(this, QStringLiteral("移动到分组"),
        QStringLiteral("选择或输入分组名称，留空移到未分组。"), groups, 0, true, &accepted).trimmed();
    if (!accepted) return;
    {
        const QSignalBlocker blocked(textCommandsTable_);
        for (const auto row : rows) textCommandsTable_->item(row, Group)->setText(group);
    }
    refreshTextCommandGroups();
}

void SettingsWindow::refreshTextCommandGroups()
{
    const int previous = textCommandGroup_->currentIndex();
    const QString group = textCommandGroup_->currentData().toString();
    QStringList groups;
    for (int row = 0; row < textCommandsTable_->rowCount(); ++row) {
        const auto* item = textCommandsTable_->item(row, Group);
        const auto name = item ? item->text().trimmed() : QString();
        if (!name.isEmpty() && !groups.contains(name)) groups.append(name);
    }
    groups.sort(Qt::CaseInsensitive);
    const QSignalBlocker blocked(textCommandGroup_);
    textCommandGroup_->clear();
    textCommandGroup_->addItem(QStringLiteral("全部分组"));
    textCommandGroup_->addItem(QStringLiteral("未分组"));
    for (const auto& name : groups) textCommandGroup_->addItem(name, name);
    const int next = previous < 2 ? previous : textCommandGroup_->findData(group);
    textCommandGroup_->setCurrentIndex(qMax(0, next));
    filterTextCommands();
}

void SettingsWindow::filterTextCommands()
{
    const QString query = textCommandSearch_->text().trimmed();
    const int groupIndex = textCommandGroup_->currentIndex();
    const QString group = textCommandGroup_->currentData().toString();
    int visible = 0;
    const int total = textCommandsTable_->rowCount();
    for (int row = 0; row < total; ++row) {
        const auto field = [&](int column) {
            const auto* item = textCommandsTable_->item(row, column);
            return item ? item->text() : QString();
        };
        bool matches = query.isEmpty();
        for (const int column : {Keyword, Description, Group, Process, ActionId, Replacement, Parameters, Shortcut, InputScript, QuickOperation}) {
            if (matches) break;
            matches = field(column).contains(query, Qt::CaseInsensitive);
            if (!matches && column == ActionId)
                matches = actionTitles_.value(field(ActionId)).contains(query, Qt::CaseInsensitive);
            if (!matches && column == QuickOperation) {
                if (auto* item = textCommandsTable_->item(row, QuickOperation))
                    matches = item->toolTip().contains(query, Qt::CaseInsensitive);
            }
        }
        const bool shown = matches && (groupIndex <= 0 || field(Group).trimmed() == group);
        textCommandsTable_->setRowHidden(row, !shown);
        visible += int(shown);
    }
    textCommandCount_->setText(QStringLiteral("%1 / %2 条").arg(visible).arg(total));
}

QList<int> SettingsWindow::selectedTextCommandRows() const
{
    QList<int> result;
    for (const auto& index : textCommandsTable_->selectionModel()->selectedRows()) {
        if (!textCommandsTable_->isRowHidden(index.row())) result.append(index.row());
    }
    return result;
}

QVector<TextCommandRule> SettingsWindow::selectedTextCommands() const
{
    auto rows = selectedTextCommandRows();
    std::sort(rows.begin(), rows.end());
    QVector<TextCommandRule> rules;
    for (const int row : rows) rules.append(textCommandAt(row));
    return rules;
}

void SettingsWindow::exportTextCommandSelection()
{
    const auto rules = selectedTextCommands();
    if (rules.isEmpty()) {
        setAutomationStatus(QStringLiteral("请选择要导出的文本指令。"));
        return;
    }
    QFileDialog picker(this, QStringLiteral("导出文本指令"), dataFolderPath_,
                       QStringLiteral("文本指令包 (*.aptext.json)"));
    picker.setAcceptMode(QFileDialog::AcceptSave);
    picker.setDefaultSuffix(QStringLiteral("aptext.json"));
    picker.selectFile(QStringLiteral("text-commands.aptext.json"));
    if (picker.exec() != QDialog::Accepted) return;
    QString error;
    if (!saveTextCommandPackage(picker.selectedFiles().constFirst(), rules, error)) {
        setAutomationStatus(QStringLiteral("导出文本指令失败：%1").arg(error));
        return;
    }
    setAutomationStatus(QStringLiteral("已导出 %1 条文本指令。").arg(rules.size()));
}

void SettingsWindow::importTextCommandSelection()
{
    const auto path = QFileDialog::getOpenFileName(this, QStringLiteral("导入文本指令"), dataFolderPath_,
        QStringLiteral("文本指令包 (*.aptext.json);;JSON 文件 (*.json)"));
    if (path.isEmpty()) return;
    QVector<TextCommandRule> rules;
    QString error;
    if (!loadTextCommandPackage(path, rules, error)) {
        setAutomationStatus(QStringLiteral("导入文本指令失败：%1").arg(error));
        return;
    }
    previewTextCommands(std::move(rules));
}

void SettingsWindow::previewTextCommands(QVector<TextCommandRule> rules, const QString& source)
{
    const auto config = pendingAutomationConfig();
    const auto conflictsWith = [&config](const TextCommandRule& rule, const QVector<TextCommandRule>& existing) {
        return std::any_of(existing.cbegin(), existing.cend(), [&](const TextCommandRule& other) {
            return textCommandConflicts(rule, other, config.textCommandDefaultKey);
        });
    };
    QDialog preview(this);
    preview.setObjectName("settingsTextCommandImportPreview");
    preview.setWindowTitle(QStringLiteral("选择要导入的文本指令"));
    preview.resize(540, 330);
    auto* layout = new QVBoxLayout(&preview);
    if (!source.isEmpty()) {
        auto* origin = new QLabel(QStringLiteral("下载来源  %1").arg(source));
        origin->setTextFormat(Qt::PlainText);
        origin->setWordWrap(true);
        layout->addWidget(origin);
    }
    auto* hint = new QLabel(QStringLiteral("冲突规则会跳过。引用本机不存在的动作时，规则会以停用状态导入。"));
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto* list = new QListWidget;
    list->setObjectName("settingsTextCommandImportRules");
    layout->addWidget(list);
    for (auto& rule : rules) {
        const bool conflict = conflictsWith(rule, config.textCommands);
        const bool missing = !rule.actionId.isEmpty() && !actionTitles_.contains(rule.actionId);
        QString label = rule.keyword;
        if (!rule.description.isEmpty()) label += QStringLiteral(" · ") + rule.description;
        if (rule.operation.type != QuickActionType::None)
            label += QStringLiteral(" · ") + quickActionTypeLabel(rule.operation.type) + QStringLiteral(" · ")
                + quickActionLabel(rule.operation, {});
        if (conflict) label += QStringLiteral("（与本地规则冲突）");
        if (missing) {
            label += QStringLiteral("（动作不存在，将停用）");
            rule.enabled = false;
        }
        auto* item = new QListWidgetItem(label, list);
        if (rule.operation.type != QuickActionType::None)
            item->setToolTip(rule.operation.content + "\n" + rule.operation.parameters);
        item->setFlags(conflict ? item->flags() & ~Qt::ItemIsEnabled : item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(conflict ? Qt::Unchecked : Qt::Checked);
    }
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    if (!source.isEmpty()) {
        auto* detail = new QPlainTextEdit;
        detail->setObjectName("textCommandDownloadDetails");
        detail->setReadOnly(true);
        detail->setPlaceholderText(QStringLiteral("选择规则以核对完整内容"));
        detail->setMaximumHeight(150);
        layout->addWidget(detail);
        connect(list, &QListWidget::currentRowChanged, &preview, [detail, &rules](int row) {
            if (row < 0 || row >= rules.size()) { detail->clear(); return; }
            AutomationTriggerConfig entry;
            entry.textCommands = {rules.at(row)};
            const auto item = serializeAutomationConfig(entry)["textCommands"].toArray().first().toObject();
            detail->setPlainText(QString::fromUtf8(QJsonDocument(item).toJson()));
        });
        list->setCurrentRow(0);
        preview.resize(580, 480);
    }
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("导入选中规则"));
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &preview, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &preview, &QDialog::reject);
    if (preview.exec() != QDialog::Accepted) return;

    QVector<TextCommandRule> accepted;
    for (int row = 0; row < list->count(); ++row) {
        auto rule = rules.at(row);
        const auto* item = list->item(row);
        if (!(item->flags() & Qt::ItemIsEnabled) || item->checkState() != Qt::Checked
            || conflictsWith(rule, accepted)) continue;
        rule.id = newId();
        accepted.append(std::move(rule));
    }
    if (accepted.isEmpty()) {
        setAutomationStatus(QStringLiteral("没有导入任何文本指令。"));
        return;
    }
    {
        const QSignalBlocker blocked(textCommandsTable_);
        for (const auto& rule : accepted) appendTextCommand(rule);
    }
    textCommandSearch_->clear();
    textCommandGroup_->setCurrentIndex(0);
    refreshTextCommandGroups();
    setAutomationStatus(QStringLiteral("已导入 %1 条，跳过 %2 条。保存后生效。")
                        .arg(accepted.size()).arg(rules.size() - accepted.size()));
}

void SettingsWindow::setAutomationStatus(const QString& message)
{
    status_->setText(message);
}

void SettingsWindow::setAutomationConfig(const AutomationTriggerConfig& config)
{
    QSignalBlocker b1(textCommandsTable_),b2(extendedHotkeysTable_),b3(autoTriggersTable_);
    textCommandsEnabled_->setChecked(config.textCommandsEnabled);
    const auto key = normalizeTextCommandTriggerKey(config.textCommandDefaultKey);
    selectTextCommandKey(*textCommandDefaultKey_, key.isEmpty() ? QStringLiteral("Tab") : key);
    textCommandExcludedProcesses_->setText(config.textCommandExcludedProcesses);
    savedExtendedHotkeys_.clear();savedAutoTriggers_.clear();
    textCommandsTable_->setRowCount(0);
    for (const auto& tc : config.textCommands) appendTextCommand(tc);
    refreshTextCommandGroups();
    extendedHotkeysTable_->setRowCount(0);
    for(const auto& hk:config.extendedHotkeys){
        const QString id=hk.id.isEmpty()?newId():hk.id;
        auto copy=hk;copy.id=id;savedExtendedHotkeys_.insert(id,copy);
        const int r=extendedHotkeysTable_->rowCount();extendedHotkeysTable_->insertRow(r);
        const QString kind=hk.kind==ExtendedHotkeyKind::HoldKey?QStringLiteral("holdKey"):(hk.kind==ExtendedHotkeyKind::KeySequence?QStringLiteral("keySequence"):QStringLiteral("doubleTap"));
        extendedHotkeysTable_->setItem(r,0,new QTableWidgetItem(kind));
        extendedHotkeysTable_->setItem(r,1,new QTableWidgetItem(hk.key));
        extendedHotkeysTable_->setItem(r,2,new QTableWidgetItem(hk.secondaryKey));
        extendedHotkeysTable_->setItem(r,3,new QTableWidgetItem(QString::number(hk.thresholdMs)));
        extendedHotkeysTable_->setItem(r,4,new QTableWidgetItem(hk.actionId));
        auto* en=new QTableWidgetItem;en->setFlags((en->flags()|Qt::ItemIsUserCheckable)&~Qt::ItemIsEditable);en->setCheckState(hk.enabled?Qt::Checked:Qt::Unchecked);extendedHotkeysTable_->setItem(r,5,en);
        extendedHotkeysTable_->item(r,0)->setData(Qt::UserRole,id);
    }
    autoTriggersTable_->setRowCount(0);
    for(const auto& at:config.autoTriggers){
        const QString id=at.id.isEmpty()?newId():at.id;
        auto copy=at;copy.id=id;savedAutoTriggers_.insert(id,copy);
        const int r=autoTriggersTable_->rowCount();autoTriggersTable_->insertRow(r);
        QString kind=QStringLiteral("interval");
        switch(at.kind){
        case AutoTriggerKind::Startup: kind=QStringLiteral("startup"); break;
        case AutoTriggerKind::Interval: kind=QStringLiteral("interval"); break;
        case AutoTriggerKind::DailyTime: kind=QStringLiteral("dailyTime"); break;
        case AutoTriggerKind::WindowActivated: kind=QStringLiteral("windowActivated"); break;
        case AutoTriggerKind::ClipboardChanged: kind=QStringLiteral("clipboardChanged"); break;
        case AutoTriggerKind::FileModified: kind=QStringLiteral("fileModified"); break;
        case AutoTriggerKind::ProcessStarted: kind=QStringLiteral("processStarted"); break;
        case AutoTriggerKind::ProcessExited: kind=QStringLiteral("processExited"); break;
        case AutoTriggerKind::NetworkConnected: kind=QStringLiteral("networkConnected"); break;
        case AutoTriggerKind::NetworkDisconnected: kind=QStringLiteral("networkDisconnected"); break;
        case AutoTriggerKind::SessionSwitch: kind=QStringLiteral("sessionSwitch"); break;
        case AutoTriggerKind::SessionLock: kind=QStringLiteral("sessionLock"); break;
        case AutoTriggerKind::SessionUnlock: kind=QStringLiteral("sessionUnlock"); break;
        case AutoTriggerKind::SessionLogon: kind=QStringLiteral("sessionLogon"); break;
        case AutoTriggerKind::SessionLogoff: kind=QStringLiteral("sessionLogoff"); break;
        case AutoTriggerKind::SessionRemoteConnect: kind=QStringLiteral("sessionRemoteConnect"); break;
        case AutoTriggerKind::SessionRemoteDisconnect: kind=QStringLiteral("sessionRemoteDisconnect"); break;
        case AutoTriggerKind::SessionConsoleConnect: kind=QStringLiteral("sessionConsoleConnect"); break;
        case AutoTriggerKind::SessionConsoleDisconnect: kind=QStringLiteral("sessionConsoleDisconnect"); break;
        case AutoTriggerKind::PowerResume: kind=QStringLiteral("powerResume"); break;
        case AutoTriggerKind::PowerSuspend: kind=QStringLiteral("powerSuspend"); break;
        case AutoTriggerKind::SessionEnding: kind=QStringLiteral("sessionEnding"); break;
        case AutoTriggerKind::DisplaySettingsChanged: kind=QStringLiteral("displaySettingsChanged"); break;
        case AutoTriggerKind::UserPreferenceChanged: kind=QStringLiteral("userPreferenceChanged"); break;
        }
        autoTriggersTable_->setItem(r,0,new QTableWidgetItem(at.name));
        autoTriggersTable_->setItem(r,1,new QTableWidgetItem(kind));
        autoTriggersTable_->setItem(r,2,new QTableWidgetItem(QString::number(at.intervalSeconds)));
        autoTriggersTable_->setItem(r,3,new QTableWidgetItem(at.timeOfDay));
        autoTriggersTable_->setItem(r,4,new QTableWidgetItem(at.matchTarget));
        autoTriggersTable_->setItem(r,5,new QTableWidgetItem(at.actionId));
        auto* en=new QTableWidgetItem;en->setFlags((en->flags()|Qt::ItemIsUserCheckable)&~Qt::ItemIsEditable);en->setCheckState(at.enabled?Qt::Checked:Qt::Unchecked);autoTriggersTable_->setItem(r,6,en);
        autoTriggersTable_->item(r,0)->setData(Qt::UserRole,id);
    }
}
AutomationTriggerConfig SettingsWindow::pendingAutomationConfig() const
{
    AutomationTriggerConfig cfg;
    cfg.textCommandsEnabled = textCommandsEnabled_->isChecked();
    cfg.textCommandDefaultKey = textCommandDefaultKey_->currentData().toString();
    cfg.textCommandExcludedProcesses = textCommandExcludedProcesses_->text().trimmed();
    const auto cell=[](QTableWidget* t,int r,int c){return t->item(r,c)?t->item(r,c)->text().trimmed():QString();};
    for (int row = 0; row < textCommandsTable_->rowCount(); ++row)
        cfg.textCommands.append(textCommandAt(row));
    for(int r=0;r<extendedHotkeysTable_->rowCount();++r){
        const QString key=cell(extendedHotkeysTable_,r,1);if(key.isEmpty())continue;
        QString id=extendedHotkeysTable_->item(r,0)->data(Qt::UserRole).toString();if(id.isEmpty())id=newId();
        ExtendedHotkeyRule hk=savedExtendedHotkeys_.value(id);
        hk.id=id;
        const QString kind=cell(extendedHotkeysTable_,r,0);
        if(kind=="holdKey")hk.kind=ExtendedHotkeyKind::HoldKey;
        else if(kind=="keySequence")hk.kind=ExtendedHotkeyKind::KeySequence;
        else hk.kind=ExtendedHotkeyKind::DoubleTap;
        hk.key=key;hk.secondaryKey=cell(extendedHotkeysTable_,r,2);
        hk.thresholdMs=std::clamp(cell(extendedHotkeysTable_,r,3).toInt(),80,3000);
        hk.actionId=cell(extendedHotkeysTable_,r,4);hk.enabled=!extendedHotkeysTable_->item(r,5)||extendedHotkeysTable_->item(r,5)->checkState()==Qt::Checked;
        cfg.extendedHotkeys.append(hk);
    }
    for(int r=0;r<autoTriggersTable_->rowCount();++r){
        const QString act=cell(autoTriggersTable_,r,5);if(act.isEmpty())continue;
        QString id=autoTriggersTable_->item(r,0)->data(Qt::UserRole).toString();if(id.isEmpty())id=newId();
        AutoTriggerRule at=savedAutoTriggers_.value(id);
        at.id=id;at.name=cell(autoTriggersTable_,r,0);
        const QString kind=cell(autoTriggersTable_,r,1);
        if(kind=="startup")at.kind=AutoTriggerKind::Startup;
        else if(kind=="dailyTime")at.kind=AutoTriggerKind::DailyTime;
        else if(kind=="windowActivated")at.kind=AutoTriggerKind::WindowActivated;
        else if(kind=="clipboardChanged")at.kind=AutoTriggerKind::ClipboardChanged;
        else if(kind=="fileModified")at.kind=AutoTriggerKind::FileModified;
        else if(kind=="processStarted")at.kind=AutoTriggerKind::ProcessStarted;
        else if(kind=="processExited")at.kind=AutoTriggerKind::ProcessExited;
        else if(kind=="networkConnected")at.kind=AutoTriggerKind::NetworkConnected;
        else if(kind=="networkDisconnected")at.kind=AutoTriggerKind::NetworkDisconnected;
        else if(kind=="sessionSwitch")at.kind=AutoTriggerKind::SessionSwitch;
        else if(kind=="sessionLock")at.kind=AutoTriggerKind::SessionLock;
        else if(kind=="sessionUnlock")at.kind=AutoTriggerKind::SessionUnlock;
        else if(kind=="sessionLogon")at.kind=AutoTriggerKind::SessionLogon;
        else if(kind=="sessionLogoff")at.kind=AutoTriggerKind::SessionLogoff;
        else if(kind=="sessionRemoteConnect")at.kind=AutoTriggerKind::SessionRemoteConnect;
        else if(kind=="sessionRemoteDisconnect")at.kind=AutoTriggerKind::SessionRemoteDisconnect;
        else if(kind=="sessionConsoleConnect")at.kind=AutoTriggerKind::SessionConsoleConnect;
        else if(kind=="sessionConsoleDisconnect")at.kind=AutoTriggerKind::SessionConsoleDisconnect;
        else if(kind=="powerResume")at.kind=AutoTriggerKind::PowerResume;
        else if(kind=="powerSuspend")at.kind=AutoTriggerKind::PowerSuspend;
        else if(kind=="sessionEnding")at.kind=AutoTriggerKind::SessionEnding;
        else if(kind=="displaySettingsChanged")at.kind=AutoTriggerKind::DisplaySettingsChanged;
        else if(kind=="userPreferenceChanged")at.kind=AutoTriggerKind::UserPreferenceChanged;
        else at.kind=AutoTriggerKind::Interval;
        at.intervalSeconds=std::clamp(cell(autoTriggersTable_,r,2).toInt(),1,86400);
        at.timeOfDay=cell(autoTriggersTable_,r,3);at.matchTarget=cell(autoTriggersTable_,r,4);at.actionId=act;
        at.enabled=!autoTriggersTable_->item(r,6)||autoTriggersTable_->item(r,6)->checkState()==Qt::Checked;
        cfg.autoTriggers.append(at);
    }
    return cfg;
}
void SettingsWindow::setFloatingConfigs(const QVector<FloatingWidgetConfig>& configs)
{
    QSignalBlocker b(floatingTable_);
    savedFloatingConfigs_.clear();
    floatingTable_->setRowCount(0);
    for(const auto& f:configs) appendFloatingConfig(f);
}

void SettingsWindow::appendFloatingConfig(const FloatingWidgetConfig& f)
{
    QSignalBlocker block(floatingTable_);
    const QString id=f.id.isEmpty()?newId():f.id;
    auto copy=f;copy.id=id;savedFloatingConfigs_.insert(id,copy);
    const int r=floatingTable_->rowCount();floatingTable_->insertRow(r);
    const QString kind=f.kind==FloatingKind::TextNote?QStringLiteral("textNote")
        :(f.kind==FloatingKind::TriggerOrb?QStringLiteral("triggerOrb")
        :(f.kind==FloatingKind::ActionGrid?QStringLiteral("actionGrid"):QStringLiteral("actionButton")));
    const QString actionSpec = !f.pageId.isEmpty() ? f.pageId : (f.kind==FloatingKind::ActionGrid)
        ? (f.actionIds.join(QLatin1Char(';')) + (f.columns > 0 ? QStringLiteral("|%1").arg(f.columns) : QString()))
        : f.actionId;
    floatingTable_->setItem(r,0,new QTableWidgetItem(f.title));
    floatingTable_->setItem(r,1,new QTableWidgetItem(kind));
    floatingTable_->setItem(r,2,new QTableWidgetItem(actionSpec));
    if(!f.pageId.isEmpty()){
        floatingTable_->item(r,1)->setText(QStringLiteral("悬浮动作页"));
        for(int col:{0,1,2}){
            auto* item=floatingTable_->item(r,col);
            item->setFlags(item->flags() & ~Qt::ItemIsEditable);
            item->setToolTip(QStringLiteral("跟随源动作页更新，内容请在场景与动作管理中修改。"));
        }
    }
    floatingTable_->setItem(r,3,new QTableWidgetItem(f.boundProcess));
    floatingTable_->setItem(r,4,new QTableWidgetItem(QStringLiteral("%1,%2").arg(f.position.x()).arg(f.position.y())));
    floatingTable_->setItem(r,5,new QTableWidgetItem(QStringLiteral("%1,%2").arg(f.size.width()).arg(f.size.height())));
    floatingTable_->setItem(r,6,new QTableWidgetItem(QString::number(f.opacity)));
    auto* top=new QTableWidgetItem;top->setFlags((top->flags()|Qt::ItemIsUserCheckable)&~Qt::ItemIsEditable);top->setCheckState(f.topmost?Qt::Checked:Qt::Unchecked);floatingTable_->setItem(r,7,top);
    floatingTable_->item(r,0)->setData(Qt::UserRole,id);
}
void SettingsWindow::updateFloatingConfig(const FloatingWidgetConfig& cfg)
{
    if(!savedFloatingConfigs_.contains(cfg.id))return;
    const auto before=savedFloatingConfigs_.value(cfg.id);
    savedFloatingConfigs_[cfg.id]=cfg;
    const QSignalBlocker block(floatingTable_);
    for(int row=0;row<floatingTable_->rowCount();++row){
        if(floatingTable_->item(row,0)->data(Qt::UserRole).toString()!=cfg.id)continue;
        if(before.position!=cfg.position)
            floatingTable_->item(row,4)->setText(QStringLiteral("%1,%2").arg(cfg.position.x()).arg(cfg.position.y()));
        if(before.boundProcess!=cfg.boundProcess)floatingTable_->item(row,3)->setText(cfg.boundProcess);
        if(before.topmost!=cfg.topmost)floatingTable_->item(row,7)->setCheckState(cfg.topmost?Qt::Checked:Qt::Unchecked);
        break;
    }
}

void SettingsWindow::removeFloatingConfigs(const QSet<QString>& ids)
{
    const QSignalBlocker block(floatingTable_);
    for(const auto& id:ids)savedFloatingConfigs_.remove(id);
    for(int row=floatingTable_->rowCount()-1;row>=0;--row){
        const auto* item=floatingTable_->item(row,0);
        if(item && ids.contains(item->data(Qt::UserRole).toString()))floatingTable_->removeRow(row);
    }
}

void SettingsWindow::refreshNotePositions(const QVector<FloatingWidgetConfig>& configs)
{
    QSignalBlocker block(floatingTable_);
    QMap<QString,QPoint> positions;
    for (const auto& cfg : configs) {
        if (cfg.kind != FloatingKind::TextNote) continue;
        positions.insert(cfg.id, cfg.position);
        if (savedFloatingConfigs_.contains(cfg.id))
            savedFloatingConfigs_[cfg.id].position = cfg.position;
    }
    for (int row = 0; row < floatingTable_->rowCount(); ++row) {
        const auto id = floatingTable_->item(row,0)->data(Qt::UserRole).toString();
        if (!positions.contains(id)) continue;
        const auto point = positions.value(id);
        floatingTable_->item(row,4)->setText(QStringLiteral("%1,%2").arg(point.x()).arg(point.y()));
    }
}

QVector<FloatingWidgetConfig> SettingsWindow::pendingFloatingConfigs() const
{
    QVector<FloatingWidgetConfig> list;
    const auto cell=[](QTableWidget* t,int r,int c){return t->item(r,c)?t->item(r,c)->text().trimmed():QString();};
    for(int r=0;r<floatingTable_->rowCount();++r){
        QString id=floatingTable_->item(r,0)->data(Qt::UserRole).toString();if(id.isEmpty())id=newId();
        FloatingWidgetConfig f=savedFloatingConfigs_.value(id);
        f.id=id;
        f.title=cell(floatingTable_,r,0);
        const QString kind=cell(floatingTable_,r,1);
        if(!f.pageId.isEmpty())f.kind=FloatingKind::ActionGrid;
        else if(kind=="textNote")f.kind=FloatingKind::TextNote;
        else if(kind=="triggerOrb")f.kind=FloatingKind::TriggerOrb;
        else if(kind=="actionGrid")f.kind=FloatingKind::ActionGrid;
        else f.kind=FloatingKind::ActionButton;
        if(f.kind!=FloatingKind::ActionButton)f.panelButton=false;
        const QString actionCell=cell(floatingTable_,r,2);
        if(!f.pageId.isEmpty()){
            f.actionIds.clear();
            f.actionId.clear();
        }else if(f.kind==FloatingKind::ActionGrid){
            const auto parts=actionCell.split(QLatin1Char('|'));
            f.actionIds=parts.value(0).split(QLatin1Char(';'),Qt::SkipEmptyParts);
            for(auto& aid:f.actionIds)aid=aid.trimmed();
            f.columns=parts.size()>1?std::clamp(parts[1].trimmed().toInt(),1,8):std::max(1,f.columns);
            f.actionId=f.actionIds.isEmpty()?QString():f.actionIds.first();
        }else{
            f.actionId=actionCell;
        }
        f.boundProcess=cell(floatingTable_,r,3);
        const auto posParts=cell(floatingTable_,r,4).split(QLatin1Char(','));
        if(posParts.size()==2)f.position=QPoint(posParts[0].toInt(),posParts[1].toInt());
        const auto sizeParts=cell(floatingTable_,r,5).split(QLatin1Char(','));
        if(sizeParts.size()==2)f.size=QSize(std::clamp(sizeParts[0].toInt(),28,1200),std::clamp(sizeParts[1].toInt(),28,900));
        if(!f.pageId.isEmpty())f.size=f.size.expandedTo(QSize(180,206));
        f.opacity=std::clamp(cell(floatingTable_,r,6).toInt(),20,100);
        f.topmost=!floatingTable_->item(r,7)||floatingTable_->item(r,7)->checkState()==Qt::Checked;
        list.append(f);
    }
    return list;
}
void SettingsWindow::setAutoStartChecked(bool enabled)
{
    QSignalBlocker b(autoStart_),guard(generalStartup_);
    autoStart_->setChecked(enabled);
    generalStartup_->setChecked(enabled);
}
void SettingsWindow::setBackupEntries(const QVector<BackupEntry>& entries)
{
    backupList_->clear();
    for(const auto& e:entries){
        auto* item=new QListWidgetItem(QStringLiteral("%1 · %2 字节 · %3").arg(e.fileName).arg(e.sizeBytes).arg(e.createdAt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))),backupList_);
        item->setData(Qt::UserRole,e.filePath);
    }
}
void SettingsWindow::setRecycledEntries(const QVector<RecycledActionEntry>& entries)
{
    recycleList_->clear();
    for(const auto& e:entries){
        auto* item=new QListWidgetItem(QStringLiteral("%1 (%2) · 删除于 %3").arg(e.action.title,e.action.id.left(8),e.deletedAt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))),recycleList_);
        item->setData(Qt::UserRole,e.filePath);
    }
}
void SettingsWindow::setSyncStatus(const QString& text, bool busy)
{
    syncStatus_->setText(text);
    syncNow_->setEnabled(!busy);
    syncFolder_->setEnabled(!busy);
    findChild<QPushButton*>("settingsBrowseSync")->setEnabled(!busy);
}

void SettingsWindow::setSyncHistory(const QString& text)
{
    syncHistory_->setPlainText(text);
    syncHistory_->moveCursor(QTextCursor::Start);
}

void SettingsWindow::setMaintenanceStatus(const QString& text)
{
    status_->setText(text);
}
void SettingsWindow::setDataFolderPath(const QString& path)
{
    dataFolderPath_=path;
    if(guideBrowser_)guideBrowser_->setHtml(configGuideHtml(dataFolderPath_));
}
QVector<SearchSettingsEntry> SettingsWindow::searchablePages()
{
    QVector<SearchSettingsEntry> pages;
    for (const auto& info : pageInfo)
        pages.append({QString::fromUtf8(info.title),QString::fromUtf8(info.help),QString::fromUtf8(info.subtitle)});
    pages.append({QStringLiteral("动作触发按键"),QString::fromLatin1(triggerPageId),
                  QStringLiteral("弹出面板后用单键运行全局或上下文面板上的动作")});
    return pages;
}

bool SettingsWindow::openSection(Section section)
{
    QString page;
    QWidget* target=nullptr;
    switch (section) {
    case Section::ExtendedHotkeys: page="textcommand"; target=extendedHotkeysTable_; break;
    case Section::TextCommands: page="textcommand"; target=textCommandSearch_; break;
    case Section::SyncFolder: page="data-sync"; target=syncFolder_; break;
    case Section::SyncHistory: page="data-sync"; target=syncHistory_; break;
    case Section::RecycleBin: page="backup"; target=recycleList_; break;
    case Section::About: page="define-quicker"; break;
    case Section::SuperSearch: page="settings-searchsettings";
        target=extensions_->findChild<QCheckBox*>("extensionEnabled_actions"); break;
    }
    if (!selectPageByIdentifier(page)) return false;
    if (target) {
        target->setFocus(Qt::ShortcutFocusReason);
        if (auto* scroll=qobject_cast<QScrollArea*>(content_->currentWidget()))
            scroll->ensureWidgetVisible(target,12,36);
    }
    return true;
}

void SettingsWindow::showGuidePage()
{
    if(!selectPageByIdentifier("guide"))return;
    if(guideBrowser_)guideBrowser_->scrollToAnchor(QStringLiteral("quickstart"));
}
}

