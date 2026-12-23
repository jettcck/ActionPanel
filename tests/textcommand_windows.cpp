// Run explicitly on an interactive Windows desktop. Only the child process owns the edit controls.
#include "automationtriggers.h"
#include "platform.h"
#include "quickactionrunner.h"
#include <QApplication>
#include <QTemporaryDir>
#include <QFile>
#include <QElapsedTimer>
#include <QProcess>
#include <QThread>
#include <cstdio>
#include <windows.h>

namespace {
LRESULT CALLBACK editorProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_SETFOCUS) {
        if (auto first = GetDlgItem(window, 1)) SetFocus(first);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

int runEditor()
{
    WNDCLASSW cls{};
    cls.lpfnWndProc = editorProc;
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpszClassName = L"ActionPanelTestEditor";
    cls.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
    cls.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    if (!RegisterClassW(&cls)) return 2;
    auto window = CreateWindowW(cls.lpszClassName, L"ActionPanel text command test", WS_OVERLAPPEDWINDOW,
                                CW_USEDEFAULT, CW_USEDEFAULT, 390, 150, nullptr, nullptr, cls.hInstance, nullptr);
    auto makeEdit = [&](int y, const wchar_t* initial) {
        return CreateWindowW(L"EDIT", initial, WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                             16, y, 340, 28, window, reinterpret_cast<HMENU>(INT_PTR(y == 10 ? 1 : 2)), cls.hInstance, nullptr);
    };
    auto first = makeEdit(10, L"prefixcmd");
    auto second = makeEdit(50, L"other");
    if (!window || !first || !second) return 2;
    ShowWindow(window, SW_SHOWNORMAL);
    SetForegroundWindow(window);
    SetFocus(first);
    SendMessageW(first, EM_SETSEL, 9, 9);
    std::printf("%llu %llu %llu\n", quintptr(window), quintptr(first), quintptr(second));
    std::fflush(stdout);
    SetTimer(window, 1, 65000, nullptr);
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (message.hwnd == window && (message.message == WM_CLOSE || message.message == WM_TIMER)) break;
        if (message.hwnd == window && message.message == WM_APP) {
            SetFocus(second);
            continue;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    DestroyWindow(window);
    return 0;
}

template <typename Test>
bool waitUntil(Test test, int timeout = 2000)
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (!test()) {
        if (elapsed.elapsed() > timeout) return false;
        QCoreApplication::processEvents();
        QThread::msleep(15);
    }
    return true;
}

QString editText(HWND edit)
{
    wchar_t text[128]{};
    DWORD_PTR length = 0;
    if (!SendMessageTimeoutW(edit, WM_GETTEXT, 128, reinterpret_cast<LPARAM>(text),
                             SMTO_ABORTIFHUNG, 300, &length)) return {};
    return QString::fromWCharArray(text, int(length));
}

bool checkEditor(QProcess& editor, HWND window, HWND first, HWND second)
{
    auto failure = [&](int line) {
        std::fprintf(stderr, "Failure at line %d, foreground=%d focus=%d released=%d\n", line,
            GetForegroundWindow() == window, ap::platform::focusedControl(quintptr(window)) == quintptr(first),
            ap::platform::modifiersReleased());
        return false;
    };
    for (auto handle : {window, first, second}) {
        DWORD pid = 0;
        if (!GetWindowThreadProcessId(handle, &pid) || pid != editor.processId()) return failure(__LINE__);
    }
    const auto target = quintptr(window);
    const auto focus = quintptr(first);
    std::puts("Activate the ActionPanel text command test editor to run the checks.");
    if (!waitUntil([&] { return ap::platform::isForeground(target)
        && ap::platform::focusedControl(target) == focus && ap::platform::modifiersReleased(); }, 45000)) return failure(__LINE__);
    ap::TextCommandRule rule;
    rule.keyword = "cmd";
    rule.triggerKey = "Tab";
    rule.inputScript = QStringLiteral("{HOME}+{END}中文{LEFT}字");
    ap::AutomationTriggerConfig config;
    config.textCommands.append(rule);
    ap::AutomationTriggerEngine engine;
    engine.setConfig(config);
    ap::TextCommandMatch match;
    const auto process = ap::platform::processName(target);
    for (const auto c : rule.keyword)
        if (engine.feedTypedChar(c, process, match, false)) return failure(__LINE__);
    if (!engine.feedTypedChar('\t', process, match, false) || !match.consumesTriggerKey) return failure(__LINE__);
    QString error;
    auto send = [&](int erase, const QString& text, const QString& keys, const QString& script) {
        return ap::platform::replaceTypedText(target, focus, erase, text, true, keys, script, error);
    };
    if (send(3, {}, {}, "{NOTAKEY}") || editText(first) != "prefixcmd") return failure(__LINE__);
    if (!send(match.eraseLength, {}, {}, match.rule.inputScript) ||
        !waitUntil([&] { return editText(first) == QStringLiteral("中字文"); })) return failure(__LINE__);
    std::puts("PASS matched SendKeys, Unicode, Shift+End and caret movement");
    if (!send(0, {}, "End", {}) || !send(1, QStringLiteral("测"), {}, {}) ||
        !waitUntil([&] { return editText(first) == QStringLiteral("中字测"); })) return failure(__LINE__);
    std::puts("PASS shortcut, backspace and literal replacement");
    ap::QuickActionRunner runner;
    bool completed = false, success = false;
    QObject::connect(&runner, &ap::QuickActionRunner::finished, [&](bool ok, const QString& message) {
        success = ok;
        completed = true;
        error = message;
    });
    using Type = ap::QuickActionType;
    auto start = [&](Type type, const QString& content, int erase) {
        completed = false;
        return runner.startTextCommand({type, content, {}}, target, focus, erase, true, error);
    };
    QTemporaryDir temp;
    if (!temp.isValid() || start(Type::InputText, "FILE:" + temp.filePath("missing.txt"), 1)
        || editText(first) != QStringLiteral("中字测")) return failure(__LINE__);
    QFile keys(temp.filePath(QStringLiteral("测试按键.txt")));
    const QString fileScript = QStringLiteral("FILE:") + keys.fileName();
    auto writeKeys = [&](const QByteArray& data) {
        if (!keys.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
        const bool written = keys.write(data) == data.size();
        keys.close();
        return written;
    };
    if (!writeKeys("{BADKEY}") || send(1, {}, {}, fileScript)
        || !writeKeys("") || send(1, {}, {}, fileScript)
        || editText(first) != QStringLiteral("中字测")) return failure(__LINE__);
    if (!writeKeys(QStringLiteral("文").toUtf8()) || !send(1, {}, {}, fileScript)
        || !waitUntil([&] { return editText(first) == QStringLiteral("中字文"); })) return failure(__LINE__);
    std::puts("PASS file-backed SendKeys rejects invalid or empty input before erase, then reads updated file");
    if (!start(Type::InputText, QStringLiteral("试{0:yyyy}"), 1)
        || !waitUntil([&] { return completed; }) || !success
        || !waitUntil([&] { return editText(first) == QStringLiteral("中字试") + QDate::currentDate().toString("yyyy"); }))
        return failure(__LINE__);
    std::puts("PASS missing file preserves abbreviation and dynamic text replaces it");
    const auto beforeRecord = editText(first);
    if (start(Type::InputRecord, "0;KD;LShiftKey;", 4) || editText(first) != beforeRecord)
        return failure(__LINE__);
    if (!start(Type::InputRecord, "0;KP;Home;\n10;TI;{0:yyyy};", 0)
        || !waitUntil([&] { return completed; }) || !success
        || !waitUntil([&] { return editText(first) == "{0:yyyy}" + beforeRecord; })) return failure(__LINE__);
    if (!start(Type::InputRecord, "0;KP;End;", 8)
        || !waitUntil([&] { return completed; }) || !success
        || !waitUntil([&] { return editText(first) == beforeRecord; })) return failure(__LINE__);
    std::puts("PASS input record preflight, literal payload, Home, End and abbreviation erase");
    if (!start(Type::InputScript, QStringLiteral("input:好\ndelay:400\ninput:错"), 4)
        || !waitUntil([&] { return editText(first) == QStringLiteral("中字试好"); })) return failure(__LINE__);
    PostMessageW(window, WM_APP, 0, 0);
    if (!waitUntil([&] { return completed; }) || success) return failure(__LINE__);
    std::puts("PASS delayed sequence cancelled on control change");
    if (!waitUntil([&] { return ap::platform::focusedControl(target) == quintptr(second); })) return failure(__LINE__);
    if (send(1, "x", {}, {}) || error.isEmpty() || editText(second) != "other"
        || editText(first) != QStringLiteral("中字试好")) return failure(__LINE__);
    std::puts("PASS stale focus rejected, both controls preserved");
    return true;
}
}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    if (app.arguments().contains("--editor")) return runEditor();
    QProcess editor;
    editor.start(app.applicationFilePath(), {"--editor"});
    if (!editor.waitForStarted() || !editor.waitForReadyRead()) return 2;
    const auto handles = editor.readLine().trimmed().split(' ');
    if (handles.size() != 3) return 2;
    auto handle = [&](int i) { return reinterpret_cast<HWND>(handles[i].toULongLong()); };
    const auto window = handle(0);
    const bool ok = checkEditor(editor, window, handle(1), handle(2));
    if (!ok) std::fprintf(stderr, "Test edit: %s\n", qPrintable(editText(handle(1))));
    DWORD pid = 0;
    if (GetWindowThreadProcessId(window, &pid) && pid == editor.processId())
        PostMessageW(window, WM_CLOSE, 0, 0);
    if (!editor.waitForFinished(2500) || !ok) {
        std::fputs("FAIL interactive text command test, verify editor focus and input method\n", stderr);
        return 1;
    }
    return 0;
}
