#include "quickaction.h"
#include "model.h"
#include "inputsequence.h"
#include "datetimevalue.h"
#include <QFile>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringDecoder>

namespace ap {
const QVector<QuickActionType>& quickActionTypes()
{
    static const QVector<QuickActionType> types{
        QuickActionType::None, QuickActionType::Keystroke, QuickActionType::SendKeys,
        QuickActionType::InputText, QuickActionType::InputScript, QuickActionType::PasteText,
        QuickActionType::PasteHtml, QuickActionType::RunOrOpen, QuickActionType::InputRecord, QuickActionType::Operation,
        QuickActionType::Action, QuickActionType::ShowPanel, QuickActionType::InheritGlobal};
    return types;
}

QString quickActionTypeKey(QuickActionType type)
{
    switch (type) {
    case QuickActionType::None: return "none";
    case QuickActionType::Keystroke: return "keystroke";
    case QuickActionType::SendKeys: return "sendKeys";
    case QuickActionType::InputText: return "inputText";
    case QuickActionType::InputScript: return "inputScript";
    case QuickActionType::PasteText: return "pasteText";
    case QuickActionType::PasteHtml: return "pasteHtml";
    case QuickActionType::RunOrOpen: return "runOrOpen";
    case QuickActionType::InputRecord: return "inputRecord";
    case QuickActionType::Operation: return "operation";
    case QuickActionType::Action: return "action";
    case QuickActionType::ShowPanel: return "showPanel";
    case QuickActionType::InheritGlobal: return "inheritGlobal";
    }
    return {};
}

QString inputRecordHint()
{
    return QStringLiteral("粘贴键鼠录制数据，每行一条操作。例如\n0; KD; Control;\n30; KP; A;\n30; KU; Control;");
}

QString quickActionTypeLabel(QuickActionType type)
{
    switch (type) {
    case QuickActionType::None: return QStringLiteral("- 无 -");
    case QuickActionType::Keystroke: return QStringLiteral("发送快捷键");
    case QuickActionType::SendKeys: return QStringLiteral("键入内容（支持模拟按键 B 语法）");
    case QuickActionType::InputText: return QStringLiteral("键入纯文本");
    case QuickActionType::InputScript: return QStringLiteral("多步骤输入");
    case QuickActionType::PasteText: return QStringLiteral("粘贴纯文本");
    case QuickActionType::PasteHtml: return QStringLiteral("粘贴 HTML 内容");
    case QuickActionType::RunOrOpen: return QStringLiteral("打开或运行（文件、目录、命令、网址等）");
    case QuickActionType::InputRecord: return QStringLiteral("键鼠控制");
    case QuickActionType::Operation: return QStringLiteral("常用功能（快速操作）");
    case QuickActionType::Action: return QStringLiteral("运行 ActionPanel 动作");
    case QuickActionType::ShowPanel: return QStringLiteral("显示面板窗口");
    case QuickActionType::InheritGlobal: return QStringLiteral("- 继承全局 -");
    }
    return {};
}

QVector<QPair<QString, QString>> quickOperations()
{
    return {
        {"quicker_show_main_win",QStringLiteral("ActionPanel：显示面板窗口")},
        {"quicker_show_main_win_auto_activate",QStringLiteral("ActionPanel：显示面板窗口（激活鼠标位置窗口）")},
        {"showConfigWindow",QStringLiteral("ActionPanel：打开设置窗口")},
        {"showExeSettingWindow",QStringLiteral("ActionPanel：打开场景与动作管理窗口")},
        {"showCircleMenu",QStringLiteral("ActionPanel：打开轮盘菜单")},
        {"quicker_show_search",QStringLiteral("ActionPanel：打开搜索")},
        {"quicker_disable",QStringLiteral("ActionPanel：禁用 ActionPanel")},
        {"quicker_run_last_action",QStringLiteral("ActionPanel：运行最后使用的动作")},
        {"toggle_lock_panel",QStringLiteral("ActionPanel：锁定/解锁动作页自动切换")},
        {"windows_volume_up",QStringLiteral("媒体：音量+")},
        {"windows_volume_down",QStringLiteral("媒体：音量-")},
        {"windows_volume_mute",QStringLiteral("媒体：静音")},
        {"windows_media_next_track",QStringLiteral("媒体：下一首")},
        {"windows_media_prev_track",QStringLiteral("媒体：上一首")},
        {"windows_media_stop",QStringLiteral("媒体：停止")},
        {"windows_media_play_pause",QStringLiteral("媒体：播放/暂停")},
        {"windows_browser_back",QStringLiteral("浏览：后退")},
        {"windows_browser_forward",QStringLiteral("浏览：前进")},
        {"windows_browser_refresh",QStringLiteral("浏览：刷新")},
        {"windows_ime_zh",QStringLiteral("输入法：中文")},
        {"windows_ime_en",QStringLiteral("输入法：英文")},
        {"windows_ime_toggle",QStringLiteral("输入法：切换中英文")},
        {"windows_window_close_window",QStringLiteral("窗口：关闭窗口")},
        {"windows_window_close_tab",QStringLiteral("窗口：关闭标签/文档（Ctrl+W）")},
        {"windows_window_min",QStringLiteral("窗口：最小化")},
        {"windows_window_max",QStringLiteral("窗口：最大化")},
        {"windows_window_max_restore",QStringLiteral("窗口：最大化/还原")},
        {"windows_alpha_down",QStringLiteral("窗口：透明度+")},
        {"windows_alpha_up",QStringLiteral("窗口：透明度-")},
        {"windows_window_keep_top",QStringLiteral("窗口：置顶/取消置顶前台窗口")},
        {"windows_window_move_bottom",QStringLiteral("窗口：置底窗口")},
        {"monitor_brightness_increase",QStringLiteral("显示器：亮度+")},
        {"monitor_brightness_decrease",QStringLiteral("显示器：亮度-")},
        {"run_selected_text",QStringLiteral("运行选中文字")},
        {"search_selected_text",QStringLiteral("在线搜索选中文字")},
        {"operation_copy",QStringLiteral("复制")},
        {"operation_paste",QStringLiteral("粘贴")},
        {"operation_copy_or_paste",QStringLiteral("复制或粘贴（显示提示）")},
        {"operation_copy_or_paste_no_hint",QStringLiteral("复制或粘贴（不显示提示）")},
        {"operation_show_context_menu",QStringLiteral("显示剪贴板上下文菜单")},
        {"operation_copy_and_show_contextmenu",QStringLiteral("复制并显示剪贴板上下文菜单")}
    };
}

bool quickOperationSupportsParameters(const QString& operation)
{
    return operation=="quicker_show_main_win" || operation=="showCircleMenu" || operation=="quicker_show_search";
}

QString quickActionLabel(const QuickAction& action, const Document& document)
{
    if (action.type == QuickActionType::Action) {
        if (const auto* target = findAction(document, action.content)) return target->title;
    }
    if (action.type == QuickActionType::Operation) {
        for (const auto& entry : quickOperations()) if (entry.first == action.content) return entry.second;
    }
    if (action.type == QuickActionType::None || action.type == QuickActionType::InheritGlobal)
        return quickActionTypeLabel(action.type);
    return action.content.isEmpty() ? quickActionTypeLabel(action.type) : action.content.section('\n',0,0).left(60);
}

QString validateQuickAction(const QuickAction& action, const QSet<QString>& actionIds)
{
    if (!quickActionTypes().contains(action.type)) return QStringLiteral("快速操作类型无效。");
    if (action.content.size() > 1048576 || action.parameters.size() > 65536) return QStringLiteral("快速操作内容过长。");
    if (action.type == QuickActionType::Action && !actionIds.contains(action.content)) return QStringLiteral("快速操作引用的动作不存在。");
    if (action.type == QuickActionType::Operation) {
        bool found = false;
        for (const auto& entry : quickOperations()) found = found || entry.first == action.content;
        if (!found) return QStringLiteral("常用功能名称无效。");
    }
    if (action.type == QuickActionType::RunOrOpen && action.content.trimmed().isEmpty()) return QStringLiteral("打开或运行的目标为空。");
    QVector<InputCommand> commands;
    QString error;
    if (action.type == QuickActionType::Keystroke) compileKeystroke(action.content,commands,error);
    if (action.type == QuickActionType::InputRecord) compileInputRecord(action.content, commands, error);
    // FILE and dynamic placeholders are expanded immediately before execution.
    const bool dynamic = action.content.startsWith("FILE:",Qt::CaseInsensitive)
        || action.content.contains("{cliptext}") || action.content.contains("{selection}") || action.content.contains("{0:");
    if (!dynamic && action.type == QuickActionType::SendKeys) compileSendKeys(action.content,commands,error);
    if (!dynamic && action.type == QuickActionType::InputScript) compileInputScript(action.content,commands,error);
    return error;
}

QJsonObject serializeQuickAction(const QuickAction& action)
{
    return {{"type",quickActionTypeKey(action.type)},{"content",action.content},{"parameters",action.parameters}};
}

bool deserializeQuickAction(const QJsonValue& value, const QSet<QString>& actionIds, QuickAction& action, QString& error)
{
    if (!value.isObject()) { error=QStringLiteral("快速操作必须是对象。"); return false; }
    const auto object=value.toObject();
    if (!object.value("type").isString() || !object.value("content").isString() || !object.value("parameters").isString()) {
        error=QStringLiteral("快速操作字段格式无效。"); return false;
    }
    for (const auto type : quickActionTypes()) {
        if (object.value("type").toString() != quickActionTypeKey(type)) continue;
        QuickAction next{type,object.value("content").toString(),object.value("parameters").toString()};
        error=validateQuickAction(next,actionIds);
        if (!error.isEmpty()) return false;
        action=next; return true;
    }
    error=QStringLiteral("快速操作类型无效。"); return false;
}

bool readQuickText(const QString& source, QString& result, QString& error)
{
    QString text=source;
    if (text.startsWith("FILE:",Qt::CaseInsensitive)) {
        QFile file(text.mid(5).trimmed());
        if (!file.open(QIODevice::ReadOnly)) { error=file.errorString(); return false; }
        if (file.size()>16777216) { error=QStringLiteral("快速操作文本文件超过 16 MiB。"); return false; }
        const auto bytes=file.readAll();
        if(file.error()!=QFileDevice::NoError){error=file.errorString();return false;}
        QStringDecoder decoder(QStringConverter::encodingForData(bytes).value_or(QStringConverter::Utf8));
        text=decoder.decode(bytes);
        if(decoder.hasError()){error=QStringLiteral("文本文件编码无效，请使用 UTF-8 或带 BOM 的 UTF-16。");return false;}
    }
    result=text;error.clear();return true;
}

bool expandQuickText(const QString& source, const QString& clipboard, const QString& selection,
                     const QDateTime& now, QString& result, QString& error)
{
    const auto& text=source;
    static const QRegularExpression placeholders(QStringLiteral(R"(\{cliptext\}|\{selection\}|\{0:([^{}]*)\})"));
    QString expanded;
    qsizetype offset=0;
    auto matches=placeholders.globalMatch(text);
    while(matches.hasNext()) {
        const auto match=matches.next();
        expanded+=text.mid(offset,match.capturedStart()-offset);
        if(match.captured()=="{cliptext}") expanded+=clipboard;
        else if(match.captured()=="{selection}") expanded+=selection;
        else {
            const auto formatted=formatDateTimeText(now,match.captured(1),{},error);
            if(!error.isEmpty())return false;
            expanded+=formatted;
        }
        offset=match.capturedEnd();
    }
    expanded+=text.mid(offset);result=expanded;error.clear();return true;
}
}
