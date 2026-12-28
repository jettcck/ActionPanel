#include "browserpipe.h"
#include "appversion.h"
#include <QJsonObject>
#include <QLocalSocket>
#include <QJsonDocument>
#include <QTimer>
#include <QFileInfo>
#include <QtEndian>
#include <windows.h>

namespace {
constexpr int Limit=512*1024;

bool sendToBrowser(const QByteArray& bytes)
{
    const auto output=GetStdHandle(STD_OUTPUT_HANDLE);
    const auto size=static_cast<DWORD>(bytes.size());
    const auto length=qToLittleEndian<quint32>(size);
    DWORD written=0;
    return WriteFile(output,&length,4,&written,nullptr) && written==4 &&
           WriteFile(output,bytes.constData(),size,&written,nullptr) && written==size;
}

bool trustedServer(QLocalSocket& socket)
{
    ULONG pid=0;
    if (!GetNamedPipeServerProcessId(reinterpret_cast<HANDLE>(socket.socketDescriptor()),&pid)) return false;
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if (!process) return false;
    wchar_t path[32768];
    DWORD count=32768;
    const auto ok=QueryFullProcessImageNameW(process,0,path,&count);
    CloseHandle(process);
    return ok && QFileInfo(QString::fromWCharArray(path,count))==
        QFileInfo(QCoreApplication::applicationDirPath()+"/ActionPanel.exe");
}
}

int main(int argc,char** argv)
{
    QCoreApplication app(argc,argv);
    if (app.arguments().value(1)!="chrome-extension://odkdbapimmjcmddkdkkfpidajefeebhl/") return 2;
    // A running host can report its version even when the desktop application is offline.
    const QJsonObject ready{{"type","hostReady"},{"version",QStringLiteral(ACTIONPANEL_VERSION_STRING)}};
    if (!sendToBrowser(QJsonDocument(ready).toJson(QJsonDocument::Compact))) return 4;
    QLocalSocket socket;
    socket.setReadBufferSize(Limit+1);
    socket.connectToServer(ap::browserPipeName());
    if (!socket.waitForConnected(2000) || !trustedServer(socket)) return 3;
    const auto input=GetStdHandle(STD_INPUT_HANDLE);
    QByteArray incoming;
    QTimer read;
    const auto pump=[&] {
        // Native Messaging uses a little-endian byte count. Pipe messages use one JSON line.
        DWORD available=0;
        if (!PeekNamedPipe(input,nullptr,0,nullptr,&available,nullptr)) { app.quit(); return; }
        if (available) {
            char chunk[16384];
            DWORD count=0;
            if (!ReadFile(input,chunk,qMin<DWORD>(available,sizeof(chunk)),&count,nullptr) || !count) {
                app.quit(); return;
            }
            incoming.append(chunk,count);
        }
        while (incoming.size()>=4) {
            const auto size=qFromLittleEndian<quint32>(incoming.constData());
            if (!size || size>Limit || socket.bytesToWrite()>Limit) { app.exit(4);return; }
            if (incoming.size()<4+size) break;
            const auto obj=QJsonDocument::fromJson(incoming.mid(4,size));
            incoming.remove(0,4+size);
            if (!obj.isObject() || socket.write(obj.toJson(QJsonDocument::Compact)+'\n')<0) {app.exit(4);return;}
        }
    };
    QObject::connect(&read,&QTimer::timeout,&app,pump);
    read.start(16);
    QObject::connect(&socket,&QLocalSocket::disconnected,&app,&QCoreApplication::quit);
    const auto flush=[&] {
        while (socket.canReadLine()) {
            const auto bytes=socket.readLine(Limit+1).trimmed();
            if (bytes.isEmpty() || bytes.size()>=Limit) {app.exit(4);return;}
            if (!sendToBrowser(bytes)) {app.exit(4);return;}
        }
        if (socket.bytesAvailable()>Limit) app.exit(4);
    };
    QObject::connect(&socket,&QLocalSocket::readyRead,&app,flush);
    QTimer::singleShot(0,&app,flush);
    return app.exec();
}
