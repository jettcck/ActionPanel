#include "hotkey.h"

#include <QCoreApplication>
#include <QHash>
#include <QSet>
#include <QRegularExpression>
#include <QStringList>
#include <windows.h>

namespace ap {
namespace {
QSet<int> allocatedIds;
int nextId = 0x4A10;
int allocateId()
{
    // IDs below 0xC000 belong to applications. Reserve only IDs used by this module.
    for (int count = 0; count < 0xC000 - 0x4A10; ++count) {
        const int id = nextId++;
        if (nextId == 0xC000) nextId = 0x4A10;
        if (!allocatedIds.contains(id)) { allocatedIds.insert(id); return id; }
    }
    return 0;
}
}

bool parseHotkey(const QString& input, HotkeySpec& spec, QString& error)
{
    const auto fail = [&error](const QString& text) { error = text; return false; };
    const auto parts = input.split('+', Qt::KeepEmptyParts);
    if (parts.size() < 2) return fail(QStringLiteral("热键需要修饰键，例如 Ctrl+Shift+Space。"));
    HotkeySpec next;
    for (qsizetype i = 0; i + 1 < parts.size(); ++i) {
        const auto name = parts[i].trimmed().toLower();
        unsigned int flag = 0;
        if (name == "ctrl" || name == "control") flag = MOD_CONTROL;
        else if (name == "shift") flag = MOD_SHIFT;
        else if (name == "alt") flag = MOD_ALT;
        else if (name == "win") flag = MOD_WIN;
        if (flag == 0 || (next.modifiers & flag) != 0)
            return fail(QStringLiteral("修饰键无效或重复：%1").arg(parts[i]));
        next.modifiers |= flag;
    }
    auto key = parts.last().trimmed().toUpper();
    const QHash<QString, unsigned int> special{
        {"BREAK",VK_CANCEL}, {"/",VK_OEM_2}, {"SPACE", VK_SPACE}, {"TAB", VK_TAB}, {"ENTER", VK_RETURN}, {"RETURN", VK_RETURN},
        {"ESC", VK_ESCAPE}, {"ESCAPE", VK_ESCAPE}, {"HOME", VK_HOME}, {"END", VK_END},
        {"PAGEUP", VK_PRIOR}, {"PAGEDOWN", VK_NEXT}, {"INSERT", VK_INSERT}, {"DELETE", VK_DELETE},
        {"UP", VK_UP}, {"DOWN", VK_DOWN}, {"LEFT", VK_LEFT}, {"RIGHT", VK_RIGHT}
    };
    if (key.size() == 1 && ((key[0] >= QChar('A') && key[0] <= QChar('Z'))
        || (key[0] >= QChar('0') && key[0] <= QChar('9')))) next.key = key[0].unicode();
    else if (key.startsWith('F')) {
        bool ok = false;
        const int number = key.mid(1).toInt(&ok);
        if (ok && number >= 1 && number <= 24) next.key = VK_F1 + static_cast<unsigned int>(number - 1);
    }
    if (!next.key) next.key = special.value(key, 0);
    if (!next.key) return fail(QStringLiteral("按键无效。支持字母、数字、F1–F24、Space 和方向键等。"));
    QStringList canonical;
    if (next.modifiers & MOD_CONTROL) canonical << "Ctrl";
    if (next.modifiers & MOD_ALT) canonical << "Alt";
    if (next.modifiers & MOD_SHIFT) canonical << "Shift";
    if (next.modifiers & MOD_WIN) canonical << "Win";
    if (key == "BREAK") key = "Break";
    if (key == "SPACE") key = "Space";
    if (key == "RETURN") key = "ENTER";
    if (key == "ESC") key = "ESCAPE";
    if (next.key >= VK_F1 && next.key <= VK_F24) key = "F" + QString::number(next.key - VK_F1 + 1);
    canonical << key;
    next.text = canonical.join('+');
    spec = next;
    error.clear();
    return true;
}

Hotkey::Hotkey(QObject* parent) : QObject(parent)
{
    QCoreApplication::instance()->installNativeEventFilter(this);
}

Hotkey::~Hotkey()
{
    if (id_) { UnregisterHotKey(nullptr, id_); allocatedIds.remove(id_); }
    QCoreApplication::instance()->removeNativeEventFilter(this);
}

bool Hotkey::apply(const QString& text, QString& error)
{
    if (text.trimmed().isEmpty()) {
        if (id_) { UnregisterHotKey(nullptr, id_); allocatedIds.remove(id_); }
        id_ = 0; current_.clear(); error.clear(); return true;
    }
    HotkeySpec spec;
    if (!parseHotkey(text, spec, error)) return false;
    if (current_ == spec.text) { error.clear(); return true; }
    const int candidate = allocateId();
    if (!candidate) { error = QStringLiteral("热键注册 ID 已用完。"); return false; }
    if (!RegisterHotKey(nullptr, candidate, spec.modifiers | MOD_NOREPEAT, spec.key)) {
        const auto code = GetLastError(); allocatedIds.remove(candidate);
        error = QStringLiteral("热键注册失败（Windows %1）。请换一个组合；原热键保留。").arg(code);
        return false;
    }
    if (id_) { UnregisterHotKey(nullptr, id_); allocatedIds.remove(id_); }
    id_ = candidate;
    current_ = spec.text;
    error.clear();
    return true;
}

bool Hotkey::nativeEventFilter(const QByteArray&, void* message, qintptr* result)
{
    const auto* msg = static_cast<MSG*>(message);
    if (msg && id_ && msg->message == WM_HOTKEY && static_cast<int>(msg->wParam) == id_) {
        if (result) *result = 0;
        emit activated();
        return true;
    }
    return false;
}

bool hotkeyAllowed(const HotkeyBinding& binding, const QString& process)
{
    const auto normalize = [](QString name) {
        name = name.trimmed().toCaseFolded();
        if (name.endsWith(".exe")) name.chop(4);
        return name;
    };
    const auto names = [&](const QString& text) {
        QSet<QString> result;
        for (const auto& entry : text.split(QRegularExpression("[;,\\r\\n]+"), Qt::SkipEmptyParts)) {
            const auto name = normalize(entry);
            if (!name.isEmpty()) result.insert(name);
        }
        return result;
    };
    const auto white = names(binding.whitelist), black = names(binding.blacklist);
    const auto name = normalize(process);
    if (!white.isEmpty()) return white.contains(name);
    // An unknown foreground process cannot prove that a blacklist excludes it.
    if (!black.isEmpty()) return !name.isEmpty() && !black.contains(name);
    return true;
}

HotkeyReleaseWait::HotkeyReleaseWait(std::function<bool()> released,QObject* parent)
    :QObject(parent),released_(std::move(released))
{
    timer_.setInterval(15);
    connect(&timer_,&QTimer::timeout,this,[this]{
        if(!released_())return;
        const auto id=pending_;cancel();emit ready(id);
    });
}
void HotkeyReleaseWait::request(const QString& bindingId)
{
    pending_=bindingId;timer_.start();
}
void HotkeyReleaseWait::cancel(){timer_.stop();pending_.clear();}

bool normalizeHotkeyBindings(const QMap<QString, QString>& bindings, QMap<QString, QString>& normalized, QString& error)
{
    QMap<QString, QString> next;
    QSet<QString> combinations;
    for (auto it = bindings.cbegin(); it != bindings.cend(); ++it) {
        if (it.value().trimmed().isEmpty()) continue;
        HotkeySpec spec;
        if (!parseHotkey(it.value(), spec, error)) return false;
        if (combinations.contains(spec.text)) {
            error = QStringLiteral("快捷键重复：%1。面板与各组快捷键需使用不同组合。").arg(spec.text);
            return false;
        }
        combinations.insert(spec.text); next.insert(it.key(), spec.text);
    }
    normalized = next; error.clear(); return true;
}

bool HotkeyBindings::apply(const QMap<QString, QString>& bindings, QString& error)
{
    QMap<QString, QString> next;
    if (!normalizeHotkeyBindings(bindings, next, error)) return false;
    QSet<QString> combinations;
    for (const auto& combination : next) combinations.insert(combination);
    std::map<QString, std::unique_ptr<Hotkey>> additions;
    for (const auto& combination : combinations) {
        if (registrations_.contains(combination)) continue;
        auto hotkey = std::make_unique<Hotkey>();
        if (!hotkey->apply(combination, error)) {
            error = combination + QStringLiteral("：") + error;
            return false; // Additions release their OS registrations; existing bindings stay active.
        }
        connect(hotkey.get(), &Hotkey::activated, this, [this, combination] {
            for (auto it = bindings_.cbegin(); it != bindings_.cend(); ++it)
                if (it.value() == combination) { emit activated(it.key()); return; }
        });
        additions.emplace(combination, std::move(hotkey));
    }
    for (auto it = registrations_.begin(); it != registrations_.end();)
        if (!combinations.contains(it->first)) it = registrations_.erase(it); else ++it;
    registrations_.merge(additions);
    bindings_ = next; error.clear(); return true;
}

} // namespace ap
