#include "model.h"
#include "quickcapture.h"
#include "circlemodel.h"
#include "gesturemodel.h"
#include "hotkey.h"
#include "launchactivation.h"
#include "urlbrowser.h"
#include <QColor>
#include <QKeySequence>
#include "platform.h"
#include "datamodules.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>
#include <QRegularExpression>
#include <algorithm>
#include <functional>
#include <utility>
#include <cmath>

namespace ap {

QString panelTriggerKeyName(int key)
{
    if((key>=Qt::Key_A && key<=Qt::Key_Z) || (key>=Qt::Key_0 && key<=Qt::Key_9)
        || (key>=Qt::Key_F1 && key<=Qt::Key_F24) || key==Qt::Key_Space
        || key==Qt::Key_Backspace || key==Qt::Key_Delete || key==Qt::Key_Insert
        || key==Qt::Key_Home || key==Qt::Key_End || key==Qt::Key_PageUp || key==Qt::Key_PageDown
        || (key>0 && key<128 && QStringLiteral("-=[]\\;',./\x60").contains(QChar(key))))
        return QKeySequence(key).toString(QKeySequence::PortableText);
    return {};
}

QStringList defaultPanelTriggerKeys()
{
    QStringList keys;
    for(auto key:QStringLiteral("1234567890-=ABCDEFGHIJKLMNOP"))
        keys.append(QString(key));
    return keys;
}

QStringList triggerProcessNames(const QString& text)
{
    static const QRegularExpression separator(QStringLiteral("[;,；，\\r\\n]+"));
    QStringList names;
    for(auto part:text.split(separator,Qt::SkipEmptyParts)){
        auto name=QFileInfo(QDir::fromNativeSeparators(part.trimmed())).fileName().trimmed().toCaseFolded();
        if(name.endsWith(".exe"))name.chop(4);
        if(!name.isEmpty() && name!="." && name!=".." && !names.contains(name))names.append(name);
    }
    return names;
}

bool triggerBlocked(const PanelSettings& settings,const QString& process,bool fullscreen,bool extended)
{
    if(extended && !settings.blockExtendedHotkeys)return false;
    if(settings.blockedApplications.isEmpty() && !(settings.blockFullscreen && fullscreen))return false;
    auto name=process.trimmed().toCaseFolded();
    if(name.endsWith(".exe"))name.chop(4);
    if(!name.isEmpty() && triggerProcessNames(settings.blockedApplications).contains(name))return true;
    return settings.blockFullscreen && fullscreen && !triggerProcessNames(settings.fullscreenExceptions).contains(name);
}

QString normalizeLeftButtonAssistKey(const QString& key)
{
    const auto value = key.trimmed();
    if (value.compare(QStringLiteral("Escape"), Qt::CaseInsensitive) == 0) return QStringLiteral("Esc");
    for (const auto* name : {"RightButton", "X1", "X2", "CapsLock", "Space", "Tab", "Enter", "Esc"})
        if (value.compare(QLatin1String(name), Qt::CaseInsensitive) == 0) return QLatin1String(name);
    for (unsigned int candidate = 8; candidate < 255; ++candidate) {
        const auto name = circleVirtualKeyName(candidate);
        if (!name.isEmpty() && name.compare(value, Qt::CaseInsensitive) == 0) return name;
    }
    return {};
}

QVector<LeftButtonAssistRule> defaultLeftButtonAssistRules()
{
    QVector<LeftButtonAssistRule> rules;
    for (const auto* key : {"C", "X", "V", "A", "S", "D", "R", "B", "Z", "I", "U", "CapsLock", "RightButton", "X1", "X2"}) {
        LeftButtonAssistRule rule;
        rule.key = QLatin1String(key);
        rule.id = QStringLiteral("default-") + rule.key;
        rule.pressAction = {QuickActionType::Keystroke, QStringLiteral("Ctrl+") + rule.key, {}};
        if (rule.key == "S") rule.pressAction = {QuickActionType::Operation, "search_selected_text", {}};
        else if (rule.key == "R") rule.pressAction = {QuickActionType::Operation, "run_selected_text", {}};
        else if (rule.key == "D") rule.pressAction = {QuickActionType::Keystroke, QStringLiteral("Delete"), {}};
        else if (rule.key == "CapsLock") rule.pressAction.content = QStringLiteral("Enter");
        else if (rule.key == "RightButton") rule.pressAction = {QuickActionType::Operation, "operation_copy_or_paste", {}};
        else if (rule.key == "X1" || rule.key == "X2") rule.pressAction = {QuickActionType::Keystroke, QStringLiteral("Ctrl+V"), {}};
        rules.append(rule);
    }
    return rules;
}

QJsonArray serializeLeftButtonAssistRules(const QVector<LeftButtonAssistRule>& rules)
{
    QJsonArray array;
    for (const auto& rule : rules) {
        array.append(QJsonObject{
            {"id", rule.id}, {"key", rule.key},
            {"pressAction", serializeQuickAction(rule.pressAction)},
            {"longPressAction", serializeQuickAction(rule.longPressAction)},
            {"longPressMs", rule.longPressMs}, {"processFilter", rule.processFilter},
            {"preserveOriginal", rule.preserveOriginal}, {"enabled", rule.enabled}});
    }
    return array;
}

bool deserializeLeftButtonAssistRules(const QJsonValue& value, const QSet<QString>& actionIds,
                                      QVector<LeftButtonAssistRule>& rules, QString& error)
{
    if (!value.isArray() || value.toArray().size() > 128) {
        error = QStringLiteral("左键辅助规则格式无效或数量超过 128。");
        return false;
    }
    QVector<LeftButtonAssistRule> next;
    QSet<QString> ruleIds;
    QSet<QString> ruleKeys;
    for (const auto& entry : value.toArray()) {
        if (!entry.isObject()) {
            error = QStringLiteral("左键辅助规则必须是对象。");
            return false;
        }
        const auto object = entry.toObject();
        LeftButtonAssistRule rule;
        if (!object.value("id").isString() || !object.value("key").isString()) {
            error = QStringLiteral("左键辅助规则缺少文本 ID 或按键。");
            return false;
        }
        rule.id = object.value("id").toString();
        rule.key = normalizeLeftButtonAssistKey(object.value("key").toString());
        if (object.contains("processFilter") && !object.value("processFilter").isString()) {
            error = QStringLiteral("左键辅助进程列表必须是字符串。");
            return false;
        }
        rule.processFilter = object.value("processFilter").toString().trimmed();
        for (const auto* field : {"enabled", "preserveOriginal"}) {
            if (object.contains(field) && !object.value(field).isBool()) {
                error = QStringLiteral("左键辅助规则开关必须是布尔值。");
                return false;
            }
        }
        rule.enabled = object.value("enabled").toBool(true);
        rule.preserveOriginal = object.value("preserveOriginal").toBool(false);
        if (object.contains("longPressMs")) {
            const auto number = object.value("longPressMs").toDouble(-1);
            if (!object.value("longPressMs").isDouble() || number != std::floor(number)
                || number < 100 || number > 5000) {
                error = QStringLiteral("左键辅助长按时间必须是 100–5000 毫秒的整数。");
                return false;
            }
            rule.longPressMs = static_cast<int>(number);
        }
        if (rule.id.isEmpty() || rule.id.size() > 128 || ruleIds.contains(rule.id)
            || rule.key.isEmpty() || rule.processFilter.size() > 4096) {
            error = QStringLiteral("左键辅助规则的 ID、按键或进程列表无效。");
            return false;
        }
        if (object.contains("pressAction")
            && !deserializeQuickAction(object.value("pressAction"), actionIds, rule.pressAction, error)) return false;
        if (object.contains("longPressAction")
            && !deserializeQuickAction(object.value("longPressAction"), actionIds, rule.longPressAction, error)) return false;
        if ((rule.key == "RightButton" || rule.key == "X1" || rule.key == "X2")
            && rule.longPressAction.type != QuickActionType::None) {
            error = QStringLiteral("左键辅助长按操作仅支持键盘按键。");
            return false;
        }
        if (rule.pressAction.type == QuickActionType::InheritGlobal
            || rule.longPressAction.type == QuickActionType::InheritGlobal) {
            error = QStringLiteral("左键辅助规则通过进程范围继承全局，请选择具体操作或无。");
            return false;
        }
        const auto ruleKey = rule.key + QLatin1Char('\n') + rule.processFilter.toCaseFolded();
        if (ruleKeys.contains(ruleKey)) {
            error = QStringLiteral("左键辅助按键和进程范围重复。");
            return false;
        }
        ruleKeys.insert(ruleKey);
        ruleIds.insert(rule.id);
        next.append(rule);
    }
    rules = next;
    error.clear();
    return true;
}

bool Step::operator==(const Step& other) const
{
    return type==other.type&&value==other.value&&arguments==other.arguments&&workingDirectory==other.workingDirectory
        &&output==other.output&&secondaryOutput==other.secondaryOutput&&enabled==other.enabled&&children==other.children&&otherwise==other.otherwise
        &&inputs==other.inputs&&outputs==other.outputs&&parameters==other.parameters&&postDelayMs==other.postDelayMs;
}

const QVector<StepType>& stepTypes()
{
    static const QVector<StepType> types{StepType::OpenProgram, StepType::OpenFolder,
        StepType::OpenUrl, StepType::CopyText, StepType::PasteText, StepType::Wait,
        StepType::OpenFile, StepType::SendKeys, StepType::RunScript, StepType::LoadPage,
        StepType::Assign, StepType::If, StepType::IfOnly, StepType::Repeat, StepType::Each, StepType::Break, StepType::Continue,
        StepType::Return, StepType::RunAction, StepType::Group, StepType::Comment, StepType::CallSubprogram, StepType::GetClipboard,
        StepType::GetClipboardText, StepType::GetClipboardImage, StepType::GetClipboardFiles, StepType::GetSelectedFiles,
        StepType::SplitText, StepType::JoinList, StepType::ReplaceText, StepType::ProcessText, StepType::ListOperation,
        StepType::DictionaryOperation, StepType::ReadTextFile, StepType::WriteTextFile,StepType::GetDateTime,StepType::StateStorage,
        StepType::ScreenCapture, StepType::RecordInput, StepType::PlayInput, StepType::CheckPathExists,
        StepType::CheckProcessExists, StepType::GetActiveProcessInfo, StepType::GetExplorerPath, StepType::GetWindowTitle,
        StepType::WriteClipboard, StepType::FileToClipboard, StepType::ReadFile, StepType::GetImageInfo, StepType::WriteImageFile, StepType::ImageBase64, StepType::ImageProcess,
        StepType::TempPath, StepType::PathInfo, StepType::BuildPath, StepType::SystemPath, StepType::GenerateGuid, StepType::RandomValue,
        StepType::NumberCompare, StepType::NumberConvert, StepType::ColorOperation,
        StepType::FileOperation, StepType::WindowOperation, StepType::SystemInfo, StepType::ClipboardWait,
        StepType::HttpRequest, StepType::FileTransfer, StepType::WebSocketClient, StepType::SendEmail,
        StepType::QrCode, StepType::OcrRecognize, StepType::ScreenFind,
        StepType::ScriptExecute, StepType::BrowserControl, StepType::OfficeAutomation,
        StepType::UiAutomation, StepType::ZipArchive, StepType::SelectFileInExplorer, StepType::SelectFile, StepType::SelectFolder, StepType::CustomForm, StepType::SearchControl};
    return types;
}

QString stepTypeKey(StepType type)
{
    switch (type) {
    case StepType::StateStorage:return "stateStorage";
    case StepType::ScreenCapture:return "screenCapture";
    case StepType::RecordInput:return "recordInput";
    case StepType::PlayInput:return "playInput";
    case StepType::CheckPathExists:return "checkPathExists";
    case StepType::CheckProcessExists:return "checkProcessExists";
    case StepType::GetActiveProcessInfo:return "getActiveProcessInfo";
    case StepType::GetExplorerPath:return "getExplorerPath";
    case StepType::GetWindowTitle:return "getWindowTitle";
    case StepType::GetDateTime:return "getDateTime";
    case StepType::SplitText:return "splitText";
    case StepType::JoinList:return "joinList";
    case StepType::ReplaceText:return "replaceText";
    case StepType::ProcessText:return "processText";
    case StepType::ListOperation:return "listOperation";
    case StepType::DictionaryOperation:return "dictionaryOperation";
    case StepType::ReadTextFile:return "readTextFile";
    case StepType::WriteTextFile:return "writeTextFile";
    case StepType::WriteClipboard:return "writeClipboard";
    case StepType::FileToClipboard:return "fileToClipboard";
    case StepType::ReadFile:return "readFile";
    case StepType::GetImageInfo:return "getImageInfo";
    case StepType::WriteImageFile:return "writeImageFile";
    case StepType::ImageBase64:return "imageBase64";
    case StepType::ImageProcess:return "imageProcess";
    case StepType::TempPath:return "tempPath";
    case StepType::PathInfo:return "pathInfo";
    case StepType::BuildPath:return "buildPath";
    case StepType::SystemPath:return "systemPath";
    case StepType::GenerateGuid:return "generateGuid";
    case StepType::RandomValue:return "randomValue";
    case StepType::NumberCompare:return "numberCompare";
    case StepType::NumberConvert:return "numberConvert";
    case StepType::ColorOperation:return "colorOperation";
    case StepType::FileOperation:return "fileOperation";
    case StepType::WindowOperation:return "windowOperation";
    case StepType::SystemInfo:return "systemInfo";
    case StepType::ClipboardWait:return "clipboardWait";
    case StepType::HttpRequest:return "httpRequest";
    case StepType::FileTransfer:return "fileTransfer";
    case StepType::WebSocketClient:return "webSocketClient";
    case StepType::SendEmail:return "sendEmail";
    case StepType::QrCode:return "qrCode";
    case StepType::OcrRecognize:return "ocrRecognize";
    case StepType::ScreenFind:return "screenFind";
    case StepType::ScriptExecute:return "scriptExecute";
    case StepType::BrowserControl:return "browserControl";
    case StepType::OfficeAutomation:return "officeAutomation";
    case StepType::UiAutomation:return "uiAutomation";
    case StepType::ZipArchive:return "zipArchive";
    case StepType::SelectFileInExplorer:return "selectFileInExplorer";
    case StepType::SelectFile:return "selectFile";
    case StepType::SelectFolder:return "selectFolder";
    case StepType::SearchControl:return "searchControl";
    case StepType::CustomForm:return "customForm";
    case StepType::OpenProgram: return QStringLiteral("openProgram");
    case StepType::OpenFolder: return QStringLiteral("openFolder");
    case StepType::OpenUrl: return QStringLiteral("openUrl");
    case StepType::CopyText: return QStringLiteral("copyText");
    case StepType::PasteText: return QStringLiteral("pasteText");
    case StepType::Wait: return QStringLiteral("wait");
    case StepType::OpenFile: return QStringLiteral("openFile");
    case StepType::SendKeys: return QStringLiteral("sendKeys");
    case StepType::RunScript: return QStringLiteral("runScript");
    case StepType::LoadPage: return QStringLiteral("loadPage");
    case StepType::Assign: return QStringLiteral("assign");
    case StepType::If: return QStringLiteral("if");
    case StepType::IfOnly: return QStringLiteral("ifOnly");
    case StepType::Repeat: return QStringLiteral("repeat");
    case StepType::Each: return QStringLiteral("each");
    case StepType::Break: return QStringLiteral("break");
    case StepType::Continue: return QStringLiteral("continue");
    case StepType::Return: return QStringLiteral("return");
    case StepType::Group: return QStringLiteral("group");
    case StepType::Comment: return QStringLiteral("comment");
    case StepType::CallSubprogram: return QStringLiteral("callSubprogram");
    case StepType::RunAction: return QStringLiteral("runAction");
    case StepType::GetClipboard: return QStringLiteral("getClipboard");
    case StepType::GetClipboardText: return QStringLiteral("getClipboardText");
    case StepType::GetClipboardImage: return QStringLiteral("getClipboardImage");
    case StepType::GetClipboardFiles: return QStringLiteral("getClipboardFiles");
    case StepType::GetSelectedFiles: return QStringLiteral("getSelectedFiles");
    }
    return {};
}

bool stepTypeFromKey(const QString& key,StepType& type)
{
    for(const auto candidate:stepTypes())if(stepTypeKey(candidate)==key){type=candidate;return true;}
    if(key==QStringLiteral("imgToBase64")){type=StepType::ImageBase64;return true;}
    return false;
}

QString stepTypeLabel(StepType type)
{
    switch (type) {
    case StepType::StateStorage:return QStringLiteral("状态存取");
    case StepType::ScreenCapture:return QStringLiteral("屏幕截图");
    case StepType::RecordInput:return QStringLiteral("录制键鼠操作");
    case StepType::PlayInput:return QStringLiteral("重放键鼠操作");
    case StepType::CheckPathExists:return QStringLiteral("检查路径/获取文件信息");
    case StepType::CheckProcessExists:return QStringLiteral("检查进程是否存在");
    case StepType::GetActiveProcessInfo:return QStringLiteral("获取前台进程信息");
    case StepType::GetExplorerPath:return QStringLiteral("获取资源管理器路径");
    case StepType::GetWindowTitle:return QStringLiteral("获取窗口信息/查找窗口");
    case StepType::GetDateTime:return QStringLiteral("获取日期时间");
    case StepType::SplitText:return QStringLiteral("拆分文本为列表");
    case StepType::JoinList:return QStringLiteral("列表合并成文本");
    case StepType::ReplaceText:return QStringLiteral("替换文本");
    case StepType::ProcessText:return QStringLiteral("文本处理");
    case StepType::ListOperation:return QStringLiteral("列表操作");
    case StepType::DictionaryOperation:return QStringLiteral("词典操作");
    case StepType::ReadTextFile:return QStringLiteral("读取文本文件");
    case StepType::WriteTextFile:return QStringLiteral("写入文本文件");
    case StepType::WriteClipboard:return QStringLiteral("写入剪贴板");
    case StepType::FileToClipboard:return QStringLiteral("文件放入剪贴板");
    case StepType::ReadFile:return QStringLiteral("读取文件");
    case StepType::GetImageInfo:return QStringLiteral("获取图片信息");
    case StepType::WriteImageFile:return QStringLiteral("写入图片文件");
    case StepType::ImageBase64:return QStringLiteral("图片/Base64 转换");
    case StepType::ImageProcess:return QStringLiteral("图片处理");
    case StepType::TempPath:return QStringLiteral("临时文件路径/目录");
    case StepType::PathInfo:return QStringLiteral("路径信息提取");
    case StepType::BuildPath:return QStringLiteral("路径生成与组合");
    case StepType::SystemPath:return QStringLiteral("获取系统路径");
    case StepType::GenerateGuid:return QStringLiteral("生成 GUID");
    case StepType::RandomValue:return QStringLiteral("随机数/随机值");
    case StepType::NumberCompare:return QStringLiteral("数字比较与范围判断");
    case StepType::NumberConvert:return QStringLiteral("数字转换与格式化");
    case StepType::ColorOperation:return QStringLiteral("颜色计算与转换");
    case StepType::FileOperation:return QStringLiteral("文件与目录操作");
    case StepType::WindowOperation:return QStringLiteral("窗口操作与消息");
    case StepType::SystemInfo:return QStringLiteral("系统信息与控制");
    case StepType::ClipboardWait:return QStringLiteral("等待剪贴板变化/内容检测");
    case StepType::HttpRequest:return QStringLiteral("HTTP 请求");
    case StepType::FileTransfer:return QStringLiteral("文件下载与上传");
    case StepType::WebSocketClient:return QStringLiteral("WebSocket 通信");
    case StepType::SendEmail:return QStringLiteral("发送 SMTP 邮件");
    case StepType::QrCode:return QStringLiteral("二维码生成与识别");
    case StepType::OcrRecognize:return QStringLiteral("OCR 文字识别");
    case StepType::ScreenFind:return QStringLiteral("屏幕找色/找图/找字");
    case StepType::ScriptExecute:return QStringLiteral("多语言脚本与 C# 执行");
    case StepType::BrowserControl:return QStringLiteral("浏览器控制 (CDP)");
    case StepType::OfficeAutomation:return QStringLiteral("表格与 Office/COM 自动化");
    case StepType::UiAutomation:return QStringLiteral("界面控件自动化 (UI Automation)");
    case StepType::ZipArchive:return QStringLiteral("Zip 压缩打包");
    case StepType::SelectFileInExplorer:return QStringLiteral("在资源管理器中定位文件");
    case StepType::SelectFile:return QStringLiteral("选择文件");
    case StepType::SelectFolder:return QStringLiteral("选择文件夹");
    case StepType::SearchControl:return QStringLiteral("ActionPanel 操作");
    case StepType::CustomForm:return QStringLiteral("自定义交互表单");
    case StepType::OpenProgram: return QStringLiteral("启动程序");
    case StepType::OpenFolder: return QStringLiteral("打开文件夹");
    case StepType::OpenUrl: return QStringLiteral("打开网页");
    case StepType::CopyText: return QStringLiteral("复制文本");
    case StepType::PasteText: return QStringLiteral("发送文本");
    case StepType::Wait: return QStringLiteral("等待");
    case StepType::OpenFile: return QStringLiteral("打开文件");
    case StepType::SendKeys: return QStringLiteral("模拟按键");
    case StepType::RunScript: return QStringLiteral("执行脚本");
    case StepType::LoadPage: return QStringLiteral("加载动作页");
    case StepType::Assign: return QStringLiteral("赋值");
    case StepType::If: return QStringLiteral("如果/否则");
    case StepType::IfOnly: return QStringLiteral("如果");
    case StepType::Repeat: return QStringLiteral("重复");
    case StepType::Each: return QStringLiteral("每个");
    case StepType::Break: return QStringLiteral("跳出循环");
    case StepType::Continue: return QStringLiteral("跳过后续步骤");
    case StepType::Return: return QStringLiteral("停止(return)");
    case StepType::Group: return QStringLiteral("步骤组");
    case StepType::Comment: return QStringLiteral("注释");
    case StepType::CallSubprogram: return QStringLiteral("运行子程序");
    case StepType::RunAction: return QStringLiteral("运行或停止动作");
    case StepType::GetClipboard: return QStringLiteral("获取剪贴板文本");
    case StepType::GetClipboardText: return QStringLiteral("获取剪贴板文本");
    case StepType::GetClipboardImage: return QStringLiteral("获取剪贴板图片");
    case StepType::GetClipboardFiles: return QStringLiteral("获取剪贴板文件列表");
    case StepType::GetSelectedFiles: return QStringLiteral("获取选中的文件(夹)");
    }
    return {};
}

bool isContainer(StepType type) { return isConditional(type) || type==StepType::Repeat || type==StepType::Each || type==StepType::Group; }
QString stepTypeCategory(StepType type)
{
    if(type==StepType::HttpRequest||type==StepType::FileTransfer||type==StepType::WebSocketClient||type==StepType::SendEmail
        ||type==StepType::ScriptExecute||type==StepType::BrowserControl||type==StepType::OfficeAutomation)
        return QStringLiteral("网络与服务");
    if(type==StepType::ScreenCapture||type==StepType::GetImageInfo||type==StepType::WriteImageFile||type==StepType::ImageBase64||type==StepType::ImageProcess
        ||type==StepType::QrCode||type==StepType::OcrRecognize||type==StepType::ScreenFind)return QStringLiteral("图片与系统");
    if(type==StepType::RecordInput||type==StepType::PlayInput||type==StepType::UiAutomation)return QStringLiteral("输入与自动化");
    if(type==StepType::ZipArchive||type==StepType::SelectFileInExplorer||type==StepType::SelectFile||type==StepType::SelectFolder)return QStringLiteral("文件操作");
    if(type==StepType::SearchControl||type==StepType::CustomForm)return QStringLiteral("常用模块");
    if(type==StepType::CheckPathExists||type==StepType::CheckProcessExists||type==StepType::GetActiveProcessInfo||type==StepType::GetExplorerPath||type==StepType::GetWindowTitle
        ||type==StepType::WindowOperation||type==StepType::SystemInfo)
        return QStringLiteral("图片与系统");
    if(type==StepType::ReadTextFile||type==StepType::WriteTextFile||type==StepType::ReadFile||type==StepType::FileToClipboard||type==StepType::StateStorage
        ||type==StepType::TempPath||type==StepType::PathInfo||type==StepType::BuildPath||type==StepType::SystemPath||type==StepType::FileOperation)return QStringLiteral("文件操作");
    if(type==StepType::ListOperation||type==StepType::DictionaryOperation||type==StepType::GetDateTime
        ||type==StepType::GenerateGuid||type==StepType::RandomValue||type==StepType::NumberCompare
        ||type==StepType::NumberConvert||type==StepType::ColorOperation)return QStringLiteral("计算与变量");
    if(type==StepType::RunAction)return QStringLiteral("程序流控制");
    if(isDataModule(type))return QStringLiteral("文本与剪贴板");
    if(isContainer(type)||type==StepType::Break||type==StepType::Continue||type==StepType::Return||type==StepType::CallSubprogram)return QStringLiteral("程序流控制");
    if(type==StepType::Assign)return QStringLiteral("计算与变量");
    if(type==StepType::CopyText||type==StepType::PasteText||type==StepType::GetClipboard||type==StepType::GetClipboardText||type==StepType::GetClipboardImage||type==StepType::GetClipboardFiles||type==StepType::GetSelectedFiles||type==StepType::WriteClipboard)
        return QStringLiteral("文本与剪贴板");
    return QStringLiteral("常用模块");
}
const QVector<VariableType>& variableTypes()
{
    static const QVector<VariableType> types{VariableType::Text,VariableType::Number,VariableType::Integer,VariableType::Boolean,VariableType::List,VariableType::Dictionary,VariableType::Object,VariableType::DateTime};return types;
}
QString variableTypeKey(VariableType type)
{
    static const QStringList keys{"text","number","integer","boolean","list","dictionary","object","datetime"};
    const int index=static_cast<int>(type);return index>=0 && index<keys.size()?keys[index]:QString();
}
QString variableTypeLabel(VariableType type)
{
    static const QStringList labels{QStringLiteral("文本"),QStringLiteral("数字"),QStringLiteral("整数"),QStringLiteral("布尔"),QStringLiteral("列表"),QStringLiteral("词典"),QStringLiteral("对象"),QStringLiteral("日期时间")};
    const int index=static_cast<int>(type);return index>=0 && index<labels.size()?labels[index]:QString();
}
bool validVariableName(const QString& name)
{
    static const QRegularExpression pattern(QStringLiteral("^[\\p{L}_][\\p{L}\\p{N}_]*$"));
    return name.size()<=80 && pattern.match(name).hasMatch();
}
namespace {
QJsonObject mappingJson(const QMap<QString,QString>& values)
{
    QJsonObject result;for(auto i=values.cbegin();i!=values.cend();++i)result.insert(i.key(),i.value());return result;
}
QJsonArray variablesJson(const QVector<Variable>& variables)
{
    QJsonArray result;for(const auto& v:variables)result.append(QJsonObject{{"name",v.name},{"type",variableTypeKey(v.type)},
        {"initial",v.initial},{"description",v.description},{"input",v.input},{"output",v.output},{"state",v.state}});return result;
}
bool parseVariables(const QJsonValue& value,QVector<Variable>& variables,QString& error)
{
    if(value.isUndefined())return true;
    if(!value.isArray()||value.toArray().size()>500){error=QStringLiteral("变量必须为数组，且不超过 500 个。");return false;}
    QSet<QString> names;
    for(const auto& entry:value.toArray()){
        const auto v=entry.toObject();Variable variable;variable.name=v.value("name").toString();
        if(!validVariableName(variable.name)||names.contains(variable.name)||!v.value("initial").isString()||!v.value("description").isString()){
            error=QStringLiteral("变量格式无效或名称重复。");return false;
        }
        for(const auto* flag:{"input","output","state"})if(v.contains(flag)&&!v.value(flag).isBool()){error=QStringLiteral("变量标记需为布尔值。");return false;}
        names.insert(variable.name);variable.initial=v.value("initial").toString();variable.description=v.value("description").toString();
        variable.input=v.value("input").toBool();variable.output=v.value("output").toBool();variable.state=v.value("state").toBool();
        bool found=false;for(auto type:variableTypes())if(variableTypeKey(type)==v.value("type").toString()){variable.type=type;found=true;break;}
        if(!found){error=QStringLiteral("未知变量类型。");return false;}variables.append(variable);
    }return true;
}
}
QJsonArray serializeSteps(const QVector<Step>& steps)
{
    QJsonArray result;
    for(const auto& step:steps)result.append(QJsonObject{{"type",stepTypeKey(step.type)},{"value",step.value},{"arguments",step.arguments},
        {"workingDirectory",step.workingDirectory},{"output",step.output},{"secondaryOutput",step.secondaryOutput},
        {"children",serializeSteps(step.children)},{"otherwise",serializeSteps(step.otherwise)},{"enabled",step.enabled},
        {"inputs",mappingJson(step.inputs)},{"outputs",mappingJson(step.outputs)},{"parameters",mappingJson(step.parameters)},{"postDelayMs",step.postDelayMs}});
    return result;
}
bool deserializeSteps(const QJsonArray& array,QVector<Step>& steps,QString& error)
{
    int count=0;
    std::function<bool(const QJsonArray&,QVector<Step>&,int)> parse=[&](const QJsonArray& input,QVector<Step>& target,int depth){
        if(depth>32){error=QStringLiteral("步骤嵌套超过 32 层。");return false;}
        for(const auto& value:input){
            if(++count>2000){error=QStringLiteral("步骤数量超过 2000。");return false;}
            if(!value.isObject()){error=QStringLiteral("步骤必须是对象。");return false;}
            const auto object=value.toObject();Step step;
            const bool found=stepTypeFromKey(object.value("type").toString(),step.type);
            if(!found){error=QStringLiteral("未知步骤类型：%1").arg(object.value("type").toString());return false;}
            for(const auto* key:{"value","arguments","workingDirectory"})if(!object.value(QLatin1String(key)).isString()){error=QStringLiteral("步骤参数必须为字符串。");return false;}
            for(const auto* key:{"output","secondaryOutput"})if(object.contains(QLatin1String(key)) && !object.value(QLatin1String(key)).isString()){error=QStringLiteral("输出变量必须为字符串。");return false;}
            step.value=object.value("value").toString();step.arguments=object.value("arguments").toString();step.workingDirectory=object.value("workingDirectory").toString();
            step.output=object.value("output").toString();step.secondaryOutput=object.value("secondaryOutput").toString();
            if(object.contains("enabled") && !object.value("enabled").isBool()){error=QStringLiteral("enabled 必须为布尔值。");return false;}
            step.enabled=object.value("enabled").toBool(true);
            if(object.contains("postDelayMs")){
                const auto delay=object.value("postDelayMs");const auto number=delay.toDouble(-1);
                if(!delay.isDouble()||!std::isfinite(number)||std::floor(number)!=number||number<0||number>60000){error=QStringLiteral("后续延迟应为 0–60000 毫秒的整数。");return false;}
                step.postDelayMs=static_cast<int>(number);
            }
            for(const auto* key:{"inputs","outputs","parameters"}){
                if(!object.contains(key))continue;
                if(!object.value(key).isObject()){error=QStringLiteral("子程序参数映射必须为对象。");return false;}
                const auto mappings=object.value(key).toObject();auto& targetMap=QString(key)=="inputs"?step.inputs:QString(key)=="outputs"?step.outputs:step.parameters;
                for(auto it=mappings.begin();it!=mappings.end();++it){
                    if(!validVariableName(it.key())||!it.value().isString()){error=QStringLiteral("子程序参数映射无效。");return false;}targetMap.insert(it.key(),it.value().toString());
                }
            }
            for(const auto* key:{"children","otherwise"})if(object.contains(QLatin1String(key)) && !object.value(QLatin1String(key)).isArray()){error=QStringLiteral("子步骤必须为数组。");return false;}
            if(!parse(object.value("children").toArray(),step.children,depth+1)||!parse(object.value("otherwise").toArray(),step.otherwise,depth+1))return false;
            if((!isContainer(step.type)&&!step.children.isEmpty()) || (step.type!=StepType::If&&!step.otherwise.isEmpty())){error=QStringLiteral("此模块不支持所保存的分支。");return false;}
            target.append(step);
        }return true;
    };
    QVector<Step> next;if(!parse(array,next,0))return false;steps=next;error.clear();return true;
}

QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

const Action* findAction(const Document& doc, const QString& id)
{
    for (const auto& action : doc.actions) if (action.id == id) return &action;
    return nullptr;
}
Page* findPage(Document& doc, const QString& id)
{
    for (auto& page : doc.pages) if (page.id == id) return &page;
    return nullptr;
}
const Page* findPage(const Document& doc, const QString& id)
{
    for (const auto& page : doc.pages) if (page.id == id) return &page;
    return nullptr;
}
QStringList availablePageIds(const Document& doc,const Profile& profile,const QString& hostName)
{
    QStringList result;
    const auto currentHost=hostName.trimmed();
    for(const auto& id:profile.pageIds)if(const auto* page=findPage(doc,id))
        if(page->hostName.trimmed().isEmpty()||(!currentHost.isEmpty()&&page->hostName.compare(currentHost,Qt::CaseInsensitive)==0))result.append(id);
    return result;
}
Profile* findProfile(Document& doc, const QString& id)
{
    for (auto& profile : doc.profiles) if (profile.id == id) return &profile;
    return nullptr;
}
const Profile* findProfile(const Document& doc, const QString& id)
{
    for (const auto& profile : doc.profiles) if (profile.id == id) return &profile;
    return nullptr;
}
QString profileForContext(const Document& doc,const QString& process,const QString& surface,const QString& browserUrl,const QString& hostName)
{
    const auto usable=[&hostName,&doc](const Profile& profile){return !availablePageIds(doc,profile,hostName).isEmpty();};
    if ((surface == "desktop" || surface == "taskbar")) {
        if (const auto* profile = findProfile(doc, surface); profile && usable(*profile)) return surface;
        return QStringLiteral("generic");
    }
    auto name = QFileInfo(process).fileName();
    if (name.endsWith(".exe", Qt::CaseInsensitive)) name.chop(4);
    const QString urlTrimmed = browserUrl.trimmed();
    // 1. Prefer URL-specific profile when browserUrl matches urlPattern (and process matches if specified)
    if (!urlTrimmed.isEmpty()) {
        for (const auto& profile : doc.profiles) {
            if (profile.id == "global" || profile.id == "generic" || profile.id == "desktop" || profile.id == "taskbar"
                || !usable(profile) || profile.urlPattern.trimmed().isEmpty())
                continue;
            bool procOk = profile.processes.trimmed().isEmpty();
            if (!procOk && !name.isEmpty()) {
                for (auto alias : profile.processes.split(';', Qt::SkipEmptyParts)) {
                    alias = alias.trimmed();
                    if (alias.endsWith(".exe", Qt::CaseInsensitive)) alias.chop(4);
                    if (alias.compare(name, Qt::CaseInsensitive) == 0) { procOk = true; break; }
                }
            }
            if (!procOk) continue;
            for (auto pat : profile.urlPattern.split(';', Qt::SkipEmptyParts)) {
                pat = pat.trimmed();
                if (!pat.isEmpty() && urlTrimmed.contains(pat, Qt::CaseInsensitive))
                    return profile.id;
            }
        }
    }
    // 2. Fall back to process-only profiles (skipping URL-restricted ones)
    if (!name.isEmpty()) for (const auto& profile : doc.profiles) {
        if (profile.id == "global" || profile.id == "generic" || profile.id == "desktop" || profile.id == "taskbar"
            || !usable(profile) || !profile.urlPattern.trimmed().isEmpty()) continue;
        for (auto alias : profile.processes.split(';', Qt::SkipEmptyParts)) {
            alias = alias.trimmed();
            if (alias.endsWith(".exe", Qt::CaseInsensitive)) alias.chop(4);
            if (alias.compare(name, Qt::CaseInsensitive) == 0) return profile.id;
        }
    }
    return QStringLiteral("generic");
}
void initializeLayout(Document& doc)
{
    if (!doc.profiles.isEmpty()) return;
    doc.profiles = {{"global", QStringLiteral("全局"), {}, {}, false},
        {"generic", QStringLiteral("通用"), {}, {}, false},
        {"desktop", QStringLiteral("桌面"), {}, {}, false},
        {"taskbar", QStringLiteral("任务栏"), {}, {}, false}};
    for (const auto& action : doc.actions) placeInGlobal(doc, action.id);
    for (const auto id : {QStringLiteral("global"), QStringLiteral("generic")}) {
        auto* profile = findProfile(doc, id);
        if (profile->pageIds.isEmpty()) {
            Page page{newId(), QStringLiteral("第 1 页")};
            profile->pageIds.append(page.id); doc.pages.append(page);
        }
    }
}
void placeInGlobal(Document& doc, const QString& id)
{
    auto* profile = findProfile(doc, "global");
    if (!profile) return;
    for (const auto& pageId : profile->pageIds) if (auto* page = findPage(doc, pageId)) {
        for (int i=0;i<GlobalSlots;++i) if (page->actionIds[i].isEmpty()) { page->actionIds[i] = id; return; }
    }
    Page page{newId(), QStringLiteral("第 %1 页").arg(profile->pageIds.size() + 1)};
    page.actionIds[0] = id; profile->pageIds.append(page.id); doc.pages.append(page);
}
QString resolveActionSelector(const Document& document,const QString& selector,QString& error)
{
    error.clear();
    if (selector.trimmed().isEmpty()) { error=QStringLiteral("动作标识不能为空。"); return {}; }
    if (const auto* action=findAction(document,selector)) return action->id;
    QString id;
    for (const auto& action:document.actions) if (action.title==selector) {
        if (!id.isEmpty()) { error=QStringLiteral("动作名称重复，请使用动作 ID：%1").arg(selector); return {}; }
        id=action.id;
    }
    if (id.isEmpty()) error=QStringLiteral("未找到动作：%1").arg(selector);
    return id;
}

bool validateSearchDefault(PanelSettings& panel, const Document& doc, QString& error)
{
    const auto& mode = panel.searchDefaultMode;
    const auto& pattern = panel.searchDefaultTemplate;
    if (mode!="command" && mode!="action" && mode!="none") {
        error=QStringLiteral("搜索默认处理方式无效。");
        return false;
    }
    if (pattern.size()>4096 || pattern.contains('\n') || pattern.contains('\r') || pattern.contains(QChar::Null) ||
        (mode=="command" && !pattern.contains("%s") && !pattern.contains("%[s]"))) {
        error=QStringLiteral("请填写包含 %s 或 %[s] 的单行命令模板，最多 4096 个字符。");
        return false;
    }
    if (mode=="action") {
        const auto id=resolveActionSelector(doc,panel.searchDefaultAction.trimmed(),error);
        if (id.isEmpty()) return false;
        panel.searchDefaultAction=id;
    } else panel.searchDefaultAction.clear();
    return true;
}

bool validSearchActionWord(const QString& word)
{
    if (word==">") return true;
    static const QRegularExpression syntax(QStringLiteral(R"(^[\p{L}\p{N}_-]{1,32}$)"));
    static const QSet<QString> reserved{"f","fd","fi","fw","fx","fpdf","ff","ffw","sz","w"};
    return syntax.match(word).hasMatch() && !word.contains('\n') && !reserved.contains(word.toCaseFolded());
}

void removePlacements(Document& doc, const QString& id)
{
    if (!id.isEmpty() && doc.panel.searchDefaultAction==id) {
        doc.panel.searchDefaultAction.clear();
        doc.panel.searchDefaultMode="none";
    }
    for (auto it=doc.panel.searchActionWords.begin();it!=doc.panel.searchActionWords.end();) {
        if (it.value()==id) it=doc.panel.searchActionWords.erase(it);
        else ++it;
    }
    for (auto& rule : doc.panel.leftButtonAssistRules) {
        if (rule.pressAction.type == QuickActionType::Action && rule.pressAction.content == id) rule.pressAction = {};
        if (rule.longPressAction.type == QuickActionType::Action && rule.longPressAction.content == id) rule.longPressAction = {};
    }
    for (auto& page : doc.pages) for (auto& slot : page.actionIds) if (slot == id) slot.clear();
    for (auto& profile : doc.profiles) for (auto& position : profile.circle.positions) {
        if (position.actionId == id) { position.actionId.clear(); position.parameters.clear(); }
        if(position.operation&&position.operation->type==QuickActionType::Action&&position.operation->content==id)position.operation.reset();
        position.rules.removeIf([&id](const CircleKeyRule& rule) {
            return rule.actionId == id || (rule.operation&&rule.operation->type==QuickActionType::Action&&rule.operation->content==id);
        });
    }
    for (auto& profile : doc.profiles) for (auto& binding : profile.gestures.bindings) {
        if (binding.direct.type == QuickActionType::Action && binding.direct.content == id) binding.direct = {};
        binding.rules.removeIf([&id](const CircleKeyRule& rule) {
            const auto operation = circleQuickAction(rule);
            return operation.type == QuickActionType::Action && operation.content == id;
        });
    }
}

Document starterDocument()
{
    Document doc;
    doc.actions = {
        {newId(), QStringLiteral("日报模板"), QStringLiteral("将日报模板粘贴到刚才的窗口"), QStringLiteral("✎"),
            {{StepType::CopyText, QStringLiteral("【今日完成】\n• \n\n【正在进行】\n• \n\n【需要协助】\n• "), {}, {}},
             {StepType::PasteText, {}, {}, {}}}},
        {newId(), QStringLiteral("记事本"), QStringLiteral("随手记录一个想法"), QStringLiteral("▤"),
            {{StepType::OpenProgram, QStringLiteral("notepad.exe"), {}, {}}}},
        {newId(), QStringLiteral("桌面文件夹"), QStringLiteral("在资源管理器中打开桌面"), QStringLiteral("▱"),
            {{StepType::OpenFolder, QStandardPaths::writableLocation(QStandardPaths::DesktopLocation), {}, {}}}},
        {newId(), QStringLiteral("开始工作"), QStringLiteral("打开桌面，等待片刻，再打开记事本"), QStringLiteral("✦"),
            {{StepType::OpenFolder, QStandardPaths::writableLocation(QStandardPaths::DesktopLocation), {}, {}},
             {StepType::Wait, QStringLiteral("350"), {}, {}},
             {StepType::OpenProgram, QStringLiteral("notepad.exe"), {}, {}}}},
        {newId(), QStringLiteral("Qt 文档"), QStringLiteral("在默认浏览器中查看 Qt 文档"), QStringLiteral("↗"),
            {{StepType::OpenUrl, QStringLiteral("https://doc.qt.io/qt-6/"), {}, {}}}},
        {newId(), QStringLiteral("复制回复"), QStringLiteral("把常用回复放入剪贴板"), QStringLiteral("❝"),
            {{StepType::CopyText, QStringLiteral("收到，我会整理后回复你。"), {}, {}}}}
    };
    initializeLayout(doc);
    return doc;
}

QString actionHotkeyKey(const QString& actionId, const QString& additionalId)
{
    if(additionalId.isEmpty())return actionId;
    return QStringLiteral("hotkey/")+QString::fromLatin1(actionId.toUtf8().toHex())+'/'+QString::fromLatin1(additionalId.toUtf8().toHex());
}

QMap<QString, ActionHotkeyTarget> actionHotkeyTargets(const Document& document)
{
    QMap<QString,ActionHotkeyTarget> result;
    for(const auto& action:document.actions){
        result.insert(action.id,{action.id,{}, {action.hotkey,action.hotkeyWhitelist,action.hotkeyBlacklist,action.hotkeyWaitForRelease,action.hotkeyParameters}});
        for(const auto& extra:action.additionalHotkeys)result.insert(actionHotkeyKey(action.id,extra.id),{action.id,extra.id,extra.binding});
    }
    return result;
}

QJsonArray serializeSubprograms(const QVector<Subprogram>& subprograms)
{
    QJsonArray result;for(const auto& sub:subprograms)result.append(QJsonObject{{"name",sub.name},
        {"steps",serializeSteps(sub.steps)},{"variables",variablesJson(sub.variables)}});return result;
}
bool deserializeSubprograms(const QJsonArray& array,QVector<Subprogram>& subprograms,QString& error)
{
    error.clear();if(array.size()>100){error=QStringLiteral("子程序数量超过 100。");return false;}
    QVector<Subprogram> next;QSet<QString> names;
    for(const auto& entry:array){
        const auto sub=entry.toObject();Subprogram program;program.name=sub.value("name").toString();
        if(!validVariableName(program.name)||names.contains(program.name)||!sub.value("steps").isArray()){
            error=QStringLiteral("子程序格式无效或名称重复。");return false;
        }
        names.insert(program.name);
        if(!deserializeSteps(sub.value("steps").toArray(),program.steps,error)||!parseVariables(sub.value("variables"),program.variables,error))return false;
        next.append(program);
    }
    subprograms=next;return true;
}
QJsonObject actionDefinition(const Action& action)
{
    return {{"format","ActionPanel.Definition.1"},{"variables",variablesJson(action.variables)},
            {"steps",serializeSteps(action.steps)},{"subprograms",serializeSubprograms(action.subprograms)}};
}

bool applyActionDefinition(Action& action,const QJsonObject& definition,QString& error)
{
    if(definition.value("format").toString()!="ActionPanel.Definition.1" ||
       !definition.value("steps").isArray() || !definition.value("variables").isArray() ||
       !definition.value("subprograms").isArray()){
        error=QStringLiteral("文件不是有效的 ActionPanel 动作定义。");
        return false;
    }
    Action next;
    if(!parseVariables(definition.value("variables"),next.variables,error) ||
       !deserializeSteps(definition.value("steps").toArray(),next.steps,error) ||
       !deserializeSubprograms(definition.value("subprograms").toArray(),next.subprograms,error))return false;
    action.steps=std::move(next.steps);
    action.variables=std::move(next.variables);
    action.subprograms=std::move(next.subprograms);
    error.clear();
    return true;
}

QJsonObject serialize(const Document& document)
{
    QJsonObject words;
    for (auto it=document.panel.searchActionWords.cbegin();it!=document.panel.searchActionWords.cend();++it)
        words.insert(it.key(),it.value());
    QJsonArray actions;
    for (const auto& action : document.actions) {
        const auto variables=variablesJson(action.variables);const auto subprograms=serializeSubprograms(action.subprograms);
        QJsonArray additionalHotkeys;
        for(const auto& extra:action.additionalHotkeys){const auto& binding=extra.binding;
            additionalHotkeys.append(QJsonObject{{"id",extra.id},{"combination",binding.combination},{"whitelist",binding.whitelist},{"blacklist",binding.blacklist},
                {"waitForRelease",binding.waitForRelease},{"parameters",binding.parameters}});}
        actions.append(QJsonObject{{"id",action.id},{"title",action.title},{"description",action.description},{"icon",action.icon},
            {"steps",serializeSteps(action.steps)},{"variables",variables},{"subprograms",subprograms},{"iconFile",action.iconFile},{"supportsRealtimeSearch",action.supportsRealtimeSearch},{"hotkey",action.hotkey},
            {"hotkeyWhitelist",action.hotkeyWhitelist},{"hotkeyBlacklist",action.hotkeyBlacklist},{"hotkeyWaitForRelease",action.hotkeyWaitForRelease},
            {"hotkeyParameters",action.hotkeyParameters},{"additionalHotkeys",additionalHotkeys},{"contextMenu",action.contextMenu}});
    }
    QJsonArray pages, profiles;
    for (const auto& page : document.pages) {
        QJsonArray cells;
        for (const auto& id : page.actionIds) cells.append(id);
        QJsonObject value{{"id",page.id},{"title",page.title},{"slots",cells}};
        if(!page.hostName.isEmpty())value.insert(QStringLiteral("hostName"),page.hostName);
        pages.append(value);
    }
    for (const auto& profile : document.profiles) {
        QJsonObject po{{"id", profile.id}, {"title", profile.title}, {"processes", profile.processes},
            {"pageIds", QJsonArray::fromStringList(profile.pageIds)}, {"returnToFirst", profile.returnToFirst},
            {"circle", serializeCircleLayout(profile.circle)}, {"gestures", serializeGestureLayout(profile.gestures)}};
        if (!profile.urlPattern.isEmpty()) po.insert(QStringLiteral("urlPattern"), profile.urlPattern);
        profiles.append(po);
    }
    return {{"version", 4}, {"hotkey", document.hotkey}, {"actions", actions}, {"pages", pages}, {"profiles", profiles},
        {"publicSubprograms",serializeSubprograms(document.publicSubprograms)},
        {"circle", serializeCircleSettings(document.circle)},
        {"gestureSettings", serializeGestureSettings(document.gestureSettings)}, {"gestures", serializeGestureTraces(document.gestures)},
        {"panel", QJsonObject{{"middleButton", document.panel.middleButton}, {"ctrlTap", document.panel.ctrlTap},
            {"keyboardAtCursor", document.panel.keyboardAtCursor},
            {"keyboardActivateAtCursor", document.panel.keyboardActivateAtCursor},
            {"runOnPanelRelease", document.panel.runOnPanelRelease},
            {"mousePanelTriggerKeys", document.panel.mousePanelTriggerKeys},
            {"panelTriggerKeys", QJsonArray::fromStringList(document.panel.panelTriggerKeys)},
            {"blockedApplications",document.panel.blockedApplications},
            {"blockFullscreen",document.panel.blockFullscreen},
            {"fullscreenExceptions",document.panel.fullscreenExceptions},
            {"blockExtendedHotkeys",document.panel.blockExtendedHotkeys},
            {"tileWidth",document.panel.tileWidth},{"tileHeight",document.panel.tileHeight},{"fontSize",document.panel.fontSize},
            {"opacity",document.panel.opacity},{"backgroundColor",document.panel.backgroundColor},{"textColor",document.panel.textColor},
            {"shrinkText",document.panel.shrinkText},{"hideNames",document.panel.hideNames},
            {"showPinButton",document.panel.showPinButton},
            {"showSceneHint",document.panel.showSceneHint},
            {"hideContextProcessIcon",document.panel.hideContextProcessIcon},
            {"showStartupNotice",document.panel.showStartupNotice},
            {"timedDefinitionBackup",document.panel.timedDefinitionBackup},
            {"restoreFloatingActions",document.panel.restoreFloatingActions},
            {"bindFloatingToProcess",document.panel.bindFloatingToProcess},
            {"trayIconColor",document.panel.trayIconColor},
            {"wrapPanelPages",document.panel.wrapPanelPages},
            {"emptySlotMenu",document.panel.emptySlotMenu},
            {"buttonColor",document.panel.buttonColor},{"emptyButtonColor",document.panel.emptyButtonColor},{"toolbarColor",document.panel.toolbarColor},
            {"buttonSpacing",document.panel.buttonSpacing},{"frameWidth",document.panel.frameWidth},{"cornerRadius",document.panel.cornerRadius},
            {"fontFamily",document.panel.fontFamily},{"fontWeight",document.panel.fontWeight},{"iconColor",document.panel.iconColor},
            {"toolbarTextColor",document.panel.toolbarTextColor},{"hoverColor",document.panel.hoverColor},{"emptyHoverColor",document.panel.emptyHoverColor},
            {"backgroundImage",document.panel.backgroundImage},{"backgroundImageOpacity",document.panel.backgroundImageOpacity},{"fontFamily2",document.panel.fontFamily2},{"iconShadow",document.panel.iconShadow},
            {"hoverZoom",document.panel.hoverZoom},{"glass",document.panel.glass},
            {"quickCaptureEnabled",document.panel.quickCaptureEnabled},{"quickCaptureTrigger",document.panel.quickCaptureTrigger},
            {"quickCaptureAdornKey",document.panel.quickCaptureAdornKey},{"quickCaptureLegacyHotkey",document.panel.quickCaptureLegacyHotkey},{"quickCaptureAutoCopy",document.panel.quickCaptureAutoCopy},
            {"quickCaptureAutoSave",document.panel.quickCaptureAutoSave},{"quickCapturePinImage",document.panel.quickCapturePinImage},
            {"quickCaptureAutoShowMenu",document.panel.quickCaptureAutoShowMenu},{"quickCaptureAutoRunAction",document.panel.quickCaptureAutoRunAction},
            {"quickCaptureActionId",document.panel.quickCaptureActionId},
            {"selectionAssistEnabled",document.panel.selectionAssistEnabled},
            {"leftButtonAssistRules", serializeLeftButtonAssistRules(document.panel.leftButtonAssistRules)},
            {"leftButtonAssistRulesConfigured", document.panel.leftButtonAssistRulesConfigured},
            {"leftButtonAssistExcludedProcesses", document.panel.leftButtonAssistExcludedProcesses},
            {"sideButtonTrigger",document.panel.x1PanelTrigger && document.panel.x2PanelTrigger},
            {"x1PanelTrigger",document.panel.x1PanelTrigger},
            {"x2PanelTrigger",document.panel.x2PanelTrigger},
            {"ctrlMiddlePanelTrigger",document.panel.ctrlMiddlePanelTrigger},
            {"ctrlRightPanelTrigger",document.panel.ctrlRightPanelTrigger},
            {"holdMiddlePanel",document.panel.holdMiddlePanel},
            {"holdRightPanel",document.panel.holdRightPanel},
            {"dragRightPanel",document.panel.dragRightPanel},
            {"freeCirclePanel",document.panel.freeCirclePanel},
            {"triggerDistance",document.panel.triggerDistance},
            {"triggerHoldMs",document.panel.triggerHoldMs},
            {"wheelLeftPanelTrigger",document.panel.wheelLeftPanelTrigger},
            {"edgeHotCorner",document.panel.edgeHotCorner},
            {"syncFolder",document.panel.syncFolder},
            {"remoteDashboardEnabled",document.panel.remoteDashboardEnabled},
            {"remoteDashboardPort",document.panel.remoteDashboardPort},
            {"remoteDashboardToken",document.panel.remoteDashboardToken},
            {"webSocketEnabled",document.panel.webSocketEnabled},
            {"webSocketLan",document.panel.webSocketLan},
            {"webSocketSecure",document.panel.webSocketSecure},
            {"webSocketClipboard",document.panel.webSocketClipboard},
            {"webSocketPaste",document.panel.webSocketPaste},
            {"webSocketReceiveFiles",document.panel.webSocketReceiveFiles},
            {"webSocketReceiveFolder",document.panel.webSocketReceiveFolder},
            {"webSocketPort",document.panel.webSocketPort},
            {"webSocketCode",document.panel.webSocketCode},
            {"clipboardExcludedProcesses",document.panel.clipboardExcludedProcesses},
            {"superSearchHotkey",document.panel.superSearchHotkey},
            {"dashboardHotkey",document.panel.dashboardHotkey},
            {"textFloatHotkey",document.panel.textFloatHotkey},
            {"runLastHotkey",document.panel.runLastHotkey},
            {"stopActionsHotkey",document.panel.stopActionsHotkey},
            {"pauseHotkey",document.panel.pauseHotkey},
            {"settingsHotkey",document.panel.settingsHotkey},
            {"closeButtonsHotkey",document.panel.closeButtonsHotkey},
            {"textFloatAtStartup",document.panel.textFloatAtStartup},
            {"searchDefaultMode",document.panel.searchDefaultMode},
            {"searchDefaultAction",document.panel.searchDefaultAction},
            {"searchDefaultTemplate",document.panel.searchDefaultTemplate},
            {"searchExtensions",serializeSearchExtensions(document.panel.searchExtensions)},
            {"searchActionWords",words},
            {"searchImeMode",document.panel.searchImeMode},
            {"searchHintKey",document.panel.searchHintKey},
            {"searchVisibleRows",document.panel.searchVisibleRows},
            {"lastSettingsPage",document.panel.lastSettingsPage},
            {"autoCheckUpdates",document.panel.autoCheckUpdates},
            {"updateMirrorMode",document.panel.updateMirrorMode},
            {"updateCustomMirror",document.panel.updateCustomMirror}}}};
}

bool deserialize(const QJsonObject& json, Document& document, QString& error)
{
    const auto fail = [&error](const QString& message) { error = message; return false; };
    const auto version = json.value("version").toDouble(-1);
    if (version != 1 && version != 2 && version != 3 && version != 4) return fail(QStringLiteral("配置版本不受支持（支持 version: 1、2、3、4）。"));
    if (!json.value("hotkey").isString() || json.value("hotkey").toString().trimmed().isEmpty())
        return fail(QStringLiteral("配置缺少 hotkey 字符串。"));
    if (!json.value("actions").isArray()) return fail(QStringLiteral("actions 必须是数组。"));
    if (json.value("actions").toArray().size() > 1000) return fail(QStringLiteral("动作数量超过 1000。"));
    Document next;
    next.hotkey = json.value("hotkey").toString();
    const auto library=json.value("publicSubprograms");
    if(!library.isUndefined()){
        if(!library.isArray())return fail(QStringLiteral("公共子程序必须为数组。"));
        if(!deserializeSubprograms(library.toArray(),next.publicSubprograms,error))return false;
    }
    QSet<QString> ids;
    for (const auto& entry : json.value("actions").toArray()) {
        if (!entry.isObject()) return fail(QStringLiteral("动作必须是对象。"));
        const auto object = entry.toObject();
        Action action;
        for (const auto* key : {"id", "title", "description", "icon"})
            if (!object.value(QLatin1String(key)).isString()) return fail(QStringLiteral("动作的 %1 必须是字符串。").arg(QLatin1String(key)));
        action.id = object.value("id").toString();
        if (action.id.isEmpty() || ids.contains(action.id)) return fail(QStringLiteral("动作 ID 为空或重复。"));
        ids.insert(action.id);
        action.title = object.value("title").toString();
        action.description = object.value("description").toString();
        action.icon = object.value("icon").toString();
        if (object.contains("supportsRealtimeSearch") && !object.value("supportsRealtimeSearch").isBool()) return fail(QStringLiteral("实时搜索开关必须是布尔值。"));
        action.supportsRealtimeSearch = object.value("supportsRealtimeSearch").toBool(false);
        if(object.contains("contextMenu") && (!object.value("contextMenu").isString() ||
           object.value("contextMenu").toString().size()>65536))
            return fail(QStringLiteral("右键菜单定义必须是 65536 字符以内的文本。"));
        action.contextMenu=object.value("contextMenu").toString();
        if (object.contains("hotkey")) {
            if (!object.value("hotkey").isString() || object.value("hotkey").toString().size() > 128)
                return fail(QStringLiteral("动作快捷键必须是 128 字符以内的字符串。"));
            action.hotkey = object.value("hotkey").toString().trimmed();
            if (!action.hotkey.isEmpty()) {
                HotkeySpec spec;
                if (!parseHotkey(action.hotkey, spec, error)) return false;
                action.hotkey = spec.text;
            }
        }
        for (const auto* key : {"hotkeyWhitelist", "hotkeyBlacklist"}) {
            if (object.contains(key) && (!object.value(key).isString() || object.value(key).toString().size() > 4096))
                return fail(QStringLiteral("快捷键进程列表必须是 4096 字符以内的字符串。"));
        }
        action.hotkeyWhitelist = object.value("hotkeyWhitelist").toString().trimmed();
        action.hotkeyBlacklist = object.value("hotkeyBlacklist").toString().trimmed();
        if(object.contains("hotkeyWaitForRelease")&&!object.value("hotkeyWaitForRelease").isBool())return fail(QStringLiteral("等待快捷键抬起必须是布尔值。"));
        action.hotkeyWaitForRelease=object.value("hotkeyWaitForRelease").toBool(false);
        if(object.contains("hotkeyParameters")&&(!object.value("hotkeyParameters").isString()||object.value("hotkeyParameters").toString().size()>65536))
            return fail(QStringLiteral("动作快捷键参数必须是 65536 字符以内的字符串。"));
        action.hotkeyParameters=object.value("hotkeyParameters").toString();
        if(object.contains("additionalHotkeys")&&!object.value("additionalHotkeys").isArray())return fail(QStringLiteral("附加快捷键必须是数组。"));
        const auto extras=object.value("additionalHotkeys").toArray();
        if(extras.size()>63)return fail(QStringLiteral("每个动作最多 64 组快捷键。"));
        QSet<QString> extraIds;
        for(const auto& extraValue:extras){
            if(!extraValue.isObject())return fail(QStringLiteral("附加快捷键必须是对象。"));
            const auto extra=extraValue.toObject();ActionHotkey record;
            if(!extra.value("id").isString()||extra.value("id").toString().isEmpty()||extra.value("id").toString().size()>128||extraIds.contains(extra.value("id").toString()))
                return fail(QStringLiteral("附加快捷键 ID 为空、重复或过长。"));
            record.id=extra.value("id").toString();extraIds.insert(record.id);
            for(const auto* key:{"combination","whitelist","blacklist","parameters"}){
                const int limit=QString::fromLatin1(key)=="combination"?128:(QString::fromLatin1(key)=="parameters"?65536:4096);
                if(extra.contains(key)&&(!extra.value(key).isString()||extra.value(key).toString().size()>limit))return fail(QStringLiteral("附加快捷键字段 %1 无效或过长。").arg(QString::fromLatin1(key)));
            }
            auto& binding=record.binding;binding.combination=extra.value("combination").toString().trimmed();
            if(!binding.combination.isEmpty()){HotkeySpec spec;if(!parseHotkey(binding.combination,spec,error))return false;binding.combination=spec.text;}
            binding.whitelist=extra.value("whitelist").toString().trimmed();binding.blacklist=extra.value("blacklist").toString().trimmed();binding.parameters=extra.value("parameters").toString();
            if(extra.contains("waitForRelease")&&!extra.value("waitForRelease").isBool())return fail(QStringLiteral("等待快捷键抬起必须是布尔值。"));
            binding.waitForRelease=extra.value("waitForRelease").toBool();action.additionalHotkeys.append(record);
        }
        if(object.contains("iconFile")){
            if(!object.value("iconFile").isString()||object.value("iconFile").toString().size()>32767)return fail(QStringLiteral("动作图标路径无效。"));
            action.iconFile=object.value("iconFile").toString();
        }
        if (!object.value("steps").isArray()) return fail(QStringLiteral("steps 必须是数组。"));
        if(!deserializeSteps(object.value("steps").toArray(),action.steps,error))return false;
        if(!parseVariables(object.value("variables"),action.variables,error))return false;
        if(object.contains("subprograms")&&!object.value("subprograms").isArray())return fail(QStringLiteral("subprograms 必须为数组。"));
        if(!deserializeSubprograms(object.value("subprograms").toArray(),action.subprograms,error))return false;
        next.actions.append(action);
    }
    if (!deserializeGestureTraces(json.value("gestures"), next.gestures, error)) return false;
    QSet<QString> traceIds;
    for (const auto& trace : next.gestures) traceIds.insert(trace.id);
    qsizetype bindingCount=next.actions.size();for(const auto& action:next.actions)bindingCount+=action.additionalHotkeys.size();
    if(actionHotkeyTargets(next).size()!=bindingCount)return fail(QStringLiteral("动作与附加快捷键标识冲突。"));
    // Existing profiles previously wrapped and showed the menu unconditionally.
    next.panel.wrapPanelPages=next.panel.emptySlotMenu=true;
    if (version == 1) initializeLayout(next);
    else {
        if (!json.value("pages").isArray() || !json.value("profiles").isArray() || !json.value("panel").isObject())
            return fail(QStringLiteral("配置缺少 pages、profiles 或 panel。"));
        if (json.value("pages").toArray().size() > 1000 || json.value("profiles").toArray().size() > 200)
            return fail(QStringLiteral("动作页或场景数量超出限制。"));
        QSet<QString> pageIds, profileIds;
        for (const auto& entry : json.value("pages").toArray()) {
            const auto obj = entry.toObject();
            if (!obj.value("id").isString() || obj.value("id").toString().isEmpty() || pageIds.contains(obj.value("id").toString())
                || !obj.value("title").isString() || !obj.value("slots").isArray() || obj.value("slots").toArray().size() != (version<4?GlobalSlots:PageSlots)
                || (obj.contains("hostName")&&(!obj.value("hostName").isString()||obj.value("hostName").toString().size()>255)))
                return fail(QStringLiteral("动作页格式无效或 ID 重复；旧版需 12 个槽位，v4 需 16 个槽位。"));
            Page page{obj.value("id").toString(), obj.value("title").toString()};
            page.hostName=obj.value("hostName").toString().trimmed();
            pageIds.insert(page.id);
            const auto cells = obj.value("slots").toArray();
            for (int i = 0; i < cells.size(); ++i) {
                if (!cells[i].isString() || (!cells[i].toString().isEmpty() && !ids.contains(cells[i].toString())))
                    return fail(QStringLiteral("动作页引用了不存在的动作。"));
                page.actionIds[i] = cells[i].toString();
            }
            next.pages.append(page);
        }
        for (const auto& entry : json.value("profiles").toArray()) {
            const auto obj = entry.toObject();
            if (!obj.value("id").isString() || obj.value("id").toString().isEmpty() || profileIds.contains(obj.value("id").toString())
                || !obj.value("title").isString() || !obj.value("processes").isString() || !obj.value("pageIds").isArray()
                || !obj.value("returnToFirst").isBool()) return fail(QStringLiteral("场景格式无效或 ID 重复。"));
            Profile profile{obj.value("id").toString(), obj.value("title").toString(), obj.value("processes").toString(), {}, obj.value("returnToFirst").toBool()};
            profile.urlPattern = obj.value("urlPattern").toString();
            if (!deserializeCircleLayout(obj.value("circle"), ids, profile.circle, error)) return false;
            if (!deserializeGestureLayout(obj.value("gestures"), traceIds, ids, profile.gestures, error)) return false;
            profileIds.insert(profile.id);
            QSet<QString> used;
            for (const auto& pageId : obj.value("pageIds").toArray()) {
                if (!pageId.isString() || !pageIds.contains(pageId.toString()) || used.contains(pageId.toString()))
                    return fail(QStringLiteral("场景引用了不存在或重复的动作页。"));
                used.insert(pageId.toString()); profile.pageIds.append(pageId.toString());
            }
            next.profiles.append(profile);
        }
        for (const auto* id : {"global", "generic", "desktop", "taskbar"})
            if (!profileIds.contains(QLatin1String(id))) return fail(QStringLiteral("缺少内置场景：%1").arg(QLatin1String(id)));
        auto* global=findProfile(next,QStringLiteral("global"));
        const bool hasUnboundGlobalPage=std::any_of(global->pageIds.cbegin(),global->pageIds.cend(),[&next](const QString& id){
            const auto* page=findPage(next,id);return page&&page->hostName.trimmed().isEmpty();
        });
        if(!hasUnboundGlobalPage){
            if(global->pageIds.isEmpty()){
                Page fallback{newId(),QStringLiteral("第 1 页")};next.pages.append(fallback);global->pageIds.append(fallback.id);
            }else if(auto* page=findPage(next,global->pageIds.first()))page->hostName.clear();
        }
        const auto panel = json.value("panel").toObject();
        for (const auto* key : {"middleButton", "ctrlTap", "keyboardAtCursor"})
            if (!panel.value(QLatin1String(key)).isBool()) return fail(QStringLiteral("面板设置 %1 必须为布尔值。").arg(QLatin1String(key)));
        next.panel = {panel.value("middleButton").toBool(), panel.value("ctrlTap").toBool(), panel.value("keyboardAtCursor").toBool()};
        for(const auto& field:{std::pair{"wrapPanelPages",&PanelSettings::wrapPanelPages},
                               std::pair{"emptySlotMenu",&PanelSettings::emptySlotMenu}}){
            const auto value=panel.value(field.first);
            if(!value.isUndefined() && !value.isBool())
                return fail(QStringLiteral("面板设置 %1 必须为布尔值。").arg(field.first));
            next.panel.*field.second=value.toBool(true);
        }
        for(const auto& entry:{qMakePair(QString("triggerDistance"),qMakePair(1,100)),qMakePair(QString("triggerHoldMs"),qMakePair(100,5000)),
                              qMakePair(QString("tileWidth"),qMakePair(64,128)),qMakePair(QString("tileHeight"),qMakePair(64,128)),
                              qMakePair(QString("fontSize"),qMakePair(9,24)),qMakePair(QString("opacity"),qMakePair(35,100)),
                              qMakePair(QString("buttonSpacing"),qMakePair(0,16)),qMakePair(QString("frameWidth"),qMakePair(0,12)),
                              qMakePair(QString("cornerRadius"),qMakePair(0,32)),qMakePair(QString("fontWeight"),qMakePair(100,900)),qMakePair(QString("backgroundImageOpacity"),qMakePair(0,100))}){
            if(!panel.contains(entry.first))continue;const auto value=panel.value(entry.first);const auto number=value.toDouble(-1);
            if(!value.isDouble()||number!=std::floor(number)||number<entry.second.first||number>entry.second.second)
                return fail(QStringLiteral("面板设置 %1 超出范围。").arg(entry.first));
            if(entry.first=="triggerDistance")next.panel.triggerDistance=static_cast<int>(number);
            else if(entry.first=="triggerHoldMs")next.panel.triggerHoldMs=static_cast<int>(number);
            else if(entry.first=="tileWidth")next.panel.tileWidth=static_cast<int>(number);else if(entry.first=="tileHeight")next.panel.tileHeight=static_cast<int>(number);
            else if(entry.first=="fontSize")next.panel.fontSize=static_cast<int>(number);else if(entry.first=="opacity")next.panel.opacity=static_cast<int>(number);
            else if(entry.first=="buttonSpacing")next.panel.buttonSpacing=static_cast<int>(number);else if(entry.first=="frameWidth")next.panel.frameWidth=static_cast<int>(number);
            else if(entry.first=="cornerRadius")next.panel.cornerRadius=static_cast<int>(number);else if(entry.first=="fontWeight")next.panel.fontWeight=static_cast<int>(number);else next.panel.backgroundImageOpacity=static_cast<int>(number);
        }
        if(panel.contains("fontFamily")){
            const auto family=panel.value("fontFamily");if(!family.isString()||family.toString().size()>128)
                return fail(QStringLiteral("面板字体名称无效。"));
            next.panel.fontFamily=family.toString();
        }
        for(const auto& key:{QString("fontFamily2"),QString("backgroundImage")})if(panel.contains(key)){
            const auto value=panel.value(key);if(!value.isString()||value.toString().size()>(key=="fontFamily2"?128:32767))return fail(QStringLiteral("面板设置 %1 无效。").arg(key));
            if(key=="fontFamily2")next.panel.fontFamily2=value.toString();else next.panel.backgroundImage=value.toString();
        }
        for(const auto& key:{QString("backgroundColor"),QString("textColor"),QString("buttonColor"),QString("emptyButtonColor"),QString("toolbarColor"),
                            QString("iconColor"),QString("toolbarTextColor"),QString("hoverColor"),QString("emptyHoverColor")})if(panel.contains(key)){
            const auto value=panel.value(key);if(!value.isString()||!QColor::isValidColorName(value.toString()))return fail(QStringLiteral("面板颜色 %1 无效。").arg(key));
            if(key=="backgroundColor")next.panel.backgroundColor=value.toString();else if(key=="textColor")next.panel.textColor=value.toString();
            else if(key=="buttonColor")next.panel.buttonColor=value.toString();else if(key=="emptyButtonColor")next.panel.emptyButtonColor=value.toString();
            else if(key=="toolbarColor")next.panel.toolbarColor=value.toString();else if(key=="iconColor")next.panel.iconColor=value.toString();
            else if(key=="toolbarTextColor")next.panel.toolbarTextColor=value.toString();else if(key=="hoverColor")next.panel.hoverColor=value.toString();else next.panel.emptyHoverColor=value.toString();
        }
        for(const auto& key:{QString("shrinkText"),QString("hideNames"),QString("showPinButton"),QString("showSceneHint"),QString("iconShadow"),QString("hoverZoom"),QString("glass")})if(panel.contains(key)){
            if(!panel.value(key).isBool())return fail(QStringLiteral("面板设置 %1 必须为布尔值。").arg(key));
            if(key=="shrinkText")next.panel.shrinkText=panel.value(key).toBool();else if(key=="hideNames")next.panel.hideNames=panel.value(key).toBool();
            else if(key=="showPinButton")next.panel.showPinButton=panel.value(key).toBool();
            else if(key=="showSceneHint")next.panel.showSceneHint=panel.value(key).toBool();
            else if(key=="iconShadow")next.panel.iconShadow=panel.value(key).toBool();else if(key=="hoverZoom")next.panel.hoverZoom=panel.value(key).toBool();else next.panel.glass=panel.value(key).toBool();
        }
        for(const auto& key:{QString("quickCaptureEnabled"),QString("quickCaptureAutoCopy"),QString("quickCaptureAutoSave"),
                            QString("quickCapturePinImage"),QString("quickCaptureAutoShowMenu"),QString("quickCaptureAutoRunAction")})if(panel.contains(key)){
            if(!panel.value(key).isBool())return fail(QStringLiteral("快速截图设置 %1 必须为布尔值。").arg(key));
            if(key=="quickCaptureEnabled")next.panel.quickCaptureEnabled=panel.value(key).toBool();
            else if(key=="quickCaptureAutoCopy")next.panel.quickCaptureAutoCopy=panel.value(key).toBool();
            else if(key=="quickCaptureAutoSave")next.panel.quickCaptureAutoSave=panel.value(key).toBool();
            else if(key=="quickCapturePinImage")next.panel.quickCapturePinImage=panel.value(key).toBool();
            else if(key=="quickCaptureAutoShowMenu")next.panel.quickCaptureAutoShowMenu=panel.value(key).toBool();
            else next.panel.quickCaptureAutoRunAction=panel.value(key).toBool();
        }
        for(const auto& key:{QString("quickCaptureTrigger"),QString("quickCaptureAdornKey"),QString("quickCaptureLegacyHotkey"),QString("quickCaptureActionId")})if(panel.contains(key)){
            if(!panel.value(key).isString()||panel.value(key).toString().size()>32767)return fail(QStringLiteral("快速截图设置 %1 无效。").arg(key));
            if(key=="quickCaptureTrigger")next.panel.quickCaptureTrigger=panel.value(key).toString();
            else if(key=="quickCaptureAdornKey")next.panel.quickCaptureAdornKey=panel.value(key).toString();
            else if(key=="quickCaptureLegacyHotkey")next.panel.quickCaptureLegacyHotkey=panel.value(key).toString();
            else next.panel.quickCaptureActionId=panel.value(key).toString();
        }
        if(!next.panel.quickCaptureTrigger.contains(QLatin1Char('+'))){
            const auto trigger=normalizeQuickCaptureTrigger(next.panel.quickCaptureTrigger);
            if(trigger.isEmpty())return fail(QStringLiteral("快速截图鼠标键无效。"));
            next.panel.quickCaptureTrigger=trigger;
        }
        if(!next.panel.quickCaptureActionId.isEmpty()&&!ids.contains(next.panel.quickCaptureActionId))
            return fail(QStringLiteral("快速截图引用的动作不存在。"));
        for(const auto& key:{QString("selectionAssistEnabled"),QString("textFloatAtStartup"),QString("sideButtonTrigger"),QString("edgeHotCorner"),QString("remoteDashboardEnabled"),QString("autoCheckUpdates")})if(panel.contains(key)){
            if(!panel.value(key).isBool())return fail(QStringLiteral("扩展设置 %1 必须为布尔值。").arg(key));
            if(key=="selectionAssistEnabled")next.panel.selectionAssistEnabled=panel.value(key).toBool();
            else if(key=="textFloatAtStartup")next.panel.textFloatAtStartup=panel.value(key).toBool();
            else if(key=="sideButtonTrigger")next.panel.x1PanelTrigger=next.panel.x2PanelTrigger=panel.value(key).toBool();
            else if(key=="edgeHotCorner")next.panel.edgeHotCorner=panel.value(key).toBool();
            else if(key=="remoteDashboardEnabled")next.panel.remoteDashboardEnabled=panel.value(key).toBool();
            else next.panel.autoCheckUpdates=panel.value(key).toBool();
        }
        // Individual switches take precedence over the combined pre-1.151 setting.
        for (const auto& field : {std::pair{"x1PanelTrigger",&PanelSettings::x1PanelTrigger},
                                  std::pair{"x2PanelTrigger",&PanelSettings::x2PanelTrigger},
                                  std::pair{"ctrlMiddlePanelTrigger",&PanelSettings::ctrlMiddlePanelTrigger},
                                  std::pair{"ctrlRightPanelTrigger",&PanelSettings::ctrlRightPanelTrigger},
                                  std::pair{"holdMiddlePanel",&PanelSettings::holdMiddlePanel},
                                  std::pair{"holdRightPanel",&PanelSettings::holdRightPanel},
                                  std::pair{"dragRightPanel",&PanelSettings::dragRightPanel},
                                  std::pair{"freeCirclePanel",&PanelSettings::freeCirclePanel},
                                  std::pair{"keyboardActivateAtCursor",&PanelSettings::keyboardActivateAtCursor},
                                  std::pair{"runOnPanelRelease",&PanelSettings::runOnPanelRelease},
                                  std::pair{"mousePanelTriggerKeys",&PanelSettings::mousePanelTriggerKeys},
                                  std::pair{"blockFullscreen",&PanelSettings::blockFullscreen},
                                  std::pair{"blockExtendedHotkeys",&PanelSettings::blockExtendedHotkeys},
                                  std::pair{"wheelLeftPanelTrigger",&PanelSettings::wheelLeftPanelTrigger}}) {
            if(!panel.contains(field.first))continue;
            const auto value=panel.value(field.first);
            if(!value.isBool())return fail(QStringLiteral("面板触发设置 %1 必须为布尔值。").arg(field.first));
            next.panel.*field.second=value.toBool();
        }
        for(const auto& field:{std::pair{"hideContextProcessIcon",&PanelSettings::hideContextProcessIcon},
                               std::pair{"timedDefinitionBackup",&PanelSettings::timedDefinitionBackup},
                               std::pair{"restoreFloatingActions",&PanelSettings::restoreFloatingActions},
                               std::pair{"bindFloatingToProcess",&PanelSettings::bindFloatingToProcess},
                               std::pair{"showStartupNotice",&PanelSettings::showStartupNotice}}){
            const auto value=panel.value(field.first);
            if(value.isUndefined())continue;
            if(!value.isBool())return fail(QStringLiteral("常规设置 %1 必须为布尔值。").arg(field.first));
            next.panel.*field.second=value.toBool();
        }
        if(panel.contains("trayIconColor")){
            const auto color=panel.value("trayIconColor").toString();
            if(color!="blue" && color!="white" && color!="black")
                return fail(QStringLiteral("托盘图标颜色无效。"));
            next.panel.trayIconColor=color;
        }
        if(panel.contains("lastSettingsPage")){
            const auto page=panel.value("lastSettingsPage");
            if(!page.isString() || page.toString().size()>128)
                return fail(QStringLiteral("上次打开的设置页标识无效。"));
            next.panel.lastSettingsPage=page.toString();
        }
        if(panel.contains("panelTriggerKeys")){
            const auto keys=panel.value("panelTriggerKeys").toArray();
            if(keys.size()!=GlobalSlots+PageSlots)
                return fail(QStringLiteral("动作触发按键需要 28 个位置。"));
            auto& result=next.panel.panelTriggerKeys;
            result.clear();
            for(const auto& value:keys){
                const auto name=value.toString();
                if(!value.isString() || name.size()>16)
                    return fail(QStringLiteral("动作触发按键格式无效。"));
                if(!name.isEmpty()){
                    const auto seq=QKeySequence::fromString(name,QKeySequence::PortableText);
                    if(seq.count()!=1 || seq[0].keyboardModifiers() || panelTriggerKeyName(seq[0].key())!=name
                        || result.contains(name))
                        return fail(QStringLiteral("动作触发按键无效或重复：%1").arg(name));
                }
                result.append(name);
            }
        }
        if(next.panel.middleButton && next.panel.holdMiddlePanel)
            return fail(QStringLiteral("按下中键和长按中键不能同时启用。"));
        if (panel.contains("leftButtonAssistRulesConfigured") && !panel.value("leftButtonAssistRulesConfigured").isBool())
            return fail(QStringLiteral("左键辅助规则配置标志必须是布尔值。"));
        if (panel.contains("leftButtonAssistRules")) {
            if (!deserializeLeftButtonAssistRules(panel.value("leftButtonAssistRules"), ids,
                                                   next.panel.leftButtonAssistRules, error)) return false;
            next.panel.leftButtonAssistRulesConfigured = panel.value("leftButtonAssistRulesConfigured").toBool(true);
        } else {
            next.panel.leftButtonAssistRulesConfigured = false;
        }
        for(const auto& item:{std::pair{"blockedApplications",&PanelSettings::blockedApplications},
                              std::pair{"fullscreenExceptions",&PanelSettings::fullscreenExceptions}}){
            if(!panel.contains(item.first))continue;
            const auto value=panel.value(item.first);
            if(!value.isString() || value.toString().size()>4096)
                return fail(QStringLiteral("应用触发列表必须是 4096 字符以内的字符串。"));
            next.panel.*item.second=triggerProcessNames(value.toString()).join(';');
        }
        if (panel.contains("leftButtonAssistExcludedProcesses")) {
            const auto value = panel.value("leftButtonAssistExcludedProcesses");
            if (!value.isString() || value.toString().size() > 4096)
                return fail(QStringLiteral("左键辅助黑名单必须是 4096 字符以内的字符串。"));
            next.panel.leftButtonAssistExcludedProcesses = value.toString();
        }
        if (panel.contains("webSocketEnabled") && !panel.value("webSocketEnabled").isBool())
            return fail(QStringLiteral("WebSocket 服务开关必须为布尔值。"));
        if (panel.contains("webSocketLan") && !panel.value("webSocketLan").isBool())
            return fail(QStringLiteral("WebSocket 局域网开关必须为布尔值。"));
        if (panel.contains("webSocketCode") && !panel.value("webSocketCode").isString())
            return fail(QStringLiteral("WebSocket 验证码必须为文本。"));
        next.panel.webSocketEnabled = panel.value("webSocketEnabled").toBool();
        next.panel.webSocketLan = panel.value("webSocketLan").toBool();
        if (panel.contains("webSocketSecure") && !panel.value("webSocketSecure").isBool())
            return fail(QStringLiteral("WSS 安全连接开关必须为布尔值。"));
        next.panel.webSocketSecure = panel.value("webSocketSecure").toBool();
        for (const auto* key : {"webSocketClipboard","webSocketPaste"})
            if (panel.contains(key) && !panel.value(key).isBool())
                return fail(QStringLiteral("WebSocket 剪贴板和粘贴开关必须为布尔值。"));
        next.panel.webSocketClipboard = panel.value("webSocketClipboard").toBool();
        next.panel.webSocketPaste = panel.value("webSocketPaste").toBool();
        if (next.panel.webSocketPaste && !next.panel.webSocketClipboard)
            return fail(QStringLiteral("允许粘贴前需启用剪贴板写入。"));
        if (panel.contains("webSocketReceiveFiles") && !panel.value("webSocketReceiveFiles").isBool())
            return fail(QStringLiteral("WebSocket 文件接收开关必须为布尔值。"));
        if (panel.contains("webSocketReceiveFolder") && !panel.value("webSocketReceiveFolder").isString())
            return fail(QStringLiteral("WebSocket 接收目录必须为文本。"));
        next.panel.webSocketReceiveFiles = panel.value("webSocketReceiveFiles").toBool();
        next.panel.webSocketReceiveFolder = panel.value("webSocketReceiveFolder").toString().trimmed();
        if (!next.panel.webSocketReceiveFolder.isEmpty() &&
            (!QDir::isAbsolutePath(next.panel.webSocketReceiveFolder) ||
             next.panel.webSocketReceiveFolder.startsWith(':') ||
             next.panel.webSocketReceiveFolder.contains(QChar::Null)))
            return fail(QStringLiteral("WebSocket 接收目录必须为绝对路径。"));
        next.panel.webSocketCode = panel.value("webSocketCode").toString();
        if (panel.contains("webSocketPort")) {
            const int port = panel.value("webSocketPort").toInt();
            if (port < 1 || port > 65535)
                return fail(QStringLiteral("WebSocket 端口必须为 1–65535 的整数。"));
            next.panel.webSocketPort = port;
        }
        if (next.panel.webSocketEnabled && next.panel.webSocketLan && next.panel.webSocketCode.trimmed().isEmpty())
            return fail(QStringLiteral("局域网连接需要设置验证码。"));
        if (next.panel.webSocketEnabled && next.panel.webSocketClipboard && next.panel.webSocketCode.trimmed().isEmpty())
            return fail(QStringLiteral("允许客户端写入剪贴板需要设置验证码。"));
        for (const auto* field : {"searchDefaultMode","searchDefaultAction","searchDefaultTemplate"}) {
            if (panel.contains(field) && !panel.value(field).isString())
                return fail(QStringLiteral("搜索默认处理配置必须使用字符串。"));
        }
        next.panel.searchDefaultMode=panel.value("searchDefaultMode").toString(next.panel.searchDefaultMode);
        next.panel.searchDefaultAction=panel.value("searchDefaultAction").toString();
        next.panel.searchDefaultTemplate=panel.value("searchDefaultTemplate").toString(next.panel.searchDefaultTemplate);
        if (!validateSearchDefault(next.panel,next,error)) return false;
        if (panel.contains("searchActionWords")) {
            const auto words = panel.value("searchActionWords").toObject();
            if (!panel.value("searchActionWords").isObject() || words.size()>256)
                return fail(QStringLiteral("动作直达词应为不超过 256 项的对象。"));
            for (auto it=words.begin();it!=words.end();++it) {
                const auto word = it.key().toCaseFolded();
                const auto id = it.value().toString();
                if (!validSearchActionWord(word) || !ids.contains(id) || next.panel.searchActionWords.contains(word))
                    return fail(QStringLiteral("动作直达词无效、重复或动作已失效。"));
                next.panel.searchActionWords.insert(word,id);
            }
        }
        if (panel.contains("searchExtensions") &&
            !deserializeSearchExtensions(panel.value("searchExtensions"),next.panel.searchExtensions,error)) return false;
        // Keep user-defined action words when upgrading profiles with new search sources.
        for (const auto* key:{"everything","browserTabs","browserHistory"}) {
            if (panel.value("searchExtensions").toObject().contains(key)) continue;
            next.panel.searchExtensions[key].triggers.removeIf([&](const SearchTrigger& rule) {
                return next.panel.searchActionWords.contains(rule.prefix.trimmed().toCaseFolded());
            });
        }
        // Upgrade only absent lookup plugins. Explicitly shared triggers stay shared.
        const auto savedSources=panel.value("searchExtensions").toObject();
        for (const auto* key:{"documents","dictionary"}) {
            if (savedSources.contains(key)) continue;
            auto& extensions=next.panel.searchExtensions;
            QSet<QString> occupied;
            for (auto it=savedSources.constBegin();it!=savedSources.constEnd();++it) {
                const auto source=extensions.value(it.key());
                for (const auto& rule:source.triggers) occupied.insert(rule.prefix.trimmed().toCaseFolded());
                for (const auto& engine:source.engines) occupied.insert(engine.keyword.toCaseFolded());
            }
            extensions[key].triggers.removeIf([&](const SearchTrigger& rule) {
                return occupied.contains(rule.prefix.trimmed().toCaseFolded());
            });
        }
        if (!panel.value("searchExtensions").toObject().contains("web") && next.panel.searchActionWords.contains("web"))
            next.panel.searchExtensions["web"].triggers.clear();
        if (searchWordConflict(next.panel.searchExtensions,next.panel.searchActionWords,error)) return false;
        if (panel.contains("searchImeMode")) {
            const auto mode=panel.value("searchImeMode").toString();
            if (mode!="keep" && mode!="off" && mode!="on")
                return fail(QStringLiteral("搜索框输入法状态必须为 keep、off 或 on。"));
            next.panel.searchImeMode=mode;
        }
        if (panel.contains("searchHintKey")) {
            const int key = panel.value("searchHintKey").toInt(-1);
            if (key<0 || key>12) return fail(QStringLiteral("搜索提示键必须为 0–12 的整数。"));
            next.panel.searchHintKey = key;
        }
        if (panel.contains("searchVisibleRows")) {
            const int rows = panel.value("searchVisibleRows").toInt(-1);
            if (rows<1 || rows>16) return fail(QStringLiteral("搜索框显示行数必须为 1–16 的整数。"));
            next.panel.searchVisibleRows = rows;
        }
        if(panel.contains("remoteDashboardPort")){
            const double p=panel.value("remoteDashboardPort").toDouble(-1);
            if(!panel.value("remoteDashboardPort").isDouble()||p!=std::floor(p)||p<1024||p>65535)
                return fail(QStringLiteral("局域网遥控端口必须为 1024–65535 的整数。"));
            next.panel.remoteDashboardPort=static_cast<int>(p);
        }
        for(const auto& key:{QString("syncFolder"),QString("remoteDashboardToken"),QString("clipboardExcludedProcesses"),QString("superSearchHotkey"),QString("dashboardHotkey"),QString("textFloatHotkey"),QString("runLastHotkey"),QString("stopActionsHotkey"),QString("pauseHotkey"),QString("settingsHotkey"),QString("closeButtonsHotkey"),QString("updateMirrorMode"),QString("updateCustomMirror")})if(panel.contains(key)){
            if(!panel.value(key).isString()||panel.value(key).toString().size()>4096)return fail(QStringLiteral("扩展设置 %1 无效。").arg(key));
            if(key=="syncFolder")next.panel.syncFolder=panel.value(key).toString();
            else if(key=="remoteDashboardToken")next.panel.remoteDashboardToken=panel.value(key).toString();
            else if(key=="clipboardExcludedProcesses")next.panel.clipboardExcludedProcesses=panel.value(key).toString();
            else if(key=="stopActionsHotkey")next.panel.stopActionsHotkey=panel.value(key).toString();
            else if(key=="pauseHotkey")next.panel.pauseHotkey=panel.value(key).toString();
            else if(key=="settingsHotkey")next.panel.settingsHotkey=panel.value(key).toString();
            else if(key=="closeButtonsHotkey")next.panel.closeButtonsHotkey=panel.value(key).toString();
            else if(key=="runLastHotkey")next.panel.runLastHotkey=panel.value(key).toString();
            else if(key=="textFloatHotkey")next.panel.textFloatHotkey=panel.value(key).toString();
            else if(key=="dashboardHotkey")next.panel.dashboardHotkey=panel.value(key).toString();
            else if(key=="superSearchHotkey")next.panel.superSearchHotkey=panel.value(key).toString();
            else if(key=="updateMirrorMode")next.panel.updateMirrorMode=panel.value(key).toString();
            else next.panel.updateCustomMirror=panel.value(key).toString();
        }
    }
    if (!deserializeCircleSettings(json.value("circle"), next.circle, error)) return false;
    if (!deserializeGestureSettings(json.value("gestureSettings"), next.gestureSettings, error)) return false;
    document = next;
    error.clear();
    return true;
}

QStringList fallbackPaths(const QString& input)
{
    QStringList result;
    for(const auto& line:input.split('\n',Qt::SkipEmptyParts)){
        const auto path=line.trimmed();
        if(!path.isEmpty())result.append(path);
    }
    return result;
}

QString validateStep(const Step& step, bool allowDynamic)
{
    if(step.postDelayMs<0||step.postDelayMs>60000)return QStringLiteral("后续延迟应为 0–60000 毫秒的整数。");
    if(!step.enabled)return {};
    if(isDataModule(step.type))return validateDataModule(step);
    const auto dynamic=[](const QString& value){return value.startsWith("$$")||value.startsWith("$=")||(value.startsWith('{')&&value.endsWith('}'));};
    if (step.type == StepType::OpenProgram || step.type == StepType::OpenFile) {
        const auto activate = step.parameters.value("activateExisting", "false");
        if (activate != "false" && activate != "true") return QStringLiteral("激活已有窗口选项需要 true 或 false。");
        const auto shortcut = step.parameters.value("activationShortcut").trimmed();
        HotkeySpec spec;
        QString error;
        if (activate == "true" && !shortcut.isEmpty() && !parseActivationShortcut(shortcut, spec, error))
            return error;
    }
    if (step.type == StepType::OpenProgram) {
        const auto administrator = step.parameters.value("runAsAdmin", "false");
        if (administrator != "false" && administrator != "true")
            return QStringLiteral("管理员身份运行选项需要 true 或 false。");
        if(launchShowCommand(step.parameters.value("windowStyle"))<0)
            return QStringLiteral("请选择有效的程序窗口风格。");
    }
    if(step.type==StepType::OpenUrl){
        const auto path=step.parameters.value("browserPath").trimmed();
        const auto error=browserError(step,allowDynamic && dynamic(path));
        if(!error.isEmpty())return error;
    }
    if(allowDynamic && dynamic(step.value) && (step.type==StepType::OpenProgram||step.type==StepType::OpenFolder||step.type==StepType::OpenFile||step.type==StepType::OpenUrl||step.type==StepType::Wait||step.type==StepType::SendKeys))return {};
    switch (step.type) {
    case StepType::Assign: {
        if(!QStringList{"true","false"}.contains(step.parameters.value("stopIfFail","true")))
            return QStringLiteral("失败后停止选项无效。");
        QStringList bindings{step.output,step.parameters.value("isSuccess"),step.parameters.value("errorMessage")};
        bindings.removeAll(QString());
        if(bindings.removeDuplicates())return QStringLiteral("每个输出需要使用不同的变量。");
        for(const auto& name:bindings)if(!validVariableName(name))return QStringLiteral("请选择有效的输出变量。");
        if(step.output.isEmpty())return QStringLiteral("请选择有效的输出变量。");
        break;
    }
    case StepType::GetClipboard:
        if(!validVariableName(step.output))return QStringLiteral("请选择有效的输出变量。");
        break;
    case StepType::IfOnly:
        if(!step.otherwise.isEmpty())return QStringLiteral("单分支“如果”不支持“否则”步骤。");
        [[fallthrough]];
    case StepType::If:
    case StepType::Repeat:
        if(step.value.trimmed().isEmpty())return QStringLiteral("请填写模块输入。");
        break;
    case StepType::Each:
        if(step.value.trimmed().isEmpty())return QStringLiteral("请填写模块输入。");
        for(const auto* option:{"useThreads","independentContext"})
            if(!QStringList{"true","false"}.contains(step.parameters.value(option,"false")))
                return QStringLiteral("多线程与独立上下文选项需要 true 或 false。");
        if(step.parameters.value("useThreads")=="true" && !step.output.isEmpty() && step.output==step.secondaryOutput)
            return QStringLiteral("多线程的项和计数需要不同的输出变量。");
        break;
    case StepType::CallSubprogram: {
        if(step.value.trimmed().isEmpty())return QStringLiteral("请填写模块输入。");
        if(!QStringList{"true","false"}.contains(step.parameters.value("stopOnError","true")))
            return QStringLiteral("失败后停止选项需要 true 或 false。");
        if(!QStringList{"true","false"}.contains(step.parameters.value("skipDebugOutput","false")))
            return QStringLiteral("跳过调试输出选项需要 true 或 false。");
        const auto success=step.parameters.value("isSuccess");
        if(!success.isEmpty()){
            if(!validVariableName(success))return QStringLiteral("请选择有效的输出变量。");
            if(step.outputs.values().contains(success))return QStringLiteral("是否成功和子程序输出需要使用不同的变量。");
        }
        break;
    }
    case StepType::Return:
        if(!QStringList{"default","action"}.contains(step.parameters.value("operation","default")))
            return QStringLiteral("停止操作类型无效。");
        if(!QStringList{"true","false"}.contains(step.parameters.value("markError","false")))
            return QStringLiteral("标记为出错选项需要 true 或 false。");
        break;
    case StepType::Group: {
        if(!QStringList{"true","false"}.contains(step.parameters.value("ignoreErrors","false")))
            return QStringLiteral("忽略错误选项需要 true 或 false。");
        if(!QStringList{"true","false"}.contains(step.parameters.value("skipDebugOutput","false")))
            return QStringLiteral("跳过调试输出选项需要 true 或 false。");
        if(!QStringList{"sequential","parallel","waitAny"}.contains(step.parameters.value("executionMode","sequential")))
            return QStringLiteral("步骤组执行方式无效。");
        QStringList bindings{step.parameters.value("isSuccess"),step.parameters.value("errorMessage")};
        bindings.removeAll(QString());
        if(bindings.removeDuplicates())return QStringLiteral("每个输出需要使用不同的变量。");
        for(const auto& name:bindings)if(!validVariableName(name))return QStringLiteral("请选择有效的输出变量。");
        break;
    }
    case StepType::Break:case StepType::Continue:case StepType::Comment:break;
    case StepType::OpenProgram:
        if (step.value.trimmed().isEmpty()) return QStringLiteral("请填写程序路径或程序名。");
        if (step.value.contains(QChar::Null)) return QStringLiteral("程序路径包含无效字符。");
        if (!step.workingDirectory.isEmpty() && step.workingDirectory != "0" && step.workingDirectory != "1" &&
            !(allowDynamic && dynamic(step.workingDirectory)) && !QFileInfo(step.workingDirectory).isDir())
            return QStringLiteral("工作目录不存在：%1").arg(step.workingDirectory);
        break;
    case StepType::OpenFolder:
    case StepType::OpenFile: {
        const bool folder = step.type == StepType::OpenFolder;
        const auto valid = [folder](const QString& path) {
            return folder ? QFileInfo(path).isDir() : QFileInfo(path).isFile();
        };
        if (!valid(step.value)) {
            if(allowDynamic && !step.value.trimmed().isEmpty() && !QFileInfo::exists(step.value)){
                const auto alternatives=fallbackPaths(step.parameters.value("fallbackPath"));
                if(std::any_of(alternatives.cbegin(),alternatives.cend(),[&](const QString& candidate){
                    return dynamic(candidate) || valid(candidate);
                }))break;
            }
            return (folder ? QStringLiteral("文件夹不存在：%1") : QStringLiteral("文件不存在：%1")).arg(step.value);
        }
        break;
    }
    case StepType::SendKeys: {
        QVector<QVector<quint16>> chords; QString error;
        if (!platform::parseKeys(step.value, chords, error)) return error;
        break;
    }
    case StepType::RunScript:
        if (step.value.trimmed().isEmpty()) return QStringLiteral("请填写脚本内容。");
        if (!QStringList{"powershell","cmd","python","javascript","vbscript"}.contains(step.arguments))
            return QStringLiteral("请选择有效的脚本类型。");
        if (!step.workingDirectory.isEmpty() && !(allowDynamic&&dynamic(step.workingDirectory)) && !QFileInfo(step.workingDirectory).isDir()) return QStringLiteral("脚本工作目录不存在。");
        break;
    case StepType::LoadPage:
        if (step.value.isEmpty()) return QStringLiteral("请选择动作页。");
        break;
    case StepType::OpenUrl: {
        const QUrl url(step.value, QUrl::StrictMode);
        if (!url.isValid() || url.host().isEmpty() || (url.scheme() != "https" && url.scheme() != "http"))
            return QStringLiteral("请输入完整的 HTTP 或 HTTPS 网页地址。");
        break;
    }
    case StepType::Wait: {
        bool ok = false;
        const int delay = step.value.toInt(&ok);
        if (!ok || delay < 0 || delay > 60000) return QStringLiteral("等待时长应为 0–60000 毫秒的整数。");
        break;
    }
    case StepType::CopyText:
        break;
    case StepType::PasteText: {
        const auto mode=step.parameters.value("textMode","paste");
        const auto enter=step.parameters.value("appendEnter","false");
        if(mode!="paste" && mode!="type")return QStringLiteral("请选择有效的文本发送方式。");
        if(enter!="false" && enter!="true")return QStringLiteral("末尾添加回车选项需要 true 或 false。");
        if(mode=="type" && step.value.isEmpty())return QStringLiteral("请填写要发送的文本，或勾选复制粘贴方式使用当前剪贴板。");
        if((mode=="type" || enter=="true") && step.value.contains(QChar::Null))
            return QStringLiteral("要发送的文本包含无效字符。");
        break;
    }
    default: return QStringLiteral("未知步骤类型。");
    }
    return {};
}

namespace {
const auto publicPrefix=QStringLiteral("公共·");
}
QString publicTarget(const QString& name){return publicPrefix+name;}
bool isPublicTarget(const QString& target){return target.startsWith(publicPrefix);}
QString subprogramName(const QString& target){return isPublicTarget(target)?target.mid(publicPrefix.size()):target;}
bool validSubprogramTarget(const QString& target){return validVariableName(subprogramName(target));}

QString referencedSubprogram(const Step& step)
{
    if (step.type == StepType::CallSubprogram) return step.value;
    if (step.type == StepType::HttpRequest && step.parameters.value("useSse", "false") != "false")
        return step.parameters.value("sseHandler");
    if (step.type == StepType::WebSocketClient && step.parameters.value("operation") == "connect")
        return step.parameters.value("messageHandler");
    return {};
}

bool acceptsSseLine(const Subprogram& sub)
{
    for (const auto& v : sub.variables)
        if (v.name == "data" && v.input && (v.type == VariableType::Text || v.type == VariableType::Object))
            return true;
    return false;
}

bool acceptsWebSocketMessage(const Subprogram& sub)
{
    bool data = false;
    for (const auto& v : sub.variables) {
        const bool text = v.type == VariableType::Text || v.type == VariableType::Object;
        if (v.name == "Data") data = v.input && text;
        if (v.name == "Response" && (!v.output || !text)) return false;
    }
    return data;
}

QString validateAction(const Action& action)
{
    if (action.title.trimmed().isEmpty()) return QStringLiteral("动作名称不能为空。");
    if (action.steps.isEmpty()) return QStringLiteral("请至少添加一个步骤。");
    QSet<QString> names,subs;
    bool publicScope=false;
    for(const auto& variable:action.variables){
        if(!validVariableName(variable.name)||names.contains(variable.name))return QStringLiteral("变量名无效或重复：%1").arg(variable.name);
        if(variable.state&&(variable.type==VariableType::Object||variable.name=="quicker_in_param"))return QStringLiteral("此变量不能作为状态使用：%1").arg(variable.name);
        names.insert(variable.name);
    }
    for(const auto& sub:action.subprograms){
        if(!validSubprogramTarget(sub.name)||subs.contains(sub.name))return QStringLiteral("子程序名无效或重复：%1").arg(sub.name);
        subs.insert(sub.name);
    }
    std::function<QString(const QVector<Step>&,int,int)> check=[&](const QVector<Step>& steps,int loop,int depth)->QString{
        if(depth>32)return QStringLiteral("步骤嵌套超过 32 层。");
        for(qsizetype i=0;i<steps.size();++i){
            const auto& step=steps[i];if(!step.enabled)continue;
            auto message=validateStep(step);if(!message.isEmpty())return QStringLiteral("第 %1 步：%2").arg(i+1).arg(message);
            if((step.type==StepType::Break||step.type==StepType::Continue)&&!loop)return QStringLiteral("跳出/继续步骤必须放在循环内。");
            const auto callee = referencedSubprogram(step);
            if(publicScope && !callee.isEmpty() && !isPublicTarget(callee))
                return QStringLiteral("公共子程序不能调用动作内子程序：%1").arg(callee);
            if (!callee.isEmpty() && !subs.contains(callee))
                return QStringLiteral("子程序不存在：%1").arg(callee);
            if (step.type == StepType::WebSocketClient && !callee.isEmpty()) {
                for (const auto& sub : action.subprograms)
                    if (sub.name == callee && !acceptsWebSocketMessage(sub))
                        return QStringLiteral("消息处理子程序 %1 需要 Data 输入，可选 Response 输出，类型为文本或对象。").arg(callee);
            }
            if (step.type == StepType::HttpRequest && !callee.isEmpty()) {
                for (const auto& sub : action.subprograms)
                    if (sub.name == callee && !acceptsSseLine(sub))
                        return QStringLiteral("SSE 子程序 %1 需要名为 data 的文本或对象输入变量。").arg(callee);
            }
            if(step.type==StepType::CallSubprogram){
                const auto success=step.parameters.value("isSuccess");
                if(!success.isEmpty() && !names.contains(success))return QStringLiteral("输出变量未定义：%1").arg(success);
                const Subprogram* target=nullptr;for(const auto& sub:action.subprograms)if(sub.name==step.value){target=&sub;break;}
                for(int kind=0;kind<2;++kind){const auto& mapping=kind==0?step.inputs:step.outputs;
                    for(auto it=mapping.cbegin();it!=mapping.cend();++it){
                        bool found=false;for(const auto& v:target->variables)if(v.name==it.key()&&(kind==0?v.input:v.output)){found=true;break;}
                        if(!found)return QStringLiteral("子程序输入/输出参数未定义：%1").arg(it.key());
                        if(kind==1&&!names.contains(it.value()))return QStringLiteral("子程序输出目标未定义：%1").arg(it.value());
                    }
                }
            }
            if(step.type==StepType::Assign || step.type==StepType::Group)for(const auto* key:{"isSuccess","errorMessage"}){
                const auto name=step.parameters.value(key);
                if(!name.isEmpty()&&!names.contains(name))return QStringLiteral("输出变量未定义：%1").arg(name);
            }
            for(const auto& output:{step.output,step.secondaryOutput})if(!output.isEmpty()&&!names.contains(output))return QStringLiteral("输出变量未定义：%1").arg(output);
            if(isDataModule(step.type))for(const auto& field:dataModuleFields(step.type)){
                if(field.kind!=ModuleFieldKind::Output&&field.kind!=ModuleFieldKind::Variable)continue;
                const auto value=step.parameters.value(field.key,field.initial);
                if(!value.isEmpty()&&!names.contains(value))return QStringLiteral("模块变量未定义：%1").arg(value);
            }
            const int childLoop=loop+((step.type==StepType::Repeat||step.type==StepType::Each)?1:0);
            message=check(step.children,childLoop,depth+1);if(!message.isEmpty())return message;
            message=check(step.otherwise,loop,depth+1);if(!message.isEmpty())return message;
        }return {};
    };
    auto message=check(action.steps,0,0);if(!message.isEmpty())return message;
    for(const auto& sub:action.subprograms){
        publicScope=isPublicTarget(sub.name);
        names.clear();for(const auto& v:sub.variables){if(!validVariableName(v.name)||names.contains(v.name))return sub.name+QStringLiteral(": 变量名无效或重复。");if(v.state)return sub.name+QStringLiteral(": 暂仅主程序变量支持作为状态使用。");names.insert(v.name);}
        message=check(sub.steps,0,0);if(!message.isEmpty())return sub.name+": "+message;
    }
    return {};
}

} // namespace ap
