// Explicitly run on an interactive desktop. The fixture owns all test windows.
#include "platform.h"
#include <QApplication>
#include <QClipboard>
#include <QElapsedTimer>
#include <QMimeData>
#include <QProcess>
#include <QScopeGuard>
#include <QThread>
#include <cstdio>
#include <cstring>
#include <windows.h>

namespace {
enum Mode { Retry = 1, Never, ChangeFocus, Immediate, Delayed, Contended };
int mode=Never,copies=0;
int sentCopyBatches=0;
HWND alternate=nullptr;
constexpr UINT Configure=WM_APP,Count=WM_APP+1,HoldClipboard=WM_APP+2;

void renderText()
{
    constexpr wchar_t text[]=L"fixture copied selection";
    const auto memory=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,sizeof(text));
    if(!memory)return;
    auto* data=GlobalLock(memory);
    if(!data){GlobalFree(memory);return;}
    std::memcpy(data,text,sizeof(text));GlobalUnlock(memory);
    if(!SetClipboardData(CF_UNICODETEXT,memory))GlobalFree(memory);
}
LRESULT CALLBACK fixtureProc(HWND window,UINT message,WPARAM wParam,LPARAM lParam)
{
    if(message==Configure){mode=int(wParam);copies=0;SetFocus(window);return 0;}
    if(message==Count)return copies;
    if(message==HoldClipboard){
        bool opened=false;
        for(int attempt=0;attempt<60&&!opened;++attempt){
            opened=OpenClipboard(window)!=FALSE;
            if(!opened)Sleep(5);
        }
        if(opened){Sleep(static_cast<DWORD>(wParam));CloseClipboard();}
        return 0;
    }
    if(message==WM_RENDERFORMAT){if(wParam==CF_UNICODETEXT)renderText();return 0;}
    if(message==WM_KEYDOWN&&wParam=='C'&&(GetKeyState(VK_CONTROL)&0x8000)){
        ++copies;
        if(mode==ChangeFocus){SetFocus(alternate);return 0;}
        if(mode==Never||(mode==Retry&&copies==1))return 0;
        // Isolate capture retry behavior from unrelated clipboard listeners.
        // The first copy is deliberately ignored above. Later copies wait for
        // the fixture's own clipboard write instead of dropping it on contention.
        bool opened=false;
        for(int attempt=0;attempt<60&&!opened;++attempt){
            opened=OpenClipboard(window)!=FALSE;
            if(!opened)Sleep(5);
        }
        if(opened){
            EmptyClipboard();
            if(mode==Delayed)SetClipboardData(CF_UNICODETEXT,nullptr);
            else renderText();
            if(mode==Contended)Sleep(120);
            CloseClipboard();
        }else{
            std::fprintf(stderr,"Fixture clipboard write unavailable error=%lu\n",GetLastError());
        }
        return 0;
    }
    if(message==WM_DESTROY){PostQuitMessage(0);return 0;}
    return DefWindowProcW(window,message,wParam,lParam);
}
int runFixture()
{
    WNDCLASSW cls{};cls.lpfnWndProc=fixtureProc;cls.hInstance=GetModuleHandleW(nullptr);
    cls.lpszClassName=L"ActionPanelSelectionFixture";cls.hbrBackground=GetSysColorBrush(COLOR_BTNFACE);
    cls.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
    if(!RegisterClassW(&cls))return 2;
    const auto window=CreateWindowW(cls.lpszClassName,L"ActionPanel selection capture test",WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,CW_USEDEFAULT,420,160,nullptr,nullptr,cls.hInstance,nullptr);
    if(!window)return 2;
    alternate=CreateWindowW(L"STATIC",L"Isolated clipboard and focus test fixture",WS_CHILD|WS_VISIBLE|WS_TABSTOP,
        15,20,375,40,window,nullptr,cls.hInstance,nullptr);
    ShowWindow(window,SW_SHOWNORMAL);SetForegroundWindow(window);SetFocus(window);
    std::printf("%llu\n",quintptr(window));std::fflush(stdout);
    MSG message{};
    while(GetMessageW(&message,nullptr,0,0)>0){TranslateMessage(&message);DispatchMessageW(&message);}
    return 0;
}
template<typename Test>bool waitUntil(Test test,int timeout=2000)
{
    QElapsedTimer timer;timer.start();
    while(!test()){
        if(timer.elapsed()>timeout)return false;
        QCoreApplication::processEvents();QThread::msleep(5);
    }
    return true;
}
#define CHECK(test) do { if(!(test)){std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#test);return false;} } while(false)
bool checkCapture(HWND window)
{
    const auto target=quintptr(window);auto* clipboard=QApplication::clipboard();
    std::puts("Activate the ActionPanel selection capture test window.");std::fflush(stdout);
    CHECK(waitUntil([&]{return ap::platform::isForeground(target)&&ap::platform::modifiersReleased();},45000));
    const QByteArray binary=QByteArray::fromHex("0001ff020061");
    const auto writeText=[&](const QString& text){
        for(int attempt=0;attempt<20;++attempt){
            clipboard->setText(text);
            if(clipboard->text()==text)return true;
            QThread::msleep(10);
        }
        return false;
    };
    const auto prepare=[&](Mode next){
        sentCopyBatches=0;
        SendMessageW(window,Configure,next,0);
        if(!waitUntil([&]{return ap::platform::focusedControl(target)==target&&ap::platform::modifiersReleased();}))return false;
        for(int attempt=0;attempt<20;++attempt){
            auto* data=new QMimeData;data->setText("original clipboard");
            data->setData("application/x-actionpanel-fixture",binary);clipboard->setMimeData(data);
            const auto* read=clipboard->mimeData();
            if(read&&read->text()=="original clipboard"&&read->data("application/x-actionpanel-fixture")==binary)return true;
            QThread::msleep(10);
        }
        return false;
    };
    const auto preserved=[&]{return waitUntil([&]{const auto* data=clipboard->mimeData();
        return data&&data->text()=="original clipboard"&&data->data("application/x-actionpanel-fixture")==binary;});};
    const auto count=[&]{return int(SendMessageW(window,Count,0,0));};
    for(int run=0;run<10;++run){
        CHECK(prepare(Retry));
        std::fprintf(stderr,"Capture %d external=%d foreground=%d focus=%llu modifiers=%d capturing=%d\n",run,
            ap::platform::isExternalWindow(target),ap::platform::isForeground(target),
            ap::platform::focusedControl(target),ap::platform::modifiersReleased(),ap::platform::selectionCaptureInProgress());
        const auto captured=ap::platform::captureSelectedContent(target,{},600);
        std::fprintf(stderr,"Result copied=%d length=%lld restored=%d owner=%llu open=%llu\n",count(),
            static_cast<long long>(captured.text.size()),preserved(),quintptr(GetClipboardOwner()),quintptr(GetOpenClipboardWindow()));
        CHECK(captured.text=="fixture copied selection");
        CHECK(count()>=2&&count()<=3);CHECK(preserved());
    }
    std::puts("PASS 10 repeated captures retry an ignored copy and restore text/binary formats");
    CHECK(prepare(Never));
    CHECK(ap::platform::captureSelectedContent(target,{},350).text.isEmpty());
    // SendInput acceptance and delivery to a target are distinct. Verify the
    // exact number of accepted copy batches as well as the recipient's bound.
    CHECK(sentCopyBatches==3);
    CHECK(waitUntil([&]{return count()>=1;}));
    CHECK(count()<=3);CHECK(preserved());
    std::puts("PASS empty selection stops after three copy attempts");
    CHECK(prepare(Never));
    CHECK(ap::platform::captureSelectedContent(target,{},50).text.isEmpty());
    CHECK(sentCopyBatches==1);
    CHECK(waitUntil([&]{return count()==1;}));
    CHECK(waitUntil(preserved));
    std::puts("PASS short timeout does not retry");
    CHECK(prepare(Never));
    CHECK(ap::platform::captureSelectedContent(target,{},1000,[]{return true;}).text.isEmpty());
    CHECK(count()==0);CHECK(preserved());
    CHECK(sentCopyBatches==0);
    std::puts("PASS pre-cancelled capture sends no keys and preserves the clipboard");
    CHECK(prepare(Never));bool cancellationObserved=false;
    CHECK(ap::platform::captureSelectedContent(target,{},1000,[&]{
        if(count()>0)cancellationObserved=true;
        return cancellationObserved;
    }).text.isEmpty());
    CHECK(cancellationObserved);
    std::fprintf(stderr,"Cancellation copied=%d preserved=%d\n",count(),preserved());
    CHECK(count()==1);
    CHECK(preserved());
    std::puts("PASS cancellation stops retries and restores the clipboard");
    CHECK(prepare(ChangeFocus));
    CHECK(ap::platform::captureSelectedContent(target,{},600).text.isEmpty());
    CHECK(count()==1);CHECK(preserved());CHECK(ap::platform::focusedControl(target)!=target);
    std::puts("PASS changed control focus stops retries");
    CHECK(prepare(Never));
    bool changedClipboard=false,wroteClipboard=false;
    CHECK(ap::platform::captureSelectedContent(target,{},600,[&]{
        if(!changedClipboard&&count()>0){
            changedClipboard=true;wroteClipboard=writeText("user copied new content");
        }
        return false;
    }).text.isEmpty());
    CHECK(changedClipboard&&wroteClipboard);
    CHECK(count()==1);CHECK(clipboard->text()=="user copied new content");
    std::puts("PASS another clipboard owner is preserved without retry or restore");
    CHECK(prepare(Delayed));
    CHECK(ap::platform::captureSelectedContent(target,{},600).text=="fixture copied selection");
    CHECK(preserved());
    std::puts("PASS delayed clipboard rendering returns a stable snapshot");
    CHECK(prepare(Contended));
    CHECK(ap::platform::captureSelectedContent(target,{},600).text=="fixture copied selection");
    CHECK(preserved());
    std::puts("PASS clipboard contention retries advertised data before restoring");
    CHECK(prepare(Immediate));
    CHECK(PostMessageW(window,HoldClipboard,120,0));
    CHECK(waitUntil([&]{return GetOpenClipboardWindow()==window;}));
    CHECK(ap::platform::captureSelectedContent(target,{},600).text=="fixture copied selection");
    CHECK(preserved());
    std::puts("PASS clipboard contention before probe preserves the original snapshot");
    CHECK(prepare(Immediate));std::function<void()> contendedRestore;
    CHECK(ap::platform::captureSelectedContent(target,[&](auto callback){contendedRestore=callback;},600).text=="fixture copied selection");
    CHECK(bool(contendedRestore));CHECK(PostMessageW(window,HoldClipboard,120,0));
    CHECK(waitUntil([&]{return GetOpenClipboardWindow()==window;}));
    contendedRestore();CHECK(preserved());
    std::puts("PASS deferred restore waits for clipboard contention");
    CHECK(prepare(Immediate));std::function<void()> restore;
    CHECK(ap::platform::captureSelectedContent(target,[&](auto callback){restore=callback;},600).text=="fixture copied selection");
    CHECK(bool(restore));CHECK(writeText("new content after capture"));restore();
    CHECK(clipboard->text()=="new content after capture");
    std::puts("PASS deferred restore preserves a later clipboard change");
    return true;
}
}
int main(int argc,char** argv)
{
    qputenv("ACTIONPANEL_TRACE_SELECTION","1");
    QApplication app(argc,argv);
    qInstallMessageHandler([](QtMsgType,const QMessageLogContext&,const QString& message){
        if(message=="Selection copy sent")++sentCopyBatches;
        std::fprintf(stderr,"%s\n",qPrintable(message));std::fflush(stderr);
    });
    if(app.arguments().contains("--fixture"))return runFixture();
    auto* clipboard=QApplication::clipboard();QMap<QString,QByteArray> original;
    if(const auto* data=clipboard->mimeData())for(const auto& format:data->formats())original.insert(format,data->data(format));
    const auto guard=qScopeGuard([&]{auto* data=new QMimeData;for(auto it=original.cbegin();it!=original.cend();++it)data->setData(it.key(),it.value());clipboard->setMimeData(data);});
    QProcess fixture;fixture.start(app.applicationFilePath(),{"--fixture"});
    if(!fixture.waitForStarted()||!fixture.waitForReadyRead())return 2;
    const auto window=reinterpret_cast<HWND>(fixture.readLine().trimmed().toULongLong());
    DWORD pid=0;
    if(!window||!GetWindowThreadProcessId(window,&pid)||pid!=fixture.processId())return 2;
    const auto close=qScopeGuard([&]{PostMessageW(window,WM_CLOSE,0,0);if(!fixture.waitForFinished(2500)){fixture.kill();fixture.waitForFinished();}
        const auto diagnostics=fixture.readAllStandardError();
        if(!diagnostics.isEmpty())std::fprintf(stderr,"Fixture diagnostics\n%s",diagnostics.constData());});
    return checkCapture(window)?0:1;
}
