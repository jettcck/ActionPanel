#include "actionstore.h"
#include "controller.h"
#include "theme.h"
#include "appversion.h"
#include "browserpipe.h"
#include <QStandardPaths>

#include <QApplication>
#include <QCommandLineParser>
#include "debuglocation.h"
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLockFile>
#include <QLocalServer>
#include <QMessageBox>
#include <QProcess>
#include <cstdio>
#include <windows.h>

namespace {
int printReply(const ap::CommandReply& reply,int code)
{
    const auto bytes=QJsonDocument(QJsonObject{{"accepted",reply.accepted},{"actionId",reply.actionId},{"error",reply.error},
        {"completed",reply.completed},{"success",reply.success},{"result",reply.result},{"timedOut",reply.timedOut}}).toJson(QJsonDocument::Compact)+'\n';
    std::fwrite(bytes.constData(),1,static_cast<size_t>(bytes.size()),stdout);std::fflush(stdout);return code;
}
}

int main(int argc, char* argv[])
{
    QApplication application(argc, argv);
    const auto launchTarget=ap::platform::foregroundWindow();
    application.setApplicationName("ActionPanel");
    application.setApplicationVersion(QStringLiteral(ACTIONPANEL_VERSION_STRING));
    application.setQuitOnLastWindowClosed(false);
    application.setWindowIcon(ap::appIcon());
    ap::applyTheme(application);
    auto parserArguments = QCoreApplication::arguments();
    int consoleWaitMilliseconds = 0;
    QString consoleWaitError;
    bool consoleWaitSeen = false;
    for (int index = 1; index < parserArguments.size();) {
        const auto argument = parserArguments.at(index);
        const bool isConsoleWait = argument == QStringLiteral("-c") ||
            (argument.startsWith(QStringLiteral("-c")) && argument.size() > 2 && argument.mid(2).contains(QRegularExpression(QStringLiteral("^\\d+$"))));
        if (!isConsoleWait) {
            ++index;
            continue;
        }
        if (consoleWaitSeen) {
            std::fputs("{\"accepted\":false,\"error\":\"重复的 -c 参数。\"}\n", stdout);
            return 2;
        }
        consoleWaitSeen = true;
        if (!ap::parseConsoleWaitOption(argument, consoleWaitMilliseconds, consoleWaitError)) {
            const auto bytes = QJsonDocument(QJsonObject{{"accepted", false}, {"error", consoleWaitError}}).toJson(QJsonDocument::Compact) + '\n';
            std::fwrite(bytes.constData(), 1, static_cast<size_t>(bytes.size()), stdout);
            return 2;
        }
        parserArguments.removeAt(index);
    }
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("本地 Windows 桌面动作面板"));
    parser.addHelpOption(); parser.addVersionOption();
    parser.addOption({"editor", QStringLiteral("启动时打开动作编辑器")});
    parser.addOption({"settings", QStringLiteral("打开软件设置")});
    parser.addOption({"hidden", QStringLiteral("启动到托盘")});
    parser.addOption({"config", QStringLiteral("使用指定 JSON 配置文件"), "path"});
    parser.addOption({"run-action",QStringLiteral("按动作 ID 或唯一名称启动，返回 JSON 受理回执"),"selector"});
    parser.addOption({"debug-action",QStringLiteral("连续调试指定动作，完成后生成并打开日志"),"selector"});
    parser.addOption({"parameters",QStringLiteral("外部动作的原始参数文本"),"text"});
    parser.addOption({"wait",QStringLiteral("等待动作完成并返回结果（1–3600 秒）"),"seconds"});
    QCommandLineOption background("background-instance");background.setFlags(QCommandLineOption::HiddenFromHelp);parser.addOption(background);
    parser.addPositionalArgument("command",QStringLiteral("[actionpanel:]runaction:或debugaction:动作ID或唯一名称?参数"),"[command]");
    parser.process(parserArguments);
    ap::ExternalCommand command;QString error;
    const auto positional=parser.positionalArguments();
    const bool explicitAction=parser.isSet("run-action")||parser.isSet("debug-action");
    const bool external=explicitAction||!positional.isEmpty();
    if(positional.size()>1||(parser.isSet("run-action")&&parser.isSet("debug-action"))||
        (!positional.isEmpty()&&(explicitAction||parser.isSet("parameters")))||
        (parser.isSet("parameters")&&!explicitAction))
        return printReply({false,{},QStringLiteral("请选择 --run-action/--debug-action 与 --parameters，或单个 runaction:/debugaction: 命令。")},2);
    if(!positional.isEmpty()){
        if(!ap::parseRunCommand(positional[0],command,error))return printReply({false,{},error},2);
    }else if(explicitAction){command={"run",parser.value(parser.isSet("debug-action")?"debug-action":"run-action"),parser.value("parameters"),0};command.debug=parser.isSet("debug-action");}
    else command.command=parser.isSet("settings")?"settings":parser.isSet("editor")?"editor":"palette";
    command.target=launchTarget;
    if(parser.isSet("wait") && consoleWaitSeen)
        return printReply({false,{},QStringLiteral("-c/-cN 不能和 --wait 同时使用。")},2);
    if(parser.isSet("wait")){
        bool ok=false;const auto seconds=parser.value("wait").toInt(&ok);
        if(!external||!ok||seconds<1||seconds>3600)return printReply({false,{},QStringLiteral("--wait 需要与动作命令一起使用，时间为 1–3600 秒。")},2);
        command.waitMilliseconds=seconds*1000;
    }
    if(consoleWaitSeen){
        if(!external)return printReply({false,{},QStringLiteral("-c/-cN 需要与动作命令一起使用。")},2);
        command.waitMilliseconds=consoleWaitMilliseconds;
    }
    ap::ExternalCommand checked;
    if(!ap::decodeCommand(ap::encodeCommand(command),checked,error))return printReply({false,{},error},2);
    const auto configPath = parser.isSet("config")
        ? QFileInfo(parser.value("config")).absoluteFilePath() : ap::ActionStore::defaultPath();
    if(command.command=="debugstep" || command.command=="debugfile"){
        QString profile;
        if(command.command=="debugfile"){
            ap::DebugFileLink link;
            if(ap::decodeDebugFile(command.selector,link))profile=link.profile;
        }else{
            ap::DebugLocation link;
            if(ap::decodeDebugStep(command.selector,link))profile=link.profile;
        }
        if(profile.isEmpty())return printReply({false,{},QStringLiteral("调试日志链接无效。")},2);
        ap::CommandReply reply;
        if(!ap::sendLocalCommand(QStringLiteral("ActionPanel-")+profile,command,reply,error))
            return printReply({false,{},QStringLiteral("请先打开生成日志的 ActionPanel 配置。")},3);
        return printReply(reply,reply.accepted?0:2);
    }
    QString protocolError;
    ap::platform::registerUriProtocol(protocolError);
    const auto serverName = QStringLiteral("ActionPanel-") + ap::commandProfileKey(configPath);
    if (!QDir().mkpath(QFileInfo(configPath).absolutePath())) {
        error=QStringLiteral("无法创建配置目录：%1").arg(configPath);
        if(external)return printReply({false,{},error},1);
        QMessageBox::critical(nullptr,"ActionPanel",error);return 1;
    }
    QLockFile lock(configPath + ".lock");
    lock.setStaleLockTime(0);
    if(external){
        // The launcher exits after acknowledgement; the tray worker remains alive.
        if(lock.tryLock(100)){
            ap::ActionStore store(configPath);ap::Document document;
            if(store.exists()&&!store.load(document,error))return printReply({false,{},error},2);
            lock.unlock();
            QProcess worker;worker.setProgram(QCoreApplication::applicationFilePath());
            worker.setArguments({"--config",configPath,"--hidden","--background-instance"});
            worker.setStandardInputFile(QProcess::nullDevice());
            worker.setStandardOutputFile(QProcess::nullDevice());worker.setStandardErrorFile(QProcess::nullDevice());
            worker.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args){
                args->inheritHandles=false;args->flags|=CREATE_NO_WINDOW;
                args->startupInfo->dwFlags&=~STARTF_USESTDHANDLES;
                args->startupInfo->hStdInput=nullptr;args->startupInfo->hStdOutput=nullptr;args->startupInfo->hStdError=nullptr;
            });
            if(!worker.startDetached())
                return printReply({false,{},QStringLiteral("后台实例启动失败。")},3);
        }
        QElapsedTimer elapsed;elapsed.start();
        do{
            ap::CommandReply reply;bool submitted=false;
            if(ap::sendLocalCommand(serverName,command,reply,error,1000,&submitted)){
                const auto code=!reply.accepted?2:reply.timedOut?5:reply.completed&&!reply.success?4:0;
                return printReply(reply,code);
            }
            // Once submitted, never retry an uncertain execution.
            if(submitted)return printReply({false,{},error},3);
            QEventLoop pause;QTimer::singleShot(50,&pause,&QEventLoop::quit);pause.exec();
        }while(elapsed.elapsed()<5000);
        return printReply({false,{},error},3);
    }
    if (!lock.tryLock(100)) {
        if(parser.isSet(background))return 0;
        ap::CommandReply reply;
        if(ap::sendLocalCommand(serverName,command,reply,error))return reply.accepted?0:2;
        QMessageBox::information(nullptr,"ActionPanel",QStringLiteral("已有实例未接受请求：%1").arg(error));return 3;
    }
    ap::Controller controller(configPath);
    if (!controller.initialize(parser.isSet("editor"), parser.isSet("hidden"), parser.isSet("settings"))) return 1;
    const auto pipe=ap::browserPipeName();
    QLockFile browserLock(QStandardPaths::writableLocation(QStandardPaths::TempLocation)+"/"+pipe+".lock");
    if (browserLock.tryLock(0)) controller.superSearchWindow().listenForBrowsers(
        pipe,QCoreApplication::applicationDirPath()+"/ActionPanelBrowserHost.exe");
    ap::LocalCommandServer server;
    QLocalServer::removeServer(serverName);
    if(!server.listenAsync(serverName,[&](const ap::ExternalCommand& request,ap::LocalCommandServer::Completion completion){return controller.executeExternalAsync(request,std::move(completion));},error)){
        QMessageBox::critical(nullptr,"ActionPanel",QStringLiteral("实例通信启动失败：%1").arg(error));return 1;
    }
    QObject::connect(&application, &QCoreApplication::aboutToQuit, &controller, &ap::Controller::shutdown);
    return application.exec();
}
