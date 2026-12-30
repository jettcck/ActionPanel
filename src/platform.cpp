#include "platform.h"
#include "launchactivation.h"
#include "inputsequence.h"
#include "quickaction.h"

#include <windows.h>
#include <shellapi.h>
#include <dwmapi.h>
#include <imm.h>
#include <QDir>
#include <QFileInfo>
#include <QCoreApplication>
#include <QApplication>
#include <QClipboard>
#include <QMimeData>
#include <QScopedValueRollback>
#include <QUuid>
#include <QEventLoop>
#include <QGuiApplication>
#include <QScreen>
#include <QUrl>
#include <algorithm>
#include <memory>
#include <string>
#include <QKeySequence>
#include <QHash>
#include <QThread>
#include <QElapsedTimer>

namespace ap::platform {
namespace {
bool capturingSelection = false;

std::unique_ptr<QMimeData> cloneClipboardContent(const QMimeData* source)
{
    auto copy = std::make_unique<QMimeData>();
    if (source) {
        for (const auto& format : source->formats()) copy->setData(format, source->data(format));
        if (source->hasImage()) copy->setImageData(source->imageData());
    }
    return copy;
}

bool replaceSelectionClipboard(DWORD expectedSequence,const QMimeData* content,
                               const std::function<bool()>& cancelled = {})
{
    auto* clipboard=QApplication::clipboard();
    QElapsedTimer wait;wait.start();
    do {
        if(GetClipboardSequenceNumber()!=expectedSequence||(cancelled&&cancelled()))return false;
        if(GetClipboardSequenceNumber()!=expectedSequence)return false;
        if(!GetOpenClipboardWindow()){
            clipboard->setMimeData(cloneClipboardContent(content).release());
            if(clipboard->ownsClipboard()&&GetClipboardSequenceNumber()!=expectedSequence)return true;
            // Failed OLE writes leave the sequence unchanged. A new writer wins.
            if(GetClipboardSequenceNumber()!=expectedSequence)return false;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents,5);
        QThread::msleep(5);
    }while(wait.elapsed()<300);
    return false;
}
}

bool registerUriProtocol(QString& error)
{
    const auto executable = QDir::toNativeSeparators(QCoreApplication::applicationFilePath()).toStdWString();
    if (executable.empty()) {
        error = QStringLiteral("无法确定 ActionPanel 可执行文件路径。");
        return false;
    }
    const auto command = L"\"" + executable + L"\" \"%1\"";
    HKEY protocol = nullptr;
    DWORD disposition = 0;
    const auto open = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\actionpanel", 0, nullptr,
        REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &protocol, &disposition);
    if (open != ERROR_SUCCESS) {
        error = QStringLiteral("注册 actionpanel 协议失败（Windows %1）。").arg(open);
        return false;
    }
    const auto setString = [protocol](const wchar_t* name, const std::wstring& value) {
        return RegSetValueExW(protocol, name, 0, REG_SZ,
            reinterpret_cast<const BYTE*>(value.c_str()), static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    };
    const auto display = std::wstring(L"URL:ActionPanel Protocol");
    auto result = setString(nullptr, display);
    if (result == ERROR_SUCCESS) {
        result = RegSetValueExW(protocol, L"URL Protocol", 0, REG_SZ,
            reinterpret_cast<const BYTE*>(L""), sizeof(wchar_t));
    }
    RegCloseKey(protocol);
    if (result != ERROR_SUCCESS) {
        error = QStringLiteral("注册 actionpanel 协议值失败（Windows %1）。").arg(result);
        return false;
    }

    HKEY commandKey = nullptr;
    const auto commandOpen = RegCreateKeyExW(HKEY_CURRENT_USER,
        L"Software\\Classes\\actionpanel\\shell\\open\\command", 0, nullptr,
        REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &commandKey, &disposition);
    if (commandOpen != ERROR_SUCCESS) {
        error = QStringLiteral("注册 actionpanel 启动命令失败（Windows %1）。").arg(commandOpen);
        return false;
    }
    const auto commandResult = RegSetValueExW(commandKey, nullptr, 0, REG_SZ,
        reinterpret_cast<const BYTE*>(command.c_str()), static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(commandKey);
    if (commandResult != ERROR_SUCCESS) {
        error = QStringLiteral("写入 actionpanel 启动命令失败（Windows %1）。").arg(commandResult);
        return false;
    }
    error.clear();
    return true;
}

bool setWindowGlass(Window window, bool enabled, QString& error)
{
    const auto hwnd=reinterpret_cast<HWND>(window);
    if(!hwnd||!IsWindow(hwnd)){error=QStringLiteral("玻璃背景窗口无效。");return false;}
    // DWMWA_SYSTEMBACKDROP_TYPE and DWMSBT_TRANSIENTWINDOW (Windows 11 22H2+).
    constexpr auto backdropAttribute=static_cast<DWMWINDOWATTRIBUTE>(38);
    const int backdrop=enabled?3:1;
    const auto result=DwmSetWindowAttribute(hwnd,backdropAttribute,&backdrop,sizeof(backdrop));
    if(FAILED(result)){
        error=QStringLiteral("系统未启用玻璃背景（0x%1）。").arg(static_cast<quint32>(result),8,16,QLatin1Char('0'));return false;
    }
    const MARGINS margins=enabled?MARGINS{-1,-1,-1,-1}:MARGINS{0,0,0,0};
    const auto frameResult=DwmExtendFrameIntoClientArea(hwnd,&margins);
    if(FAILED(frameResult)){
        const int none=1;DwmSetWindowAttribute(hwnd,backdropAttribute,&none,sizeof(none));
        error=QStringLiteral("玻璃背景边框设置失败（0x%1）。").arg(static_cast<quint32>(frameResult),8,16,QLatin1Char('0'));return false;
    }
    error.clear();return true;
}

Window createGlassBackdrop(Window panel, QString& error)
{
    // DWM backdrops do not render through Qt's WS_EX_LAYERED surface. Keep a
    // non-activating native surface immediately underneath the transparent panel.
    const auto instance=GetModuleHandleW(nullptr);
    static const wchar_t* name=L"ActionPanelGlassBackdrop";
    static const ATOM registered=[&]{
        WNDCLASSW windowClass{};windowClass.hInstance=instance;windowClass.lpszClassName=name;
        windowClass.hbrBackground=static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        windowClass.lpfnWndProc=[](HWND hwnd,UINT message,WPARAM w,LPARAM l)->LRESULT{
            if(message==WM_NCHITTEST)return HTTRANSPARENT;
            if(message==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
            return DefWindowProcW(hwnd,message,w,l);
        };return RegisterClassW(&windowClass);
    }();
    if(!registered){error=QStringLiteral("玻璃背景窗口类注册失败：%1").arg(GetLastError());return 0;}
    const auto hwnd=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TRANSPARENT,name,L"ActionPanel Glass",WS_POPUP,
        0,0,0,0,nullptr,nullptr,instance,nullptr);
    if(!hwnd){error=QStringLiteral("玻璃背景窗口创建失败：%1").arg(GetLastError());return 0;}
    const auto result=reinterpret_cast<Window>(hwnd);
    if(!setWindowGlass(result,true,error)){DestroyWindow(hwnd);return 0;}
    positionGlassBackdrop(result,panel);return result;
}
void positionGlassBackdrop(Window backdrop,Window panel)
{
    const auto hwnd=reinterpret_cast<HWND>(backdrop),target=reinterpret_cast<HWND>(panel);RECT rect{};
    if(!hwnd||!IsWindow(target)||!GetWindowRect(target,&rect))return;
    if(!IsWindowVisible(target)||IsIconic(target)){ShowWindow(hwnd,SW_HIDE);return;}
    SetWindowPos(hwnd,target,rect.left,rect.top,rect.right-rect.left,rect.bottom-rect.top,SWP_NOACTIVATE|SWP_SHOWWINDOW|SWP_NOOWNERZORDER);
}
void destroyGlassBackdrop(Window backdrop)
{
    if(backdrop)DestroyWindow(reinterpret_cast<HWND>(backdrop));
}

Window foregroundWindow() { return reinterpret_cast<Window>(GetForegroundWindow()); }

Window panelTriggerTarget(Window original,bool mouse,bool activateAtCursor,
                          const std::function<Window()>& pointed,const std::function<bool(Window)>& activate)
{
    if(mouse || !activateAtCursor)return original;
    const auto candidate=pointed();
    if(!candidate || candidate==original || !activate(candidate))return original;
    return candidate;
}

bool fullscreenApplication(Window window)
{
    if(!isExternalWindow(window) || !windowSurface(window).isEmpty())return false;
    const auto hwnd=reinterpret_cast<HWND>(window);
    if(!IsWindowVisible(hwnd) || IsIconic(hwnd))return false;
    MONITORINFO info{};
    info.cbSize=sizeof(info);
    RECT rect{};
    if(!GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONULL),&info) || !GetClientRect(hwnd,&rect))return false;
    POINT origin{0,0};
    if(!ClientToScreen(hwnd,&origin))return false;
    const auto& screen=info.rcMonitor;
    return origin.x<=screen.left && origin.y<=screen.top &&
        origin.x+rect.right>=screen.right && origin.y+rect.bottom>=screen.bottom;
}

Window pointedApplicationWindow()
{
    // Use Win32 screen coordinates on both sides, including monitors with different scaling.
    if(QGuiApplication::platformName()!="windows")return 0;
    POINT cursor{};
    if(!GetCursorPos(&cursor))return 0;
    const auto hwnd=GetAncestor(WindowFromPoint(cursor),GA_ROOT);
    const auto window=reinterpret_cast<Window>(hwnd);
    if(!isExternalWindow(window) || !IsWindowVisible(hwnd) || !IsWindowEnabled(hwnd) ||
        IsIconic(hwnd) || (GetWindowLongPtrW(hwnd,GWL_EXSTYLE)&WS_EX_NOACTIVATE) ||
        !windowSurface(window).isEmpty())return 0;
    return window;
}

bool isExternalWindow(Window window)
{
    const auto hwnd = reinterpret_cast<HWND>(window);
    if (!hwnd || !IsWindow(hwnd)) return false;
    DWORD process = 0;
    GetWindowThreadProcessId(hwnd, &process);
    return process && process != GetCurrentProcessId();
}

QString processImagePath(Window window)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(reinterpret_cast<HWND>(window), &pid);
    if (!pid) return {};
    const auto process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return {};
    wchar_t path[32768]{}; DWORD length = 32768;
    const bool ok = QueryFullProcessImageNameW(process, 0, path, &length);
    CloseHandle(process);
    return ok ? QString::fromWCharArray(path, static_cast<int>(length)) : QString();
}

QString processFileName(Window window)
{
    return QFileInfo(processImagePath(window)).fileName();
}

QString processName(Window window)
{
    return QFileInfo(processFileName(window)).completeBaseName();
}

QString windowSurface(Window window)
{
    wchar_t className[256]{};
    GetClassNameW(reinterpret_cast<HWND>(window), className, 256);
    const auto name = QString::fromWCharArray(className);
    if (name == "Progman" || name == "WorkerW") return QStringLiteral("desktop");
    if (name == "Shell_TrayWnd" || name == "Shell_SecondaryTrayWnd") return QStringLiteral("taskbar");
    return {};
}

bool restoreWindow(Window window)
{
    if (!isExternalWindow(window)) return false;
    const auto hwnd = reinterpret_cast<HWND>(window);
    if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
    return SetForegroundWindow(hwnd) || isForeground(window);
}

bool isForeground(Window window) { return window && foregroundWindow() == window; }

Window focusedControl(Window window)
{
    const DWORD thread = GetWindowThreadProcessId(reinterpret_cast<HWND>(window), nullptr);
    GUITHREADINFO info{};
    info.cbSize = sizeof(info);
    return thread && GetGUIThreadInfo(thread, &info) ? reinterpret_cast<Window>(info.hwndFocus) : 0;
}

FileDialogTarget captureFileDialog(Window window)
{
    if (!isExternalWindow(window)) return {};
    const auto dialog = reinterpret_cast<HWND>(window);
    const auto hasClass = [](HWND h, const wchar_t* name) {
        wchar_t value[80]{};
        return h && GetClassNameW(h,value,80) && _wcsicmp(value,name)==0;
    };
    if (!hasClass(dialog,L"#32770") || !IsWindowVisible(dialog) || !IsWindowEnabled(dialog) ||
        IsIconic(dialog) || !GetDlgItem(dialog,IDOK) || !GetDlgItem(dialog,IDCANCEL)) return {};

    // Only accept the filename combo, never the breadcrumb or the search edit.
    HWND edit = nullptr;
    const auto comboEx = GetDlgItem(dialog,0x47c); // cmb13
    if (hasClass(comboEx,L"ComboBoxEx32")) {
        const auto combo = FindWindowExW(comboEx,nullptr,L"ComboBox",nullptr);
        if (combo) edit = FindWindowExW(combo,nullptr,L"Edit",nullptr);
    } else {
        const auto view = FindWindowExW(dialog,nullptr,L"DUIViewWndClassName",nullptr);
        const auto ui = view ? FindWindowExW(view,nullptr,L"DirectUIHWND",nullptr) : nullptr;
        if (!ui) return {};
        HWND sink = nullptr;
        while ((sink=FindWindowExW(ui,sink,L"FloatNotifySink",nullptr))) {
            const auto combo = FindWindowExW(sink,nullptr,L"ComboBox",nullptr);
            const auto field = combo ? GetDlgItem(combo,1001) : nullptr;
            if (!hasClass(field,L"Edit") || !IsWindowVisible(field)) continue;
            if (edit) return {};
            edit = field;
        }
    }
    DWORD pid = 0, owner = 0;
    const auto thread = GetWindowThreadProcessId(dialog,&pid);
    if (!edit || !IsWindowVisible(edit) || !IsWindowEnabled(edit) || !IsChild(dialog,edit) ||
        (GetWindowLongPtrW(edit,GWL_STYLE) & (ES_READONLY|ES_PASSWORD)) ||
        !thread || GetWindowThreadProcessId(edit,&owner)!=thread || owner!=pid) return {};
    return {window,reinterpret_cast<Window>(edit),pid};
}

bool fillFileDialog(const FileDialogTarget& target, Window sender, const QString& path, QString& error)
{
    if (!target.edit || captureFileDialog(target.dialog)!=target) {
        error = QStringLiteral("请从打开或另存为对话框呼出搜索框");
        return false;
    }
    const QFileInfo info(path);
    if (!info.isAbsolute() || path.contains(QChar::Null) || (!info.isFile() && !info.isDir())) {
        error = QStringLiteral("文件或文件夹已失效");
        return false;
    }
    const auto native = QDir::toNativeSeparators(info.absoluteFilePath()).toStdWString();
    if (captureFileDialog(target.dialog)!=target || !isForeground(sender)) {
        error = QStringLiteral("窗口已切换，请重新呼出搜索框");
        return false;
    }
    DWORD_PTR result = 0;
    if (!SendMessageTimeoutW(reinterpret_cast<HWND>(target.edit),WM_SETTEXT,0,
            reinterpret_cast<LPARAM>(native.c_str()),SMTO_BLOCK|SMTO_ABORTIFHUNG|SMTO_ERRORONEXIT,350,&result) || !result) {
        error = QStringLiteral("文件名栏未响应，请检查对话框");
        return false;
    }
    error.clear();
    if (isForeground(sender) && captureFileDialog(target.dialog)==target) restoreWindow(target.dialog);
    return true;
}

namespace {
INPUT shortcutKeyInput(quint16 key, bool release)
{
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = key;
    if (release) input.ki.dwFlags |= KEYEVENTF_KEYUP;
    if ((key >= VK_PRIOR && key <= VK_DOWN) || key == VK_INSERT || key == VK_DELETE ||
        key == VK_APPS || key == VK_LWIN || key == VK_DIVIDE || key == VK_NUMLOCK || key == VK_SNAPSHOT) input.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    return input;
}

std::optional<bool> focusedImeOpen(Window focus)
{
    constexpr WPARAM getOpenStatus = 0x0005;  // IMC_GETOPENSTATUS
    const auto hwnd = reinterpret_cast<HWND>(focus);
    const DWORD thread = GetWindowThreadProcessId(hwnd, nullptr);
    if (!thread) return std::nullopt;
    const auto ime = ImmGetDefaultIMEWnd(hwnd);
    DWORD_PTR result = 0;
    if (ime && SendMessageTimeoutW(ime, WM_IME_CONTROL, getOpenStatus, 0,
                                   SMTO_ABORTIFHUNG | SMTO_BLOCK, 75, &result))
        return result != 0;
    if (!ImmIsIME(GetKeyboardLayout(thread))) return false;
    return std::nullopt;
}
}

TextErase textCommandEraseMode(bool imeBackspace, std::optional<bool> imeOpen)
{
    if (imeBackspace) return TextErase::Backspace;
    if (!imeOpen.has_value()) return TextErase::Cancel;
    return *imeOpen ? TextErase::Escape : TextErase::Backspace;
}

bool replaceTypedText(Window window, Window focus, int eraseLength, const QString& text, bool imeBackspace,
                      const QString& shortcut, const QString& inputScript, QString& error)
{
    const auto canSend = [&] {
        return isExternalWindow(window) && isForeground(window) && focus && focus == focusedControl(window)
            && hotkeyModifiersReleased() && !((GetAsyncKeyState(VK_LWIN) | GetAsyncKeyState(VK_RWIN)) & 0x8000);
    };
    if (!canSend()) {
        error = QStringLiteral("目标输入框或修饰键状态已改变，文本指令已取消。");
        return false;
    }
    if (eraseLength < 0 || eraseLength > 256 || text.size() > 32768) {
        error = QStringLiteral("文本指令超出输入长度限制。");
        return false;
    }
    QVector<QVector<quint16>> chords;
    if (!shortcut.isEmpty() && !parseKeys(shortcut, chords, error)) return false;
    QVector<InputCommand> scriptedInput;
    if (!inputScript.isEmpty()) {
        QString source;
        if (!readQuickText(inputScript, source, error) || !compileSendKeys(source, scriptedInput, error)) return false;
        if (scriptedInput.isEmpty()) {
            error = QStringLiteral("键入内容须包含有效的按键或文本。");
            return false;
        }
    }
    const auto erase = textCommandEraseMode(imeBackspace, imeBackspace || !eraseLength
        ? std::optional<bool>(false) : focusedImeOpen(focus));
    if (erase == TextErase::Cancel) {
        error = QStringLiteral("未能确认目标输入法状态，文本指令已取消。");
        return false;
    }
    QVector<INPUT> events;
    events.reserve((eraseLength + text.size()) * 2);
    const auto append = [&events](WORD key, WORD scan, DWORD flags) {
        INPUT event{};
        event.type = INPUT_KEYBOARD;
        event.ki.wVk = key;
        event.ki.wScan = scan;
        event.ki.dwFlags = flags;
        events.append(event);
        event.ki.dwFlags |= KEYEVENTF_KEYUP;
        events.append(event);
    };
    if (erase == TextErase::Escape) append(VK_ESCAPE, 0, 0);
    else for (int i = 0; i < eraseLength; ++i) append(VK_BACK, 0, 0);
    for (const auto ch : text) {
        if (ch == QLatin1Char('\r')) continue;
        if (ch == QLatin1Char('\n')) append(VK_RETURN, 0, 0);
        else append(0, ch.unicode(), KEYEVENTF_UNICODE);
    }
    const auto keySequenceOffset = static_cast<UINT>(events.size());
    for (const auto& chord : chords) {
        for (const auto key : chord) events.append(shortcutKeyInput(key, false));
        for (auto it = chord.crbegin(); it != chord.crend(); ++it)
            events.append(shortcutKeyInput(*it, true));
    }
    for (const auto& command : scriptedInput) {
        if (command.type == InputCommandType::Text) {
            for (const auto character : command.text)
                append(0, character.unicode(), KEYEVENTF_UNICODE);
        } else if (command.type == InputCommandType::KeyDown || command.type == InputCommandType::KeyUp) {
            events.append(shortcutKeyInput(static_cast<quint16>(command.value),
                command.type == InputCommandType::KeyUp));
        }
    }
    if (!events.isEmpty()) {
        if (!canSend()) {
            error = QStringLiteral("目标输入框或修饰键状态已改变，文本指令已取消。");
            return false;
        }
        const auto expected = static_cast<UINT>(events.size());
        const auto sent = SendInput(expected, events.data(), sizeof(INPUT));
        if (sent != expected) {
            if (sent < keySequenceOffset && sent % 2 != 0)
                SendInput(1, events.data() + sent, sizeof(INPUT));
            if (sent > keySequenceOffset) {
                QVector<INPUT> held;
                for (UINT i = keySequenceOffset; i < sent; ++i) {
                    auto input = events.at(i);
                    if (input.ki.dwFlags & KEYEVENTF_KEYUP) {
                        const auto key = input.ki.wVk;
                        for (qsizetype j = held.size(); j > 0; --j) {
                            if (held.at(j - 1).ki.wVk == key) { held.removeAt(j - 1); break; }
                        }
                    } else {
                        input.ki.dwFlags |= KEYEVENTF_KEYUP;
                        held.append(input);
                    }
                }
                std::reverse(held.begin(), held.end());
                if (!held.isEmpty()) SendInput(static_cast<UINT>(held.size()), held.data(), sizeof(INPUT));
            }
            error = QStringLiteral("Windows 未接受完整文本输入（%1/%2）。").arg(sent).arg(expected);
            return false;
        }
    }
    error.clear();
    return true;
}

namespace {
bool isKeyboardKey(quint16 key)
{
    // Ignore mouse buttons and aliases for the left/right modifiers.
    return key >= VK_BACK && key <= VK_OEM_CLEAR && key != VK_CONTROL && key != VK_MENU
        && key != VK_SHIFT && key != VK_PACKET && key != VK_PROCESSKEY;
}
}

QVector<quint16> pressedKeyboardKeys()
{
    QVector<quint16> down;
    for (quint16 vk = VK_BACK; vk <= VK_OEM_CLEAR; ++vk)
        if (isKeyboardKey(vk) && (GetAsyncKeyState(vk) & 0x8000)) down.append(vk);
    return down;
}

QString keyboardKeyName(quint16 key)
{
    switch (key) {
    case VK_LCONTROL: return QStringLiteral("左 Ctrl");
    case VK_RCONTROL: return QStringLiteral("右 Ctrl");
    case VK_LMENU: return QStringLiteral("左 Alt");
    case VK_RMENU: return QStringLiteral("右 Alt");
    case VK_LSHIFT: return QStringLiteral("左 Shift");
    case VK_RSHIFT: return QStringLiteral("右 Shift");
    case VK_LWIN: return QStringLiteral("左 Win");
    case VK_RWIN: return QStringLiteral("右 Win");
    }
    wchar_t name[128] = {};
    const auto scan = MapVirtualKeyW(key, MAPVK_VK_TO_VSC_EX);
    if (scan && GetKeyNameTextW(((scan & 0xff) << 16) | ((scan & 0xff00) ? (1 << 24) : 0), name, 128))
        return QString::fromWCharArray(name);
    return QStringLiteral("VK %1").arg(key,2,16,QChar('0')).toUpper();
}

bool releaseDetectedKeys(const QVector<quint16>& detected)
{
    QVector<INPUT> releases;
    for (const auto key : pressedKeyboardKeys()) {
        if (!detected.contains(key)) continue;
        auto event = shortcutKeyInput(key,true);
        if (key == VK_RCONTROL || key == VK_RMENU || key == VK_RWIN ||
            (MapVirtualKeyW(key,MAPVK_VK_TO_VSC_EX) & 0xff00) == 0xe000)
            event.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
        releases.append(event);
    }
    const auto count = static_cast<UINT>(releases.size());
    return count == 0 || SendInput(count,releases.data(),sizeof(INPUT)) == count;
}

bool modifiersReleased()
{
    for (const auto key : {VK_CONTROL, VK_SHIFT, VK_MENU, VK_LWIN, VK_RWIN})
        if (GetAsyncKeyState(key) & 0x8000) return false;
    return true;
}
bool hotkeyModifiersReleased()
{
    for(const auto key:{VK_CONTROL,VK_SHIFT,VK_MENU})if(GetAsyncKeyState(key)&0x8000)return false;
    return true;
}
bool rightShiftPressed()
{
    // Match the modifier state at the input message being handled, including
    // mouse activation after Shift was pressed while another window had focus.
    return (GetKeyState(VK_RSHIFT)&0x8000)!=0;
}

bool paste(Window window, QString& error)
{
    if (!isExternalWindow(window) || !isForeground(window) || !modifiersReleased()) {
        error = QStringLiteral("目标焦点或修饰键状态已变化，未发送粘贴按键。");
        return false;
    }
    INPUT events[4]{};
    for (auto& event : events) event.type = INPUT_KEYBOARD;
    events[0].ki.wVk = VK_CONTROL;
    events[1].ki.wVk = 'V';
    events[2].ki.wVk = 'V';
    events[2].ki.dwFlags = KEYEVENTF_KEYUP;
    events[3].ki.wVk = VK_CONTROL;
    events[3].ki.dwFlags = KEYEVENTF_KEYUP;
    const UINT sent = SendInput(4, events, sizeof(INPUT));
    if (sent != 4) {
        if (sent > 0) {
            INPUT release[2] = {events[2], events[3]};
            SendInput(2, release, sizeof(INPUT));
        }
        error = QStringLiteral("Windows 未接受完整粘贴输入（%1/4）；目标窗口可能以管理员权限运行。").arg(sent);
        return false;
    }
    error.clear();
    return true;
}

bool openTarget(const QString& source, QString& error)
{
    const auto input = source.trimmed().toStdWString();
    auto size = ExpandEnvironmentStringsW(input.c_str(), nullptr, 0);
    if (size == 0) { error = QStringLiteral("展开 Windows 环境变量失败。"); return false; }
    std::wstring expanded;
    for (int attempt = 0; attempt < 3; ++attempt) {
        expanded.resize(size);
        const auto written = ExpandEnvironmentStringsW(input.c_str(), expanded.data(), size);
        if (written == 0) { error = QStringLiteral("展开 Windows 环境变量失败。"); return false; }
        if (written <= size) break;
        if (attempt == 2) { error = QStringLiteral("Windows 环境变量在展开时持续变化。"); return false; }
        size = written;
    }
    const QString text = QString::fromWCharArray(expanded.c_str());
    QString target = text;
    QString arguments;
    if (text.startsWith('"')) {
        const auto end = text.indexOf('"', 1);
        if (end < 0) { error = QStringLiteral("运行目标的双引号未闭合。"); return false; }
        target = text.mid(1, end - 1);
        arguments = text.mid(end + 1).trimmed();
    } else if (!QFileInfo::exists(text) && (QDir::isAbsolutePath(text) || QUrl(text).scheme().isEmpty())) {
        const auto space = text.indexOf(' ');
        if (space > 0) {
            auto end = space;
            while (end > 0 && !QFileInfo(text.left(end)).isFile()) end = text.indexOf(' ', end + 1);
            if (end < 0) end = space;
            target = text.left(end);
            arguments = text.mid(end + 1).trimmed();
        }
    }
    const auto file = target.toStdWString();
    const auto params = arguments.toStdWString();
    const auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", file.c_str(),
        params.empty() ? nullptr : params.c_str(), nullptr, SW_SHOWNORMAL));
    if (result <= 32) { error = QStringLiteral("系统打开或运行失败（%1）。").arg(result); return false; }
    error.clear();
    return true;
}

QStringList splitArguments(const QString& text)
{
    if (text.trimmed().isEmpty()) return {};
    const auto command = (QStringLiteral("ActionPanelDummy.exe ") + text).toStdWString();
    int count = 0;
    LPWSTR* arguments = CommandLineToArgvW(command.c_str(), &count);
    QStringList result;
    if (arguments) {
        for (int i = 1; i < count; ++i) result << QString::fromWCharArray(arguments[i]);
        LocalFree(arguments);
    }
    return result;
}

bool parseKeys(const QString& text, QVector<QVector<quint16>>& chords, QString& error)
{
    const auto fail=[&error]{error=QStringLiteral("按键格式无效，例如 Ctrl+C、Alt+F4 或 Ctrl+K, Ctrl+D（最多四组）。");return false;};
    if(text.trimmed().isEmpty() || text.count(',')>3) return fail();
    const auto sequence=QKeySequence::fromString(text,QKeySequence::PortableText);
    if(sequence.isEmpty()) return fail();
    const QHash<int,quint16> special{{Qt::Key_Space,VK_SPACE},{Qt::Key_Tab,VK_TAB},{Qt::Key_Return,VK_RETURN},
        {Qt::Key_Enter,VK_RETURN},{Qt::Key_Escape,VK_ESCAPE},{Qt::Key_Backspace,VK_BACK},{Qt::Key_Delete,VK_DELETE},
        {Qt::Key_Insert,VK_INSERT},{Qt::Key_Home,VK_HOME},{Qt::Key_End,VK_END},{Qt::Key_PageUp,VK_PRIOR},
        {Qt::Key_PageDown,VK_NEXT},{Qt::Key_Left,VK_LEFT},{Qt::Key_Right,VK_RIGHT},{Qt::Key_Up,VK_UP},{Qt::Key_Down,VK_DOWN},
        {Qt::Key_Menu,VK_APPS},{Qt::Key_Print,VK_SNAPSHOT},{Qt::Key_Pause,VK_PAUSE},{Qt::Key_CapsLock,VK_CAPITAL}};
    QVector<QVector<quint16>> result;
    for(int i=0;i<sequence.count();++i){
        const auto combination=sequence[i];const int key=combination.key();const auto modifiers=combination.keyboardModifiers();
        if(key==Qt::Key_unknown || key==0 || (modifiers&~(Qt::ControlModifier|Qt::AltModifier|Qt::ShiftModifier|Qt::MetaModifier))) return fail();
        QVector<quint16> chord;
        if(modifiers&Qt::ControlModifier)chord.append(VK_CONTROL);
        if(modifiers&Qt::AltModifier)chord.append(VK_MENU);
        if(modifiers&Qt::ShiftModifier)chord.append(VK_SHIFT);
        if(modifiers&Qt::MetaModifier)chord.append(VK_LWIN);
        quint16 vk=special.value(key,0);
        if((key>='A' && key<='Z') || (key>='0' && key<='9'))vk=static_cast<quint16>(key);
        else if(key>=Qt::Key_F1 && key<=Qt::Key_F24)vk=static_cast<quint16>(VK_F1+key-Qt::Key_F1);
        if(!vk && key>=0x21 && key<=0x7e){
            const auto translated=VkKeyScanW(static_cast<wchar_t>(key));if(translated!=-1){
                vk=LOBYTE(translated);const auto flags=HIBYTE(translated);
                for(const auto pair:{qMakePair(1,VK_SHIFT),qMakePair(2,VK_CONTROL),qMakePair(4,VK_MENU)})
                    if((flags&pair.first) && !chord.contains(static_cast<quint16>(pair.second)))chord.append(static_cast<quint16>(pair.second));
            }
        }
        if(!vk)return fail();chord.append(vk);result.append(chord);
    }
    chords=result;error.clear();return true;
}
static bool sendChords(const QVector<QVector<quint16>>& chords, QString& error)
{
    QVector<INPUT> input;
    const auto append=[&input](quint16 key,bool release){input.append(shortcutKeyInput(key,release));};
    for(const auto& chord:chords){for(auto key:chord)append(key,false);for(auto it=chord.crbegin();it!=chord.crend();++it)append(*it,true);}
    const auto sent=SendInput(static_cast<UINT>(input.size()),input.data(),sizeof(INPUT));
    if(sent!=input.size()){
        QVector<INPUT> release;for(const auto& item:input)if(item.ki.dwFlags&KEYEVENTF_KEYUP)release.append(item);
        if(sent>0)SendInput(static_cast<UINT>(release.size()),release.data(),sizeof(INPUT));
        error=QStringLiteral("Windows 未接受完整按键输入（%1/%2）。").arg(sent).arg(input.size());return false;
    }
    error.clear();return true;
}

bool sendKeys(Window window,const QString& text,QString& error)
{
    QVector<QVector<quint16>> chords;if(!parseKeys(text,chords,error))return false;
    if(!isExternalWindow(window)||!isForeground(window)||!modifiersReleased()){
        error=QStringLiteral("目标焦点或修饰键状态已变化，未发送按键。");return false;
    }
    return sendChords(chords, error);
}

SelectionCaptureResult captureSelectedContent(Window window, const std::function<void(std::function<void()>)>& scheduleRestore,
                                             int waitMilliseconds, const std::function<bool()>& cancelled)
{
    SelectionCaptureResult result;
    auto* clipboard = QApplication::clipboard();
    if (!clipboard || capturingSelection || !isExternalWindow(window) || !isForeground(window) || (cancelled && cancelled())) return result;
    const QScopedValueRollback<bool> captureGuard(capturingSelection, true);
    const auto copiedFocus = focusedControl(window);
    const auto changedTarget=[&]{return !isForeground(window)||focusedControl(window)!=copiedFocus
        ||(cancelled&&cancelled());};
    std::shared_ptr<QMimeData> previous;
    DWORD previousSequence=0;
    const auto previousOwner=GetClipboardOwner();
    QElapsedTimer snapshotWait;snapshotWait.start();
    do {
        if(changedTarget()||GetClipboardOwner()!=previousOwner)return result;
        const auto sequence=GetClipboardSequenceNumber();
        if(!GetOpenClipboardWindow()){
            auto snapshot=cloneClipboardContent(clipboard->mimeData());
            if(sequence==GetClipboardSequenceNumber()&&!GetOpenClipboardWindow()
                && (!IsClipboardFormatAvailable(CF_UNICODETEXT)||snapshot->hasText())
                && (!IsClipboardFormatAvailable(CF_HDROP)||snapshot->hasUrls())){
                previous=std::move(snapshot);previousSequence=sequence;break;
            }
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents,5);QThread::msleep(5);
    }while(snapshotWait.elapsed()<300);
    if(!previous)return result;
    const QString probeFormat = QStringLiteral("application/x-actionpanel-selection-probe");
    QMimeData probe;
    probe.setData(probeFormat, QUuid::createUuid().toByteArray());
    if(!replaceSelectionClipboard(previousSequence,&probe,changedTarget))return result;
    const DWORD sentinelSequence = GetClipboardSequenceNumber();
    const auto* installedProbe=clipboard->mimeData();
    if(!installedProbe||!installedProbe->hasFormat(probeFormat))return result;
    const bool trace=qEnvironmentVariableIsSet("ACTIONPANEL_TRACE_SELECTION");
    if(trace)qInfo()<<"Selection probe"<<sentinelSequence<<"owner"<<reinterpret_cast<quintptr>(GetClipboardOwner())<<"open"<<reinterpret_cast<quintptr>(GetOpenClipboardWindow());
    const auto sendCopy=[&]{
        if(!isForeground(window)||focusedControl(window)!=copiedFocus||!modifiersReleased()
            ||(cancelled&&cancelled()))return false;
        const auto layout=GetKeyboardLayout(GetWindowThreadProcessId(reinterpret_cast<HWND>(window),nullptr));
        INPUT keys[4]={shortcutKeyInput(VK_CONTROL,false),shortcutKeyInput('C',false),
            shortcutKeyInput('C',true),shortcutKeyInput(VK_CONTROL,true)};
        for(auto& key:keys){
            const auto scan=MapVirtualKeyExW(key.ki.wVk,MAPVK_VK_TO_VSC,layout);
            if(scan){key.ki.wVk=0;key.ki.wScan=static_cast<WORD>(scan);key.ki.dwFlags|=KEYEVENTF_SCANCODE;}
        }
        // Keep copy-specific pacing out of the general shortcut sender.
        bool sent=true;
        for(auto& key:keys){
            if(!(key.ki.dwFlags&KEYEVENTF_KEYUP)
                &&(!isForeground(window)||focusedControl(window)!=copiedFocus||(cancelled&&cancelled()))){sent=false;break;}
            if(SendInput(1,&key,sizeof(INPUT))!=1){sent=false;break;}
            QThread::msleep(10);
        }
        if(!sent)SendInput(2,keys+2,sizeof(INPUT));
        if(trace&&sent)qInfo()<<"Selection copy sent";
        return sent;
    };
    if (!sendCopy()) {
        if(trace)qInfo()<<"Selection input failed or target changed";
        if (GetClipboardSequenceNumber() == sentinelSequence)
            replaceSelectionClipboard(sentinelSequence,previous.get());
        return result;
    }
    QElapsedTimer captureWait;
    captureWait.start();
    int copyAttempts=1;
    while (GetClipboardSequenceNumber() == sentinelSequence && captureWait.elapsed() < std::clamp(waitMilliseconds,0,60000) && !(cancelled && cancelled())) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 15);
        if(!isForeground(window)||focusedControl(window)!=copiedFocus)break;
        // A manager may abandon Ctrl+C when a clipboard listener briefly holds
        // OpenClipboard. Retry only while our untouched probe is still current.
        if(copyAttempts<3&&captureWait.elapsed()>=copyAttempts*100
            && captureWait.elapsed()<std::clamp(waitMilliseconds,0,60000)
            && GetClipboardSequenceNumber()==sentinelSequence&&!GetOpenClipboardWindow()
            && modifiersReleased()&&!(cancelled&&cancelled())){
            ++copyAttempts;
            if(trace)qInfo()<<"Selection copy retry"<<copyAttempts;
            if(!sendCopy())break;
        }
    }
    DWORD capturedSequence = GetClipboardSequenceNumber();
    const auto capturedOwner=GetClipboardOwner();
    if(capturedSequence!=sentinelSequence){
        DWORD ownerProcess=0,targetProcess=0;
        GetWindowThreadProcessId(capturedOwner,&ownerProcess);
        GetWindowThreadProcessId(reinterpret_cast<HWND>(window),&targetProcess);
        // A different application copied while we waited. Leave its clipboard intact.
        const auto* content=clipboard->mimeData();
        const bool ownProbe=ownerProcess==GetCurrentProcessId()&&content&&content->hasFormat(probeFormat);
        if(!ownProbe&&(!ownerProcess||ownerProcess!=targetProcess))return {};
    }
    if(trace)qInfo()<<"Selection wait"<<captureWait.elapsed()<<"sequence"<<capturedSequence<<"owner"<<reinterpret_cast<quintptr>(capturedOwner)<<"open"<<reinterpret_cast<quintptr>(GetOpenClipboardWindow())<<"foreground"<<isForeground(window);
    bool stable=false;
    for(int attempt=0;attempt<8;++attempt){
        result={};
        const auto beforeRead=GetClipboardSequenceNumber();
        if(GetClipboardOwner()!=capturedOwner){if(trace)qInfo()<<"Selection owner changed before read";return {};}
        if (const auto* captured = clipboard->mimeData(); captured
            && beforeRead != sentinelSequence && !captured->hasFormat(probeFormat)
            && isForeground(window) && !(cancelled && cancelled())) {
            result.text = captured->text();
            while(result.text.endsWith(QChar(0)))result.text.chop(1);
            if (captured->hasHtml()) result.html = captured->html();
            if (captured->hasImage()) {
                const auto imageData = captured->imageData();
                if (imageData.canConvert<QImage>()) result.image = qvariant_cast<QImage>(imageData);
            }
            if (captured->hasUrls()) result.urls = captured->urls();
        }
        capturedSequence=GetClipboardSequenceNumber();
        if(trace)qInfo()<<"Selection read"<<attempt<<beforeRead<<capturedSequence<<"owner"<<reinterpret_cast<quintptr>(GetClipboardOwner())<<"text length"<<result.text.size();
        if(GetClipboardOwner()!=capturedOwner){if(trace)qInfo()<<"Selection owner changed during read";return {};}
        // A listener can briefly lock an advertised format. Qt may then return
        // empty data without a sequence change, which is not a usable snapshot.
        const bool unavailable=capturedSequence!=sentinelSequence
            && (GetOpenClipboardWindow()
                || (IsClipboardFormatAvailable(CF_UNICODETEXT)&&result.text.isEmpty())
                || (IsClipboardFormatAvailable(CF_HDROP)&&result.urls.isEmpty())
                || ((IsClipboardFormatAvailable(CF_DIB)||IsClipboardFormatAvailable(CF_BITMAP))&&result.image.isNull()));
        if(beforeRead==capturedSequence&&!unavailable){stable=true;break;}
        // Reading a delayed Windows format can itself advance the sequence.
        // Re-read every field so only one stable clipboard snapshot is returned.
        if(captureWait.elapsed()>=std::clamp(waitMilliseconds,0,60000))break;
        QCoreApplication::processEvents(QEventLoop::AllEvents,5);
        QThread::msleep(5);
    }
    if (GetClipboardSequenceNumber() != capturedSequence) return {};
    if(!stable || !isForeground(window) || focusedControl(window)!=copiedFocus || (cancelled && cancelled()))result={};
    const auto restore = [previous, capturedSequence] {
        if (GetClipboardSequenceNumber() != capturedSequence) return;
        const QScopedValueRollback<bool> restoreGuard(capturingSelection, true);
        replaceSelectionClipboard(capturedSequence,previous.get());
    };
    if (scheduleRestore) scheduleRestore(restore);
    else restore();
    return result;
}

QString captureSelectedText(Window window, const std::function<void(std::function<void()>)>& scheduleRestore)
{
    const auto text = captureSelectedContent(window, scheduleRestore).text.trimmed();
    return text.size() <= 4096 ? text : QString();
}
bool selectionCaptureInProgress() { return capturingSelection; }
QPoint clampWindowToScreen(const QPoint& desiredTopLeft, const QSize& windowSize, const QRect& screenAvailable)
{
    if (!screenAvailable.isValid() || screenAvailable.isEmpty())
        return desiredTopLeft;
    const int minX = screenAvailable.left();
    const int maxX = std::max(minX, screenAvailable.right() - windowSize.width() + 1);
    const int minY = screenAvailable.top();
    const int maxY = std::max(minY, screenAvailable.bottom() - windowSize.height() + 1);
    return QPoint(std::clamp(desiredTopLeft.x(), minX, maxX),
                  std::clamp(desiredTopLeft.y(), minY, maxY));
}

QRect virtualDesktopPhysicalRect()
{
    return QRect(GetSystemMetrics(SM_XVIRTUALSCREEN),
                 GetSystemMetrics(SM_YVIRTUALSCREEN),
                 GetSystemMetrics(SM_CXVIRTUALSCREEN),
                 GetSystemMetrics(SM_CYVIRTUALSCREEN));
}

double monitorDpiScaleAt(const QPoint& logicalPoint)
{
    if (auto* screen = QGuiApplication::screenAt(logicalPoint))
        return screen->devicePixelRatio();
    if (auto* primary = QGuiApplication::primaryScreen())
        return primary->devicePixelRatio();
    return 1.0;
}

} // namespace ap::platform

bool ap::sendActivationShortcut(const HotkeySpec& spec, QString& error)
{
    // This is an application-wide registered shortcut, including tray-only programs.
    if (!spec.modifiers || !spec.key || !platform::modifiersReleased()) {
        error = QStringLiteral("请松开修饰键后重试激活窗口。");
        return false;
    }
    QVector<quint16> chord;
    if (spec.modifiers & MOD_CONTROL) chord.append(VK_CONTROL);
    if (spec.modifiers & MOD_ALT) chord.append(VK_MENU);
    if (spec.modifiers & MOD_SHIFT) chord.append(VK_SHIFT);
    if (spec.modifiers & MOD_WIN) chord.append(VK_LWIN);
    chord.append(static_cast<quint16>(spec.key));
    return platform::sendChords({chord}, error);
}
