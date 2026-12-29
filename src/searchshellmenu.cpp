#include "searchshellmenu.h"
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMenu>
#include <QPointer>
#include <QStyle>
#include <QTimer>
#include <QScreen>
#include <memory>
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wrl/client.h>

namespace ap {
namespace {
using Microsoft::WRL::ComPtr;
using Report = std::function<void(const QString&)>;
constexpr UINT firstId=1;
constexpr UINT lastId=0x7fff;

// Keep the Shell provider and its HMENU alive for the same lifetime as
// the actions referring to the command offsets returned by QueryContextMenu.
struct ShellCommands {
    const HRESULT apartment=OleInitialize(nullptr);
    ComPtr<IContextMenu> context;
    ComPtr<IContextMenu2> messages;
    HMENU menu=nullptr;
    UINT limit=0;
    QPointer<QWidget> owner;
    QString path;
    Report report;
    std::function<void()> copyFallback;

    ~ShellCommands()
    {
        if (menu) DestroyMenu(menu);
        messages.Reset();
        context.Reset();
        if (SUCCEEDED(apartment)) OleUninitialize();
    }

    bool load()
    {
        if (FAILED(apartment) || !owner) return false;
        const auto native=QDir::toNativeSeparators(path).toStdWString();
        ComPtr<IShellItem> item;
        if (FAILED(SHCreateItemFromParsingName(native.c_str(),nullptr,IID_PPV_ARGS(&item)))) return false;
        if (FAILED(item->BindToHandler(nullptr,BHID_SFUIObject,IID_PPV_ARGS(&context)))) return false;
        // Limit this in-process menu to the standard Windows file operations.
        menu=CreatePopupMenu();
        if (!menu) return false;
        const HRESULT result=context->QueryContextMenu(menu,0,firstId,lastId,CMF_NOVERBS);
        if (FAILED(result)) return false;
        limit=firstId+HRESULT_CODE(result);
        context.As(&messages);
        return true;
    }

    void invoke(UINT id, bool copy) const
    {
        if (!owner || id<firstId || id>=limit) return;
        if (!QFileInfo::exists(path)) {
            report(QStringLiteral("目标已不存在，未执行资源管理器命令。"));
            return;
        }
        const auto directory=QDir::toNativeSeparators(QFileInfo(path).absolutePath()).toStdWString();
        CMINVOKECOMMANDINFOEX command{};
        command.cbSize=sizeof(command);
        command.fMask=CMIC_MASK_UNICODE;
        if (copy) command.fMask|=CMIC_MASK_NOASYNC;
        command.hwnd=reinterpret_cast<HWND>(owner->winId());
        command.lpVerb=MAKEINTRESOURCEA(id-firstId);
        command.lpVerbW=MAKEINTRESOURCEW(id-firstId);
        command.lpDirectoryW=directory.c_str();
        command.nShow=SW_SHOWNORMAL;
        const auto previous=GetClipboardOwner();
        const auto seq=GetClipboardSequenceNumber();
        const auto result=context->InvokeCommand(reinterpret_cast<LPCMINVOKECOMMANDINFO>(&command));
        // A Shell copy can report success while a busy clipboard still holds
        // its previous item. Only fall back for a confirmed, unchanged copy.
        if (copy && owner && result==S_OK && seq==GetClipboardSequenceNumber() &&
            previous==GetClipboardOwner()) {
            copyFallback();
            return;
        }
        if (owner && FAILED(result) && result!=HRESULT_FROM_WIN32(ERROR_CANCELLED) && result!=E_ABORT)
            report(QStringLiteral("资源管理器命令执行失败。"));
    }
};

void resetMenu(QMenu* menu)
{
    menu->clear();
    qDeleteAll(menu->findChildren<QMenu*>(QString(),Qt::FindDirectChildrenOnly));
}

void populate(QMenu* target, HMENU source, const std::shared_ptr<ShellCommands>& commands)
{
    const int count=GetMenuItemCount(source);
    bool separator=false;
    for (int index=0;index<count;++index) {
        MENUITEMINFOW item{};
        item.cbSize=sizeof(item);
        item.fMask=MIIM_FTYPE|MIIM_STATE|MIIM_ID|MIIM_SUBMENU|MIIM_STRING;
        if (!GetMenuItemInfoW(source,index,TRUE,&item)) continue;
        if (item.fType&MFT_SEPARATOR) { separator=!target->isEmpty(); continue; }
        if (!item.cch || item.cch>32767) continue;
        std::wstring label(item.cch+1,L'\0');
        item.cch=static_cast<UINT>(label.size());
        item.dwTypeData=label.data();
        if (!GetMenuItemInfoW(source,index,TRUE,&item)) continue;
        const auto title=QString::fromWCharArray(label.data()).section('\t',0,0).trimmed();
        if (title.isEmpty()) continue;
        if (!item.hSubMenu && (item.wID<firstId || item.wID>=commands->limit)) continue;
        if (separator) { target->addSeparator(); separator=false; }
        QAction* action=nullptr;
        if (item.hSubMenu) {
            auto* child=target->addMenu(title);
            action=child->menuAction();
            QObject::connect(child,&QMenu::aboutToShow,child,[child,commands,sub=item.hSubMenu,index] {
                resetMenu(child);
                if (commands->messages)
                    commands->messages->HandleMenuMsg(WM_INITMENUPOPUP,reinterpret_cast<WPARAM>(sub),
                                                      MAKELPARAM(index,FALSE));
                populate(child,sub,commands);
            });
        } else {
            action=target->addAction(title);
            wchar_t verb[128]{};
            if (SUCCEEDED(commands->context->GetCommandString(item.wID-firstId,GCS_VERBW,nullptr,
                            reinterpret_cast<char*>(verb),128)))
                action->setData(QString::fromWCharArray(verb,static_cast<qsizetype>(wcsnlen(verb,128))).toLower());
            const bool copy=action->data().toString()==QStringLiteral("copy");
            QObject::connect(action,&QAction::triggered,target,[commands,id=item.wID,copy] {
                const auto current=commands;
                current->invoke(id,copy);
            });
        }
        action->setEnabled(!(item.fState&MFS_DISABLED));
        if (item.fState&MFS_CHECKED) { action->setCheckable(true); action->setChecked(true); }
        if (item.fState&MFS_DEFAULT) target->setDefaultAction(action);
    }
    if (target->isEmpty()) target->addAction(QStringLiteral("没有可用的命令"))->setEnabled(false);
}
}

void addSearchShellMenu(QMenu* parent, QWidget* owner, const QString& path, const Report& report,
                        const std::function<void()>& copyFallback)
{
    auto* menu=parent->addMenu(parent->style()->standardIcon(QStyle::SP_ComputerIcon),
                               QStringLiteral("资源管理器菜单"));
    menu->setObjectName("searchExplorerMenu");
    menu->menuAction()->setObjectName("searchMenuExplorer");
    QObject::connect(menu,&QMenu::aboutToShow,owner,[menu,owner,path,report,copyFallback] {
        resetMenu(menu);
        const auto unavailable=[menu](const QString& reason) {
            menu->addAction(reason)->setEnabled(false);
        };
        if (!QFileInfo::exists(path)) return unavailable(QStringLiteral("目标已不存在"));
        if (QGuiApplication::platformName()!="windows")
            return unavailable(QStringLiteral("需要 Windows 桌面环境"));
        auto* waiting=menu->addAction(QStringLiteral("正在读取资源管理器菜单…"));
        waiting->setEnabled(false);
        waiting->setObjectName("shellPending");
        // Shell providers can pump window messages. Let Qt finish opening the
        // popup before querying them and discard a reply to an old popup.
        QTimer::singleShot(0,waiting,[guard=QPointer<QMenu>(menu),token=QPointer<QAction>(waiting),
                                       window=QPointer<QWidget>(owner),path,report,copyFallback] {
            if (!token || !guard || !guard->isVisible() || !window) return;
            auto commands=std::make_shared<ShellCommands>();
            commands->owner=window;
            commands->report=report;
            commands->copyFallback=copyFallback;
            commands->path=path;
            const bool loaded=commands->load();
            if (!token || !guard || !guard->isVisible() || !window) return;
            auto* menu=guard.data();
            menu->removeAction(token);
            token->deleteLater();
            if (!loaded) menu->addAction(QStringLiteral("无法读取资源管理器菜单"))->setEnabled(false);
            else populate(menu,commands->menu,commands);
            menu->adjustSize();
            const auto area=menu->screen()->availableGeometry();
            const int x=qBound(area.left(),menu->x(),qMax(area.left(),area.right()-menu->width()+1));
            const int y=qBound(area.top(),menu->y(),qMax(area.top(),area.bottom()-menu->height()+1));
            menu->move(x,y);
            for (auto* action:menu->actions()) {
                if (!action->isSeparator() && action->isEnabled()) { menu->setActiveAction(action); break; }
            }
        });
    });
}
}
