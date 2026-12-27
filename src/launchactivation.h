#pragma once
#include <windows.h>
#include <shellapi.h>
#include <functional>
#include <QStringList>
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
struct ShellExecuteRequest {
    QString program;
    QStringList arguments;
    QString commandLineArguments;
    QString workingDirectory;
    QString verb;
    bool requestElevated = false;
    int showCommand = 1;
};
using ShellExecuteInvoker = std::function<bool(const ShellExecuteRequest&, DWORD&)>;
bool isShellLaunchTarget(const QString& program);
bool runProgramWithShellExecute(const QString& program, const QStringList& arguments,
                                const QString& workingDirectory, bool elevated, QString& error,
                                const ShellExecuteInvoker& invoke = {});
bool runProgramAsAdministrator(const QString& program, const QStringList& arguments,
                               const QString& workingDirectory, QString& error,
                               const ShellExecuteInvoker& invoke = {});
}
