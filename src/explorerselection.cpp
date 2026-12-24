#include "explorerselection.h"
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <memory>
#include <windows.h>
#include <comdef.h>
#include <exdisp.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <servprov.h>
#include <wrl/client.h>
#include <icu.h>

namespace ap {
namespace {
using Microsoft::WRL::ComPtr;
struct Rule {
    enum Kind { Name,Path,Regex,Pinyin } kind=Name;
    QString text;
    QRegularExpression expression;
};
QString compact(const QString& source)
{
    QString result;
    for(const auto ch:source.toCaseFolded())if(ch.isLetterOrNumber())result+=ch;
    return result;
}
class Transliterator {
public:
    Transliterator() {
        library=LoadLibraryExW(L"icu.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!library)return;
        open=reinterpret_cast<decltype(open)>(GetProcAddress(library,"utrans_openU"));
        convert=reinterpret_cast<decltype(convert)>(GetProcAddress(library,"utrans_transUChars"));
        close=reinterpret_cast<decltype(close)>(GetProcAddress(library,"utrans_close"));
        if(!open||!convert||!close)return;
        const QString id=QStringLiteral("Han-Latin; Latin-ASCII; Lower()");
        UErrorCode status=U_ZERO_ERROR;
        handle=open(reinterpret_cast<const UChar*>(id.utf16()),static_cast<int32_t>(id.size()),UTRANS_FORWARD,nullptr,0,nullptr,&status);
        if(U_FAILURE(status)&&handle){close(handle);handle=nullptr;}
    }
    ~Transliterator(){if(handle)close(handle);if(library)FreeLibrary(library);}
    bool available()const{return handle!=nullptr;}
    bool keys(const QString& name,QString& full,QString& initials,QString& error)const {
        full.clear();initials.clear();
        for(const char32_t code:name.toUcs4()){
            const auto original=QString::fromUcs4(&code,1);
            QString buffer=original;buffer.resize(128);
            int32_t length=static_cast<int32_t>(original.size()),limit=length;UErrorCode status=U_ZERO_ERROR;
            convert(handle,reinterpret_cast<UChar*>(buffer.data()),&length,static_cast<int32_t>(buffer.size()),0,&limit,&status);
            if(U_FAILURE(status)){error=QStringLiteral("拼音转换失败。");return false;}
            buffer.resize(length);const auto word=compact(buffer);full+=word;
            if(code<128)initials+=word;else if(!word.isEmpty())initials+=word.front();
        }
        return true;
    }
private:
    HMODULE library=nullptr;
    decltype(&utrans_openU) open=nullptr;
    decltype(&utrans_transUChars) convert=nullptr;
    decltype(&utrans_close) close=nullptr;
    UTransliterator* handle=nullptr;
};
bool cancelledNow(const std::function<bool()>& cancelled,QString& error)
{
    if(cancelled&&cancelled()){error=QStringLiteral("操作已取消。");return true;}return false;
}
bool shellError(HRESULT status,QString& error)
{
    error=QStringLiteral("设置资源管理器选区失败（0x%1）。").arg(static_cast<quint32>(status),8,16,QChar('0'));return false;
}

// The palette may own the foreground by now. Resolve only the original window.
ComPtr<IDispatch> explorerBrowser(IShellWindows* windows, HWND root, bool requireVisibleView,
                                  const std::function<bool()>& cancelled = {})
{
    long total = 0;
    windows->get_Count(&total);
    for (long index = 0; index < total; ++index) {
        if (cancelled && cancelled()) return {};
        VARIANT item;
        VariantInit(&item);
        V_VT(&item) = VT_I4;
        V_I4(&item) = index;
        ComPtr<IDispatch> dispatch;
        ComPtr<IWebBrowser2> browser;
        if (FAILED(windows->Item(item, &dispatch)) || !dispatch || FAILED(dispatch.As(&browser))) continue;
        SHANDLE_PTR value = 0;
        if (FAILED(browser->get_HWND(&value)) || reinterpret_cast<HWND>(value) != root) continue;
        if (requireVisibleView) {
            // Several Explorer tabs can share an HWND on Windows 11.
            ComPtr<IServiceProvider> provider;
            ComPtr<IShellBrowser> shell;
            ComPtr<IShellView> view;
            HWND pane = nullptr;
            if (FAILED(dispatch.As(&provider)) ||
                FAILED(provider->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(&shell))) ||
                FAILED(shell->QueryActiveShellView(&view)) || !view ||
                FAILED(view->GetWindow(&pane)) || !IsWindowVisible(pane) ||
                GetAncestor(pane, GA_ROOT) != root) continue;
        }
        return dispatch;
    }
    return {};
}
}
QString explorerWorkingDirectory(platform::Window target)
{
    const auto root = GetAncestor(reinterpret_cast<HWND>(target), GA_ROOT);
    wchar_t name[128]{};
    if (!root || !GetClassNameW(root, name, 128) ||
        (wcscmp(name, L"CabinetWClass") && wcscmp(name, L"ExploreWClass"))) return {};
    const auto initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(initialized) && initialized != RPC_E_CHANGED_MODE) return {};
    struct Apartment { bool release; ~Apartment() { if (release) CoUninitialize(); } } apartment{SUCCEEDED(initialized)};
    ComPtr<IShellWindows> windows;
    if (FAILED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&windows)))) return {};
    auto selected = explorerBrowser(windows.Get(), root, true);
    ComPtr<IWebBrowser2> browser;
    if (!selected || FAILED(selected.As(&browser))) return {};
    BSTR location = nullptr;
    if (FAILED(browser->get_LocationURL(&location)) || !location) return {};
    const QUrl url(QString::fromWCharArray(location, SysStringLen(location)));
    SysFreeString(location);
    if (!url.isValid() || !url.isLocalFile()) return {};
    const QFileInfo folder(url.toLocalFile());
    return folder.isAbsolute() && folder.isDir() ? folder.absoluteFilePath() : QString();
}

QStringList copiedSelectionPaths(const platform::SelectionCaptureResult& capture,const QString& directory)
{
    QStringList result;QSet<QString> seen;
    const auto append=[&](const QString& path){
        const auto normalized=QDir::cleanPath(QDir::fromNativeSeparators(path));
        if(!normalized.isEmpty()&&!seen.contains(normalized.toCaseFolded())){seen.insert(normalized.toCaseFolded());result.append(normalized);}
    };
    if(!capture.urls.isEmpty()){
        for(const auto& url:capture.urls)if(url.isLocalFile())append(url.toLocalFile());
        return result;
    }
    const bool hasDirectory=!directory.isEmpty()&&QFileInfo(directory).isAbsolute()&&QFileInfo(directory).isDir();
    auto text=capture.text;
    while(text.endsWith(QChar(0)))text.chop(1);
    if(text.contains(QChar(0)))return {};
    for(auto line:text.split(QRegularExpression("[\\r\\n]+"),Qt::SkipEmptyParts)){
        line=line.trimmed();if(line.isEmpty())continue;
        if(line.startsWith('"')&&line.endsWith('"')&&line.size()>=2)line=line.mid(1,line.size()-2);
        if(line.startsWith("file:",Qt::CaseInsensitive)){
            const QUrl url(line);if(!url.isLocalFile())return {};line=url.toLocalFile();
        }
        line=QDir::fromNativeSeparators(line);
        if(!QFileInfo(line).isAbsolute()){
            // A copied bare name needs a verified manager directory. Never use our working directory.
            if(!hasDirectory||line=="."||line==".."||line.contains('/')||line.contains(':'))return {};
            line=QDir(directory).filePath(line);
        }
        const QFileInfo info(line);if(!info.exists()||(!info.isFile()&&!info.isDir()))return {};
        append(info.absoluteFilePath());
    }
    return result;
}
bool matchExplorerSelectionRules(const QString& source,const QStringList& available,QStringList& matched,
                                QString& error,const std::function<bool()>& cancelled)
{
    matched.clear();error.clear();if(cancelledNow(cancelled,error))return false;
    QVector<Rule> rules;bool needsPinyin=false;
    for(auto line:source.split(QRegularExpression("[\\r\\n]+"),Qt::SkipEmptyParts)){
        line=line.trimmed();if(line.isEmpty())continue;Rule rule;
        if(line.startsWith("regex:",Qt::CaseInsensitive)){
            rule.kind=Rule::Regex;rule.expression=QRegularExpression(line.mid(6));
            if(!rule.expression.isValid()){error=QStringLiteral("文件名正则表达式无效：%1").arg(rule.expression.errorString());return false;}
        }else if(line.startsWith("pinyin:",Qt::CaseInsensitive)){
            rule.kind=Rule::Pinyin;rule.text=compact(line.mid(7));needsPinyin=true;
            if(rule.text.isEmpty()){error=QStringLiteral("拼音筛选词不能为空。");return false;}
        }else{
            rule.kind=line.contains('/')||line.contains('\\')?Rule::Path:Rule::Name;
            rule.text=rule.kind==Rule::Path?QDir::cleanPath(QDir::fromNativeSeparators(line)):line;
        }
        rules.append(std::move(rule));
    }
    std::unique_ptr<Transliterator> transliterator;
    if(needsPinyin){
        transliterator=std::make_unique<Transliterator>();
        if(!transliterator->available()){error=QStringLiteral("系统 ICU 拼音服务不可用。");return false;}
    }
    QStringList result;QSet<QString> seen;
    for(const auto& path:available){
        if(cancelledNow(cancelled,error))return false;
        const auto normalized=QDir::cleanPath(QDir::fromNativeSeparators(path)),name=QFileInfo(normalized).fileName();
        QString full,initials;bool converted=false,hit=false;
        for(const auto& rule:rules){
            if(rule.kind==Rule::Name)hit=name.compare(rule.text,Qt::CaseInsensitive)==0;
            else if(rule.kind==Rule::Path)hit=normalized.compare(rule.text,Qt::CaseInsensitive)==0;
            else if(rule.kind==Rule::Regex)hit=rule.expression.match(name).hasMatch();
            else{
                if(!converted){if(!transliterator->keys(name,full,initials,error))return false;converted=true;}
                hit=compact(name).contains(rule.text)||full.contains(rule.text)||initials.contains(rule.text);
            }
            if(hit)break;
        }
        if(hit&&!seen.contains(normalized.toCaseFolded())){seen.insert(normalized.toCaseFolded());result.append(normalized);}
    }
    if(cancelledNow(cancelled,error))return false;
    matched=std::move(result);return true;
}
bool setExplorerSelection(platform::Window target,const QString& rules,int& count,QString& error,const std::function<bool()>& cancelled)
{
    error.clear();if(cancelledNow(cancelled,error))return false;
    QStringList validation;
    if(!matchExplorerSelectionRules(rules,{},validation,error,cancelled))return false;
    const auto hwnd=reinterpret_cast<HWND>(target);
    if(!hwnd||!IsWindow(hwnd)){error=QStringLiteral("目标资源管理器窗口无效。");return false;}
    const auto root=GetAncestor(hwnd,GA_ROOT);
    const auto initialized=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if(FAILED(initialized)&&initialized!=RPC_E_CHANGED_MODE)return shellError(initialized,error);
    struct Apartment { bool release;~Apartment(){if(release)CoUninitialize();} } apartment{SUCCEEDED(initialized)};
    ComPtr<IShellWindows> windows;auto status=CoCreateInstance(CLSID_ShellWindows,nullptr,CLSCTX_LOCAL_SERVER,IID_PPV_ARGS(&windows));
    if(FAILED(status))return shellError(status,error);
    ComPtr<IDispatch> selected;
    if(platform::windowSurface(reinterpret_cast<platform::Window>(root))=="desktop"){
        VARIANT location,unused;VariantInit(&location);VariantInit(&unused);
        V_VT(&location)=VT_I4;V_I4(&location)=CSIDL_DESKTOP;long desktop=0;
        windows->FindWindowSW(&location,&unused,SWC_DESKTOP,&desktop,SWFO_NEEDDISPATCH,&selected);
    }else{
        selected = explorerBrowser(windows.Get(), root, false, [&] { return cancelledNow(cancelled, error); });
        if (!error.isEmpty()) return false;
    }
    if(!selected){error=QStringLiteral("目标窗口没有可用的资源管理器视图。");return false;}
    ComPtr<IServiceProvider> provider;ComPtr<IShellBrowser> browser;ComPtr<IShellView> view;ComPtr<IFolderView2> folder;
    if(FAILED(status=selected.As(&provider))||FAILED(status=provider->QueryService(SID_STopLevelBrowser,IID_PPV_ARGS(&browser)))
        ||FAILED(status=browser->QueryActiveShellView(&view))||FAILED(status=view.As(&folder)))return shellError(status,error);
    ComPtr<IShellItemArray> items;status=folder->Items(SVGIO_ALLVIEW,IID_PPV_ARGS(&items));
    if(FAILED(status))return shellError(status,error);
    DWORD total=0;
    if(items&&FAILED(status=items->GetCount(&total)))return shellError(status,error);
    struct ItemIdDeleter{void operator()(ITEMIDLIST* item)const{CoTaskMemFree(item);}};
    QVector<std::shared_ptr<ITEMIDLIST>> ids;QStringList paths;
    for(DWORD index=0;index<total;++index){
        if(cancelledNow(cancelled,error))return false;
        ComPtr<IShellItem> item;if(FAILED(status=items->GetItemAt(index,&item)))return shellError(status,error);
        PWSTR path=nullptr;
        if(FAILED(item->GetDisplayName(SIGDN_FILESYSPATH,&path))||!path)continue;
        const QString text=QDir::fromNativeSeparators(QString::fromWCharArray(path));CoTaskMemFree(path);
        PIDLIST_ABSOLUTE id=nullptr;
        if(FAILED(status=SHGetIDListFromObject(item.Get(),&id)))return shellError(status,error);
        paths.append(text);ids.append(std::shared_ptr<ITEMIDLIST>(reinterpret_cast<ITEMIDLIST*>(id),ItemIdDeleter{}));
    }
    QStringList matches;if(!matchExplorerSelectionRules(rules,paths,matches,error,cancelled))return false;
    QSet<QString> wanted;for(const auto& match:matches)wanted.insert(match.toCaseFolded());
    QVector<LPCITEMIDLIST> children;
    for(qsizetype index=0;index<paths.size();++index)
        if(wanted.contains(QDir::cleanPath(paths[index]).toCaseFolded()))children.append(reinterpret_cast<LPCITEMIDLIST>(ILFindLastID(ids[index].get())));
    ComPtr<IShellItemArray> previous;
    status=folder->Items(SVGIO_SELECTION,IID_PPV_ARGS(&previous));
    if(FAILED(status)&&status!=HRESULT_FROM_WIN32(ERROR_NOT_FOUND))return shellError(status,error);
    DWORD previousCount=0;
    if(previous&&FAILED(status=previous->GetCount(&previousCount)))return shellError(status,error);
    QVector<std::shared_ptr<ITEMIDLIST>> previousIds;QVector<LPCITEMIDLIST> previousChildren;
    for(DWORD index=0;index<previousCount;++index){
        ComPtr<IShellItem> item;PIDLIST_ABSOLUTE id=nullptr;
        if(FAILED(status=previous->GetItemAt(index,&item))||FAILED(status=SHGetIDListFromObject(item.Get(),&id)))return shellError(status,error);
        previousIds.append(std::shared_ptr<ITEMIDLIST>(reinterpret_cast<ITEMIDLIST*>(id),ItemIdDeleter{}));
        previousChildren.append(reinterpret_cast<LPCITEMIDLIST>(ILFindLastID(id)));
    }
    if(cancelledNow(cancelled,error))return false;
    // SVSI_DESELECTOTHERS on the batch call clears each earlier selected item.
    // Clear once, then apply the full batch without that flag.
    status=view->SelectItem(nullptr,SVSI_DESELECTOTHERS);
    if(FAILED(status))return shellError(status,error);
    const auto restore=[&]{
        auto restored=view->SelectItem(nullptr,SVSI_DESELECTOTHERS);
        if(SUCCEEDED(restored)&&!previousChildren.isEmpty())restored=folder->SelectAndPositionItems(
            static_cast<UINT>(previousChildren.size()),previousChildren.data(),nullptr,SVSI_SELECT);
        if(FAILED(restored))error+=QStringLiteral(" 原选区恢复失败（0x%1）。").arg(static_cast<quint32>(restored),8,16,QChar('0'));
    };
    if(!children.isEmpty())status=folder->SelectAndPositionItems(static_cast<UINT>(children.size()),children.data(),nullptr,SVSI_SELECT|SVSI_ENSUREVISIBLE);
    if(FAILED(status)){shellError(status,error);restore();return false;}
    int selectedCount=0;
    if(FAILED(status=folder->ItemCount(SVGIO_SELECTION,&selectedCount))){shellError(status,error);restore();return false;}
    count=selectedCount;return true;
}
}
