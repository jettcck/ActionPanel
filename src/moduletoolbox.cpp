#include "moduletoolbox.h"
#include "pinyinsearch.h"
#include <QButtonGroup>
#include <QCollator>
#include <QLocale>
#include <QIcon>
#include <QDesktopServices>
#include <QDrag>
#include <QFile>
#include <QJsonDocument>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

namespace ap {
namespace {
const QStringList categories{
    QStringLiteral("全部模块"),QStringLiteral("收藏夹"),QStringLiteral("常用模块"),
    QStringLiteral("输入与自动化"),QStringLiteral("文本与剪贴板"),QStringLiteral("图片与系统"),
    QStringLiteral("文件操作"),QStringLiteral("计算与变量"),QStringLiteral("程序流控制"),QStringLiteral("网络与服务")
};
constexpr auto helpRole=Qt::UserRole+1;
struct ModuleHelp {
    QString page;
    QString summary;
};
ModuleHelp moduleHelp(StepType type)
{
    switch(type){
    case StepType::OpenProgram: return {"run",QStringLiteral("启动指定程序，可传入命令行参数和工作目录。")};
    case StepType::OpenFile: return {"run",QStringLiteral("用默认应用打开本地文件。")};
    case StepType::OpenFolder: return {"run",QStringLiteral("在文件管理器中打开目录。")};
    case StepType::OpenUrl: return {"openurl",QStringLiteral("用系统默认或指定的浏览器打开网址。")};
    case StepType::CopyText: return {"writeclipboard",QStringLiteral("将文本放到剪贴板。")};
    case StepType::PasteText: return {"outputtext",QStringLiteral("模拟键入或粘贴文本，可在末尾按回车。")};
    case StepType::Wait: return {"delay",QStringLiteral("等待指定的毫秒数后继续执行。")};
    case StepType::SendKeys: return {"sendkeys",QStringLiteral("向当前窗口发送按键或组合键。")};
    case StepType::RunScript: return {"runscript",QStringLiteral("选择脚本类型并运行脚本。")};
    case StepType::LoadPage: return {"quickeroperations",QStringLiteral("切换到指定的动作页。")};
    case StepType::Assign: return {"assign",QStringLiteral("为变量赋值。")};
    case StepType::IfOnly: return {"if",QStringLiteral("满足条件时执行子步骤，否则跳过。")};
    case StepType::If: return {"if",QStringLiteral("根据条件选择执行哪个分支。")};
    case StepType::Repeat: return {"repeat",QStringLiteral("按指定次数执行子步骤。")};
    case StepType::Each: return {"each",QStringLiteral("逐项处理集合里的内容。")};
    case StepType::Break: return {"break",QStringLiteral("退出当前循环。")};
    case StepType::Continue: return {"continue",QStringLiteral("跳过剩余步骤，开始下一轮循环。")};
    case StepType::Return: return {"stop",QStringLiteral("结束执行，可返回结果。")};
    case StepType::Group: return {"group",QStringLiteral("将多条步骤组织成一组。")};
    case StepType::Comment: return {"comment",QStringLiteral("为步骤添加说明，运行时跳过。")};
    case StepType::CallSubprogram: return {"subprogram",QStringLiteral("调用动作内子程序或本地公共子程序。")};
    case StepType::RunAction: return {"runaction",QStringLiteral("运行或停止指定的动作，获取正在运行的实例数。")};
    case StepType::GetClipboard: return {"getclipboardtext",QStringLiteral("读取剪贴板里的文本。")};
    case StepType::GetClipboardText: return {"getclipboardtext",QStringLiteral("将剪贴板文本写入变量。")};
    case StepType::GetClipboardImage: return {"getclipboardimage",QStringLiteral("读取剪贴板中的图片。")};
    case StepType::GetClipboardFiles: return {"getclipboardfiles",QStringLiteral("获取从文件管理器复制的文件路径列表。")};
    case StepType::GetSelectedFiles: return {"getselectedfiles",QStringLiteral("获取文件管理器中选中的项目。")};
    case StepType::SplitText: return {"splitstring",QStringLiteral("按分隔符把文本拆成列表。")};
    case StepType::JoinList: return {"joinlist",QStringLiteral("将列表中的项连接成文本。")};
    case StepType::ReplaceText: return {"strreplace",QStringLiteral("查找并替换文本中的指定内容。")};
    case StepType::ProcessText: return {"stringprocess",QStringLiteral("对文本进行转换、截取或处理。")};
    case StepType::ListOperation: return {"listoperations",QStringLiteral("创建、查询或修改列表。")};
    case StepType::DictionaryOperation: return {"dictoperations",QStringLiteral("读取或修改按键名存储的值。")};
    case StepType::ReadTextFile: return {"readfile",QStringLiteral("读取本地文件的文本内容。")};
    case StepType::WriteTextFile: return {"writetextfile",QStringLiteral("将文本写入指定文件。")};
    case StepType::GetDateTime: return {"gettime",QStringLiteral("获取日期和时间并设置输出格式。")};
    case StepType::StateStorage: return {"statestorage",QStringLiteral("存取动作或全局状态，设置徽标文字、图标和附加的右键菜单项。")};
    case StepType::ScreenCapture: return {"screencapture",QStringLiteral("将屏幕内容捕获为图片。")};
    case StepType::RecordInput: return {"record",QStringLiteral("记录鼠标和键盘操作。")};
    case StepType::PlayInput: return {"playrecord",QStringLiteral("重放已记录的操作。")};
    case StepType::CheckPathExists: return {"checkpathexists",QStringLiteral("检查文件或目录是否存在。")};
    case StepType::CheckProcessExists: return {"checkprocessexists",QStringLiteral("查询指定进程是否正在运行。")};
    case StepType::GetActiveProcessInfo: return {"getactiveprocessinfo",QStringLiteral("获取前台窗口所属的进程信息。")};
    case StepType::GetExplorerPath: return {"getexplorerpath",QStringLiteral("读取文件管理器当前打开的目录。")};
    case StepType::GetWindowTitle: return {"getwindowtitle",QStringLiteral("获取窗口标题或查找目标窗口。")};
    case StepType::WriteClipboard: return {"writeclipboard",QStringLiteral("将内容写入系统剪贴板。")};
    case StepType::FileToClipboard: return {"filetoclipboard",QStringLiteral("将文件放入剪贴板，供后续粘贴。")};
    case StepType::ReadFile: return {"readfile",QStringLiteral("从本地文件读取数据。")};
    case StepType::GetImageInfo: return {"imageinfo",QStringLiteral("获取图片的宽度、高度等信息。")};
    case StepType::WriteImageFile: return {"writeimagefile",QStringLiteral("将图片保存到本地文件。")};
    case StepType::ImageBase64: return {"imgtobase64",QStringLiteral("在图片和 Base64 文本之间转换。")};
    case StepType::ImageProcess: return {"imgprocess",QStringLiteral("对图片进行缩放、裁剪或其他处理。")};
    case StepType::TempPath: return {"gentempfilepath",QStringLiteral("生成可供后续步骤使用的临时路径。")};
    case StepType::PathInfo: return {"pathextraction",QStringLiteral("从路径中提取目录、文件名等信息。")};
    case StepType::BuildPath: return {"pathextraction",QStringLiteral("合并目录和文件名生成路径。")};
    case StepType::SystemPath: return {"getfolderpath",QStringLiteral("获取系统常用文件夹的路径。")};
    case StepType::GenerateGuid: return {"newguid",QStringLiteral("创建一个唯一标识符。")};
    case StepType::RandomValue: return {"randomnum",QStringLiteral("生成随机数或随机值。")};
    case StepType::NumberCompare: return {"numcompare",QStringLiteral("比较数值或判断是否在给定范围内。")};
    case StepType::NumberConvert: return {"numberprocess",QStringLiteral("转换数字并指定输出格式。")};
    case StepType::ColorOperation: return {"color",QStringLiteral("转换和计算颜色值。")};
    case StepType::FileOperation: return {"fileoperation",QStringLiteral("复制、移动或管理文件及文件夹。")};
    case StepType::WindowOperation: return {"windowoperations",QStringLiteral("操作指定窗口或发送窗口消息。")};
    case StepType::SystemInfo: return {"getsysinfo",QStringLiteral("读取系统信息或执行系统操作。")};
    case StepType::ClipboardWait: return {"waitclipboardchange",QStringLiteral("等待剪贴板发生变化或出现指定内容。")};
    case StepType::HttpRequest: return {"http",QStringLiteral("发送 HTTP 请求并接收结果。")};
    case StepType::FileTransfer: return {"download",QStringLiteral("在本地和远程地址间传输文件。")};
    case StepType::WebSocketClient: return {"websocket",QStringLiteral("通过 WebSocket 连接收发消息。")};
    case StepType::SendEmail: return {"smtp",QStringLiteral("使用 SMTP 发送邮件。")};
    case StepType::QrCode: return {"createqrcode",QStringLiteral("将文本生成二维码或识别二维码图片。")};
    case StepType::OcrRecognize: return {"basic-ocr",QStringLiteral("从图片中提取文字。")};
    case StepType::ScreenFind: return {"searchbmp",QStringLiteral("在屏幕上查找颜色、图像或文字。")};
    case StepType::ScriptExecute: return {"csscript",QStringLiteral("配置运行环境并执行代码。")};
    case StepType::BrowserControl: return {"chromecontrol",QStringLiteral("控制浏览器标签页或操作网页元素。")};
    case StepType::OfficeAutomation: return {"officehelper",QStringLiteral("读写表格或操作 Office 文档。")};
    case StepType::UiAutomation: return {"uiautomation",QStringLiteral("查找和操作窗口中的界面控件。")};
    case StepType::ZipArchive: return {"zip",QStringLiteral("打包或解压 ZIP 文件。")};
    case StepType::SelectFileInExplorer: return {"selectfileinexplorer",QStringLiteral("在文件管理器中定位并选中文件。")};
    case StepType::SelectFile: return {"selectfile",QStringLiteral("打开文件选择对话框并返回路径。")};
    case StepType::SelectFolder: return {"selectfolder",QStringLiteral("选择文件夹并返回目录路径。")};
    case StepType::CustomForm: return {"form",QStringLiteral("用表单一次收集多个输入参数。")};
    case StepType::SearchControl: return {"quickeroperations",QStringLiteral("调用 ActionPanel 的内置功能。")};
    }
    return {"xaction-blocks",stepTypeLabel(type)};
}

bool alsoCommon(StepType type)
{
    switch(type){
    case StepType::PasteText: case StepType::If: case StepType::IfOnly: case StepType::WriteClipboard:
    case StepType::Return: case StepType::Each: case StepType::Repeat: case StepType::ProcessText:
        return true;
    default:return false;
    }
}

QIcon glyph(int id,bool sidebar)
{
    QPixmap canvas(48,48);
    canvas.fill(Qt::transparent);
    QPainter p(&canvas);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(2,2);
    p.setPen(QPen(QColor(sidebar?"#282828":"#5799ed"),1.55,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    const auto path=[&](QPolygonF pts){p.drawPolyline(pts);};
    switch(id){
    case 0:
        for(int i=5;i<=20;i+=5)p.drawLine(3,i,21,i);
        break;
    case 1:path({{5,21},{5,3},{19,3},{19,21},{12,16},{5,21}});break;
    case 2:
        p.drawEllipse(QPointF(12,12),7,7);
        p.drawEllipse(QPointF(12,12),2.6,2.6);
        p.translate(12,12);
        for(int i=0;i<8;++i){p.drawLine(0,-8,0,-10);p.rotate(45);}
        break;
    case 3:
        p.drawRoundedRect(QRectF(2,5,20,14),2,2);
        for(int x=5;x<21;x+=4)for(int y:{9,12})p.drawPoint(x,y);
        p.drawLine(8,16,16,16);break;
    case 4:
        path({{4,20},{12,4},{20,20}});p.drawLine(7,14,17,14);break;
    case 5:
        p.drawRect(QRectF(2,4,20,16));
        p.drawEllipse(QPointF(8,9),2,2);
        path({{3,18},{9,13},{12,16},{17,10},{22,16}});break;
    case 6:
        path({{2,20},{2,4},{9,4},{12,7},{22,7},{22,20},{2,20}});
        p.drawLine(2,10,22,10);break;
    case 7:
        p.drawRect(QRectF(3,3,18,18));
        p.drawLine(3,12,21,12);p.drawLine(12,3,12,21);
        p.drawLine(5,7,10,7);p.drawLine(7,5,7,10);p.drawLine(14,7,19,7);
        p.drawLine(5,15,9,19);p.drawLine(5,19,9,15);
        p.drawLine(14,15,19,15);p.drawLine(14,18,19,18);break;
    case 8:
        for(const auto& pt:{QPointF(6,5),QPointF(6,19),QPointF(18,7)})p.drawEllipse(pt,2.6,2.6);
        p.drawLine(6,8,6,16);path({{6,15},{18,12},{18,10}});break;
    case 9:
        p.drawEllipse(QPointF(12,12),10,10);
        p.drawEllipse(QPointF(12,12),4.5,10);p.drawLine(2,12,22,12);break;
    case 10:
        path({{21,7},{16,11},{13,8},{17,3},{12,3},{9,6},{9,11},{2,18},{6,22},{13,15},{18,15},{21,12},{21,7}});break;
    case 11:
        p.drawEllipse(QPointF(12,12),9,9);path({{12,6},{12,12},{16,15}});break;
    case 12:
        p.setBrush(QColor("#eeb300"));p.setPen(Qt::NoPen);
        p.drawPolygon(QPolygonF{{5,2},{14,2},{20,8},{20,22},{5,22}});
        p.setPen(QPen(Qt::white,1.5));p.drawLine(8,12,17,12);p.drawLine(8,16,17,16);break;
    case 13:
        p.setPen(QPen(QColor("#f1a400"),1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        path({{11,5},{3,5},{3,19}});
        path({{15,6},{21,12},{15,18}});
        p.drawLine(8,12,21,12);break;
    case 14:
        p.drawLine(2,5,2,19);
        path({{6,5},{14,12},{6,19},{6,5}});
        path({{15,5},{22,12},{15,19}});break;
    case 15:
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#f4421f"));
        p.drawRoundedRect(QRectF(2,4,20,16),1.2,1.2);break;
    case 16:
        path({{12,5},{3,5},{3,21},{19,21},{19,12}});
        path({{8,16},{9,12},{19,2},{22,5},{12,15},{8,16}});
        p.drawLine(17,4,20,7);break;
    case 17:
        path({{2,7},{12,2},{22,7},{12,12},{2,7}});
        path({{7,10},{2,12},{12,17},{22,12},{17,10}});
        path({{7,15},{2,17},{12,22},{22,17},{17,15}});break;
    case 18:case 19:case 20:
        p.setPen(QPen(QColor(id==20?"#ed8a00":id==19?"#078c19":"#315cb8"),1.25,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        for(const auto& offset:{QPointF(12,1),QPointF(6,11),QPointF(18,11)}){
            p.save();
            p.translate(offset);
            p.setBrush(Qt::white);
            p.drawPolygon(QPolygonF{{0,0},{5,2.5},{5,8},{0,10.5},{-5,8},{-5,2.5}});
            p.setBrush(QColor(id==20?"#fa9800":id==19?"#0a9e23":"#4778d3"));
            p.drawPolygon(QPolygonF{{-5,2.5},{0,5},{0,10.5},{-5,8}});
            p.drawLine(QPointF(0,5),QPointF(5,2.5));
            p.restore();
        }
        break;
    }
    p.end();
    return QIcon(canvas);
}

QRect helpRect(const QRect& row)
{
    return QRect(row.right()-24,row.center().y()-11,23,23);
}
class ModuleDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem& opt,const QModelIndex&) const override
    { return {120,qMax(32,opt.fontMetrics.height()+9)}; }
    void paint(QPainter* painter,const QStyleOptionViewItem& opt,const QModelIndex& index)const override
    {
        painter->save();
        const bool hover=opt.state.testFlag(QStyle::State_MouseOver);
        if(opt.state.testFlag(QStyle::State_Selected) || hover)
            painter->fillRect(opt.rect,hover?QColor("#edf6ff"):QColor("#d5eaff"));
        const auto rect=helpRect(opt.rect);
        const auto label=opt.rect.adjusted(30,0,hover?-26:-4,0);
        const auto icon=index.data(Qt::DecorationRole).value<QIcon>();
        icon.paint(painter,QRect(opt.rect.left()+3,opt.rect.center().y()-11,22,22));
        painter->setPen(opt.palette.color(QPalette::Text));
        painter->drawText(label,Qt::AlignVCenter|Qt::AlignLeft,
            opt.fontMetrics.elidedText(index.data().toString(),Qt::ElideRight,qMax(1,label.width())));
        if(hover){
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(QPen(QColor("#4189e0"),1.5));
            painter->drawEllipse(rect.center(),9,9);
            painter->drawText(rect,Qt::AlignCenter,"i");
        }
        painter->restore();
    }
};

class ModuleList final:public QListWidget {
public:
    using QListWidget::QListWidget;
protected:
    void startDrag(Qt::DropActions)override{
        if(!currentItem())return;
        auto* drag=new QDrag(this);
        auto* mime=new QMimeData;
        mime->setData("application/x-actionpanel-module",currentItem()->data(Qt::UserRole).toByteArray());
        drag->setMimeData(mime);
        drag->exec(Qt::CopyAction);
    }
    void mousePressEvent(QMouseEvent* e)override{
        auto* item=itemAt(e->pos());
        if(e->button()==Qt::LeftButton && item && helpRect(visualItemRect(item)).contains(e->pos())){
            QDesktopServices::openUrl(QUrl("https://getquicker.net/KC/Help/Doc/"+item->data(helpRole).toString()));
            e->accept();
            return;
        }
        QListWidget::mousePressEvent(e);
    }
    void mouseDoubleClickEvent(QMouseEvent* e)override{
        auto* item=itemAt(e->pos());
        if(item && helpRect(visualItemRect(item)).contains(e->pos())){e->accept();return;}
        QListWidget::mouseDoubleClickEvent(e);
    }
};

void countSteps(const QVector<Step>& steps,QHash<StepType,int>& counts)
{
    for(const auto& step:steps){
        ++counts[step.type];
        countSteps(step.children,counts);
        countSteps(step.otherwise,counts);
    }
}
} // namespace

QIcon ModuleToolbox::publicProgramIcon()
{
    static const auto icon=glyph(19,false);
    return icon;
}

QIcon ModuleToolbox::sharedProgramIcon()
{
    static const auto icon=glyph(20,false);
    return icon;
}

QIcon ModuleToolbox::toolboxIcon()
{
    static const auto icon=glyph(2,true);
    return icon;
}

QIcon ModuleToolbox::moduleIcon(StepType type)
{
    int icon=int(categories.indexOf(stepTypeCategory(type)));
    if(type==StepType::Wait)icon=11;
    else if(type==StepType::Comment)icon=12;
    else if(type==StepType::Break)icon=13;
    else if(type==StepType::Continue)icon=14;
    else if(type==StepType::Return)icon=15;
    else if(type==StepType::Assign)icon=16;
    else if(type==StepType::Group)icon=17;
    else if(type==StepType::CallSubprogram)icon=18;
    else if(type==StepType::OpenUrl)icon=9;
    else if(type==StepType::SendKeys)icon=3;
    else if(type==StepType::OpenFile || type==StepType::OpenFolder)icon=6;
    static QHash<int,QIcon> icons;
    if(!icons.contains(icon))icons.insert(icon,glyph(icon,false));
    return icons.value(icon);
}

ModuleToolbox::ModuleToolbox(QWidget* parent):QWidget(parent)
{
    auto* column=new QVBoxLayout(this);
    column->setContentsMargins(0,0,4,0);
    column->setSpacing(5);
    search_=new QLineEdit;
    search_->setObjectName("moduleSearch");
    search_->setPlaceholderText(QStringLiteral("筛选…"));
    search_->setToolTip(QStringLiteral("按模块名称、拼音、首字母或英文标识筛选所有模块 (Ctrl+F)"));
    search_->setClearButtonEnabled(true);
    search_->setMinimumHeight(29);
    setMinimumWidth(200);
    column->addWidget(search_);
    auto* row=new QHBoxLayout;
    row->setSpacing(0);
    auto* rail=new QVBoxLayout;
    rail->setSpacing(0);
    row->addLayout(rail);
    categories_=new QButtonGroup(this);
    for(int i=0;i<categories.size();++i){
        auto* button=new QToolButton;
        button->setObjectName(QStringLiteral("moduleCategory%1").arg(i));
        button->setToolTip(categories.at(i));
        button->setAccessibleName(categories.at(i));
        button->setCheckable(true);
        button->setIcon(glyph(i,true));
        button->setIconSize(QSize(20,20));
        button->setFixedSize(34,32);
        button->setStyleSheet("QToolButton {background:#eee;border:1px solid #bbb;border-right:0;}"
                              "QToolButton:hover {background:#e1efff;}"
                              "QToolButton:checked {background:white;border-left:3px solid #5799ed;}");
        categories_->addButton(button,i);
        rail->addWidget(button);
    }
    rail->addStretch();
    tools_=new QToolButton;
    tools_->setObjectName("moduleTools");
    tools_->setIcon(glyph(10,false));
    tools_->setIconSize(QSize(23,23));
    tools_->setFixedSize(34,32);
    tools_->setAutoRaise(true);
    tools_->setToolTip(QStringLiteral("模块排序与收藏夹"));
    tools_->setAccessibleName(tools_->toolTip());
    rail->addWidget(tools_);
    list_=new ModuleList;
    list_->setObjectName("moduleList");
    list_->setAccessibleName(QStringLiteral("模块列表"));
    list_->setDragEnabled(true);
    list_->setMouseTracking(true);
    list_->setStyleSheet("QListWidget { background:white; color:#20242a; border:1px solid #cbd2da; font-size:14px; }");
    list_->setUniformItemSizes(true);
    list_->setItemDelegate(new ModuleDelegate(list_));
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setContextMenuPolicy(Qt::CustomContextMenu);
    row->addWidget(list_,1);
    column->addLayout(row,1);
    connect(list_,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem* item){
        StepType type{};
        if(item && stepTypeFromKey(item->data(Qt::UserRole).toString(),type)){
            emit moduleActivated(type);
        }
    });
    connect(list_,&QWidget::customContextMenuRequested,this,&ModuleToolbox::showFavoriteMenu);
    connect(tools_,&QToolButton::clicked,this,&ModuleToolbox::showTools);
    connect(search_,&QLineEdit::textChanged,this,&ModuleToolbox::refresh);
    connect(categories_,&QButtonGroup::idClicked,this,[this]{
        const QSignalBlocker block(search_);
        search_->clear();
        refresh();
    });
    resetFilter();
}

void ModuleToolbox::focusSearch()
{
    search_->setFocus();
    search_->selectAll();
}

void ModuleToolbox::setPreferencesPath(const QString& path)
{
    path_=path;
    favorites_.clear();
    sortByUse_=true;
    QFile file(path);
    if(!path.isEmpty() && file.exists()){
        if(!file.open(QIODevice::ReadOnly) || file.size()>65536){
            emit preferencesError(QStringLiteral("模块偏好文件读取失败或超过 64 KB。"));
        }else{
            const auto obj=QJsonDocument::fromJson(file.read(65537)).object();
            if(obj.value("version").toInt()==1 && obj.value("favorites").isArray() && obj.value("byUse").isBool()){
                sortByUse_=obj.value("byUse").toBool();
                for(const auto& value:obj.value("favorites").toArray()){
                    StepType type{};
                    if(stepTypeFromKey(value.toString(),type))favorites_.insert(value.toString());
                }
            }else emit preferencesError(QStringLiteral("模块偏好文件格式无效。"));
        }
    }
    resetFilter();
}

void ModuleToolbox::applyPreferences(const QSet<QString>& favorites,bool sortByUse)
{
    if(!path_.isEmpty()){
        auto keys=favorites.values();
        keys.sort();
        const auto bytes=QJsonDocument(QJsonObject{{"version",1},{"byUse",sortByUse},
                            {"favorites",QJsonArray::fromStringList(keys)}}).toJson(QJsonDocument::Compact);
        QSaveFile file(path_);
        if(!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit()){
            emit preferencesError(QStringLiteral("模块偏好保存失败，已保留之前的设置。%1").arg(file.errorString()));
            return;
        }
    }
    sortByUse_=sortByUse;
    favorites_=favorites;
    if(favorites_.isEmpty() && categories_->checkedId()==1)categories_->button(2)->setChecked(true);
    refresh();
}

void ModuleToolbox::setActions(const QVector<Action>& actions,bool reset)
{
    if(actions_==actions && !reset)return;
    actions_=actions;
    QHash<StepType,int> next;
    for(const auto& action:actions){
        countSteps(action.steps,next);
        for(const auto& sub:action.subprograms)countSteps(sub.steps,next);
    }
    if(!reset && counts_==next)return;
    counts_=next;
    if(reset)resetFilter();
    else refresh();
}

void ModuleToolbox::resetFilter()
{
    const QSignalBlocker block(search_);
    search_->clear();
    categories_->button(favorites_.isEmpty()?2:1)->setChecked(true);
    refresh();
}

QVector<StepType> ModuleToolbox::sorted(bool byUse) const
{
    auto types=stepTypes();
    if(byUse){
        std::stable_sort(types.begin(),types.end(),[this](auto a,auto b){return counts_.value(a)>counts_.value(b);});
    }else{
        QCollator collator(QLocale(QLocale::Chinese,QLocale::China));
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        std::stable_sort(types.begin(),types.end(),[&](auto a,auto b){return collator.compare(stepTypeLabel(a),stepTypeLabel(b))<0;});
    }
    return types;
}

void ModuleToolbox::refresh()
{
    const auto query=search_->text().trimmed();
    const auto selected=categories_->checkedId();
    const auto current=list_->currentItem()?list_->currentItem()->data(Qt::UserRole).toString():QString();
    list_->clear();
    for(auto type:sorted(sortByUse_)){
        const auto key=stepTypeKey(type);
        const auto label=stepTypeLabel(type);
        const auto category=stepTypeCategory(type);
        const int cat=int(categories.indexOf(category));
        if(query.isEmpty()){
            if(selected==1 && !favorites_.contains(key))continue;
            if(selected>=2 && selected!=cat && !(selected==2 && alsoCommon(type)))continue;
        }else if(!key.contains(query,Qt::CaseInsensitive) && !matchSearchWords(label,query)){
            const auto previous=type==StepType::Continue?QStringLiteral("跳过本次循环"):
                                type==StepType::CallSubprogram?QStringLiteral("调用子程序"):
                                type==StepType::Return?QStringLiteral("停止/返回"):QString();
            if(previous.isEmpty() || !matchSearchWords(previous,query))continue;
        }
        auto* item=new QListWidgetItem(moduleIcon(type),label,list_);
        item->setData(Qt::UserRole,key);
        const auto help=moduleHelp(type);
        item->setData(helpRole,help.page);
        item->setToolTip(help.summary+"\n"+QStringLiteral("%1 · %2 (%3)\n已使用 %4 次%5\n双击添加，拖动插入，点击右侧 ⓘ 查看帮助。")
            .arg(category,label,key).arg(counts_.value(type)).arg(favorites_.contains(key)?QStringLiteral(" · 已收藏"):QString()));
        if(current==key)list_->setCurrentItem(item);
    }
}

void ModuleToolbox::showFavoriteMenu(const QPoint& point)
{
    const auto* item=list_->itemAt(point);
    if(!item)return;
    const auto key=item->data(Qt::UserRole).toString();
    QMenu menu(this);
    const bool remove=favorites_.contains(key);
    auto* toggle=menu.addAction(remove?QStringLiteral("取消收藏"):QStringLiteral("添加到收藏夹"));
    if(menu.exec(list_->viewport()->mapToGlobal(point))!=toggle)return;
    auto favorites=favorites_;
    if(remove)favorites.remove(key);
    else favorites.insert(key);
    applyPreferences(favorites,sortByUse_);
}

void ModuleToolbox::showTools()
{
    QMenu menu(this);
    auto* byName=menu.addAction(QStringLiteral("按名称排序"));
    auto* byUse=menu.addAction(QStringLiteral("按使用次数排序"));
    byName->setCheckable(true);
    byUse->setCheckable(true);
    byName->setChecked(!sortByUse_);
    byUse->setChecked(sortByUse_);
    menu.addSeparator();
    auto* add=menu.addAction(QStringLiteral("添加常用模块到收藏夹"));
    auto* clear=menu.addAction(QStringLiteral("清空收藏夹"));
    add->setEnabled(!counts_.isEmpty());
    clear->setEnabled(!favorites_.isEmpty());
    auto* chosen=menu.exec(tools_->mapToGlobal(QPoint(0,tools_->height())));
    if(chosen==byName || chosen==byUse)applyPreferences(favorites_,chosen==byUse);
    else if(chosen==clear)applyPreferences({},sortByUse_);
    else if(chosen==add){
        auto favorites=favorites_;
        int used=0;
        for(auto type:sorted(true)){
            if(!counts_.value(type) || used==20)break;
            favorites.insert(stepTypeKey(type));
            ++used;
        }
        applyPreferences(favorites,sortByUse_);
    }
}
} // namespace ap
