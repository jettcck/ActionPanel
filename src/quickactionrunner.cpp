#include "quickactionrunner.h"
#include "automationtriggers.h"
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QUrlQuery>
#include <QUrl>
#include <windows.h>
#include <shellapi.h>
#include <physicalmonitorenumerationapi.h>
#include <highlevelmonitorconfigurationapi.h>
#include <imm.h>
#include <oleauto.h>
#include <wbemidl.h>
#include <algorithm>
#include <memory>
#include <limits>
#include <vector>

namespace ap {
namespace {
// WM_IME_CONTROL values, also defined in ReactOS sdk/include/ddk/immdev.h.
constexpr WPARAM ImeGetOpenStatus = 0x0005;
constexpr WPARAM ImeSetOpenStatus = 0x0006;

template<class Interface>
class ComObject {
public:
    ~ComObject(){if(value_)value_->Release();}
    Interface** put(){if(value_){value_->Release();value_=nullptr;}return &value_;}
    Interface* operator->() const{return value_;}
    Interface* get() const{return value_;}
    explicit operator bool() const{return value_!=nullptr;}
private:
    Interface* value_=nullptr;
};

class ComApartment {
public:
    ComApartment():result_(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)),owns_(SUCCEEDED(result_)){}
    ~ComApartment(){if(owns_)CoUninitialize();}
    HRESULT result() const{return result_;}
private:
    HRESULT result_;
    bool owns_;
};

class BString {
public:
    explicit BString(const wchar_t* value):value_(SysAllocString(value)){}
    ~BString(){SysFreeString(value_);}
    BSTR get() const{return value_;}
private:
    BSTR value_;
};

QString hresultMessage(HRESULT result)
{
    return QStringLiteral("0x%1").arg(static_cast<quint32>(result),8,16,QLatin1Char('0'));
}

struct WmiBrightnessState {
    BYTE current=0;
    QVector<BYTE> levels;
    bool hasCurrent=false;
};

struct PhysicalMonitorCollection {
    std::vector<PHYSICAL_MONITOR> monitors;
    bool acquired=false;

    ~PhysicalMonitorCollection()
    {
        if (acquired) DestroyPhysicalMonitors(static_cast<DWORD>(monitors.size()), monitors.data());
    }
};

bool adjustDdcBrightness(double delta,QString& error)
{
    POINT cursor{};
    if(!GetCursorPos(&cursor)){
        error=QStringLiteral("读取鼠标位置失败（%1）。").arg(GetLastError());
        return false;
    }
    const auto monitor=MonitorFromPoint(cursor,MONITOR_DEFAULTTONEAREST);
    if(!monitor){error=QStringLiteral("未找到鼠标所在的显示器。");return false;}

    DWORD monitorCount=0;
    if(!GetNumberOfPhysicalMonitorsFromHMONITOR(monitor,&monitorCount)){
        error=QStringLiteral("枚举物理显示器失败（%1）。").arg(GetLastError());
        return false;
    }
    if(monitorCount==0){error=QStringLiteral("该显示器没有可调节的物理监视器。");return false;}

    PhysicalMonitorCollection physical;
    physical.monitors.resize(monitorCount);
    if(!GetPhysicalMonitorsFromHMONITOR(monitor,monitorCount,physical.monitors.data())){
        error=QStringLiteral("读取物理显示器失败（%1）。").arg(GetLastError());
        return false;
    }
    physical.acquired=true;

    bool applied=false;
    for(const auto& item:physical.monitors){
        DWORD minimum=0,current=0,maximum=0;
        if(!GetMonitorBrightness(item.hPhysicalMonitor,&minimum,&current,&maximum))continue;
        quint32 target=0;
        if(!adjustedMonitorBrightnessValue(minimum,current,maximum,delta,target))continue;
        if(SetMonitorBrightness(item.hPhysicalMonitor,static_cast<DWORD>(target)))applied=true;
    }
    if(applied){error.clear();return true;}
    error=QStringLiteral("该显示器的 DDC/CI 亮度读取或设置失败（%1）。").arg(GetLastError());
    return false;
}

} // namespace

bool nextMonitorBrightness(quint8 current,const QVector<quint8>& levels,double delta,quint8& target)
{
    if(levels.isEmpty())return false;
    if(delta>0){
        for(const auto level:levels)if(level>current+1){target=level;return true;}
        return false;
    }
    for(auto level=levels.crbegin();level!=levels.crend();++level)
        if(*level+1<current){target=*level;return true;}
    return false;
}

bool adjustedMonitorBrightnessValue(quint32 minimum,quint32 current,quint32 maximum,double delta,quint32& target)
{
    if(maximum<=minimum||current<minimum||current>maximum)return false;
    const auto range=static_cast<double>(maximum-minimum);
    const auto normalized=std::clamp((static_cast<double>(current-minimum)/range)+delta,0.0,1.0);
    target=minimum+static_cast<quint32>(range*normalized);
    return true;
}

namespace {

bool adjustWmiBrightness(double delta,QString& error)
{
    ComApartment apartment;
    const auto initialized=apartment.result();
    if(FAILED(initialized)&&initialized!=RPC_E_CHANGED_MODE){
        error=QStringLiteral("初始化显示器亮度控制失败（%1）。").arg(hresultMessage(initialized));
        return false;
    }

    ComObject<IWbemLocator> locator;
    auto result=CoCreateInstance(CLSID_WbemLocator,nullptr,CLSCTX_INPROC_SERVER,IID_IWbemLocator,
                                 reinterpret_cast<void**>(locator.put()));
    if(FAILED(result)){
        error=QStringLiteral("创建显示器亮度服务失败（%1）。").arg(hresultMessage(result));return false;
    }
    ComObject<IWbemServices> services;
    const BString namespaceName(L"ROOT\\WMI");
    result=locator->ConnectServer(namespaceName.get(),nullptr,nullptr,nullptr,0,nullptr,nullptr,services.put());
    if(FAILED(result)){
        error=QStringLiteral("连接显示器亮度服务失败（%1）。").arg(hresultMessage(result));return false;
    }
    result=CoSetProxyBlanket(services.get(),RPC_C_AUTHN_WINNT,RPC_C_AUTHZ_NONE,nullptr,
                             RPC_C_AUTHN_LEVEL_CALL,RPC_C_IMP_LEVEL_IMPERSONATE,nullptr,EOAC_NONE);
    if(FAILED(result)){
        error=QStringLiteral("设置显示器亮度服务权限失败（%1）。").arg(hresultMessage(result));return false;
    }

    const auto executeQuery=[&services](const wchar_t* text,ComObject<IEnumWbemClassObject>& rows){
        const BString language(L"WQL");const BString query(text);
        return services->ExecQuery(language.get(),query.get(),
            WBEM_FLAG_FORWARD_ONLY|WBEM_FLAG_RETURN_IMMEDIATELY,nullptr,rows.put());
    };
    ComObject<IEnumWbemClassObject> brightnessRows;
    result=executeQuery(L"SELECT InstanceName, CurrentBrightness, Level FROM WmiMonitorBrightness",brightnessRows);
    if(FAILED(result)){
        error=QStringLiteral("读取显示器亮度失败（%1）。").arg(hresultMessage(result));return false;
    }
    QHash<QString,WmiBrightnessState> brightnessByMonitor;
    for(;;){
        ComObject<IWbemClassObject> row;ULONG count=0;
        result=brightnessRows->Next(5000,1,row.put(),&count);
        if(result==WBEM_S_TIMEDOUT)continue;
        if(FAILED(result)&&result!=WBEM_S_FALSE){error=QStringLiteral("枚举显示器亮度失败（%1）。").arg(hresultMessage(result));return false;}
        if(count==0)break;
        VARIANT instance,value,levels;VariantInit(&instance);VariantInit(&value);VariantInit(&levels);
        const auto instanceResult=row->Get(L"InstanceName",0,&instance,nullptr,nullptr);
        const auto valueResult=row->Get(L"CurrentBrightness",0,&value,nullptr,nullptr);
        const auto levelsResult=row->Get(L"Level",0,&levels,nullptr,nullptr);
        VARIANT converted;VariantInit(&converted);
        if(SUCCEEDED(instanceResult)&&SUCCEEDED(valueResult)&&SUCCEEDED(levelsResult)
            &&instance.vt==VT_BSTR&&SUCCEEDED(VariantChangeType(&converted,&value,0,VT_UI1))){
            WmiBrightnessState state;state.current=converted.bVal;state.hasCurrent=true;
            if(levels.vt==(VT_ARRAY|VT_UI1)&&levels.parray&&SafeArrayGetDim(levels.parray)==1){
                LONG lower=0,upper=-1;
                if(SUCCEEDED(SafeArrayGetLBound(levels.parray,1,&lower))
                   &&SUCCEEDED(SafeArrayGetUBound(levels.parray,1,&upper))){
                    for(LONG index=lower;index<=upper;++index){
                        BYTE level=0;
                        if(SUCCEEDED(SafeArrayGetElement(levels.parray,&index,&level)))state.levels.append(level);
                    }
                }
            }
            brightnessByMonitor.insert(QString::fromWCharArray(instance.bstrVal,SysStringLen(instance.bstrVal)),state);
        }
        VariantClear(&converted);VariantClear(&levels);VariantClear(&value);VariantClear(&instance);
    }

    ComObject<IWbemClassObject> monitorClass,inputDefinition;
    const BString monitorClassName(L"WmiMonitorBrightnessMethods");
    result=services->GetObject(monitorClassName.get(),0,nullptr,monitorClass.put(),nullptr);
    if(FAILED(result)){
        error=QStringLiteral("读取显示器亮度控制接口失败（%1）。").arg(hresultMessage(result));return false;
    }
    const BString methodName(L"WmiSetBrightness");
    result=monitorClass->GetMethod(methodName.get(),0,inputDefinition.put(),nullptr);
    if(FAILED(result)){
        error=QStringLiteral("读取显示器亮度控制参数失败（%1）。").arg(hresultMessage(result));return false;
    }

    ComObject<IEnumWbemClassObject> methodRows;
    result=executeQuery(L"SELECT InstanceName, __PATH FROM WmiMonitorBrightnessMethods",methodRows);
    if(FAILED(result)){
        error=QStringLiteral("枚举显示器亮度控制接口失败（%1）。").arg(hresultMessage(result));return false;
    }
    int applied=0;
    for(;;){
        ComObject<IWbemClassObject> row;ULONG count=0;
        result=methodRows->Next(5000,1,row.put(),&count);
        if(result==WBEM_S_TIMEDOUT)continue;
        if(FAILED(result)&&result!=WBEM_S_FALSE){error=QStringLiteral("枚举显示器亮度控制接口失败（%1）。").arg(hresultMessage(result));return false;}
        if(count==0)break;
        VARIANT instance,path;VariantInit(&instance);VariantInit(&path);
        const auto instanceResult=row->Get(L"InstanceName",0,&instance,nullptr,nullptr);
        const auto pathResult=row->Get(L"__PATH",0,&path,nullptr,nullptr);
        const auto monitor=instance.vt==VT_BSTR?QString::fromWCharArray(instance.bstrVal,SysStringLen(instance.bstrVal)):QString();
        const auto state=brightnessByMonitor.constFind(monitor);
        if(SUCCEEDED(instanceResult)&&SUCCEEDED(pathResult)&&state!=brightnessByMonitor.cend()&&path.vt==VT_BSTR){
            ComObject<IWbemClassObject> input,output;
            BYTE target=0;
            const bool hasTarget=state->hasCurrent&&nextMonitorBrightness(state->current,state->levels,delta,target);
            if(hasTarget&&SUCCEEDED(inputDefinition->SpawnInstance(0,input.put()))){
                VARIANT timeout,brightness;VariantInit(&timeout);VariantInit(&brightness);
                timeout.vt=VT_UI4;timeout.ulVal=std::numeric_limits<ULONG>::max();brightness.vt=VT_UI1;brightness.bVal=target;
                result=input->Put(L"Timeout",0,&timeout,0);
                if(SUCCEEDED(result))result=input->Put(L"Brightness",0,&brightness,0);
                if(SUCCEEDED(result))result=services->ExecMethod(path.bstrVal,methodName.get(),0,nullptr,input.get(),output.put(),nullptr);
                if(SUCCEEDED(result)){
                    VARIANT returnValue;VariantInit(&returnValue);
                    VARIANT converted;VariantInit(&converted);
                    if(SUCCEEDED(output->Get(L"ReturnValue",0,&returnValue,nullptr,nullptr))
                       &&SUCCEEDED(VariantChangeType(&converted,&returnValue,0,VT_UI4))&&converted.ulVal==0)++applied;
                    VariantClear(&converted);
                    VariantClear(&returnValue);
                }
                VariantClear(&brightness);VariantClear(&timeout);
            }
        }
        VariantClear(&path);VariantClear(&instance);
    }
    if(applied){error.clear();return true;}
    error=QStringLiteral("没有可调节的显示器亮度设备，或设备拒绝了亮度调整。");return false;
}

bool adjustMonitorBrightness(const QString& operation,QString& error)
{
    const double delta=operation=="monitor_brightness_increase"?0.05:-0.05;
    QString ddcError;
    if(adjustDdcBrightness(delta,ddcError)){
        error.clear();
        return true;
    }
    QString wmiError;
    if(adjustWmiBrightness(delta,wmiError)){
        error.clear();
        return true;
    }
    error=QStringLiteral("DDC/CI 调节失败（%1）；WMI 调节失败（%2）").arg(ddcError,wmiError);
    return false;
}

bool windowOperation(const QString& operation,platform::Window target,QString& error)
{
    const auto window=reinterpret_cast<HWND>(target);
    if(!platform::isExternalWindow(target)){error=QStringLiteral("目标窗口已关闭。");return false;}
    if(operation=="windows_window_min")ShowWindowAsync(window,SW_MINIMIZE);
    else if(operation=="windows_window_max")ShowWindowAsync(window,SW_MAXIMIZE);
    else if(operation=="windows_window_max_restore")ShowWindowAsync(window,IsZoomed(window)?SW_RESTORE:SW_MAXIMIZE);
    else if(operation=="windows_window_keep_top"){
        const bool top=(GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0;
        if(!SetWindowPos(window,top?HWND_NOTOPMOST:HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE)){
            error=QStringLiteral("切换窗口置顶失败。");return false;
        }
    }else if(operation=="windows_window_move_bottom"){
        if(!SetWindowPos(window,HWND_BOTTOM,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE)){
            error=QStringLiteral("窗口置底失败。");return false;
        }
    }else if(operation=="windows_alpha_down"||operation=="windows_alpha_up"){
        const auto style=GetWindowLongPtrW(window,GWL_EXSTYLE);BYTE opacity=255;DWORD flags=0;
        if(style&WS_EX_LAYERED)GetLayeredWindowAttributes(window,nullptr,&opacity,&flags);
        if(!(style&WS_EX_LAYERED))SetWindowLongPtrW(window,GWL_EXSTYLE,style|WS_EX_LAYERED);
        opacity=static_cast<BYTE>(std::clamp(static_cast<int>(opacity)+(operation=="windows_alpha_down"?-25:25),30,255));
        if(!SetLayeredWindowAttributes(window,0,opacity,LWA_ALPHA)){error=QStringLiteral("设置窗口透明度失败。");return false;}
    }else if(operation.startsWith("windows_ime_")){
        GUITHREADINFO info{};info.cbSize=sizeof(info);
        GetGUIThreadInfo(GetWindowThreadProcessId(window,nullptr),&info);
        const auto focused=info.hwndFocus?info.hwndFocus:window;
        const auto ime=ImmGetDefaultIMEWnd(focused);
        if(!ime){error=QStringLiteral("目标窗口没有可用的输入法窗口。");return false;}
        DWORD_PTR status=0;
        if(!SendMessageTimeoutW(ime,WM_IME_CONTROL,ImeGetOpenStatus,0,SMTO_ABORTIFHUNG,300,&status)){
            error=QStringLiteral("读取输入法状态失败。");return false;
        }
        const bool open=operation=="windows_ime_zh"||(operation=="windows_ime_toggle"&&!status);
        if(!SendMessageTimeoutW(ime,WM_IME_CONTROL,ImeSetOpenStatus,open,SMTO_ABORTIFHUNG,300,&status)){
            error=QStringLiteral("设置输入法状态失败。");return false;
        }
    }else {error=QStringLiteral("未知窗口操作。");return false;}
    error.clear();return true;
}
}

QuickActionRunner::QuickActionRunner(QObject* parent):QObject(parent)
{
    connect(&input_,&InputSequence::finished,this,[this](bool success,const QString& message){
        if(!busy_)return;
        if(!capturing_){finish(success,message);return;}
        if(!success){restoreClipboard();finish(false,message);return;}
        selectionWait_.restart();selectionTimer_.start(10);
    });
    selectionTimer_.setSingleShot(true);
    connect(&selectionTimer_,&QTimer::timeout,this,&QuickActionRunner::captureSelection);
    connect(QApplication::clipboard(),&QClipboard::dataChanged,this,&QuickActionRunner::captureClipboardChange);
}
QuickActionRunner::~QuickActionRunner()
{
    captureClipboardChange();busy_=false;input_.cancel();restoreClipboard();
}

bool QuickActionRunner::start(const QuickAction& action,platform::Window target,QString& error)
{
    return begin(action, target, 0, 0, true, error);
}

bool QuickActionRunner::startSearchInput(QuickActionType type, const QString& data,
                                         platform::Window target, QString& error)
{
    if (busy_) { error = QStringLiteral("已有快速操作正在运行。"); return false; }
    // Search data is already resolved. Do not expand FILE: or clipboard placeholders.
    QVector<InputCommand> commands;
    if (type==QuickActionType::SendKeys) {
        if (!compileSendKeys(data,commands,error)) return false;
    } else if (type==QuickActionType::PasteText) commands.append({InputCommandType::PasteText,data});
    else if (type==QuickActionType::InputText) commands.append({InputCommandType::Text,data});
    else { error = QStringLiteral("输入类型不支持。"); return false; }
    action_ = {type,data,{}};
    target_ = target;
    requiredFocus_ = 0;
    capturing_ = false;
    capturedContent_ = false;
    ++generation_;
    busy_ = true;
    if (input_.start(std::move(commands),target,error)) return true;
    busy_ = false;
    return false;
}

bool QuickActionRunner::startTextCommand(const QuickAction& action, platform::Window target,
                                          platform::Window focus, int eraseLength, bool imeBackspace,
                                          QString& error)
{
    if (!focus || !textCommandOperationTypes().contains(action.type) || action.content.isEmpty()) {
        error = QStringLiteral("文本指令缺少焦点或有效操作。");
        return false;
    }
    return begin(action, target, focus, eraseLength, imeBackspace, error);
}

bool QuickActionRunner::targetUnchanged() const
{
    return !requiredFocus_ || (platform::isForeground(target_)
        && platform::focusedControl(target_) == requiredFocus_);
}

bool QuickActionRunner::begin(const QuickAction& action, platform::Window target, platform::Window focus,
                              int eraseLength, bool imeBackspace, QString& error)
{
    if(busy_){error=QStringLiteral("已有快速操作正在运行。");return false;}
    if(action.type==QuickActionType::Action){error=QStringLiteral("动作链接需要通过动作执行器运行。");return false;}
    error=validateQuickAction(action,{});
    if(!error.isEmpty())return false;
    requiredFocus_ = focus;
    // Recording data (especially JSON and TI payloads) must stay literal.
    textExpanded_ = action.type == QuickActionType::InputRecord;
    action_=action;target_=target;selection_.clear();capturedContent_=false;clipboardText_=QApplication::clipboard()->text();
    if (!targetUnchanged()) { error = QStringLiteral("目标输入框已改变。"); return false; }
    const bool textAction=action.type==QuickActionType::SendKeys||action.type==QuickActionType::InputScript
        ||action.type==QuickActionType::InputText||action.type==QuickActionType::PasteText||action.type==QuickActionType::PasteHtml;
    if(textAction&&!readQuickText(action.content,action_.content,error))return false;
    const bool selectionRequired=(textAction&&action_.content.contains("{selection}"))
        ||(action.type==QuickActionType::Operation&&(action.content=="run_selected_text"||action.content=="search_selected_text"
        ||action.content=="operation_copy_or_paste"||action.content=="operation_copy_or_paste_no_hint"
        ||action.content=="operation_copy_and_show_contextmenu"));
    if (focus) {
        // Resolve failures before removing an abbreviation from the user's editor.
        if (textAction && !selectionRequired) {
            QString expanded;
            if (!expandQuickText(action_.content, clipboardText_, {}, QDateTime::currentDateTime(), expanded, error))
                return false;
            if (expanded.isEmpty()) { error = QStringLiteral("展开后的操作内容为空。"); return false; }
            if (action.type == QuickActionType::InputScript) {
                QVector<InputCommand> commands;
                if (!compileInputScript(expanded, commands, error)) return false;
                if (commands.isEmpty()) { error = QStringLiteral("请填写有效的输入步骤。"); return false; }
            }
            action_.content = expanded;
            textExpanded_ = true;
        }
        if (!platform::replaceTypedText(target, focus, eraseLength, {}, imeBackspace, {}, {}, error))
            return false;
    }
    busy_=true;
    const auto generation=++generation_;
    if(selectionRequired){
        savedClipboard_=std::make_unique<QMimeData>();
        if(const auto* current=QApplication::clipboard()->mimeData())
            for(const auto& format:current->formats())savedClipboard_->setData(format,current->data(format));
        clipboardSequence_=GetClipboardSequenceNumber();capturedSequence_=0;capturing_=true;
        QVector<InputCommand> copy;
        if(!compileKeystroke("Ctrl+C",copy,error)||!input_.start(copy,target_,error,requiredFocus_)){
            busy_=false;capturing_=false;savedClipboard_.reset();return false;
        }
    }else QTimer::singleShot(0,this,[this,generation]{if(busy_&&generation_==generation)execute();});
    error.clear();return true;
}

bool QuickActionRunner::finishApplicationOperation(quint64 requestId,bool success,const QString& message)
{
    if(!busy_||!waitingForApplicationOperation_||requestId!=generation_)return false;
    waitingForApplicationOperation_=false;
    finish(success,message);
    return true;
}

void QuickActionRunner::captureSelection()
{
    if(!busy_||!capturing_)return;
    captureClipboardChange();
    if(!platform::isForeground(target_) || !targetUnchanged()){restoreClipboard();finish(false,QStringLiteral("获取选中内容时目标窗口焦点已变化。"));return;}
    if(!capturedSequence_&&selectionWait_.elapsed()<300){selectionTimer_.start(15);return;}
    capturing_=false;
    const bool keepCopy=action_.type==QuickActionType::Operation
        &&(action_.content.startsWith("operation_copy_or_paste")
           ||action_.content=="operation_copy_and_show_contextmenu")&&capturedContent_;
    if(keepCopy){savedClipboard_.reset();capturedSequence_=0;}
    else restoreClipboard();
    execute();
}
void QuickActionRunner::captureClipboardChange()
{
    if(!busy_||!capturing_||capturedSequence_)return;
    const auto sequence=GetClipboardSequenceNumber();
    if(!sequence||sequence==clipboardSequence_)return;
    DWORD ownerProcess=0,targetProcess=0;
    GetWindowThreadProcessId(GetClipboardOwner(),&ownerProcess);
    GetWindowThreadProcessId(reinterpret_cast<HWND>(target_),&targetProcess);
    if(!ownerProcess||ownerProcess!=targetProcess)return;
    // Delayed rendering can advance the sequence while reading the text.
    capturedSequence_=sequence;
    capturedContent_=true;
    selection_=QApplication::clipboard()->text();
    capturedSequence_=GetClipboardSequenceNumber();
}
void QuickActionRunner::restoreClipboard()
{
    if(savedClipboard_&&capturedSequence_&&GetClipboardSequenceNumber()==capturedSequence_)
        QApplication::clipboard()->setMimeData(savedClipboard_.release());
    savedClipboard_.reset();capturedSequence_=0;
}
void QuickActionRunner::cancel()
{
    if(!busy_)return;
    captureClipboardChange();
    selectionTimer_.stop();input_.cancel();
    if(busy_)finish(false,QStringLiteral("快速操作已取消。"));
}
void QuickActionRunner::finish(bool success,const QString& message)
{
    waitingForApplicationOperation_=false;
    const bool showPasteHint=success&&action_.type==QuickActionType::Operation
        &&action_.content=="operation_copy_or_paste"&&!capturedContent_;
    captureClipboardChange();selectionTimer_.stop();restoreClipboard();capturing_=false;busy_=false;
    if(showPasteHint)emit hintRequested(QStringLiteral("已粘贴。"));
    capturedContent_=false;
    emit finished(success,message);
}

void QuickActionRunner::execute()
{
    if(!busy_)return;
    if (!targetUnchanged()) { finish(false, QStringLiteral("目标输入框已改变，操作已取消。")); return; }
    auto action=action_;QString error;
    if(!textExpanded_ && action.type!=QuickActionType::Operation&&action.type!=QuickActionType::RunOrOpen
       &&!expandQuickText(action.content,clipboardText_,selection_,QDateTime::currentDateTime(),action.content,error)){
        finish(false,error);return;
    }
    QVector<InputCommand> commands;
    switch(action.type){
    case QuickActionType::None:
    case QuickActionType::InheritGlobal:finish(true,QStringLiteral("快速操作已完成。"));return;
    case QuickActionType::ShowPanel: {
        const QuickAction operation{QuickActionType::Operation,"quicker_show_main_win",action.parameters};
        waitingForApplicationOperation_=true;emit applicationOperationRequested(operation,generation_);return;
    }
    case QuickActionType::Keystroke:compileKeystroke(action.content,commands,error);break;
    case QuickActionType::SendKeys:compileSendKeys(action.content,commands,error);break;
    case QuickActionType::InputRecord:compileInputRecord(action.content, commands, error);break;
    case QuickActionType::InputScript:compileInputScript(action.content,commands,error);break;
    case QuickActionType::InputText:commands.append({InputCommandType::Text,action.content});break;
    case QuickActionType::PasteText:commands.append({InputCommandType::PasteText,action.content});break;
    case QuickActionType::PasteHtml:commands.append({InputCommandType::PasteHtml,action.content});break;
    case QuickActionType::RunOrOpen:{const bool success=platform::openTarget(action.content,error);finish(success,success?QStringLiteral("已打开或运行。"):error);return;}
    case QuickActionType::Action:finish(false,QStringLiteral("动作链接执行路径无效。"));return;
    case QuickActionType::Operation:{
        const auto& operation=action.content;
        static const QSet<QString> applicationOperations{
            "quicker_show_main_win","quicker_show_main_win_auto_activate","showConfigWindow",
            "showExeSettingWindow","showCircleMenu","quicker_show_search","toggle_lock_panel",
            "quicker_disable","quicker_run_last_action","operation_show_context_menu",
            "operation_copy_and_show_contextmenu"};
        static const QHash<QString,int> keyOperations{
            {"windows_volume_up",VK_VOLUME_UP},{"windows_volume_down",VK_VOLUME_DOWN},{"windows_volume_mute",VK_VOLUME_MUTE},
            {"windows_media_next_track",VK_MEDIA_NEXT_TRACK},{"windows_media_prev_track",VK_MEDIA_PREV_TRACK},
            {"windows_media_stop",VK_MEDIA_STOP},{"windows_media_play_pause",VK_MEDIA_PLAY_PAUSE},
            {"windows_browser_back",VK_BROWSER_BACK},{"windows_browser_forward",VK_BROWSER_FORWARD},{"windows_browser_refresh",VK_BROWSER_REFRESH}};
        if(keyOperations.contains(operation)){
            InputCommand key;key.type=InputCommandType::KeyDown;key.value=keyOperations.value(operation);commands.append(key);
            key.type=InputCommandType::KeyUp;commands.append(key);
        }else if(operation=="windows_window_close_window")compileKeystroke("Alt+F4",commands,error);
        else if(operation=="windows_window_close_tab")compileKeystroke("Ctrl+W",commands,error);
        else if(operation=="operation_copy")compileKeystroke("Ctrl+C",commands,error);
        else if(operation=="operation_paste")compileKeystroke("Ctrl+V",commands,error);
        else if(operation.startsWith("operation_copy_or_paste")){
            if(!capturedContent_)compileKeystroke("Ctrl+V",commands,error);
            else {
                if(operation=="operation_copy_or_paste")emit hintRequested(QStringLiteral("已复制选中内容。"));
                finish(true,QStringLiteral("已复制选中内容。"));return;
            }
        }else if(operation=="run_selected_text"||operation=="search_selected_text"){
            if(selection_.trimmed().isEmpty()){finish(false,QStringLiteral("未获取到选中的文本。"));return;}
            if(operation=="run_selected_text"){
                const bool success=platform::openTarget(selection_,error);finish(success,success?QStringLiteral("已运行选中内容。"):error);return;
            }
            QUrl url("https://getquicker.net/s");QUrlQuery query;query.addQueryItem("q",selection_);url.setQuery(query);
            const bool success=QDesktopServices::openUrl(url);finish(success,success?QStringLiteral("已打开搜索。"):QStringLiteral("系统未能打开搜索网页。"));return;
        }else if(operation=="monitor_brightness_increase"||operation=="monitor_brightness_decrease"){
            const bool success=adjustMonitorBrightness(operation,error);
            finish(success,success?QStringLiteral("显示器亮度已调整。"):error);return;
        }else if(operation.startsWith("windows_")){
            const bool success=windowOperation(operation,target_,error);finish(success,success?QStringLiteral("窗口操作已完成。"):error);return;
        }else if(applicationOperations.contains(operation)){
            waitingForApplicationOperation_=true;emit applicationOperationRequested(action,generation_);return;
        }else {finish(false,QStringLiteral("尚未实现此常用功能。"));return;}
        break;
    }
    }
    if(!error.isEmpty()||!input_.start(commands,target_,error,requiredFocus_)){finish(false,error);return;}
}
}
