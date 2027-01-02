#include "urlbrowser.h"

#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <algorithm>

namespace ap {
const QList<BrowserChoice>& browserChoices()
{
    static const QList<BrowserChoice> entries{
        {QString(),QStringLiteral("(系统默认浏览器)")},
        {"ie",QStringLiteral("IE浏览器")},
        {"edge",QStringLiteral("Edge")},
        {"edgeApp",QStringLiteral("Edge App模式")},
        {"chrome",QStringLiteral("Chrome")},
        {"chromeApp",QStringLiteral("Chrome App模式")},
        {"local",QStringLiteral("本地浏览器窗口")},
        {"custom",QStringLiteral("*自定义浏览器程序*")},
        {"foreground",QStringLiteral("*前台浏览器程序*")}
    };
    return entries;
}

QString browserError(const Step& step,bool dynamicPath)
{
    const auto mode=step.parameters.value("browser");
    const auto& choices=browserChoices();
    if(std::none_of(choices.cbegin(),choices.cend(),[&](const auto& choice){return mode==choice.key;}))
        return QStringLiteral("请选择支持的浏览器。");
    if(mode!="custom" || dynamicPath)return {};
    const auto path=step.parameters.value("browserPath").trimmed();
    const QFileInfo file(path);
    if(path.isEmpty() || path.contains(QChar::Null) || path.contains('\n') || path.contains('\r') ||
       path.contains('"') || !file.isAbsolute() || file.suffix().compare("exe",Qt::CaseInsensitive)!=0)
        return QStringLiteral("请填写自定义浏览器程序的完整 .exe 路径，不要添加参数或引号。");
    if(!file.isFile())return QStringLiteral("找不到自定义浏览器程序：%1").arg(path);
    return {};
}

bool supportedBrowserPath(const QString& path)
{
    static const QSet<QString> browsers{"firefox.exe","chrome.exe","msedge.exe","vivaldi.exe",
        "iexplore.exe","sogouexplorer.exe","360se.exe","360chrome.exe","qqbrowser.exe","360chromex.exe"};
    const QFileInfo program(path);
    return program.isAbsolute() && browsers.contains(program.fileName().toLower());
}

BrowserCommand browserCommand(const Step& step,const QString& foregroundPath,bool windows11,QString& error)
{
    const auto mode=step.parameters.value("browser");
    QString program;
    if(mode=="ie")program=windows11?"msedge.exe":"iexplore.exe";
    else if(mode=="edge" || mode=="edgeApp")program="msedge.exe";
    else if(mode=="chrome" || mode=="chromeApp")program="chrome.exe";
    else if(mode=="custom")program=step.parameters.value("browserPath").trimmed();
    else if(mode=="foreground"){
        if(!supportedBrowserPath(foregroundPath)){
            error=QStringLiteral("未识别到前台浏览器。请在浏览器窗口中触发此动作。");
            return {};
        }
        program=foregroundPath;
    }
    if(program.isEmpty()){
        error=QStringLiteral("未指定浏览器程序。");
        return {};
    }
    const auto url=QUrl(step.value,QUrl::StrictMode).toString(QUrl::FullyEncoded);
    return {program,{mode=="edgeApp" || mode=="chromeApp"?"--app="+url:url}};
}

} // namespace ap
