#pragma once
#include "platform.h"
#include "hotkey.h"

namespace ap {
struct RunningProgram {
    bool running = false;
    platform::Window window = 0;
};

// A shell shortcut may be the launch target even though the process is an EXE.
RunningProgram runningProgram(const QString& target);
bool parseActivationShortcut(const QString& text, HotkeySpec& spec, QString& error);
bool sendActivationShortcut(const HotkeySpec& spec, QString& error);
}
