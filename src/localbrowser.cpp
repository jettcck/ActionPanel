#include "localbrowser.h"
#include "urlbrowser.h"
#include <QApplication>
#include <QScreen>
#include <QThread>
#include <QWidget>
#include <windows.h>
#include <ole2.h>
#include <exdisp.h>
#include <wrl/client.h>

namespace ap {
using Microsoft::WRL::ComPtr;

struct LocalBrowserHost::Native {
    HRESULT ole=OleInitialize(nullptr);
    HWND window=nullptr;
    ComPtr<IWebBrowser2> browser;

    ~Native()
    {
        if(browser)browser->Stop();
        browser.Reset();
        if(window && IsWindow(window))DestroyWindow(window);
        if(SUCCEEDED(ole))OleUninitialize();
    }
};

LocalBrowserHost::LocalBrowserHost()=default;
LocalBrowserHost::~LocalBrowserHost()=default;

bool LocalBrowserHost::navigate(quintptr parent,const QUrl& url,QString& error)
{
    auto* owner=reinterpret_cast<HWND>(parent);
    if(!IsWindow(owner) || GetWindowThreadProcessId(owner,nullptr)!=GetCurrentThreadId() ||
       !url.isValid() || url.host().isEmpty() || (url.scheme()!="https" && url.scheme()!="http")){
        error=QStringLiteral("需要有效的窗口和 HTTP(S) 网址。");
        return false;
    }
    // AtlAxWin registers a process-wide window class. Keep its module loaded.
    static const auto atl=LoadLibraryExW(L"atl.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    using Initialize=BOOL (WINAPI*)();
    using GetControl=HRESULT (WINAPI*)(HWND,IUnknown**);
    static const auto init=atl?reinterpret_cast<Initialize>(GetProcAddress(atl,"AtlAxWinInit")):nullptr;
    static const auto control=atl?reinterpret_cast<GetControl>(GetProcAddress(atl,"AtlAxGetControl")):nullptr;
    auto next=std::make_unique<Native>();
    if(FAILED(next->ole) || !init || !control || !init()){
        error=QStringLiteral("系统不支持本地浏览器窗口，请选择其他浏览器。");
        return false;
    }
    RECT area{};
    GetClientRect(owner,&area);
    next->window=CreateWindowExW(0,L"AtlAxWin",L"Shell.Explorer.2",WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS,
                                0,0,area.right,area.bottom,owner,nullptr,GetModuleHandleW(nullptr),nullptr);
    ComPtr<IUnknown> host;
    if(!next->window || FAILED(control(next->window,&host)) || !host || FAILED(host.As(&next->browser))){
        error=QStringLiteral("系统没有可用的 IE 网页控件，请改用 Edge 或系统默认浏览器。");
        return false;
    }
    next->browser->put_Silent(VARIANT_TRUE);
    const auto address=url.toString(QUrl::FullyEncoded).toStdWString();
    auto* target=SysAllocString(address.c_str());
    VARIANT empty{};
    const auto result=target?next->browser->Navigate(target,&empty,&empty,&empty,&empty):E_OUTOFMEMORY;
    SysFreeString(target);
    if(FAILED(result)){
        error=QStringLiteral("本地浏览器无法打开该网页。");
        return false;
    }
    native_=std::move(next);
    return true;
}

void LocalBrowserHost::resize()
{
    if(!native_ || !IsWindow(native_->window))return;
    RECT area{};
    if(GetClientRect(GetParent(native_->window),&area))
        MoveWindow(native_->window,0,0,area.right,area.bottom,TRUE);
}

namespace {
class LocalBrowserWindow final : public QWidget {
public:
    LocalBrowserHost host;
    void resizeEvent(QResizeEvent* event) override
    {
        QWidget::resizeEvent(event);
        host.resize();
    }
};
}

bool openLocalBrowser(const QUrl& url,QString& error)
{
    if(!QThread::isMainThread() || QGuiApplication::platformName()!="windows"){
        error=QStringLiteral("本地浏览器需要 Windows 桌面主窗口。");
        return false;
    }
    auto window=std::make_unique<LocalBrowserWindow>();
    window->setObjectName("localBrowserWindow");
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->setWindowTitle(url.host()+QStringLiteral(" · 本地浏览器窗口"));
    window->resize(QSize(1040,740).boundedTo(window->screen()->availableGeometry().size()*0.9));
    if(!window->host.navigate(quintptr(window->winId()),url,error))return false;
    QObject::connect(qApp,&QCoreApplication::aboutToQuit,window.get(),&QWidget::close);
    window->show();
    window.release();
    return true;
}

} // namespace ap
