#include "everythingsearch.h"
#include "explorerselection.h"
#include <QDir>
#include <QElapsedTimer>
#include <QScopeGuard>
#include <QtEndian>
#include <windows.h>

namespace ap {
namespace {
// voidtools Everything SDK, ipc/everything_ipc.h. QUERY2W and LIST2 are packed.
constexpr DWORD Query2W=18, Fields=0x04|0x10|0x40, MaxRows=64;
constexpr DWORD NameAscending=1, ModifiedDescending=14;
constexpr DWORD MaxBytes=5*1024*1024;
constexpr int DeadlineMs=1800;
struct Receiver {
    DWORD cookie;
    QByteArray bytes;
    bool received=false;
};

LRESULT CALLBACK receive(HWND window, UINT message, WPARAM sender, LPARAM value)
{
    if (message!=WM_COPYDATA) return DefWindowProcW(window,message,sender,value);
    const auto data=reinterpret_cast<const COPYDATASTRUCT*>(value);
    auto* reply=reinterpret_cast<Receiver*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if (!reply || reply->received || !data || data->dwData!=reply->cookie ||
        !data->lpData || data->cbData>MaxBytes) return FALSE;
    reply->bytes=QByteArray(static_cast<const char*>(data->lpData),data->cbData);
    reply->received=true;
    return TRUE;
}

QStringList excludedParts(const QString& exclusions)
{
    QStringList parts;
    for (const auto& line:exclusions.split('\n',Qt::SkipEmptyParts)) {
        const auto path=QDir::toNativeSeparators(line.trimmed());
        if (!path.isEmpty()) parts.append(path);
    }
    return parts;
}
} // namespace

QString everythingExpression(const QString& term, const QString& condition,
                             const QString& directory, const QString& exclusions)
{
    QString prefix=condition.trimmed();
    if (prefix.contains("_current_")) {
        if (directory.isEmpty() || !QDir::isAbsolutePath(directory) || directory.contains('"')) return {};
        auto path=QDir::toNativeSeparators(directory);
        if (!path.endsWith('\\')) path+='\\';
        prefix.replace("_current_",'"'+path+'"');
    }
    auto text=prefix.isEmpty() ? term : (prefix+' '+term).trimmed();
    const auto exclude=excludedParts(exclusions);
    // Group alternatives so exclusions also apply to the left side of an OR.
    if (!exclude.isEmpty() && text.contains('|')) text='<'+text+'>';
    for (const auto& part:exclude) text+=" !path:\""+part+'"';
    return text.trimmed();
}

EverythingReply parseEverythingReply(QByteArrayView bytes, const QString& exclusions)
{
    const auto invalid=[] {return EverythingReply{{},QStringLiteral("Everything 返回的文件列表无效")};};
    if (bytes.size()<20 || bytes.size()>MaxBytes) return invalid();
    const auto word=[&](qsizetype at){return qFromLittleEndian<quint32>(bytes.data()+at);};
    const auto count=word(4), fields=word(12);
    if (count>MaxRows || count>word(0) || word(8)!=0 || !(fields&4) || (fields&~Fields) ||
        bytes.size()<20+8*count) return invalid();
    const auto exclude=excludedParts(exclusions);
    EverythingReply reply;
    for (DWORD i=0;i<count;++i) {
        const auto flags=word(20+8*i);
        const qsizetype start=word(24+8*i);
        if (start<20+8*count || start>bytes.size()-4) return invalid();
        const auto length=word(start);
        if (!length || length>32767) return invalid();
        auto pos=start+4+2*length;
        const auto trailing=2+((fields&0x10) ? 8 : 0)+((fields&0x40) ? 8 : 0);
        if (pos>bytes.size()-trailing || qFromLittleEndian<quint16>(bytes.data()+pos)) return invalid();
        QString path(length,Qt::Uninitialized);
        qFromLittleEndian<quint16>(bytes.data()+start+4,length,path.data());
        pos+=2;
        if (path.contains(QChar::Null)) return invalid();
        path=QDir::toNativeSeparators(path);
        const bool folder=(flags&3)!=0;
        if ((flags&2) && path.size()==2 && path.endsWith(':')) path+='\\';
        if (!QDir::isAbsolutePath(path) || path.startsWith(':')) continue;
        bool skip=false;
        for (const auto& part:exclude) {
            if (path.contains(part,Qt::CaseInsensitive) ||
                (folder && (path+'\\').contains(part,Qt::CaseInsensitive))) { skip=true; break; }
        }
        if (skip) continue;
        SearchFileDetails details;
        details.folder=folder;
        if (fields&0x10) {
            if (!folder) details.bytes=qFromLittleEndian<qint64>(bytes.data()+pos);
            pos+=8;
        }
        if (fields&0x40) {
            const auto ticks=qFromLittleEndian<qint64>(bytes.data()+pos);
            if (ticks>0) details.modified=QDateTime::fromMSecsSinceEpoch(ticks/10000-11644473600000LL);
        }
        auto name=path.sliced(path.lastIndexOf('\\')+1);
        if (name.isEmpty()) name=path;
        reply.files.append({name,path,folder,{},details});
    }
    return reply;
}

EverythingReply queryEverything(const QString& term, const QString& condition, const SearchExtension& settings,
                                platform::Window target, const std::shared_ptr<std::atomic_bool>& cancelled,
                                const QString& instance)
{
    if (cancelled->load()) return {};
    auto directory=condition.contains("_current_") ? explorerWorkingDirectory(target) : QString();
    if (condition.contains("_current_") && directory.isEmpty())
        return {{},QStringLiteral("请从资源管理器的文件夹中呼出搜索框")};
    const auto query=everythingExpression(term,condition,directory,settings.everythingExclusions);
    if (query.size()>32766 || query.contains(QChar::Null)) return {{},QStringLiteral("Everything 搜索条件过长或无效")};
    QString name="EVERYTHING_TASKBAR_NOTIFICATION";
    if (!instance.isEmpty()) name+="_("+instance+')';
    const auto server=FindWindowW(reinterpret_cast<LPCWSTR>(name.utf16()),nullptr);
    if (!server) return {{},QStringLiteral("未找到 Everything，请先启动本机 Everything")};

    // The reply window and its message pump live only on this worker thread.
    static std::atomic<DWORD> nextCookie{1};
    Receiver reply{nextCookie++};
    const auto window=CreateWindowExW(0,L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,GetModuleHandleW(nullptr),nullptr);
    const auto failure=[] { return EverythingReply{{},QStringLiteral("Everything 查询失败或超时")}; };
    if (!window) return failure();
    const auto cleanup=qScopeGuard([&]{ DestroyWindow(window); });
    SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(&reply));
    if (!SetWindowLongPtrW(window,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(receive))) return failure();
    // The protocol explicitly uses the low 32 bits of HWND on both architectures.
    const DWORD header[]={HandleToULong(window),reply.cookie,0,0,MaxRows,Fields,
                          settings.everythingNewest ? ModifiedDescending : NameAscending};
    QByteArray payload(reinterpret_cast<const char*>(header),sizeof(header));
    payload.append(reinterpret_cast<const char*>(query.utf16()),(query.size()+1)*2);
    COPYDATASTRUCT packet{Query2W,static_cast<DWORD>(payload.size()),payload.data()};
    DWORD_PTR accepted=0;
    QElapsedTimer clock;
    clock.start();
    if (cancelled->load()) return {};
    if (!SendMessageTimeoutW(server,WM_COPYDATA,reinterpret_cast<WPARAM>(window),reinterpret_cast<LPARAM>(&packet),
                             SMTO_ABORTIFHUNG|SMTO_ERRORONEXIT,500,&accepted) || !accepted) return failure();
    while (!reply.received) {
        if (cancelled->load()) return {};
        if (clock.elapsed()>=DeadlineMs) return failure();
        if (MsgWaitForMultipleObjectsEx(0,nullptr,40,QS_SENDMESSAGE,MWMO_INPUTAVAILABLE)==WAIT_FAILED) return failure();
        MSG message{};
        // PeekMessage dispatches nonqueued sent messages, including WM_COPYDATA.
        PeekMessageW(&message,window,WM_COPYDATA,WM_COPYDATA,PM_NOREMOVE);
    }
    return parseEverythingReply(reply.bytes,settings.everythingExclusions);
}
} // namespace ap
