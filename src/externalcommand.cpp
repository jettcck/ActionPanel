#include "externalcommand.h"
#include "debuglocation.h"
#include <QEventLoop>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <algorithm>
#include <limits>

namespace ap {
namespace {
bool validCommand(const ExternalCommand& command, QString& error)
{
    if(command.command=="debugfile"){
        DebugFileLink link;
        if(!command.debug && command.waitMilliseconds==0 && command.parameters.isEmpty() &&
           decodeDebugFile(command.selector,link)){error.clear();return true;}
        error=QStringLiteral("调试文件链接无效。");return false;
    }
    if(command.command=="debugstep"){
        DebugLocation link;
        if(!command.debug && command.waitMilliseconds==0 && command.parameters.isEmpty() &&
           decodeDebugStep(command.selector,link)){error.clear();return true;}
        error=QStringLiteral("调试步骤链接无效。");return false;
    }
    if (command.command != "run" && command.command != "palette" && command.command != "editor"
        && command.command != "settings" && command.command != "manager"
        && command.command != "showmessage")
        error = QStringLiteral("未知实例命令。");
    else if (command.command == "run" && (command.selector.trimmed().isEmpty() || command.selector.size() > 4096))
        error = QStringLiteral("动作标识需要为 1–4096 字符。");
    else if (command.command != "showmessage" && command.selector.size() > 4096)
        error = QStringLiteral("外部命令标识超过 4096 字符。");
    else if (command.parameters.size() > 65536) error = QStringLiteral("动作参数超过 65536 字符。");
    else if (command.command == "showmessage"
        && !QStringList{QStringLiteral("info"), QStringLiteral("success"), QStringLiteral("warning"), QStringLiteral("error")}
            .contains(command.selector, Qt::CaseInsensitive))
        error = QStringLiteral("提示消息类型无效。");
    else if (command.debug&&command.command!="run") error=QStringLiteral("调试模式仅用于运行动作。");
    else if (command.waitMilliseconds<0||command.waitMilliseconds>3600000||
             (command.waitMilliseconds>0&&command.command!="run"))error=QStringLiteral("等待时间需要在 1–3600 秒内，且仅用于运行动作。");
    else { error.clear(); return true; }
    return false;
}
QByteArray encodeReply(const CommandReply& reply)
{
    auto object=QJsonObject{{"version",1},{"accepted",reply.accepted},{"actionId",reply.actionId},{"error",reply.error},
        {"completed",reply.completed},{"success",reply.success},{"result",reply.result},{"timedOut",reply.timedOut}};
    auto bytes=QJsonDocument(object).toJson(QJsonDocument::Compact)+'\n';
    if(bytes.size()>MaxCommandBytes){object["result"]="";object["success"]=false;object["error"]=QStringLiteral("动作返回值超过通信长度限制。");
        bytes=QJsonDocument(object).toJson(QJsonDocument::Compact)+'\n';}
    return bytes;
}
}
bool parseRunCommand(const QString& text, ExternalCommand& result, QString& error)
{
    if(text.startsWith("actionpanel://debugstep/") || text.startsWith("actionpanel://debugfile/")){
        ExternalCommand link{text.startsWith("actionpanel://debugfile/")?"debugfile":"debugstep",text};
        if(!validCommand(link,error))return false;
        result=std::move(link);return true;
    }
    auto value=text;
    bool uriEncoded=false;
    for (const auto& scheme : {QStringLiteral("actionpanel"), QStringLiteral("quicker")}) {
        const auto plainPrefix=scheme+QLatin1Char(':');
        const auto uriPrefix=scheme+QStringLiteral("://");
        if (value.startsWith(uriPrefix,Qt::CaseInsensitive)) {
            value=value.mid(uriPrefix.size());
            uriEncoded=true;
            break;
        }
        if (value.startsWith(plainPrefix,Qt::CaseInsensitive)) {
            value=value.mid(plainPrefix.size());
            break;
        }
    }
    while(value.startsWith(QLatin1Char('/'))) value.remove(0,1);
    if(value.startsWith(QStringLiteral("runaction/"),Qt::CaseInsensitive)) value.replace(0,10,QStringLiteral("runaction:"));
    if(value.startsWith(QStringLiteral("debugaction/"),Qt::CaseInsensitive)) value.replace(0,12,QStringLiteral("debugaction:"));
    const bool debug=value.startsWith("debugaction:",Qt::CaseInsensitive);
    ExternalCommand next;
    if (value.startsWith(QStringLiteral("exesettings:"),Qt::CaseInsensitive)) {
        next.command = "manager";
        next.selector = value.mid(12);
    } else if (value.startsWith(QStringLiteral("settings:"),Qt::CaseInsensitive)) {
        next.command = "settings";
        next.selector = value.mid(9);
    } else if (value.startsWith(QStringLiteral("showmessage:"),Qt::CaseInsensitive)) {
        next.command = "showmessage";
        const auto body = value.mid(12);
        const auto split = body.indexOf(QLatin1Char(':'));
        const auto type = split < 0 ? QString() : body.left(split);
        const auto knownTypes = {QStringLiteral("info"), QStringLiteral("success"),
            QStringLiteral("warning"), QStringLiteral("error")};
        if (split < 0 || std::none_of(knownTypes.begin(), knownTypes.end(),
                [&type](const QString& candidate) { return type.compare(candidate, Qt::CaseInsensitive) == 0; })) {
            next.selector = QStringLiteral("info");
            next.parameters = body;
        } else {
            next.selector = type;
            next.parameters = body.mid(split + 1);
        }
    } else {
        if (!debug&&!value.startsWith("runaction:", Qt::CaseInsensitive)) {
            error = QStringLiteral("外部命令应以 runaction:、debugaction:、exesettings:、settings: 或 showmessage: 开头。");
            return false;
        }
        const auto body = value.mid(debug?12:10);
        auto split = body.indexOf('?');
        if (split < 0) split = body.indexOf(' ');
        next.command = "run";
        next.debug=debug;
        next.selector = split < 0 ? body : body.left(split);
        next.parameters = split < 0 ? QString() : body.mid(split + 1);
    }
    if (uriEncoded) {
        next.selector=QUrl::fromPercentEncoding(next.selector.toUtf8());
        next.parameters=QUrl::fromPercentEncoding(next.parameters.toUtf8());
    }
    if (!validCommand(next,error)) return false;
    result = std::move(next); return true;
}
bool parseConsoleWaitOption(const QString& option, int& waitMilliseconds, QString& error)
{
    if (option == QStringLiteral("-c")) {
        waitMilliseconds = 20 * 1000;
        error.clear();
        return true;
    }
    if (!option.startsWith(QStringLiteral("-c")) || option.size() == 2) {
        error = QStringLiteral("控制台等待参数应为 -c 或 -cN。\n");
        return false;
    }
    bool ok = false;
    const auto seconds = option.mid(2).toInt(&ok);
    if (!ok || seconds < 1 || seconds > 3600) {
        error = QStringLiteral("-cN 中的 N 需要为 1–3600 秒。\n");
        return false;
    }
    waitMilliseconds = seconds * 1000;
    error.clear();
    return true;
}
QByteArray encodeCommand(const ExternalCommand& command)
{
    return QJsonDocument(QJsonObject{{"version",1},{"command",command.command},{"selector",command.selector},
        {"parameters",command.parameters},{"target",QString::number(command.target,16)},
        {"waitMilliseconds",command.waitMilliseconds},{"debug",command.debug}}).toJson(QJsonDocument::Compact)+'\n';
}
bool decodeCommand(const QByteArray& bytes,ExternalCommand& command,QString& error)
{
    if (bytes.size()>MaxCommandBytes) { error=QStringLiteral("实例请求超过长度限制。"); return false; }
    QJsonParseError parseError;const auto json=QJsonDocument::fromJson(bytes,&parseError);
    if (parseError.error!=QJsonParseError::NoError||!json.isObject()) { error=QStringLiteral("实例请求不是有效 JSON 对象。"); return false; }
    const auto object=json.object();
    if (object.value("version")!=QJsonValue(1)) { error=QStringLiteral("实例协议版本不支持。"); return false; }
    for (const auto* field:{"command","selector","parameters","target"}) if (!object.value(field).isString()) {
        error=QStringLiteral("实例字段类型无效：%1").arg(QString::fromLatin1(field));return false;
    }
    bool ok=false;const auto target=object.value("target").toString().toULongLong(&ok,16);
    if (!ok||target>std::numeric_limits<platform::Window>::max()) { error=QStringLiteral("目标窗口标识无效。");return false; }
    ExternalCommand next{object.value("command").toString(),object.value("selector").toString(),object.value("parameters").toString(),static_cast<platform::Window>(target)};
    if(object.contains("waitMilliseconds")){
        const auto wait=object.value("waitMilliseconds");const auto milliseconds=wait.toInt(-1);
        if(!wait.isDouble()||wait.toDouble()!=milliseconds){error=QStringLiteral("等待时间需要整数毫秒。");return false;}
        next.waitMilliseconds=milliseconds;
    }
    if(object.contains("debug")){
        if(!object.value("debug").isBool()){error=QStringLiteral("调试模式需要布尔值。");return false;}
        next.debug=object.value("debug").toBool();
    }
    if (!validCommand(next,error)) return false;
    command=std::move(next);return true;
}
LocalCommandServer::LocalCommandServer(QObject* parent):QObject(parent)
{
    server_.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&server_,&QLocalServer::newConnection,this,[this]{
        while (auto* socket=server_.nextPendingConnection()) {
            socket->setReadBufferSize(MaxCommandBytes+1);
            auto* deadline=new QTimer(socket);deadline->setSingleShot(true);deadline->start(3000);
            const auto respond=[guard=QPointer<QLocalSocket>(socket),deadline](const CommandReply& reply){
                if (!guard||guard->property("replied").toBool()) return;
                guard->setProperty("replied",true);deadline->stop();
                guard->write(encodeReply(reply));guard->disconnectFromServer();
            };
            const auto read=[this,socket,respond,deadline]{
                if (socket->property("replied").toBool()||socket->property("dispatched").toBool()) return;
                if (socket->bytesAvailable()>MaxCommandBytes) { respond({false,{},QStringLiteral("实例请求超过长度限制。")});return; }
                if (!socket->canReadLine()) return;
                socket->setProperty("dispatched",true);deadline->stop();
                ExternalCommand command;QString error;
                if (!decodeCommand(socket->readLine(MaxCommandBytes+1),command,error)) respond({false,{},error});
                else {
                    const auto reply=handler_(command,respond);
                    if(!reply.accepted||command.waitMilliseconds==0)respond(reply);
                    else if(!socket->property("replied").toBool()){
                        socket->setProperty("waitingActionId",reply.actionId);deadline->start(command.waitMilliseconds);
                    }
                }
            };
            connect(socket,&QLocalSocket::readyRead,this,read);
            connect(deadline,&QTimer::timeout,this,[respond,socket]{
                if(socket->property("dispatched").toBool())respond({true,socket->property("waitingActionId").toString(),QStringLiteral("等待动作完成超时；动作继续运行。"),false,false,{},true});
                else respond({false,{},QStringLiteral("实例请求接收超时。")});
            });
            connect(socket,&QLocalSocket::disconnected,socket,&QObject::deleteLater);
            read();
        }
    });
}
bool LocalCommandServer::listen(const QString& name,Handler handler,QString& error)
{
    return listenAsync(name,[handler=std::move(handler)](const ExternalCommand& command,Completion){return handler(command);},error);
}
bool LocalCommandServer::listenAsync(const QString& name,AsyncHandler handler,QString& error)
{
    if(server_.isListening()){error=QStringLiteral("实例服务已在监听。");return false;}
    if (!server_.listen(name)) {error=server_.errorString();return false;}
    handler_=std::move(handler);
    error.clear();return true;
}
bool sendLocalCommand(const QString& name,const ExternalCommand& command,CommandReply& reply,QString& error,int timeoutMs,bool* submitted)
{
    if(submitted)*submitted=false;
    if (!validCommand(command,error)) return false;
    QLocalSocket socket;socket.setReadBufferSize(MaxCommandBytes+1);
    QEventLoop loop;QTimer deadline;deadline.setSingleShot(true);
    QByteArray response;bool complete=false,finished=false;
    const auto finish=[&]{finished=true;loop.quit();};
    QObject::connect(&socket,&QLocalSocket::connected,&loop,[&]{if(submitted)*submitted=true;socket.write(encodeCommand(command));});
    const auto read=[&]{
        if (socket.bytesAvailable()>MaxCommandBytes) {error=QStringLiteral("实例回执超过长度限制。");finish();return;}
        if (socket.canReadLine()) {response=socket.readLine(MaxCommandBytes+1);complete=true;finish();}
    };
    QObject::connect(&socket,&QLocalSocket::readyRead,&loop,read);
    QObject::connect(&socket,&QLocalSocket::disconnected,&loop,[&]{read();finish();});
    QObject::connect(&socket,&QLocalSocket::errorOccurred,&loop,[&](QLocalSocket::LocalSocketError){error=socket.errorString();finish();});
    QObject::connect(&deadline,&QTimer::timeout,&loop,[&]{error=QStringLiteral("等待实例回执超时。");finish();});
    deadline.start(timeoutMs+command.waitMilliseconds);socket.connectToServer(name);
    // Windows may emit a connection error synchronously, before the loop starts.
    if(!finished)loop.exec();
    if (!complete) {if(error.isEmpty())error=QStringLiteral("实例未返回完整回执。");return false;}
    QJsonParseError parseError;const auto json=QJsonDocument::fromJson(response,&parseError);const auto object=json.object();
    if (parseError.error!=QJsonParseError::NoError||!json.isObject()||object.value("version")!=QJsonValue(1)||
        !object.value("accepted").isBool()||!object.value("actionId").isString()||!object.value("error").isString()) {
        error=QStringLiteral("实例返回了无效回执。");return false;
    }
    reply={object.value("accepted").toBool(),object.value("actionId").toString(),object.value("error").toString()};
    if(command.waitMilliseconds>0){
        for(const auto* field:{"completed","success","timedOut"})if(!object.value(field).isBool()){error=QStringLiteral("实例缺少动作完成状态。");return false;}
        if(!object.value("result").isString()){error=QStringLiteral("实例缺少动作返回值。");return false;}
        reply.completed=object.value("completed").toBool();reply.success=object.value("success").toBool();
        reply.timedOut=object.value("timedOut").toBool();reply.result=object.value("result").toString();
    }
    error.clear();return true;
}
} // namespace ap
