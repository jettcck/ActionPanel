#include "inputrecord.h"

#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QGuiApplication>
#include <QLabel>
#include <QPushButton>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScreen>
#include <QTimer>
#include <QThread>
#include <QVBoxLayout>
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <limits>

namespace ap {
namespace {

class InputRecorder final {
public:
    explicit InputRecorder(bool recordMouseMove, HWND ignoredWindow)
        : recordMouseMove_(recordMouseMove), ignoredWindow_(ignoredWindow)
    {
        active_ = this;
    }

    ~InputRecorder()
    {
        stop();
        if (active_ == this) active_ = nullptr;
    }

    bool start(QString& error)
    {
        timer_.start();
        keyboardHook_ = SetWindowsHookExW(WH_KEYBOARD_LL, &InputRecorder::keyboardProc, GetModuleHandleW(nullptr), 0);
        mouseHook_ = SetWindowsHookExW(WH_MOUSE_LL, &InputRecorder::mouseProc, GetModuleHandleW(nullptr), 0);
        if (!keyboardHook_ || !mouseHook_) {
            stop();
            error = QStringLiteral("无法安装键盘或鼠标录制钩子（Windows %1）。").arg(GetLastError());
            return false;
        }
        lastTick_ = timer_.elapsed();
        return true;
    }

    void stop()
    {
        if (keyboardHook_) {
            UnhookWindowsHookEx(keyboardHook_);
            keyboardHook_ = nullptr;
        }
        if (mouseHook_) {
            UnhookWindowsHookEx(mouseHook_);
            mouseHook_ = nullptr;
        }
    }

    const QVector<InputRecordEvent>& events() const { return events_; }

private:
    bool ignoredMousePoint(const POINT& point) const
    {
        if (!ignoredWindow_ || !IsWindow(ignoredWindow_)) return false;
        RECT rect{};
        return GetWindowRect(ignoredWindow_, &rect) && PtInRect(&rect, point);
    }

    bool ignoredKeyboard() const
    {
        return ignoredWindow_ && GetForegroundWindow() == ignoredWindow_;
    }

    void append(InputRecordEvent event)
    {
        const auto now = timer_.elapsed();
        event.delayMs = qBound(0, static_cast<int>(now - lastTick_), 600000);
        lastTick_ = now;
        events_.append(event);
    }

    void keyboard(const KBDLLHOOKSTRUCT& data, bool down)
    {
        if (ignoredKeyboard()) return;
        InputRecordEvent event;
        event.type = down ? QStringLiteral("keyDown") : QStringLiteral("keyUp");
        event.code = data.vkCode;
        event.flags = data.flags;
        append(event);
    }

    void mouse(UINT message, const MSLLHOOKSTRUCT& data)
    {
        if ((data.flags & LLMHF_INJECTED) != 0 || ignoredMousePoint(data.pt)) return;
        InputRecordEvent event;
        event.x = data.pt.x;
        event.y = data.pt.y;
        switch (message) {
        case WM_LBUTTONDOWN: event.type = QStringLiteral("mouseDown"); event.code = VK_LBUTTON; break;
        case WM_LBUTTONUP: event.type = QStringLiteral("mouseUp"); event.code = VK_LBUTTON; break;
        case WM_RBUTTONDOWN: event.type = QStringLiteral("mouseDown"); event.code = VK_RBUTTON; break;
        case WM_RBUTTONUP: event.type = QStringLiteral("mouseUp"); event.code = VK_RBUTTON; break;
        case WM_MBUTTONDOWN: event.type = QStringLiteral("mouseDown"); event.code = VK_MBUTTON; break;
        case WM_MBUTTONUP: event.type = QStringLiteral("mouseUp"); event.code = VK_MBUTTON; break;
        case WM_XBUTTONDOWN: event.type = QStringLiteral("mouseDown"); event.code = HIWORD(data.mouseData) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2; break;
        case WM_XBUTTONUP: event.type = QStringLiteral("mouseUp"); event.code = HIWORD(data.mouseData) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2; break;
        case WM_MOUSEWHEEL: event.type = QStringLiteral("wheel"); event.data = static_cast<quint32>(static_cast<short>(HIWORD(data.mouseData))); break;
        case WM_MOUSEMOVE:
            if (!recordMouseMove_) return;
            event.type = QStringLiteral("move");
            break;
        default: return;
        }
        append(event);
    }

    static LRESULT CALLBACK keyboardProc(int code, WPARAM message, LPARAM data)
    {
        if (code == HC_ACTION && active_ && data) {
            const auto& event = *reinterpret_cast<const KBDLLHOOKSTRUCT*>(data);
            if ((event.flags & LLKHF_INJECTED) == 0 &&
                (message == WM_KEYDOWN || message == WM_SYSKEYDOWN || message == WM_KEYUP || message == WM_SYSKEYUP))
                active_->keyboard(event, message == WM_KEYDOWN || message == WM_SYSKEYDOWN);
        }
        return CallNextHookEx(nullptr, code, message, data);
    }

    static LRESULT CALLBACK mouseProc(int code, WPARAM message, LPARAM data)
    {
        if (code == HC_ACTION && active_ && data)
            active_->mouse(static_cast<UINT>(message), *reinterpret_cast<const MSLLHOOKSTRUCT*>(data));
        return CallNextHookEx(nullptr, code, message, data);
    }

    static InputRecorder* active_;
    bool recordMouseMove_ = false;
    HWND ignoredWindow_ = nullptr;
    HHOOK keyboardHook_ = nullptr;
    HHOOK mouseHook_ = nullptr;
    QElapsedTimer timer_;
    qint64 lastTick_ = 0;
    QVector<InputRecordEvent> events_;
};

InputRecorder* InputRecorder::active_ = nullptr;

bool waitWithEvents(int milliseconds, const std::function<bool()>& cancelled)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < milliseconds) {
        if (cancelled && cancelled()) return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(2);
    }
    return true;
}

bool makeInput(INPUT& input, const InputRecordEvent& event, QString& error)
{
    input = {};
    if (event.type == QStringLiteral("keyDown") || event.type == QStringLiteral("keyUp")) {
        input.type = INPUT_KEYBOARD;
        input.ki.wVk = static_cast<WORD>(event.code);
        input.ki.dwFlags = event.type == QStringLiteral("keyUp") ? KEYEVENTF_KEYUP : 0;
        if ((event.flags & LLKHF_EXTENDED) != 0) input.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
        return true;
    }
    if (event.type == QStringLiteral("move") || event.type == QStringLiteral("moveDelta") ||
        event.type == QStringLiteral("mouseDown") || event.type == QStringLiteral("mouseUp") ||
        event.type == QStringLiteral("wheel") || event.type == QStringLiteral("hWheel")) {
        input.type = INPUT_MOUSE;
        input.mi.dx = event.x;
        input.mi.dy = event.y;
        if (event.type == QStringLiteral("move")) input.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
        else if (event.type == QStringLiteral("moveDelta")) input.mi.dwFlags = MOUSEEVENTF_MOVE;
        else if (event.type == QStringLiteral("wheel")) input.mi.mouseData = event.data, input.mi.dwFlags = MOUSEEVENTF_WHEEL | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
        else if (event.type == QStringLiteral("hWheel")) input.mi.mouseData = event.data, input.mi.dwFlags = MOUSEEVENTF_HWHEEL | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
        else {
            input.mi.dwFlags = MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
            input.mi.dwFlags |= event.code == VK_LBUTTON ? (event.type == QStringLiteral("mouseDown") ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP)
                : event.code == VK_RBUTTON ? (event.type == QStringLiteral("mouseDown") ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP)
                : event.code == VK_MBUTTON ? (event.type == QStringLiteral("mouseDown") ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP)
                : event.code == VK_XBUTTON1 || event.code == VK_XBUTTON2 ? (event.type == QStringLiteral("mouseDown") ? MOUSEEVENTF_XDOWN : MOUSEEVENTF_XUP) : 0;
            if (event.code == VK_XBUTTON1) input.mi.mouseData = XBUTTON1;
            if (event.code == VK_XBUTTON2) input.mi.mouseData = XBUTTON2;
        }
        return input.mi.dwFlags != 0;
    }
    error = QStringLiteral("未知录制事件类型：%1").arg(event.type);
    return false;
}

QString normalizeRecordKey(QString key)
{
    return key.trimmed().toUpper();
}

bool parseInteger(const QString& value, int& result)
{
    bool ok = false;
    result = value.trimmed().toInt(&ok);
    return ok;
}

bool parseMouseButton(const QString& value, quint32& result)
{
    const auto button = value.trimmed();
    if (button.isEmpty() || button.compare(QStringLiteral("None"), Qt::CaseInsensitive) == 0 || button == QStringLiteral("0")) result = 0;
    else if (button.compare(QStringLiteral("Left"), Qt::CaseInsensitive) == 0 || button == QStringLiteral("1")) result = VK_LBUTTON;
    else if (button.compare(QStringLiteral("Right"), Qt::CaseInsensitive) == 0 || button == QStringLiteral("2")) result = VK_RBUTTON;
    else if (button.compare(QStringLiteral("Middle"), Qt::CaseInsensitive) == 0 || button == QStringLiteral("4")) result = VK_MBUTTON;
    else if (button.compare(QStringLiteral("XButton1"), Qt::CaseInsensitive) == 0 || button == QStringLiteral("8")) result = VK_XBUTTON1;
    else if (button.compare(QStringLiteral("XButton2"), Qt::CaseInsensitive) == 0 || button == QStringLiteral("16")) result = VK_XBUTTON2;
    else return false;
    return true;
}

bool parseQuickerRecordLine(const QString& line, InputRecordEvent& event, QString& error)
{
    const auto fields = line.split(QChar(';'), Qt::KeepEmptyParts);
    if (fields.size() < 3) {
        error = QStringLiteral("Quicker 录制行至少需要延迟、事件键和事件数据三个字段。");
        return false;
    }
    if (!parseInteger(fields[0], event.delayMs) || event.delayMs < 0 || event.delayMs > 600000) {
        error = QStringLiteral("Quicker 录制行的延迟毫秒无效：%1").arg(fields[0].trimmed());
        return false;
    }
    const auto key = normalizeRecordKey(fields[1]);
    const auto data = fields[2].trimmed();
    if (key == QStringLiteral("KD") || key == QStringLiteral("KU") || key == QStringLiteral("KP")) {
        event.type = key == QStringLiteral("KD") ? QStringLiteral("keyDown") : key == QStringLiteral("KU") ? QStringLiteral("keyUp") : QStringLiteral("keyPress");
        bool ok = false;
        event.code = static_cast<quint32>(data.toUInt(&ok));
        if (!ok) {
            static const QHash<QString, quint32> keys{{QStringLiteral("BACK"), VK_BACK}, {QStringLiteral("TAB"), VK_TAB},
                {QStringLiteral("RETURN"), VK_RETURN}, {QStringLiteral("ENTER"), VK_RETURN}, {QStringLiteral("SHIFT"), VK_SHIFT},
                {QStringLiteral("CONTROL"), VK_CONTROL}, {QStringLiteral("CTRL"), VK_CONTROL}, {QStringLiteral("ALT"), VK_MENU},
                {QStringLiteral("ESCAPE"), VK_ESCAPE}, {QStringLiteral("SPACE"), VK_SPACE}, {QStringLiteral("LEFT"), VK_LEFT},
                {QStringLiteral("UP"), VK_UP}, {QStringLiteral("RIGHT"), VK_RIGHT}, {QStringLiteral("DOWN"), VK_DOWN},
                {QStringLiteral("DELETE"), VK_DELETE}, {QStringLiteral("HOME"), VK_HOME}, {QStringLiteral("END"), VK_END},
                {QStringLiteral("PAGEUP"), VK_PRIOR}, {QStringLiteral("PAGEDOWN"), VK_NEXT},
                {"SHIFTKEY",VK_SHIFT}, {"LSHIFTKEY",VK_LSHIFT}, {"RSHIFTKEY",VK_RSHIFT},
                {"CONTROLKEY",VK_CONTROL}, {"LCONTROLKEY",VK_LCONTROL}, {"RCONTROLKEY",VK_RCONTROL},
                {"MENU",VK_MENU}, {"LMENU",VK_LMENU}, {"RMENU",VK_RMENU}, {"LWIN",VK_LWIN}, {"RWIN",VK_RWIN},
                {"APPS",VK_APPS}, {"CAPITAL",VK_CAPITAL}, {"CAPSLOCK",VK_CAPITAL}, {"INSERT",VK_INSERT},
                {"NEXT",VK_NEXT}, {"PRIOR",VK_PRIOR}, {"PRINTSCREEN",VK_SNAPSHOT}, {"SNAPSHOT",VK_SNAPSHOT},
                {"NUMLOCK",VK_NUMLOCK}, {"SCROLL",VK_SCROLL}, {"PAUSE",VK_PAUSE}, {"ADD",VK_ADD},
                {"SUBTRACT",VK_SUBTRACT}, {"MULTIPLY",VK_MULTIPLY}, {"DIVIDE",VK_DIVIDE}, {"DECIMAL",VK_DECIMAL},
                {"OEMCOMMA",VK_OEM_COMMA}, {"OEMPERIOD",VK_OEM_PERIOD}, {"OEMPLUS",VK_OEM_PLUS},
                {"OEMMINUS",VK_OEM_MINUS}, {"OEMSEMICOLON",VK_OEM_1}, {"OEMQUESTION",VK_OEM_2},
                {"OEMTILDE",VK_OEM_3}, {"OEMOPENBRACKETS",VK_OEM_4}, {"OEMPIPE",VK_OEM_5},
                {"OEMCLOSEBRACKETS",VK_OEM_6}, {"OEMQUOTES",VK_OEM_7}};
            const auto normalized = normalizeRecordKey(data);
            if (keys.contains(normalized)) event.code = keys.value(normalized);
            else if (normalized.size() == 1 && normalized[0] >= 'A' && normalized[0] <= 'Z')
                event.code = normalized[0].unicode();
            else if (normalized.size() == 2 && normalized[0] == 'D' && normalized[1].isDigit())
                event.code = '0' + normalized[1].digitValue();
            else if (normalized.size() == 7 && normalized.startsWith("NUMPAD") && normalized.back().isDigit())
                event.code = VK_NUMPAD0 + normalized.back().digitValue();
            else if (normalized.startsWith('F')) {
                const int number = normalized.mid(1).toInt(&ok);
                if (ok && number >= 1 && number <= 24) event.code = VK_F1 + number - 1;
            }
        }
        if (event.code == 0 || event.code >= 255) {
            error = QStringLiteral("无法解析键盘数据：%1").arg(data);
            return false;
        }
        return true;
    }
    if (key == QStringLiteral("TI")) {
        event.type = QStringLiteral("textInput");
        const int end = fields.size() > 3 && fields.last().trimmed().isEmpty() ? fields.size() - 1 : fields.size();
        event.text = fields.mid(2, end - 2).join(QStringLiteral(";")).trimmed();
        return true;
    }
    if (key == QStringLiteral("DL")) {
        event.type = QStringLiteral("delay");
        return true;
    }
    if (key == QStringLiteral("WD")) {
        event.type = QStringLiteral("windowChange");
        const int end = fields.size() > 3 && fields.last().trimmed().isEmpty() ? fields.size() - 1 : fields.size();
        event.text = fields.mid(2, end - 2).join(QStringLiteral(";")).trimmed();
        return true;
    }
    if (key == QStringLiteral("MC")) event.type = QStringLiteral("mouseClick");
    else if (key == QStringLiteral("MD")) event.type = QStringLiteral("mouseDown");
    else if (key == QStringLiteral("MU")) event.type = QStringLiteral("mouseUp");
    else if (key == QStringLiteral("MW")) event.type = QStringLiteral("wheel");
    else if (key == QStringLiteral("MH")) event.type = QStringLiteral("hWheel");
    else if (key == QStringLiteral("MV")) event.type = QStringLiteral("move");
    else if (key == QStringLiteral("MVD")) event.type = QStringLiteral("moveDelta");
    else {
        error = QStringLiteral("未知 Quicker 录制事件键：%1").arg(fields[1].trimmed());
        return false;
    }
    const auto mouseFields = data.split(QChar(','), Qt::KeepEmptyParts);
    if (mouseFields.size() < 4) {
        error = QStringLiteral("Quicker 鼠标事件数据至少需要按钮、X、Y、Delta 四个字段。");
        return false;
    }
    int delta = 0;
    const auto coordinate = [](const QString& field, int& value) {
        if (field.trimmed().isEmpty()) { value = -99999; return true; }
        return parseInteger(field, value);
    };
    if (!parseMouseButton(mouseFields[0], event.code) || !coordinate(mouseFields[1], event.x)
        || !coordinate(mouseFields[2], event.y) || !parseInteger(mouseFields[3], delta)) {
        error = QStringLiteral("Quicker 鼠标事件数据无效：%1").arg(data);
        return false;
    }
    event.data = static_cast<quint32>(delta);
    if (event.type == QStringLiteral("wheel") || event.type == QStringLiteral("hWheel")) event.data = static_cast<quint32>(static_cast<int>(event.data));
    return true;
}

bool sendInputEvent(const InputRecordEvent& event, QString& error)
{
    if (event.type == QStringLiteral("delay") || event.type == QStringLiteral("windowChange")) return true;
    if (event.type == QStringLiteral("textInput")) {
        QVector<INPUT> inputs;
        for (const auto character : event.text) {
            INPUT input{};
            input.type = INPUT_KEYBOARD;
            input.ki.wScan = character.unicode();
            input.ki.dwFlags = KEYEVENTF_UNICODE;
            inputs.append(input);
            input.ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
            inputs.append(input);
        }
        if (inputs.isEmpty()) return true;
        if (SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT)) != static_cast<UINT>(inputs.size())) {
            error = QStringLiteral("Windows 未接受文本输入重放（%1）。").arg(GetLastError());
            return false;
        }
        return true;
    }
    if (event.type == QStringLiteral("keyPress")) {
        InputRecordEvent down = event;
        down.type = QStringLiteral("keyDown");
        InputRecordEvent up = event;
        up.type = QStringLiteral("keyUp");
        INPUT inputs[2]{};
        if (!makeInput(inputs[0], down, error) || !makeInput(inputs[1], up, error)) return false;
        if (SendInput(2, inputs, sizeof(INPUT)) != 2) {
            error = QStringLiteral("Windows 未接受按键重放（%1）。").arg(GetLastError());
            return false;
        }
        return true;
    }
    if (event.type == QStringLiteral("mouseClick")) {
        InputRecordEvent down = event;
        down.type = QStringLiteral("mouseDown");
        InputRecordEvent up = event;
        up.type = QStringLiteral("mouseUp");
        INPUT inputs[2]{};
        if (!makeInput(inputs[0], down, error) || !makeInput(inputs[1], up, error)) return false;
        if (SendInput(2, inputs, sizeof(INPUT)) != 2) {
            error = QStringLiteral("Windows 未接受鼠标点击重放（%1）。").arg(GetLastError());
            return false;
        }
        return true;
    }
    INPUT input{};
    if (!makeInput(input, event, error)) return false;
    if (SendInput(1, &input, sizeof(INPUT)) != 1) {
        error = QStringLiteral("Windows 未接受录制重放输入（%1）。").arg(GetLastError());
        return false;
    }
    return true;
}

} // namespace

bool encodeInputRecord(const QVector<InputRecordEvent>& events, QString& result, QString& error)
{
    if (events.size() > 100000) {
        error = QStringLiteral("录制事件数量超过 100000。");
        return false;
    }
    QJsonArray array;
    for (const auto& event : events) {
        if (event.delayMs < 0 || event.delayMs > 600000 || event.type.isEmpty()) {
            error = QStringLiteral("录制事件参数无效。");
            return false;
        }
        array.append(QJsonObject{{"type", event.type}, {"delay", event.delayMs}, {"x", event.x}, {"y", event.y},
                                 {"code", static_cast<qint64>(event.code)}, {"data", static_cast<qint64>(event.data)},
                                 {"flags", static_cast<qint64>(event.flags)}, {"text", event.text}});
    }
    result = QString::fromUtf8(QJsonDocument(QJsonObject{{"version", 1}, {"events", array}}).toJson(QJsonDocument::Compact));
    error.clear();
    return true;
}

bool decodeInputRecord(const QString& text, QVector<InputRecordEvent>& events, QString& error)
{
    const auto document = QJsonDocument::fromJson(text.toUtf8());
    QVector<InputRecordEvent> parsed;
    if (document.isObject() && document.object().value("events").isArray()) {
        const auto array = document.object().value("events").toArray();
        if (array.size() > 100000) {
            error = QStringLiteral("录制事件数量超过 100000。");
            return false;
        }
        for (const auto& value : array) {
            if (!value.isObject()) { error = QStringLiteral("录制事件必须是对象。"); return false; }
            const auto object = value.toObject();
            InputRecordEvent event;
            event.type = object.value("type").toString();
            event.delayMs = object.value("delay").toInt(-1);
            const auto code = object.value("code").toInteger(-1);
            const auto data = object.value("data").toInteger(std::numeric_limits<qint64>::min());
            auto validPosition = [&](const QString& field) {
                return !object.contains(field) || object.value(field) == QJsonValue(object.value(field).toInt());
            };
            if (!validPosition("x") || !validPosition("y")
                || (object.contains("code") && (code < 0 || code >= 255))
                || (object.contains("data") && (data < std::numeric_limits<qint32>::min()
                                                || data > std::numeric_limits<quint32>::max()))) {
                error = QStringLiteral("录制事件的坐标、键码或滚轮增量无效。");
                return false;
            }
            event.x = object.value("x").toInt(-99999);
            event.y = object.value("y").toInt(-99999);
            if (object.contains("code")) event.code = static_cast<quint32>(code);
            if (object.contains("data")) event.data = static_cast<quint32>(data);
            event.flags = static_cast<quint32>(object.value("flags").toInteger());
            event.text = object.value("text").toString();
            if (event.delayMs < 0 || event.delayMs > 600000 || event.type.isEmpty()) {
                error = QStringLiteral("录制事件参数无效。");
                return false;
            }
            parsed.append(event);
        }
    } else {
        const auto lines = text.split(QRegularExpression(QStringLiteral("\\r\\n|\\n|\\r")), Qt::SkipEmptyParts);
        if (lines.size() > 100000) {
            error = QStringLiteral("录制事件数量超过 100000。");
            return false;
        }
        for (const auto& rawLine : lines) {
            const auto line = rawLine.trimmed();
            if (line.isEmpty() || line.startsWith(QStringLiteral("//"))) continue;
            InputRecordEvent event;
            if (!parseQuickerRecordLine(line, event, error)) {
                error = QStringLiteral("录制数据第 %1 条：%2").arg(parsed.size() + 1).arg(error);
                return false;
            }
            parsed.append(event);
        }
    }
    events = parsed;
    error.clear();
    return true;
}

bool recordInputSequence(bool recordMouseMove, double prepareSeconds, bool autoStart, QString& result, QString& error)
{
    if (!std::isfinite(prepareSeconds) || prepareSeconds < 0 || prepareSeconds > 60) {
        error = QStringLiteral("准备时间应为 0–60 秒。");
        return false;
    }
    QDialog dialog;
    dialog.setWindowTitle(QStringLiteral("录制键鼠操作"));
    dialog.setModal(true);
    dialog.setObjectName(QStringLiteral("inputRecordDialog"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* status = new QLabel(QStringLiteral("点击开始后录制键盘和鼠标操作，点击停止结束。"), &dialog);
    status->setWordWrap(true);
    layout->addWidget(status);
    auto* buttons = new QDialogButtonBox(&dialog);
    auto* start = buttons->addButton(QStringLiteral("开始录制"), QDialogButtonBox::AcceptRole);
    auto* stop = buttons->addButton(QStringLiteral("停止并保存"), QDialogButtonBox::RejectRole);
    stop->setEnabled(false);
    layout->addWidget(buttons);
    QVector<InputRecordEvent> events;
    std::unique_ptr<InputRecorder> recorder;
    QObject::connect(start, &QPushButton::clicked, &dialog, [&] {
        start->setEnabled(false);
        stop->setEnabled(true);
        dialog.setWindowTitle(QStringLiteral("正在录制键鼠操作"));
        status->setText(QStringLiteral("正在录制。点击“停止并保存”结束录制。"));
        if (prepareSeconds > 0) {
            status->setText(QStringLiteral("准备中，%1 秒后开始录制。").arg(prepareSeconds, 0, 'f', 1));
            QTimer::singleShot(static_cast<int>(prepareSeconds * 1000), &dialog, [&] {
                if (recorder) return;
                recorder = std::make_unique<InputRecorder>(recordMouseMove, reinterpret_cast<HWND>(dialog.winId()));
                if (!recorder->start(error)) { dialog.reject(); return; }
                status->setText(QStringLiteral("正在录制。点击“停止并保存”结束录制。"));
            });
        } else {
            recorder = std::make_unique<InputRecorder>(recordMouseMove, reinterpret_cast<HWND>(dialog.winId()));
            if (!recorder->start(error)) dialog.reject();
        }
    });
    QObject::connect(stop, &QPushButton::clicked, &dialog, [&] {
        if (recorder) events = recorder->events();
        dialog.accept();
    });
    if (autoStart) {
        QTimer::singleShot(0, &dialog, [start] { start->click(); });
    }
    if (dialog.exec() != QDialog::Accepted || !recorder) {
        if (error.isEmpty()) error = QStringLiteral("录制已取消。");
        return false;
    }
    return encodeInputRecord(events, result, error);
}

bool replayInputSequence(const QString& text, double speed, const std::function<bool()>& cancelled, QString& error)
{
    if (!std::isfinite(speed) || speed <= 0 || speed > 100) {
        error = QStringLiteral("重放速度应大于 0 且不超过 100。");
        return false;
    }
    QVector<InputRecordEvent> events;
    if (!decodeInputRecord(text, events, error)) return false;
    const auto virtualLeft = GetSystemMetrics(SM_XVIRTUALSCREEN);
    const auto virtualTop = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const auto virtualWidth = qMax(1, GetSystemMetrics(SM_CXVIRTUALSCREEN));
    const auto virtualHeight = qMax(1, GetSystemMetrics(SM_CYVIRTUALSCREEN));
    for (const auto& event : events) {
        const auto delay = qBound(0, static_cast<int>(std::round(event.delayMs / speed)), 600000);
        if (!waitWithEvents(delay, cancelled)) {
            error = QStringLiteral("录制重放已取消。");
            return false;
        }
        auto copy = event;
        if ((copy.type == "move" || copy.type == "moveDelta") && (copy.x == -99999 || copy.y == -99999))
            continue;
        if (copy.type == QStringLiteral("move") || copy.type == QStringLiteral("mouseDown") || copy.type == QStringLiteral("mouseUp") ||
            copy.type == QStringLiteral("mouseClick") || copy.type == QStringLiteral("wheel") || copy.type == QStringLiteral("hWheel")) {
            copy.x = qBound(0, static_cast<int>(std::llround((double(copy.x) - virtualLeft) * 65535.0 / qMax(1, virtualWidth - 1))), 65535);
            copy.y = qBound(0, static_cast<int>(std::llround((double(copy.y) - virtualTop) * 65535.0 / qMax(1, virtualHeight - 1))), 65535);
        }
        if (!sendInputEvent(copy, error)) return false;
    }
    error.clear();
    return true;
}

} // namespace ap
