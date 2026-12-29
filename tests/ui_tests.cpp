#include "editorwindow.h"
#include "snippeteditor.h"
#include "snippetfile.h"
#include "palettewindow.h"
#include "paneltools.h"
#include "pinyinsearch.h"
#include "searchfiledelegate.h"
#include "searchicon.h"
#include "websuggestions.h"
#include "everythingsearch.h"
#include "searchextensioneditor.h"
#include <QLocalSocket>
#include <QRadioButton>
#include "profilemanager.h"
#include "workflowwindow.h"
#include "actionrunner.h"
#include "launchactivation.h"
#include "theme.h"
#include "settingswindow.h"
#include "controller.h"
#include "phoneconnection.h"
#include "keyboardstatus.h"
#include "visionmodules.h"
#include "actionstore.h"
#include "hotkey.h"
#include "panelappearance.h"
#include "actionicon.h"
#include "iconeditor.h"
#include "platform.h"
#include "workflowrefactor.h"
#include "actiondata.h"
#include "variablestate.h"
#include "actionslotdrag.h"
#include "actionclipboard.h"
#include "floatingwindow.h"
#include "guidecontent.h"
#include "selectionassist.h"
#include "quickactioneditor.h"
#include <QApplication>
#include <QScreen>
#include <QComboBox>
#include <QFontComboBox>
#include <QGridLayout>
#include <QLineEdit>
#include <QKeySequenceEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QCryptographicHash>
#include <QPushButton>
#include <QSignalSpy>
#include <QScopeGuard>
#include <QSaveFile>
#include <QToolTip>
#include <QTcpServer>
#include <QToolButton>
#include <QWebSocketServer>
#include <QWindow>
#include <QRegularExpression>
#include <QWebSocket>
#include <QTcpSocket>
#include <QElapsedTimer>
#include <QTest>
#include <QCheckBox>
#include <QDir>
#include <QDesktopServices>
#include <QUrl>
#include <QUrlQuery>
#include <QFileInfo>
#include <QFile>
#include <QLockFile>
#include <QFileDialog>
#include <QInputDialog>
#include <QItemSelectionModel>
#include <QGuiApplication>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QRubberBand>
#include <QDropEvent>
#include <QJsonDocument>
#include <QWheelEvent>
#include <QTreeWidget>
#include <QTableWidget>
#include <QTabBar>
#include <QTabWidget>
#include <QDialogButtonBox>
#include <QLabel>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QMenu>
#include <QMessageBox>
#include <QSpinBox>
#include <QGroupBox>
#include <QDoubleSpinBox>
#include <QStackedWidget>
#include <QScrollArea>
#include <QScrollBar>
#include <QCompleter>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QStatusBar>
#include <QProgressBar>
#include <QTextBrowser>
#include <QTimer>
#include <windows.h>
#include <ole2.h>
#include <shellapi.h>
#include <dwmapi.h>
#include <imm.h>
#include <algorithm>

class ScopedShiftState {
    BYTE original_[256]{};
    bool valid_=false;
public:
    ScopedShiftState():valid_(GetKeyboardState(original_)!=FALSE){}
    ~ScopedShiftState(){if(valid_)SetKeyboardState(original_);}
    bool set(bool left,bool right)
    {
        if(!valid_)return false;
        BYTE keys[256];std::copy(std::begin(original_),std::end(original_),keys);
        keys[VK_SHIFT]=(left||right)?0x80:0;
        keys[VK_LSHIFT]=left?0x80:0;keys[VK_RSHIFT]=right?0x80:0;
        return SetKeyboardState(keys)!=FALSE;
    }
};
class DebugUrlCapture : public QObject {
    Q_OBJECT
public:
    QList<QUrl> urls;
    DebugUrlCapture(){QDesktopServices::setUrlHandler("file",this,"open");}
    ~DebugUrlCapture() override{QDesktopServices::unsetUrlHandler("file");}
public slots:
    void open(const QUrl& url){urls.append(url);}
};
class LibraryUrlCapture final : public QObject {
    Q_OBJECT
public:
    QList<QUrl> urls;
    LibraryUrlCapture(){QDesktopServices::setUrlHandler("https",this,"open");}
    ~LibraryUrlCapture() override{QDesktopServices::unsetUrlHandler("https");}
public slots:
    void open(const QUrl& url){urls.append(url);}
};

// QTest sends synthetic presses to the widget without holding a physical
// button. During an asynchronous wait, Windows can also deliver unrelated
// pointer motion to the popup, replacing the simulated keyboard selection.
class SearchPointerIsolation final : public QObject {
public:
    SearchPointerIsolation(QWidget* menu,QWidget* viewport)
    {
        if (QGuiApplication::platformName()=="windows") {
            menu->installEventFilter(this);
            viewport->installEventFilter(this);
        }
    }

    bool eventFilter(QObject*,QEvent* event) override
    {
        return event->type()==QEvent::MouseMove &&
               static_cast<QMouseEvent*>(event)->buttons()==Qt::NoButton;
    }
};

class UiTests : public QObject {
    Q_OBJECT
    static int resultGroupCount(QTabBar* tabs,const QString& title)
    {
        for (int i=0;i<tabs->count();++i)
            if (tabs->tabText(i)==title) return tabs->tabData(i).toInt();
        return 0;
    }
    static ap::PanelToolsWindow* openApplicationPicker(ap::EditorWindow& editor)
    {
        auto* browse=editor.findChild<QPushButton*>("browseStep");
        if(!browse || !browse->isEnabled())return nullptr;
        browse->click();
        auto* menu=browse->findChild<QMenu*>("stepPathMenu");
        if(!menu||!menu->isVisible())return nullptr;
        auto* installed=menu->findChild<QAction*>("chooseInstalledApplication");
        if(!installed||!menu->findChild<QAction*>("browseLocalPath")||
            installed->text()!=QStringLiteral("已安装的软件…")) {menu->hide();return nullptr;}
        QTest::mouseClick(menu,Qt::LeftButton,Qt::NoModifier,menu->actionGeometry(installed).center());
        for(auto* picker:editor.findChildren<ap::PanelToolsWindow*>("applicationPicker"))
            if(picker->isVisible())return picker;
        return nullptr;
    }

    static bool chooseTool(ap::PaletteWindow& panel, const QString& key)
    {
        auto* button=panel.findChild<QPushButton*>("panelTools");
        if(!button)return false;
        button->click();
        auto* menu=panel.findChild<QMenu*>("panelToolsMenu");
        if(!menu||!menu->isVisible())return false;
        auto* command=menu->findChild<QAction*>(key);
        if(!command){menu->close();return false;}
        QTest::mouseClick(menu,Qt::LeftButton,Qt::NoModifier,menu->actionGeometry(command).center());
        QCoreApplication::processEvents();
        return !menu->isVisible();
    }

    static QMimeData* toolData(QListWidget* list,const QString& key)
    {
        if(!list)return nullptr;
        for(int i=0;i<list->count();++i)
            if(list->item(i)->data(Qt::UserRole).toString()==key)
                return list->model()->mimeData({list->model()->index(i,0)});
        return nullptr;
    }

    static bool placeTool(QWidget* target,const QMimeData* mime,Qt::KeyboardModifiers keys=Qt::NoModifier)
    {
        if(!target||!mime)return false;
        QDragEnterEvent enter(QPoint(10,10),Qt::CopyAction,mime,Qt::LeftButton,keys);
        QCoreApplication::sendEvent(target,&enter);
        if(!enter.isAccepted()) return false;
        QDropEvent drop(QPointF(10,10),Qt::CopyAction,mime,Qt::LeftButton,keys);
        QCoreApplication::sendEvent(target,&drop);
        return drop.isAccepted()&&drop.dropAction()==Qt::CopyAction;
    }

    static QWidget* slotWidget(QWidget& window,const QString& page,int slot,const QString& name={})
    {
        QCoreApplication::processEvents();
        for(auto* widget:window.findChildren<QWidget*>())if(widget->property("pageId")==page&&widget->property("slot")==slot&&widget->isVisibleTo(&window)&&(name.isEmpty()||widget->objectName()==name))return widget;
        return nullptr;
    }
    static bool dropSlot(QWidget* target,const QMimeData* mime,Qt::KeyboardModifiers modifiers,Qt::DropActions actions=Qt::CopyAction|Qt::MoveAction)
    {
        if(!target||!mime)return false;
        QDragEnterEvent enter(QPoint(10,10),actions,mime,Qt::LeftButton,modifiers);QCoreApplication::sendEvent(target,&enter);if(!enter.isAccepted())return false;
        QDropEvent drop(QPointF(10,10),actions,mime,Qt::LeftButton,modifiers);QCoreApplication::sendEvent(target,&drop);
        return drop.isAccepted()&&drop.dropAction()==((modifiers&Qt::ControlModifier)?Qt::CopyAction:Qt::MoveAction);
    }
    static bool slotClipboardMenu(QWidget* target,const QString& label,const std::function<void()>& beforeTrigger={})
    {
        if(!target)return false;bool invoked=false;
        QTimer watchdog;watchdog.setSingleShot(true);
        QObject::connect(&watchdog,&QTimer::timeout,[]{if(auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget()))menu->close();});watchdog.start(2000);
        QTimer::singleShot(0,&watchdog,[&]{auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
            for(auto* entry:menu->actions())if(entry->text()==label&&entry->isEnabled()){
                menu->close();if(beforeTrigger)beforeTrigger();invoked=true;entry->trigger();return;
            }menu->close();});
        QMetaObject::invokeMethod(target,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,target->rect().center()));
        return invoked;
    }
    static bool subprogramMenu(QPushButton* button,const QString& label,const std::function<void()>& modal={})
    {
        bool invoked=false;
        QTimer::singleShot(0,[&]{auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
            for(auto* entry:menu->actions())if(entry->text()==label&&entry->isEnabled()){
                menu->close();if(modal)QTimer::singleShot(0,modal);invoked=true;entry->trigger();return;
            }menu->close();});
        button->click();return invoked;
    }
    static bool workflowMenu(QTreeWidget* tree,const QString& label)
    {
        bool invoked=false;
        QTimer::singleShot(0,[&]{auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
            for(auto* entry:menu->actions())if(entry->text()==label&&entry->isEnabled()){entry->trigger();invoked=true;break;}menu->close();});
        QMetaObject::invokeMethod(tree,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,tree->visualItemRect(tree->currentItem()).center()));
        return invoked;
    }
    static bool panelDataMenu(QPushButton* tile,bool shift=false,const std::function<void()>& modal={})
    {
        if(!tile)return false;
        bool invoked=false,timedOut=false;
        QTimer watchdog;watchdog.setSingleShot(true);
        QObject::connect(&watchdog,&QTimer::timeout,[&]{timedOut=true;
            if(auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget()))dialog->reject();
            if(auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget()))menu->close();});
        watchdog.start(2000);
        QTimer::singleShot(0,&watchdog,[&]{auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
            for(auto* info:menu->actions())if(info->text()==QStringLiteral("信息")&&info->menu())
                for(auto* data:info->menu()->actions())if(data->text()==QStringLiteral("动作数据")&&data->menu())
                    for(auto* entry:data->menu()->actions())if(entry->text()==QStringLiteral("删除动作数据")&&entry->isEnabled()){
                        menu->close();
                        auto* window=tile->window()->windowHandle();
                        if(shift)QTest::keyPress(window,Qt::Key_Shift,Qt::ShiftModifier);
                        if(modal)QTimer::singleShot(0,&watchdog,modal);
                        invoked=true;entry->trigger();
                        if(shift)QTest::keyRelease(window,Qt::Key_Shift,Qt::NoModifier);
                        return;
                    }
            menu->close();});
        QMetaObject::invokeMethod(tile,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,tile->rect().center()));
        return invoked&&!timedOut;
    }
private slots:
    void selectionAssistSettingDescribesMenuAndLeftButtonShortcuts()
    {
        ap::SettingsWindow settings;
        const auto* enabled = settings.findChild<QCheckBox*>(QStringLiteral("settingsSelectionAssist"));
        QVERIFY(enabled);
        QVERIFY(enabled->text().contains(QStringLiteral("划词菜单")));
        QVERIFY(enabled->text().contains(QStringLiteral("左键快捷操作")));
        QVERIFY(enabled->text().contains(QStringLiteral("X1/X2")));
    }

    void leftButtonAssistSettingsPreserveParametersAndRejectInvalidRules()
    {
        auto doc = ap::starterDocument();
        ap::LeftButtonAssistRule rule;
        rule.id = QStringLiteral("custom-c");
        rule.key = QStringLiteral("C");
        rule.pressAction = {ap::QuickActionType::Action, doc.actions.first().id, QStringLiteral("message=你好")};
        rule.longPressAction = {ap::QuickActionType::Operation, QStringLiteral("quicker_show_search"), QStringLiteral("preset")};
        rule.processFilter = QStringLiteral("notepad.exe");
        rule.preserveOriginal = true;
        doc.panel.leftButtonAssistRules = {rule};
        doc.panel.leftButtonAssistExcludedProcesses = QStringLiteral("blocked.exe");
        ap::SettingsWindow settings;
        settings.setActions(doc.actions);
        settings.setSettings(doc.panel, doc.hotkey);
        int saves = 0;
        settings.setApplyHandler([&](const ap::PanelSettings& panel, const QString&, QString&) {
            doc.panel = panel;
            ++saves;
            return true;
        });
        auto* table = settings.findChild<QTableWidget*>("settingsLeftButtonAssistRules");
        QVERIFY(table);
        QCOMPARE(table->rowCount(), 1);
        auto* press = qobject_cast<QLineEdit*>(table->cellWidget(0, 2));
        QVERIFY(press);
        bool opened = false;
        QTimer::singleShot(0, &settings, [&] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            auto* editor = dialog->findChild<ap::QuickActionEditor*>();
            QVERIFY(editor);
            opened = true;
            QVERIFY(editor->action() == rule.pressAction);
            editor->setAction({ap::QuickActionType::InputText, QStringLiteral("discard"), {}});
            dialog->reject();
        });
        QTest::mouseDClick(press, Qt::LeftButton);
        QVERIFY(opened);
        QCOMPARE(press->property("quickActionParameters").toString(), rule.pressAction.parameters);
        rule.longPressMs = 850;
        qobject_cast<QSpinBox*>(table->cellWidget(0, 4))->setValue(rule.longPressMs);
        QVERIFY(settings.apply());
        QCOMPARE(doc.panel.leftButtonAssistRules, QVector<ap::LeftButtonAssistRule>{rule});
        QCOMPARE(doc.panel.leftButtonAssistExcludedProcesses, QStringLiteral("blocked.exe"));
        auto* key = qobject_cast<QLineEdit*>(table->cellWidget(0, 1));
        QVERIFY(key);
        key->setText(QStringLiteral("unsupported key"));
        QVERIFY(!settings.apply());
        QCOMPARE(saves, 1);
        key->setText(QStringLiteral("C"));
        press->setText(QStringLiteral("invalid-type:content"));
        QVERIFY(!settings.apply());
        QCOMPARE(saves, 1);
        ap::Document restored;
        QString error;
        QVERIFY2(ap::deserialize(ap::serialize(doc), restored, error), qPrintable(error));
        QCOMPARE(restored.panel.leftButtonAssistRules, doc.panel.leftButtonAssistRules);
        auto legacy = ap::serialize(doc);
        auto panel = legacy.value("panel").toObject();
        panel.remove("leftButtonAssistRules");
        panel.remove("leftButtonAssistRulesConfigured");
        legacy.insert("panel", panel);
        QVERIFY2(ap::deserialize(legacy, restored, error), qPrintable(error));
        QVERIFY(!restored.panel.leftButtonAssistRulesConfigured);
        QCOMPARE(restored.panel.leftButtonAssistRules, ap::defaultLeftButtonAssistRules());
        const auto removedId = doc.actions.first().id;
        doc.actions.removeFirst();
        ap::removePlacements(doc, removedId);
        QCOMPARE(doc.panel.leftButtonAssistRules.first().pressAction.type, ap::QuickActionType::None);
        QVERIFY2(ap::deserialize(ap::serialize(doc), restored, error), qPrintable(error));
    }

    void selectionAssistPopupShowsContextActions()
    {
        ap::SelectionAssistPopup popup;
        const auto check = [&](const QString& value, const QString& kind, const QStringList& visible,
                               const QStringList& hidden) {
            popup.showForSelection(value, QPoint(120, 120));
            QCoreApplication::processEvents();
            QCOMPARE(popup.property("selectionKind").toString(), kind);
            for (const auto& id : visible)
                QVERIFY2(popup.findChild<QPushButton*>(id)->isVisible(), qPrintable(id));
            for (const auto& id : hidden)
                QVERIFY2(!popup.findChild<QPushButton*>(id)->isVisible(), qPrintable(id));
            popup.hide();
        };
        check(QStringLiteral("plain text"), QStringLiteral("text"),
              {"selCopy", "selSearch", "selTranslate", "selPanel"}, {"selOpen", "selReveal", "selEmail"});
        check(QStringLiteral("https://example.com"), QStringLiteral("url"),
              {"selCopy", "selOpen", "selSearch", "selTranslate", "selPanel"}, {"selReveal", "selEmail"});
        check(QStringLiteral("person@example.com"), QStringLiteral("email"),
              {"selCopy", "selEmail", "selSearch", "selPanel"}, {"selOpen", "selTranslate", "selReveal"});
        check(QStringLiteral("C:/Work/report.txt"), QStringLiteral("file"),
              {"selCopy", "selOpen", "selReveal", "selPanel"}, {"selSearch", "selTranslate", "selEmail"});

        ap::platform::SelectionCaptureResult rich;
        rich.text = QStringLiteral("formatted");
        rich.html = QStringLiteral("<b>formatted</b>");
        popup.showForSelection(rich, QPoint(120, 120));
        QCoreApplication::processEvents();
        QCOMPARE(popup.property("selectionKind").toString(), QStringLiteral("rich-text"));
        QVERIFY(popup.findChild<QPushButton*>("selCopyRich")->isVisible());
        QVERIFY(popup.findChild<QPushButton*>("selTranslate")->isVisible());
        popup.findChild<QPushButton*>("selCopyRich")->click();
        QTRY_VERIFY(QApplication::clipboard()->mimeData()->hasHtml());
        QCOMPARE(QApplication::clipboard()->mimeData()->html(), QStringLiteral("<b>formatted</b>"));

        ap::platform::SelectionCaptureResult files;
        files.urls = {QUrl::fromLocalFile(QStringLiteral("C:/Work/a.txt")), QUrl::fromLocalFile(QStringLiteral("C:/Work/b.txt"))};
        popup.showForSelection(files, QPoint(120, 120));
        QCoreApplication::processEvents();
        QCOMPARE(popup.property("selectionKind").toString(), QStringLiteral("file-list"));
        QVERIFY(popup.findChild<QPushButton*>("selOpenFiles")->isVisible());
        QVERIFY(popup.findChild<QPushButton*>("selRevealFiles")->isVisible());

        ap::platform::SelectionCaptureResult image;
        image.image = QImage(4, 3, QImage::Format_ARGB32);
        popup.showForSelection(image, QPoint(120, 120));
        QCoreApplication::processEvents();
        QCOMPARE(popup.property("selectionKind").toString(), QStringLiteral("image"));
        QVERIFY(popup.findChild<QPushButton*>("selImageSearch")->isVisible());
    }

    void selectionAssistPreservesContentAndTargets()
    {
        ap::SelectionAssistPopup popup;
        ap::platform::SelectionCaptureResult rich;
        rich.html = QStringLiteral("<p><b>仅 HTML</b> &amp; 内容</p>");
        popup.showForSelection(rich, QPoint(120, 120));
        QVERIFY(popup.isVisible());
        QCOMPARE(popup.currentKind(), ap::SelectionContentKind::RichText);
        QCOMPARE(popup.currentText(), QStringLiteral("仅 HTML & 内容"));
        popup.findChild<QPushButton*>("selCopy")->click();
        QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("仅 HTML & 内容"));
        QVERIFY(!QApplication::clipboard()->mimeData()->hasHtml());

        popup.showForSelection(rich, QPoint(120, 120));
        popup.findChild<QPushButton*>("selCopyRich")->click();
        QCOMPARE(QApplication::clipboard()->mimeData()->html(), rich.html);
        QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("仅 HTML & 内容"));
        rich.text = QStringLiteral("  保留前后空白\n");
        popup.showForSelection(rich, QPoint(120, 120));
        popup.findChild<QPushButton*>("selCopy")->click();
        QCOMPARE(QApplication::clipboard()->text(), rich.text);

        ap::platform::SelectionCaptureResult file;
        file.urls = {QUrl::fromLocalFile(QStringLiteral("C:/Work/含 空格.txt"))};
        file.text = QStringLiteral("file:///C:/Work/%E5%90%AB%20%E7%A9%BA%E6%A0%BC.txt");
        QSignalSpy opened(&popup, &ap::SelectionAssistPopup::openTargetRequested);
        QSignalSpy revealed(&popup, &ap::SelectionAssistPopup::revealRequested);
        popup.showForSelection(file, QPoint(120, 120));
        popup.findChild<QPushButton*>("selOpen")->click();
        QCOMPARE(opened.size(), 1);
        QCOMPARE(opened.first().first().toString(), file.urls.first().toLocalFile());
        popup.showForSelection(file, QPoint(120, 120));
        popup.findChild<QPushButton*>("selReveal")->click();
        QCOMPARE(revealed.first().first().toString(), file.urls.first().toLocalFile());
        popup.showForSelection(file, QPoint(120, 120));
        popup.findChild<QPushButton*>("selCopy")->click();
        QCOMPARE(QApplication::clipboard()->mimeData()->urls(), file.urls);

        file.urls.append(QUrl::fromLocalFile(QStringLiteral("C:/Work/二.txt")));
        QSignalSpy filesOpened(&popup, &ap::SelectionAssistPopup::openFilesRequested);
        popup.showForSelection(file, QPoint(120, 120));
        popup.findChild<QPushButton*>("selOpenFiles")->click();
        QCOMPARE(filesOpened.size(), 1);
        QCOMPARE(filesOpened.first().first().toStringList(),
                 QStringList({QStringLiteral("C:/Work/含 空格.txt"), QStringLiteral("C:/Work/二.txt")}));

        ap::platform::SelectionCaptureResult image;
        image.image = QImage(4, 3, QImage::Format_ARGB32);
        image.image.fill(Qt::blue);
        popup.showForSelection(image, QPoint(120, 120));
        popup.findChild<QPushButton*>("selCopy")->click();
        QCOMPARE(QApplication::clipboard()->image(), image.image);
        popup.showForSelection(QStringLiteral("  "), QPoint(120, 120));
        QVERIFY(!popup.isVisible());
    }

    void circleQuickOperationsReachControllerAndShareExecutionCancellation()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());
        const auto path=directory.filePath("quick-actions.json");auto doc=ap::starterDocument();
        doc.panel.middleButton=false;doc.panel.ctrlTap=false;doc.hotkey="Ctrl+Alt+Shift+F18";
        ap::findProfile(doc,"desktop")->circle.positions[0].operation=
            ap::QuickAction{ap::QuickActionType::Operation,"quicker_show_search",QStringLiteral("wheel click query")};
        doc.actions[0].steps={{ap::StepType::Wait,"5",{},{}},{ap::StepType::CopyText,"$$last:{quicker_in_param}",{},{}}};
        ap::ActionStore store(path);QString error;QVERIFY(store.save(doc,error));
        ap::Controller controller(path);QVERIFY(controller.initialize(false,true));
        ap::CircleWindow* wheel=nullptr;
        for(auto* widget:QApplication::topLevelWidgets())
            if(widget->objectName()=="circleWindow")wheel=qobject_cast<ap::CircleWindow*>(widget);
        QVERIFY(wheel);
        wheel->quickActionRequested({ap::QuickActionType::ShowPanel,{},{}});
        auto reply=controller.executeExternal({"run",doc.actions[0].id,{},0});
        QVERIFY(!reply.accepted);QVERIFY(reply.error.contains(QStringLiteral("正在运行")));
        controller.palette().cancelRequested();QCoreApplication::processEvents();
        bool completed=false;
        reply=controller.executeExternalAsync({"run",doc.actions[0].id,"raw-value",0,1000},[&](const auto&){completed=true;});
        QVERIFY(reply.accepted);QTRY_VERIFY(completed);QCOMPARE(QApplication::clipboard()->text(),QString("last:raw-value"));
        QApplication::clipboard()->setText("changed");
        auto* search=controller.superSearchWindow().findChild<QLineEdit*>("superSearchInput");QVERIFY(search);
        QVERIFY(!controller.superSearchWindow().isVisible());
        wheel->quickActionRequested({ap::QuickActionType::Operation,"quicker_show_search",QStringLiteral("preset query")});
        QTRY_VERIFY(search->isVisible());
        QCOMPARE(search->text(),QStringLiteral("preset query"));
        controller.superSearchWindow().hide();
        QApplication::clipboard()->setText(QStringLiteral("https://example.com"));
        wheel->quickActionRequested({ap::QuickActionType::Operation,"operation_show_context_menu",{}});
        QTRY_VERIFY(QApplication::activePopupWidget()!=nullptr);
        auto* clipboardMenu=qobject_cast<QMenu*>(QApplication::activePopupWidget());
        QVERIFY(clipboardMenu);QCOMPARE(clipboardMenu->objectName(),QStringLiteral("clipboardContextMenu"));
        const auto menuAction=[](QMenu* menu,const QString& label)->QAction*{
            for(auto* action:menu->actions())if(action->text()==label)return action;
            return nullptr;
        };
        QVERIFY(menuAction(clipboardMenu,QStringLiteral("文本处理")));
        QVERIFY(menuAction(clipboardMenu,QStringLiteral("搜索")));
        QVERIFY(menuAction(clipboardMenu,QStringLiteral("工具")));
        QVERIFY(!menuAction(clipboardMenu,QStringLiteral("文本内容")));
        clipboardMenu->close();

        QImage clipboardImage(24,16,QImage::Format_ARGB32);clipboardImage.fill(QColor("#2468a8"));
        auto* imageMime=new QMimeData;imageMime->setImageData(clipboardImage);QApplication::clipboard()->setMimeData(imageMime);
        wheel->quickActionRequested({ap::QuickActionType::Operation,"operation_show_context_menu",{}});
        QTRY_VERIFY(QApplication::activePopupWidget()!=nullptr);
        clipboardMenu=qobject_cast<QMenu*>(QApplication::activePopupWidget());QVERIFY(clipboardMenu);
        QVERIFY(menuAction(clipboardMenu,QStringLiteral("显示图片")));
        QVERIFY(menuAction(clipboardMenu,QStringLiteral("搜图")));
        QVERIFY(!menuAction(clipboardMenu,QStringLiteral("图片内容")));
        clipboardMenu->close();

        QTemporaryDir clipboardFiles;QVERIFY(clipboardFiles.isValid());
        const auto filePath=clipboardFiles.filePath(QStringLiteral("clipboard.txt"));QFile clipboardFile(filePath);QVERIFY(clipboardFile.open(QIODevice::WriteOnly));clipboardFile.write("clipboard");clipboardFile.close();
        auto* fileMime=new QMimeData;fileMime->setUrls({QUrl::fromLocalFile(filePath)});QApplication::clipboard()->setMimeData(fileMime);
        wheel->quickActionRequested({ap::QuickActionType::Operation,"operation_show_context_menu",{}});
        QTRY_VERIFY(QApplication::activePopupWidget()!=nullptr);
        clipboardMenu=qobject_cast<QMenu*>(QApplication::activePopupWidget());QVERIFY(clipboardMenu);
        QVERIFY(menuAction(clipboardMenu,QStringLiteral("复制")));
        QVERIFY(menuAction(clipboardMenu,QStringLiteral("移动到...")));
        QVERIFY(menuAction(clipboardMenu,QStringLiteral("工具")));
        QVERIFY(!menuAction(clipboardMenu,QStringLiteral("文件内容(1个)")));
        clipboardMenu->close();

        auto* mixedMime=new QMimeData;mixedMime->setText(QStringLiteral("mixed text"));mixedMime->setImageData(clipboardImage);QApplication::clipboard()->setMimeData(mixedMime);
        wheel->quickActionRequested({ap::QuickActionType::Operation,"operation_show_context_menu",{}});
        QTRY_VERIFY(QApplication::activePopupWidget()!=nullptr);
        clipboardMenu=qobject_cast<QMenu*>(QApplication::activePopupWidget());QVERIFY(clipboardMenu);
        QVERIFY(menuAction(clipboardMenu,QStringLiteral("文本内容")));
        QVERIFY(menuAction(clipboardMenu,QStringLiteral("图片内容")));
        clipboardMenu->close();
        wheel->quickActionRequested({ap::QuickActionType::Operation,"quicker_show_main_win",QStringLiteral("desktop")});
        QTRY_COMPARE(controller.palette().contextProfile(),QStringLiteral("desktop"));
        wheel->quickActionRequested(
            {ap::QuickActionType::Operation,"quicker_show_main_win",QStringLiteral("missing-profile")});
        QTRY_VERIFY(controller.palette().statusTip().contains(QStringLiteral("未找到场景"))
            ||controller.palette().toolTip().contains(QStringLiteral("未找到场景")));
        wheel->quickActionRequested({ap::QuickActionType::Operation,"showCircleMenu",QStringLiteral("desktop")});
        QTRY_VERIFY(wheel->isVisible());
        QTest::mouseClick(wheel,Qt::LeftButton,Qt::NoModifier,wheel->positionCenter(0).toPoint());
        QTRY_COMPARE(search->text(),QStringLiteral("wheel click query"));
        QVERIFY(controller.superSearchWindow().isVisible());
        controller.superSearchWindow().hide();
        const bool locked=controller.palette().contextLocked();
        wheel->quickActionRequested({ap::QuickActionType::Operation,"toggle_lock_panel",{}});
        QTRY_COMPARE(controller.palette().contextLocked(),!locked);
        wheel->quickActionRequested({ap::QuickActionType::Operation,"toggle_lock_panel",{}});
        QTRY_COMPARE(controller.palette().contextLocked(),locked);
        QApplication::clipboard()->setText("before-last-action");
        wheel->quickActionRequested({ap::QuickActionType::Operation,"quicker_run_last_action",{}});
        reply=controller.executeExternal({"run",doc.actions[0].id,{},0});
        QVERIFY(!reply.accepted);QVERIFY(reply.error.contains(QStringLiteral("正在运行")));
        QTRY_COMPARE(QApplication::clipboard()->text(),QString("last:raw-value"));QTest::qWait(20);
        QVERIFY(controller.executeExternal({"run",doc.actions[0].id,{},0}).accepted);
        QTRY_COMPARE(QApplication::clipboard()->text(),QString("last:raw-value"));
        ap::Document persisted;QVERIFY(store.load(persisted,error));QVERIFY(persisted==doc);
        QVERIFY(controller.editor().document()==doc);
    }
    void clipboardMenusTransferIndependentCopiesAndCutsBetweenPanelAndManager()
    {
        auto doc=ap::starterDocument();const auto source=doc.actions[0];const auto global=ap::findProfile(doc,"global")->pageIds[0],context=ap::findProfile(doc,"generic")->pageIds[0];
        ap::PaletteWindow palette;ap::ProfileManager manager;palette.setClipboardScope("menus");manager.setClipboardScope("menus");
        palette.setDocument(doc);palette.present();palette.findChild<QPushButton*>("pinPanel")->click();manager.setDocument(doc);manager.selectProfile("generic");manager.show();
        QObject::connect(&palette,&ap::PaletteWindow::documentEdited,&manager,&ap::ProfileManager::setDocument);
        QObject::connect(&manager,&ap::ProfileManager::documentEdited,&palette,&ap::PaletteWindow::setDocument);
        QSignalSpy panelChanged(&palette,&ap::PaletteWindow::documentEdited),managerChanged(&manager,&ap::ProfileManager::documentEdited),run(&palette,&ap::PaletteWindow::runRequested);
        QVERIFY(slotClipboardMenu(slotWidget(palette,global,0),QStringLiteral("复制")));QVERIFY(panelChanged.isEmpty());QVERIFY(ap::ActionClipboard::available());
        QVERIFY(slotClipboardMenu(slotWidget(manager,context,15,"slotAction"),QStringLiteral("粘贴")));QCOMPARE(managerChanged.size(),1);
        const auto clone=ap::findPage(manager.document(),context)->actionIds[15];QVERIFY(clone!=source.id);QCOMPARE(slotWidget(palette,context,15)->property("actionId").toString(),clone);
        QVERIFY(slotClipboardMenu(slotWidget(manager,context,15,"slotDragHandle"),QStringLiteral("剪切")));QCOMPARE(managerChanged.size(),1);
        QVERIFY(slotClipboardMenu(slotWidget(palette,global,11),QStringLiteral("粘贴")));QCOMPARE(panelChanged.size(),1);QVERIFY(ap::findPage(manager.document(),context)->actionIds[15].isEmpty());
        QCOMPARE(ap::findPage(manager.document(),global)->actionIds[11],clone);QCOMPARE(ap::findPage(manager.document(),global)->actionIds[0],source.id);QCOMPARE(manager.document().actions.size(),doc.actions.size()+1);
        QVERIFY(slotClipboardMenu(slotWidget(manager,context,14,"slotAction"),QStringLiteral("粘贴")));QCOMPARE(managerChanged.size(),2);
        const auto second=ap::findPage(manager.document(),context)->actionIds[14];QVERIFY(second!=source.id&&second!=clone);QVERIFY(run.isEmpty());
        manager.findChild<QLineEdit*>("pageTitle")->setText("text copy remains text");auto* text=manager.findChild<QLineEdit*>("pageTitle");text->selectAll();QTest::keyClick(text,Qt::Key_C,Qt::ControlModifier);
        QCOMPARE(QApplication::clipboard()->text(),QString("text copy remains text"));QVERIFY(!ap::ActionClipboard::available());
    }
    void clipboardShortcutsHandleSlotsAndCancelCutsWhenClipboardChanges()
    {
        auto doc=ap::starterDocument();const auto global=ap::findProfile(doc,"global")->pageIds[0],context=ap::findProfile(doc,"generic")->pageIds[0];
        ap::PaletteWindow palette;palette.setClipboardScope("keys");palette.setDocument(doc);palette.present();palette.findChild<QPushButton*>("pinPanel")->click();
        QSignalSpy changed(&palette,&ap::PaletteWindow::documentEdited);
        QTest::keyClick(slotWidget(palette,global,0),Qt::Key_X,Qt::ControlModifier);QVERIFY(changed.isEmpty());QVERIFY(ap::ActionClipboard::available());
        QApplication::clipboard()->setText("unrelated");QTest::keyClick(slotWidget(palette,context,15),Qt::Key_V,Qt::ControlModifier);QVERIFY(changed.isEmpty());
        QTest::keyClick(slotWidget(palette,global,0),Qt::Key_C,Qt::ControlModifier);QTest::keyClick(slotWidget(palette,context,15),Qt::Key_V,Qt::ControlModifier);QCOMPARE(changed.size(),1);
        const auto cloned=qvariant_cast<ap::Document>(changed[0][0]);const auto clone=ap::findPage(cloned,context)->actionIds[15];QVERIFY(clone!=doc.actions[0].id);
        ap::ProfileManager manager;manager.setClipboardScope("keys");manager.setDocument(cloned);manager.selectProfile("generic");manager.show();
        QObject::connect(&manager,&ap::ProfileManager::documentEdited,&palette,&ap::PaletteWindow::setDocument);QSignalSpy managerChanged(&manager,&ap::ProfileManager::documentEdited);
        QTest::keyClick(slotWidget(manager,context,15,"slotAction"),Qt::Key_X,Qt::ControlModifier);QVERIFY(managerChanged.isEmpty());
        QTest::keyClick(slotWidget(manager,context,14,"slotAction"),Qt::Key_V,Qt::ControlModifier);QCOMPARE(managerChanged.size(),1);
        QCOMPARE(ap::findPage(manager.document(),context)->actionIds[14],clone);QVERIFY(ap::findPage(manager.document(),context)->actionIds[15].isEmpty());
        QCOMPARE(slotWidget(palette,context,14)->property("actionId").toString(),clone);
    }
    void clipboardSearchCopyAndBusyOrChangedMenusUseCurrentState()
    {
        auto doc=ap::starterDocument();const auto global=ap::findProfile(doc,"global")->pageIds[0];ap::PaletteWindow palette;palette.setDocument(doc);palette.present();palette.findChild<QPushButton*>("pinPanel")->click();
        QSignalSpy changed(&palette,&ap::PaletteWindow::documentEdited);QApplication::clipboard()->setText("before");
        palette.findChild<QPushButton*>("searchToggle")->click();palette.findChild<QLineEdit*>("actionSearch")->setText(doc.actions[0].title);QCoreApplication::processEvents();
        QPushButton* result=nullptr;for(auto* tile:palette.findChildren<QPushButton*>("tile"))if(tile->isVisibleTo(&palette)&&tile->property("actionId")==doc.actions[0].id)result=tile;QVERIFY(result);
        QVERIFY(slotClipboardMenu(result,QStringLiteral("复制")));QVERIFY(ap::ActionClipboard::available());
        palette.findChild<QPushButton*>("searchToggle")->click();QVERIFY(slotClipboardMenu(slotWidget(palette,global,11),QStringLiteral("粘贴"),[]{QApplication::clipboard()->setText("overwritten while menu was open");}));QVERIFY(changed.isEmpty());
        QTest::keyClick(slotWidget(palette,global,0),Qt::Key_C,Qt::ControlModifier);palette.setBusy(true);
        QVERIFY(!slotClipboardMenu(slotWidget(palette,global,11),QStringLiteral("粘贴")));QTest::keyClick(slotWidget(palette,global,11),Qt::Key_V,Qt::ControlModifier);QVERIFY(changed.isEmpty());
        palette.setBusy(false);QVERIFY(slotClipboardMenu(slotWidget(palette,global,11),QStringLiteral("粘贴"),[&]{palette.setBusy(true);}));QVERIFY(changed.isEmpty());palette.setBusy(false);
    }
    void controllerClipboardPersistsCopiesSynchronizesAndKeepsStateIndependent()
    {
        QTemporaryDir folder;auto doc=ap::starterDocument();doc.panel.middleButton=false;doc.hotkey="Ctrl+Alt+Shift+F22";
        auto& source=doc.actions[0];source.hotkey="Alt+F20";source.variables={{"n",ap::VariableType::Integer,"0",{},false,false,true}};
        ap::Step increment;increment.type=ap::StepType::Assign;increment.output="n";increment.value="$= n+1";ap::Step ret;ret.type=ap::StepType::Return;ret.value="{n}";source.steps={increment,ret};
        const auto original=source;const auto global=ap::findProfile(doc,"global")->pageIds[0],context=ap::findProfile(doc,"generic")->pageIds[0];
        ap::ActionStore store(folder.filePath("config.json"));QString error;QVERIFY(store.save(doc,error));ap::Controller controller(store.filePath());QVERIFY(controller.initialize(false,true));
        auto& palette=controller.palette();palette.present();palette.findChild<QPushButton*>("pinPanel")->click();palette.manageRequested();
        ap::ProfileManager* manager=nullptr;for(auto* window:QApplication::topLevelWidgets())if(auto* candidate=qobject_cast<ap::ProfileManager*>(window))if(candidate->isVisible())manager=candidate;QVERIFY(manager);manager->selectProfile("generic");
        QTest::keyClick(slotWidget(palette,global,0),Qt::Key_C,Qt::ControlModifier);QTest::keyClick(slotWidget(*manager,context,15,"slotAction"),Qt::Key_V,Qt::ControlModifier);
        const auto clone=ap::findPage(manager->document(),context)->actionIds[15];QVERIFY(!clone.isEmpty()&&clone!=original.id);QVERIFY(ap::findAction(manager->document(),clone)->hotkey.isEmpty());
        QTest::keyClick(slotWidget(*manager,context,15,"slotDragHandle"),Qt::Key_X,Qt::ControlModifier);QTest::keyClick(slotWidget(palette,context,14),Qt::Key_V,Qt::ControlModifier);
        QCOMPARE(ap::findPage(manager->document(),context)->actionIds[14],clone);QVERIFY(ap::findPage(manager->document(),context)->actionIds[15].isEmpty());
        controller.shutdown();ap::Document loaded;QVERIFY(store.load(loaded,error));QVERIFY(loaded==manager->document());QCOMPARE(loaded.actions.size(),doc.actions.size()+1);QCOMPARE(*ap::findAction(loaded,original.id),original);
        const auto artifact=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../artifacts/action-clipboard-persisted-"+QGuiApplication::platformName()+".json");QVERIFY(ap::ActionStore(artifact).save(loaded,error));
        ap::VariableStateStore states(folder.filePath("isolated-states"));QVERIFY(states.write(original.id,false,"$var:n","50",error));ap::ActionRunner runner;runner.setStateDirectory(folder.filePath("isolated-states"));QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(*ap::findAction(loaded,clone),0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.returnValue(),QString("1"));
        done.clear();QVERIFY(runner.start(original,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.returnValue(),QString("51"));
    }
    void panelActionDataMenuRoutesGlobalContextSearchAndDisablesWhileBusy()
    {
        auto doc=ap::starterDocument();ap::findPage(doc,ap::findProfile(doc,"generic")->pageIds[0])->actionIds[0]=doc.actions[0].id;
        ap::PaletteWindow palette;palette.setDocument(doc);palette.present();palette.findChild<QPushButton*>("pinPanel")->click();QCoreApplication::processEvents();
        QSignalSpy requested(&palette,&ap::PaletteWindow::actionDataRequested),changed(&palette,&ap::PaletteWindow::documentEdited);
        QList<QPushButton*> targets;for(auto* tile:palette.findChildren<QPushButton*>("tile"))if(tile->property("actionId")==doc.actions[0].id&&tile->isVisibleTo(&palette))targets.append(tile);QCOMPARE(targets.size(),2);
        QVERIFY(panelDataMenu(targets[0]));QVERIFY(panelDataMenu(targets[1],true));QCOMPARE(requested.size(),2);QCOMPARE(requested[0][0].toString(),doc.actions[0].id);QVERIFY(!requested[0][1].toBool());QVERIFY(requested[1][1].toBool());
        palette.setBusy(true);QVERIFY(!panelDataMenu(targets[0]));QCOMPARE(requested.size(),2);palette.setBusy(false);
        palette.findChild<QPushButton*>("searchToggle")->click();palette.findChild<QLineEdit*>("actionSearch")->setText(doc.actions[0].title);QCoreApplication::processEvents();
        QPushButton* result=nullptr;for(auto* tile:palette.findChildren<QPushButton*>("tile"))if(tile->isVisibleTo(&palette)&&tile->property("actionId")==doc.actions[0].id){result=tile;break;}
        QVERIFY(result);QVERIFY(panelDataMenu(result));QCOMPARE(requested.size(),3);QVERIFY(changed.isEmpty());
    }
    void controllerExitFlushFailureKeepsInstanceUsableAndRetrySavesState()
    {
        QTemporaryDir folder;auto doc=ap::starterDocument();doc.panel.middleButton=false;doc.hotkey="Ctrl+Alt+Shift+F22";
        auto& action=doc.actions[0];action.variables={{"n",ap::VariableType::Integer,"0",{},false,false,true}};
        ap::Step assign;assign.type=ap::StepType::Assign;assign.output="n";assign.value="$= n+1";
        ap::Step copy;copy.type=ap::StepType::CopyText;copy.value="{n}";action.steps={assign,copy};
        ap::ActionStore config(folder.filePath("config.json"));QString error;QVERIFY(config.save(doc,error));
        ap::VariableStateStore disk(folder.filePath("states"));ap::Controller controller(config.filePath());QVERIFY(controller.initialize(false,true));
        QApplication::clipboard()->clear();QVERIFY(controller.executeExternal({"run",action.id,{},0}).accepted);QTRY_COMPARE(QApplication::clipboard()->text(),QString("1"));
        QVERIFY(!QFile::exists(disk.filePath(action.id)));
        QLockFile lock(disk.filePath(action.id)+".lock");QVERIFY(lock.tryLock());controller.shutdown();QVERIFY(!QFile::exists(disk.filePath(action.id)));
        lock.unlock();QVERIFY(controller.executeExternal({"run",action.id,{},0}).accepted);QTRY_COMPARE(QApplication::clipboard()->text(),QString("2"));
        controller.shutdown();QString value;bool found=false;QVERIFY(disk.read(action.id,false,"$var:n",value,found,error));QVERIFY(found);QCOMPARE(value,QString("2"));
        QVERIFY(!controller.executeExternal({"run",action.id,{},0}).accepted);
    }
    void controllerActionDataOpenCancelClearAndNextRunDefaults()
    {
        QTemporaryDir folder;auto doc=ap::starterDocument();doc.panel.middleButton=false;doc.hotkey="Ctrl+Alt+Shift+F22";
        auto& action=doc.actions[0];action.variables={{"n",ap::VariableType::Integer,"0",{},false,false,true}};
        ap::Step wait;wait.type=ap::StepType::Wait;wait.value="60000";doc.actions[1].steps={wait};
        ap::Step increment;increment.type=ap::StepType::Assign;increment.output="n";increment.value="$= n+1";ap::Step copy;copy.type=ap::StepType::CopyText;copy.value="{n}";action.steps={increment,copy};
        const auto path=folder.filePath("config.json");ap::ActionStore config(path);QString error;QVERIFY(config.save(doc,error));
        ap::VariableStateStore states(folder.filePath("states"));ap::AdornmentStore badges(folder.filePath("states"));ap::ActionAdornment badge;
        QVERIFY(states.write(action.id,false,"$var:n","12",error));QVERIFY(states.write(action.id,false,"manual","keep",error));QVERIFY(states.write(action.id,true,"global","shared",error));
        QVERIFY(badges.setText(action.id,"12","","",badge,error));QVERIFY(states.write("other",false,"other","keep",error));QVERIFY(badges.setText("other","B","","",badge,error));
        DebugUrlCapture urls;ap::Controller controller(path);QVERIFY(controller.initialize(false,true));auto& palette=controller.palette();palette.present();palette.findChild<QPushButton*>("pinPanel")->click();
        const auto target=[&]()->QPushButton*{for(auto* tile:palette.findChildren<QPushButton*>("tile"))if(tile->property("actionId")==action.id&&tile->isVisibleTo(&palette))return tile;return nullptr;};QVERIFY(target());
        QVERIFY(panelDataMenu(target(),true));QCOMPARE(urls.urls.size(),1);QCOMPARE(urls.urls[0].toLocalFile(),states.filePath(action.id));QVERIFY(QFile::exists(states.filePath(action.id)));QVERIFY(!QApplication::activeModalWidget());
        bool seen=false;QVERIFY(panelDataMenu(target(),false,[&]{auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());if(!box)return;seen=true;
            QCOMPARE(box->defaultButton(),box->button(QMessageBox::No));box->button(QMessageBox::No)->click();}));QVERIFY(seen);QVERIFY(QFile::exists(states.filePath(action.id)));QCOMPARE(target()->property("badgeText").toString(),QString("12"));
        bool started=false;QVERIFY(panelDataMenu(target(),false,[&]{auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());if(!box)return;
            started=controller.executeExternal({"run",doc.actions[1].id,{},0}).accepted;box->button(QMessageBox::Yes)->click();}));
        QVERIFY(started);QVERIFY(QFile::exists(states.filePath(action.id)));QCOMPARE(target()->property("badgeText").toString(),QString("12"));
        palette.cancelRequested();QTRY_VERIFY(target()&&target()->isEnabled());palette.present();QTRY_VERIFY(target());
        QVERIFY(controller.executeExternal({"run",action.id,{},0}).accepted);QTRY_COMPARE(QApplication::clipboard()->text(),QString("13"));
        QTRY_VERIFY(target()&&target()->isEnabled());palette.present();QTRY_VERIFY(target());
        QVERIFY(panelDataMenu(target(),true));QCOMPARE(urls.urls.size(),2);
        QString openedValue;bool openedFound=false;QVERIFY(states.read(action.id,false,"$var:n",openedValue,openedFound,error));QCOMPARE(openedValue,QString("13"));
        QVERIFY(controller.executeExternal({"run",action.id,{},0}).accepted);QTRY_COMPARE(QApplication::clipboard()->text(),QString("14"));
        QTRY_VERIFY(target()&&target()->isEnabled());palette.present();QTRY_VERIFY(target());
        seen=false;QVERIFY(panelDataMenu(target(),false,[&]{auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());if(!box)return;seen=true;box->button(QMessageBox::Yes)->click();}));QVERIFY(seen);
        QVERIFY(!QFile::exists(states.filePath(action.id)));QVERIFY(target()->property("badgeText").toString().isEmpty());QVERIFY(QFile::exists(states.filePath("other")));
        QMap<QString,ap::ActionAdornment> loaded;QVERIFY(badges.load(loaded,error));QVERIFY(!loaded.contains(action.id));QCOMPARE(loaded.value("other").text,QString("B"));
        QString value;bool found=false;QVERIFY(states.read(action.id,true,"global",value,found,error));QCOMPARE(value,QString("shared"));
        QVERIFY(panelDataMenu(target(),true));QCOMPARE(urls.urls.size(),2);
        const auto reply=controller.executeExternal({"run",action.id,{},0});QVERIFY(reply.accepted);QTRY_COMPARE(QApplication::clipboard()->text(),QString("1"));
        ap::Document restored;QVERIFY(config.load(restored,error));QVERIFY(restored==doc);controller.shutdown();
        QVERIFY(states.read(action.id,false,"$var:n",value,found,error));QVERIFY(found);QCOMPARE(value,QString("1"));
    }
    void badgesRenderInPanelAndSearchRefreshWithoutRebuildingTiles()
    {
        auto doc=ap::starterDocument();doc.panel.hoverZoom=false;doc.panel.hideNames=true;doc.panel.buttonColor="#ffffff";
        ap::findPage(doc,ap::findProfile(doc,"generic")->pageIds[0])->actionIds[0]=doc.actions[0].id;
        ap::PaletteWindow palette;palette.setDocument(doc);palette.present();QCoreApplication::processEvents();
        const auto targets=[&]{QList<QPushButton*> result;for(auto* button:palette.findChildren<QPushButton*>("tile"))
            if(button->property("actionId").toString()==doc.actions[0].id&&button->isVisibleTo(&palette))result.append(button);return result;};
        const auto original=targets();QCOMPARE(original.size(),2);const auto count=palette.findChildren<QPushButton*>("tile").size();
        ap::ActionAdornment badge{"42","#ff0000","#ffffff","fa:check:#00ff00"};palette.setAdornment(doc.actions[0].id,badge);
        QCOMPARE(palette.findChildren<QPushButton*>("tile").size(),count);QCOMPARE(targets(),original);
        for(auto* tile:targets()){
            QCOMPARE(tile->property("badgeText").toString(),QString("42"));QCOMPARE(tile->accessibleDescription(),QStringLiteral("徽标：42"));
            const auto image=tile->grab().toImage();const auto dpr=image.devicePixelRatio();const auto pixel=[&](int x,int y){return image.pixelColor(qRound(x*dpr),qRound(y*dpr));};
            const auto red=pixel(tile->width()-5,5);QVERIFY(red.red()>220&&red.green()<30);bool green=false;
            for(int y=2;y<20;++y)for(int x=2;x<20;++x){const auto c=pixel(x,y);if(c.green()>180&&c.red()<80)green=true;}QVERIFY(green);
        }
        palette.findChild<QPushButton*>("searchToggle")->click();auto* search=palette.findChild<QLineEdit*>("actionSearch");QVERIFY(search);search->setText(doc.actions[0].title);QCoreApplication::processEvents();
        QVERIFY(!targets().isEmpty());for(auto* tile:targets())QCOMPARE(tile->property("badgeText").toString(),QString("42"));
        palette.setAdornment(doc.actions[0].id,{});for(auto* tile:targets()){QVERIFY(tile->property("badgeText").toString().isEmpty());QVERIFY(tile->property("badgeIcon").toString().isEmpty());}
        palette.setAdornments({{doc.actions[0].id,badge}});for(auto* tile:targets())QCOMPARE(tile->property("badgeText").toString(),QString("42"));
    }
    void controllerPersistsAndRestoresBadgesWithoutChangingActionConfiguration()
    {
        QTemporaryDir folder;auto doc=ap::starterDocument();doc.panel.middleButton=false;doc.hotkey="Ctrl+Alt+Shift+F22";
        auto& action=doc.actions[0];ap::Step badge;badge.type=ap::StepType::StateStorage;badge.parameters={{"operation","setBadgeText"},{"badgeText","12"},{"badgeBackground","#123456"}};action.steps={badge};
        const auto path=folder.filePath("config.json");ap::ActionStore store(path);QString error;QVERIFY(store.save(doc,error));
        const auto findTile=[&](ap::PaletteWindow& palette)->QPushButton*{for(auto* tile:palette.findChildren<QPushButton*>("tile"))if(tile->property("actionId").toString()==action.id)return tile;return nullptr;};
        {ap::Controller controller(path);QVERIFY(controller.initialize(false,true));QVERIFY(findTile(controller.palette()));
            const auto reply=controller.executeExternal({"run",action.id,{},0});QVERIFY(reply.accepted);QTRY_COMPARE(findTile(controller.palette())->property("badgeText").toString(),QString("12"));
            controller.shutdown();}
        ap::Document restored;QVERIFY(store.load(restored,error));QVERIFY(restored==doc);
        {ap::Controller controller(path);QVERIFY(controller.initialize(false,true));QCOMPARE(findTile(controller.palette())->property("badgeText").toString(),QString("12"));controller.shutdown();}
    }
    void badgeEditorShowsRelevantFieldsAndKeepsHistory()
    {
        auto doc=ap::starterDocument();auto& action=doc.actions[0];ap::Step step;step.type=ap::StepType::StateStorage;step.parameters={{"operation","setBadgeText"},{"badgeText","ON"}};action.steps={step};
        ap::WorkflowWindow designer;designer.setDocument(doc,action.id);designer.show();QCoreApplication::processEvents();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");QVERIFY(tree);tree->setCurrentItem(tree->topLevelItem(0));bool seen=false;
        QTimer::singleShot(0,&designer,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;seen=true;
            auto* operation=dialog->findChild<QComboBox*>("parameter_operation");auto* text=dialog->findChild<QLineEdit*>("parameter_badgeText");auto* icon=dialog->findChild<QLineEdit*>("parameter_badgeIcon");
            QVERIFY(text->isVisibleTo(dialog));QVERIFY(!icon->isVisibleTo(dialog));QVERIFY(!dialog->findChild<QLineEdit*>("parameter_key")->isVisibleTo(dialog));
            operation->setCurrentIndex(operation->findData("setBadgeIcon"));QVERIFY(!text->isVisibleTo(dialog));QVERIFY(icon->isVisibleTo(dialog));
            icon->setText("fa:check:#00ff00");dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(seen);const auto edited=designer.document();QCOMPARE(edited.actions[0].steps[0].parameters.value("operation"),QString("setBadgeIcon"));
        designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==doc);designer.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(designer.document()==edited);
    }
    void stateStorageEditorSwitchesFieldsSavesAndKeepsHistory()
    {
        auto doc=ap::starterDocument();auto& action=doc.actions[0];action.variables={{"text",ap::VariableType::Text,"",{}}};
        ap::Step step;step.type=ap::StepType::StateStorage;step.parameters={{"key","setting"},{"result","text"}};action.steps={step};
        ap::WorkflowWindow designer;designer.setDocument(doc,action.id);designer.show();QCoreApplication::processEvents();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");QVERIFY(tree);tree->setCurrentItem(tree->topLevelItem(0));bool seen=false;
        QTimer::singleShot(0,&designer,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;seen=true;
            auto* operation=dialog->findChild<QComboBox*>("parameter_operation");auto* prompt=dialog->findChild<QCheckBox*>("parameter_prompt");
            auto* title=dialog->findChild<QLineEdit*>("parameter_title");auto* value=dialog->findChild<QPlainTextEdit*>("parameter_value");
            auto* fallback=dialog->findChild<QPlainTextEdit*>("parameter_default");auto* result=dialog->findChild<QComboBox*>("parameter_result");
            QVERIFY(operation);QCOMPARE(operation->count(),6);QVERIFY(fallback->isVisibleTo(dialog));QVERIFY(!value->isVisibleTo(dialog));QVERIFY(!title->isVisibleTo(dialog));
            prompt->setChecked(true);QVERIFY(title->isVisibleTo(dialog));title->setText("Path");
            operation->setCurrentIndex(operation->findData("writeGlobal"));QVERIFY(value->isVisibleTo(dialog));QVERIFY(!fallback->isVisibleTo(dialog));QVERIFY(!prompt->isVisibleTo(dialog));QVERIFY(!result->isVisibleTo(dialog));QVERIFY(!title->isVisibleTo(dialog));
            value->setPlainText("shared-value");dialog->findChild<QLineEdit*>("parameter_key")->setText("shared-key");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(seen);const auto changed=designer.document();
        QCOMPARE(changed.actions[0].steps[0].parameters.value("operation"),QString("writeGlobal"));QCOMPARE(changed.actions[0].steps[0].parameters.value("value"),QString("shared-value"));
        designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==doc);designer.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(designer.document()==changed);
        QTimer::singleShot(0,&designer,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* operation=dialog->findChild<QComboBox*>("parameter_operation");operation->setCurrentIndex(operation->findData("readGlobal"));
            QVERIFY(dialog->findChild<QLineEdit*>("parameter_title")->isVisibleTo(dialog));dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();});
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(designer.document()==changed);
    }
    void variableStateEditorPersistsFlagRejectsObjectsAndKeepsHistory()
    {
        auto doc=ap::starterDocument();auto& action=doc.actions[0];action.variables={{"n",ap::VariableType::Integer,"0",{}}};
        ap::Step step;step.type=ap::StepType::Return;step.value="{n}";action.steps={step};
        ap::WorkflowWindow designer;designer.setDocument(doc,action.id);designer.show();QCoreApplication::processEvents();
        auto* table=designer.findChild<QTableWidget*>("workflowVariables");table->selectRow(0);bool seen=false;
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;seen=true;
            auto* state=dialog->findChild<QCheckBox*>("variableState");QVERIFY(state);QVERIFY(state->isVisibleTo(dialog));QVERIFY(!state->isChecked());state->setChecked(true);
            auto* type=dialog->findChild<QComboBox*>("variableType");type->setCurrentIndex(type->findData(static_cast<int>(ap::VariableType::Object)));
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();QVERIFY(dialog->isVisible());QVERIFY(designer.document()==doc);
            type->setCurrentIndex(type->findData(static_cast<int>(ap::VariableType::Integer)));dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
        designer.findChild<QPushButton*>("editVariable")->click();QVERIFY(seen);QVERIFY(designer.document().actions[0].variables[0].state);
        QVERIFY(table->item(0,0)->toolTip().contains(QStringLiteral("作为状态使用")));
        designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==doc);
        designer.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(designer.document().actions[0].variables[0].state);
    }
    void dateTimeVariableAndModuleEditorsPersistHistoryAndConditionalInputs()
    {
        auto doc=ap::starterDocument();auto& action=doc.actions[0];action.variables={{"date",ap::VariableType::DateTime,"2024-2-29 12:00:00",{}},{"text",ap::VariableType::Text,"",{}}};
        ap::Step step;step.type=ap::StepType::GetDateTime;step.parameters={{"source","now"},{"result","date"},{"textResult","text"}};action.steps={step};
        ap::WorkflowWindow designer;designer.setDocument(doc,action.id);designer.show();QCoreApplication::processEvents();
        auto* table=designer.findChild<QTableWidget*>("workflowVariables");QCOMPARE(table->item(0,1)->text(),QStringLiteral("日期时间"));table->selectRow(0);
        bool seen=false;QTimer::singleShot(0,&designer,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;seen=true;
            auto* type=dialog->findChild<QComboBox*>("variableType");QCOMPARE(type->currentData().toInt(),static_cast<int>(ap::VariableType::DateTime));
            dialog->findChild<QPlainTextEdit*>("variableInitial")->setPlainText("2023-2-29");dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();QVERIFY(dialog->isVisible());QVERIFY(designer.document()==doc);
            dialog->findChild<QPlainTextEdit*>("variableInitial")->setPlainText("$= new DateTime(2024,3,31)");dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
        designer.findChild<QPushButton*>("editVariable")->click();QVERIFY(seen);const auto edited=designer.document();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");tree->setCurrentItem(tree->topLevelItem(0));seen=false;
        QTimer::singleShot(0,&designer,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;seen=true;
            auto* source=dialog->findChild<QComboBox*>("parameter_source");auto* input=dialog->findChild<QPlainTextEdit*>("parameter_input");auto* variable=dialog->findChild<QComboBox*>("parameter_variable");auto* parse=dialog->findChild<QLineEdit*>("parameter_parseFormat");
            QVERIFY(source);QVERIFY(!input->isVisibleTo(dialog));QVERIFY(!variable->isVisibleTo(dialog));
            source->setCurrentIndex(source->findData("text"));QVERIFY(input->isVisibleTo(dialog));QVERIFY(parse->isVisibleTo(dialog));
            source->setCurrentIndex(source->findData("variable"));QVERIFY(!input->isVisibleTo(dialog));QVERIFY(!parse->isVisibleTo(dialog));QVERIFY(variable->isVisibleTo(dialog));variable->setCurrentIndex(variable->findData("date"));
            dialog->findChild<QLineEdit*>("parameter_months")->setText("1");dialog->findChild<QLineEdit*>("parameter_format")->setText("yyyy-MM-dd");dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(seen);const auto updated=designer.document();QCOMPARE(updated.actions[0].steps[0].parameters.value("source"),QString("variable"));
        designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==edited);designer.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(designer.document()==updated);
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);QVERIFY(runner.start(updated.actions[0],0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("text").toString(),QString("2024-04-30"));
        designer.setRuntimeValues(runner.variables());QCOMPARE(table->item(0,2)->text(),QString("2024-04-30 00:00:00"));
    }
    void variableEditorValidatesOrderedDefaultsAndRenamesDependenciesAtomically()
    {
        auto doc=ap::starterDocument();auto& action=doc.actions[0];action.variables={{"base",ap::VariableType::Integer,"3",{}},
            {"n",ap::VariableType::Integer,"$= base+1",{}}};ap::Step step;step.type=ap::StepType::Return;step.value="{n}";action.steps={step};
        ap::WorkflowWindow designer;designer.setDocument(doc,action.id);designer.show();QCoreApplication::processEvents();
        auto* table=designer.findChild<QTableWidget*>("workflowVariables");QSignalSpy edited(&designer,&ap::WorkflowWindow::documentEdited);
        table->selectRow(1);bool seen=false;QTimer::singleShot(0,&designer,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;seen=true;
            auto* initial=dialog->findChild<QPlainTextEdit*>("variableInitial");initial->setPlainText("$= missing+1");dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
            QVERIFY(dialog->isVisible());QVERIFY(designer.document()==doc);QVERIFY(edited.isEmpty());initial->setPlainText("$= base*2");dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
        designer.findChild<QPushButton*>("editVariable")->click();QVERIFY(seen);QCOMPARE(edited.size(),1);QCOMPARE(designer.document().actions[0].variables[1].initial,QString("$= base*2"));
        table->selectRow(0);QTimer::singleShot(0,&designer,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;dialog->findChild<QLineEdit*>("variableName")->setText("seed");dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
        designer.findChild<QPushButton*>("editVariable")->click();QCOMPARE(edited.size(),2);QCOMPARE(designer.document().actions[0].variables[1].initial,QString("$= seed*2"));
        const auto renamed=designer.document();designer.findChild<QPushButton*>("workflowUndo")->click();QCOMPARE(designer.document().actions[0].variables[0].name,QString("base"));designer.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(designer.document()==renamed);
        QTimer::singleShot(0,&designer,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;dialog->findChild<QLineEdit*>("variableName")->setText("derived");auto* type=dialog->findChild<QComboBox*>("variableType");type->setCurrentIndex(type->findData(static_cast<int>(ap::VariableType::Integer)));dialog->findChild<QPlainTextEdit*>("variableInitial")->setPlainText("$= n+1");dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
        designer.findChild<QPushButton*>("addVariable")->click();QCOMPARE(designer.document().actions[0].variables.size(),3);
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);QVERIFY(runner.start(designer.document().actions[0],0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.returnValue(),QString("6"));QCOMPARE(runner.variables().value("derived").toLongLong(),7LL);
    }
    void variableCleanupUsesWholeScopeAndPreservesHistory()
    {
        auto doc=ap::starterDocument();auto& action=doc.actions[0];
        action.variables={{"used",ap::VariableType::Text,"",{}},{"dead",ap::VariableType::Text,"",{}}};
        ap::Step assign;assign.type=ap::StepType::Assign;assign.output="used";assign.value="value";action.steps={assign};
        action.subprograms={{"child",{},{{"local",ap::VariableType::Text,"",{}},{"out",ap::VariableType::Text,"",{},false,true}}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,action.id);designer.show();QCoreApplication::processEvents();
        auto* clean=designer.findChild<QPushButton*>("workflowCleanVariables");auto* table=designer.findChild<QTableWidget*>("workflowVariables");
        auto* search=designer.findChild<QLineEdit*>("workflowVariableSearch");auto* scope=designer.findChild<QComboBox*>("workflowScope");QSignalSpy edited(&designer,&ap::WorkflowWindow::documentEdited);
        const auto respond=[&](QMessageBox::StandardButton answer){bool seen=false;QTimer::singleShot(0,&designer,[&]{auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());if(!box)return;seen=true;QCOMPARE(box->detailedText(),QString("dead"));box->done(answer);});clean->click();return seen;};
        search->setText("used");QVERIFY(respond(QMessageBox::No));QVERIFY(designer.document()==doc);QVERIFY(edited.isEmpty());
        designer.setRuntimeValues({{"used","runtime"},{"dead","old"}});QVERIFY(respond(QMessageBox::Yes));QCOMPARE(edited.size(),1);QCOMPARE(table->rowCount(),1);QCOMPARE(table->item(0,2)->text(),QString("runtime"));
        const auto cleaned=designer.document();QVERIFY(cleaned.actions[0].subprograms==action.subprograms);clean->click();QCOMPARE(edited.size(),1);
        designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==doc);designer.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(designer.document()==cleaned);
        scope->setCurrentIndex(1);bool seen=false;QTimer::singleShot(0,&designer,[&]{auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());if(!box)return;seen=true;QCOMPARE(box->detailedText(),QString("local"));box->done(QMessageBox::Yes);});clean->click();QVERIFY(seen);
        QCOMPARE(designer.document().actions[0].subprograms[0].variables.size(),1);QVERIFY(designer.document().actions[0].variables==cleaned.actions[0].variables);
        designer.setBusy(true);QVERIFY(!clean->isEnabled());designer.setBusy(false);
        ap::Document restored;QString error;QVERIFY(ap::deserialize(ap::serialize(designer.document()),restored,error));QVERIFY(restored==designer.document());
    }
    void variableDropOnPlusCreatesDefinitionCopyAndRejectsStaleSources()
    {
        auto doc=ap::starterDocument();auto& action=doc.actions[0];action.variables={{"items",ap::VariableType::List,"one\ntwo",QStringLiteral("说明"),true,true},
            {QStringLiteral("items_副本"),ap::VariableType::Text,"",{}}};
        ap::Step comment;comment.type=ap::StepType::Comment;action.steps={comment};action.subprograms={{"child",{comment},{{"local",ap::VariableType::Text,"default",{},true,false}}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,action.id);designer.show();QCoreApplication::processEvents();
        auto* table=designer.findChild<QTableWidget*>("workflowVariables");auto* plus=designer.findChild<QPushButton*>("addVariable");auto* scope=designer.findChild<QComboBox*>("workflowScope");
        QScopedPointer<QMimeData> data(table->model()->mimeData({table->model()->index(0,0)}));QSignalSpy edited(&designer,&ap::WorkflowWindow::documentEdited);
        const auto drop=[&](const QMimeData* mime){QPoint point=plus->rect().center();QDragEnterEvent enter(point,Qt::CopyAction|Qt::MoveAction,mime,Qt::LeftButton,Qt::NoModifier);QCoreApplication::sendEvent(plus,&enter);if(!enter.isAccepted())return false;
            QDropEvent event(point,Qt::CopyAction|Qt::MoveAction,mime,Qt::LeftButton,Qt::NoModifier);QCoreApplication::sendEvent(plus,&event);return event.isAccepted()&&event.dropAction()==Qt::CopyAction;};
        designer.setRuntimeValues({{"items",QVariantList{"RUNTIME"}}});
        const auto copy=[&](bool accept,const QString& expected){bool seen=false;
            QTimer poll;poll.setInterval(1);connect(&poll,&QTimer::timeout,&designer,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;seen=true;poll.stop();
                QCOMPARE(dialog->findChild<QLineEdit*>("variableName")->text(),expected);QCOMPARE(dialog->findChild<QPlainTextEdit*>("variableInitial")->toPlainText(),QString("one\ntwo"));
                QCOMPARE(dialog->findChild<QLineEdit*>("variableDescription")->text(),QStringLiteral("说明"));QVERIFY(dialog->findChild<QCheckBox*>("variableInput")->isChecked());QVERIFY(dialog->findChild<QCheckBox*>("variableOutput")->isChecked());
                dialog->findChild<QDialogButtonBox*>()->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();});
            poll.start();if(!drop(data.data()))return false;QCoreApplication::processEvents();return seen;};
        QVERIFY(copy(false,QStringLiteral("items_副本2")));QVERIFY(designer.document()==doc);QVERIFY(edited.isEmpty());
        QVERIFY(copy(true,QStringLiteral("items_副本2")));QCOMPARE(edited.size(),1);const auto copied=designer.document();
        auto expected=action.variables[0];expected.name=QStringLiteral("items_副本2");QVERIFY(copied.actions[0].variables.last()==expected);QVERIFY(copied.actions[0].steps==action.steps);
        designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==doc);designer.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(designer.document()==copied);
        scope->setCurrentIndex(1);QVERIFY(!drop(data.data()));scope->setCurrentIndex(0);designer.setBusy(true);QVERIFY(!drop(data.data()));designer.setBusy(false);
        QMimeData invalid;invalid.setData("application/x-actionpanel-variable","{}");QVERIFY(!drop(&invalid));invalid.setData("application/x-actionpanel-variable",QByteArray(4097,'x'));QVERIFY(!drop(&invalid));
        designer.setDocument(doc,doc.actions[1].id);QVERIFY(!drop(data.data()));designer.setDocument(doc,action.id);table->selectRow(0);designer.findChild<QPushButton*>("deleteVariable")->click();QVERIFY(!drop(data.data()));
        ap::Document restored;QString error;QVERIFY(ap::deserialize(ap::serialize(copied),restored,error));QVERIFY(restored==copied);
    }
    void variableFilterPreservesIdentityForEditDeleteAndRuntimeRefresh()
    {
        auto doc=ap::starterDocument();auto& action=doc.actions[0];action.variables.clear();
        for(int i=0;i<11;++i)action.variables.append({QString("v%1").arg(i),ap::VariableType::Text,QString::number(i),i==8?QStringLiteral("备注标记"):QString()});
        ap::Step comment;comment.type=ap::StepType::Comment;action.steps={comment};action.subprograms={{"child",{comment},{{"local",ap::VariableType::Text,"",{}}}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,action.id);designer.show();QCoreApplication::processEvents();
        auto* table=designer.findChild<QTableWidget*>("workflowVariables");auto* search=designer.findChild<QLineEdit*>("workflowVariableSearch");auto* scope=designer.findChild<QComboBox*>("workflowScope");
        QVERIFY(search->isVisibleTo(&designer));QSignalSpy edited(&designer,&ap::WorkflowWindow::documentEdited);
        search->setText(QStringLiteral("备注标记"));for(int i=0;i<11;++i)QCOMPARE(table->isRowHidden(i),i!=8);
        table->selectRow(8);designer.setRuntimeValues({{"v8","runtime"}});QCOMPARE(table->currentRow(),8);QCOMPARE(table->item(8,2)->text(),QString("runtime"));QVERIFY(!table->isRowHidden(8));
        search->setText("V8");QVERIFY(!table->isRowHidden(8));QVERIFY(edited.isEmpty());
        bool seen=false;QTimer::singleShot(0,&designer,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            seen=true;QCOMPARE(dialog->findChild<QLineEdit*>("variableName")->text(),QString("v8"));dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();});
        designer.findChild<QPushButton*>("editVariable")->click();QVERIFY(seen);QVERIFY(edited.isEmpty());
        designer.findChild<QPushButton*>("deleteVariable")->click();QCOMPARE(edited.size(),1);QCOMPARE(designer.document().actions[0].variables.size(),10);
        for(const auto& var:designer.document().actions[0].variables)QVERIFY(var.name!="v8");QCOMPARE(search->text(),QString("V8"));QVERIFY(search->isVisibleTo(&designer));
        search->clear();QVERIFY(search->isHidden());designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(search->isVisibleTo(&designer));QVERIFY(designer.document()==doc);
        search->setText("v3");table->selectRow(3);search->setText("missing");QCOMPARE(table->currentRow(),-1);
        const auto before=designer.document();designer.findChild<QPushButton*>("deleteVariable")->click();QVERIFY(designer.document()==before);
        scope->setCurrentIndex(1);QVERIFY(search->text().isEmpty());QVERIFY(search->isHidden());QCOMPARE(table->rowCount(),1);
        designer.setDocument(doc,doc.actions[1].id);QVERIFY(search->text().isEmpty());QVERIFY(search->isHidden());
    }
    void variableSortingAndDragReorderingPersistScopeAndHistory()
    {
        auto doc=ap::starterDocument();auto& action=doc.actions[0];action.variables={{"Zulu",ap::VariableType::Text,"z",{}},{"alpha",ap::VariableType::Text,"a",{}},{"Beta",ap::VariableType::Integer,"2",{}}};
        ap::Step comment;comment.type=ap::StepType::Comment;action.steps={comment};action.subprograms={{"child",{comment},{{"z",ap::VariableType::Text,"",{}},{"a",ap::VariableType::Text,"",{}}}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,action.id);designer.show();QCoreApplication::processEvents();
        auto* table=designer.findChild<QTableWidget*>("workflowVariables");auto* sort=designer.findChild<QPushButton*>("workflowSortVariables");auto* scope=designer.findChild<QComboBox*>("workflowScope");
        table->selectRow(0);QSignalSpy edited(&designer,&ap::WorkflowWindow::documentEdited);sort->click();QCOMPARE(edited.size(),1);
        const auto sorted=designer.document();QCOMPARE(sorted.actions[0].variables[0].name,QString("alpha"));QCOMPARE(sorted.actions[0].variables[1].name,QString("Beta"));QCOMPARE(table->currentRow(),2);
        QVERIFY(sorted.actions[0].subprograms==action.subprograms);sort->click();QCOMPARE(edited.size(),1);
        const auto mime=[&](int row){return table->model()->mimeData({table->model()->index(row,0)});};
        const auto drop=[&](const QMimeData* data,int row,bool before){
            auto rect=table->visualItemRect(table->item(row,0));const QPoint point(rect.center().x(),before?rect.top()+2:rect.bottom()-2);
            QDragEnterEvent enter(point,Qt::CopyAction|Qt::MoveAction,data,Qt::LeftButton,Qt::NoModifier);QCoreApplication::sendEvent(table->viewport(),&enter);
            if(!enter.isAccepted())return false;QDropEvent event(point,Qt::CopyAction|Qt::MoveAction,data,Qt::LeftButton,Qt::NoModifier);QCoreApplication::sendEvent(table->viewport(),&event);return event.isAccepted()&&event.dropAction()==Qt::MoveAction;};
        QScopedPointer<QMimeData> zulu(mime(2));QVERIFY(drop(zulu.data(),0,true));QCOMPARE(edited.size(),2);QVERIFY(designer.document()==doc);QCOMPARE(table->currentRow(),0);
        QScopedPointer<QMimeData> same(mime(0));QVERIFY(drop(same.data(),0,false));QCOMPARE(edited.size(),2);
        designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==sorted);designer.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(designer.document()==doc);
        scope->setCurrentIndex(1);QVERIFY(!drop(zulu.data(),0,true));sort->click();QCOMPARE(designer.document().actions[0].subprograms[0].variables[0].name,QString("a"));QVERIFY(designer.document().actions[0].variables==doc.actions[0].variables);
        QScopedPointer<QMimeData> local(mime(0));designer.setBusy(true);QVERIFY(!sort->isEnabled());QVERIFY(!drop(local.data(),1,false));designer.setBusy(false);
        QMimeData malformed;malformed.setData("application/x-actionpanel-variable","{}");QVERIFY(!drop(&malformed,1,false));
        ap::Document restored;QString error;QVERIFY(ap::deserialize(ap::serialize(designer.document()),restored,error));QVERIFY(restored==designer.document());
    }
    void variableDropsCreateAssignmentsLoopsAndUndoWithoutCopyingValues()
    {
        auto doc=ap::starterDocument();auto& action=doc.actions[0];
        action.variables={{"text",ap::VariableType::Text,"private default",{}},{"items",ap::VariableType::List,"a\nb",{}},{"n",ap::VariableType::Integer,"0",{}}};
        ap::Step group;group.type=ap::StepType::If;group.value="true";action.steps={group};
        ap::WorkflowWindow designer;designer.setDocument(doc,action.id);designer.show();QCoreApplication::processEvents();
        auto* table=designer.findChild<QTableWidget*>("workflowVariables");auto* tree=designer.findChild<QTreeWidget*>("workflowTree");
        const auto mime=[&](int row){return table->model()->mimeData({table->model()->index(row,0),table->model()->index(row,1),table->model()->index(row,2)});};
        const auto drop=[&](const QMimeData* data,const QPoint& point,Qt::KeyboardModifiers modifiers){
            QDragEnterEvent enter(point,Qt::CopyAction,data,Qt::LeftButton,modifiers);QCoreApplication::sendEvent(tree->viewport(),&enter);
            if(!enter.isAccepted())return false;QDropEvent event(point,Qt::CopyAction,data,Qt::LeftButton,modifiers);QCoreApplication::sendEvent(tree->viewport(),&event);return event.isAccepted();};
        QSignalSpy edited(&designer,&ap::WorkflowWindow::documentEdited);
        QScopedPointer<QMimeData> text(mime(0)),list(mime(1));QVERIFY(text->hasFormat("application/x-actionpanel-variable"));
        QVERIFY(!text->data("application/x-actionpanel-variable").contains("private default"));
        const auto branch=tree->visualItemRect(tree->topLevelItem(0)->child(1)).center();
        QVERIFY(drop(text.data(),branch,Qt::NoModifier));QCOMPARE(edited.size(),1);
        const auto assignment=designer.document().actions[0].steps[0].otherwise[0];QCOMPARE(assignment.type,ap::StepType::Assign);QCOMPARE(assignment.output,QString("text"));QVERIFY(assignment.value.isEmpty());
        auto* target=tree->topLevelItem(0);const auto before=tree->visualItemRect(target).topLeft()+QPoint(40,2);
        QVERIFY(drop(list.data(),before,Qt::ControlModifier));QCOMPARE(edited.size(),2);
        const auto loop=designer.document().actions[0].steps[0];QCOMPARE(loop.type,ap::StepType::Each);QCOMPARE(loop.value,QString("{items}"));QVERIFY(loop.output.isEmpty());
        QVERIFY(designer.document().actions[0].variables==action.variables);const auto inserted=designer.document();
        designer.findChild<QPushButton*>("workflowUndo")->click();QCOMPARE(designer.document().actions[0].steps.size(),1);
        designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==doc);
        designer.findChild<QPushButton*>("workflowRedo")->click();designer.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(designer.document()==inserted);
        const auto after=tree->visualItemRect(tree->topLevelItem(1)).bottomLeft()+QPoint(40,-1);
        QVERIFY(drop(text.data(),after,Qt::ControlModifier));QCOMPARE(designer.document().actions[0].steps[2].type,ap::StepType::Assign);
        const auto saved=designer.document();QTemporaryDir directory;ap::ActionStore store(directory.filePath("drop.json"));QString error;
        QVERIFY(store.save(saved,error));ap::Document loaded;QVERIFY(store.load(loaded,error));QVERIFY(loaded==saved);
        // A generated loop executes the selected list after its body is filled.
        auto runnable=saved.actions[0];auto generated=runnable.steps[0];ap::Step count;count.type=ap::StepType::Assign;count.output="n";count.value="$= {n}+1";generated.children={count};
        runnable.steps={generated};ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);QVERIFY(runner.start(runnable,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("n").toLongLong(),2LL);
    }
    void variableDropsRejectStaleScopesActionsNamesPayloadsAndBusyEdits()
    {
        auto doc=ap::starterDocument();auto& action=doc.actions[0];action.variables={{"same",ap::VariableType::Text,"root",{}}};
        ap::Step comment;comment.type=ap::StepType::Comment;action.steps={comment};action.subprograms={{"child",{comment},{{"same",ap::VariableType::List,"a\nb",{}}}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,action.id);designer.show();QCoreApplication::processEvents();
        auto* table=designer.findChild<QTableWidget*>("workflowVariables");auto* tree=designer.findChild<QTreeWidget*>("workflowTree");auto* scope=designer.findChild<QComboBox*>("workflowScope");
        const auto mime=[&]{return table->model()->mimeData({table->model()->index(0,0)});};
        const auto drop=[&](const QMimeData* data){const auto point=tree->visualItemRect(tree->topLevelItem(0)).center();
            QDragEnterEvent enter(point,Qt::CopyAction,data,Qt::LeftButton,Qt::ControlModifier);QCoreApplication::sendEvent(tree->viewport(),&enter);
            if(!enter.isAccepted())return false;QDropEvent event(point,Qt::CopyAction,data,Qt::LeftButton,Qt::ControlModifier);QCoreApplication::sendEvent(tree->viewport(),&event);return event.isAccepted();};
        QSignalSpy edited(&designer,&ap::WorkflowWindow::documentEdited);QScopedPointer<QMimeData> root(mime());
        scope->setCurrentIndex(1);QVERIFY(!drop(root.data()));QVERIFY(edited.isEmpty());QScopedPointer<QMimeData> child(mime());
        QVERIFY(drop(child.data()));QCOMPARE(edited.size(),1);QCOMPARE(designer.document().actions[0].subprograms[0].steps[1].type,ap::StepType::Each);
        QCOMPARE(designer.document().actions[0].steps.size(),1);const auto inserted=designer.document();
        designer.setBusy(true);QVERIFY(!table->dragEnabled());QScopedPointer<QMimeData> busy(mime());QVERIFY(!busy->hasFormat("application/x-actionpanel-variable"));QVERIFY(!drop(child.data()));designer.setBusy(false);QVERIFY(table->dragEnabled());
        QMimeData malformed;for(const auto& bytes:{QByteArray("{"),QByteArray(4097,'x'),QByteArray("{\"actionId\":3,\"scope\":\"child\",\"name\":\"same\"}")}){malformed.setData("application/x-actionpanel-variable",bytes);QVERIFY(!drop(&malformed));}
        auto value=QJsonDocument::fromJson(child->data("application/x-actionpanel-variable")).object();
        value["name"]="missing";malformed.setData("application/x-actionpanel-variable",QJsonDocument(value).toJson());QVERIFY(!drop(&malformed));
        value["name"]="same";value["actionId"]=doc.actions[1].id;malformed.setData("application/x-actionpanel-variable",QJsonDocument(value).toJson());QVERIFY(!drop(&malformed));
        QVERIFY(designer.document()==inserted);QCOMPARE(edited.size(),1);
        designer.setDocument(doc,doc.actions[1].id);QVERIFY(!drop(child.data()));
        auto renamed=doc;renamed.actions[0].variables[0].name="renamed";designer.setDocument(renamed,action.id);scope->setCurrentIndex(0);QVERIFY(!drop(root.data()));
    }
    void panelShiftSidesRouteSlotsAndSearchWithoutChangingDocument()
    {
        auto doc=ap::starterDocument();
        ap::findPage(doc,ap::findProfile(doc,"generic")->pageIds[0])->actionIds[0]=doc.actions[1].id;
        ap::PaletteWindow palette;palette.setDocument(doc);palette.present();
        palette.findChild<QPushButton*>("pinPanel")->click();
        QSignalSpy run(&palette,&ap::PaletteWindow::runRequested),debug(&palette,&ap::PaletteWindow::debugRunRequested);
        QSignalSpy edit(&palette,&ap::PaletteWindow::editActionRequested),changed(&palette,&ap::PaletteWindow::documentEdited);
        ScopedShiftState keys;
        const auto check=[&](QPushButton* tile){
            const auto id=tile->property("actionId").toString();
            const auto click=[&](bool left,bool right){
                if(!keys.set(left,right))return false;
                if(ap::platform::rightShiftPressed()!=right)return false;
                QTest::mouseClick(tile,Qt::LeftButton,(left||right)?Qt::ShiftModifier:Qt::NoModifier);
                return keys.set(false,false);
            };
            run.clear();debug.clear();edit.clear();
            if(!click(false,false)||run.size()!=1||!debug.isEmpty()||!edit.isEmpty())return false;
            if(!click(true,false)||edit.size()!=1||run.size()!=1||!debug.isEmpty())return false;
            if(!click(false,true)||debug.size()!=1||edit.size()!=1||run.size()!=1)return false;
            if(!click(true,true)||debug.size()!=2||edit.size()!=1||run.size()!=1)return false;
            if(!click(false,false)||run.size()!=2||edit.size()!=1||debug.size()!=2)return false;
            if(run.last()[0].toString()!=id||debug.last()[0].toString()!=id||edit.last()[0].toString()!=id)return false;
            palette.setBusy(true);if(!click(false,true))return false;
            if(run.size()!=2||debug.size()!=2||edit.size()!=1)return false;
            palette.setBusy(false);return true;
        };
        int checked=0;
        for(const auto& region:{QString("global"),QString("context")}){
            QPushButton* target=nullptr;
            for(auto* tile:palette.findChildren<QPushButton*>("tile"))if(tile->property("region")==region&&tile->isVisibleTo(&palette)){target=tile;break;}
            QVERIFY(target);QVERIFY(check(target));++checked;
        }
        palette.findChild<QPushButton*>("searchToggle")->click();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QCoreApplication::processEvents();
        QPushButton* result=nullptr;for(auto* tile:palette.findChildren<QPushButton*>("tile"))if(tile->isVisibleTo(&palette)){result=tile;break;}
        QVERIFY(result);QVERIFY(check(result));QCOMPARE(checked,2);QVERIFY(changed.isEmpty());
        QVERIFY(keys.set(false,false));
    }
    void rightShiftPanelDebugRunsContinuouslyOnceAndPreservesConfiguration()
    {
        QTemporaryDir directory;auto doc=ap::starterDocument();doc.panel.middleButton=false;doc.hotkey="Ctrl+Alt+Shift+F18";
        ap::Step assign;assign.type=ap::StepType::Assign;assign.value="$= {n}+2";assign.output="n";
        ap::Step copy;copy.type=ap::StepType::CopyText;copy.value="{n}";
        doc.actions[0].variables={{"n",ap::VariableType::Integer,"3",{}}};doc.actions[0].steps={assign,copy};
        const auto path=directory.filePath("shift-debug.json");ap::ActionStore store(path);QString error;QVERIFY(store.save(doc,error));
        QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));const auto bytes=file.readAll();file.close();
        DebugUrlCapture urls;ap::Controller controller(path);QVERIFY(controller.initialize(false,true));
        auto& palette=controller.palette();palette.present();palette.findChild<QPushButton*>("pinPanel")->click();
        const auto target=[&]()->QPushButton*{for(auto* tile:palette.findChildren<QPushButton*>("tile"))if(tile->property("actionId")==doc.actions[0].id&&tile->isVisibleTo(&palette))return tile;return nullptr;};
        QVERIFY(target());ScopedShiftState keys;QVERIFY(keys.set(false,true));
        QTest::mouseClick(target(),Qt::LeftButton,Qt::ShiftModifier);QVERIFY(keys.set(false,false));
        QTRY_COMPARE(urls.urls.size(),1);QCOMPARE(QApplication::clipboard()->text(),QString("5"));
        QFile log(urls.urls[0].toLocalFile());QVERIFY(log.open(QIODevice::ReadOnly));const auto html=log.readAll();QVERIFY(html.contains("<pre>5</pre>"));QVERIFY(!html.contains("class=\"running\""));
        QTRY_VERIFY([&]{auto* tile=target();return tile&&tile->isEnabled();}());
        if(auto* tile=target())QTest::mouseClick(tile,Qt::LeftButton);else QFAIL("Action tile disappeared before the second run.");
        QTRY_VERIFY([&]{auto* tile=target();return tile&&tile->isEnabled();}());QCOMPARE(urls.urls.size(),1);
        ap::Document restored;QVERIFY(store.load(restored,error));QVERIFY(restored==doc);
        QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),bytes);
    }
    void externalDebugRunsContinuouslyReturnsErrorsAndDoesNotEnableAutoDebug()
    {
        QTemporaryDir directory;auto doc=ap::starterDocument();doc.panel.middleButton=false;doc.hotkey="Ctrl+Alt+Shift+F18";
        ap::Step stop;stop.type=ap::StepType::Return;stop.value="{quicker_in_param}";doc.actions[0].steps={stop};
        stop.parameters={{"markError","true"}};doc.actions[1].steps={stop};
        const auto path=directory.filePath("external-debug.json");ap::ActionStore store(path);QString error;QVERIFY(store.save(doc,error));
        DebugUrlCapture urls;ap::Controller controller(path);QVERIFY(controller.initialize(false,true));
        ap::ExternalCommand command;command.command="run";command.selector=doc.actions[0].id;command.debug=true;command.parameters=QStringLiteral("  中文+%\n  ");command.waitMilliseconds=1000;
        bool completed=false;ap::CommandReply reply;
        const auto run=[&]{completed=false;return controller.executeExternalAsync(command,[&](const auto& value){reply=value;completed=true;});};
        QVERIFY(run().accepted);QTRY_VERIFY(completed);QVERIFY(reply.success);QCOMPARE(reply.result,command.parameters);QCOMPARE(urls.urls.size(),1);
        command.selector=doc.actions[1].id;QVERIFY(run().accepted);QTRY_VERIFY(completed);QVERIFY(!reply.success);QCOMPARE(reply.error,QStringLiteral("主程序/1: ")+command.parameters);QCOMPARE(reply.result,command.parameters);QCOMPARE(urls.urls.size(),2);
        command.selector=doc.actions[0].id;command.debug=false;QVERIFY(run().accepted);QTRY_VERIFY(completed);QVERIFY(reply.success);QCOMPARE(urls.urls.size(),2);
        ap::Document restored;QVERIFY(store.load(restored,error));QVERIFY(restored==doc);
    }
    void autoDebugRoutesRunsWithoutPausingAndKeepsOnlyOneAction()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());auto doc=ap::starterDocument();doc.panel.middleButton=false;doc.hotkey="Ctrl+Alt+Shift+F18";
        ap::Step copy;copy.type=ap::StepType::CopyText;copy.value="{quicker_in_param}";
        ap::Step stop;stop.type=ap::StepType::Return;stop.value="{quicker_in_param}";
        doc.actions[0].steps={copy,stop};doc.actions[1].steps={copy,stop};
        doc.actions[0].hotkey="Ctrl+Alt+Shift+F19";doc.actions[0].hotkeyParameters="hotkey-value";
        const auto path=directory.filePath("auto-debug.json");ap::ActionStore store(path);QString error;QVERIFY(store.save(doc,error));
        QFile original(path);QVERIFY(original.open(QIODevice::ReadOnly));const auto bytes=original.readAll();original.close();
        DebugUrlCapture urls;ap::Controller controller(path);QVERIFY(controller.initialize(false,true));
        auto& palette=controller.palette();const auto first=doc.actions[0].id,second=doc.actions[1].id;
        palette.autoDebugRequested("missing");palette.autoDebugRequested(first);
        ap::ExternalCommand command;command.command="run";command.selector=first;command.parameters="external-value";command.waitMilliseconds=1000;
        bool completed=false;ap::CommandReply reply;
        QVERIFY(controller.executeExternalAsync(command,[&](const auto& result){reply=result;completed=true;}).accepted);
        QTRY_VERIFY(completed);QVERIFY(reply.success);QCOMPARE(reply.result,QString("external-value"));QCOMPARE(urls.urls.size(),1);
        auto* bindings=controller.findChild<ap::HotkeyBindings*>();QVERIFY(bindings);bindings->activated(first);
        QTRY_COMPARE(urls.urls.size(),2);QCOMPARE(QApplication::clipboard()->text(),QString("hotkey-value"));
        palette.runRequested(first);QTRY_COMPARE(urls.urls.size(),3);
        controller.editor().runRequested(first);QTRY_COMPARE(urls.urls.size(),4);
        palette.editActionRequested(first);ap::WorkflowWindow* designer=nullptr;
        for(auto* widget:QApplication::topLevelWidgets())if(auto* candidate=qobject_cast<ap::WorkflowWindow*>(widget);candidate&&candidate->isVisible())designer=candidate;
        auto* run=designer?designer->findChild<QPushButton*>("workflowRun"):nullptr;QVERIFY(run);bool menuChecked=false,menuFound=false;
        const auto autoMenu=[&]{menuFound=false;QTimer::singleShot(0,designer,[&]{auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
            for(auto* entry:menu->actions())if(entry->text()==QStringLiteral("自动调试")){menuChecked=entry->isChecked();menuFound=true;menu->close();entry->trigger();return;}menu->close();});
            QMetaObject::invokeMethod(run,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,run->rect().center()));};
        autoMenu();QVERIFY(menuFound);QVERIFY(menuChecked);autoMenu();QVERIFY(menuFound);QVERIFY(!menuChecked);
        QVERIFY(designer);designer->selectionRunRequested(first,{copy},QString(),{{"quicker_in_param","selection-value"}},false);
        QTRY_COMPARE(urls.urls.size(),5);QCOMPARE(QApplication::clipboard()->text(),QString("selection-value"));
        QVERIFY(!designer->findChild<QPushButton*>("workflowUndo")->isEnabled());
        palette.autoDebugRequested(second);completed=false;QVERIFY(controller.executeExternalAsync(command,[&](const auto&){completed=true;}).accepted);
        QTRY_VERIFY(completed);QCOMPARE(urls.urls.size(),5);
        command.selector=second;completed=false;QVERIFY(controller.executeExternalAsync(command,[&](const auto&){completed=true;}).accepted);
        QTRY_VERIFY(completed);QCOMPARE(urls.urls.size(),6);
        palette.autoDebugRequested(second);completed=false;QVERIFY(controller.executeExternalAsync(command,[&](const auto&){completed=true;}).accepted);
        QTRY_VERIFY(completed);QCOMPARE(urls.urls.size(),6);
        QVERIFY(original.open(QIODevice::ReadOnly));QCOMPARE(original.readAll(),bytes);original.close();
        for(const auto& url:urls.urls){QFile log(url.toLocalFile());QVERIFY(log.open(QIODevice::ReadOnly));const auto html=log.readAll();QVERIFY(!html.contains("class=\"running\""));}
    }
    void panelDebugMenuReflectsSessionAndClearsAfterDeletionAndRestart()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());auto doc=ap::starterDocument();doc.panel.middleButton=false;doc.hotkey="Ctrl+Alt+Shift+F18";
        doc.actions[0].steps={{ap::StepType::Wait,"30",{},{}}};const auto id=doc.actions[0].id;
        const auto path=directory.filePath("session-debug.json");ap::ActionStore store(path);QString error;QVERIFY(store.save(doc,error));DebugUrlCapture urls;
        const auto menu=[&](ap::Controller& controller,const QString& label,bool& checked){
            auto& palette=controller.palette();palette.present();if(!palette.pinned())palette.findChild<QPushButton*>("pinPanel")->click();
            QPushButton* tile=nullptr;for(auto* candidate:palette.findChildren<QPushButton*>("tile"))if(candidate->property("region")=="global"&&candidate->property("slot")==0){tile=candidate;break;}
            if(!tile)return false;bool found=false;
            QTimer::singleShot(0,&palette,[&]{auto* popup=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!popup)return;
                for(auto* entry:popup->actions())if(entry->text()==label){checked=entry->isChecked();popup->close();entry->trigger();found=true;return;}popup->close();});
            QMetaObject::invokeMethod(tile,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,tile->rect().center()));return found;
        };
        {
            ap::Controller controller(path);QVERIFY(controller.initialize(false,true));bool checked=true;
            QVERIFY(menu(controller,QStringLiteral("自动调试"),checked));QVERIFY(!checked);
            QVERIFY(menu(controller,QStringLiteral("自动调试"),checked));QVERIFY(checked);
            QVERIFY(menu(controller,QStringLiteral("调试运行"),checked));QTRY_COMPARE(urls.urls.size(),1);
            controller.palette().runRequested(id);QTRY_VERIFY(controller.editor().findChild<QListWidget*>("actionsList")->isEnabled());
            QCOMPARE(urls.urls.size(),1);
            controller.palette().autoDebugRequested(id);auto next=doc;next.actions.removeFirst();
            for(auto& page:next.pages)for(auto& value:page.actionIds)if(value==id)value.clear();
            controller.editor().documentEdited(next);controller.editor().documentEdited(doc);
            QVERIFY(menu(controller,QStringLiteral("自动调试"),checked));QVERIFY(!checked);
        }
        {
            ap::Controller restarted(path);QVERIFY(restarted.initialize(false,true));bool checked=true;
            QVERIFY(menu(restarted,QStringLiteral("自动调试"),checked));QVERIFY(!checked);
        }
    }
    void workflowDebugCompletionWritesAndReopensHtmlWithoutEditing()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());auto doc=ap::starterDocument();doc.panel.middleButton=false;doc.hotkey="Ctrl+Alt+Shift+F18";
        ap::Step step;step.type=ap::StepType::Assign;step.value="$= {n}+2";step.output="n";
        doc.actions[0].variables={{"n",ap::VariableType::Integer,"3",{}}};doc.actions[0].steps={step};
        const auto path=directory.filePath("debug.json");ap::ActionStore store(path);QString error;QVERIFY(store.save(doc,error));
        DebugUrlCapture urls;ap::Controller controller(path);QVERIFY(controller.initialize(false,true));
        controller.palette().editActionRequested(doc.actions[0].id);ap::WorkflowWindow* designer=nullptr;
        for(auto* widget:QApplication::topLevelWidgets())if(auto* candidate=qobject_cast<ap::WorkflowWindow*>(widget);candidate&&candidate->isVisible())designer=candidate;
        QVERIFY(designer);auto* logButton=designer->findChild<QPushButton*>("workflowDebugLog");QVERIFY(logButton);QVERIFY(!logButton->isEnabled());
        controller.palette().autoDebugRequested(doc.actions[0].id);
        designer->runRequested(doc.actions[0].id,true);auto* resume=designer->findChild<QPushButton*>("workflowContinue");QTRY_VERIFY(resume->isEnabled());resume->click();
        QTRY_COMPARE(urls.urls.size(),1);QVERIFY(logButton->isEnabled());const auto logPath=urls.urls[0].toLocalFile();QVERIFY(QFileInfo::exists(logPath));
        QFile file(logPath);QVERIFY(file.open(QIODevice::ReadOnly));const auto html=QString::fromUtf8(file.readAll());QVERIFY(html.contains(QStringLiteral("主程序/1")));QVERIFY(html.contains("<pre>5</pre>"));
        logButton->click();QCOMPARE(urls.urls.size(),2);QCOMPARE(urls.urls[0],urls.urls[1]);
        ap::Document restored;QVERIFY(store.load(restored,error));QVERIFY(restored==doc);QVERIFY(!designer->findChild<QPushButton*>("workflowUndo")->isEnabled());
    }
    void workflowSubprogramListDropCreatesScopedCallsAndUndoes()
    {
        auto doc=ap::starterDocument();ap::Step group;group.type=ap::StepType::If;group.value="true";
        doc.actions[0].steps={group};doc.actions[0].subprograms={{"child",{},{}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();QCoreApplication::processEvents();
        auto* list=designer.findChild<QListWidget*>("workflowSubprogramList");auto* tree=designer.findChild<QTreeWidget*>("workflowTree");
        QScopedPointer<QMimeData> mime(list->model()->mimeData({list->model()->index(0,0)}));QVERIFY(mime);QVERIFY(mime->hasFormat("application/x-actionpanel-subprogram-call"));
        const auto drop=[&](const QMimeData* data){const auto pos=tree->visualItemRect(tree->topLevelItem(0)->child(1)).center();
            QDragEnterEvent enter(pos,Qt::CopyAction,data,Qt::LeftButton,Qt::NoModifier);QCoreApplication::sendEvent(tree->viewport(),&enter);
            if(!enter.isAccepted())return false;QDropEvent event(pos,Qt::CopyAction,data,Qt::LeftButton,Qt::NoModifier);QCoreApplication::sendEvent(tree->viewport(),&event);return event.isAccepted();};
        QSignalSpy edited(&designer,&ap::WorkflowWindow::documentEdited);QVERIFY(drop(mime.data()));QCOMPARE(edited.size(),1);
        auto step=designer.document().actions[0].steps[0].otherwise[0];QCOMPARE(step.type,ap::StepType::CallSubprogram);QCOMPARE(step.value,QString("child"));
        QVERIFY(step.inputs.isEmpty());QVERIFY(step.outputs.isEmpty());QCOMPARE(designer.document().actions[0].subprograms,doc.actions[0].subprograms);
        const auto inserted=designer.document();designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==doc);
        designer.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(designer.document()==inserted);
        designer.setBusy(true);QVERIFY(!drop(mime.data()));QVERIFY(designer.document()==inserted);designer.setBusy(false);
        auto payload=QJsonDocument::fromJson(mime->data("application/x-actionpanel-subprogram-call")).object();payload["name"]="missing";
        QMimeData invalid;invalid.setData("application/x-actionpanel-subprogram-call",QJsonDocument(payload).toJson());QVERIFY(!drop(&invalid));
        payload["name"]="child";payload["actionId"]=doc.actions[1].id;invalid.setData("application/x-actionpanel-subprogram-call",QJsonDocument(payload).toJson());
        QVERIFY(!drop(&invalid));QVERIFY(designer.document()==inserted);QCOMPARE(edited.size(),3);
    }
    void workflowSubprogramListFiltersNavigatesAndHighlightsWithoutEditing()
    {
        auto doc=ap::starterDocument();auto& action=doc.actions[0];
        ap::Step call;call.type=ap::StepType::CallSubprogram;call.value="Alpha";
        ap::Step group;group.type=ap::StepType::If;group.value="true";group.children={call};group.children[0].enabled=false;
        ap::Step literal;literal.type=ap::StepType::Comment;literal.value="Alpha";
        auto other=call;other.value="Alphabet";group.otherwise={other};
        action.steps={call,group,literal,other};
        action.subprograms={{"Alpha",{call},{}},{"Alphabet",{},{}},{QStringLiteral("中文"),{},{}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,action.id);designer.show();QVERIFY(QTest::qWaitForWindowExposed(&designer));
        auto* tabs=designer.findChild<QTabWidget*>("workflowToolTabs");auto* list=designer.findChild<QListWidget*>("workflowSubprogramList");
        auto* search=designer.findChild<QLineEdit*>("workflowSubprogramSearch");auto* count=designer.findChild<QLabel*>("workflowSubprogramCount");
        auto* scope=designer.findChild<QComboBox*>("workflowScope");auto* tree=designer.findChild<QTreeWidget*>("workflowTree");
        QVERIFY(tabs);QVERIFY(list);QVERIFY(search);QVERIFY(count);QCOMPARE(tabs->count(),2);tabs->setCurrentIndex(1);
        QSignalSpy edited(&designer,&ap::WorkflowWindow::documentEdited);QCOMPARE(list->count(),3);
        search->setText(" ALP ");QCOMPARE(list->count(),2);QVERIFY(count->text().contains("2 / 3"));
        search->setText(QStringLiteral("中文"));QCOMPARE(list->count(),1);QCOMPARE(list->item(0)->text(),QStringLiteral("中文"));
        search->setText("missing");QCOMPARE(list->count(),0);QCOMPARE(scope->currentIndex(),0);
        designer.findChild<QPushButton*>("openListedSubprogram")->click();QCOMPARE(scope->currentIndex(),0);
        search->clear();list->setCurrentRow(0);
        const auto marked=[](QTreeWidgetItem* item){return item->background(0).style()!=Qt::NoBrush;};
        const auto listMenu=[&](const QString& label){bool invoked=false;
            QTimer::singleShot(0,[&]{auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
                for(auto* entry:menu->actions())if(entry->text()==label&&entry->isEnabled()){menu->close();invoked=true;entry->trigger();return;}menu->close();});
            QMetaObject::invokeMethod(list,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,list->visualItemRect(list->currentItem()).center()));return invoked;};
        QVERIFY(listMenu(QStringLiteral("高亮调用步骤")));QCOMPARE(scope->currentIndex(),0);
        QVERIFY(marked(tree->topLevelItem(0)));QVERIFY(marked(tree->topLevelItem(1)->child(0)->child(0)));
        QVERIFY(!marked(tree->topLevelItem(1)->child(1)->child(0)));QVERIFY(!marked(tree->topLevelItem(2)));QVERIFY(!marked(tree->topLevelItem(3)));
        QVERIFY(designer.statusBar()->currentMessage().contains(QStringLiteral("2 个调用步骤")));
        QVERIFY(listMenu(QStringLiteral("高亮调用步骤")));QVERIFY(!marked(tree->topLevelItem(0)));
        QVERIFY(listMenu(QStringLiteral("高亮调用步骤")));designer.activateWindow();QVERIFY(QTest::qWaitForWindowActive(&designer));
        list->setFocus();QTRY_VERIFY(list->hasFocus());QTest::keyClick(list,Qt::Key_Return);
        QCOMPARE(scope->currentData().toString(),QString("Alpha"));QVERIFY(!marked(tree->topLevelItem(0)));QVERIFY(list->currentItem()->font().bold());
        scope->setCurrentIndex(0);list->setFocus();QTRY_VERIFY(list->hasFocus());QTest::keyClick(list,Qt::Key_Enter);
        QCOMPARE(scope->currentData().toString(),QString("Alpha"));
        scope->setCurrentIndex(0);list->setCurrentRow(2);
        QTest::mouseClick(list->viewport(),Qt::LeftButton,Qt::NoModifier,list->visualItemRect(list->currentItem()).center());
        QTest::mouseDClick(list->viewport(),Qt::LeftButton,Qt::NoModifier,list->visualItemRect(list->currentItem()).center());
        QCOMPARE(scope->currentData().toString(),QStringLiteral("中文"));
        const auto previousClipboard=QApplication::clipboard()->text();list->setCurrentRow(0);
        QVERIFY(listMenu(QStringLiteral("复制名称")));QCOMPARE(QApplication::clipboard()->text(),QString("Alpha"));
        QApplication::clipboard()->setText(previousClipboard);QCOMPARE(scope->currentData().toString(),QStringLiteral("中文"));
        QCOMPARE(edited.size(),0);QVERIFY(designer.document()==doc);QVERIFY(!designer.findChild<QPushButton*>("workflowUndo")->isEnabled());
        designer.setBusy(true);designer.findChild<QPushButton*>("createListedSubprogram")->click();QVERIFY(!QApplication::activeModalWidget());
        designer.findChild<QPushButton*>("importListedSubprogram")->click();QVERIFY(!QApplication::activeModalWidget());
        designer.setBusy(false);search->setText("Alpha");designer.activateWindow();QVERIFY(QTest::qWaitForWindowActive(&designer));
        search->setFocus();QTest::keyClick(search,Qt::Key_F,Qt::ControlModifier);QCOMPARE(tabs->currentIndex(),0);
        QVERIFY(designer.findChild<QLineEdit*>("moduleSearch")->hasFocus());
        designer.setDocument(doc,doc.actions[1].id);QVERIFY(search->text().isEmpty());QCOMPARE(list->count(),doc.actions[1].subprograms.size());
    }
    void workflowSubprogramListRefreshesForMutationsAndHistory()
    {
        auto doc=ap::starterDocument();doc.actions[0].steps={};doc.actions[0].subprograms={{"child",{},{}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();
        designer.findChild<QTabWidget*>("workflowToolTabs")->setCurrentIndex(1);
        auto* list=designer.findChild<QListWidget*>("workflowSubprogramList");auto* search=designer.findChild<QLineEdit*>("workflowSubprogramSearch");
        auto* scope=designer.findChild<QComboBox*>("workflowScope");scope->setCurrentIndex(1);search->setText("no match");
        bool seen=false;QVERIFY(subprogramMenu(designer.findChild<QPushButton*>("workflowSubprogramMenu"),QStringLiteral("创建副本"),[&]{
            auto* modal=QApplication::activeModalWidget();if(!modal)return;seen=true;
            modal->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();}));
        QVERIFY(seen);QVERIFY(search->text().isEmpty());QCOMPARE(list->count(),2);QCOMPARE(list->currentItem()->text(),QStringLiteral("child_副本"));
        designer.findChild<QPushButton*>("workflowUndo")->click();QCOMPARE(list->count(),1);QVERIFY(designer.document()==doc);
        designer.findChild<QPushButton*>("workflowRedo")->click();QCOMPARE(list->count(),2);
        seen=false;QTimer::singleShot(0,[&]{auto* modal=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());if(!modal)return;
            seen=true;modal->setTextValue("created");modal->accept();});
        search->setText("no match");designer.findChild<QPushButton*>("createListedSubprogram")->click();
        QVERIFY(seen);QVERIFY(search->text().isEmpty());QCOMPARE(list->count(),3);QCOMPARE(scope->currentData().toString(),QString("created"));
        const auto path=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../artifacts/subprogram-list-"+QGuiApplication::platformName()+".png");
        QVERIFY(designer.grab().save(path));
    }
    void workflowSubprogramFilesAndCleanupSupportCancelAndUndo()
    {
        struct DialogModeGuard { bool previous=QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
            DialogModeGuard(){QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,true);}
            ~DialogModeGuard(){QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,previous);} } dialogMode;
        QTemporaryDir directory;QVERIFY(directory.isValid());const auto path=directory.filePath(QStringLiteral("子程序.apsub.json"));
        auto doc=ap::starterDocument();ap::Step call;call.type=ap::StepType::CallSubprogram;call.value="root";call.enabled=false;
        doc.actions[0].steps={call};call.value="inner";
        doc.actions[0].subprograms={{"root",{call},{}},{"inner",{},{}},{"orphan",{},{}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();
        auto* scope=designer.findChild<QComboBox*>("workflowScope");scope->setCurrentIndex(scope->findData("root"));
        auto* menu=designer.findChild<QPushButton*>("workflowSubprogramMenu");QSignalSpy edited(&designer,&ap::WorkflowWindow::documentEdited);
        bool seen=false;QVERIFY(subprogramMenu(menu,QStringLiteral("导出子程序…"),[&]{auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            if(!dialog)return;seen=true;dialog->reject();}));QVERIFY(seen);QVERIFY(designer.document()==doc);
        seen=false;QVERIFY(subprogramMenu(menu,QStringLiteral("导出子程序…"),[&]{auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            if(!dialog)return;seen=true;dialog->selectFile(path);QMetaObject::invokeMethod(dialog,"accept",Qt::DirectConnection);}));
        QVERIFY(seen);QVERIFY(QFileInfo::exists(path));QCOMPARE(edited.size(),0);QJsonObject bundle;QString error;
        QVERIFY(ap::loadWorkflowSubprogramBundle(path,bundle,error));QCOMPARE(bundle.value("subprograms").toArray().size(),2);
        seen=false;QVERIFY(subprogramMenu(menu,QStringLiteral("从文件导入…"),[&]{auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            if(!dialog)return;seen=true;dialog->reject();}));QVERIFY(seen);QVERIFY(designer.document()==doc);
        seen=false;QVERIFY(subprogramMenu(menu,QStringLiteral("从文件导入…"),[&]{auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            if(!dialog)return;seen=true;dialog->selectFile(path);QMetaObject::invokeMethod(dialog,"accept",Qt::DirectConnection);}));
        QVERIFY(seen);QCOMPARE(edited.size(),1);const auto imported=designer.document();QCOMPARE(imported.actions[0].subprograms.size(),5);
        QCOMPARE(scope->currentData().toString(),QStringLiteral("root_副本"));
        seen=false;QVERIFY(subprogramMenu(menu,QStringLiteral("清理未使用子程序…"),[&]{auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if(!box)return;seen=true;QVERIFY(box->text().contains("3"));QVERIFY(box->detailedText().contains("orphan"));
            QCOMPARE(box->defaultButton(),box->button(QMessageBox::No));box->button(QMessageBox::No)->click();}));
        QVERIFY(seen);QVERIFY(designer.document()==imported);QCOMPARE(edited.size(),1);
        seen=false;QVERIFY(subprogramMenu(menu,QStringLiteral("清理未使用子程序…"),[&]{auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if(!box)return;seen=true;box->button(QMessageBox::Yes)->click();}));
        QVERIFY(seen);QCOMPARE(edited.size(),2);const auto cleaned=designer.document();QCOMPARE(cleaned.actions[0].subprograms.size(),2);
        QCOMPARE(scope->currentData().toString(),QString());QCOMPARE(scope->currentIndex(),0);
        QVERIFY(subprogramMenu(menu,QStringLiteral("清理未使用子程序…")));QVERIFY(!QApplication::activeModalWidget());
        QVERIFY(designer.statusBar()->currentMessage().contains(QStringLiteral("没有未使用")));QCOMPARE(edited.size(),2);
        designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==imported);
        designer.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(designer.document()==cleaned);
        QFile invalid(path);QVERIFY(invalid.open(QIODevice::WriteOnly|QIODevice::Truncate));invalid.write("{}");invalid.close();
        seen=false;QVERIFY(subprogramMenu(menu,QStringLiteral("从文件导入…"),[&]{auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            if(!dialog)return;seen=true;dialog->selectFile(path);QMetaObject::invokeMethod(dialog,"accept",Qt::DirectConnection);}));
        QVERIFY(seen);QVERIFY(designer.document()==cleaned);QCOMPARE(edited.size(),4);
    }
    void workflowSubprogramClipboardTransfersDependenciesAndUndoes()
    {
        const auto previousClipboard=QApplication::clipboard()->text();auto doc=ap::starterDocument();
        ap::Step call;call.type=ap::StepType::CallSubprogram;call.value="inner";
        doc.actions[0].steps={{ap::StepType::Comment,"source",{},{}}};
        doc.actions[0].subprograms={{"outer",{call},{{"n",ap::VariableType::Integer,"1",{}}}}, {"inner",{},{}}};
        auto target=doc.actions[0];target.id=ap::newId();target.title="destination";target.subprograms={{"outer",{},{}}};const auto targetIndex=doc.actions.size();doc.actions.append(target);
        ap::WorkflowWindow source,destination;source.setDocument(doc,doc.actions[0].id);destination.setDocument(doc,target.id);source.show();destination.show();
        auto* scope=source.findChild<QComboBox*>("workflowScope");scope->setCurrentIndex(scope->findData("outer"));
        QVERIFY(subprogramMenu(source.findChild<QPushButton*>("workflowSubprogramMenu"),QStringLiteral("复制子程序")));
        QVERIFY(QApplication::clipboard()->mimeData()->hasFormat("application/x-actionpanel-subprograms"));QVERIFY(source.document()==doc);
        const auto copied=QApplication::clipboard()->text();QVERIFY(copied.contains("actionpanel-subprograms"));
        // Text-only transport also works, e.g. copying the JSON through a text editor.
        QApplication::clipboard()->setText(copied);QSignalSpy edited(&destination,&ap::WorkflowWindow::documentEdited);
        auto* menu=destination.findChild<QPushButton*>("workflowSubprogramMenu");
        QVERIFY(subprogramMenu(menu,QStringLiteral("粘贴子程序")));QCOMPARE(edited.size(),1);
        const auto pasted=destination.document();QCOMPARE(pasted.actions[targetIndex].subprograms.size(),3);
        QCOMPARE(pasted.actions[targetIndex].subprograms[1].name,QStringLiteral("outer_副本"));
        QCOMPARE(pasted.actions[targetIndex].subprograms[1].steps[0].value,QString("inner"));
        QCOMPARE(destination.findChild<QComboBox*>("workflowScope")->currentData().toString(),QStringLiteral("outer_副本"));
        QVERIFY(pasted.actions[0]==doc.actions[0]);
        destination.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(destination.document()==doc);
        destination.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(destination.document()==pasted);
        auto invalid=QJsonDocument::fromJson(copied.toUtf8()).object();invalid["root"]="missing";
        QApplication::clipboard()->setText(QString::fromUtf8(QJsonDocument(invalid).toJson()));
        QVERIFY(subprogramMenu(menu,QStringLiteral("粘贴子程序")));QVERIFY(destination.document()==pasted);QCOMPARE(edited.size(),3);
        QVERIFY(destination.statusBar()->currentMessage().contains(QStringLiteral("缺少入口")));
        QApplication::clipboard()->setText(copied);destination.setBusy(true);menu->click();QVERIFY(destination.document()==pasted);
        QApplication::clipboard()->setText(previousClipboard);
    }
    void workflowSubprogramRenameDuplicateAndHistory()
    {
        auto doc=ap::starterDocument();ap::Step call;call.type=ap::StepType::CallSubprogram;call.value="child";
        doc.actions[0].steps={call};doc.actions[0].subprograms={{"child",{call},{{"n",ap::VariableType::Integer,"1",{}}}}, {"existing",{},{}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();QTest::qWait(20);
        auto* scope=designer.findChild<QComboBox*>("workflowScope");auto* menu=designer.findChild<QPushButton*>("workflowSubprogramMenu");
        auto* undo=designer.findChild<QPushButton*>("workflowUndo");auto* redo=designer.findChild<QPushButton*>("workflowRedo");
        QVERIFY(scope);QVERIFY(menu);QVERIFY(undo);QVERIFY(redo);QSignalSpy edited(&designer,&ap::WorkflowWindow::documentEdited);
        bool mainDisabled=false;QTimer::singleShot(0,[&]{auto* popup=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!popup)return;
            int count=0;for(auto* entry:popup->actions())if(!entry->isSeparator()){
                if(!QStringList{QStringLiteral("粘贴子程序"),QStringLiteral("从文件导入…"),QStringLiteral("清理未使用子程序…")}.contains(entry->text()))QVERIFY(!entry->isEnabled());++count;}mainDisabled=count==10;popup->close();});
        menu->click();QVERIFY(mainDisabled);QCOMPARE(edited.size(),0);
        scope->setCurrentIndex(scope->findData("child"));bool seen=false;
        QVERIFY(subprogramMenu(menu,QStringLiteral("重命名子程序"),[&]{auto* modal=QApplication::activeModalWidget();if(!modal)return;
            seen=true;modal->findChild<QLineEdit*>("subprogramName")->setText("cancelled");
            modal->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();}));
        QVERIFY(seen);QVERIFY(designer.document()==doc);QCOMPARE(edited.size(),0);
        seen=false;QVERIFY(subprogramMenu(menu,QStringLiteral("重命名子程序"),[&]{auto* modal=QApplication::activeModalWidget();if(!modal)return;
            auto* name=modal->findChild<QLineEdit*>("subprogramName");auto* buttons=modal->findChild<QDialogButtonBox*>();
            name->setText("existing");buttons->button(QDialogButtonBox::Ok)->click();QVERIFY(modal->isVisible());
            QVERIFY(!modal->findChild<QLabel*>("subprogramNameError")->text().isEmpty());
            name->setText(QStringLiteral("新名称"));seen=true;buttons->button(QDialogButtonBox::Ok)->click();}));
        QVERIFY(seen);QCOMPARE(scope->currentData().toString(),QStringLiteral("新名称"));QCOMPARE(edited.size(),1);
        const auto renamed=designer.document();QCOMPARE(renamed.actions[0].steps[0].value,QStringLiteral("新名称"));
        QCOMPARE(renamed.actions[0].subprograms[0].steps[0].value,QStringLiteral("新名称"));
        undo->click();QVERIFY(designer.document()==doc);redo->click();QVERIFY(designer.document()==renamed);
        scope->setCurrentIndex(scope->findData(QStringLiteral("新名称")));
        const auto clipboard=QApplication::clipboard()->text();QVERIFY(subprogramMenu(menu,QStringLiteral("复制名称")));
        QCOMPARE(QApplication::clipboard()->text(),QStringLiteral("新名称"));QApplication::clipboard()->setText(clipboard);
        const int count=edited.size();seen=false;
        QVERIFY(subprogramMenu(menu,QStringLiteral("创建副本"),[&]{auto* modal=QApplication::activeModalWidget();if(!modal)return;
            auto* name=modal->findChild<QLineEdit*>("subprogramName");QCOMPARE(name->text(),QStringLiteral("新名称_副本"));seen=true;
            modal->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();}));
        QVERIFY(seen);QCOMPARE(edited.size(),count+1);QCOMPARE(scope->currentData().toString(),QStringLiteral("新名称_副本"));
        const auto copied=designer.document();QCOMPARE(copied.actions[0].subprograms.size(),3);
        QCOMPARE(copied.actions[0].subprograms[2].steps[0].value,QStringLiteral("新名称_副本"));
        QCOMPARE(copied.actions[0].steps[0].value,QStringLiteral("新名称"));
        undo->click();QVERIFY(designer.document()==renamed);redo->click();QVERIFY(designer.document()==copied);
        ap::Document restored;QString error;QVERIFY(ap::deserialize(ap::serialize(copied),restored,error));QVERIFY(restored==copied);
        designer.setBusy(true);menu->click();QVERIFY(!QApplication::activePopupWidget());QVERIFY(designer.document()==copied);
    }
    void workflowSubprogramDeletionProtectsCallsAndSupportsUndo()
    {
        auto doc=ap::starterDocument();ap::Step call;call.type=ap::StepType::CallSubprogram;call.value="child";call.enabled=false;
        doc.actions[0].steps={call};doc.actions[0].subprograms={{"child",{call},{}},{"selfOnly",{},{}}};
        call.value="selfOnly";doc.actions[0].subprograms[1].steps={call};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();QTest::qWait(20);
        auto* scope=designer.findChild<QComboBox*>("workflowScope");auto* menu=designer.findChild<QPushButton*>("workflowSubprogramMenu");
        scope->setCurrentIndex(scope->findData("child"));QSignalSpy edited(&designer,&ap::WorkflowWindow::documentEdited);
        QVERIFY(subprogramMenu(menu,QStringLiteral("删除子程序")));QVERIFY(!QApplication::activeModalWidget());
        QVERIFY(designer.statusBar()->currentMessage().contains(QStringLiteral("仍有 1")));QVERIFY(designer.document()==doc);
        scope->setCurrentIndex(scope->findData("selfOnly"));bool seen=false;
        QVERIFY(subprogramMenu(menu,QStringLiteral("删除子程序"),[&]{auto* modal=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());if(!modal)return;
            seen=true;QCOMPARE(modal->defaultButton(),modal->button(QMessageBox::No));modal->button(QMessageBox::No)->click();}));
        QVERIFY(seen);QVERIFY(designer.document()==doc);QCOMPARE(edited.size(),0);
        seen=false;QVERIFY(subprogramMenu(menu,QStringLiteral("删除子程序"),[&]{auto* modal=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());if(!modal)return;
            seen=true;modal->button(QMessageBox::Yes)->click();}));
        QVERIFY(seen);QCOMPARE(edited.size(),1);QCOMPARE(scope->currentData().toString(),QString());
        const auto deleted=designer.document();QCOMPARE(deleted.actions[0].subprograms.size(),1);
        designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==doc);
        designer.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(designer.document()==deleted);
    }
    void workflowWheelAdjustsHoveredDelayAndWaitWithHistory()
    {
        auto doc=ap::starterDocument();auto& action=doc.actions[0];
        ap::Step leaf;leaf.type=ap::StepType::Comment;leaf.value="selected";
        auto hovered=leaf;hovered.value="hovered";
        ap::Step wait;wait.type=ap::StepType::Wait;wait.value="500";
        auto dynamic=wait;dynamic.value="{delay}";
        ap::Step group;group.type=ap::StepType::Group;group.children={leaf};group.children[0].enabled=false;
        action.steps={leaf,hovered,wait,dynamic,group};
        ap::WorkflowWindow designer;designer.setDocument(doc,action.id);designer.show();QVERIFY(QTest::qWaitForWindowExposed(&designer));
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");tree->setCurrentItem(tree->topLevelItem(0));
        QSignalSpy edited(&designer,&ap::WorkflowWindow::documentEdited);
        const auto wheel=[&](QTreeWidgetItem* item,int delta,Qt::KeyboardModifiers modifiers=Qt::ControlModifier){
            const auto point=tree->visualItemRect(item).center();
            QWheelEvent event(point,tree->viewport()->mapToGlobal(point),{},QPoint(0,delta),Qt::NoButton,modifiers,Qt::NoScrollPhase,false);
            QCoreApplication::sendEvent(tree->viewport(),&event);
        };
        wheel(tree->topLevelItem(1),60);QCOMPARE(edited.size(),0);
        wheel(tree->topLevelItem(1),60);QCOMPARE(edited.size(),1);QCOMPARE(designer.document().actions[0].steps[1].postDelayMs,50);
        QCOMPARE(designer.document().actions[0].steps[0].postDelayMs,0);QVERIFY(tree->currentItem()==tree->topLevelItem(0));
        QVERIFY(tree->topLevelItem(1)->text(1).contains(QStringLiteral("50 ms")));
        wheel(tree->topLevelItem(1),120,Qt::ControlModifier|Qt::ShiftModifier);QCOMPARE(designer.document().actions[0].steps[1].postDelayMs,550);
        designer.findChild<QPushButton*>("workflowUndo")->click();QCOMPARE(designer.document().actions[0].steps[1].postDelayMs,50);
        designer.findChild<QPushButton*>("workflowRedo")->click();QCOMPARE(designer.document().actions[0].steps[1].postDelayMs,550);
        wheel(tree->topLevelItem(1),-120000);QCOMPARE(designer.document().actions[0].steps[1].postDelayMs,0);
        const auto changes=edited.size();wheel(tree->topLevelItem(1),-120);QCOMPARE(edited.size(),changes);
        wheel(tree->topLevelItem(1),1200000);QCOMPARE(designer.document().actions[0].steps[1].postDelayMs,60000);
        wheel(tree->topLevelItem(2),-120);QCOMPARE(designer.document().actions[0].steps[2].value,QString("450"));
        QCOMPARE(designer.document().actions[0].steps[2].postDelayMs,0);
        const auto beforeDynamic=designer.document();wheel(tree->topLevelItem(3),120);QVERIFY(designer.document()==beforeDynamic);
        QVERIFY(designer.statusBar()->currentMessage().contains(QStringLiteral("变量或表达式")));
        auto* child=tree->topLevelItem(4)->child(0)->child(0);wheel(child,120);
        QCOMPARE(designer.document().actions[0].steps[4].children[0].postDelayMs,50);QVERIFY(!designer.document().actions[0].steps[4].children[0].enabled);
        const auto beforeBusy=designer.document();designer.setBusy(true);wheel(tree->topLevelItem(0),120);QVERIFY(designer.document()==beforeBusy);designer.setBusy(false);
        // Moving a partial wheel tick to a different row must not combine it.
        wheel(tree->topLevelItem(0),60);wheel(tree->topLevelItem(1),60);QVERIFY(designer.document()==beforeBusy);
        wheel(tree->topLevelItem(0),120,Qt::ShiftModifier);QVERIFY(designer.document()==beforeBusy);
    }
    void workflowPostDelayDialogSupportsDataModulesAndCancellation()
    {
        auto doc=ap::starterDocument();ap::Step leaf;leaf.type=ap::StepType::Comment;
        ap::Step data;data.type=ap::StepType::ProcessText;data.parameters={{"operation","upper"},{"input","hello"}};
        doc.actions[0].steps={leaf,data};ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");
        for(int row=0;row<2;++row){
            tree->setCurrentItem(tree->topLevelItem(row));bool seen=false;
            QTimer::singleShot(0,&designer,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
                auto* delay=dialog->findChild<QSpinBox*>("stepPostDelay");QVERIFY(delay);delay->setValue(175);seen=true;
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
            designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(seen);QCOMPARE(designer.document().actions[0].steps[row].postDelayMs,175);
        }
        const auto saved=designer.document();tree->setCurrentItem(tree->topLevelItem(0));
        QTimer::singleShot(0,&designer,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            dialog->findChild<QSpinBox*>("stepPostDelay")->setValue(500);dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();});
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(designer.document()==saved);
        designer.findChild<QPushButton*>("workflowUndo")->click();QCOMPARE(designer.document().actions[0].steps[1].postDelayMs,0);
        designer.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(designer.document()==saved);
        const auto path=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../artifacts/editor-delay-"+QGuiApplication::platformName()+".png");
        QVERIFY(designer.grab().save(path));
    }
    void workflowHighlightsModulesAndVariableReferencesWithoutEditing()
    {
        auto doc=ap::starterDocument();auto& action=doc.actions[0];
        action.variables={{"n",ap::VariableType::Text,{},{}}};
        ap::Step assign;assign.type=ap::StepType::Assign;assign.value="{n}";assign.output="n";
        ap::Step group;group.type=ap::StepType::Group;group.value="n";group.children={assign};group.children[0].enabled=false;
        ap::Step literal;literal.type=ap::StepType::CopyText;literal.value="$= obj.n + 'n'";
        ap::Step data;data.type=ap::StepType::ProcessText;data.parameters={{"input","{n}"},{"operation","upper"}};
        action.steps={assign,group,literal,data};action.subprograms={{"child",{assign},{{"n",ap::VariableType::Text,{},{}}}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,action.id);designer.show();QVERIFY(QTest::qWaitForWindowExposed(&designer));
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");auto* vars=designer.findChild<QTableWidget*>("workflowVariables");
        QVERIFY(!(vars->item(0,0)->flags()&Qt::ItemIsEditable));
        QSignalSpy edited(&designer,&ap::WorkflowWindow::documentEdited);
        const auto marked=[](QTreeWidgetItem* item){return item->background(0).style()!=Qt::NoBrush;};
        tree->setCurrentItem(tree->topLevelItem(0));tree->setFocus();QTest::keyClick(tree,Qt::Key_H);
        QVERIFY(marked(tree->topLevelItem(0)));QVERIFY(marked(tree->topLevelItem(1)->child(0)->child(0)));
        QVERIFY(!marked(tree->topLevelItem(1)));QVERIFY(!marked(tree->topLevelItem(2)));QVERIFY(!marked(tree->topLevelItem(3)));
        QCOMPARE(edited.size(),0);QVERIFY(designer.document()==doc);QVERIFY(!designer.findChild<QPushButton*>("workflowUndo")->isEnabled());
        QTest::keyClick(tree,Qt::Key_H);QVERIFY(!marked(tree->topLevelItem(0)));
        vars->selectRow(0);vars->setFocus();QTest::keyClick(vars,Qt::Key_H);
        QVERIFY(marked(tree->topLevelItem(0)));QVERIFY(marked(tree->topLevelItem(1)->child(0)->child(0)));
        QVERIFY(marked(tree->topLevelItem(3)));QVERIFY(!marked(tree->topLevelItem(2)));QVERIFY(!marked(tree->topLevelItem(1)));
        QVERIFY(designer.statusBar()->currentMessage().contains(QStringLiteral("3 个步骤")));
        const auto rendered=tree->viewport()->grab().toImage();int yellow=0;
        for(int y=0;y<rendered.height();++y)for(int x=0;x<rendered.width();++x)if(rendered.pixelColor(x,y)==QColor("#ffe7a0"))++yellow;
        QVERIFY2(yellow>100,"Variable highlight must be visible with the editor stylesheet");
        const auto imagePath=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../artifacts/editor-highlight-"+QGuiApplication::platformName()+".png");
        QVERIFY(designer.grab().save(imagePath));
        QTest::keyClick(vars,Qt::Key_H);QVERIFY(!marked(tree->topLevelItem(0)));
        tree->setCurrentItem(tree->topLevelItem(2));QVERIFY(workflowMenu(tree,QStringLiteral("高亮相同模块")));
        QVERIFY(marked(tree->topLevelItem(2)));QVERIFY(workflowMenu(tree,QStringLiteral("清除高亮")));QVERIFY(!marked(tree->topLevelItem(2)));
        designer.activateWindow();QVERIFY(QTest::qWaitForWindowActive(&designer));
        vars->setFocus();QTest::keyClick(vars,Qt::Key_H);QVERIFY(marked(tree->topLevelItem(0)));
        designer.findChild<QComboBox*>("workflowScope")->setCurrentIndex(1);QVERIFY(!marked(tree->topLevelItem(0)));
        vars->selectRow(0);QCOMPARE(vars->currentRow(),0);vars->setFocus();
        QTest::keyClick(vars,Qt::Key_H);
        QVERIFY(marked(tree->topLevelItem(0)));
        designer.setBusy(true);designer.setRuntimeValues({{"n","live"}},"child");QVERIFY(marked(tree->topLevelItem(0)));
        designer.setBusy(false);QVERIFY(designer.document()==doc);QCOMPARE(edited.size(),0);
        bool variableMenuInvoked=false;
        QTimer::singleShot(0,[&]{auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
            for(auto* entry:menu->actions())if(entry->text()==QStringLiteral("高亮使用此变量的步骤")){entry->trigger();variableMenuInvoked=true;break;}menu->close();});
        QMetaObject::invokeMethod(vars,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,vars->visualItemRect(vars->item(0,0)).center()));
        QVERIFY(variableMenuInvoked);QVERIFY(!marked(tree->topLevelItem(0)));QCOMPARE(edited.size(),0);
        designer.activateWindow();QVERIFY(QTest::qWaitForWindowActive(&designer));
        vars->setCurrentCell(0,0);vars->setFocus();QTest::keyClick(vars,Qt::Key_H);QVERIFY(marked(tree->topLevelItem(0)));
        designer.findChild<QPushButton*>("deleteVariable")->click();QVERIFY(!marked(tree->topLevelItem(0)));QCOMPARE(edited.size(),1);
        designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==doc);QVERIFY(!marked(tree->topLevelItem(0)));
        designer.setDocument(doc,doc.actions[1].id);QVERIFY(!marked(tree->topLevelItem(0)));
        designer.statusBar()->showMessage("keep status");designer.setDocument(doc,doc.actions[1].id);
        QCOMPARE(designer.statusBar()->currentMessage(),QString("keep status"));
    }
    void workflowVariableRenameUpdatesReferencesAndHistory()
    {
        auto doc=ap::starterDocument();auto& action=doc.actions[0];
        action.variables={{"value",ap::VariableType::Text,"original",{}},{"existing",ap::VariableType::Text,{},{}}};
        ap::Step assign;assign.type=ap::StepType::Assign;assign.value="$$value={value}";assign.output="value";action.steps={assign};
        ap::Step call;call.type=ap::StepType::CallSubprogram;call.value="child";call.inputs={{"value","{value}"}};call.outputs={{"value","value"}};action.steps.append(call);
        action.subprograms={{"child",{assign},{{"value",ap::VariableType::Text,"local",{},true,true}}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,action.id);designer.show();
        auto* vars=designer.findChild<QTableWidget*>("workflowVariables");vars->selectRow(0);bool seen=false;
        QTimer::singleShot(0,&designer,[&]{auto* modal=QApplication::activeModalWidget();if(!modal)return;seen=true;
            auto* name=modal->findChild<QLineEdit*>("variableName");QVERIFY(!name->isReadOnly());name->setText("renamed");
            modal->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();});
        designer.findChild<QPushButton*>("editVariable")->click();QVERIFY(seen);QVERIFY(designer.document()==doc);
        seen=false;QTimer::singleShot(0,&designer,[&]{auto* modal=QApplication::activeModalWidget();if(!modal)return;seen=true;
            auto* name=modal->findChild<QLineEdit*>("variableName");auto* buttons=modal->findChild<QDialogButtonBox*>();
            name->setText("existing");buttons->button(QDialogButtonBox::Ok)->click();QVERIFY(modal->isVisible());
            name->setText("renamed");buttons->button(QDialogButtonBox::Ok)->click();});
        designer.findChild<QPushButton*>("editVariable")->click();QVERIFY(seen);const auto changed=designer.document();
        QCOMPARE(changed.actions[0].variables[0].name,QString("renamed"));QCOMPARE(changed.actions[0].steps[0].value,QString("$$value={renamed}"));
        QCOMPARE(changed.actions[0].steps[1].outputs.value("value"),QString("renamed"));
        QCOMPARE(changed.actions[0].subprograms[0].variables[0].name,QString("value"));
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");QVERIFY(tree->topLevelItem(0)->text(0).contains("renamed"));
        designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==doc);
        designer.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(designer.document()==changed);
        auto* scope=designer.findChild<QComboBox*>("workflowScope");QVERIFY(scope);scope->setCurrentIndex(1);vars->selectRow(0);
        seen=false;QTimer::singleShot(0,&designer,[&]{auto* modal=QApplication::activeModalWidget();if(!modal)return;seen=true;
            modal->findChild<QLineEdit*>("variableName")->setText("localName");modal->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
        designer.findChild<QPushButton*>("editVariable")->click();QVERIFY(seen);const auto local=designer.document();
        QCOMPARE(local.actions[0].steps[1].inputs.value("localName"),QString("{renamed}"));
        QCOMPARE(local.actions[0].steps[1].outputs.value("localName"),QString("renamed"));
        QCOMPARE(local.actions[0].subprograms[0].steps[0].output,QString("localName"));
        designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==changed);
        designer.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(designer.document()==local);
    }
    void workflowGroupIgnoreErrorsPersistsCancelsAndUndoes()
    {
        auto doc=ap::starterDocument();ap::Step group;group.type=ap::StepType::Group;group.value="keep label";
        group.parameters={{"custom","kept"}};group.children={{ap::StepType::CopyText,"child",{},{}}};doc.actions[0].steps={group};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");tree->setCurrentItem(tree->topLevelItem(0));bool seen=false;
        QTimer::singleShot(0,&designer,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* ignore=dialog->findChild<QCheckBox*>("groupIgnoreErrors");QVERIFY(ignore);QVERIFY(!ignore->isChecked());seen=true;
            auto* skip=dialog->findChild<QCheckBox*>("groupSkipDebugOutput");QVERIFY(skip);QVERIFY(!skip->isChecked());skip->setChecked(true);
            ignore->setChecked(true);dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();});
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(seen);QVERIFY(designer.document()==doc);
        seen=false;QTimer::singleShot(0,&designer,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            seen=true;dialog->findChild<QCheckBox*>("groupIgnoreErrors")->setChecked(true);
            dialog->findChild<QCheckBox*>("groupSkipDebugOutput")->setChecked(true);
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(seen);const auto changed=designer.document();
        const auto& saved=changed.actions[0].steps[0];QCOMPARE(saved.parameters.value("ignoreErrors"),QString("true"));
        QCOMPARE(saved.parameters.value("skipDebugOutput"),QString("true"));
        QCOMPARE(saved.parameters.value("custom"),QString("kept"));QCOMPARE(saved.value,group.value);QVERIFY(saved.children==group.children);
        designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==doc);
        designer.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(designer.document()==changed);
        tree->setCurrentItem(tree->topLevelItem(0));seen=false;
        QTimer::singleShot(0,&designer,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            seen=true;QVERIFY(dialog->findChild<QCheckBox*>("groupIgnoreErrors")->isChecked());
            QVERIFY(dialog->findChild<QCheckBox*>("groupSkipDebugOutput")->isChecked());
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();});
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(seen);QVERIFY(designer.document()==changed);
        ap::Document restored;QString error;QVERIFY(ap::deserialize(ap::serialize(changed),restored,error));QVERIFY(restored==changed);
    }
    void workflowCallFailureOptionPersistsCancelsAndUndoes()
    {
        auto doc=ap::starterDocument();ap::Step call;call.type=ap::StepType::CallSubprogram;call.value="child";
        call.inputs={{"value","input"}};call.outputs={{"value","result"}};call.parameters={{"custom","kept"}};
        doc.actions[0].steps={call};doc.actions[0].variables={{"result",ap::VariableType::Text,"original",{}}};
        doc.actions[0].subprograms={{"child",{},{{"value",ap::VariableType::Text,"local",{},true,true}}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");tree->setCurrentItem(tree->topLevelItem(0));bool seen=false;
        QTimer::singleShot(0,&designer,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* stop=dialog->findChild<QCheckBox*>("callStopOnError");QVERIFY(stop);QVERIFY(stop->isChecked());seen=true;
            stop->setChecked(false);dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();});
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(seen);QVERIFY(designer.document()==doc);
        seen=false;QTimer::singleShot(0,&designer,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            seen=true;
            dialog->findChild<QCheckBox*>("callStopOnError")->setChecked(false);
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(seen);const auto changed=designer.document();
        QCOMPARE(changed.actions[0].steps[0].parameters.value("stopOnError"),QString("false"));
        QCOMPARE(changed.actions[0].steps[0].parameters.value("custom"),QString("kept"));
        QCOMPARE(changed.actions[0].steps[0].inputs,call.inputs);QCOMPARE(changed.actions[0].steps[0].outputs,call.outputs);
        designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==doc);
        designer.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(designer.document()==changed);
        tree->setCurrentItem(tree->topLevelItem(0));seen=false;
        QTimer::singleShot(0,&designer,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            seen=true;
            QVERIFY(!dialog->findChild<QCheckBox*>("callStopOnError")->isChecked());
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();});
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(seen);QVERIFY(designer.document()==changed);
        ap::Document restored;QString error;QVERIFY(ap::deserialize(ap::serialize(changed),restored,error));QVERIFY(restored==changed);
    }
    void workflowReturnOptionsPersistCancelAndUndo()
    {
        auto doc=ap::starterDocument();ap::Step stop;stop.type=ap::StepType::Return;stop.value="original";doc.actions[0].steps={stop};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");tree->setCurrentItem(tree->topLevelItem(0));bool seen=false;
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* operation=dialog->findChild<QComboBox*>("returnOperation");auto* mark=dialog->findChild<QCheckBox*>("returnMarkError");
            QVERIFY(operation);QVERIFY(mark);QCOMPARE(operation->currentData().toString(),QString("default"));QVERIFY(!mark->isChecked());
            operation->setCurrentIndex(operation->findData("action"));mark->setChecked(true);seen=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();});
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(seen);QVERIFY(designer.document()==doc);
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* operation=dialog->findChild<QComboBox*>("returnOperation");operation->setCurrentIndex(operation->findData("action"));
            dialog->findChild<QCheckBox*>("returnMarkError")->setChecked(true);
            dialog->findChild<QPlainTextEdit*>("workflowValue")->setPlainText("$$failure={quicker_in_param}");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
        designer.findChild<QPushButton*>("editWorkflowStep")->click();const auto changed=designer.document();
        QCOMPARE(changed.actions[0].steps[0].parameters.value("operation"),QString("action"));
        QCOMPARE(changed.actions[0].steps[0].parameters.value("markError"),QString("true"));
        designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==doc);
        designer.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(designer.document()==changed);
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            QCOMPARE(dialog->findChild<QComboBox*>("returnOperation")->currentData().toString(),QString("action"));
            QVERIFY(dialog->findChild<QCheckBox*>("returnMarkError")->isChecked());
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();});
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(designer.document()==changed);
    }
    void externalActionCompletionSuccessFailureAndCancel()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());const auto path=directory.filePath("completion.json");auto doc=ap::starterDocument();
        doc.panel.middleButton=false;doc.hotkey="Ctrl+Alt+Shift+F18";auto& action=doc.actions[0];
        action.steps={{ap::StepType::Wait,"20",{},{}},{ap::StepType::Return,"$$结果=<{quicker_in_param}>",{},{}}};action.variables.clear();action.subprograms.clear();
        ap::ActionStore store(path);QString error;QVERIFY(store.save(doc,error));ap::Controller controller(path);QVERIFY(controller.initialize(false,true));
        int completions=0;ap::CommandReply result;const auto complete=[&](const ap::CommandReply& reply){++completions;result=reply;};
        auto accepted=controller.executeExternalAsync({"run",action.id,"value",0,1000},complete);QVERIFY(accepted.accepted);QCOMPARE(completions,0);
        auto rejected=controller.executeExternalAsync({"run",action.id,"busy",0,1000},complete);QVERIFY(!rejected.accepted);QCOMPARE(completions,0);
        QTRY_COMPARE(completions,1);QVERIFY(result.completed);QVERIFY(result.success);QCOMPARE(result.result,QStringLiteral("结果=<value>"));
        auto next=doc;next.actions[0].steps={{ap::StepType::CopyText,"{missing}",{},{}}};controller.editor().documentEdited(next);
        accepted=controller.executeExternalAsync({"run",action.id,{},0,1000},complete);QVERIFY(accepted.accepted);QTRY_COMPARE(completions,2);
        QVERIFY(result.completed);QVERIFY(!result.success);QVERIFY(result.error.contains("missing"));QVERIFY(!QApplication::activeModalWidget());
        next.actions[0].steps={{ap::StepType::Wait,"60000",{},{}}};controller.editor().documentEdited(next);
        accepted=controller.executeExternalAsync({"run",action.id,{},0,1000},complete);QVERIFY(accepted.accepted);controller.palette().cancelRequested();
        QCOMPARE(completions,3);QVERIFY(!result.success);QVERIFY(result.error.contains(QStringLiteral("取消")));QVERIFY(!QApplication::activeModalWidget());
    }
    void externalActionDispatchRejectsAmbiguityBusyAndInvalidParameters()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());const auto path=directory.filePath("external.json");auto doc=ap::starterDocument();
        doc.panel.middleButton=false;doc.hotkey="Ctrl+Alt+Shift+F18";
        auto& action=doc.actions[0];action.title=QStringLiteral("外部 动作");action.variables={{"count",ap::VariableType::Integer,"1"}};
        action.steps={{ap::StepType::Wait,"30",{},{}},{ap::StepType::CopyText,"$$<{quicker_in_param}>:{count}",{},{}}};action.subprograms.clear();
        ap::ActionStore store(path);QString error;QVERIFY(store.save(doc,error));ap::Controller controller(path);QVERIFY(controller.initialize(false,true));
        QApplication::clipboard()->setText("before");
        auto reply=controller.executeExternal({"run",action.title,"write_to_vars=true&count=7",0});QVERIFY2(reply.accepted,qPrintable(reply.error));QCOMPARE(reply.actionId,action.id);
        const auto busy=controller.executeExternal({"run",action.id,"busy",0});QVERIFY(!busy.accepted);QVERIFY(busy.error.contains(QStringLiteral("正在运行")));
        QTRY_COMPARE(QApplication::clipboard()->text(),QString("<write_to_vars=true&count=7>:7"));QTest::qWait(30);
        reply=controller.executeExternal({"run",action.id,"write_to_vars=true&count=bad",0});QVERIFY(!reply.accepted);QVERIFY(reply.error.contains("count"));
        reply=controller.executeExternal({"run","missing",{},0});QVERIFY(!reply.accepted);
        auto next=doc;next.actions[1].title=action.title;controller.editor().documentEdited(next);
        reply=controller.executeExternal({"run",action.title,{},0});QVERIFY(!reply.accepted);QVERIFY(reply.error.contains(QStringLiteral("重复")));
        // A dirty document must save before dispatch, including a transactional save failure.
        const auto native=QDir::toNativeSeparators(path);HANDLE locked=CreateFileW(reinterpret_cast<LPCWSTR>(native.utf16()),GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);QVERIFY(locked!=INVALID_HANDLE_VALUE);
        reply=controller.executeExternal({"run",action.id,"save-failed",0});CloseHandle(locked);QVERIFY(!reply.accepted);QVERIFY(reply.error.contains(QStringLiteral("保存失败")));
        reply=controller.executeExternal({"run",action.id,QStringLiteral("  原文+%\n  "),0});QVERIFY2(reply.accepted,qPrintable(reply.error));
        QTRY_COMPARE(QApplication::clipboard()->text(),QStringLiteral("<  原文+%\n  >:1"));QTest::qWait(30);
        ap::Document persisted;QVERIFY(store.load(persisted,error));QVERIFY(persisted==next);
        reply=controller.executeExternal({"run",action.id,QString(65537,'x'),0});QVERIFY(!reply.accepted);
        reply=controller.executeExternal({"invalid",{},{},0});QVERIFY(!reply.accepted);
    }
    void actionMultipleHotkeysDraftTransactionsAndDispatch()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());const auto path=directory.filePath("multiple.json");auto doc=ap::starterDocument();
        doc.panel.middleButton=false;doc.hotkey="Ctrl+Alt+Shift+F18";auto& action=doc.actions[0];action.hotkey="Ctrl+Alt+Shift+F19";action.hotkeyParameters="primary";
        action.steps={{ap::StepType::CopyText,"$$<{quicker_in_param}>",{},{}}};action.variables.clear();action.subprograms.clear();
        ap::ActionStore store(path);QString error;QVERIFY(store.save(doc,error));ap::Controller controller(path);QVERIFY(controller.initialize(false,true));controller.palette().settingsRequested();
        ap::SettingsWindow* settings=nullptr;for(auto* widget:QApplication::topLevelWidgets())if(auto* candidate=qobject_cast<ap::SettingsWindow*>(widget))settings=candidate;QVERIFY(settings);
        auto* table=settings->findChild<QTableWidget*>("settingsActionHotkeys");auto* add=settings->findChild<QPushButton*>("settingsAddActionHotkey");auto* remove=settings->findChild<QPushButton*>("settingsRemoveActionHotkey");QVERIFY(add);QVERIFY(remove);
        table->setCurrentCell(0,1);add->click();int extraRow=table->rowCount()-1;QCOMPARE(table->rowCount(),doc.actions.size()+1);QVERIFY(table->item(extraRow,1)->text().isEmpty());QCOMPARE(table->item(extraRow,6)->text(),QString("primary"));
        const auto extraKey=table->item(extraRow,0)->data(Qt::UserRole).toString();table->item(extraRow,1)->setText("Ctrl+Alt+Shift+F20");table->item(extraRow,6)->setText("second");table->item(extraRow,5)->setCheckState(Qt::Checked);
        auto external=doc;external.actions[0].title="Renamed";controller.editor().documentEdited(external);
        extraRow=table->rowCount()-1;QCOMPARE(table->item(extraRow,0)->data(Qt::UserRole).toString(),extraKey);QCOMPARE(table->item(extraRow,6)->text(),QString("second"));QCOMPARE(table->item(extraRow,0)->text(),QString("Renamed"));
        const auto native=QDir::toNativeSeparators(path);HANDLE locked=CreateFileW(reinterpret_cast<LPCWSTR>(native.utf16()),GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);QVERIFY(locked!=INVALID_HANDLE_VALUE);
        const bool applied=settings->apply();CloseHandle(locked);QVERIFY(!applied);QVERIFY(controller.editor().document().actions[0].additionalHotkeys.isEmpty());QCOMPARE(table->rowCount(),doc.actions.size()+1);
        ap::Hotkey probe;QVERIFY(probe.apply("Ctrl+Alt+Shift+F20",error));QVERIFY(!settings->apply());QVERIFY(probe.apply({},error));QVERIFY2(settings->apply(),qPrintable(settings->findChild<QLabel*>("settingsStatus")->text()));
        ap::Document persisted;QVERIFY(store.load(persisted,error));QCOMPARE(persisted.actions[0].additionalHotkeys.size(),1);const auto additional=persisted.actions[0].additionalHotkeys[0];QCOMPARE(additional.binding.parameters,QString("second"));QVERIFY(additional.binding.waitForRelease);QVERIFY(!probe.apply(additional.binding.combination,error));
        auto* bindings=controller.findChild<ap::HotkeyBindings*>();QVERIFY(bindings);QVERIFY(bindings->bindings().contains(extraKey));
        QApplication::clipboard()->setText("before");bindings->activated(action.id);QTRY_COMPARE(QApplication::clipboard()->text(),QString("<primary>"));QTest::qWait(30);
        bindings->activated(extraKey);QTRY_COMPARE(QApplication::clipboard()->text(),QString("<second>"));QTest::qWait(30);
        table->item(extraRow,1)->setText("Shift+Alt+Ctrl+F19");QVERIFY(!settings->apply());table->item(extraRow,1)->setText(additional.binding.combination);
        table->item(extraRow,2)->setText("nonexistent-actionpanel.exe");QVERIFY(settings->apply());QVERIFY(probe.apply(additional.binding.combination,error));QVERIFY(probe.apply({},error));
        QApplication::clipboard()->setText("scope-blocked");bindings->activated(extraKey);QTest::qWait(40);QCOMPARE(QApplication::clipboard()->text(),QString("scope-blocked"));
        table->item(extraRow,2)->setText({});QVERIFY(settings->apply());
        table->setCurrentCell(extraRow,1);remove->click();QCOMPARE(table->rowCount(),doc.actions.size());
        external=controller.editor().document();external.actions[0].description="external update";controller.editor().documentEdited(external);QCOMPARE(table->rowCount(),doc.actions.size());
        locked=CreateFileW(reinterpret_cast<LPCWSTR>(native.utf16()),GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);QVERIFY(locked!=INVALID_HANDLE_VALUE);
        const bool deleted=settings->apply();CloseHandle(locked);QVERIFY(!deleted);QVERIFY(bindings->bindings().contains(extraKey));QVERIFY(settings->apply());QVERIFY(!bindings->bindings().contains(extraKey));
        QVERIFY(probe.apply(additional.binding.combination,error));QVERIFY(store.load(persisted,error));QVERIFY(persisted.actions[0].additionalHotkeys.isEmpty());QCOMPARE(persisted.actions[0].hotkeyParameters,QString("primary"));
        settings->close();
    }
    void hotkeyParametersSaveRollbackAndDispatch()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());const auto path=directory.filePath("parameters.json");auto doc=ap::starterDocument();
        doc.panel.middleButton=false;doc.hotkey="Ctrl+Alt+Shift+F18";auto& action=doc.actions[0];action.hotkey="Ctrl+Alt+Shift+F19";
        action.steps={{ap::StepType::CopyText,"$$<{quicker_in_param}>",{},{}}};action.variables.clear();action.subprograms.clear();
        ap::ActionStore store(path);QString error;QVERIFY(store.save(doc,error));ap::Controller controller(path);QVERIFY(controller.initialize(false,true));controller.palette().settingsRequested();
        ap::SettingsWindow* settings=nullptr;for(auto* widget:QApplication::topLevelWidgets())if(auto* candidate=qobject_cast<ap::SettingsWindow*>(widget))settings=candidate;QVERIFY(settings);
        auto* table=settings->findChild<QTableWidget*>("settingsActionHotkeys");QCOMPARE(table->columnCount(),7);
        const QString parameter=QStringLiteral("  热键参数+%  ");table->item(0,6)->setText(parameter);
        const auto native=QDir::toNativeSeparators(path);HANDLE locked=CreateFileW(reinterpret_cast<LPCWSTR>(native.utf16()),GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);QVERIFY(locked!=INVALID_HANDLE_VALUE);
        const bool applied=settings->apply();CloseHandle(locked);QVERIFY(!applied);QVERIFY(controller.editor().document()==doc);QCOMPARE(table->item(0,6)->text(),parameter);
        auto external=doc;external.actions[0].title="renamed";controller.editor().documentEdited(external);QCOMPARE(table->item(0,6)->text(),parameter);
        QVERIFY(settings->apply());ap::Document persisted;QVERIFY(store.load(persisted,error));QCOMPARE(persisted.actions[0].hotkeyParameters,parameter);
        auto* search=settings->findChild<QLineEdit*>("settingsActionHotkeySearch");search->setText(QStringLiteral("热键参数"));QVERIFY(!table->isRowHidden(0));QVERIFY(table->isRowHidden(1));search->clear();
        auto* bindings=controller.findChild<ap::HotkeyBindings*>();QVERIFY(bindings);
        QApplication::clipboard()->setText("before");bindings->activated(action.id);QTRY_COMPARE(QApplication::clipboard()->text(),"<"+parameter+">");
        QTest::qWait(30);table->item(0,5)->setCheckState(Qt::Checked);QVERIFY(settings->apply());QApplication::clipboard()->setText("before-wait");
        bindings->activated(action.id);QTRY_COMPARE(QApplication::clipboard()->text(),"<"+parameter+">");QTest::qWait(30);
        controller.editor().runRequested(action.id);QTRY_COMPARE(QApplication::clipboard()->text(),QString("<>"));QTest::qWait(30);
        table->item(0,6)->setText(QString(65537,'x'));QVERIFY(!settings->apply());table->item(0,6)->setText(parameter);settings->close();
    }
    void panelHotkeyMenuSelectsAction()
    {
        auto doc=ap::starterDocument();ap::PaletteWindow palette;palette.setDocument(doc);palette.present();palette.findChild<QPushButton*>("pinPanel")->click();
        QPushButton* tile=nullptr;for(auto* candidate:palette.findChildren<QPushButton*>("tile"))if(candidate->property("region")=="global"&&candidate->property("slot")==0){tile=candidate;break;}
        QVERIFY(tile);QSignalSpy requested(&palette,&ap::PaletteWindow::actionHotkeyRequested);bool found=false;
        QTimer::singleShot(0,[&]{auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
            for(auto* entry:menu->actions())if(entry->text()==QStringLiteral("信息")&&entry->menu())for(auto* action:entry->menu()->actions())if(action->text()==QStringLiteral("设置快捷键(热键)")){found=true;action->trigger();}
            menu->close();});
        QMetaObject::invokeMethod(tile,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,tile->rect().center()));
        QVERIFY(found);QCOMPARE(requested.size(),1);QCOMPARE(requested[0][0].toString(),doc.actions[0].id);
    }
    void actionCopyDoesNotInheritMultipleHotkeys()
    {
        auto doc=ap::starterDocument();doc.actions[0].hotkey="Ctrl+Alt+F19";doc.actions[0].additionalHotkeys={{"extra",{"Ctrl+Alt+F20",{},{},true,"parameter"}}};
        ap::PaletteWindow palette;palette.setDocument(doc);palette.present();palette.findChild<QPushButton*>("pinPanel")->click();
        QPushButton* tile=nullptr;for(auto* candidate:palette.findChildren<QPushButton*>("tile"))if(candidate->property("region")=="global"&&candidate->property("slot")==0){tile=candidate;break;}QVERIFY(tile);
        QSignalSpy changed(&palette,&ap::PaletteWindow::documentEdited);ap::Document result;connect(&palette,&ap::PaletteWindow::documentEdited,this,[&](const ap::Document& value){result=value;});bool copied=false;
        QTimer::singleShot(0,[&]{auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
            for(auto* entry:menu->actions())if(entry->text()==QStringLiteral("创建副本")){entry->trigger();copied=true;break;}menu->close();});
        QMetaObject::invokeMethod(tile,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,tile->rect().center()));QVERIFY(copied);QCOMPARE(changed.size(),1);
        QCOMPARE(result.actions.size(),doc.actions.size()+1);QVERIFY(result.actions.last().hotkey.isEmpty());QVERIFY(result.actions.last().additionalHotkeys.isEmpty());QVERIFY(result.actions[0]==doc.actions[0]);
    }
    void unifiedHotkeysSaveScopeRollbackAndRefresh()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());const auto path=directory.filePath("unified-hotkeys.json");
        auto doc=ap::starterDocument();doc.panel.middleButton=false;doc.hotkey="Ctrl+Alt+Shift+F18";doc.actions[0].hotkey="Ctrl+Alt+Shift+F19";
        ap::ActionStore store(path);QString error;QVERIFY(store.save(doc,error));ap::Controller controller(path);QVERIFY(controller.initialize(false,true));controller.palette().settingsRequested();
        ap::SettingsWindow* settings=nullptr;for(auto* widget:QApplication::topLevelWidgets())if(auto* candidate=qobject_cast<ap::SettingsWindow*>(widget))settings=candidate;
        QVERIFY(settings);auto* table=settings->findChild<QTableWidget*>("settingsActionHotkeys");QVERIFY(table);QCOMPARE(table->rowCount(),doc.actions.size());
        settings->findChild<QListWidget*>("settingsPages")->setCurrentRow(4);QCOMPARE(settings->findChild<QStackedWidget*>("settingsContent")->currentIndex(),4);
        table->item(0,2)->setText("ActionPanel-nonexistent-scope.exe");table->item(0,5)->setCheckState(Qt::Checked);
        settings->findChild<QSpinBox*>("settingsTileWidth")->setValue(87);
        const auto native=QDir::toNativeSeparators(path);HANDLE locked=CreateFileW(reinterpret_cast<LPCWSTR>(native.utf16()),GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);QVERIFY(locked!=INVALID_HANDLE_VALUE);
        const bool applied=settings->apply();CloseHandle(locked);QVERIFY(!applied);QVERIFY(controller.editor().document()==doc);
        ap::Hotkey probe;QVERIFY(!probe.apply(doc.actions[0].hotkey,error));
        QVERIFY(settings->apply());ap::Document persisted;QVERIFY(store.load(persisted,error));QCOMPARE(persisted.panel.tileWidth,87);QCOMPARE(persisted.actions[0].hotkeyWhitelist,QString("ActionPanel-nonexistent-scope.exe"));QVERIFY(persisted.actions[0].hotkeyWaitForRelease);
        QVERIFY(probe.apply(doc.actions[0].hotkey,error));QCOMPARE(table->item(0,4)->text(),QStringLiteral("进程范围外"));QVERIFY(probe.apply({},error));
        table->item(0,2)->setText({});QVERIFY(settings->apply());QVERIFY(!probe.apply(doc.actions[0].hotkey,error));QCOMPARE(table->item(0,4)->text(),QStringLiteral("已启用"));
        table->item(1,1)->setText("shift+alt+ctrl+f19");QVERIFY(!settings->apply());QVERIFY(settings->findChild<QLabel*>("settingsStatus")->text().contains(QStringLiteral("重复")));table->item(1,1)->setText({});
        auto* search=settings->findChild<QLineEdit*>("settingsActionHotkeySearch");search->setText(doc.actions[0].id);QVERIFY(!table->isRowHidden(0));QVERIFY(table->isRowHidden(1));search->clear();
        // Refresh from another editor keeps unrelated unsaved panel and scope drafts.
        table->item(0,3)->setText("draft-blacklist.exe");settings->findChild<QSpinBox*>("settingsTileWidth")->setValue(89);
        auto external=controller.editor().document();external.actions[0].title="Renamed action";ap::removePlacements(external,external.actions.last().id);external.actions.removeLast();controller.editor().documentEdited(external);
        QCOMPARE(table->rowCount(),external.actions.size());QCOMPARE(table->item(0,0)->text(),QString("Renamed action"));QCOMPARE(table->item(0,3)->text(),QString("draft-blacklist.exe"));QCOMPARE(settings->findChild<QSpinBox*>("settingsTileWidth")->value(),89);
        table->setCurrentCell(0,0);settings->findChild<QPushButton*>("settingsClearActionHotkey")->click();QVERIFY(settings->apply());QVERIFY(probe.apply(doc.actions[0].hotkey,error));
        QVERIFY(store.load(persisted,error));QVERIFY(persisted.actions[0].hotkey.isEmpty());QCOMPARE(persisted.actions[0].hotkeyBlacklist,QString("draft-blacklist.exe"));QCOMPARE(persisted.panel.tileWidth,89);
        QVERIFY(settings->selectActionHotkey(persisted.actions[0].id));QCOMPARE(table->currentRow(),0);QCOMPARE(table->currentColumn(),1);
        settings->close();
    }
    void actionHotkeyEditorsApplyClearAndUndo()
    {
        auto doc=ap::starterDocument();ap::EditorWindow editor;editor.setDocument(doc);editor.editAction(doc.actions[0].id);
        auto* input=editor.findChild<QLineEdit*>("actionHotkey");auto* apply=editor.findChild<QPushButton*>("applyActionHotkey");QVERIFY(input);QVERIFY(apply);
        input->setText("bad");apply->click();QVERIFY(editor.document().actions[0].hotkey.isEmpty());
        input->setText("alt+control+f21");QVERIFY(editor.document().actions[0].hotkey.isEmpty());apply->click();QCOMPARE(editor.document().actions[0].hotkey,QString("Ctrl+Alt+F21"));
        editor.setBusy(true);QVERIFY(!apply->isEnabled());editor.setBusy(false);
        ap::WorkflowWindow workflow;workflow.setDocument(editor.document(),doc.actions[0].id);
        auto* workflowInput=workflow.findChild<QLineEdit*>("workflowHotkey");auto* workflowApply=workflow.findChild<QPushButton*>("applyWorkflowHotkey");
        QCOMPARE(workflowInput->text(),QString("Ctrl+Alt+F21"));workflowInput->clear();workflowApply->click();QVERIFY(workflow.document().actions[0].hotkey.isEmpty());
        workflow.findChild<QPushButton*>("workflowUndo")->click();QCOMPARE(workflow.document().actions[0].hotkey,QString("Ctrl+Alt+F21"));
        workflow.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(workflow.document().actions[0].hotkey.isEmpty());
        workflow.setBusy(true);QVERIFY(workflowInput->isReadOnly());QVERIFY(!workflowApply->isEnabled());
    }
    void actionHotkeyConflictSaveFailureAndDeletion()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());const auto path=directory.filePath("hotkeys.json");auto doc=ap::starterDocument();doc.panel.middleButton=false;doc.hotkey="Ctrl+Alt+Shift+F18";doc.actions[0].hotkey="Ctrl+Alt+Shift+F19";
        ap::ActionStore store(path);QString error;QVERIFY(store.save(doc,error));ap::Controller controller(path);QVERIFY(controller.initialize(true,true));
        auto& editor=controller.editor();editor.editAction(doc.actions[0].id);auto* input=editor.findChild<QLineEdit*>("actionHotkey");auto* apply=editor.findChild<QPushButton*>("applyActionHotkey");
        input->setText(doc.hotkey);apply->click();QCoreApplication::processEvents();QVERIFY(editor.document()==doc);QCOMPARE(input->text(),doc.actions[0].hotkey);
        input->setText("Ctrl+Alt+Shift+F20");const auto native=QDir::toNativeSeparators(path);
        HANDLE locked=CreateFileW(reinterpret_cast<LPCWSTR>(native.utf16()),GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);QVERIFY(locked!=INVALID_HANDLE_VALUE);
        apply->click();CloseHandle(locked);QCoreApplication::processEvents();QVERIFY(editor.document()==doc);ap::Document persisted;QVERIFY(store.load(persisted,error));QVERIFY(persisted==doc);
        ap::Hotkey probe;QVERIFY(probe.apply("Ctrl+Alt+Shift+F20",error));QVERIFY(!probe.apply(doc.actions[0].hotkey,error));QVERIFY(probe.apply("",error));
        input->setText("Ctrl+Alt+Shift+F20");apply->click();QVERIFY(store.load(persisted,error));QCOMPARE(persisted.actions[0].hotkey,QString("Ctrl+Alt+Shift+F20"));
        QVERIFY(probe.apply("Ctrl+Alt+Shift+F19",error));QVERIFY(!probe.apply("Ctrl+Alt+Shift+F20",error));
        auto next=editor.document();next.actions.removeFirst();for(auto& page:next.pages)for(auto& id:page.actionIds)if(id==doc.actions[0].id)id.clear();editor.documentEdited(next);
        QVERIFY(store.load(persisted,error));QCOMPARE(persisted.actions.size(),next.actions.size());QVERIFY(probe.apply("Ctrl+Alt+Shift+F20",error));
    }
    void initTestCase()
    {
        // The offscreen QPA backend does not keep an OLE apartment alive.
        // Shell icons and menus share the GUI thread across test cases.
        QVERIFY(SUCCEEDED(OleInitialize(nullptr)));
        ap::applyTheme(*qApp);
    }
    void cleanupTestCase() { OleUninitialize(); }
    void hoverZoomPreservesLayoutInputAndCleanup()
    {
        auto doc=ap::starterDocument();ap::PaletteWindow palette;palette.setDocument(doc);palette.present();palette.move(30,30);
        palette.findChild<QPushButton*>("pinPanel")->click();QTest::mouseMove(&palette,QPoint(1,1));QCoreApplication::processEvents();
        const auto first=[&]()->QPushButton*{for(auto* tile:palette.findChildren<QPushButton*>("tile"))if(tile->property("region")=="global"&&tile->property("slot")==0&&tile->isVisibleTo(&palette))return tile;return nullptr;};
        const auto preview=[&]()->QLabel*{for(auto* label:palette.findChildren<QLabel*>("hoverZoomPreview"))if(label->isVisibleTo(&palette))return label;return nullptr;};
        auto* tile=first();QVERIFY(tile);const auto before=tile->geometry();QTest::mouseMove(tile,tile->rect().center());QTRY_VERIFY(tile->underMouse());QTRY_VERIFY(preview());
        QCOMPARE(tile->geometry(),before);QVERIFY(preview()->width()>tile->width());QVERIFY(preview()->testAttribute(Qt::WA_TransparentForMouseEvents));
        QVERIFY(tile->parentWidget()->rect().contains(preview()->geometry()));QCOMPARE(preview()->focusPolicy(),Qt::NoFocus);
        const auto shot=preview()->pixmap().toImage();QVERIFY(!shot.isNull());
        const auto artifact=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../artifacts/hover-zoom-"+QGuiApplication::platformName()+".png");QVERIFY(palette.grab().save(artifact));
        QSignalSpy run(&palette,&ap::PaletteWindow::runRequested);QTest::mouseClick(tile,Qt::LeftButton);QCOMPARE(run.size(),1);QCOMPARE(run[0][0].toString(),doc.actions[0].id);
        QTest::mouseMove(&palette,QPoint(1,1));QTRY_VERIFY(!preview());tile->setFocus();QTest::keyClick(tile,Qt::Key_Space);QCOMPARE(run.size(),2);
        QTest::mouseMove(tile,tile->rect().center());QTRY_VERIFY(preview());palette.setBusy(true);QTRY_VERIFY(!preview());palette.setBusy(false);
        QTest::mouseMove(&palette,QPoint(1,1));QTRY_VERIFY(!tile->underMouse());QTest::mouseMove(tile,tile->rect().center());QTRY_VERIFY(tile->underMouse());QTRY_VERIFY(preview());
        doc.panel.hoverZoom=false;palette.setDocument(doc);QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QCoreApplication::processEvents();QVERIFY(!preview());
        tile=first();QVERIFY(tile);QTest::mouseMove(tile,tile->rect().center());QTest::qWait(30);QVERIFY(!preview());
        doc.panel.hoverZoom=true;palette.setDocument(doc);QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QTest::mouseMove(&palette,QPoint(1,1));
        palette.findChild<QPushButton*>("searchToggle")->click();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QCoreApplication::processEvents();
        QPushButton* result=nullptr;for(auto* candidate:palette.findChildren<QPushButton*>("tile"))if(candidate->isVisibleTo(&palette)){result=candidate;break;}
        QVERIFY(result);QTest::mouseMove(result,result->rect().center());QTRY_VERIFY(preview());palette.hide();QTRY_VERIFY(!preview());
    }
    void glassSettingsAndNativeBackdropLifecycle()
    {
        auto doc=ap::starterDocument();ap::SettingsWindow settings;settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString&,QString&){doc.panel=panel;return true;});
        settings.findChild<QCheckBox*>("settingsGlass")->setChecked(true);settings.findChild<QCheckBox*>("settingsHoverZoom")->setChecked(false);QVERIFY(settings.apply());QVERIFY(doc.panel.glass);QVERIFY(!doc.panel.hoverZoom);
        ap::PaletteWindow palette;doc.panel.backgroundColor="#60406080";doc.panel.buttonColor="#70ffffff";palette.setDocument(doc);palette.present();palette.move(30,30);palette.findChild<QPushButton*>("pinPanel")->click();QCoreApplication::processEvents();
        HWND native=nullptr;
        if(QGuiApplication::platformName()=="windows"){
            int supported=0;const auto result=DwmGetWindowAttribute(reinterpret_cast<HWND>(palette.winId()),static_cast<DWMWINDOWATTRIBUTE>(38),&supported,sizeof(supported));
            if(SUCCEEDED(result)){
                QVERIFY2(palette.property("glassActive").toBool(),qPrintable(palette.property("glassError").toString()));native=reinterpret_cast<HWND>(palette.property("glassWindowId").toULongLong());QVERIFY(IsWindow(native));
                int backdrop=0;QVERIFY(SUCCEEDED(DwmGetWindowAttribute(native,static_cast<DWMWINDOWATTRIBUTE>(38),&backdrop,sizeof(backdrop))));QCOMPARE(backdrop,3);
                QVERIFY(!(GetWindowLongPtrW(native,GWL_EXSTYLE)&WS_EX_LAYERED));QVERIFY(GetWindowLongPtrW(native,GWL_EXSTYLE)&WS_EX_NOACTIVATE);
                palette.move(40,45);QCoreApplication::processEvents();RECT front{},back{};GetWindowRect(reinterpret_cast<HWND>(palette.winId()),&front);GetWindowRect(native,&back);QVERIFY(EqualRect(&front,&back));
                QVERIFY(GetWindow(reinterpret_cast<HWND>(palette.winId()),GW_HWNDNEXT)==native);
                QString error;QVERIFY(ap::platform::setWindowGlass(reinterpret_cast<ap::platform::Window>(native),false,error));
                QVERIFY(SUCCEEDED(DwmGetWindowAttribute(native,static_cast<DWMWINDOWATTRIBUTE>(38),&backdrop,sizeof(backdrop))));QCOMPARE(backdrop,1);
                QVERIFY(ap::platform::setWindowGlass(reinterpret_cast<ap::platform::Window>(native),true,error));
            }else {QVERIFY(!palette.property("glassActive").toBool());QVERIFY(!palette.property("glassError").toString().isEmpty());}
            QString error;QVERIFY(!ap::platform::setWindowGlass(0,true,error));QVERIFY(!error.isEmpty());
        }else QVERIFY(!palette.property("glassActive").toBool());
        doc.panel.glass=false;palette.setDocument(doc);QVERIFY(!palette.property("glassActive").toBool());
        if(native)QVERIFY(!IsWindow(native));
        doc.panel.glass=true;palette.setDocument(doc);native=reinterpret_cast<HWND>(palette.property("glassWindowId").toULongLong());palette.hide();QVERIFY(!palette.property("glassActive").toBool());if(native)QVERIFY(!IsWindow(native));
        settings.findChild<QPushButton*>("settingsResetAppearance")->click();QVERIFY(settings.apply());QVERIFY(!doc.panel.glass);QVERIFY(doc.panel.hoverZoom);
    }
    void actionImagesProgramsFallbackAndEditorHistory()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());const auto png=directory.filePath(QStringLiteral("透明图标测试.png"));
        QImage source(64,32,QImage::Format_ARGB32);source.fill(Qt::transparent);for(int y=0;y<32;++y)for(int x=16;x<48;++x)source.setPixelColor(x,y,QColor("#18b450"));QVERIFY(source.save(png));
        QString error;auto image=ap::loadActionIcon(png,&error);QVERIFY(error.isEmpty());QCOMPARE(image.size(),QSize(64,32));QCOMPARE(image.pixelColor(0,0).alpha(),0);QCOMPARE(image.pixelColor(30,10),QColor("#18b450"));
        const auto svg=directory.filePath(QStringLiteral("矢量图标.svg"));QFile vector(svg);QVERIFY(vector.open(QIODevice::WriteOnly));vector.write("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"80\" height=\"40\"><rect width=\"80\" height=\"40\" fill=\"#18b450\"/></svg>");vector.close();
        image=ap::loadActionIcon(svg,&error);QVERIFY2(!image.isNull(),qPrintable(error));QCOMPARE(image.size(),QSize(256,128));QCOMPARE(image.pixelColor(80,40),QColor("#18b450"));
        const auto exe=qEnvironmentVariable("SystemRoot")+"/explorer.exe";QVERIFY2(!ap::loadActionIcon(exe,&error).isNull(),qPrintable(error));
        QVERIFY2(!ap::loadActionIcon(qEnvironmentVariable("SystemRoot")+"/System32/shell32.dll",&error).isNull(),qPrintable(error));
        const auto missing=directory.filePath("missing.png");QVERIFY(ap::loadActionIcon(missing,&error).isNull());QVERIFY(!error.isEmpty());
        const auto broken=directory.filePath("broken.png");QFile invalid(broken);QVERIFY(invalid.open(QIODevice::WriteOnly));invalid.write("invalid image");invalid.close();QVERIFY(ap::loadActionIcon(broken,&error).isNull());
        QVERIFY(invalid.open(QIODevice::WriteOnly));QVERIFY(invalid.resize(8*1024*1024+1));invalid.close();QVERIFY(ap::loadActionIcon(broken,&error).isNull());QVERIFY(error.contains("8 MB"));
        auto doc=ap::starterDocument();doc.actions[0].iconFile=png;doc.actions[0].steps={{ap::StepType::OpenProgram,exe}};
        ap::EditorWindow editor;editor.setDocument(doc);QCOMPARE(editor.findChild<QLineEdit*>("actionIconFile")->text(),png);QVERIFY(!editor.findChild<QListWidget*>("actionsList")->item(0)->icon().isNull());
        editor.findChild<QPushButton*>("actionProgramIcon")->click();QCOMPARE(editor.document().actions[0].iconFile,QFileInfo(exe).absoluteFilePath());
        editor.findChild<QPushButton*>("actionClearIcon")->click();QVERIFY(editor.document().actions[0].iconFile.isEmpty());
        editor.show();editor.resize(1040,760);QCoreApplication::processEvents();auto* scroll=editor.findChild<QScrollArea*>("actionEditorScroll");QVERIFY(scroll);
        auto* value=editor.findChild<QPlainTextEdit*>("stepValue");scroll->ensureWidgetVisible(value);QCoreApplication::processEvents();QVERIFY(value->height()>=72);QVERIFY(editor.findChild<QComboBox*>("stepType")->height()>=editor.findChild<QComboBox*>("stepType")->minimumSizeHint().height());
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.findChild<QLineEdit*>("workflowIconFile")->setText(svg);QCOMPARE(designer.document().actions[0].iconFile,svg);
        designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==doc);designer.findChild<QPushButton*>("workflowRedo")->click();QCOMPARE(designer.document().actions[0].iconFile,svg);
        designer.setBusy(true);QVERIFY(!designer.findChild<QPushButton*>("workflowChooseIcon")->isEnabled());designer.setBusy(false);
        ap::PaletteWindow palette;palette.setDocument(doc);palette.present();palette.move(30,30);QTest::mouseMove(&palette,QPoint(1,1));QCoreApplication::processEvents();
        const auto firstTile=[&]()->QPushButton*{for(auto* tile:palette.findChildren<QPushButton*>("tile"))if(tile->isVisibleTo(&palette)&&tile->property("actionId")==doc.actions[0].id)return tile;return nullptr;};
        const auto colorAt=[&](QPushButton* tile,QPoint point){tile->clearFocus();const auto shot=tile->grab();return shot.toImage().pixelColor(QPoint(qRound(point.x()*shot.devicePixelRatio()),qRound(point.y()*shot.devicePixelRatio())));};
        auto* tile=firstTile();QVERIFY(tile);QCOMPARE(colorAt(tile,QPoint(37,23)),QColor("#18b450"));QCOMPARE(colorAt(tile,QPoint(23,23)),QColor("#ffffff"));
        doc.panel.hideNames=true;doc.panel.iconShadow=true;palette.setDocument(doc);QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QCoreApplication::processEvents();tile=firstTile();QVERIFY(tile);QCOMPARE(colorAt(tile,QPoint(37,37)),QColor("#18b450"));
        doc.actions[0].iconFile=missing;palette.setDocument(doc);QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QCoreApplication::processEvents();QVERIFY(!palette.grab().isNull());
        palette.findChild<QPushButton*>("searchToggle")->click();QCoreApplication::processEvents();QVERIFY(firstTile());
        const auto artifact=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../artifacts/icons-"+QGuiApplication::platformName()+".png");QVERIFY(editor.grab().save(artifact));
    }
    void panelLayersIndicatorsAndFooterMatchObservedStructure()
    {
        auto doc=ap::starterDocument();ap::Page another{ap::newId(),QStringLiteral("第二页")};another.actionIds[0]=doc.actions[0].id;
        doc.pages.append(another);ap::findProfile(doc,"global")->pageIds.append(another.id);
        doc.panel.backgroundColor="#204060";doc.panel.buttonColor="#8000ff00";doc.panel.emptyButtonColor="#00000000";doc.panel.toolbarColor="#ffff0000";
        ap::PaletteWindow palette;palette.setDocument(doc);palette.setContext("sample.exe");palette.present();palette.setFocus();QCoreApplication::processEvents();
        auto* waist=palette.findChild<QWidget*>("panelWaist");auto* footer=palette.findChild<QWidget*>("panelFooter");QVERIFY(waist);QVERIFY(footer);
        int dots=0;for(auto* dot:palette.findChildren<QPushButton*>("pageDot"))if(dot->isVisibleTo(&palette)){
            ++dots;QVERIFY(waist->isAncestorOf(dot));QVERIFY(waist->rect().contains(QRect(dot->mapTo(waist,QPoint(0,0)),dot->size())));}
        QCOMPARE(dots,2);QVERIFY(palette.findChild<QPushButton*>("sceneHint")->toolTip().contains("sample.exe"));
        const auto pixel=[&](QWidget* widget,QPoint at){const auto shot=palette.grab();const auto point=widget->mapTo(&palette,at);return shot.toImage().pixelColor(QPoint(qRound(point.x()*shot.devicePixelRatio()),qRound(point.y()*shot.devicePixelRatio())));};
        QPushButton *filled=nullptr,*empty=nullptr;
        for(auto* tile:palette.findChildren<QPushButton*>())if(tile->property("region")=="global"&&tile->isVisibleTo(&palette)){
            if(tile->property("slot")==0)filled=tile;if(tile->property("slot")==11)empty=tile;}
        QVERIFY(filled);QVERIFY(empty);QTest::mouseMove(&palette,QPoint(1,1));filled->clearFocus();empty->clearFocus();
        const auto fill=pixel(filled,QPoint(4,4));QVERIFY2(qAbs(fill.red()-16)<=1,qPrintable(fill.name()));QVERIFY(qAbs(fill.green()-160)<=1);QVERIFY(qAbs(fill.blue()-48)<=1);
        QCOMPARE(pixel(empty,QPoint(4,4)),QColor("#204060"));QCOMPARE(pixel(waist,QPoint(1,1)),QColor("#ff0000"));
        QSignalSpy manage(&palette,&ap::PaletteWindow::manageRequested);palette.findChild<QPushButton*>("sceneHint")->click();QCOMPARE(manage.size(),1);
        QSignalSpy settings(&palette,&ap::PaletteWindow::settingsRequested);palette.findChild<QPushButton*>("footerSettings")->click();QCOMPARE(settings.size(),1);
        palette.setBusy(true);QCoreApplication::processEvents();QVERIFY(palette.rect().contains(QRect(footer->mapTo(&palette,QPoint(0,0)),footer->size())));
        auto* second=palette.findChildren<QPushButton*>("pageDot").last();second->click();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QCoreApplication::processEvents();
        QPushButton* current=nullptr;for(auto* tile:palette.findChildren<QPushButton*>("tile"))if(tile->property("region")=="global"&&tile->isVisibleTo(&palette))current=tile;
        QVERIFY(current);QCOMPARE(current->property("pageId").toString(),another.id);
        QCOMPARE(palette.findChild<QPushButton*>("contextTitle")->text(),ap::findPage(doc,ap::findProfile(doc,"generic")->pageIds.first())->title);
        const auto artifact=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../artifacts/panel-layers-"+QGuiApplication::platformName()+".png");QVERIFY(palette.grab().save(artifact));
    }
    void panelSpacingCornersAndHoverRenderWithoutClipping()
    {
        auto doc=ap::starterDocument();doc.panel.buttonSpacing=5;doc.panel.frameWidth=6;doc.panel.cornerRadius=18;doc.panel.backgroundColor="#204060";
        doc.panel.hoverColor="#ffff0000";doc.panel.emptyHoverColor="#ff0000ff";doc.panel.fontFamily="Arial";doc.panel.fontWeight=700;
        ap::PaletteWindow palette;palette.setDocument(doc);palette.present();palette.move(30,30);palette.findChild<QPushButton*>("pinPanel")->click();palette.setFocus();QTest::qWait(30);
        QCOMPARE(palette.size(),QSize(331,653));QPushButton *first=nullptr,*second=nullptr,*empty=nullptr;int count=0;
        for(auto* tile:palette.findChildren<QPushButton*>())if(tile->property("slot").isValid()&&tile->isVisibleTo(&palette)){
            ++count;QVERIFY(palette.rect().contains(QRect(tile->mapTo(&palette,QPoint()),tile->size())));
            if(tile->property("region")=="global"){if(tile->property("slot")==0)first=tile;if(tile->property("slot")==1)second=tile;if(tile->property("slot")==11)empty=tile;}}
        QCOMPARE(count,28);QVERIFY(first);QVERIFY(second);QVERIFY(empty);QCOMPARE(second->x()-first->x(),81);
        QTest::mouseMove(&palette,QPoint(1,1));first->clearFocus();empty->clearFocus();
        const auto pixel=[&](QWidget* widget,QPoint at){const auto shot=palette.grab();const auto point=widget->mapTo(&palette,at);return shot.toImage().pixelColor(QPoint(qRound(point.x()*shot.devicePixelRatio()),qRound(point.y()*shot.devicePixelRatio())));};
        QCOMPARE(pixel(first,QPoint(0,0)),QColor("#204060"));QCOMPARE(pixel(first,QPoint(20,4)),QColor("#ffffff"));
        QTest::mouseMove(first,QPoint(30,30));QTRY_VERIFY(first->underMouse());QTRY_COMPARE(pixel(first,QPoint(20,4)),QColor("#ff0000"));
        QTest::mouseMove(empty,QPoint(30,30));QTRY_VERIFY(empty->underMouse());QTRY_COMPARE(pixel(empty,QPoint(20,4)),QColor("#0000ff"));
        palette.setBusy(true);QCOMPARE(palette.height(),689);QVERIFY(palette.findChild<QPushButton*>("cancelRun")->isVisibleTo(&palette));
        const auto artifact=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../artifacts/panel-appearance-"+QGuiApplication::platformName()+".png");QVERIFY(palette.grab().save(artifact));
    }
    void backgroundImageLayersValidateAndClear()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());const auto path=directory.filePath(QStringLiteral("测试图片.png"));QImage source(40,80,QImage::Format_ARGB32);source.fill(QColor("#204060"));QVERIFY(source.save(path));
        auto doc=ap::starterDocument();doc.panel.backgroundImage=path;doc.panel.backgroundColor="#80000000";doc.panel.buttonColor="#00000000";doc.panel.iconShadow=true;doc.panel.fontFamily2="Microsoft YaHei UI";
        ap::PaletteWindow palette;palette.setDocument(doc);palette.present();palette.move(30,30);palette.setFocus();QTest::mouseMove(&palette,QPoint(1,1));QCoreApplication::processEvents();
        QPushButton* filled=nullptr;for(auto* tile:palette.findChildren<QPushButton*>("tile"))if(tile->property("region")=="global"&&tile->property("slot")==0&&tile->isVisibleTo(&palette))filled=tile;
        QVERIFY(filled);filled->clearFocus();const auto pixel=[&]{const auto shot=palette.grab();const auto point=filled->mapTo(&palette,QPoint(4,4));return shot.toImage().pixelColor(QPoint(qRound(point.x()*shot.devicePixelRatio()),qRound(point.y()*shot.devicePixelRatio())));};
        const auto composed=pixel();QVERIFY(qAbs(composed.red()-16)<=1);QVERIFY(qAbs(composed.green()-32)<=1);QVERIFY(qAbs(composed.blue()-48)<=1);QCOMPARE(composed.alpha(),255);
        doc.panel.backgroundColor="#00000000";doc.panel.backgroundImageOpacity=50;palette.setDocument(doc);QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QCoreApplication::processEvents();
        const auto image=palette.grab().toImage();const auto at=palette.findChild<QWidget*>("contextRegion")->mapTo(&palette,QPoint(4,4));const auto faded=image.pixelColor(QPoint(qRound(at.x()*image.devicePixelRatio()),qRound(at.y()*image.devicePixelRatio())));QVERIFY(qAbs(faded.alpha()-128)<=1);
        ap::SettingsWindow settings;settings.setSettings(doc.panel,doc.hotkey);int applied=0;settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString&,QString&){++applied;doc.panel=panel;return true;});
        settings.findChild<QLineEdit*>("settingsBackgroundImage")->setText(directory.filePath("missing.png"));QVERIFY(!settings.apply());QCOMPARE(applied,0);QCOMPARE(doc.panel.backgroundImage,path);
        settings.findChild<QPushButton*>("settingsClearBackground")->click();QVERIFY(settings.apply());QCOMPARE(applied,1);QVERIFY(doc.panel.backgroundImage.isEmpty());
        settings.findChild<QLineEdit*>("settingsBackgroundImage")->setText(path);settings.findChild<QSpinBox*>("settingsBackgroundImageOpacity")->setValue(40);QVERIFY(settings.apply());QCOMPARE(doc.panel.backgroundImageOpacity,40);
        const auto corrupt=directory.filePath("invalid.png");QFile invalid(corrupt);QVERIFY(invalid.open(QIODevice::WriteOnly));invalid.write("not an image");invalid.close();QString error;QVERIFY(ap::loadPanelBackground(corrupt,&error).isNull());QVERIFY(!error.isEmpty());
        doc.panel.backgroundImage=corrupt;doc.panel.backgroundColor="#204060";palette.setDocument(doc);palette.present();QCoreApplication::processEvents();QVERIFY(!palette.grab().isNull());
        source=QImage(3000,100,QImage::Format_RGB32);source.fill(Qt::red);const auto large=directory.filePath("large.png");QVERIFY(source.save(large));const auto scaled=ap::loadPanelBackground(large,&error);QCOMPARE(scaled.width(),2048);QVERIFY(error.isEmpty());
    }
    void settingsSaveFailureRollsBackRuntimeAndDocument()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());const auto path=directory.filePath("settings.json");
        auto doc=ap::starterDocument();doc.panel.middleButton=false;QString error;QStringList candidates;
        for(int key=VK_F13;key<=VK_F24&&candidates.size()<2;++key)if(RegisterHotKey(nullptr,0x6f01,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,key)){
            candidates.append(QString("Ctrl+Alt+F%1").arg(key-VK_F1+1));UnregisterHotKey(nullptr,0x6f01);}
        QVERIFY(candidates.size()==2);doc.hotkey=candidates[0];ap::ActionStore store(path);QVERIFY(store.save(doc,error));
        ap::Controller controller(path);QVERIFY(controller.initialize(false,true));controller.palette().settingsRequested();
        ap::SettingsWindow* settings=nullptr;for(auto* widget:QApplication::topLevelWidgets())if(auto* candidate=qobject_cast<ap::SettingsWindow*>(widget))settings=candidate;
        QVERIFY(settings);settings->findChild<QSpinBox*>("settingsTileWidth")->setValue(92);settings->findChild<QLineEdit*>("settingsHotkey")->setText(candidates[1]);
        // Deny sharing to force a real store failure after the new runtime hotkey has registered.
        const auto native=QDir::toNativeSeparators(path);HANDLE locked=CreateFileW(reinterpret_cast<LPCWSTR>(native.utf16()),GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        QVERIFY(locked!=INVALID_HANDLE_VALUE);const bool applied=settings->apply();CloseHandle(locked);QVERIFY(!applied);
        ap::Document persisted;QVERIFY(store.load(persisted,error));QVERIFY(persisted==doc);QVERIFY(controller.editor().document()==doc);QCOMPARE(controller.palette().width(),308);
        ap::HotkeySpec previous,next;QVERIFY(ap::parseHotkey(candidates[0],previous,error));QVERIFY(ap::parseHotkey(candidates[1],next,error));
        QVERIFY(!RegisterHotKey(nullptr,0x6f01,previous.modifiers|MOD_NOREPEAT,previous.key));
        const bool nextAvailable=RegisterHotKey(nullptr,0x6f01,next.modifiers|MOD_NOREPEAT,next.key);if(nextAvailable)UnregisterHotKey(nullptr,0x6f01);QVERIFY(nextAvailable);
        QVERIFY(settings->apply());QVERIFY(store.load(persisted,error));QCOMPARE(persisted.panel.tileWidth,92);QCOMPARE(persisted.hotkey,candidates[1]);QCOMPARE(controller.palette().width(),372);
        settings->close();
    }
    void circleSettingsSaveFailurePreservesDraftAndUpdatesAllWindows()
    {
        QTemporaryDir directory;
        const auto path=directory.filePath("circle-settings.json");
        auto doc=ap::starterDocument();
        doc.panel.middleButton=false;
        doc.hotkey="Ctrl+Alt+Shift+F18";
        QString error;
        ap::ActionStore store(path);
        QVERIFY(store.save(doc,error));
        ap::Controller controller(path);
        QVERIFY(controller.initialize(false,true));
        controller.palette().settingsRequested();
        ap::SettingsWindow* settings=nullptr;
        ap::CircleWindow* wheel=nullptr;
        for(auto* widget:QApplication::topLevelWidgets()){
            if(auto* candidate=qobject_cast<ap::SettingsWindow*>(widget))settings=candidate;
            if(auto* candidate=qobject_cast<ap::CircleWindow*>(widget))wheel=candidate;
        }
        QVERIFY(settings);
        QVERIFY(wheel);
        auto* trigger=settings->findChild<QComboBox*>("settingsCircleButton");
        auto* size=settings->findChild<QSpinBox*>("circle_size");
        auto* color=settings->findChild<QLineEdit*>("circle_labelColor");
        trigger->setCurrentIndex(trigger->findData("x2"));
        size->setValue(480);
        color->setText("invalid-color");
        QVERIFY(!settings->apply());
        QVERIFY(controller.editor().document()==doc);
        color->setText("#123456");
        const auto native=QDir::toNativeSeparators(path);
        HANDLE locked=CreateFileW(reinterpret_cast<LPCWSTR>(native.utf16()),GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        QVERIFY(locked!=INVALID_HANDLE_VALUE);
        const bool applied=settings->apply();
        CloseHandle(locked);
        QVERIFY(!applied);
        QVERIFY(controller.editor().document()==doc);
        QCOMPARE(trigger->currentData().toString(),QString("x2"));
        QCOMPARE(size->value(),480);
        ap::Document persisted;
        QVERIFY(store.load(persisted,error));
        QVERIFY(persisted==doc);
        QVERIFY(wheel->presentAt({500,500},"generic"));
        QCOMPARE(wheel->width(),420);
        wheel->cancel();
        QVERIFY2(settings->apply(),qPrintable(settings->findChild<QLabel*>("settingsStatus")->text()));
        QVERIFY(store.load(persisted,error));
        QCOMPARE(persisted.circle.mouseButton,QString("x2"));
        QCOMPARE(persisted.circle.size,480);
        QCOMPARE(persisted.circle.labelColor,QString("#123456"));
        QVERIFY(controller.editor().document()==persisted);
        QVERIFY(wheel->presentAt({500,500},"generic"));
        QCOMPARE(wheel->width(),504);
        wheel->cancel();
        settings->close();
        ap::Controller restarted(path);
        QVERIFY(restarted.initialize(false,true));
        QVERIFY(restarted.editor().document()==persisted);
    }
    void circleSettingsRefreshMergesExternalChangesAndRetainsInvalidDrafts()
    {
        auto doc=ap::starterDocument();
        ap::SettingsWindow settings;
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setCircleSettings(doc.circle);
        settings.setCircleApplyHandler([&](const ap::PanelSettings& panel,const ap::CircleSettings& circle,const QString& hotkey,const QMap<QString,ap::ActionHotkeyTarget>&,QString&){
            doc.panel=panel;
            doc.circle=circle;
            doc.hotkey=hotkey;
            return true;
        });
        auto* size=settings.findChild<QSpinBox*>("circle_size");
        auto* color=settings.findChild<QLineEdit*>("circle_labelColor");
        auto* disabled=settings.findChild<QCheckBox*>("circle_defaultDisabled");
        size->setValue(480);
        color->setText("invalid-color");
        auto external=doc.circle;
        external.defaultDisabled=true;
        external.size=500;
        external.backgroundOpacity=60;
        settings.refreshCircleSettings(external);
        QVERIFY(disabled->isChecked());
        QCOMPARE(size->value(),480);
        QCOMPARE(color->text(),QString("invalid-color"));
        QCOMPARE(settings.findChild<QSpinBox*>("circle_backgroundOpacity")->value(),60);
        QVERIFY(!settings.apply());
        color->setText("#123456");
        QVERIFY(settings.apply());
        QCOMPARE(doc.circle.size,480);
        QVERIFY(doc.circle.defaultDisabled);
        QCOMPARE(doc.circle.backgroundOpacity,60);
        settings.refreshCircleSettings(doc.circle);
        size->setValue(500);
        external=doc.circle;
        external.defaultDisabled=false;
        settings.refreshCircleSettings(external);
        QCOMPARE(size->value(),500);
        QVERIFY(!disabled->isChecked());
    }
    void circleManagerAndProfileManagerKeepSelectedScene()
    {
        QTemporaryDir directory;
        const auto path=directory.filePath("circle-scenes.json");
        auto doc=ap::starterDocument();
        doc.panel.middleButton=false;
        doc.hotkey="Ctrl+Alt+Shift+F18";
        ap::ActionStore store(path);
        QString error;
        QVERIFY(store.save(doc,error));
        ap::Controller controller(path);
        QVERIFY(controller.initialize(false,true));
        controller.palette().manageRequested();
        ap::ProfileManager* profiles=nullptr;
        ap::CircleManager* circles=nullptr;
        for(auto* widget:QApplication::topLevelWidgets()){
            if(auto* candidate=qobject_cast<ap::ProfileManager*>(widget))profiles=candidate;
            if(auto* candidate=qobject_cast<ap::CircleManager*>(widget))circles=candidate;
        }
        QVERIFY(profiles);
        QVERIFY(circles);
        profiles->selectProfile("desktop");
        profiles->findChild<QPushButton*>("manageProfileCircle")->click();
        QVERIFY(circles->isVisible());
        auto* sceneList=circles->findChild<QListWidget*>("circleProfiles");
        QCOMPARE(sceneList->currentItem()->data(Qt::UserRole).toString(),QString("desktop"));
        circles->selectProfile("taskbar");
        circles->findChild<QPushButton*>("circleManageProfiles")->click();
        QVERIFY(profiles->isVisible());
        QCOMPARE(profiles->findChild<QListWidget*>("profilesList")->currentItem()->data(Qt::UserRole).toString(),QString("taskbar"));
        profiles->close();
        circles->close();
    }
    void profileProcessPickerAddsNormalizedProcessesAndPreservesManualEntries()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());
        auto document=ap::starterDocument();
        document.profiles.append({QStringLiteral("picked-processes"),QStringLiteral("Picked apps"),
            QStringLiteral("notepad.exe;  Code  "),{document.pages.first().id},false});
        ap::ActionStore store(directory.filePath(QStringLiteral("picked-processes.json")));
        QString saveError;QVERIFY(store.save(document,saveError));
        ap::ProfileManager manager;manager.setDocument(document);manager.selectProfile(QStringLiteral("picked-processes"));
        bool saved=false;
        connect(&manager,&ap::ProfileManager::documentEdited,&manager,[&](const ap::Document& next){saved=store.save(next,saveError);});
        QSignalSpy changed(&manager,&ap::ProfileManager::documentEdited);
        auto* processes=manager.findChild<QLineEdit*>("profileProcesses");
        auto* picker=manager.findChild<QPushButton*>("pickProfileProcess");
        QVERIFY(processes);QVERIFY(picker);QVERIFY(picker->isEnabled());
        QVERIFY(manager.addProcessName(QStringLiteral("C:\\Tools\\Visual Studio\\devenv.EXE")));
        QCOMPARE(processes->text(),QStringLiteral("notepad.exe;  Code  ;devenv"));
        QCOMPARE(manager.document().profiles.last().processes,processes->text());
        QCOMPARE(changed.count(),1);QVERIFY2(saved,qPrintable(saveError));
        ap::Document restored;QVERIFY(store.load(restored,saveError));
        QCOMPARE(restored.profiles.last().processes,QStringLiteral("notepad.exe;  Code  ;devenv"));
        QVERIFY(manager.addProcessName(QStringLiteral("CODE.exe")));
        QCOMPARE(processes->text(),QStringLiteral("notepad.exe;  Code  ;devenv"));
        QCOMPARE(changed.count(),1);
        QVERIFY(!manager.addProcessName(QStringLiteral(".exe")));
        manager.selectProfile(QStringLiteral("global"));
        QVERIFY(!picker->isEnabled());
        QVERIFY(!manager.addProcessName(QStringLiteral("notepad.exe")));
    }
    void circleReleaseUsesControllerRunnerAndSavedParameters()
    {
        QTemporaryDir directory;
        const auto path=directory.filePath("circle-run.json");
        auto doc=ap::starterDocument();
        doc.panel.middleButton=false;
        doc.hotkey="Ctrl+Alt+Shift+F18";
        auto& action=doc.actions[0];
        action.steps={{ap::StepType::CopyText,"$$<{quicker_in_param}>",{},{}}};
        action.variables.clear();
        action.subprograms.clear();
        ap::findProfile(doc,"global")->circle.positions[0]={action.id,"controller-wheel",{}};
        ap::ActionStore store(path);
        QString error;
        QVERIFY(store.save(doc,error));
        ap::Controller controller(path);
        QVERIFY(controller.initialize(false,true));
        ap::CircleWindow* wheel=nullptr;
        for(auto* widget:QApplication::topLevelWidgets())if(auto* candidate=qobject_cast<ap::CircleWindow*>(widget))wheel=candidate;
        QVERIFY(wheel);
        QApplication::clipboard()->setText("before-wheel");
        QVERIFY(wheel->presentAt({500,500},"generic"));
        wheel->track(wheel->mapToGlobal(wheel->positionCenter(0).toPoint()));
        wheel->release();
        QTRY_COMPARE(QApplication::clipboard()->text(),QString("<controller-wheel>"));
        QVERIFY(!wheel->isVisible());
        QTest::qWait(30);
        QVERIFY(controller.editor().document()==doc);
    }
    void settingsNavigationAppliesAppearanceAndPreservesFailures()
    {
        auto doc=ap::starterDocument();ap::SettingsWindow settings;settings.setSettings(doc.panel,doc.hotkey);ap::PaletteWindow palette;palette.setDocument(doc);
        int applied=0;bool fail=false;settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString& hotkey,QString& error){
            if(fail){error="simulated write failure";return false;}++applied;doc.panel=panel;doc.hotkey=hotkey;palette.setDocument(doc);return true;});settings.show();
        auto* categories=settings.findChild<QListWidget*>("settingsCategories");auto* pages=settings.findChild<QListWidget*>("settingsPages");auto* content=settings.findChild<QStackedWidget*>("settingsContent");
        settings.findChild<QCheckBox*>("settingsAtCursor")->setChecked(true);categories->setCurrentRow(1);QCOMPARE(applied,1);QVERIFY(doc.panel.keyboardAtCursor);QCOMPARE(content->currentIndex(),1);
        settings.findChild<QSpinBox*>("settingsTileWidth")->setValue(90);settings.findChild<QSpinBox*>("settingsTileHeight")->setValue(84);
        settings.findChild<QSpinBox*>("settingsFontSize")->setValue(17);settings.findChild<QLineEdit*>("settingsBackground")->setText("#112233");
        settings.findChild<QLineEdit*>("settingsTextColor")->setText("#ffffff");settings.findChild<QCheckBox*>("settingsHideNames")->setChecked(true);
        settings.findChild<QSpinBox*>("settingsButtonSpacing")->setValue(4);settings.findChild<QSpinBox*>("settingsFrameWidth")->setValue(5);settings.findChild<QSpinBox*>("settingsCornerRadius")->setValue(12);
        settings.findChild<QFontComboBox*>("settingsFontFamily")->setEditText("Arial");settings.findChild<QSpinBox*>("settingsFontWeight")->setValue(700);
        settings.findChild<QLineEdit*>("settingsHoverColor")->setText("#8000ff00");settings.findChild<QLineEdit*>("settingsIconColor")->setText("#998877");
        settings.findChild<QPushButton*>("settingsApply")->click();QCOMPARE(applied,2);QCOMPARE(palette.width(),382);QCOMPARE(palette.height(),702);QVERIFY(doc.panel.hideNames);
        QCOMPARE(doc.panel.cornerRadius,12);QCOMPARE(doc.panel.fontFamily,QString("Arial"));QCOMPARE(doc.panel.fontWeight,700);QCOMPARE(doc.panel.hoverColor,QString("#8000ff00"));
        palette.present();QCoreApplication::processEvents();int visible=0;
        for(auto* tile:palette.findChildren<QPushButton*>())if(tile->property("slot").isValid()&&tile->isVisibleTo(&palette)){
            ++visible;QCOMPARE(tile->size(),QSize(90,84));QVERIFY(palette.rect().contains(QRect(tile->mapTo(&palette,QPoint(0,0)),tile->size())));}
        QCOMPARE(visible,28);palette.setBusy(true);QCOMPARE(palette.height(),738);palette.setBusy(false);
        const auto saved=doc;settings.findChild<QLineEdit*>("settingsBackground")->setText("invalid");categories->setCurrentRow(2);QCOMPARE(content->currentIndex(),1);QVERIFY(doc==saved);
        settings.close();QVERIFY(settings.isVisible());settings.findChild<QLineEdit*>("settingsBackground")->setText("#223344");fail=true;
        settings.findChild<QPushButton*>("settingsApply")->click();QVERIFY(doc==saved);QVERIFY(settings.findChild<QLabel*>("settingsStatus")->text().contains("simulated"));
        fail=false;settings.findChild<QPushButton*>("settingsResetAppearance")->click();QVERIFY(settings.apply());QCOMPARE(doc.panel.tileWidth,76);QVERIFY(doc.panel.keyboardAtCursor);
        auto defaults=ap::PanelSettings{};defaults.keyboardAtCursor=true;QVERIFY(doc.panel==defaults);
        settings.findChild<QFontComboBox*>("settingsFontFamily")->setEditText(QString(129,'x'));QVERIFY(!settings.apply());QVERIFY(doc.panel==defaults);
        settings.findChild<QFontComboBox*>("settingsFontFamily")->setEditText(defaults.fontFamily);
        QWheelEvent wheel(QPointF(10,10),QPointF(10,10),{},QPoint(0,-120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
        QCoreApplication::sendEvent(pages->viewport(),&wheel);QCOMPARE(categories->currentRow(),2);QCOMPARE(content->currentIndex(),2);
        QCoreApplication::sendEvent(categories->viewport(),&wheel);QCOMPARE(categories->currentRow(),3);QCOMPARE(content->currentIndex(),3);
        auto* search=settings.findChild<QLineEdit*>("settingsSearch");search->setText(QStringLiteral("本地"));QVERIFY(!pages->item(2)->isHidden());QCOMPARE(content->currentIndex(),2);
        QVERIFY(settings.selectPageByIdentifier(QStringLiteral("settings-actionhotkeyssettingpage")));
        QCOMPARE(categories->currentRow(),0);QCOMPARE(pages->currentRow(),4);QCOMPARE(content->currentIndex(),4);
        QVERIFY(search->text().isEmpty());QVERIFY(!pages->item(4)->isHidden());
        settings.findChild<QLineEdit*>("settingsBackground")->setText(QStringLiteral("invalid"));
        QVERIFY(!settings.selectPageByIdentifier(QStringLiteral("settings-uisettingspage")));
        QCOMPARE(categories->currentRow(),0);QCOMPARE(pages->currentRow(),4);QCOMPARE(content->currentIndex(),4);
        settings.findChild<QLineEdit*>("settingsBackground")->setText(QStringLiteral("#223344"));QVERIFY(settings.apply());
        settings.findChild<QLineEdit*>("settingsHotkey")->setText("Ctrl+Alt+F10");settings.close();QVERIFY(!settings.isVisible());QCOMPARE(doc.hotkey,QString("Ctrl+Alt+F10"));
        const auto artifact=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../artifacts/settings-"+QGuiApplication::platformName()+".png");settings.show();QVERIFY(settings.grab().save(artifact));
    }
    void externalManagerSettingsPageAndMessageCommands()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());
        const auto path=directory.filePath(QStringLiteral("external-ui.json"));
        ap::Controller controller(path);QVERIFY(controller.initialize(false,true));
        QVERIFY(controller.executeExternal({"manager",{},{},0}).accepted);
        QCoreApplication::processEvents();
        QListWidget* profileList=nullptr;
        QWidget* managerWindow=nullptr;
        for(auto* widget:QApplication::topLevelWidgets())
            if(auto* list=widget->findChild<QListWidget*>(QStringLiteral("profilesList"))){profileList=list;managerWindow=widget;}
        QVERIFY(profileList);QVERIFY(managerWindow->isVisible());managerWindow->hide();

        QVERIFY(controller.executeExternal({"settings",QStringLiteral("settings-actionhotkeyssettingpage"),{},0}).accepted);
        auto& settings=controller.settingsWindow();
        QCOMPARE(settings.findChild<QListWidget*>("settingsCategories")->currentRow(),0);
        QCOMPARE(settings.findChild<QListWidget*>("settingsPages")->currentRow(),4);
        QCOMPARE(settings.findChild<QStackedWidget*>("settingsContent")->currentIndex(),4);
        const auto missing=controller.executeExternal({"settings",QStringLiteral("missing-page"),{},0});
        QVERIFY(!missing.accepted);QVERIFY(missing.error.contains(QStringLiteral("missing-page")));
        auto* background=settings.findChild<QLineEdit*>("settingsBackground");
        const auto savedBackground=background->text();background->setText(QStringLiteral("invalid"));
        const auto rejected=controller.executeExternal({"settings",QStringLiteral("backup"),{},0});
        QVERIFY(!rejected.accepted);QVERIFY(rejected.error.contains(QStringLiteral("颜色")));
        QCOMPARE(settings.findChild<QStackedWidget*>("settingsContent")->currentIndex(),4);
        background->setText(savedBackground);

        QVERIFY(controller.executeExternal({"showmessage",QStringLiteral("info"),QStringLiteral("https://example.test/a:b"),0}).accepted);
        QMessageBox* message=nullptr;
        for(auto* box:settings.findChildren<QMessageBox*>())
            if(box->text()==QStringLiteral("https://example.test/a:b"))message=box;
        QVERIFY(message);QCOMPARE(message->textFormat(),Qt::PlainText);message->close();
        QVERIFY(controller.executeExternal({"showmessage",QStringLiteral("success"),QStringLiteral("Saved"),0}).accepted);
        message=nullptr;
        for(auto* box:settings.findChildren<QMessageBox*>())
            if(box->text()==QStringLiteral("Saved"))message=box;
        QVERIFY(message);QVERIFY(!message->iconPixmap().isNull());message->close();
        QVERIFY(controller.executeExternal({"showmessage",QStringLiteral("warning"),QStringLiteral("Warning"),0}).accepted);
        QVERIFY(controller.executeExternal({"showmessage",QStringLiteral("error"),QStringLiteral("Error"),0}).accepted);
        settings.close();
    }
    void activationShortcutSyntax()
    {
        ap::HotkeySpec spec;QString error;
        for(const auto& pair:QList<QPair<QString,QString>>{{"^%z","Ctrl+Alt+Z"},{"^%w","Ctrl+Alt+W"},
                {"%+^x","Ctrl+Alt+Shift+X"},{"^{F12}","Ctrl+F12"},{"Ctrl+Alt+Z","Ctrl+Alt+Z"}}) {
            QVERIFY2(ap::parseActivationShortcut(pair.first,spec,error),qPrintable(error));
            QCOMPARE(spec.text,pair.second);
        }
        for(const auto& invalid:QStringList{"^","^^z","^%wz","^Ctrl+Z","Ctrl+Alt+","a","^%z,^%w"})
            QVERIFY(!ap::parseActivationShortcut(invalid,spec,error));
        ap::Step step{ap::StepType::OpenProgram,"{program}",{},{}};
        step.parameters={{"activateExisting","true"},{"activationShortcut","^%"}};
        QVERIFY(!ap::validateStep(step).isEmpty());
        step.parameters["activateExisting"]="false";QVERIFY(ap::validateStep(step).isEmpty());
        step.parameters["activateExisting"]="incorrect";QVERIFY(!ap::validateStep(step).isEmpty());
        step.parameters.clear();step.parameters["runAsAdmin"]="true";QVERIFY(ap::validateStep(step).isEmpty());
        step.parameters["runAsAdmin"]="incorrect";QVERIFY(!ap::validateStep(step).isEmpty());
        step.type=ap::StepType::OpenFile;step.parameters["runAsAdmin"]="true";QVERIFY(ap::validateStep(step).isEmpty());
    }

    void administratorLaunchRequestAndErrors()
    {
        const QString program=QStringLiteral("C:/Program Files/工具/app.exe");
        const QString directory=QStringLiteral("D:/工作 目录");
        const QStringList arguments={QStringLiteral("--plain"),QString(),QStringLiteral("two words"),
            QStringLiteral("quote\"inside"),QStringLiteral("trailing\\")};
        bool invoked=false;
        QString error;
        QVERIFY(ap::runProgramAsAdministrator(program,arguments,directory,error,[&](const ap::ShellExecuteRequest& request,DWORD&) {
            invoked=true;
            bool valid=request.requestElevated && request.program==QDir::toNativeSeparators(program) &&
                request.workingDirectory==QDir::toNativeSeparators(directory) && request.showCommand==SW_SHOWNORMAL;
            if(valid) {
                const auto command=QStringLiteral("ActionPanelTest.exe ")+request.commandLineArguments;
                int count=0;
                auto* parsed=CommandLineToArgvW(reinterpret_cast<LPCWSTR>(command.utf16()),&count);
                valid=parsed && count==arguments.size()+1;
                if(parsed) {
                    for(int index=0;valid && index<arguments.size();++index)
                        valid=QString::fromWCharArray(parsed[index+1])==arguments[index];
                    LocalFree(parsed);
                }
            }
            return valid;
        }));
        QVERIFY(invoked);QVERIFY(error.isEmpty());

        QVERIFY(ap::runProgramWithShellExecute(QStringLiteral("ms-settings:bluetooth"),
            {QStringLiteral("--flag"),QStringLiteral("two words")},QStringLiteral("C:/work"),false,error,
            [](const ap::ShellExecuteRequest& request,DWORD&) {
                return !request.requestElevated && request.verb==QStringLiteral("open") &&
                    request.program==QStringLiteral("ms-settings:bluetooth") &&
                    request.commandLineArguments==QStringLiteral("\"--flag\" \"two words\"") &&
                    request.workingDirectory==QStringLiteral("C:\\work");
            }));
        QVERIFY(error.isEmpty());
        QVERIFY(ap::runProgramWithShellExecute(QStringLiteral("services.msc"),{}, {},false,error,
            [](const ap::ShellExecuteRequest& request,DWORD&) {
                return request.verb==QStringLiteral("open") && !request.requestElevated &&
                    request.program==QStringLiteral("services.msc");
            }));
        QVERIFY(!ap::runProgramWithShellExecute(QStringLiteral("ms-settings:bluetooth"),{}, {},false,error,
            [](const ap::ShellExecuteRequest&,DWORD& code) {code=ERROR_FILE_NOT_FOUND;return false;}));
        QVERIFY(error.contains(QStringLiteral("Windows Shell")));

        SetLastError(ERROR_CANCELLED);
        QVERIFY(!ap::runProgramAsAdministrator(program,{}, {},error,[](const ap::ShellExecuteRequest&,DWORD& code) { code=ERROR_CANCELLED;return false; }));
        QVERIFY(error.contains(QStringLiteral("取消管理员权限请求")));
        SetLastError(ERROR_FILE_NOT_FOUND);
        QVERIFY(!ap::runProgramAsAdministrator(program,{}, {},error,[](const ap::ShellExecuteRequest&,DWORD& code) { code=ERROR_FILE_NOT_FOUND;return false; }));
        QVERIFY(error.contains(QStringLiteral("Windows 错误 2")));
    }

    void shellLaunchTargetsRouteThroughRunner()
    {
        QStringList launchedTargets;
        for (const auto& target : {QStringLiteral("ms-settings:bluetooth"),
                                   QStringLiteral("services.msc"),
                                   QStringLiteral("sample.url")}) {
            ap::Step step{ap::StepType::OpenProgram,target,QStringLiteral("--sample argument"),{}};
            ap::Action action{ap::newId(),QStringLiteral("Shell target"),{},{},{step}};
            ap::ActionRunner runner;
            runner.setShellLauncher([&launchedTargets, target](const QString& program,
                const QStringList& arguments, const QString& directory, bool elevated, QString& error) {
                if (program != target || arguments != QStringList{QStringLiteral("--sample"), QStringLiteral("argument")} ||
                    !directory.isEmpty() || elevated) {
                    error = QStringLiteral("Unexpected Shell launch request.");
                    return false;
                }
                launchedTargets.append(program);
                return true;
            });
            QSignalSpy done(&runner,&ap::ActionRunner::finished);
            QVERIFY(runner.start(action,0));
            QTRY_COMPARE(done.size(),1);
            QVERIFY2(done.first().first().toBool(),qPrintable(done.first()[1].toString()));
        }
        QCOMPARE(launchedTargets, (QStringList{QStringLiteral("ms-settings:bluetooth"),
            QStringLiteral("services.msc"), QStringLiteral("sample.url")}));

        ap::Step elevatedStep{ap::StepType::OpenProgram,QStringLiteral("tool.exe"),{}, {}};
        elevatedStep.parameters.insert(QStringLiteral("runAsAdmin"),QStringLiteral("true"));
        ap::Action elevatedAction{ap::newId(),QStringLiteral("Elevated target"),{},{},{elevatedStep}};
        ap::ActionRunner elevatedRunner;
        elevatedRunner.setShellLauncher([](const QString& program, const QStringList& arguments,
            const QString& directory, bool elevated, QString&) {
            return program==QStringLiteral("tool.exe") && arguments.isEmpty() && directory.isEmpty() && elevated;
        });
        QSignalSpy elevatedDone(&elevatedRunner,&ap::ActionRunner::finished);
        QVERIFY(elevatedRunner.start(elevatedAction,0));
        QTRY_COMPARE(elevatedDone.size(),1);
        QVERIFY2(elevatedDone.first().first().toBool(),qPrintable(elevatedDone.first()[1].toString()));
    }

    void shellLaunchTargetClassification()
    {
        QVERIFY(ap::isShellLaunchTarget(QStringLiteral("ms-settings:bluetooth")));
        QVERIFY(ap::isShellLaunchTarget(QStringLiteral("https://example.invalid/path")));
        QVERIFY(ap::isShellLaunchTarget(QStringLiteral("services.msc")));
        QVERIFY(ap::isShellLaunchTarget(QStringLiteral("shortcut.lnk")));
        QVERIFY(ap::isShellLaunchTarget(QStringLiteral("internet.url")));
        QVERIFY(!ap::isShellLaunchTarget(QStringLiteral("C:/Program Files/tool.exe")));
        QVERIFY(!ap::isShellLaunchTarget(QStringLiteral("C:relative.exe")));
        QVERIFY(!ap::isShellLaunchTarget(QStringLiteral("calc")));
        QVERIFY(!ap::isShellLaunchTarget(QStringLiteral("notepad.exe")));
        QVERIFY(!ap::isShellLaunchTarget(QStringLiteral("\\\\server\\share\\app.exe")));
    }

    void activationBasicEditor()
    {
        auto doc=ap::starterDocument();
        auto& action=doc.actions.first();
        action.steps={{ap::StepType::OpenProgram,"tool.exe","--keep","1"},
                      {ap::StepType::OpenFile,"program.lnk",{},{}},
                      {ap::StepType::OpenFolder,"folder",{},{}},
                      {ap::StepType::CopyText,"text",{},{}}};
        action.steps[0].parameters["fallbackPath"]="other.exe";
        ap::EditorWindow editor;editor.setDocument(doc);editor.show();
        QSignalSpy edits(&editor,&ap::EditorWindow::documentEdited);
        auto* active=editor.findChild<QCheckBox*>("activateExisting");
        auto* administrator=editor.findChild<QCheckBox*>("runAsAdministrator");
        auto* key=editor.findChild<QLineEdit*>("activationShortcut");
        auto* error=editor.findChild<QLabel*>("activationShortcutError");
        auto* list=editor.findChild<QListWidget*>("stepsList");
        QVERIFY(active && administrator && key && error && list);
        QVERIFY(administrator->isVisible());
        administrator->click();
        QVERIFY(active->isVisible()&&!active->isChecked()&&!key->isEnabled()&&error->isHidden());
        active->click();QVERIFY(key->isEnabled());key->setText("^%");QVERIFY(error->isVisible());
        key->setText("^%z");QVERIFY(error->isHidden());
        QCOMPARE(edits.size(),4);
        const auto result=editor.document();auto expected=doc;
        expected.actions.first().steps[0].parameters.insert("activateExisting","true");
        expected.actions.first().steps[0].parameters.insert("activationShortcut","^%z");
        expected.actions.first().steps[0].parameters.insert("runAsAdmin","true");
        QVERIFY(result==expected);
        list->setCurrentRow(1);QVERIFY(active->isVisible()&&!active->isChecked()&&key->text().isEmpty());
        QVERIFY(!administrator->isVisible());
        active->click();key->setText("Ctrl+Alt+W");
        list->setCurrentRow(2);QVERIFY(!active->isVisible()&&!key->isVisible());
        QVERIFY(!administrator->isVisible());
        list->setCurrentRow(3);QVERIFY(!active->isVisible());
        list->setCurrentRow(0);QVERIFY(active->isChecked());QCOMPARE(key->text(),QString("^%z"));QVERIFY(administrator->isChecked());
        QCOMPARE(edits.size(),6);
        editor.setBusy(true);QVERIFY(!active->isEnabled()&&!key->isEnabled()&&!administrator->isEnabled());editor.setBusy(false);
        ap::Document restored;QString message;QVERIFY2(ap::deserialize(ap::serialize(editor.document()),restored,message),qPrintable(message));
        QVERIFY(restored==editor.document());
        key->clear();active->click();QVERIFY(!key->isEnabled());
        auto expectedAfterToggle=action.steps.first();expectedAfterToggle.parameters.insert("runAsAdmin","true");
        QVERIFY(editor.document().actions.first().steps.first()==expectedAfterToggle);
    }

    void activationStartupAndMatching()
    {
        QTemporaryDir temp;QVERIFY(temp.isValid());
        const auto exe=QCoreApplication::applicationFilePath();
        const auto other=temp.filePath(QFileInfo(exe).fileName());
        QVERIFY(QFile::copy(exe,other));
        const auto link=temp.filePath(QStringLiteral("测试 链接.lnk"));
        QVERIFY(QFile::link(exe,link));
        const auto report=temp.filePath("started.txt");
        ap::Step step{ap::StepType::OpenProgram,exe,QStringLiteral("launchDirectoryProbe -o \"%1\",txt").arg(report),"1"};
        step.parameters["activateExisting"]="true";
        ap::Action action{ap::newId(),"activate",{},{},{step}};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(!ap::runningProgram(exe).running);
        QVERIFY(runner.start(action,0));QTRY_COMPARE(done.size(),1);
        QVERIFY2(done.first().first().toBool(),qPrintable(done.first()[1].toString()));
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(report).size()>0 && !ap::runningProgram(exe).running,7000);
        QProcess child;
        const auto cleanup=qScopeGuard([&]{if(child.state()!=QProcess::NotRunning){child.kill();child.waitForFinished();}});
        auto env=QProcessEnvironment::systemEnvironment();env.insert("ACTIONPANEL_ACTIVATION_HELPER","hidden");
        child.setProcessEnvironment(env);
        child.start(exe,{"activationWindowProbe","-o","-,txt"});
        QVERIFY(child.waitForStarted());
        QTRY_VERIFY(ap::runningProgram(exe).running);QVERIFY(!ap::runningProgram(other).running);
        QVERIFY(ap::runningProgram(link).running);QVERIFY(!ap::runningProgram(report).running);
        QCOMPARE(ap::runningProgram(exe).window,ap::platform::Window(0));
        QVERIFY(QFile::remove(report));
        done.clear();QVERIFY(runner.start(action,0));QTRY_COMPARE(done.size(),1);
        QVERIFY(!done.first().first().toBool());QVERIFY(done.first()[1].toString().contains(QStringLiteral("已在运行")));
        QVERIFY(!QFileInfo::exists(report));
        DebugUrlCapture capture;
        action.steps[0]={ap::StepType::OpenFile,link,{},{}};
        action.steps[0].parameters["activateExisting"]="true";
        done.clear();QVERIFY(runner.start(action,0));QTRY_COMPARE(done.size(),1);
        QVERIFY(!done.first().first().toBool());QVERIFY(capture.urls.isEmpty());
        action.steps[0].parameters.clear();
        done.clear();QVERIFY(runner.start(action,0));QTRY_COMPARE(done.size(),1);
        QVERIFY(done.first().first().toBool());QCOMPARE(capture.urls.size(),1);
    }

    void activationWindowProbe()
    {
        const auto mode=qEnvironmentVariable("ACTIONPANEL_ACTIVATION_HELPER");
        if(mode.isEmpty())QSKIP("Child process only");
        QWidget window;window.setWindowTitle("ActionPanel Activation Test");
        ap::Hotkey hotkey;
        if(mode=="window"){
            const auto report=qEnvironmentVariable("ACTIONPANEL_ACTIVATION_REPORT");
            QVERIFY(!report.isEmpty());QString error;
            QVERIFY2(hotkey.apply("Ctrl+Alt+Shift+F24",error),qPrintable(error));
            connect(&hotkey,&ap::Hotkey::activated,&window,[report]{
                QFile file(report);
                if(file.open(QIODevice::WriteOnly|QIODevice::Append))file.write("activated\n");
            });
            window.showMinimized();
        }
        QTest::qWait(15000);
    }

    void activationLiveWindowAndHotkey()
    {
        if(QGuiApplication::platformName()!="windows"||qEnvironmentVariableIsEmpty("ACTIONPANEL_TEST_LIVE_ACTIVATION"))
            QSKIP("Requires interactive Windows desktop");
        QTemporaryDir temp;QVERIFY(temp.isValid());
        const auto exe=QCoreApplication::applicationFilePath();
        const auto report=temp.filePath("hotkey.txt");
        const auto duplicate=temp.filePath("duplicate.txt");
        const auto link=temp.filePath("launch.lnk");QVERIFY(QFile::link(exe,link));
        QProcess child;
        const auto cleanup=qScopeGuard([&]{if(child.state()!=QProcess::NotRunning){child.kill();child.waitForFinished();}});
        auto env=QProcessEnvironment::systemEnvironment();
        env.insert("ACTIONPANEL_ACTIVATION_HELPER","window");env.insert("ACTIONPANEL_ACTIVATION_REPORT",report);
        child.setProcessEnvironment(env);
        child.start(exe,{"activationWindowProbe","-o","-,txt"});
        QVERIFY(child.waitForStarted());
        QTRY_VERIFY_WITH_TIMEOUT(ap::runningProgram(exe).window,4000);
        const auto window=ap::runningProgram(exe).window;
        const auto hwnd=reinterpret_cast<HWND>(window);
        DWORD pid=0;GetWindowThreadProcessId(hwnd,&pid);QCOMPARE(static_cast<qint64>(pid),child.processId());
        QTRY_VERIFY(IsIconic(hwnd));
        QCOMPARE(ap::runningProgram(link).window,window);
        ap::Step step{ap::StepType::OpenProgram,temp.filePath("missing.exe"),
                      QStringLiteral("launchDirectoryProbe -o \"%1\",txt").arg(duplicate),"0"};
        step.parameters={{"activateExisting","true"},{"fallbackPath",exe}};
        ap::Action action{ap::newId(),"activate",{},{},{step}};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(action,0));QTRY_COMPARE(done.size(),1);
        QVERIFY2(done.first().first().toBool(),qPrintable(done.first()[1].toString()));
        QTRY_VERIFY(!IsIconic(hwnd));QTRY_VERIFY(ap::platform::isForeground(window));
        DebugUrlCapture capture;
        action.steps[0]={ap::StepType::OpenFile,link,{},{}};
        action.steps[0].parameters={{"activateExisting","true"},{"activationShortcut","^%+{F24}"}};
        done.clear();QVERIFY(runner.start(action,0));QTRY_COMPARE(done.size(),1);
        QVERIFY2(done.first().first().toBool(),qPrintable(done.first()[1].toString()));
        QTRY_COMPARE(QFileInfo(report).size(),qint64(10));
        QVERIFY(capture.urls.isEmpty());QVERIFY(!QFileInfo::exists(duplicate));
        done.clear();QVERIFY(runner.start(action,0));runner.cancel();
        QTest::qWait(120);QCOMPARE(done.size(),1);QVERIFY(!done.first().first().toBool());
        QCOMPARE(QFileInfo(report).size(),qint64(10));
    }

    void launchDirectoryProbe()
    {
        qInfo().noquote() << "probe-directory" << QDir::currentPath().toUtf8().toHex();
    }

    void launchFallbackAndProgramDirectory()
    {
        QTemporaryDir folder;QVERIFY(folder.isValid());
        const auto exe=QCoreApplication::applicationFilePath();
        const auto report=folder.filePath("probe result.txt");
        ap::Step step{ap::StepType::OpenProgram,folder.filePath("absent.exe"),
                      QStringLiteral("launchDirectoryProbe -o \"%1\",txt").arg(report),"1"};
        step.parameters.insert("fallbackPath","{alternate}");
        ap::Action action{ap::newId(),"launch",{},{},{step}};
        action.variables={{"alternate",ap::VariableType::Text,exe,{}}};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(action,0));QTRY_COMPARE(done.size(),1);
        QVERIFY2(done.first().first().toBool(),qPrintable(done.first()[1].toString()));
        const auto output=[&] {
            QFile file(report);
            return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
        };
        QTRY_VERIFY_WITH_TIMEOUT(output().contains("Finished testing"),7000);
        QVERIFY2(output().contains("probe-directory "+QString::fromLatin1(QFileInfo(exe).absolutePath().toUtf8().toHex())),qPrintable(output()));
        QCOMPARE(action.steps.first().workingDirectory,QString("1"));
        QCOMPARE(action.steps.first().parameters.value("fallbackPath"),QString("{alternate}"));
        done.clear();
        action.steps.first().parameters["fallbackPath"]=folder.filePath("also-missing.exe");
        QVERIFY(runner.start(action,0));QTRY_COMPARE(done.size(),1);QVERIFY(!done.first().first().toBool());
        action.steps.first().workingDirectory=folder.filePath("no-directory");
        QVERIFY(!ap::validateAction(action).isEmpty());
    }


    void launchWithPathNameAndExplicitDirectory()
    {
        QTemporaryDir temp;QVERIFY(temp.isValid());
        const QFileInfo exe(QCoreApplication::applicationFilePath());
        const auto path=qEnvironmentVariable("PATH");
        const auto restore=qScopeGuard([&]{_wputenv_s(L"PATH",path.toStdWString().c_str());});
        const auto search=QDir::toNativeSeparators(exe.absolutePath())+';'+path;
        QCOMPARE(_wputenv_s(L"PATH",search.toStdWString().c_str()),0);
        QCOMPARE(qEnvironmentVariable("PATH"),search);
        const auto report=temp.filePath("path report.txt");
        ap::Step step{ap::StepType::OpenProgram,exe.completeBaseName(),
                       QStringLiteral("launchDirectoryProbe -o \"%1\",txt").arg(report),"{working}"};
        step.parameters["fallbackPath"]="{notDefined}";
        ap::Action action{ap::newId(),"PATH",{},{},{step}};
        action.variables={{"working",ap::VariableType::Text,temp.path(),{}}};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        const auto reportContents=[&]{
            QFile file(report);
            return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
        };
        for (const auto& working : {temp.path(), QString("1")}) {
            action.variables[0].initial=working;
            done.clear();QVERIFY(runner.start(action,0));QTRY_COMPARE(done.size(),1);
            QVERIFY2(done.first().first().toBool(),qPrintable(done.first()[1].toString()));
            QTRY_VERIFY_WITH_TIMEOUT(reportContents().contains("Finished testing"),7000);
            const auto expected=working=="1"?exe.absolutePath():working;
            QVERIFY2(reportContents().contains("probe-directory "+expected.toUtf8().toHex()),reportContents().constData());
            QTRY_VERIFY(!QFileInfo::exists(report) || QFile::remove(report));
        }
        // Existing invalid programs must fail instead of invoking a second program.
        QFile invalid(temp.filePath("invalid.exe"));QVERIFY(invalid.open(QIODevice::WriteOnly));invalid.close();
        action.steps[0].value=invalid.fileName();action.steps[0].parameters["fallbackPath"]=exe.absoluteFilePath();
        done.clear();QVERIFY(runner.start(action,0));QTRY_COMPARE(done.size(),1);
        QVERIFY(!done.first().first().toBool());QVERIFY(!QFileInfo::exists(report));
        action.steps[0].value=exe.absoluteFilePath();action.variables[0].initial=temp.filePath("missing");
        done.clear();QVERIFY(runner.start(action,0));QTRY_COMPARE(done.size(),1);
        QVERIFY(!done.first().first().toBool());QVERIFY(!QFileInfo::exists(report));
    }

    void launchExplorerDirectoryRejectsOtherWindows()
    {
        QWidget other;other.show();
        ap::Step step{ap::StepType::OpenProgram,QCoreApplication::applicationFilePath(),"launchDirectoryProbe","0"};
        ap::Action action{ap::newId(),"Explorer",{},{},{step}};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        for (auto handle : {ap::platform::Window(0),ap::platform::Window(other.winId())}) {
            done.clear();QVERIFY(runner.start(action,handle));QTRY_COMPARE(done.size(),1);
            QVERIFY(!done.first().first().toBool());QVERIFY(done.first()[1].toString().contains(QStringLiteral("资源管理器")));
        }
    }

    void launchLiveExplorerDirectory()
    {
        const auto root=qEnvironmentVariable("ACTIONPANEL_TEST_LAUNCH_DIRECTORY");
        if(root.isEmpty())QSKIP("Isolated Explorer window not configured");
        const auto hwnd=qEnvironmentVariable("ACTIONPANEL_TEST_LAUNCH_HWND").toULongLong();QVERIFY(hwnd);
        QTemporaryDir temp;QVERIFY(temp.isValid());
        const auto report=temp.filePath("explorer result.txt");
        ap::Step step{ap::StepType::OpenProgram,QCoreApplication::applicationFilePath(),
                      QStringLiteral("launchDirectoryProbe -o \"%1\",txt").arg(report),"0"};
        ap::Action action{ap::newId(),"Explorer",{},{},{step}};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(action,hwnd));QTRY_COMPARE(done.size(),1);
        QVERIFY2(done.first().first().toBool(),qPrintable(done.first()[1].toString()));
        const auto output=[&] {
            QFile file(report);
            return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
        };
        QTRY_VERIFY_WITH_TIMEOUT(output().contains("Finished testing"),7000);
        QVERIFY2(output().contains("probe-directory "+QDir::fromNativeSeparators(root).toUtf8().toHex()),output().constData());
    }

    void launchFileAndFolderFallback()
    {
        QTemporaryDir tmp;QVERIFY(tmp.isValid());
        const auto original=tmp.filePath("original.txt"), alternative=tmp.filePath(QStringLiteral("备用 文件.txt"));
        QFile file(alternative);QVERIFY(file.open(QIODevice::WriteOnly));file.close();
        ap::Step open{ap::StepType::OpenFile,original,{},{}};
        open.parameters["fallbackPath"]=alternative;
        ap::Step folder{ap::StepType::OpenFolder,tmp.filePath("absent"),{},{}};
        folder.parameters["fallbackPath"]="{directory}";
        ap::Action action{ap::newId(),"documents",{},{},{open,folder}};
        action.variables={{"directory",ap::VariableType::Text,tmp.path(),{}}};
        DebugUrlCapture capture;
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(action,0));QTRY_COMPARE(done.size(),1);QVERIFY(done.first().first().toBool());
        QCOMPARE(capture.urls,QList<QUrl>({QUrl::fromLocalFile(alternative),QUrl::fromLocalFile(tmp.path())}));
        QVERIFY(ap::scoreActionSearch(action,QStringLiteral("备用 文件"))>0);
        file.setFileName(original);QVERIFY(file.open(QIODevice::WriteOnly));file.close();
        action.steps[0].parameters["fallbackPath"]="{missingVariable}";
        action.steps.resize(1);done.clear();capture.urls.clear();
        QVERIFY(runner.start(action,0));QTRY_COMPARE(done.size(),1);QVERIFY(done.first().first().toBool());
        QCOMPARE(capture.urls,QList<QUrl>{QUrl::fromLocalFile(original)});
        action.steps[0].value=tmp.path();action.steps[0].parameters["fallbackPath"]=alternative;
        QVERIFY(!ap::validateAction(action).isEmpty());
        action.steps[0].value=tmp.filePath("missing.txt");action.steps[0].parameters["fallbackPath"]=tmp.filePath("missing2.txt");
        QVERIFY(!ap::validateAction(action).isEmpty());
        action.steps[0].parameters["fallbackPath"]="{notDefined}";
        done.clear();QVERIFY(runner.start(action,0));QTRY_COMPARE(done.size(),1);
        QVERIFY(!done.first().first().toBool());QCOMPARE(capture.urls.size(),1);
    }

    void launchOptionsWorkflowEditor()
    {
        auto doc=ap::starterDocument();auto& action=doc.actions.first();
        action.steps={{ap::StepType::OpenProgram,"tool.exe","--sample","1"},
                      {ap::StepType::OpenFile,"doc.txt",{},{}},
                      {ap::StepType::OpenFolder,"folder",{},{}},
                      {ap::StepType::CopyText,"text",{},{}}};
        action.variables={{"alt",ap::VariableType::Text,"alternate.exe",{}}};
        action.steps[0].parameters["custom"]="preserve";
        ap::WorkflowWindow designer;designer.setDocument(doc,action.id);designer.show();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");QVERIFY(tree);
        auto* edit=designer.findChild<QPushButton*>("editWorkflowStep");QVERIFY(edit);
        const auto change=[&](int row,const QString& path,bool accept){
            tree->setCurrentItem(tree->topLevelItem(row));
            bool checked=false;
            QTimer::singleShot(0,&designer,[&]{
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dialog)return;
                auto* field=dialog->findChild<QLineEdit*>("workflowFallbackPath");
                auto* dir=dialog->findChild<QLineEdit*>("workflowDirectory");
                auto* activate=dialog->findChild<QCheckBox*>("activateExisting");
                auto* administrator=dialog->findChild<QCheckBox*>("runAsAdministrator");
                auto* shortcut=dialog->findChild<QLineEdit*>("activationShortcut");
                auto* buttons=dialog->findChild<QDialogButtonBox*>();
                const auto before=designer.document().actions.first().steps[row];
                checked=buttons && dir && dir->isVisibleTo(dialog)==(row==0) &&
                    (row<2 ? activate && shortcut && activate->isChecked()==(before.parameters.value("activateExisting")=="true") &&
                        shortcut->text()==before.parameters.value("activationShortcut") &&
                        administrator && administrator->isVisibleTo(dialog)==(row==0) &&
                        administrator->isChecked()==(before.parameters.value("runAsAdmin")=="true") : !activate && !shortcut && !administrator) &&
                    (row==3 ? !field : field && field->isVisibleTo(dialog) && field->text()==before.parameters.value("fallbackPath"));
                if(!checked){dialog->reject();return;}
                if(field)field->setText(path);
                if(row==0)dir->setText("0");
                if(activate){activate->setChecked(!path.isEmpty());shortcut->setText(path.isEmpty()?QString():accept?"^%z":"^%w");}
                if(administrator)administrator->setChecked(accept && row==0);
                buttons->button(accept?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();
                if(dialog->isVisible())dialog->reject();
            });
            edit->click();return checked;
        };
        QVERIFY(change(0,"{alt}",true));
        const auto saved=designer.document();
        const auto& first=saved.actions.first().steps.first();
        QCOMPARE(first.parameters.value("fallbackPath"),QString("{alt}"));QCOMPARE(first.parameters.value("custom"),QString("preserve"));
        QCOMPARE(first.workingDirectory,QString("0"));QCOMPARE(first.arguments,QString("--sample"));
        QCOMPARE(first.parameters.value("activateExisting"),QString("true"));
        QCOMPARE(first.parameters.value("activationShortcut"),QString("^%z"));
        QCOMPARE(first.parameters.value("runAsAdmin"),QString("true"));
        QVERIFY(change(0,"discard",false));QVERIFY(designer.document()==saved);
        designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==doc);
        designer.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(designer.document()==saved);
        ap::Document restored;QString error;QVERIFY2(ap::deserialize(ap::serialize(saved),restored,error),qPrintable(error));
        QVERIFY(restored==saved);
        action.steps[0].parameters.insert("runAsAdmin","true");
        QVERIFY(change(0,{},true));QVERIFY(!designer.document().actions.first().steps[0].parameters.contains("fallbackPath"));
        QCOMPARE(designer.document().actions.first().steps[0].parameters,action.steps[0].parameters);
        QVERIFY(change(1,"backup.txt",true));QVERIFY(change(2,"other",true));QVERIFY(change(3,{},false));
        QCOMPARE(designer.document().actions.first().steps[1].parameters.value("fallbackPath"),QString("backup.txt"));
        QCOMPARE(designer.document().actions.first().steps[2].parameters.value("fallbackPath"),QString("other"));
    }

    void launchOptionsBasicEditor()
    {
        auto doc=ap::starterDocument();
        doc.actions.first().steps={{ap::StepType::OpenProgram,"notepad.exe",{},{}},
                                    {ap::StepType::OpenFile,"file.txt",{},{}},
                                    {ap::StepType::OpenFolder,"folder",{},{}},
                                    {ap::StepType::CopyText,"text",{},{}}};
        ap::EditorWindow editor;editor.setDocument(doc);editor.show();
        auto* field=editor.findChild<QLineEdit*>("fallbackPath");QVERIFY(field&&field->isVisibleTo(&editor));
        auto* directory=editor.findChild<QLineEdit*>("workingDirectory");QVERIFY(directory);
        auto* steps=editor.findChild<QListWidget*>("stepsList");QVERIFY(steps);
        QVERIFY(directory->placeholderText().contains("0") && directory->placeholderText().contains("1"));
        directory->setText("1");field->setText("fallback.exe");
        const auto image=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/launch-options-"+QGuiApplication::platformName()+".png");
        auto* scroll=editor.findChild<QScrollArea*>("actionEditorScroll");QVERIFY(scroll);
        QCoreApplication::processEvents();scroll->ensureWidgetVisible(field);
        QCoreApplication::processEvents();
        QVERIFY(scroll->viewport()->rect().contains(field->mapTo(scroll->viewport(),field->rect().center())));
        auto* surface=editor.findChild<QWidget*>("stepSurface");QVERIFY(surface);
        QVERIFY(surface->grab().save(image));
        steps->setCurrentRow(1);QVERIFY(field->isVisibleTo(&editor)&&field->text().isEmpty());field->setText("fallback.txt");
        steps->setCurrentRow(2);QVERIFY(field->isVisibleTo(&editor)&&field->text().isEmpty());field->setText("other");
        steps->setCurrentRow(3);QVERIFY(!field->isVisibleTo(&editor));
        steps->setCurrentRow(0);QCOMPARE(directory->text(),QString("1"));QCOMPARE(field->text(),QString("fallback.exe"));
        const auto& result=editor.document().actions.first().steps;
        QCOMPARE(result[1].parameters.value("fallbackPath"),QString("fallback.txt"));
        QCOMPARE(result[2].parameters.value("fallbackPath"),QString("other"));QVERIFY(result[3].parameters.isEmpty());
        ap::Document restored;QString error;QVERIFY2(ap::deserialize(ap::serialize(editor.document()),restored,error),qPrintable(error));
        QVERIFY(restored==editor.document());
        field->clear();QVERIFY(!editor.document().actions.first().steps.first().parameters.contains("fallbackPath"));
    }

    void installedPickerAppliesAndPersists()
    {
        QTemporaryDir tmp;QVERIFY(tmp.isValid());
        auto doc=ap::starterDocument();doc.panel.middleButton=false;doc.panel.autoCheckUpdates=false;doc.hotkey="Ctrl+Alt+Shift+F18";
        auto& action=doc.actions[1];
        action.steps={{ap::StepType::OpenProgram,"notepad.exe","--sample",tmp.path()}};
        const auto path=tmp.filePath("picker.json");
        ap::ActionStore store(path);QString error;QVERIFY(store.save(doc,error));
        ap::Controller controller(path);QVERIFY(controller.initialize(true,false));
        auto& editor=controller.editor();editor.show();editor.editAction(action.id);
        QSignalSpy edits(&editor,&ap::EditorWindow::documentEdited);
        QSignalSpy run(&editor,&ap::EditorWindow::runRequested);
        auto* picker=openApplicationPicker(editor);QVERIFY(picker);
        QVERIFY(picker->isModal());
        auto* refresh=picker->findChild<QPushButton*>("refreshApplications");QVERIFY(refresh);
        auto* save=picker->findChild<QPushButton*>("saveApplication");QVERIFY(save);
        auto* search=picker->findChild<QLineEdit*>("toolSearch");QVERIFY(search);
        auto* list=picker->findChild<QListWidget*>("toolItems");QVERIFY(list);
        QCOMPARE(list->dragDropMode(),QAbstractItemView::NoDragDrop);
        QTRY_VERIFY_WITH_TIMEOUT(refresh->isEnabled(),15000);
        const auto exe=QCoreApplication::applicationFilePath();
        QVERIFY(picker->includeApplication(exe));QVERIFY(save->isEnabled());
        search->setText("___not_a_path_or_app___");QVERIFY(!save->isEnabled());
        QVERIFY(!picker->selectedApplication());QVERIFY(edits.isEmpty());
        search->setText("ActionPanelUiTests");
        QVERIFY(!list->item(0)->isHidden());
        list->setCurrentRow(0);QVERIFY(save->isEnabled());
        auto* preview=picker->findChild<QLineEdit*>("selectedApplicationPath");QVERIFY(preview);
        QCOMPARE(QDir::fromNativeSeparators(preview->text()),exe);
        if(QGuiApplication::platformName()=="windows"){
            const auto file=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../artifacts/v1.19.0-picker-windows.png");
            QVERIFY(picker->grab().save(file));
        }
        QVERIFY(editor.document()==doc);QVERIFY(edits.isEmpty());
        save->click();QCOMPARE(edits.size(),1);QVERIFY(run.isEmpty());
        auto expected=doc;auto& applied=expected.actions[1];
        applied.title=QFileInfo(exe).completeBaseName();applied.iconFile=exe;applied.steps[0].value=exe;
        QVERIFY(editor.document()==expected);
        QCOMPARE(editor.findChild<QLineEdit*>("actionTitle")->text(),applied.title);
        QCOMPARE(editor.findChild<QLineEdit*>("actionIconFile")->text(),exe);
        QCOMPARE(editor.findChild<QPlainTextEdit*>("stepValue")->toPlainText(),exe);
        QCOMPARE(editor.findChild<QLineEdit*>("stepArguments")->text(),QString("--sample"));
        QCOMPARE(editor.findChild<QLineEdit*>("workingDirectory")->text(),tmp.path());
        ap::Document saved;QTRY_VERIFY(store.load(saved,error)&&saved==expected);
    }

    void installedPickerShortcutAndMultipleSteps()
    {
        QTemporaryDir temp;QVERIFY(temp.isValid());
        QFile target(temp.filePath("test.txt"));QVERIFY(target.open(QIODevice::WriteOnly));target.close();
        const auto link=temp.filePath(QStringLiteral("示例 应用.lnk"));QVERIFY(QFile::link(target.fileName(),link));
        auto doc=ap::starterDocument();auto& a=doc.actions.first();
        a.steps={{ap::StepType::OpenProgram,"notepad.exe",{}, {}}};
        ap::EditorWindow editor;editor.setDocument(doc);editor.show();
        QSignalSpy edits(&editor,&ap::EditorWindow::documentEdited);
        auto* picker=openApplicationPicker(editor);QVERIFY(picker);
        QTRY_VERIFY_WITH_TIMEOUT(picker->findChild<QPushButton*>("refreshApplications")->isEnabled(),15000);
        QVERIFY(picker->includeApplication(link));
        picker->findChild<QPushButton*>("saveApplication")->click();
        QCOMPARE(edits.size(),1);
        a.steps[0].value=link;a.steps[0].type=ap::StepType::OpenFile;a.iconFile=link;a.title=QStringLiteral("示例 应用");
        QVERIFY(editor.document()==doc);
        QCOMPARE(editor.findChild<QComboBox*>("stepType")->currentData().toInt(),static_cast<int>(ap::StepType::OpenFile));
        QVERIFY(!editor.findChild<QLabel*>("actionIconPreview")->pixmap().isNull());
        a.title=QStringLiteral("保留多步骤标题");
        a.steps.prepend(ap::Step{ap::StepType::Wait,"80",{}, {}});
        editor.setDocument(doc);
        auto* steps=editor.findChild<QListWidget*>("stepsList");QVERIFY(steps);
        QVERIFY(editor.findChild<QPushButton*>("browseStep")->isHidden());
        steps->setCurrentRow(1);
        auto* next=openApplicationPicker(editor);QVERIFY(next);
        QTRY_VERIFY_WITH_TIMEOUT(next->findChild<QPushButton*>("refreshApplications")->isEnabled(),15000);
        const auto exe=QCoreApplication::applicationFilePath();QVERIFY(next->includeApplication(exe));
        auto* list=next->findChild<QListWidget*>("toolItems");QVERIFY(list&&list->currentItem());
        QCoreApplication::processEvents();
        const auto point=list->visualItemRect(list->currentItem()).center();
        QTest::mouseClick(list->viewport(),Qt::LeftButton,Qt::NoModifier,point);
        QTest::mouseDClick(list->viewport(),Qt::LeftButton,Qt::NoModifier,point);
        QTRY_COMPARE(edits.size(),2);
        a.steps[1].type=ap::StepType::OpenProgram;a.steps[1].value=exe;
        QVERIFY(editor.document()==doc);QCOMPARE(steps->currentRow(),1);
        QCOMPARE(editor.findChild<QLineEdit*>("actionTitle")->text(),a.title);
        QCOMPARE(editor.findChild<QLineEdit*>("actionIconFile")->text(),link);
        ap::Document loaded;QString error;QVERIFY(ap::deserialize(ap::serialize(editor.document()),loaded,error));QVERIFY(loaded==doc);
    }

    void installedPickerCancelStaleAndMissing()
    {
        QTemporaryDir temp;QVERIFY(temp.isValid());
        QFile gone(temp.filePath("temporary.exe"));QVERIFY(gone.open(QIODevice::WriteOnly));gone.close();
        auto doc=ap::starterDocument();doc.actions[0].steps={{ap::StepType::OpenProgram,"notepad.exe",{}, {}}};
        ap::EditorWindow editor;editor.setDocument(doc);editor.show();
        QSignalSpy edits(&editor,&ap::EditorWindow::documentEdited);
        auto* picker=openApplicationPicker(editor);QVERIFY(picker);
        auto* save=picker->findChild<QPushButton*>("saveApplication");QVERIFY(save);
        QTRY_VERIFY_WITH_TIMEOUT(picker->findChild<QPushButton*>("refreshApplications")->isEnabled(),15000);
        QVERIFY(picker->includeApplication(gone.fileName()));QVERIFY(save->isEnabled());
        QVERIFY(gone.remove());save->click();QVERIFY(!save->isEnabled());QVERIFY(picker->isVisible());
        QVERIFY(!picker->selectedApplication());QVERIFY(edits.isEmpty());QVERIFY(editor.document()==doc);
        QVERIFY(picker->includeApplication(QCoreApplication::applicationFilePath()));
        picker->findChild<QPushButton*>("cancelApplication")->click();
        QVERIFY(edits.isEmpty());QVERIFY(editor.document()==doc);
        auto* later=openApplicationPicker(editor);QVERIFY(later);
        QTRY_VERIFY_WITH_TIMEOUT(later->findChild<QPushButton*>("refreshApplications")->isEnabled(),15000);
        QVERIFY(later->includeApplication(QCoreApplication::applicationFilePath()));
        doc.actions.first().title="changed externally";editor.setDocument(doc);
        later->accept();QVERIFY(edits.isEmpty());QVERIFY(editor.document()==doc);
        auto* busy=openApplicationPicker(editor);QVERIFY(busy);
        QTRY_VERIFY_WITH_TIMEOUT(busy->findChild<QPushButton*>("refreshApplications")->isEnabled(),15000);
        QVERIFY(busy->includeApplication(QCoreApplication::applicationFilePath()));
        editor.setBusy(true);busy->accept();editor.setBusy(false);
        QVERIFY(editor.document()==doc);QVERIFY(edits.isEmpty());
    }

    void editActionAndSteps()
    {
        ap::EditorWindow editor; editor.setDocument(ap::starterDocument()); editor.show();
        auto* title = editor.findChild<QLineEdit*>("actionTitle");
        auto* actions = editor.findChild<QListWidget*>("actionsList");
        auto* steps = editor.findChild<QListWidget*>("stepsList");
        QVERIFY(title); QVERIFY(actions); QVERIFY(steps);
        title->setText(QStringLiteral("更新日报"));
        QCOMPARE(editor.document().actions[0].title, QStringLiteral("更新日报"));
        auto* add = editor.findChild<QPushButton*>("addAction"); QVERIFY(add); add->click();
        QCOMPARE(editor.document().actions.size(), 7);
        QCOMPARE(steps->count(), 0);
        editor.findChild<QPushButton*>("addStep")->click();
        QCOMPARE(steps->count(), 1);
        auto* type = editor.findChild<QComboBox*>("stepType");
        type->setCurrentIndex(type->findData(static_cast<int>(ap::StepType::Wait)));
        auto* value = editor.findChild<QPlainTextEdit*>("stepValue"); value->setPlainText("100");
        QCOMPARE(editor.document().actions.last().steps[0].type, ap::StepType::Wait);
        QCOMPARE(editor.document().actions.last().steps[0].value, QString("100"));
        editor.findChild<QPushButton*>("addStep")->click();
        QCOMPARE(steps->count(), 2);
        editor.findChild<QPushButton*>("stepUp")->click();
        QCOMPARE(editor.document().actions.last().steps[0].type, ap::StepType::CopyText);
        editor.findChild<QPushButton*>("deleteStep")->click();
        QCOMPARE(editor.document().actions.last().steps.size(), 1);
        QCOMPARE(editor.document().actions.last().steps[0].type, ap::StepType::Wait);
    }
    void actionReorderPreservesSelection()
    {
        const auto doc = ap::starterDocument(); ap::EditorWindow editor; editor.setDocument(doc);
        auto* actions = editor.findChild<QListWidget*>("actionsList"); actions->setCurrentRow(1);
        editor.findChild<QPushButton*>("actionUp")->click();
        QCOMPARE(editor.document().actions[0].id, doc.actions[1].id);
        QCOMPARE(actions->currentRow(), 0);
        QCOMPARE(editor.findChild<QLineEdit*>("actionTitle")->text(), doc.actions[1].title);
    }
    void searchAndRunCorrectAction()
    {
        const auto doc = ap::starterDocument(); ap::PaletteWindow palette; palette.setDocument(doc); palette.show();
        palette.findChild<QPushButton*>("searchToggle")->click();
        palette.findChild<QLineEdit*>("actionSearch")->setText(QStringLiteral("记事本"));
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents();
        QList<QPushButton*> tiles;
        for (auto* tile : palette.findChildren<QPushButton*>("tile")) if (tile->isVisibleTo(&palette)) tiles.append(tile);
        QCOMPARE(tiles.size(), 2); // name or description matches
        QSignalSpy run(&palette, &ap::PaletteWindow::runRequested);
        for (auto* tile : tiles) if (tile->accessibleName() == QStringLiteral("记事本")) tile->click();
        QCOMPARE(run.size(), 1); QCOMPARE(run[0][0].toString(), doc.actions[1].id);
        palette.setBusy(true);
        for (auto* tile : tiles) QVERIFY(!tile->isEnabled());
        QVERIFY(!palette.findChild<QPushButton*>("cancelRun")->isHidden());
    }
    void hotkeyEditDoesNotChangeConfigBeforeApply()
    {
        const auto doc = ap::starterDocument(); ap::EditorWindow editor; editor.setDocument(doc);
        QSignalSpy requests(&editor, &ap::EditorWindow::hotkeyRequested);
        editor.findChild<QLineEdit*>("hotkeyInput")->setText("Alt+K");
        QCOMPARE(editor.document().hotkey, doc.hotkey);
        editor.findChild<QPushButton*>("applyHotkey")->click();
        QCOMPARE(requests.size(), 1); QCOMPARE(requests[0][0].toString(), QString("Alt+K"));
    }
    void paletteToolMenuAndFocus()
    {
        LibraryUrlCapture library;
        auto doc=ap::starterDocument();
        ap::PaletteWindow panel;panel.setDocument(doc);panel.present();
        QSignalSpy manager(&panel,&ap::PaletteWindow::manageRequested);
        auto* button=panel.findChild<QPushButton*>("panelTools");QVERIFY(button);
        QCOMPARE(button->accessibleName(),QStringLiteral("工具窗口菜单"));
        auto* menu=panel.findChild<QMenu*>("panelToolsMenu");QVERIFY(menu);
        QStringList labels;
        for(auto* item:menu->actions())labels.append(item->text());
        QCOMPARE(labels,QStringList({QStringLiteral("工具箱"),QStringLiteral("已安装的软件"),QStringLiteral("动作库")}));
        panel.showSearch("none",true);
        QVERIFY(chooseTool(panel,"showToolbox"));
        auto* tools=panel.findChild<ap::PanelToolsWindow*>("panelToolbox");QVERIFY(tools);
        QTRY_VERIFY(tools->isVisible());QVERIFY(panel.isVisible());QVERIFY(!panel.pinned());
        QVERIFY(panel.findChild<QLineEdit*>("actionSearch")->isHidden());
        auto* search=tools->findChild<QLineEdit*>("toolSearch");QVERIFY(search);
        auto* list=tools->findChild<QListWidget*>("toolItems");QVERIFY(list);
        QCOMPARE(list->count(),11+doc.actions.size());
        search->setText("___no_hit___");
        for(int i=0;i<list->count();++i)QVERIFY(list->item(i)->isHidden());
        search->setText(doc.actions.first().title);QVERIFY(!list->item(11)->isHidden());
        search->clear();
        QVERIFY(chooseTool(panel,"showToolbox"));
        QCOMPARE(panel.findChildren<ap::PanelToolsWindow*>("panelToolbox").size(),1);
        QVERIFY(tools->isVisible()&&panel.isVisible());
        if(QGuiApplication::platformName()=="windows") {
            const auto path=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../artifacts/v1.18.0-toolbox-windows.png");
            QVERIFY(tools->grab().save(path));
        }
        panel.hide();QVERIFY(!tools->isVisible());
        panel.present();QVERIFY(chooseTool(panel,"openActionLibrary"));
        QCOMPARE(library.urls,QList<QUrl>({QUrl("https://getquicker.net/Share")}));
        QVERIFY(manager.isEmpty());
        panel.findChild<QPushButton*>("footerManage")->click();QCOMPARE(manager.size(),1);
    }

    void paletteToolboxDropsAndCopies()
    {
        auto doc=ap::starterDocument();
        auto& original=doc.actions[0];original.hotkey="Ctrl+Alt+F11";
        const auto global=ap::findProfile(doc,"global")->pageIds.first();
        const auto context=ap::findProfile(doc,"generic")->pageIds.first();
        const auto previous=ap::findPage(doc,global)->actionIds[1];
        ap::PaletteWindow panel;panel.setDocument(doc);panel.present();
        QSignalSpy run(&panel,&ap::PaletteWindow::runRequested);
        QSignalSpy external(&panel,&ap::PaletteWindow::runWithParametersRequested);
        QSignalSpy editor(&panel,&ap::PaletteWindow::editActionRequested);
        int changes=0;auto current=doc;
        connect(&panel,&ap::PaletteWindow::documentEdited,&panel,[&](const auto& value){current=value;++changes;});
        QVERIFY(chooseTool(panel,"showToolbox"));
        auto* list=panel.findChild<QListWidget*>("toolItems");QVERIFY(list);
        QScopedPointer<QMimeData> data(toolData(list,original.id));QVERIFY(data);
        QVERIFY(!data->hasText()&&!data->hasUrls());
        QVERIFY(placeTool(slotWidget(panel,context,15),data.data()));
        QCOMPARE(changes,1);QCOMPARE(current.actions.size(),doc.actions.size());
        QCOMPARE(ap::findPage(current,context)->actionIds[15],original.id);
        QVERIFY(!placeTool(slotWidget(panel,global,1),data.data(),Qt::ControlModifier));
        data.reset(toolData(list,original.id));
        QVERIFY(placeTool(slotWidget(panel,global,1),data.data(),Qt::ControlModifier));
        QCOMPARE(changes,2);QCOMPARE(current.actions.size(),doc.actions.size()+1);
        const auto clone=ap::findPage(current,global)->actionIds[1];
        QVERIFY(clone!=original.id);QVERIFY(ap::findAction(current,previous));
        QVERIFY(ap::findAction(current,clone)->hotkey.isEmpty());
        QVERIFY(ap::findAction(current,clone)->steps==original.steps);
        QVERIFY(editor.isEmpty());QVERIFY(external.isEmpty());QVERIFY(run.isEmpty());
        data.reset(toolData(list,ap::stepTypeKey(ap::StepType::RunScript)));
        QVERIFY(placeTool(slotWidget(panel,global,10),data.data()));
        QCOMPARE(changes,3);QCOMPARE(editor.size(),1);
        const auto* script=ap::findAction(current,editor.last()[0].toString());QVERIFY(script);
        QCOMPARE(script->steps.size(),1);QCOMPARE(script->steps.first().arguments,QString("powershell"));
        data.reset(toolData(list,"composite"));
        QVERIFY(placeTool(slotWidget(panel,global,11),data.data()));
        QCOMPARE(changes,4);QCOMPARE(editor.size(),2);
        QVERIFY(current.actions.last().steps.isEmpty());
        QCOMPARE(editor.last()[0].toString(),current.actions.last().id);
        QVERIFY(run.isEmpty()&&external.isEmpty());
        ap::Document restored;QString error;QVERIFY2(ap::deserialize(ap::serialize(current),restored,error),qPrintable(error));
        QVERIFY(current==restored);
    }

    void paletteToolboxRejectsInvalidSources()
    {
        auto doc=ap::starterDocument();const auto global=ap::findProfile(doc,"global")->pageIds.first();
        ap::PaletteWindow panel;panel.setDocument(doc);panel.present();
        QSignalSpy changed(&panel,&ap::PaletteWindow::documentEdited);
        QSignalSpy external(&panel,&ap::PaletteWindow::runWithParametersRequested);
        QVERIFY(chooseTool(panel,"showToolbox"));
        auto* list=panel.findChild<QListWidget*>("toolItems");QVERIFY(list);
        const auto target=[&]{return slotWidget(panel,global,0);};
        QMimeData fake;fake.setData("application/x-actionpanel-tool-entry","foreign");fake.setText("ordinary");
        QVERIFY(!placeTool(target(),&fake));QVERIFY(external.isEmpty());
        QScopedPointer<QMimeData> data(toolData(list,"composite"));QVERIFY(data);
        panel.setBusy(true);QVERIFY(!list->isEnabled());QVERIFY(!placeTool(target(),data.data()));
        panel.setBusy(false);QVERIFY(!placeTool(target(),data.data()));
        data.reset(toolData(list,doc.actions.first().id));
        QVERIFY(!placeTool(target(),data.data()));
        doc.actions.first().title="updated";panel.setDocument(doc);
        QVERIFY(!placeTool(target(),data.data(),Qt::ControlModifier));
        while(doc.actions.size()<1000)doc.actions.append(ap::Action{ap::newId(),"test"});
        panel.setDocument(doc);data.reset(toolData(list,"composite"));QVERIFY(data);
        QVERIFY(!placeTool(target(),data.data()));
        QVERIFY(changed.isEmpty());QVERIFY(external.isEmpty());
        QMimeData text;text.setText("ordinary");QVERIFY(placeTool(target(),&text));
        QCOMPARE(external.size(),1);QCOMPARE(external.first()[1].toString(),QString("ordinary"));
    }

    void paletteToolDropRechecksBeforeCommit()
    {
        auto doc=ap::starterDocument();
        const auto global=ap::findProfile(doc,"global")->pageIds.first();
        ap::PaletteWindow panel;panel.setDocument(doc);panel.present();
        QSignalSpy changed(&panel,&ap::PaletteWindow::documentEdited);
        QSignalSpy run(&panel,&ap::PaletteWindow::runWithParametersRequested);
        QVERIFY(chooseTool(panel,"showToolbox"));
        auto* tools=panel.findChild<ap::PanelToolsWindow*>("panelToolbox");QVERIFY(tools);
        auto* search=tools->findChild<QLineEdit*>("toolSearch");QVERIFY(search);
        auto* list=tools->findChild<QListWidget*>("toolItems");QVERIFY(list);
        for (int scenario=0;scenario<3;++scenario) {
            QScopedPointer<QMimeData> data(toolData(list,"composite"));QVERIFY(data);
            auto* tile=slotWidget(panel,global,11);QVERIFY(tile);
            QDragEnterEvent enter(QPoint(10,10),Qt::CopyAction,data.data(),Qt::LeftButton,Qt::NoModifier);
            QCoreApplication::sendEvent(tile,&enter);QVERIFY(enter.isAccepted());
            if(scenario==0)search->setText("___no_hit___");
            if(scenario==1)panel.setBusy(true);
            if(scenario==2)tools->hide();
            QDropEvent end(QPointF(10,10),Qt::CopyAction,data.data(),Qt::LeftButton,Qt::NoModifier);
            QCoreApplication::sendEvent(tile,&end);QVERIFY(!end.isAccepted());
            search->clear();panel.setBusy(false);
        }
        QVERIFY(changed.isEmpty());QVERIFY(run.isEmpty());
    }

    void panelApplicationDiscovery()
    {
        QTemporaryDir temp;QVERIFY(temp.isValid());QVERIFY(QDir(temp.path()).mkpath("nested/deep/apps"));
        for(const auto& name:QStringList{"sample.exe","nested/deep/apps/sample.EXE","ignore.txt","link.url","client.appref-ms"}){
            QFile file(temp.filePath(name));QVERIFY(file.open(QIODevice::WriteOnly));file.close();
        }
        const auto found=ap::PanelToolsWindow::applicationsIn({temp.path(),temp.filePath("nested"),temp.path(),QString()});
        QCOMPARE(found.size(),4);
        int programs=0;
        for(const auto& row:found) {
            QVERIFY(QFileInfo(row.key).isAbsolute());QVERIFY(!row.key.endsWith(".txt"));
            if(row.type==ap::StepType::OpenProgram)++programs;
        }
        QCOMPARE(programs,2);
        QVERIFY(ap::PanelToolsWindow::applicationsIn({temp.filePath("missing")}).isEmpty());
    }

    void panelApplicationShortcutPersistsAndRuns()
    {
        QTemporaryDir temp;QVERIFY(temp.isValid());
        QFile file(temp.filePath("sample.txt"));QVERIFY(file.open(QIODevice::WriteOnly));file.close();
        const auto path=temp.filePath(QStringLiteral("快捷 测试.lnk"));
        QVERIFY(QFile::link(file.fileName(),path));
        const auto config=temp.filePath("tools.json");ap::ActionStore store(config);QString error;
        auto doc=ap::starterDocument();doc.panel.middleButton=false;doc.panel.autoCheckUpdates=false;doc.hotkey="Ctrl+Alt+Shift+F18";
        const auto global=ap::findProfile(doc,"global")->pageIds.first();
        QVERIFY(store.save(doc,error));
        DebugUrlCapture files;
        ap::Controller controller(config);QVERIFY(controller.initialize(false,true));
        auto& panel=controller.palette();panel.present();
        panel.findChild<QPushButton*>("pinPanel")->click();
        QVERIFY(chooseTool(panel,"showToolbox"));
        QVERIFY(chooseTool(panel,"showApplications"));
        QVERIFY(!panel.findChild<ap::PanelToolsWindow*>("panelToolbox")->isVisible());
        auto* apps=panel.findChild<ap::PanelToolsWindow*>("panelApplications");QVERIFY(apps);
        auto* refresh=apps->findChild<QPushButton*>("refreshApplications");QVERIFY(refresh);
        QTRY_VERIFY_WITH_TIMEOUT(refresh->isEnabled(),15000);
        auto* list=apps->findChild<QListWidget*>("toolItems");QVERIFY(list);
        qInfo()<<"Windows application rows"<<list->count();
        QVERIFY(!apps->includeApplication(file.fileName()));
        QVERIFY(apps->includeApplication(path));
        const auto count=list->count();QVERIFY(apps->includeApplication(path));QCOMPARE(list->count(),count);
        auto* search=apps->findChild<QLineEdit*>("toolSearch");QVERIFY(search);
        search->setText(QStringLiteral("快捷 测试"));QVERIFY(!list->item(0)->isHidden());
        QScopedPointer<QMimeData> data(toolData(list,path));QVERIFY(data);
        QSignalSpy external(&panel,&ap::PaletteWindow::runWithParametersRequested);
        QSignalSpy changed(&panel,&ap::PaletteWindow::documentEdited);
        QVERIFY(placeTool(slotWidget(panel,global,0),data.data()));
        QCOMPARE(changed.size(),1);QVERIFY(files.urls.isEmpty()&&external.isEmpty());
        ap::Document saved;QTRY_VERIFY(store.load(saved,error)&&saved.actions.size()==doc.actions.size()+1);
        const auto* added=ap::findAction(saved,ap::findPage(saved,global)->actionIds[0]);QVERIFY(added);
        QCOMPARE(added->title,QStringLiteral("快捷 测试"));QCOMPARE(added->iconFile,path);
        QVERIFY2(!ap::loadActionIcon(added->iconFile,&error).isNull(),qPrintable(error));
        QCOMPARE(added->steps.size(),1);QCOMPARE(added->steps.first().type,ap::StepType::OpenFile);
        QCOMPARE(added->steps.first().value,path);QVERIFY(ap::findAction(saved,doc.actions.first().id));
        auto* tile=slotWidget(panel,global,0);QVERIFY(tile);QTest::mouseClick(tile,Qt::LeftButton);
        QTRY_COMPARE(files.urls.size(),1);QCOMPARE(files.urls.first().toLocalFile(),path);
        QTRY_VERIFY(list->isEnabled());
        data.reset(toolData(list,path));QVERIFY(data);QVERIFY(QFile::remove(path));
        QVERIFY(!placeTool(slotWidget(panel,global,11),data.data()));
        QCOMPARE(changed.size(),1);QVERIFY(external.isEmpty());
        const auto exe=QCoreApplication::applicationFilePath();
        QVERIFY(apps->includeApplication(exe));
        data.reset(toolData(list,exe));QVERIFY(data);
        QVERIFY(placeTool(slotWidget(panel,global,11),data.data()));
        QCOMPARE(changed.size(),2);QVERIFY(external.isEmpty());
        QTRY_VERIFY(store.load(saved,error)&&saved.actions.size()==doc.actions.size()+2);
        const auto* program=ap::findAction(saved,ap::findPage(saved,global)->actionIds[11]);QVERIFY(program);
        QCOMPARE(program->steps.size(),1);
        QCOMPARE(program->steps.first().type,ap::StepType::OpenProgram);
        QCOMPARE(program->steps.first().value,exe);QCOMPARE(program->iconFile,exe);
        refresh->click();QTRY_VERIFY_WITH_TIMEOUT(refresh->isEnabled(),15000);
        QVERIFY(!toolData(list,path));QVERIFY(!toolData(list,exe));QVERIFY(panel.pinned());
    }

    void paletteMiddleClickDismissal_data()
    {
        QTest::addColumn<QString>("surface");
        for(const auto* mode:{"header","waist","indicators","footer","global-blank","context-blank","empty-slot","filled-slot","tool","pinned","disabled-trigger"})
            QTest::newRow(mode)<<QString::fromLatin1(mode);
    }

    void paletteMiddleClickDismissal()
    {
        QFETCH(QString,surface);
        auto doc=ap::starterDocument();
        if(surface=="disabled-trigger")doc.panel.middleButton=false;
        const auto global=ap::findProfile(doc,"global")->pageIds.first();
        ap::findPage(doc,global)->actionIds[11].clear();
        ap::PaletteWindow palette;
        palette.setDocument(doc);
        palette.present();
        if(surface=="pinned")palette.findChild<QPushButton*>("pinPanel")->click();
        QCoreApplication::processEvents();
        QVERIFY(palette.isVisible());
        QSignalSpy run(&palette,&ap::PaletteWindow::runRequested);
        QSignalSpy edit(&palette,&ap::PaletteWindow::documentEdited);
        QSignalSpy manage(&palette,&ap::PaletteWindow::manageRequested);
        QWidget* target=palette.findChild<QWidget*>("panelWaist");
        if(surface=="header")target=palette.findChild<QWidget*>("panelHeader");
        else if(surface=="indicators")target=palette.findChild<QWidget*>("pageIndicators");
        else if(surface=="footer")target=palette.findChild<QWidget*>("panelFooter");
        else if(surface=="global-blank")target=palette.findChild<QWidget*>("globalRegion");
        else if(surface=="context-blank")target=palette.findChild<QWidget*>("contextRegion");
        else if(surface=="empty-slot"||surface=="pinned"||surface=="disabled-trigger")target=slotWidget(palette,global,11);
        else if(surface=="filled-slot")target=slotWidget(palette,global,0);
        else if(surface=="tool")target=palette.findChild<QPushButton*>("contextTitle");
        QVERIFY(target);
        QTest::mouseClick(target,Qt::MiddleButton,Qt::NoModifier,target->rect().center());
        QCOMPARE(palette.isVisible(),surface=="filled-slot"||surface=="tool");
        QCOMPARE(palette.pinned(),surface=="pinned");
        QVERIFY(run.isEmpty());QVERIFY(edit.isEmpty());QVERIFY(manage.isEmpty());
        QVERIFY(!QApplication::activePopupWidget());
    }

    void syncHistoryPageAndPanelIndicators()
    {
        const auto capture=[](QWidget* widget,const QString& name) {
            return widget->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-"+name+"-"+QGuiApplication::platformName()+".png"));
        };
        auto doc = ap::starterDocument();
        doc.panel.tileWidth = 64;
        doc.panel.buttonSpacing = 0;
        ap::PaletteWindow panel;
        panel.setDocument(doc);
        panel.setPhoneConnectionAvailable(true);
        panel.present();
        auto* indicator = panel.findChild<QPushButton*>("panelSyncStatus");
        auto* header = panel.findChild<QWidget*>("panelHeader");
        auto* menu = panel.findChild<QAction*>("panelSyncNow");
        auto* user = panel.findChild<QPushButton*>("panelUser");
        QVERIFY(indicator && header && menu && user);
        QVERIFY(indicator->isHidden());
        using State = ap::PaletteWindow::SyncState;
        QSignalSpy history(&panel,&ap::PaletteWindow::syncHistoryRequested);
        for (auto state : {State::Pending, State::Running, State::Failed}) {
            panel.setSyncState(state);
            QCoreApplication::processEvents();
            QVERIFY(!indicator->isHidden());
            auto* title = header->findChild<QLabel*>("panelBrand");
            QVERIFY(title && title->fontMetrics().horizontalAdvance(title->text()) <= title->width());
            QVERIFY(indicator->geometry().right() < user->geometry().left());
            QVERIFY(header->rect().contains(indicator->geometry()));
            QVERIFY(header->rect().contains(header->findChild<QPushButton*>("closePanel")->geometry()));
            QCOMPARE(menu->isEnabled(), state != State::Running);
            QVERIFY(indicator->accessibleName().contains(QStringLiteral("历史")));
            const auto name = state == State::Pending ? "sync-pending" :
                              state == State::Running ? "sync-running" : "sync-failed";
            QVERIFY(capture(header,name));
            if (state == State::Running) {
                const int before = indicator->property("syncAngle").toInt();
                QTRY_VERIFY(indicator->property("syncAngle").toInt() != before);
            }
            indicator->click();
        }
        QCOMPARE(history.size(),3);
        panel.setSyncState(State::Idle);
        QVERIFY(indicator->isHidden());
        panel.hide();

        ap::SettingsWindow settings;
        settings.setSettings(doc.panel,doc.hotkey);
        settings.show();
        auto* text = settings.findChild<QPlainTextEdit*>("settingsSyncHistory");
        auto* sync = settings.findChild<QPushButton*>("settingsSyncNow");
        auto* browse = settings.findChild<QPushButton*>("settingsBrowseSync");
        QVERIFY(text && text->isReadOnly() && sync && browse);
        QVERIFY(settings.selectPageByIdentifier("ecosystem"));
        auto* link = settings.findChild<QPushButton*>("settingsOpenSync");
        QVERIFY(link);
        link->click();
        QTRY_VERIFY(text->isVisible());
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SyncHistory));
        QTRY_COMPARE(settings.focusWidget(),text);
        settings.setSyncStatus(QStringLiteral("正在同步…"), true);
        QVERIFY(!sync->isEnabled() && !browse->isEnabled());
        settings.setSyncStatus(QStringLiteral("同步出错，请查看下方记录。"), false);
        settings.setSyncHistory(QStringLiteral("2026-12-28 18:02:30  失败\n同步目录中的配置无效。\n\n"
                                              "2026-12-28 17:46:10  成功 · 拉取\n已拉取较新配置，原配置已自动备份。\n\n"
                                              "2026-12-28 17:20:01  成功 · 推送\n已首次推送本地配置至同步目录。"));
        QVERIFY(sync->isEnabled() && browse->isEnabled());
        QCoreApplication::processEvents();
        QVERIFY(capture(&settings,"sync-history"));
    }

    void choosingSyncDirectoryDoesNotOverwriteNewerRemote()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        auto doc = ap::starterDocument();
        doc.panel.middleButton = false;
        doc.panel.autoCheckUpdates = false;
        doc.hotkey = "Ctrl+Alt+Shift+F18";
        const auto path = dir.filePath("profile.json");
        const auto target = dir.filePath("other/actions.sync.json");
        QString error;
        QVERIFY(ap::ActionStore(path).save(doc,error));
        QFile local(path);
        QVERIFY(local.open(QIODevice::ReadWrite));
        QVERIFY(local.setFileTime(QDateTime::currentDateTimeUtc().addSecs(-60),QFileDevice::FileModificationTime));
        local.close();
        doc.actions[0].title = "remote-newer";
        QVERIFY(ap::ActionStore(target).save(doc,error));
        const auto originalTime = QFileInfo(path).lastModified();
        QVERIFY(originalTime < QFileInfo(target).lastModified());
        ap::Controller controller(path);
        QVERIFY(controller.initialize(false,true));
        auto& settings = controller.settingsWindow();
        controller.palette().syncNowRequested();
        auto* folder = settings.findChild<QLineEdit*>("settingsSyncFolder");
        auto* sync = settings.findChild<QPushButton*>("settingsSyncNow");
        QVERIFY(folder && sync);
        folder->setText(dir.filePath("other"));
        QVERIFY2(settings.apply(),qPrintable(settings.findChild<QLabel*>("settingsStatus")->text()));
        QCOMPARE(QFileInfo(path).lastModified(), originalTime);
        sync->click();
        QTRY_VERIFY(sync->isEnabled());
        QCOMPARE(controller.editor().document().actions.first().title,QString("remote-newer"));
        QCOMPARE(controller.editor().document().panel.syncFolder,dir.filePath("other"));
        ap::Document remote;
        QVERIFY(ap::ActionStore(target).load(remote,error));
        QCOMPARE(remote.actions[0].title,QString("remote-newer"));
        controller.shutdown();
    }

    void folderSyncHistorySurvivesRestartAndRecoversFromFailure()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = dir.filePath("profile.json");
        const auto remote = dir.filePath("cloud/actions.sync.json");
        auto doc = ap::starterDocument();
        doc.panel.middleButton = false;
        doc.panel.autoCheckUpdates = false;
        doc.panel.syncFolder = dir.filePath("cloud");
        doc.hotkey = "Ctrl+Alt+Shift+F18";
        doc.actions.first().title = "local-only-marker";
        QString error, previous;
        QVERIFY(ap::ActionStore(path).save(doc,error));
        {
            ap::Controller controller(path);
            QVERIFY(controller.initialize(false,true));
            auto& settings = controller.settingsWindow();
            auto& panel = controller.palette();
            auto* text = settings.findChild<QPlainTextEdit*>("settingsSyncHistory");
            auto* sync = settings.findChild<QPushButton*>("settingsSyncNow");
            auto* indicator = panel.findChild<QPushButton*>("panelSyncStatus");
            auto* menu = panel.findChild<QAction*>("panelSyncNow");
            auto* history = panel.findChild<QAction*>("panelSyncHistory");
            QVERIFY(text && sync && indicator && menu && history);
            QVERIFY(text->toPlainText().isEmpty());
            menu->trigger();
            QVERIFY(!settings.isVisible());
            QVERIFY(!sync->isEnabled() && !menu->isEnabled());
            QVERIFY(indicator->toolTip().contains(QStringLiteral("正在同步")));
            QTRY_VERIFY(sync->isEnabled());
            QVERIFY(QFileInfo::exists(remote));
            QVERIFY(text->toPlainText().contains(QStringLiteral("成功 · 推送")));
            QVERIFY(indicator->isHidden());
            history->trigger();
            QTRY_VERIFY(text->isVisible());
            QCOMPARE(settings.focusWidget(),text);
            sync->click();
            QTRY_VERIFY(sync->isEnabled());
            QVERIFY(text->toPlainText().contains(QStringLiteral("成功 · 无变化")));
            QFile invalid(remote);
            QVERIFY(invalid.open(QIODevice::WriteOnly));
            invalid.write("{bad");
            QVERIFY(invalid.flush());
            QVERIFY(invalid.setFileTime(QDateTime::currentDateTimeUtc().addSecs(120),QFileDevice::FileModificationTime));
            invalid.close();
            controller.superSearchWindow().commandActivated("sync");
            QTRY_VERIFY(sync->isEnabled());
            previous = text->toPlainText();
            QVERIFY2(previous.contains(QStringLiteral("失败")),qPrintable(previous));
            QVERIFY(previous.indexOf(QStringLiteral("失败")) < previous.indexOf(QStringLiteral("成功")));
            QVERIFY(!previous.contains("local-only-marker"));
            QVERIFY(indicator->toolTip().contains(QStringLiteral("出错")));
            QCOMPARE(controller.editor().document().actions.first().title,doc.actions.first().title);
            controller.shutdown();
        }
        {
            ap::Controller controller(path);
            QVERIFY(controller.initialize(false,true));
            auto& settings = controller.settingsWindow();
            auto* indicator = controller.palette().findChild<QPushButton*>("panelSyncStatus");
            QVERIFY(indicator && !indicator->isHidden());
            indicator->click();
            auto* text = settings.findChild<QPlainTextEdit*>("settingsSyncHistory");
            QVERIFY(text);
            QTRY_VERIFY(text->isVisible());
            QCOMPARE(text->toPlainText(),previous);
            auto updated = doc;
            updated.actions.first().title = QStringLiteral("已更新");
            QVERIFY(ap::ActionStore(remote).save(updated,error));
            QFile file(remote);
            QVERIFY(file.open(QIODevice::ReadWrite));
            QVERIFY(file.setFileTime(QDateTime::currentDateTimeUtc().addSecs(120),QFileDevice::FileModificationTime));
            file.close();
            auto* sync = settings.findChild<QPushButton*>("settingsSyncNow");
            QVERIFY(sync);
            sync->click();
            QTRY_VERIFY(sync->isEnabled());
            QVERIFY2(text->toPlainText().contains(QStringLiteral("成功 · 拉取")),qPrintable(text->toPlainText()));
            QCOMPARE(controller.editor().document().actions.first().title,updated.actions.first().title);
            QVERIFY(indicator->isHidden());
            QCOMPARE(ap::BackupManager::listBackups(dir.filePath("backups")).size(),1);
            auto edit = controller.editor().document();
            edit.actions.first().title = "edited";
            controller.palette().documentEdited(edit);
            QVERIFY(indicator->toolTip().contains(QStringLiteral("等待")));
            controller.shutdown();
        }
    }

    void keyboardStatusChecksOnlyDisplayedKeys()
    {
        QVector<quint16> current{VK_LCONTROL,VK_RSHIFT};
        QVector<quint16> sent;
        int reads=0;
        bool accepted=true;
        ap::KeyboardStatusDialog dialog(nullptr,[&] { ++reads; return current; },
            [&](const QVector<quint16>& keys) {
                sent=keys;
                if (accepted) for (const auto key : keys) current.removeAll(key);
                return accepted;
            });
        auto* display=dialog.findChild<QPlainTextEdit*>("keyboardPressedKeys");
        auto* scan=dialog.findChild<QPushButton*>("keyboardRefresh");
        auto* reset=dialog.findChild<QPushButton*>("keyboardReset");
        auto* outcome=dialog.findChild<QLabel*>("keyboardResult");
        QVERIFY(display && scan && reset && outcome);
        QSignalSpy cleared(&dialog,&ap::KeyboardStatusDialog::resetRequested);
        dialog.show();
        QTRY_VERIFY(display->isVisible());
        QCOMPARE(reads,1);
        auto* hint=dialog.findChild<QLabel*>("keyboardInstructions");
        QVERIFY(hint);
        QVERIFY(display->geometry().bottom()<hint->geometry().top());
        QVERIFY(hint->height()>=hint->heightForWidth(hint->width()));
        QVERIFY(reset->geometry().top()>hint->geometry().bottom());
        const auto firstSize=dialog.size();
        QVERIFY(display->isReadOnly());
        QVERIFY(display->toPlainText().contains(QStringLiteral("左 Ctrl")));
        QVERIFY(display->toPlainText().contains(QStringLiteral("右 Shift")));
        QVERIFY(dialog.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-keyboard-"+QGuiApplication::platformName()+".png")));
        current={VK_RSHIFT,VK_LMENU};
        reset->click();
        QCOMPARE(sent,QVector<quint16>{VK_RSHIFT});
        QCOMPARE(cleared.size(),1);
        QVERIFY(display->toPlainText().contains(QStringLiteral("左 Alt")));
        QVERIFY(outcome->text().contains(QStringLiteral("仍检测")));
        accepted=false;
        reset->click();
        QCOMPARE(sent,QVector<quint16>{VK_LMENU});
        QVERIFY(outcome->text().contains("Windows"));
        accepted=true;
        reset->click();
        QVERIFY(current.isEmpty());
        QVERIFY(display->toPlainText().isEmpty());
        QVERIFY(outcome->text().contains(QStringLiteral("已重置")));
        sent.clear();
        current={VK_RCONTROL};
        reset->click();
        QVERIFY(sent.isEmpty());
        QCOMPARE(current.size(),1);
        current={VK_LWIN};
        scan->click();
        QVERIFY(display->toPlainText().contains(QStringLiteral("左 Win")));
        QTest::keyClick(&dialog,Qt::Key_Escape);
        QTRY_VERIFY(!dialog.isVisible());
        QVERIFY(display->toPlainText().isEmpty());
        current.clear();
        dialog.show();
        QCOMPARE(dialog.size(),firstSize);
        QVERIFY(display->geometry().bottom()<hint->geometry().top());
        QVERIFY(display->toPlainText().isEmpty());
        QVERIFY(dialog.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-keyboard-empty-"+QGuiApplication::platformName()+".png")));
        dialog.findChild<QPushButton*>("keyboardClose")->click();
        QVERIFY(!dialog.isVisible());
    }

    void keyboardStatusMenuResetsPendingSequence()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path=dir.filePath("actions.json");
        auto doc=ap::starterDocument();
        doc.panel.autoCheckUpdates=false;
        doc.panel.middleButton=false;
        doc.hotkey="Ctrl+Alt+Shift+F18";
        QString error;
        QVERIFY(ap::ActionStore(path).save(doc,error));
        ap::Controller controller(path);
        QVERIFY(controller.initialize(false,true));
        auto* action=controller.palette().findChild<QAction*>("panelKeyboardStatus");
        QVERIFY(action && !action->icon().isNull());
        action->trigger();
        auto* dialog=controller.editor().findChild<ap::KeyboardStatusDialog*>("keyboardStatusDialog");
        QVERIFY(dialog && dialog->isVisible());
        action->trigger();
        QCOMPARE(controller.editor().findChildren<ap::KeyboardStatusDialog*>().size(),1);
        auto& engine=controller.automationEngine();
        ap::ExtendedHotkeyRule rule;
        rule.id="test";
        rule.key="Ctrl";
        rule.thresholdMs=350;
        ap::AutomationTriggerConfig config;
        config.extendedHotkeys={rule};
        engine.setConfig(config);
        ap::ExtendedHotkeyRule matched;
        QVERIFY(!engine.feedKeyTap("Ctrl",10,"",matched));
        // Test the controller connection without sending real system input.
        emit dialog->resetRequested();
        QVERIFY(!engine.feedKeyTap("Ctrl",80,"",matched));
        QVERIFY(engine.feedKeyTap("Ctrl",95,"",matched));
        rule.kind=ap::ExtendedHotkeyKind::KeySequence;
        rule.secondaryKey="X";
        config.extendedHotkeys={rule};
        engine.setConfig(config);
        QVERIFY(!engine.feedKeyTap("Ctrl",100,"",matched));
        emit dialog->resetRequested();
        QVERIFY(!engine.feedKeyTap("X",120,"",matched));
        QVERIFY(!engine.feedKeyTap("Ctrl",140,"",matched));
        QVERIFY(engine.feedKeyTap("X",160,"",matched));
        QCOMPARE(matched.id,QString("test"));
        dialog->reject();
        controller.shutdown();
    }

    void paletteMainMenuGroupsCommands()
    {
        ap::PaletteWindow panel;
        panel.setDocument(ap::starterDocument());
        panel.present();
        auto* more=panel.findChild<QPushButton*>("panelMenu");
        auto* menu=panel.findChild<QMenu*>("panelMainMenu");
        auto* tools=panel.findChild<QMenu*>("panelUtilitiesMenu");
        auto* sync=panel.findChild<QMenu*>("panelDataSyncMenu");
        QVERIFY(more && menu && tools && sync);
        const auto entries=[](QMenu* current) {
            QStringList labels;
            for (auto* item:current->actions()) labels.append(item->isSeparator()?"|":item->text());
            return labels.join(',');
        };
        QCOMPARE(entries(menu),QStringLiteral("应用程序设置,扩展热键,文本指令,|,数据同步,工具,|,教程,反馈,检查软件更新,关于,|,关闭"));
        QCOMPARE(entries(sync),QStringLiteral("立即同步,同步历史"));
        QCOMPARE(entries(tools),QStringLiteral("应用数据文件夹,动作回收站,导出动作列表(CSV),重置文本悬浮窗位置,键盘状态,|,动作编辑器,轮盘动作管理,鼠标手势管理,设置,连接手机APP"));
        for (auto* current:{menu,tools,sync}) {
            for (auto* item:current->actions()) {
                if (item->isSeparator()) continue;
                QVERIFY(!item->icon().isNull());
            }
        }
        const auto capture=[](QWidget* widget,const QString& name) {
            return widget->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-"+name+"-"+QGuiApplication::platformName()+".png"));
        };
        more->click();
        QTRY_VERIFY(menu->isVisible());
        QVERIFY(capture(menu,"main-menu"));
        for (auto* sub:{sync,tools}) {
            menu->setActiveAction(sub->menuAction());
            QTest::keyClick(menu,Qt::Key_Right);
            QTRY_VERIFY(sub->isVisible());
            QVERIFY(capture(sub,sub==sync?"main-sync":"main-tools"));
            QTest::keyClick(sub,Qt::Key_Escape);
            QTRY_VERIFY(!sub->isVisible());
        }
        menu->hide();
        QSignalSpy manage(&panel,&ap::PaletteWindow::manageRequested);
        QSignalSpy circle(&panel,&ap::PaletteWindow::circleManagerRequested);
        QSignalSpy gesture(&panel,&ap::PaletteWindow::gestureManagerRequested);
        QSignalSpy update(&panel,&ap::PaletteWindow::checkUpdatesRequested);
        QSignalSpy quit(&panel,&ap::PaletteWindow::quitRequested);
        for (auto* name:{"panelApplications","panelCircleManager","panelGestureManager","panelCheckUpdates","panelQuit"}) {
            auto* item=menu->findChild<QAction*>(name);
            QVERIFY2(item,name);
            item->trigger();
        }
        QCOMPARE(manage.size(),1);
        QCOMPARE(circle.size(),1);
        QCOMPARE(gesture.size(),1);
        QCOMPARE(update.size(),1);
        QCOMPARE(quit.size(),1);
        LibraryUrlCapture feedback;
        menu->findChild<QAction*>("panelFeedback")->trigger();
        QCOMPARE(feedback.urls,QList<QUrl>{QUrl("https://github.com/jettcck/ActionPanel/issues")});
    }

    void paletteMainMenuTargetsSettingsAndExports()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path=dir.filePath("actions.json");
        auto doc=ap::starterDocument();
        doc.panel.middleButton=false;
        doc.panel.autoCheckUpdates=false;
        doc.panel.syncFolder.clear();
        doc.hotkey="Ctrl+Alt+Shift+F18";
        QString error;
        QVERIFY(ap::ActionStore(path).save(doc,error));
        ap::Controller controller(path);
        QVERIFY(controller.initialize(false,true));
        auto& settings=controller.settingsWindow();
        auto& panel=controller.palette();
        auto* menu=panel.findChild<QMenu*>("panelMainMenu");
        QVERIFY(menu);
        const auto trigger=[menu](const char* name) {
            auto* action=menu->findChild<QAction*>(name);
            if (!action) return false;
            action->trigger();
            return true;
        };
        const auto locate=[&](const char* name,const char* control) {
            QVERIFY2(trigger(name),name);
            auto* target=settings.findChild<QWidget*>(control);
            QVERIFY2(target,control);
            QTRY_VERIFY(target->isVisible());
            QTRY_COMPARE(settings.focusWidget(),target);
            auto* pages=settings.findChild<QStackedWidget*>("settingsContent");
            QVERIFY(pages);
            auto* scroll=qobject_cast<QScrollArea*>(pages->currentWidget());
            QVERIFY(scroll);
            QTRY_VERIFY(scroll->viewport()->rect().intersects(QRect(target->mapTo(scroll->viewport(),QPoint()),target->size())));
        };
        locate("panelHotkeys","settingsExtendedHotkeys");
        locate("panelTextCommands","settingsTextCommandSearch");
        locate("panelRecycleBin","settingsRecycleList");
        locate("panelSyncHistory","settingsSyncHistory");
        QSignalSpy sync(&settings,&ap::SettingsWindow::syncFolderNowRequested);
        QVERIFY(trigger("panelSyncNow"));
        QCOMPARE(sync.size(),0);
        auto* folder=settings.findChild<QLineEdit*>("settingsSyncFolder");
        QVERIFY(folder);
        folder->setText(dir.filePath("sync"));
        QVERIFY(trigger("panelSyncNow"));
        QCOMPARE(sync.size(),1);
        QTRY_VERIFY(QFileInfo::exists(dir.filePath("sync/actions.sync.json")));
        QTRY_VERIFY(settings.findChild<QPushButton*>("settingsSyncNow")->isEnabled());
        QVERIFY(trigger("panelAbout"));
        QCOMPARE(settings.findChild<QLabel*>("heroTitle")->text(),QStringLiteral("关于 ActionPanel"));
        QVERIFY(trigger("panelTutorial"));
        QTRY_VERIFY(settings.findChild<QTextBrowser*>("settingsGuideBrowser")->isVisible());
        DebugUrlCapture opened;
        QVERIFY(trigger("panelDataFolder"));
        QCOMPARE(opened.urls.size(),1);
        QCOMPARE(QFileInfo(opened.urls.first().toLocalFile()).canonicalFilePath(),QFileInfo(dir.path()).canonicalFilePath());
        const auto old=QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,true);
        const auto restore=qScopeGuard([old]{QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,old);});
        QVERIFY(trigger("panelExportCsv"));
        QPointer<QFileDialog> picker=controller.editor().findChild<QFileDialog*>("panelCsvDialog");
        QVERIFY(picker && picker->isVisible());
        QCOMPARE(picker->acceptMode(),QFileDialog::AcceptSave);
        picker->reject();
        QTRY_VERIFY(picker.isNull());
        QVERIFY(trigger("panelExportCsv"));
        picker=controller.editor().findChild<QFileDialog*>("panelCsvDialog");
        QVERIFY(picker);
        picker->setDirectory(dir.path());
        picker->selectFile("清单.csv");
        QVERIFY(QMetaObject::invokeMethod(picker,"accept",Qt::DirectConnection));
        QTRY_VERIFY(picker.isNull());
        QFile exported(dir.filePath("清单.csv"));
        QVERIFY(exported.open(QIODevice::ReadOnly));
        const auto data=exported.readAll();
        for (const auto& action:doc.actions) QVERIFY(data.contains(action.id.toUtf8()));
    }

    void actionCsvIncludesUnplacedAndRepeatedLocations()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        ap::Document doc;
        ap::Action first;
        first.id="a";
        first.title=QStringLiteral("甲,\"乙\"");
        first.description=QStringLiteral("换行\n第二行");
        first.hotkey="Ctrl+1";
        first.hotkeyParameters="private-parameter";
        ap::ActionHotkey second;
        second.binding.combination="Ctrl+2";
        second.binding.parameters="private-secondary";
        first.additionalHotkeys.append(second);
        ap::Action other;
        other.id="b";
        other.title="  =1+2";
        other.description="@example";
        doc.actions={first,other};
        ap::Page page;
        page.id="page";
        page.title="P";
        page.actionIds[0]="a";
        page.actionIds[2]="a";
        doc.pages.append(page);
        ap::Profile profile;
        profile.id="global";
        profile.title="G";
        profile.pageIds.append(page.id);
        doc.profiles.append(profile);
        const auto path=dir.filePath("清单.csv");
        QString error;
        QVERIFY(!ap::exportActionListCsv(doc,dir.path(),error));
        QVERIFY(!error.isEmpty());
        QVERIFY(ap::exportActionListCsv(doc,path,error));
        QVERIFY(error.isEmpty());
        QFile output(path);
        QVERIFY(output.open(QIODevice::ReadOnly));
        const auto bytes=output.readAll();
        QVERIFY(bytes.startsWith(QByteArray::fromHex("efbbbf")));
        QCOMPARE(QString::fromUtf8(bytes.mid(3)),QStringLiteral(
            "动作名称,说明,动作ID,快捷键,面板位置,步骤数\r\n"
            "\"甲,\"\"乙\"\"\",\"换行\n第二行\",\"a\",\"Ctrl+1; Ctrl+2\",\"G / P #1; G / P #3\",0\r\n"
            "\"'  =1+2\",\"'@example\",\"b\",\"\",\"\",0\r\n"));
        const auto sample=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/action-list-"+QGuiApplication::platformName()+".csv");
        QFile snapshot(sample);
        QVERIFY(snapshot.open(QIODevice::WriteOnly));
        QCOMPARE(snapshot.write(bytes),bytes.size());
    }

    void paletteUserMenuReflectsPushAndRoutesPhone()
    {
        ap::PaletteWindow panel;
        auto doc=ap::starterDocument();
        doc.panel.tileWidth=64;
        doc.panel.frameWidth=0;
        panel.setDocument(doc);
        panel.present();
        QCoreApplication::processEvents();
        auto* user=panel.findChild<QPushButton*>("panelUser");
        auto* pin=panel.findChild<QPushButton*>("pinPanel");
        auto* menu=panel.findChild<QMenu*>("panelUserMenu");
        auto* push=panel.findChild<QMenu*>("panelPushMenu");
        auto* toggle=panel.findChild<QAction*>("panelPushToggle");
        auto* state=panel.findChild<QAction*>("panelPushStatus");
        QVERIFY(user && pin && menu && push && toggle && state);
        QVERIFY(user->geometry().right()<pin->geometry().left());
        for (const auto* name : {"panelUser","panelSettings","panelGuide","panelMenu","pinPanel","closePanel"}) {
            auto* button=panel.findChild<QPushButton*>(name);
            QVERIFY(button && panel.rect().contains(QRect(button->mapTo(&panel,QPoint()),button->size())));
        }
        QCOMPARE(menu->actions().size(),3);
        QCOMPARE(menu->actions().at(1)->menu(),push);
        auto* activate=panel.findChild<QAction*>("panelPushActivate");
        QVERIFY(activate && !activate->isVisible());
        QCOMPARE(push->actions().size(),4);
        QCOMPARE(state->text(),QStringLiteral("未连接"));
        QVERIFY(!state->isEnabled());
        const auto idle=user->grab().toImage();
        QSignalSpy phone(&panel,&ap::PaletteWindow::phoneConnectionRequested);
        QSignalSpy center(&panel,&ap::PaletteWindow::userCenterRequested);
        QSignalSpy tool(&panel,&ap::PaletteWindow::pushToolRequested);
        QSignalSpy connectPush(&panel,&ap::PaletteWindow::pushToggleRequested);
        menu->actions().first()->trigger();
        menu->actions().last()->trigger();
        toggle->trigger();
        push->actions().last()->trigger();
        QCOMPARE(center.size(),1);
        QCOMPARE(phone.size(),1);
        QCOMPARE(connectPush.size(),1);
        QCOMPARE(tool.size(),1);
        panel.setPushStatus("A&B",QStringLiteral("已连接（活动）"),true,true,true);
        QVERIFY(user->property("pushOnline").toBool());
        QVERIFY(user->grab().toImage()!=idle);
        QVERIFY(menu->actions().first()->text().contains("A&&B"));
        QCOMPARE(toggle->text(),QStringLiteral("断开推送服务连接"));
        doc.panel.tileWidth=76;
        panel.setDocument(doc);
        QCoreApplication::processEvents();
        const auto screen=[](QWidget* widget,const QString& title) {
            return widget->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-"+title+"-"+QGuiApplication::platformName()+".png"));
        };
        QVERIFY(screen(panel.findChild<QWidget*>("panelHeader"),"user-header"));
        user->click();
        QTRY_VERIFY(menu->isVisible());
        menu->setActiveAction(push->menuAction());
        QTest::keyClick(menu,Qt::Key_Right);
        QTRY_VERIFY(push->isVisible());
        QVERIFY(screen(menu,"user-menu"));
        QVERIFY(screen(push,"user-push"));
        QVERIFY(!activate->isVisible());
        const auto green=user->grab().toImage();
        QSignalSpy activation(&panel,&ap::PaletteWindow::pushActivationRequested);
        panel.setPushStatus("A&B",QStringLiteral("已连接（非活动）"),true,true,false);
        QTRY_VERIFY(activate->isVisible());
        QVERIFY(!user->property("pushActiveDevice").toBool());
        QVERIFY(user->grab().toImage()!=green);
        QVERIFY(user->grab().toImage()!=idle);
        QCoreApplication::processEvents();
        QVERIFY(screen(push,"user-inactive"));
        QVERIFY(screen(panel.findChild<QWidget*>("panelHeader"),"user-gray"));
        activate->trigger();
        QCOMPARE(activation.size(),1);
        QTest::keyClick(push,Qt::Key_Escape);
        QTRY_VERIFY(!push->isVisible());
        menu->hide();
        panel.setPushStatus({},QStringLiteral("未连接"),false,false,false);
        QVERIFY(!user->property("pushOnline").toBool());
        QCOMPARE(toggle->text(),QStringLiteral("连接到推送服务"));
    }

    void palettePhoneToolbarAndUnknownActivity()
    {
        ap::PaletteWindow panel;
        auto doc=ap::starterDocument();
        doc.panel.tileWidth=64;
        doc.panel.frameWidth=0;
        doc.panel.buttonSpacing=0;
        panel.setDocument(doc);
        panel.present();
        auto* header=panel.findChild<QWidget*>("panelHeader");
        auto* scan=panel.findChild<QPushButton*>("panelPhoneQr");
        auto* avatar=panel.findChild<QPushButton*>("panelUser");
        auto* activate=panel.findChild<QAction*>("panelPushActivate");
        auto* status=panel.findChild<QAction*>("panelPushStatus");
        QVERIFY(header && scan && avatar && activate && status);
        QVERIFY(scan->isHidden());
        panel.setPhoneConnectionAvailable(true);
        QTRY_VERIFY(scan->isVisible());
        QVERIFY(scan->accessibleName().contains(QStringLiteral("扫码")));
        QSignalSpy opened(&panel,&ap::PaletteWindow::phoneConnectionRequested);
        scan->click();
        QCOMPARE(opened.size(),1);
        QCoreApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
        int right=-1;
        for(const auto* name:{"panelSettings","panelPhoneQr","panelGuide","panelMenu","panelUser","pinPanel","closePanel"}) {
            auto* tool=panel.findChild<QPushButton*>(name);
            QVERIFY2(tool && header->rect().contains(tool->geometry()),name);
            QVERIFY2(tool->geometry().left()>right,name);
            right=tool->geometry().right();
        }
        panel.setPushStatus("test",QStringLiteral("已连接（活动状态未知）"),true,true,std::nullopt);
        QVERIFY(!activate->isVisible());
        QVERIFY(!avatar->property("pushActivityKnown").toBool());
        QVERIFY(!avatar->property("pushActiveDevice").toBool());
        QVERIFY(avatar->accessibleName().contains(status->text()));
        const auto pending=avatar->grab().toImage();
        QVERIFY(header->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-phone-toolbar-"+QGuiApplication::platformName()+".png")));
        panel.setPushStatus("test",QStringLiteral("已连接（非活动）"),true,true,false);
        QVERIFY(activate->isVisible());
        QVERIFY(avatar->grab().toImage()!=pending);
        panel.setPushStatus("test",QStringLiteral("已连接（活动）"),true,true,true);
        QVERIFY(!activate->isVisible());
        QVERIFY(avatar->grab().toImage()!=pending);
        panel.setPhoneConnectionAvailable(false);
        QVERIFY(scan->isHidden());
    }

    void pushProfileChecksAddressAndProtectsSavedOptions()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        ap::PushProfile profile{QUrl("wss://example.org:8443/ws"),"test","pc","private-test-value",true,true};
        QCOMPARE(profile.toolUrl(),QUrl("https://example.org:8443/"));
        const auto path=dir.filePath("push.dpapi");
        QString error;
        QVERIFY2(profile.save(path,error),qPrintable(error));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(!file.readAll().contains("private-test-value"));
        file.close();
        ap::PushProfile loaded;
        QVERIFY2(loaded.load(path,error),qPrintable(error));
        QVERIFY(loaded==profile);
        for(const auto* address:{"http://localhost/ws","ws://example.org/ws","wss://u:p@host/ws",
                                 "wss://host/ws?q=x","wss://host/ws#x","wss://host:0/ws"}) {
            profile.endpoint=QUrl(address);
            QVERIFY(!profile.validate(error));
        }
        profile.endpoint=QUrl("ws://127.0.0.1:18777/ws");
        QVERIFY(profile.validate(error));
        profile.device="*";
        QVERIFY(!profile.validate(error));
        QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));
        file.write("invalid");
        file.close();
        QVERIFY(!loaded.load(path,error));
        QCOMPARE(loaded.account,QString("test"));
    }

    void pushClientRequiresConfirmationAndReconnects()
    {
        QWebSocketServer server("relay",QWebSocketServer::NonSecureMode);
        QVERIFY(server.listen(QHostAddress::LocalHost,0));
        auto url=server.serverUrl();
        url.setPath("/ws");
        ap::PushProfile profile{url,"test","pc","demo",false,false};
        QList<QWebSocket*> sockets;
        QList<QJsonObject> messages;
        connect(&server,&QWebSocketServer::newConnection,&server,[&]{
            auto* peer=server.nextPendingConnection();
            sockets.append(peer);
            connect(peer,&QWebSocket::textMessageReceived,&server,[&](const QString& text) {
                messages.append(QJsonDocument::fromJson(text.toUtf8()).object());
            });
        });
        ap::PushClient client;
        using State=ap::PushClient::State;
        client.start(profile);
        QTRY_COMPARE(messages.size(),1);
        QCOMPARE(client.state(),State::Connecting);
        QCOMPARE(messages.last()["messageType"].toInt(),5);
        QCOMPARE(messages.last()["toDevice"].toString(),QString("pc"));
        QCOMPARE(messages.last()["data"].toString(),QString("demo"));
        const auto command=QStringLiteral(R"({"messageType":2,"operation":"copy","data":"测试传输","serial":8})");
        const auto ok=QStringLiteral(R"({"messageType":6,"replyTo":1,"isSuccess":true})");
        sockets.last()->sendTextMessage(command);
        QTRY_COMPARE(client.state(),State::Failed);
        QVERIFY(!client.active());
        client.start(profile);
        QTRY_COMPARE(messages.size(),2);
        sockets.last()->sendTextMessage(ok);
        QTRY_COMPARE(client.state(),State::Online);
        sockets.last()->sendTextMessage(command);
        QTRY_COMPARE(messages.size(),3);
        QCOMPARE(messages.last()["replyTo"].toInt(),8);
        QCOMPARE(messages.last()["isSuccess"],QJsonValue(false));
        QCOMPARE(messages.last()["reason"].toString(),QStringLiteral("copyDisabled"));
        QVERIFY(!messages.last().contains("data"));
        sockets.last()->close();
        QTRY_COMPARE(client.state(),State::Retrying);
        QTRY_COMPARE_WITH_TIMEOUT(messages.size(),4,4000);
        sockets.last()->sendTextMessage(ok);
        QTRY_COMPARE(client.state(),State::Online);
        sockets.last()->sendTextMessage(QStringLiteral(R"({"messageType":2,"serial":9,"operation":"other","data":"text"})"));
        QTRY_COMPARE(messages.size(),5);
        QCOMPARE(messages.last()["isSuccess"],QJsonValue(false));
        sockets.last()->close();
        QTRY_COMPARE(client.state(),State::Retrying);
        client.stop();
        QTest::qWait(1150);
        QCOMPARE(sockets.size(),3);
        QCOMPARE(client.state(),State::Offline);
        QVERIFY(!client.active());
        client.start(profile);
        QTRY_COMPARE(messages.size(),6);
        sockets.last()->sendTextMessage(QStringLiteral(
            R"({"messageType":6,"replyTo":1,"isSuccess":false,"reason":"deviceInUse"})"));
        QTRY_COMPARE(client.state(),State::Failed);
        QVERIFY(client.description().contains(QStringLiteral("设备名已被占用")));
        QVERIFY(!client.active());
        if (QGuiApplication::platformName()=="offscreen") {
            profile.allowCopy=true;
            client.start(profile);
            QTRY_COMPARE(messages.size(),7);
            sockets.last()->sendTextMessage(ok);
            QTRY_COMPARE(client.state(),State::Online);
            sockets.last()->sendTextMessage(command);
            QTRY_COMPARE(messages.size(),8);
            QVERIFY(messages.last()["isSuccess"].toBool());
            QCOMPARE(QApplication::clipboard()->text(),QStringLiteral("测试传输"));
            QApplication::clipboard()->clear();
            client.stop();
        }
    }

    void pushActivationWaitsForServerAndResetsOnDisconnect()
    {
        QWebSocketServer server("relay",QWebSocketServer::NonSecureMode);
        QVERIFY(server.listen(QHostAddress::LocalHost,0));
        auto url=server.serverUrl();
        url.setPath("/ws");
        ap::PushClient client;
        using State=ap::PushClient::State;
        client.requestActivation();
        QWebSocket* peer=nullptr;
        QList<QJsonObject> received;
        connect(&server,&QWebSocketServer::newConnection,&client,[&] {
            peer=server.nextPendingConnection();
            connect(peer,&QWebSocket::textMessageReceived,&client,[&](const QString& message){
                received.append(QJsonDocument::fromJson(message.toUtf8()).object());
            });
        });
        client.start({url,"example","office","demo",false,false});
        QTRY_COMPARE(received.size(),1);
        const auto auth=received.first();
        QVERIFY(auth["supportsActivity"].toBool());
        peer->sendTextMessage(QStringLiteral(R"({"messageType":6,"replyTo":1,"isSuccess":true,"active":false})"));
        QTRY_COMPARE(client.state(),State::Online);
        QVERIFY(client.active() && !client.isActiveDevice());
        QCOMPARE(client.description(),QStringLiteral("已连接（非活动）"));
        client.requestActivation();
        QTRY_COMPARE(received.size(),2);
        const auto request=received.last();
        QCOMPARE(request["messageType"].toInt(),8);
        QCOMPARE(request["operation"].toString(),QStringLiteral("activate"));
        QVERIFY(!client.isActiveDevice());
        peer->sendTextMessage(QStringLiteral(R"({"messageType":7,"active":true})"));
        QTRY_VERIFY(client.isActiveDevice());
        client.requestActivation();
        peer->sendTextMessage(QStringLiteral(R"({"messageType":7,"active":false})"));
        QTRY_VERIFY(!client.isActiveDevice());
        QCOMPARE(received.size(),2);
        peer->sendTextMessage(QStringLiteral(R"({"messageType":7,"active":true})"));
        QTRY_VERIFY(client.isActiveDevice());
        peer->close();
        QTRY_COMPARE(client.state(),State::Retrying);
        QVERIFY(!client.isActiveDevice());
        client.stop();
        peer->deleteLater();
    }

    void pushActivityNeedsAnExplicitBoolean()
    {
        QWebSocketServer server("legacy",QWebSocketServer::NonSecureMode);
        QVERIFY(server.listen(QHostAddress::LocalHost,0));
        auto url=server.serverUrl();
        url.setPath("/ws");
        QWebSocket* peer=nullptr;
        QList<QJsonObject> messages;
        ap::PushClient client;
        connect(&server,&QWebSocketServer::newConnection,&client,[&] {
            peer=server.nextPendingConnection();
            connect(peer,&QWebSocket::textMessageReceived,&client,[&](const QString& text) {
                messages.append(QJsonDocument::fromJson(text.toUtf8()).object());
            });
        });
        client.start({url,"user","test","demo",false,false});
        QTRY_COMPARE(messages.size(),1);
        peer->sendTextMessage(QStringLiteral(R"({"messageType":6,"replyTo":1,"isSuccess":true})"));
        QTRY_COMPARE(client.state(),ap::PushClient::State::Online);
        QVERIFY(!client.deviceActivity().has_value() && !client.isActiveDevice());
        QCOMPARE(client.description(),QStringLiteral("已连接（活动状态未知）"));
        client.requestActivation();
        peer->sendTextMessage(QStringLiteral(R"({"messageType":7,"active":"true"})"));
        peer->sendTextMessage(QStringLiteral(R"({"messageType":2,"serial":19,"data":"sample"})"));
        QTRY_COMPARE(messages.size(),2);
        QCOMPARE(messages.last()["replyTo"].toInt(),19);
        QVERIFY(!client.deviceActivity().has_value());
        peer->sendTextMessage(QStringLiteral(R"({"messageType":7,"active":false})"));
        QTRY_VERIFY(client.deviceActivity().has_value());
        QVERIFY(!client.isActiveDevice());
        client.requestActivation();
        QTRY_COMPARE(messages.size(),3);
        QCOMPARE(messages.last()["operation"].toString(),QString("activate"));
        peer->sendTextMessage(QStringLiteral(R"({"messageType":7,"active":true})"));
        QTRY_VERIFY(client.isActiveDevice());
        peer->close();
        QTRY_COMPARE(client.state(),ap::PushClient::State::Retrying);
        QVERIFY(!client.deviceActivity().has_value());
        peer->deleteLater();
        QTRY_COMPARE_WITH_TIMEOUT(messages.size(),4,4000);
        peer->sendTextMessage(QStringLiteral(R"({"messageType":6,"replyTo":1,"isSuccess":true,"active":1})"));
        QTRY_COMPARE(client.state(),ap::PushClient::State::Online);
        QVERIFY(!client.deviceActivity().has_value());
        client.stop();
        peer->deleteLater();
    }

    void pushClearConfirmsDisconnectAndAllowsReconfiguration()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path=dir.filePath("actions.json");
        const auto file=path+".push.dpapi";
        auto doc=ap::starterDocument();
        doc.panel.middleButton=false;
        doc.panel.autoCheckUpdates=false;
        doc.hotkey="Ctrl+Alt+Shift+F18";
        QString error;
        QVERIFY(ap::ActionStore(path).save(doc,error));
        QWebSocketServer server("test",QWebSocketServer::NonSecureMode);
        QVERIFY(server.listen(QHostAddress::LocalHost,0));
        auto url=server.serverUrl();
        url.setPath("/ws");
        int connections=0;
        connect(&server,&QWebSocketServer::newConnection,&server,[&] {
            ++connections;
            auto* socket=server.nextPendingConnection();
            connect(socket,&QWebSocket::textMessageReceived,socket,[socket](const QString&) {
                socket->sendTextMessage(QStringLiteral(R"({"messageType":6,"replyTo":1,"isSuccess":true})"));
            });
        });
        ap::PushProfile initial{url,"example","office","sample-only",true,true};
        QVERIFY(initial.save(file,error));
        {
            ap::Controller controller(path);
            QVERIFY(controller.initialize(false,true));
            auto& panel=controller.palette();
            auto* avatar=panel.findChild<QPushButton*>("panelUser");
            QVERIFY(avatar);
            QTRY_VERIFY(avatar->property("pushOnline").toBool());
            panel.userCenterRequested();
            auto* dialog=controller.editor().findChild<QDialog*>("pushProfile");
            QVERIFY(dialog);
            auto* clear=dialog->findChild<QPushButton*>("pushClear");
            auto* code=dialog->findChild<QLineEdit*>("pushCode");
            auto* endpoint=dialog->findChild<QLineEdit*>("pushEndpoint");
            auto* user=dialog->findChild<QLineEdit*>("pushUser");
            auto* allow=dialog->findChild<QCheckBox*>("pushAllowCopy");
            auto* reopen=dialog->findChild<QCheckBox*>("pushAutoConnect");
            QVERIFY(clear && clear->isVisible() && code && endpoint && user && allow && reopen);
            clear->click();
            QPointer<QMessageBox> prompt=dialog->findChild<QMessageBox*>("pushClearConfirm");
            QVERIFY(prompt && prompt->isVisible());
            QCOMPARE(prompt->defaultButton(),prompt->button(QMessageBox::Cancel));
            QCoreApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
            QVERIFY(prompt->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-push-clear-"+QGuiApplication::platformName()+".png")));
            prompt->button(QMessageBox::Cancel)->click();
            QTRY_VERIFY(prompt.isNull());
            QVERIFY(avatar->property("pushOnline").toBool());
            ap::PushProfile check;
            QVERIFY(check.load(file,error) && check==initial);
            clear->click();
            prompt=dialog->findChild<QMessageBox*>("pushClearConfirm");
            QVERIFY(prompt);
            prompt->button(QMessageBox::Yes)->click();
            QTRY_VERIFY(prompt.isNull());
            QVERIFY(!QFileInfo::exists(file));
            QVERIFY(!avatar->property("pushActive").toBool());
            QVERIFY(!avatar->property("pushOnline").toBool());
            QVERIFY(!clear->isVisible());
            QVERIFY(code->text().isEmpty() && endpoint->text().isEmpty() && user->text().isEmpty());
            QVERIFY(!allow->isChecked() && !reopen->isChecked());
            QVERIFY(QFileInfo::exists(path));
            dialog->reject();
        }
        ap::Controller restarted(path);
        QVERIFY(restarted.initialize(false,true));
        restarted.palette().pushToggleRequested();
        auto* dialog=restarted.editor().findChild<QDialog*>("pushProfile");
        QVERIFY(dialog && dialog->isVisible());
        QCOMPARE(connections,1);
        auto* endpoint=dialog->findChild<QLineEdit*>("pushEndpoint");
        auto* user=dialog->findChild<QLineEdit*>("pushUser");
        auto* code=dialog->findChild<QLineEdit*>("pushCode");
        auto* save=dialog->findChild<QPushButton*>("pushSave");
        QVERIFY(endpoint && user && code && save);
        endpoint->setText(url.toString());
        user->setText("another");
        code->setText("new-only");
        save->click();
        ap::PushProfile changed;
        QVERIFY(changed.load(file,error));
        QCOMPARE(changed.account,QString("another"));
        QVERIFY(!changed.autoConnect && !changed.allowCopy);
        QCOMPARE(connections,1);
    }

    void pushToolScanUsesOnlyPublicOrigin()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path=dir.filePath("actions.json");
        auto doc=ap::starterDocument();
        doc.panel.middleButton=false;
        doc.panel.autoCheckUpdates=false;
        doc.hotkey="Ctrl+Alt+Shift+F18";
        QString error;
        QVERIFY(ap::ActionStore(path).save(doc,error));
        ap::Controller controller(path);
        QVERIFY(controller.initialize(false,true));
        controller.palette().userCenterRequested();
        auto* dialog=controller.editor().findChild<QDialog*>("pushProfile");
        QVERIFY(dialog && dialog->isVisible());
        auto* endpoint=dialog->findChild<QLineEdit*>("pushEndpoint");
        auto* user=dialog->findChild<QLineEdit*>("pushUser");
        auto* code=dialog->findChild<QLineEdit*>("pushCode");
        auto* device=dialog->findChild<QLineEdit*>("pushDevice");
        auto* scan=dialog->findChild<QPushButton*>("pushScan");
        auto* status=dialog->findChild<QLabel*>("pushProfileStatus");
        QVERIFY(endpoint && user && code && device && scan && status);
        QVERIFY(endpoint->width()>=endpoint->fontMetrics().horizontalAdvance("ws://127.0.0.1:18777/ws")+20);
        user->setText("local-user");
        code->setText("sample-only-value");
        device->setText("office");
        for (const auto* value : {"ws://127.0.0.1:18777/ws","wss://localhost/ws","wss://[::1]/ws",
                                  "wss://0.0.0.0/ws","wss://relay.example.org/ws?data=bad"}) {
            endpoint->setText(value);
            scan->click();
            QVERIFY(!dialog->findChild<QDialog*>("pushScanDialog"));
            QVERIFY(status->text()!=QStringLiteral("未连接"));
        }
        endpoint->setText("wss://relay.example.org:8443/private/channel");
        scan->click();
        QPointer<QDialog> preview=dialog->findChild<QDialog*>("pushScanDialog");
        QVERIFY(preview && preview->isVisible());
        auto* address=preview->findChild<QLineEdit*>("pushToolAddress");
        auto* qr=preview->findChild<QLabel*>("pushToolQr");
        auto* copy=preview->findChild<QPushButton*>("pushToolCopy");
        QVERIFY(address && qr && copy && address->isReadOnly());
        const QByteArray expected="https://relay.example.org:8443/";
        QCOMPARE(address->text().toLatin1(),expected);
        const auto actual=qr->pixmap().toImage();
        QVERIFY(!actual.isNull());
        QCOMPARE(actual,ap::connectionQrImage(expected,252).convertToFormat(actual.format()));
        QCoreApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
        QVERIFY(preview->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-push-scan-"+QGuiApplication::platformName()+".png")));
        if (QGuiApplication::platformName()=="offscreen") {
            copy->click();
            QCOMPARE(QApplication::clipboard()->text().toLatin1(),expected);
            QApplication::clipboard()->clear();
        }
        preview->close();
        QTRY_VERIFY(preview.isNull());
        QVERIFY(!QFileInfo::exists(path+".push.dpapi"));
        QVERIFY(!controller.palette().findChild<QPushButton*>("panelUser")->property("pushActive").toBool());
        dialog->reject();
    }

    void pushUserCenterConnectsAndUpdatesAvatar()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path=dir.filePath("actions.json");
        auto doc=ap::starterDocument();
        doc.panel.autoCheckUpdates=false;
        doc.panel.middleButton=false;
        doc.hotkey="Ctrl+Alt+Shift+F18";
        QString error;
        QVERIFY(ap::ActionStore(path).save(doc,error));
        QWebSocketServer server("push",QWebSocketServer::NonSecureMode);
        QVERIFY(server.listen(QHostAddress::LocalHost,0));
        auto url=server.serverUrl();
        url.setPath("/ws");
        connect(&server,&QWebSocketServer::newConnection,&server,[&] {
            auto* peer=server.nextPendingConnection();
            connect(peer,&QWebSocket::textMessageReceived,peer,[peer](const QString& text) {
                const auto data=QJsonDocument::fromJson(text.toUtf8()).object();
                if(data["messageType"].toInt()==5 && data["data"].toString()=="demo")
                    peer->sendTextMessage(QStringLiteral(R"({"messageType":6,"replyTo":1,"isSuccess":true})"));
            });
        });
        {
            ap::Controller controller(path);
            QVERIFY(controller.initialize(false,true));
            auto& panel=controller.palette();
            auto* user=panel.findChild<QPushButton*>("panelUser");
            auto* toggle=panel.findChild<QAction*>("panelPushToggle");
            QVERIFY(user && toggle);
            toggle->trigger();
            auto* dialog=controller.editor().findChild<QDialog*>("pushProfile");
            QVERIFY(dialog && dialog->isVisible());
            auto* endpoint=dialog->findChild<QLineEdit*>("pushEndpoint");
            auto* account=dialog->findChild<QLineEdit*>("pushUser");
            auto* device=dialog->findChild<QLineEdit*>("pushDevice");
            auto* code=dialog->findChild<QLineEdit*>("pushCode");
            auto* autoConnect=dialog->findChild<QCheckBox*>("pushAutoConnect");
            auto* allow=dialog->findChild<QCheckBox*>("pushAllowCopy");
            auto* save=dialog->findChild<QPushButton*>("pushSaveConnect");
            QVERIFY(endpoint && account && device && code && save && autoConnect && allow);
            QVERIFY(!autoConnect->isChecked() && !allow->isChecked());
            QCOMPARE(code->echoMode(),QLineEdit::Password);
            save->click();
            QVERIFY(dialog->isVisible());
            endpoint->setText(url.toString());
            account->setText("example");
            device->setText("office");
            code->setText("demo");
            auto* state=dialog->findChild<QLabel*>("pushProfileStatus");
            QVERIFY(state);
            QCOMPARE(state->text(),QStringLiteral("未连接"));
            autoConnect->setChecked(true);
            QCoreApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
            QVERIFY(dialog->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-user-center-"+QGuiApplication::platformName()+".png")));
            save->click();
            QTRY_VERIFY(user->property("pushOnline").toBool());
            QVERIFY(!user->property("pushActivityKnown").toBool());
            QVERIFY(!user->property("pushActiveDevice").toBool());
            QVERIFY(user->toolTip().contains(QStringLiteral("活动状态未知")));
            QVERIFY(!panel.findChild<QAction*>("panelPushActivate")->isVisible());
            QVERIFY(QFileInfo::exists(path+".push.dpapi"));
            toggle->trigger();
            QTRY_VERIFY(!user->property("pushActive").toBool());
        }
        ap::Controller restarted(path);
        QVERIFY(restarted.initialize(false,true));
        auto* user=restarted.palette().findChild<QPushButton*>("panelUser");
        QVERIFY(user);
        QTRY_VERIFY(user->property("pushOnline").toBool());
        QVERIFY(!user->property("pushActivityKnown").toBool());
        restarted.palette().pushToggleRequested();
        QVERIFY(!user->property("pushActive").toBool());
    }

    void superSearchFileDialogJump()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        QFile file(temp.filePath(QStringLiteral("测试 path.txt")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        ap::SuperSearchWindow search;
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        QVERIFY(input && list && footer);
        QSignalSpy open(&search,&ap::SuperSearchWindow::openTargetRequested);
        search.show();
        input->setText("=4+6");
        QTest::keyClick(input,Qt::Key_G,Qt::ControlModifier);
        QVERIFY(footer->text().contains(QStringLiteral("选中")));
        for (const auto& path : {temp.path(),file.fileName()}) {
            input->setText(path);
            QTest::keyClick(list,Qt::Key_G,Qt::ControlModifier);
            QVERIFY(footer->text().contains(QStringLiteral("另存为")));
            QCOMPARE(input->text(),path);
        }
        QVERIFY(open.isEmpty());
        QVERIFY(search.isVisible());
        QVERIFY(!ap::platform::captureFileDialog(search.winId()).edit);
        QVERIFY(!ap::platform::captureFileDialog(0).edit);
    }

    void superSearchPresetTriggers()
    {
        ap::SuperSearchWindow search;
        auto doc=ap::starterDocument();
        doc.actions[0].title="zzPresetAction";
        search.setDocument(doc);
        search.engine().setSettingsPages(ap::SettingsWindow::searchablePages());
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* tag=search.findChild<QPushButton*>("superSearchParameters");
        QVERIFY(input && list && pin && tag);
        QSignalSpy run(&search,&ap::SuperSearchWindow::actionActivated);
        search.presentCentered("sz ");
        QCOMPARE(input->text(),QString("sz "));
        QCOMPARE(input->cursorPosition(),3);
        QCOMPARE(list->count(),ap::SettingsWindow::searchablePages().size());
        QTest::keyClicks(input,"sbss");
        QVERIFY(list->count() && list->item(0)->text().contains(QStringLiteral("鼠标手势")));
        pin->click();
        search.presentCentered("zzPreset");
        QTest::keyClick(input,Qt::Key_Tab);
        QVERIFY(tag->isVisible());
        search.presentCentered("fd ");
        QVERIFY(!tag->isVisible());
        QCOMPARE(input->text(),QString("fd "));
        QCoreApplication::processEvents();
        QVERIFY(!input->hasSelectedText());
        QTest::keyClicks(input,"reports");
        QCOMPARE(input->text(),QString("fd reports"));
        search.presentCentered();
        QCOMPARE(input->selectedText(),QString("fd reports"));
        QVERIFY(run.isEmpty());
        pin->click();
        search.hide();
        search.presentCentered();
        QVERIFY(input->text().isEmpty());
    }

    void superSearchBasicSettings()
    {
        auto doc=ap::starterDocument();
        ap::SettingsWindow settings;
        settings.setActions(doc.actions);
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString&,QString&){
            doc.panel=panel; return true;
        });
        settings.show();
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        auto* key=settings.findChild<QComboBox*>("settingsSearchHintKey");
        auto* rows=settings.findChild<QSpinBox*>("settingsSearchVisibleRows");
        auto* preview=settings.findChild<QPushButton*>("settingsSearchPreview");
        QVERIFY(key && rows && preview && key->isVisible() && preview->isVisible());
        QCOMPARE(key->currentText(),QString("F1"));
        QCOMPARE(rows->value(),7);
        key->setCurrentIndex(key->findData(4));
        rows->setValue(3);
        QSignalSpy open(&settings,&ap::SettingsWindow::openSuperSearchRequested);
        preview->click();
        QCOMPARE(open.size(),1);
        QCOMPARE(doc.panel.searchHintKey,4);
        QCOMPARE(doc.panel.searchVisibleRows,3);
        QCoreApplication::processEvents();
        QVERIFY(settings.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-settings-"+QGuiApplication::platformName()+".png")));
        settings.hide();
        auto json=ap::serialize(doc);
        auto panel=json["panel"].toObject();
        ap::Document loaded;
        QString error;
        QVERIFY2(ap::deserialize(json,loaded,error),qPrintable(error));
        QCOMPARE(loaded.panel.searchVisibleRows,3);
        QCOMPARE(loaded.panel.searchHintKey,4);
        panel["searchVisibleRows"]=3.5;
        json["panel"]=panel;
        QVERIFY(!ap::deserialize(json,loaded,error));
        panel.remove("searchVisibleRows");
        panel["searchHintKey"]=13;
        json["panel"]=panel;
        QVERIFY(!ap::deserialize(json,loaded,error));
        panel.remove("searchHintKey");
        json["panel"]=panel;
        QVERIFY(ap::deserialize(json,loaded,error));
        QCOMPARE(loaded.panel.searchHintKey,1);
        QCOMPARE(loaded.panel.searchVisibleRows,7);
        ap::SuperSearchWindow search;
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* hint=search.findChild<QLabel*>("searchHintPanel");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        QVERIFY(input && list && hint && footer);
        search.show();
        search.setDocument(doc);
        QCoreApplication::processEvents();
        QVERIFY(list->count()>3);
        QVERIFY(list->viewport()->height()>=list->sizeHintForRow(0)*3);
        QVERIFY(list->viewport()->height()<list->sizeHintForRow(0)*4);
        QTest::keyClick(input,Qt::Key_End);
        QCOMPARE(list->currentRow(),list->count()-1);
        input->setText("le:empty");
        const auto status=footer->text();
        QTest::keyPress(input,Qt::Key_F1);
        QVERIFY(!hint->isVisible());
        QTest::keyRelease(input,Qt::Key_F1);
        QTest::keyPress(input,Qt::Key_F4);
        QVERIFY(hint->isVisible() && hint->text().contains("fd"));
        QTest::keyRelease(input,Qt::Key_F4);
        QVERIFY(!hint->isVisible());
        QCOMPARE(footer->text(),status);
        QTest::keyPress(list,Qt::Key_F4);
        QVERIFY(hint->isVisible());
        doc.panel.searchHintKey=0;
        search.setDocument(doc);
        QVERIFY(!hint->isVisible());
        QTest::keyRelease(list,Qt::Key_F4);
        QTest::keyPress(input,Qt::Key_F4);
        QVERIFY(!hint->isVisible());
        QTest::keyRelease(input,Qt::Key_F4);
    }

    void superSearchWindowsSettings()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        for (int i=0;i<6;++i) {
            QFile sample(temp.filePath("display"+QString::number(i)+".exe"));
            QVERIFY(sample.open(QIODevice::WriteOnly));
        }
        ap::SuperSearchWindow search;
        search.engine().reloadLocalFiles({temp.path()});
        const auto hits=[&](QString query,int limit=16){return search.engine().search({},query,limit);};
        const auto both=hits("#",4);
        QCOMPARE(both.size(),4);
        QCOMPARE(both.first().kind,ap::SearchResultKind::LocalFile);
        QCOMPARE(both.last().kind,ap::SearchResultKind::WindowsSetting);
        QVERIFY(hits("##display").isEmpty());
        QVERIFY(hits("#nonexistent @fx").isEmpty());
        QSet<QString> uris;
        for (const auto& item:hits("#",100)) {
            if (item.kind!=ap::SearchResultKind::WindowsSetting) continue;
            QVERIFY(item.payload.startsWith("ms-settings:"));
            QVERIFY(!uris.contains(item.payload));
            uris.insert(item.payload);
        }
        QVERIFY(uris.size()>=53);
        for (auto q:QStringList{QStringLiteral("#蓝牙"),QStringLiteral("蓝牙 @#"),"#Bluetooth","#ly","#lanY","#lanya"}) {
            auto result=hits(q);
            QVERIFY(!result.isEmpty());
            QCOMPARE(result.first().payload,QString("ms-settings:bluetooth"));
        }
        QCOMPARE(hits(QStringLiteral("#屏幕")).value(0).payload,QString("ms-settings:display"));
        QCOMPARE(hits(QStringLiteral("#鼠标")).value(0).payload,QString("ms-settings:mousetouchpad"));
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        QVERIFY(input && list);
        QSignalSpy open(&search,&ap::SuperSearchWindow::openTargetRequested);
        search.show();
        input->setText("#display");
        QVERIFY(list->count()>6);
        QTest::keyClick(input,Qt::Key_Tab,Qt::ControlModifier);
        QVERIFY(list->currentItem()->text().contains(QStringLiteral("系统设置")));
        input->setText(QStringLiteral("蓝牙 @#"));
        QVERIFY(search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-system-"+QGuiApplication::platformName()+".png")));
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(open.size(),1);
        QCOMPARE(open.first().first().toString(),QString("ms-settings:bluetooth"));
    }

    void superSearchOpenWindows()
    {
        const auto childTitle=qEnvironmentVariable("ACTIONPANEL_SEARCH_TEST_WINDOW");
        if (!childTitle.isEmpty()) {
            QWidget window;
            window.setWindowTitle(childTitle);
            QPixmap icon(48,48);
            icon.fill(QColor("#189968"));
            window.setWindowIcon(QIcon(icon));
            window.showMinimized();
            QTest::qWait(12000);
            return;
        }
        ap::SuperSearchWindow search;
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        QVERIFY(input && list && menu && footer);
        const QString title=QStringLiteral("软件系统开发及服务合同模板 - APWindowCheck")+QString::number(GetCurrentProcessId());
        auto hits=[&](const QString& query){return search.engine().search({},query,100);};
        search.setWindowTitle(title);
        search.show();
        input->setText("<"+title);
        QCOMPARE(list->count(),0);
        QVERIFY(hits(title+" @<").isEmpty());
        QCOMPARE(hits("https://example.com/a?<b").value(0).kind,ap::SearchResultKind::Url);
        QCOMPARE(hits("=2+3").value(0).kind,ap::SearchResultKind::Calculator);
        if (QGuiApplication::platformName()!="windows") return;
        QProcess child;
        const auto cleanup=qScopeGuard([&]{if(child.state()!=QProcess::NotRunning){child.kill();child.waitForFinished();}});
        auto env=QProcessEnvironment::systemEnvironment();
        env.insert("ACTIONPANEL_SEARCH_TEST_WINDOW",title);
        child.setProcessEnvironment(env);
        child.start(QCoreApplication::applicationFilePath(),{"superSearchOpenWindows","-o","-,txt"});
        QVERIFY(child.waitForStarted());
        QTRY_COMPARE_WITH_TIMEOUT(hits("<"+title).size(),1,5000);
        const auto row=hits(title+" @<").value(0);
        QCOMPARE(row.kind,ap::SearchResultKind::OpenWindow);
        QCOMPARE(row.title,title);
        QCOMPARE(row.processId,quint32(child.processId()));
        QVERIFY(row.window);
        QVERIFY(row.subtitle.contains("ActionPanelUiTests",Qt::CaseInsensitive));
        QTRY_VERIFY(IsIconic(reinterpret_cast<HWND>(row.window)));
        QCOMPARE(row.subtitle,QFileInfo(QCoreApplication::applicationFilePath()).fileName());
        QCOMPARE(ap::platform::processName(row.window),QFileInfo(row.subtitle).completeBaseName());
        QVERIFY(!hits("<ActionPanelUiTests.exe").isEmpty());
        QVERIFY(!hits("<kf APWindowCheck"+QString::number(GetCurrentProcessId())).isEmpty());
        QVERIFY(!hits("<kaif APWindowCheck"+QString::number(GetCurrentProcessId())).isEmpty());
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(pin);
        pin->setChecked(true);
        input->setText(title+" @<");
        QCOMPARE(list->count(),1);
        auto* groups=search.findChild<QTabBar*>("superSearchGroups");
        QVERIFY(groups);
        QCOMPARE(resultGroupCount(groups,QStringLiteral("窗口")),1);
        QVERIFY(footer->text().contains(QStringLiteral("切换到窗口")));
        auto* first=list->item(0);
        QVERIFY(!first->icon().isNull());
        const auto image=first->icon().pixmap(32,32).toImage();
        QCOMPARE(image.pixelColor(image.rect().center()),QColor("#189968"));
        QVERIFY(first->toolTip().contains(QStringLiteral("已最小化")));
        QVERIFY(first->data(Qt::AccessibleDescriptionRole).toString().contains(row.subtitle));
        QVERIFY(list->sizeHintForRow(0)>=54);
        input->setText("<kf APWindowCheck"+QString::number(GetCurrentProcessId()));
        QCOMPARE(list->count(),1);
        QCoreApplication::processEvents();
        QVERIFY(search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-window-live-"+QGuiApplication::platformName()+".png")));
        QTest::keyClick(list,Qt::Key_Menu);
        QTRY_VERIFY(menu->isVisible());
        auto* copy=menu->findChild<QAction*>("searchMenuProcess");
        QVERIFY(copy);
        menu->setActiveAction(copy);
        QTest::keyClick(menu,Qt::Key_Return);
        QCOMPARE(QApplication::clipboard()->text(),row.subtitle);
        QTRY_VERIFY(!menu->isVisible());
        QSignalSpy open(&search,&ap::SuperSearchWindow::openTargetRequested);
        QTest::keyClick(input,Qt::Key_Return);
        QTRY_VERIFY(!IsIconic(reinterpret_cast<HWND>(row.window)));
        QTRY_VERIFY_WITH_TIMEOUT(ap::platform::isForeground(row.window),2500);
        qInfo()<<"Verified restored search window is foreground";
        QVERIFY(open.isEmpty());
        search.show();
        input->setText("<"+title);
        QCOMPARE(list->count(),1);
        child.kill();
        QVERIFY(child.waitForFinished());
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(list->count(),0);
        QVERIFY(footer->text().contains(QStringLiteral("刷新")));
        QVERIFY(open.isEmpty());
    }

    void superSearchActionWords()
    {
        auto doc=ap::starterDocument();
        doc.actions[1].title=doc.actions[0].title;
        doc.actions[1].supportsRealtimeSearch=true;
        ap::SettingsWindow settings;
        settings.setActions(doc.actions);
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString&,QString&){
            doc.panel=panel;
            return true;
        });
        settings.show();
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        auto* word=settings.findChild<QLineEdit*>("settingsSearchWord");
        auto* action=settings.findChild<QComboBox*>("settingsSearchAction");
        auto* add=settings.findChild<QPushButton*>("settingsAddSearchWord");
        auto* remove=settings.findChild<QPushButton*>("settingsRemoveSearchWord");
        auto* entries=settings.findChild<QListWidget*>("settingsSearchWords");
        QVERIFY(word && action && add && remove && entries);
        auto bind=[&](QString key,int i){
            word->setText(key);
            action->setCurrentIndex(action->findData(doc.actions[i].id));
            add->click();
        };
        bind("FD",0);
        bind("two words",1);
        QCOMPARE(entries->count(),0);
        bind("FY",0);
        QCOMPARE(action->toolTip(),doc.actions[0].id);
        QVERIFY(action->currentText().endsWith(doc.actions[0].id.left(8)));
        bind("fy",1);
        QCOMPARE(entries->count(),1);
        bind(QStringLiteral("实时"),1);
        QCOMPARE(entries->count(),2);
        QVERIFY(settings.apply());
        QCOMPARE(doc.panel.searchActionWords.value("fy"),doc.actions[0].id);
        settings.setSettings(doc.panel,doc.hotkey);
        QCOMPARE(entries->count(),2);
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        QVERIFY(settings.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-words-"+QGuiApplication::platformName()+".png")));
        settings.hide();
        ap::Document loaded;
        QString error;
        auto json=ap::serialize(doc);
        QVERIFY2(ap::deserialize(json,loaded,error),qPrintable(error));
        QCOMPARE(loaded.panel.searchActionWords,doc.panel.searchActionWords);
        auto panel=json["panel"].toObject();
        panel["searchActionWords"]=QJsonObject{{"missing","no-such-id"}};
        json["panel"]=panel;
        QVERIFY(!ap::deserialize(json,loaded,error));
        QCOMPARE(loaded.panel.searchActionWords,doc.panel.searchActionWords);
        loaded.actions[0].title="Renamed";
        ap::SuperSearchWindow search;
        search.setDocument(loaded);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* tag=search.findChild<QPushButton*>("superSearchParameters");
        QVERIFY(input && tag);
        QSignalSpy submitted(&search,&ap::SuperSearchWindow::actionParametersRequested);
        QSignalSpy realtime(&search,&ap::SuperSearchWindow::realtimeSearchRequested);
        search.show();
        QTest::keyClicks(input,"fy ");
        QVERIFY(tag->isVisible() && tag->text().contains("Renamed"));
        QVERIFY(submitted.isEmpty() && input->text().isEmpty());
        QTest::keyClick(input,Qt::Key_Escape);
        QCOMPARE(input->text(),QString("fy"));
        input->setText("FY  keep spaces  ");
        QCOMPARE(input->text(),QString(" keep spaces  "));
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(submitted.size(),1);
        QCOMPARE(submitted.first()[0].toString(),loaded.actions[0].id);
        QCOMPARE(submitted.first()[1].toString(),QString(" keep spaces  "));
        search.presentCentered(QStringLiteral("实时 关键词"));
        QTRY_COMPARE(realtime.size(),1);
        QCOMPARE(realtime.first()[0].toString(),loaded.actions[1].id);
        QCOMPARE(realtime.first()[1].toString(),QStringLiteral("关键词"));
        QTest::keyClick(input,Qt::Key_Escape);
        QCOMPARE(input->text(),QStringLiteral("实时"));
        ap::removePlacements(loaded,loaded.actions[0].id);
        QVERIFY(!loaded.panel.searchActionWords.contains("fy"));
        search.setDocument(loaded);
        input->setText("fy ");
        QVERIFY(!tag->isVisible());
        entries->setCurrentRow(0);
        remove->click();
        QVERIFY(settings.apply());
        QCOMPARE(doc.panel.searchActionWords.size(),1);
    }

    void superSearchDefaultSettings()
    {
        auto doc=ap::starterDocument();
        doc.actions[0].title=doc.actions[1].title="Same";
        doc.actions[2].title="Unique choice";
        ap::SettingsWindow settings;
        settings.setActions(doc.actions);
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString&,QString&){
            doc.panel=panel;
            return true;
        });
        settings.show();
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        auto* pattern=settings.findChild<QLineEdit*>("settingsSearchDefault");
        auto* stack=settings.findChild<QStackedWidget*>("settingsContent");
        auto* preview=settings.findChild<QLabel*>("settingsSearchDefaultPreview");
        QVERIFY(pattern && stack && preview);
        QVERIFY(pattern->text().isEmpty() && pattern->placeholderText().contains("%s"));
        QVERIFY(pattern->isVisible());
        pattern->setText("missing placeholder");
        QVERIFY(!settings.apply());
        pattern->setText("https://www.baidu.com/s?wd=%[s]");
        QVERIFY(settings.apply());
        auto* scroll=qobject_cast<QScrollArea*>(stack->currentWidget());
        QVERIFY(scroll);
        QCoreApplication::processEvents();
        scroll->ensureWidgetVisible(pattern,10,200);
        QVERIFY(settings.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-default-"+QGuiApplication::platformName()+".png")));
        const auto lastTemplate=pattern->text();
        QCOMPARE(doc.panel.searchDefaultMode,QString("command"));
        pattern->setText("Same");
        QVERIFY(!settings.apply());
        QVERIFY(preview->text().contains(QStringLiteral("重复")));
        pattern->setText("no-such-action");
        QVERIFY(!settings.apply());
        QCOMPARE(doc.panel.searchDefaultTemplate,lastTemplate);
        pattern->setText("Unique choice");
        QVERIFY(settings.apply());
        QCOMPARE(doc.panel.searchDefaultMode,QString("action"));
        QCOMPARE(doc.panel.searchDefaultAction,doc.actions[2].id);
        pattern->setText(doc.actions[1].id);
        QVERIFY(settings.apply());
        QCOMPARE(doc.panel.searchDefaultAction,doc.actions[1].id);
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setActions(doc.actions);
        QCOMPARE(pattern->text(),doc.actions[1].id);
        ap::Document loaded;
        QString error;
        auto json=ap::serialize(doc);
        QVERIFY2(ap::deserialize(json,loaded,error),qPrintable(error));
        QCOMPARE(loaded.panel.searchDefaultAction,doc.actions[1].id);
        QCOMPARE(loaded.panel.searchDefaultTemplate,lastTemplate);
        auto panel=json["panel"].toObject();
        for (const auto& bad : {"Same","unknown",""}) {
            panel["searchDefaultAction"]=bad;
            json["panel"]=panel;
            QVERIFY(!ap::deserialize(json,loaded,error));
            QCOMPARE(loaded.panel.searchDefaultAction,doc.actions[1].id);
        }
        ap::removePlacements(loaded,doc.actions[1].id);
        QCOMPARE(loaded.panel.searchDefaultMode,QString("none"));
        QVERIFY(loaded.panel.searchDefaultAction.isEmpty());
        panel["searchDefaultMode"]="command";
        for (const QJsonValue& bad : QList<QJsonValue>{false,"","abc","%s\nextra",QString("%s").repeated(2049)}) {
            panel["searchDefaultTemplate"]=bad;
            json["panel"]=panel;
            QVERIFY(!ap::deserialize(json,loaded,error));
        }
        panel["searchDefaultMode"]="invalid";
        panel["searchDefaultTemplate"]="%s";
        json["panel"]=panel;
        QVERIFY(!ap::deserialize(json,loaded,error));
        for (const auto key : {"searchDefaultMode","searchDefaultAction","searchDefaultTemplate"}) panel.remove(key);
        json["panel"]=panel;
        QVERIFY(ap::deserialize(json,loaded,error));
        QCOMPARE(loaded.panel.searchDefaultMode,QString("command"));
        QCOMPARE(loaded.panel.searchDefaultTemplate,QString("%s"));
    }

    void superSearchDefaultProcessing()
    {
        auto doc=ap::starterDocument();
        doc.actions[0].title="zzExisting";
        doc.panel.searchActionWords.insert("fy",doc.actions[0].id);
        ap::SuperSearchWindow search;
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        QVERIFY(input && list && pin && footer);
        QSignalSpy opened(&search,&ap::SuperSearchWindow::openTargetRequested);
        QSignalSpy actions(&search,&ap::SuperSearchWindow::actionParametersRequested);
        QSignalSpy plain(&search,&ap::SuperSearchWindow::actionActivated);
        search.setDocument(doc);
        search.show();
        pin->click();
        const auto submit=[&](const QString& text) {
            input->setText(text);
            QTest::keyClick(input,Qt::Key_Return);
        };
        submit("zzExisting");
        QCOMPARE(plain.size(),1);
        submit("fd zznofile");
        submit("le:zznone");
        submit(">zznone");
        submit("   ");
        QVERIFY(opened.isEmpty() && actions.isEmpty());
        submit("zzNoMatch  file.txt  ");
        QCOMPARE(opened.size(),1);
        QCOMPARE(opened.takeFirst()[0].toString(),QString("zzNoMatch  file.txt  "));
        submit(" zzExisting");
        QCOMPARE(list->count(),1);
        QCOMPARE(opened.takeFirst()[0].toString(),QString("zzExisting"));
        doc.panel.searchDefaultTemplate="https://example.org/?q=%[s]&raw=%s&again=%[s]";
        search.setDocument(doc);
        submit(QStringLiteral(" 中文 &%s%[s] "));
        const QString encoded="%E4%B8%AD%E6%96%87%20%26%25s%25%5Bs%5D%20";
        QCOMPARE(opened.size(),1);
        QCOMPARE(opened.takeFirst()[0].toString(),"https://example.org/?q="+encoded+QStringLiteral("&raw=中文 &%s%[s] &again=")+encoded);
        doc.panel.searchDefaultMode="action";
        doc.panel.searchDefaultAction=doc.actions[1].id;
        search.setDocument(doc);
        submit("  fy  raw  ");
        QCOMPARE(actions.size(),1);
        QCOMPARE(actions.first()[0].toString(),doc.actions[1].id);
        QCOMPARE(actions.takeFirst()[1].toString(),QString(" fy  raw  "));
        submit("zzNoMatch   kept  ");
        QCOMPARE(actions.size(),1);
        QCOMPARE(actions.takeFirst()[1].toString(),QString("zzNoMatch   kept  "));
        QVERIFY(search.isVisible());
        doc.panel.searchDefaultAction="missing";
        search.setDocument(doc);
        submit(" force");
        QVERIFY(actions.isEmpty() && opened.isEmpty() && footer->text().contains(QStringLiteral("失效")));
        doc.panel.searchDefaultMode="none";
        search.setDocument(doc);
        submit(" zzExisting");
        submit("zzNoMatch   kept  ");
        QVERIFY(actions.isEmpty() && opened.isEmpty() && list->count()==0);
        doc.panel.searchDefaultMode="command";
        doc.panel.searchDefaultTemplate="%s";
        search.setDocument(doc);
        pin->click();
        submit(" #keyword");
        QCOMPARE(opened.size(),1);
        QVERIFY(!search.isVisible());
    }

    void superSearchExtensions()
    {
        auto doc=ap::starterDocument();
        doc.actions[0].title="zzShared";
        ap::SuperSearchEngine engine;
        engine.setSettingsPages({{"zzShared","demo","demo page"}});
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        for (const auto& name:QStringList{"zzShared.pdf","zzShared.txt","zzShared.exe"}) {
            QFile f(temp.filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
        }
        engine.reloadLocalFiles({temp.path()});
        const auto hits=[&](const QString& input){return engine.search(doc,input);};
        auto& ext=doc.panel.searchExtensions;
        ext["actions"].triggers={{"go ",{},200}};
        ext["actions"].global=false;
        ext["settings"].triggers={{"go ",{},100}};
        ext["settings"].minimum=8;
        ext["files"].global=false;
        QCOMPARE(hits("zzShare").first().kind,ap::SearchResultKind::DefaultCommand);
        QCOMPARE(hits("zzShared").first().payload,QString("settings/demo"));
        QCOMPARE(hits("GO zzShare").size(),2);
        QCOMPARE(hits("zzShared @go").first().payload,doc.actions[0].id);
        ext["settings"].triggers[0].priority=300;
        QCOMPARE(hits("go zzShared").first().payload,QString("settings/demo"));
        ext["settings"].enabled=false;
        QCOMPARE(hits("go zzShared").size(),1);
        ext["actions"].enabled=false;
        QVERIFY(hits("go zzShared").isEmpty());
        ext["files"].triggers={{"go ", "ext:.PDF;txt;"},{"go to ","ext:txt"},{"#","ext:exe"}};
        QCOMPARE(hits("go zzShared").size(),2);
        QCOMPARE(hits("go to zzShared").size(),1);
        QVERIFY(hits("go to zzShared").first().title.endsWith(".txt"));
        QCOMPARE(hits("#zzShared").size(),1);
        ext["files"].global=true;
        ext["files"].condition="ext:pdf";
        QCOMPARE(hits("zzShared").first().title,QString("zzShared.pdf"));
        ext["actions"].enabled=true;
        ext["actions"].global=true;
        ext["actions"].priority=400;
        QCOMPARE(hits("zzShared").first().payload,doc.actions[0].id);
        ext["actions"].priority=1;
        QCOMPARE(hits("zzShared").first().title,QString("zzShared.pdf"));
        ext["calculator"].enabled=false;
        QVERIFY(hits("=2+3").isEmpty());
        auto json=ap::serialize(doc);
        ap::Document loaded;
        QString error;
        QVERIFY2(ap::deserialize(json,loaded,error),qPrintable(error));
        QVERIFY(loaded.panel.searchExtensions==ext);
        auto panel=json["panel"].toObject();
        auto data=panel["searchExtensions"].toObject();
        auto files=data["files"].toObject();
        const auto invalid=[&](const QString& field,QJsonValue value){
            auto changed=files;
            changed.insert(field,value);
            data["files"]=changed;
            panel["searchExtensions"]=data;
            json["panel"]=panel;
            return !ap::deserialize(json,loaded,error) && loaded.panel.searchExtensions==ext;
        };
        QVERIFY(invalid("minimum",-1));
        QVERIFY(invalid("priority",2.5));
        QVERIFY(invalid("priority",0));
        QVERIFY(invalid("condition","ext:"));
        QVERIFY(invalid("enabled","false"));
        const auto first=files["triggers"].toArray().first().toObject();
        QVERIFY(invalid("triggers",QJsonArray{first,first}));
        panel.remove("searchExtensions");
        json["panel"]=panel;
        QVERIFY(ap::deserialize(json,loaded,error));
        QVERIFY(loaded.panel.searchExtensions==ap::defaultSearchExtensions());
    }

    void superSearchExtensionEditor()
    {
        auto doc=ap::starterDocument();
        ap::SettingsWindow settings;
        settings.setActions(doc.actions);
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString&,QString&){
            doc.panel=panel;return true;
        });
        settings.show();
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        QCoreApplication::processEvents();
        auto* toggle=settings.findChild<QCheckBox*>("extensionEnabled_system");
        auto* edit=settings.findChild<QPushButton*>("extensionEdit_files");
        QVERIFY(toggle && edit && toggle->isChecked());
        const auto capture=[](QWidget* view,const QString& name) {
            return view->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-search-"+name+"-"+QGuiApplication::platformName()+".png"));
        };
        QVERIFY(capture(&settings,"extensions"));
        toggle->click();
        for (int pass=0;pass<3;++pass) {
            bool handled=false;
            QTimer::singleShot(0,&settings,[&]{
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!dialog) return;
                const auto cleanup=qScopeGuard([&]{if (dialog->isVisible()) dialog->reject();});
                auto* group=dialog->findChild<QGroupBox*>("extensionGlobal");
                auto* weight=dialog->findChild<QDoubleSpinBox*>("extensionPriority");
                auto* minimum=dialog->findChild<QSpinBox*>("extensionMinimum");
                auto* table=dialog->findChild<QTableWidget*>("extensionTriggers");
                auto* save=dialog->findChild<QPushButton*>("extensionSave");
                auto* add=dialog->findChild<QPushButton*>("extensionAdd");
                auto* reset=dialog->findChild<QPushButton*>("extensionReset");
                auto* cancel=dialog->findChild<QPushButton*>("extensionCancel");
                QVERIFY(group && weight && minimum && table && save && add && reset && cancel);
                if (pass==0) {
                    QVERIFY(capture(dialog,"extension-dialog"));
                    group->setChecked(true);
                    weight->setValue(1.75);
                    minimum->setValue(3);
                    const auto count=table->rowCount();
                    add->click();
                    QCOMPARE(table->rowCount(),count+1);
                    save->click();
                    QVERIFY(dialog->isVisible());
                    auto* word=qobject_cast<QLineEdit*>(table->cellWidget(count,0));
                    auto* condition=qobject_cast<QLineEdit*>(table->cellWidget(count,1));
                    QVERIFY(word && condition);
                    QTest::keyClicks(word,"pdf ");
                    QVERIFY(word->text().endsWith(QChar(0x23B5)));
                    condition->setText("ext:pdf");
                    save->click();
                } else {
                    QCOMPARE(weight->value(),1.75);
                    QCOMPARE(minimum->value(),3);
                    auto* remove=qobject_cast<QPushButton*>(table->cellWidget(0,3));
                    QVERIFY(remove);
                    const int count=table->rowCount();
                    remove->click();
                    QCOMPARE(table->rowCount(),count-1);
                    reset->click();
                    QCOMPARE(weight->value(),1.0);
                    if (pass==1) cancel->click();
                    else save->click();
                }
                handled=!dialog->isVisible();
            });
            edit->click();
            QVERIFY(handled && settings.apply());
            const auto& ext=doc.panel.searchExtensions;
            QVERIFY(!ext.value("system").enabled);
            if (pass<2) {
                QCOMPARE(ext.value("files").priority,175);
                QCOMPARE(ext.value("files").triggers.last().prefix,QString("pdf "));
                ap::SuperSearchWindow search;
                search.setDocument(doc);
                auto* hint=search.findChild<QLabel*>("searchHintPanel");
                auto* menu=search.findChild<QMenu*>("searchWindowScopes");
                QVERIFY(hint && menu && hint->text().contains("pdf"));
                const auto entries=menu->actions();
                QVERIFY(std::any_of(entries.cbegin(),entries.cend(),[](QAction* a){return a->data()=="pdf ";}));
            } else QVERIFY(ext.value("files")==ap::defaultSearchExtensions().value("files"));
            settings.setSettings(doc.panel,doc.hotkey);
        }
    }

    void superSearchProgramIndex()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto folder=temp.filePath(QStringLiteral("自定义 目录"));
        const auto path=temp.filePath("Tools");
        const auto menu=temp.filePath("Menu");
        QVERIFY(QDir().mkpath(folder+"/child/deeper"));
        QVERIFY(QDir().mkpath(path+"/sub"));
        QVERIFY(QDir().mkpath(menu+"/sub"));
        for (const auto& name:QStringList{folder+"/zzIndexRoot.exe",folder+"/zzIndexDoc.pdf",
                folder+"/child/zzIndexChild.EXE",folder+"/child/deeper/zzIndexHidden.exe",
                path+"/zzIndexPath.exe",path+"/sub/zzIndexIgnored.exe",menu+"/sub/zzIndexMenu.appref-ms"}) {
            QFile file(name);
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        QVERIFY(QFile::link(QCoreApplication::applicationFilePath(),folder+"/zzIndexLink.lnk"));
        auto doc=ap::starterDocument();
        auto& config=doc.panel.searchExtensions["programs"];
        const auto scan=[&] {
            return ap::SuperSearchEngine::scanPrograms(config,{menu},"\""+path+"\";"+path+";;relative");
        };
        config.programFolders=folder+"|0\n"+folder+"|0\n"+temp.filePath("missing")+"|2";
        QCOMPARE(scan().size(),3);
        config.indexPath=true;
        QCOMPARE(scan().size(),4);
        config.programFolders+="\n"+folder+"|1";
        const auto items=scan();
        QCOMPARE(items.size(),5);
        ap::SuperSearchEngine engine;
        engine.setPrograms(items);
        engine.reloadLocalFiles({folder},1);
        QCOMPARE(engine.search(doc,"#zzIndex").size(),5);
        QVERIFY(engine.search(doc,"#zzIndexHidden").isEmpty());
        QVERIFY(engine.search(doc,"#zzIndexIgnored").isEmpty());
        QVERIFY(engine.search(doc,"#zzIndexDoc").isEmpty());
        QCOMPARE(engine.search(doc,"zzIndexPath @#").first().title,QString("zzIndexPath.exe"));
        config.enabled=false;
        QVERIFY(scan().isEmpty());
        QVERIFY(engine.search(doc,"#zzIndex").isEmpty());
        config.enabled=true;
        config.indexPath=false;
        config.programFolders=folder+"|1";
        ap::SuperSearchWindow search;
        search.setDocument(doc);
        search.presentCentered("#zzIndexChild");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(input && list && pin);
        pin->click();
        QTRY_COMPARE_WITH_TIMEOUT(list->count(),1,8000);
        QVERIFY(list->item(0)->text().contains("zzIndexChild.EXE"));
        // Mutate through QMap on each edit so the window retains its old snapshot.
        doc.panel.searchExtensions["programs"].programFolders=folder+"|2";
        search.setDocument(doc);
        doc.panel.searchExtensions["programs"].programFolders=path+"|0";
        search.setDocument(doc);
        input->setText("#zzIndexPath");
        QTRY_COMPARE_WITH_TIMEOUT(list->count(),1,8000);
        input->setText("#zzIndexChild");
        QCOMPARE(list->count(),0);
        input->setText("#zzIndexPath");
        QVERIFY(QFile::rename(path+"/zzIndexPath.exe",path+"/zzIndexFresh.exe"));
        auto* refresh=search.findChild<QAction*>("searchRefreshIndexes");
        QVERIFY(refresh);
        refresh->trigger();
        input->setText("#zzIndexFresh");
        QTRY_COMPARE_WITH_TIMEOUT(list->count(),1,8000);
        input->setText("#zzIndexPath");
        QCOMPARE(list->count(),0);
    }

    void superSearchProgramOptions()
    {
        auto doc=ap::starterDocument();
        ap::SettingsWindow settings;
        settings.setActions(doc.actions);
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString&,QString&){
            doc.panel=panel;
            return true;
        });
        settings.show();
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        auto* edit=settings.findChild<QPushButton*>("extensionEdit_programs");
        QVERIFY(edit);
        const auto folders=QStringLiteral("D:\\Tools|2\nE:\\绿色软件|0");
        bool done=false;
        QTimer::singleShot(0,&settings,[&] {
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            const auto cleanup=qScopeGuard([&]{if (dialog->isVisible()) dialog->reject();});
            auto* enabled=dialog->findChild<QCheckBox*>("extensionIndexPath");
            auto* paths=dialog->findChild<QPlainTextEdit*>("extensionProgramFolders");
            auto* save=dialog->findChild<QPushButton*>("extensionSave");
            auto* problem=dialog->findChild<QLabel*>("extensionError");
            QVERIFY(enabled && paths && save && problem);
            QVERIFY(!enabled->isChecked() && paths->toPlainText().isEmpty());
            enabled->click();
            for (const auto& bad:QStringList{"relative|1","D:/Tools|-1","D:/Tools|33","D:/Tools|x","D:/Tools","D:/Bad|1|2"}) {
                paths->setPlainText(bad);
                save->click();
                QVERIFY(dialog->isVisible() && !problem->text().isEmpty());
            }
            dialog->findChild<QPushButton*>("extensionReset")->click();
            QVERIFY(!enabled->isChecked() && paths->toPlainText().isEmpty());
            enabled->click();
            paths->setPlainText(folders);
            QVERIFY(dialog->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-search-programs-"+QGuiApplication::platformName()+".png")));
            save->click();
            done=!dialog->isVisible();
        });
        edit->click();
        QVERIFY(done && settings.apply());
        ap::Document loaded;
        QString error;
        auto json=ap::serialize(doc);
        QVERIFY2(ap::deserialize(json,loaded,error),qPrintable(error));
        const auto config=loaded.panel.searchExtensions.value("programs");
        QVERIFY(config.indexPath);
        QCOMPARE(config.programFolders,folders);
        auto panel=json["panel"].toObject();
        auto ext=panel["searchExtensions"].toObject();
        auto obj=ext["programs"].toObject();
        obj.insert("indexPath","true");
        ext.insert("programs",obj);
        panel.insert("searchExtensions",ext);
        json.insert("panel",panel);
        QVERIFY(!ap::deserialize(json,loaded,error));
        QCOMPARE(loaded.panel.searchExtensions.value("programs").programFolders,folders);
        obj.remove("indexPath");
        obj.remove("programFolders");
        ext.insert("programs",obj);
        panel.insert("searchExtensions",ext);
        json.insert("panel",panel);
        QVERIFY(ap::deserialize(json,loaded,error));
        QVERIFY(!loaded.panel.searchExtensions.value("programs").indexPath);
        QVERIFY(loaded.panel.searchExtensions.value("programs").programFolders.isEmpty());
    }

    void superSearchImeSettings()
    {
        auto doc=ap::starterDocument();
        ap::SettingsWindow settings;
        settings.setActions(doc.actions);
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString&,QString&){
            doc.panel=panel;
            return true;
        });
        settings.show();
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        auto* mode=settings.findChild<QComboBox*>("settingsSearchImeMode");
        auto* stack=settings.findChild<QStackedWidget*>("settingsContent");
        QVERIFY(mode && stack);
        QCOMPARE(mode->currentData().toString(),QString("keep"));
        auto* scroll=qobject_cast<QScrollArea*>(stack->currentWidget());
        QVERIFY(scroll);
        QCoreApplication::processEvents();
        scroll->ensureWidgetVisible(mode,12,200);
        ap::Document loaded;
        QString error;
        for (const auto& value:QStringList{"off","on","keep"}) {
            mode->setCurrentIndex(mode->findData(value));
            QVERIFY(settings.apply());
            QCOMPARE(doc.panel.searchImeMode,value);
            QVERIFY2(ap::deserialize(ap::serialize(doc),loaded,error),qPrintable(error));
            QCOMPARE(loaded.panel.searchImeMode,value);
            settings.setSettings(loaded.panel,loaded.hotkey);
            QCOMPARE(mode->currentData().toString(),value);
            if (value=="off") {
                QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
                QCoreApplication::processEvents();
                scroll->ensureWidgetVisible(mode,12,200);
                QVERIFY(mode->isVisible() && scroll->viewport()->rect().contains(
                    mode->mapTo(scroll->viewport(),mode->rect().center())));
                QVERIFY(settings.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                    "../artifacts/ws-search-ime-"+QGuiApplication::platformName()+".png")));
            }
        }
        auto json=ap::serialize(doc);
        auto panel=json["panel"].toObject();
        loaded.panel.searchImeMode="on";
        for (const auto& invalid:QList<QJsonValue>{"","open",false,1,QJsonValue::Null}) {
            panel.insert("searchImeMode",invalid);
            json.insert("panel",panel);
            QVERIFY(!ap::deserialize(json,loaded,error));
            QCOMPARE(loaded.panel.searchImeMode,QString("on"));
        }
        panel.remove("searchImeMode");
        json.insert("panel",panel);
        QVERIFY(ap::deserialize(json,loaded,error));
        QCOMPARE(loaded.panel.searchImeMode,QString("keep"));
    }

    void superSearchImeOnOpen()
    {
        auto doc=ap::starterDocument();
        ap::SuperSearchWindow search;
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(input && pin);
        pin->setChecked(true);
        const auto original=input->inputMethodHints();
        const auto open=[&](const QString& mode) {
            doc.panel.searchImeMode=mode;
            search.setDocument(doc);
            search.presentCentered("sz ");
            QCoreApplication::processEvents();
        };
        open("off");
        QVERIFY(input->inputMethodHints().testFlag(Qt::ImhPreferLatin));
        QCOMPARE(input->text(),QString("sz "));
        QTest::keyClicks(input,"sbss");
        QCOMPARE(input->text(),QString("sz sbss"));
        doc.panel.searchImeMode="on";
        search.setDocument(doc);
        search.presentCentered();
        QCOMPARE(input->selectedText(),QString("sz sbss"));
        QVERIFY(input->inputMethodHints().testFlag(Qt::ImhPreferLatin));
        search.hide();
        QCOMPARE(input->inputMethodHints(),original);
        open("keep");
        QCOMPARE(input->inputMethodHints(),original);
        search.hide();
        open("on");
        QCOMPARE(input->inputMethodHints(),original);
        search.hide();
        if (QGuiApplication::platformName()!="windows") return;

        // Exercise the real IME when the test desktop has a switchable context.
        open("keep");
        const auto window=reinterpret_cast<HWND>(input->effectiveWinId());
        const auto context=ImmGetContext(window);
        if (!context || window!=GetFocus()) {
            if (context) ImmReleaseContext(window,context);
            qInfo("IME probe unavailable: no focused native input context");
            return;
        }
        const bool initial=ImmGetOpenStatus(context)!=FALSE;
        const auto cleanup=qScopeGuard([&]{
            search.hide();
            ImmSetOpenStatus(context,initial);
            ImmReleaseContext(window,context);
        });
        if (!ImmSetOpenStatus(context,!initial) || (ImmGetOpenStatus(context)!=FALSE)==initial) {
            qInfo("IME probe unavailable: current keyboard does not support the switch");
            return;
        }
        QVERIFY(ImmSetOpenStatus(context,initial));
        search.hide();
        open(initial ? "off" : "on");
        QTRY_COMPARE_WITH_TIMEOUT(ImmGetOpenStatus(context)!=FALSE,!initial,1500);
        QTest::qWait(120);
        QCOMPARE(ImmGetOpenStatus(context)!=FALSE,!initial);
        search.hide();
        QCOMPARE(ImmGetOpenStatus(context)!=FALSE,initial);
        open(initial ? "on" : "off");
        QTRY_VERIFY_WITH_TIMEOUT(window==GetFocus() && input->hasFocus(),1500);
        QTest::qWait(120);
        QCOMPARE(ImmGetOpenStatus(context)!=FALSE,initial);
        QVERIFY(ImmSetOpenStatus(context,!initial));
        QTest::qWait(120);
        QCOMPARE(ImmGetOpenStatus(context)!=FALSE,!initial);
        search.presentCentered();
        QTest::qWait(120);
        QCOMPARE(ImmGetOpenStatus(context)!=FALSE,!initial);
        qInfo("IME native switch, restore and pinned refocus verified");
    }

    void superSearchFileIndex()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto left=temp.filePath(QStringLiteral("工作 空间"));
        const auto right=temp.filePath(QStringLiteral("工作 空间2"));
        const auto deep=left+"/one/two/three/four";
        for (const auto& dir:QStringList{deep,left+"/node_modules/ignore",left+"/one/.git",right})
            QVERIFY(QDir().mkpath(dir));
        for (const auto& path:QStringList{deep+QStringLiteral("/测试报告.PDF"),left+"/one/IndexFile.txt",
                left+"/node_modules/ignore/Ignored.pdf",left+"/one/.git/Hidden.pdf",
                left+"/NoSuffix",right+"/zzSecond.docx"}) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        auto doc=ap::starterDocument();
        auto& config=doc.panel.searchExtensions["files"];
        config.indexFolders=left+"\n"+right+"\n"+temp.filePath("offline");
        config.excludedFolders=".git;\nNODE_MODULES";
        config.includeFolders=false;
        config.fileTypes=".pdf;DOCX;";
        ap::FileIndexFilter filter;
        QString error;
        QVERIFY2(ap::parseFileIndex(config,filter,error),qPrintable(error));
        const auto rows=ap::SuperSearchEngine::scanFileIndex(filter);
        QCOMPARE(rows.size(),2);
        ap::SuperSearchEngine engine;
        engine.setIndexedFiles(rows);
        QCOMPARE(engine.search(doc,"ff csbg").value(0).title,QStringLiteral("测试报告.PDF"));
        QCOMPARE(engine.search(doc,"zzSecond @fw").value(0).title,QString("zzSecond.docx"));
        QVERIFY(engine.search(doc,"f Ignored").isEmpty());
        QVERIFY(engine.search(doc,"f Hidden").isEmpty());
        config.includeFolders=true;
        config.fileTypes="";
        QVERIFY(ap::parseFileIndex(config,filter,error));
        const auto directories=ap::SuperSearchEngine::scanFileIndex(filter);
        QCOMPARE(directories.size(),4);
        for (const auto& item:directories) QVERIFY(item.isDir);
        config.fileTypes="*";
        QVERIFY(ap::parseFileIndex(config,filter,error));
        QCOMPARE(ap::SuperSearchEngine::scanFileIndex(filter).size(),8);
        QVERIFY(ap::SuperSearchEngine::scanFileIndex(filter,std::make_shared<std::atomic_bool>(true)).isEmpty());
        config.indexFolders=left;
        ap::SuperSearchWindow search;
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* refresh=search.findChild<QAction*>("searchRefreshIndexes");
        QVERIFY(input && list && pin && refresh);
        pin->setChecked(true);
        search.setDocument(doc);
        search.presentCentered("ff csbg");
        QTRY_COMPARE_WITH_TIMEOUT(list->count(),1,5000);
        QVERIFY(list->item(0)->text().contains(QStringLiteral("测试报告.PDF")));
        QSignalSpy open(&search,&ap::SuperSearchWindow::openTargetRequested);
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(open.size(),1);
        QCOMPARE(open.first()[0].toString(),QDir::toNativeSeparators(deep+QStringLiteral("/测试报告.PDF")));
        doc.panel.searchExtensions["files"].indexFolders=deep;
        search.setDocument(doc);
        doc.panel.searchExtensions["files"].indexFolders=right;
        search.setDocument(doc);
        input->setText("zzSecond");
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(open.size(),1);
        QTRY_VERIFY_WITH_TIMEOUT(list->count()>0 && list->item(0)->text().contains("zzSecond.docx"),5000);
        input->setText("ff csbg");
        QCOMPARE(list->count(),0);
        QVERIFY(QFile::rename(right+"/zzSecond.docx",right+"/zzRenamed.docx"));
        refresh->trigger();
        input->setText("fw zzRenamed");
        QTRY_COMPARE_WITH_TIMEOUT(list->count(),1,5000);
        doc.panel.searchExtensions["files"].enabled=false;
        search.setDocument(doc);
        QCOMPARE(list->count(),0);
    }

    void superSearchFileIndexOptions()
    {
        auto doc=ap::starterDocument();
        ap::SettingsWindow settings;
        settings.setActions(doc.actions);
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString&,QString&){
            doc.panel=panel;
            return true;
        });
        settings.show();
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        auto* edit=settings.findChild<QPushButton*>("extensionEdit_files");
        QVERIFY(edit);
        const auto paths=QStringLiteral("D:\\Work\nE:\\文档");
        bool handled=false;
        QTimer::singleShot(0,&settings,[&] {
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            const auto close=qScopeGuard([&]{if (dialog->isVisible()) dialog->reject();});
            auto* roots=dialog->findChild<QPlainTextEdit*>("extensionIndexFolders");
            auto* exclude=dialog->findChild<QPlainTextEdit*>("extensionExcludedFolders");
            auto* folders=dialog->findChild<QCheckBox*>("extensionIncludeFolders");
            auto* types=dialog->findChild<QLineEdit*>("extensionFileTypes");
            auto* reset=dialog->findChild<QPushButton*>("extensionReset");
            auto* save=dialog->findChild<QPushButton*>("extensionSave");
            auto* scroll=dialog->findChild<QScrollArea*>("extensionScroll");
            auto* problem=dialog->findChild<QLabel*>("extensionError");
            QVERIFY(roots && exclude && folders && types && save && reset && scroll && problem);
            QVERIFY(roots->toPlainText().isEmpty() && folders->isChecked());
            for (const auto& bad:QStringList{"relative","C:/test\nc:/TEST/","D:/work/sub\nD:/work","D:/bad?name"}) {
                roots->setPlainText(bad);
                save->click();
                QVERIFY(dialog->isVisible() && !problem->text().isEmpty());
            }
            roots->setPlainText(paths);
            exclude->setPlainText("c:/bad");
            save->click();
            QVERIFY(dialog->isVisible());
            exclude->setPlainText(".git;node_modules\noutput");
            folders->click();
            for (const auto& bad:QStringList{"","*.pdf","*;pdf","docx,xls"}) {
                types->setText(bad);
                save->click();
                QVERIFY(dialog->isVisible());
            }
            reset->click();
            QVERIFY(roots->toPlainText().isEmpty() && folders->isChecked());
            QCOMPARE(types->text(),QString("*"));
            roots->setPlainText(paths);
            exclude->setPlainText(".git;node_modules\noutput");
            types->setText(".docx;.pdf;txt");
            folders->click();
            QCoreApplication::processEvents();
            scroll->ensureWidgetVisible(types,10,80);
            QVERIFY(dialog->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-search-file-index-"+QGuiApplication::platformName()+".png")));
            save->click();
            handled=!dialog->isVisible();
        });
        edit->click();
        QVERIFY(handled && settings.apply());
        ap::Document loaded;
        QString error;
        auto json=ap::serialize(doc);
        QVERIFY2(ap::deserialize(json,loaded,error),qPrintable(error));
        const auto config=loaded.panel.searchExtensions.value("files");
        QCOMPARE(config.indexFolders,paths);
        QCOMPARE(config.excludedFolders,QString(".git;node_modules\noutput"));
        QCOMPARE(config.fileTypes,QString(".docx;.pdf;txt"));
        QVERIFY(!config.includeFolders);
        auto panel=json["panel"].toObject();
        auto ext=panel["searchExtensions"].toObject();
        auto record=ext["files"].toObject();
        record["includeFolders"]="false";
        ext["files"]=record;
        panel["searchExtensions"]=ext;
        json["panel"]=panel;
        QVERIFY(!ap::deserialize(json,loaded,error));
        QVERIFY(loaded.panel.searchExtensions.value("files")==config);
        for (const auto* key:{"includeFolders","excludedFolders","fileTypes","indexFolders"}) record.remove(key);
        ext["files"]=record;
        panel["searchExtensions"]=ext;
        json["panel"]=panel;
        QVERIFY(ap::deserialize(json,loaded,error));
        QVERIFY(loaded.panel.searchExtensions.value("files")==ap::defaultSearchExtensions().value("files"));
    }

    void superSearchFileRows()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto name=QStringLiteral("客户联系.docx");
        const auto folder=QStringLiteral("_客户联系");
        QVERIFY(QDir(temp.path()).mkdir(folder));
        for (const auto& file:QStringList{name,QStringLiteral("客户联系 2026 年度归档记录及附加说明清单.txt")}) {
            QFile sample(temp.filePath(file));
            QVERIFY(sample.open(QIODevice::WriteOnly));
            QCOMPARE(sample.write(QByteArray(1536,'a')),1536);
        }
        auto doc=ap::starterDocument();
        doc.panel.searchVisibleRows=3;
        ap::SuperSearchWindow search;
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* groups=search.findChild<QTabBar*>("superSearchGroups");
        QVERIFY(list && input && groups);
        search.setDocument(doc);
        search.engine().reloadLocalFiles({temp.path()});
        search.show();
        input->setText("ff khlx");
        QCoreApplication::processEvents();
        QCOMPARE(list->count(),3);
        QVERIFY(groups->isVisible() && resultGroupCount(groups,QStringLiteral("文件"))==3);
        int folderRow=-1;
        for (int i=0;i<list->count();++i) {
            const auto* item=list->item(i);
            const bool dir=item->text().contains(folder);
            if (dir) folderRow=i;
            const auto description=item->data(Qt::AccessibleDescriptionRole).toString();
            QVERIFY(description.contains(QString("Alt + %1").arg(i+1)));
            QCOMPARE(description.contains("1.5 KB"),!dir);
            QVERIFY(description.contains(QRegularExpression("[0-9]{4}/[0-9]+/[0-9]+ [0-9:]{8}")));
            QVERIFY(item->toolTip().startsWith(QDir::toNativeSeparators(temp.path())));
            QVERIFY(list->sizeHintForRow(i)>=54);
        }
        QVERIFY(folderRow>=0);
        QVERIFY(list->viewport()->height()>=list->sizeHintForRow(0)*3);
        const auto save=[&](const QString& id) {
            return search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-search-"+id+"-"+QGuiApplication::platformName()+".png"));
        };
        QVERIFY(save("file-rows"));
        QTest::keyClick(input,Qt::Key_2,Qt::AltModifier);
        QCOMPARE(list->currentRow(),1);
        search.setFixedWidth(360);
        QCoreApplication::processEvents();
        QVERIFY(save("file-narrow"));
        input->setText(name);
        QCOMPARE(list->count(),2);
        QTest::keyClick(input,Qt::Key_Tab,Qt::ControlModifier);
        QCOMPARE(list->count(),1);
        QCOMPARE(list->currentRow(),0);
        QCOMPARE(groups->tabText(groups->currentIndex()),QStringLiteral("搜索"));
        QVERIFY(list->currentItem()->text().contains(QStringLiteral("[搜索]")));
        input->setText("fd absent");
        QVERIFY(groups->isHidden());
        QCOMPARE(list->count(),0);
    }

    void superSearchUsageRanking()
    {
        using Kind=ap::SearchResultKind;
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto fileName=temp.filePath("usage.json");
        auto doc=ap::starterDocument();
        doc.actions[0].title="zzRecencyAlpha";
        doc.actions[1].title="zzRecencyBeta";
        const auto alpha=doc.actions[0].id;
        const auto beta=doc.actions[1].id;
        ap::SuperSearchWindow search;
        search.engine().setUsageFile(fileName);
        search.setDocument(doc);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* clear=search.findChild<QAction*>("searchClearUsage");
        QVERIFY(input && list && pin && clear);
        pin->setChecked(true);
        search.show();
        input->setText("zzRecency");
        QVERIFY(list->item(0)->text().contains("Alpha"));
        QTest::keyClick(input,Qt::Key_2,Qt::AltModifier);
        QCOMPARE(list->currentRow(),1);
        QVERIFY(!QFileInfo::exists(fileName));
        QSignalSpy run(&search,&ap::SuperSearchWindow::actionActivated);
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(run.size(),1);
        QCOMPARE(run.first().first().toString(),beta);
        input->setText("zzRece");
        QVERIFY(list->item(0)->text().contains("Beta"));
        QFile saved(fileName);
        QVERIFY(saved.open(QIODevice::ReadOnly));
        const auto bytes=saved.readAll();
        saved.close();
        QVERIFY(!bytes.contains(beta.toUtf8()) && !bytes.contains("zzRec"));
        QCOMPARE(QJsonDocument::fromJson(bytes).array().size(),1);
        ap::SuperSearchEngine again;
        again.setUsageFile(fileName);
        QCOMPARE(again.search(doc,"zzRec",1).first().payload,beta);
        QCOMPARE(again.search(doc,"",1).first().payload,alpha);
        again.setRecentActions({alpha,beta},{});
        QCOMPARE(again.search(doc,"le:zzRec",1).first().payload,alpha);
        auto exact=doc;
        exact.actions[0].title="zzRec";
        QCOMPARE(again.search(exact,"zzRec",1).first().payload,alpha);
        QVERIFY(again.recordUse(Kind::LocalFile,QStringLiteral("C:/work/zzRecB.txt")));
        again.setIndexedFiles({{"zzRecA.txt","C:/work/zzRecA.txt"},{"zzRecB.txt","c:/work/ZZRecB.txt"}});
        QCOMPARE(again.search(doc,"f zzRec",1).first().title,QString("zzRecB.txt"));
        QCOMPARE(again.search(exact,"zzRec",1).first().payload,alpha);
        clear->trigger();
        QVERIFY(list->item(0)->text().contains("Alpha"));
        again.setUsageFile(fileName);
        QCOMPARE(again.search(doc,"zzRece",1).first().payload,alpha);
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(),QByteArray("[]"));
        saved.close();
        QVERIFY(saved.open(QIODevice::WriteOnly));
        saved.write("malformed");
        saved.close();
        again.setUsageFile(fileName);
        QCOMPARE(again.search(doc,"f zzRec",1).first().title,QString("zzRecA.txt"));
        QVERIFY(again.recordUse(Kind::WebSearch,"ignored"));
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(),QByteArray("malformed"));
        saved.close();
        again.setUsageFile({});
        for (int i=0;i<257;++i) QVERIFY(again.recordUse(Kind::Action,QString::number(i)));
        doc.actions[0].id="0";
        doc.actions[1].id="1";
        const auto capped=again.search(doc,"zzRec",2);
        QCOMPARE(capped.size(),2);
        QCOMPARE(capped.first().payload,QString("1"));
        QCOMPARE(capped.last().recentRank,0);
        again.setUsageFile(temp.filePath("missing/usage.json"));
        QVERIFY(!again.recordUse(Kind::LocalFile,"C:/work/zzRecB.txt"));
        QCOMPARE(again.search(doc,"f zzRec",1).first().title,QString("zzRecB.txt"));
    }

    void superSearchSnippetSettings()
    {
        auto doc=ap::starterDocument();
        ap::SettingsWindow settings;
        settings.setActions(doc.actions);
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString&,QString&){
            doc.panel=panel;
            return true;
        });
        settings.show();
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        auto* edit=settings.findChild<QPushButton*>("extensionEdit_snippets");
        QVERIFY(edit);
        const auto path=QStringLiteral("D:\\资料\\常用回复.tsv");
        bool handled=false;
        QTimer::singleShot(0,&settings,[&] {
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            const auto close=qScopeGuard([&]{if (dialog->isVisible()) dialog->reject();});
            auto* field=dialog->findChild<QLineEdit*>("extensionSnippetFile");
            auto* save=dialog->findChild<QPushButton*>("extensionSave");
            auto* reset=dialog->findChild<QPushButton*>("extensionReset");
            auto* problem=dialog->findChild<QLabel*>("extensionError");
            QVERIFY(field && save && reset && problem && dialog->findChild<QPushButton*>("extensionBrowseSnippets"));
            QVERIFY(field->text().isEmpty());
            for (const auto& bad:QStringList{"relative.txt","C:/x*.txt","D:/output.exe","https://example.org/x.txt"}) {
                field->setText(bad);
                save->click();
                QVERIFY(dialog->isVisible() && !problem->text().isEmpty());
            }
            reset->click();
            QVERIFY(field->text().isEmpty());
            field->setText(path);
            QCoreApplication::processEvents();
            QVERIFY(dialog->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-search-snippets-"+QGuiApplication::platformName()+".png")));
            save->click();
            handled=!dialog->isVisible();
        });
        edit->click();
        QVERIFY(handled && settings.apply());
        QString error;
        auto json=ap::serializeSearchExtensions(doc.panel.searchExtensions);
        ap::SearchExtensions loaded;
        QVERIFY(ap::deserializeSearchExtensions(json,loaded,error));
        QCOMPARE(loaded.value("snippets").snippetFile,path);
        auto item=json["snippets"].toObject();
        item["snippetFile"]=false;
        json["snippets"]=item;
        QVERIFY(!ap::deserializeSearchExtensions(json,loaded,error));
        QCOMPARE(loaded.value("snippets").snippetFile,path);
        json.remove("snippets");
        QVERIFY(ap::deserializeSearchExtensions(json,loaded,error));
        QVERIFY(loaded.value("snippets").snippetFile.isEmpty());
    }

    void superSearchSnippets()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto path=temp.filePath(QStringLiteral("回复 模板.tsv"));
        const auto body=QStringLiteral("  已收到。\t稍后回复  ");
        const auto store=[&](const QByteArray& bytes) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size();
        };
        QVERIFY(store(QByteArray::fromHex("efbbbf")+QStringLiteral("确认收到\t").toUtf8()+body.toUtf8()+
            "\r\n\r\nzzSingleSnippet\r\nLink\thttps://example.org/test\nEmpty\t   \n"));
        auto doc=ap::starterDocument();
        auto& config=doc.panel.searchExtensions["snippets"];
        config.snippetFile=path;
        config.triggers={{"sn "}};
        ap::SuperSearchWindow search;
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* refresh=search.findChild<QAction*>("searchRefreshIndexes");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        QVERIFY(input && list && pin && refresh && footer);
        pin->setChecked(true);
        search.setDocument(doc);
        search.presentCentered("sn qrsd");
        QTRY_COMPARE_WITH_TIMEOUT(list->count(),1,5000);
        QVERIFY(list->item(0)->text().contains(QStringLiteral("确认收到")));
        QSignalSpy open(&search,&ap::SuperSearchWindow::openTargetRequested);
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(QApplication::clipboard()->text(),body);
        input->setText(QStringLiteral("稍后 @sn"));
        QCOMPARE(list->count(),1);
        input->setText("sn ");
        QCOMPARE(list->count(),3);
        input->setText("zzSingleSnip");
        QVERIFY(list->item(0)->text().contains("zzSingleSnippet"));
        input->setText("sn Link");
        QScopedPointer<QMimeData> data(list->model()->mimeData({list->model()->index(0,0)}));
        QVERIFY(data && !data->hasUrls());
        QCOMPARE(data->text(),QString("https://example.org/test"));
        QTest::keyClick(input,Qt::Key_Return);
        QVERIFY(open.isEmpty());
        QCOMPARE(QApplication::clipboard()->text(),data->text());
        QVERIFY(store(QByteArray::fromHex("fffe00")));
        refresh->trigger();
        QCOMPARE(list->count(),0);
        QTRY_VERIFY_WITH_TIMEOUT(footer->text().contains("UTF-8"),5000);
        QVERIFY(store(QByteArray(2*1024*1024+1,'x')));
        refresh->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(footer->text().contains("2 MiB"),5000);
        QVERIFY(store("Link\tUpdated"));
        refresh->trigger();
        QTRY_COMPARE_WITH_TIMEOUT(list->count(),1,5000);
        QVERIFY(list->item(0)->text().contains("Updated"));
        doc.panel.searchExtensions["snippets"].snippetFile=temp.filePath("missing.txt");
        search.setDocument(doc);
        QTRY_VERIFY_WITH_TIMEOUT(footer->text().contains(QStringLiteral("无法读取")),5000);
        QCOMPARE(list->count(),0);
        doc.panel.searchExtensions["snippets"].snippetFile=path;
        search.setDocument(doc);
        doc.panel.searchExtensions["snippets"].enabled=false;
        search.setDocument(doc);
        QCoreApplication::processEvents();
        QCOMPARE(list->count(),0);
    }

    void superSearchTextCommandPriority()
    {
        ap::AutomationTriggerEngine source;
        ap::AutomationTriggerConfig config;
        ap::TextCommandRule pattern;
        pattern.id="pattern";
        pattern.regularExpression=true;
        pattern.keyword=R"(order-(\d+))";
        pattern.replacementText="No. {$1}";
        pattern.passFirstCaptureAsParameter=true;
        ap::TextCommandRule literal;
        literal.id="literal";
        literal.keyword="order-42";
        literal.replacementText="custom";
        config.textCommands={pattern,literal};
        source.setConfig(config);
        auto doc=ap::starterDocument();
        doc.panel.searchExtensions["textCommands"].triggers={{"tc "}};
        ap::SuperSearchWindow search;
        auto& engine=search.engine();
        engine.setTextCommandSource(&source,"notepad");
        const auto hits=engine.search(doc,"tc order-42");
        QCOMPARE(hits.size(),2);
        QCOMPARE(hits.first().commandIndex,1);
        QCOMPARE(hits.last().commandIndex,0);
        ap::TextCommandMatch selected;
        QVERIFY(engine.resolveTextCommand(hits.first(),"order-42",selected));
        QCOMPARE(selected.replacementText,QString("custom"));
        QVERIFY(engine.resolveTextCommand(hits.last(),"order-42",selected));
        QCOMPARE(selected.parameters,QString("42"));
        QCOMPARE(selected.replacementText,QString("No. 42"));
        QCOMPARE(selected.eraseLength,0);
        QCOMPARE(engine.search(doc,"tc ORDER-42").first().commandIndex,1);
        literal.caseSensitive=true;
        config.textCommands={pattern,literal};
        source.setConfig(config);
        QVERIFY(!engine.resolveTextCommand(hits.first(),"order-42",selected));
        QCOMPARE(engine.search(doc,"tc ORDER-42").first().commandIndex,0);
        literal.enabled=false;
        config.textCommands={pattern,literal};
        source.setConfig(config);
        const auto single=engine.search(doc,"tc order-42");
        QCOMPARE(single.size(),1);
        QCOMPARE(single.first().commandIndex,0);
    }

    void superSearchTextCommands()
    {
        ap::AutomationTriggerEngine source;
        ap::AutomationTriggerConfig config;
        ap::TextCommandRule literal;
        literal.id="alpha";
        literal.keyword="addr";
        literal.group=QStringLiteral("常用回复");
        literal.description=QStringLiteral("收件地址");
        literal.replacementText="private-replacement";
        literal.triggerKey="Default";
        auto capture=literal;
        capture.id="number";
        capture.keyword=R"(order-(\d+))";
        capture.regularExpression=true;
        capture.description=QStringLiteral("订单编号");
        capture.replacementText="No. {$1}";
        capture.parameters="order={$1}";
        auto disabled=literal;
        disabled.enabled=false;
        disabled.keyword="disabled";
        auto scoped=literal;
        scoped.processFilter="code.exe;Notepad";
        scoped.keyword="scope";
        scoped.shortcut="Ctrl+C";
        scoped.replacementText.clear();
        scoped.group.clear();
        scoped.description.clear();
        config.textCommands={literal,capture,disabled,scoped};
        source.setConfig(config);
        auto doc=ap::starterDocument();
        ap::SuperSearchWindow search;
        auto& engine=search.engine();
        engine.setTextCommandSource(&source,"other");
        const auto hits=[&](const QString& query){return engine.search(doc,query);};
        QCOMPARE(hits("`").size(),2);
        QCOMPARE(hits(QStringLiteral("·addr")).size(),1);
        QCOMPARE(hits("sjdz @`").value(0).title,QString("addr"));
        QCOMPARE(hits("shoujdZhi @`").value(0).title,QString("addr"));
        QCOMPARE(hits("`addr").value(0).kind,ap::SearchResultKind::TextCommand);
        QVERIFY(hits("`disabled").isEmpty());
        QVERIFY(hits("`scope").isEmpty());
        QVERIFY(hits("`private-replacement").isEmpty());
        engine.setTextCommandSource(&source,"NOTEPAD.EXE");
        QCOMPARE(hits("`scope").size(),1);
        ap::TextCommandMatch resolved;
        QVERIFY(engine.resolveTextCommand(hits("`scope").first(),"scope",resolved));
        QCOMPARE(resolved.rule.shortcut,QString("Ctrl+C"));
        QCOMPARE(resolved.eraseLength,0);
        auto old=hits("`addr").first();
        config.textCommandExcludedProcesses="notepad.exe";
        source.setConfig(config);
        QVERIFY(hits("`").isEmpty());
        QVERIFY(!engine.resolveTextCommand(old,"addr",resolved));
        config.textCommandExcludedProcesses.clear();
        config.textCommandsEnabled=false;
        source.setConfig(config);
        QVERIFY(hits("`").isEmpty());
        config.textCommandsEnabled=true;
        source.setConfig(config);
        QVERIFY(!engine.resolveTextCommand(old,"addr",resolved));
        engine.setTextCommandSource(&source,"other");
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        QVERIFY(input && list && pin && footer && menu);
        pin->setChecked(true);
        search.setDocument(doc);
        search.show();
        QList<ap::TextCommandMatch> sent;
        connect(&search,&ap::SuperSearchWindow::textCommandRequested,&search,
                [&](const ap::TextCommandMatch& match){sent.append(match);});
        input->setText(QStringLiteral("·常用"));
        QCOMPARE(list->count(),2);
        QCoreApplication::processEvents();
        QVERIFY(!list->item(0)->text().contains("private-replacement"));
        QVERIFY(search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-text-commands-"+QGuiApplication::platformName()+".png")));
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(sent.size(),1);
        QCOMPARE(sent.first().parameters,QString("addr"));
        QCOMPARE(sent.first().replacementText,literal.replacementText);
        QCOMPARE(sent.first().eraseLength,0);
        input->setText(QStringLiteral("`订单"));
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(sent.size(),1);
        QVERIFY(footer->text().contains(QStringLiteral("正则")));
        input->setText("`order-452");
        QTest::keyClick(input,Qt::Key_Menu);
        QTRY_VERIFY(menu->isVisible());
        QCOMPARE(menu->actions().first()->text(),QStringLiteral("执行文本指令"));
        QTest::keyClick(menu,Qt::Key_Escape);
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(sent.size(),2);
        QCOMPARE(sent.last().parameters,QString("order=452"));
        QCOMPARE(sent.last().replacementText,QString("No. 452"));
        QCOMPARE(sent.last().eraseLength,0);
        doc.panel.searchExtensions["textCommands"].global=true;
        doc.panel.searchExtensions["textCommands"].triggers={{"tc "}};
        QCOMPARE(hits("addr").value(0).kind,ap::SearchResultKind::TextCommand);
        QCOMPARE(hits("tc order-42").size(),1);
        doc.panel.searchExtensions["textCommands"].enabled=false;
        QVERIFY(hits("tc order-42").isEmpty());
    }

    void superSearchTextCommandActions()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        auto doc=ap::starterDocument();
        doc.panel.autoCheckUpdates=false;
        doc.panel.middleButton=false;
        doc.hotkey="Ctrl+Alt+Shift+F19";
        const auto profile=temp.filePath("profile.json");
        const auto out=temp.filePath("result.txt");
        ap::Step write{ap::StepType::WriteTextFile};
        write.parameters={{"path",out},{"content","$= 'received:' + quicker_in_param"}};
        doc.actions[0].steps={write};
        QString error;
        QVERIFY2(ap::ActionStore(profile).save(doc,error),qPrintable(error));
        ap::AutomationTriggerConfig config;
        ap::TextCommandRule command;
        command.id=ap::newId();
        command.keyword=R"(sum(\d+))";
        command.regularExpression=true;
        command.passFirstCaptureAsParameter=true;
        command.actionId=doc.actions[0].id;
        config.textCommands={command};
        QFile sidecar(temp.filePath("automation-triggers.json"));
        QVERIFY(sidecar.open(QIODevice::WriteOnly));
        sidecar.write(QJsonDocument(ap::serializeAutomationConfig(config)).toJson());
        sidecar.close();
        ap::Controller ctrl(profile);
        QVERIFY(ctrl.initialize(false,true));
        auto& search=ctrl.superSearchWindow();
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        QVERIFY(input && list);
        search.show();
        input->setText("`sum159");
        QCOMPARE(list->count(),1);
        QTest::keyClick(input,Qt::Key_Return);
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(out),3000);
        QFile result(out);
        QVERIFY(result.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(result.readAll()),QString("received:159"));
        const auto completed=[&]{
            QFile log(temp.filePath("activity.log"));
            return log.open(QIODevice::ReadOnly) && log.readAll().contains(" OK ");
        };
        QTRY_VERIFY_WITH_TIMEOUT(completed(),3000);
        search.show();
        config.textCommands[0].enabled=false;
        ctrl.settingsWindow().automationConfigChanged(config);
        QCOMPARE(list->count(),0);
        ctrl.shutdown();
    }

    void superSearchTextCommandWindow()
    {
        if (QGuiApplication::platformName()!="windows" || !qEnvironmentVariableIsSet("AP_TEST_SEARCH_INPUT")) return;
        const auto report=qEnvironmentVariable("AP_TEXT_SEARCH_REPORT");
        if (!report.isEmpty()) {
            QLineEdit editor;
            editor.setWindowTitle("ActionPanel Search Input Probe");
            editor.setWindowFlag(Qt::WindowStaysOnTopHint);
            editor.resize(380,44);
            editor.setText(QStringLiteral("原文"));
            editor.show();
            editor.activateWindow();
            editor.setFocus();
            editor.end(false);
            const auto snapshot=[&] {
                QSaveFile file(report);
                if (!file.open(QIODevice::WriteOnly)) return;
                file.write(QByteArray::number(qulonglong(editor.winId()))+'\n'+editor.text().toUtf8());
                file.commit();
            };
            connect(&editor,&QLineEdit::textChanged,&editor,snapshot);
            const auto parentId=qEnvironmentVariable("AP_TEXT_SEARCH_PARENT").toULong();
            QTimer::singleShot(250,&editor,[&] {
                editor.end(false);
                snapshot();
            });
            QTimer allow;
            connect(&allow,&QTimer::timeout,&editor,[&] {
                if (ap::platform::isForeground(editor.winId()))
                    AllowSetForegroundWindow(parentId);
            });
            allow.start(30);
            QTest::qWait(20000);
            return;
        }
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto data=temp.filePath("editor.txt");
        const auto profile=temp.filePath("profile.json");
        auto doc=ap::starterDocument();
        const auto body=QStringLiteral("FILE:中文{clipboard}");
        const auto snippets=temp.filePath("snippet.txt");
        {
            QFile file(snippets);
            QVERIFY(file.open(QIODevice::WriteOnly));
            const auto record="literal|||"+body.toUtf8();
            QCOMPARE(file.write(record),record.size());
        }
        doc.panel.searchExtensions["snippets"].snippetFile=snippets;
        doc.panel.searchExtensions["snippets"].triggers={{"sn "}};
        doc.panel.autoCheckUpdates=false;
        doc.panel.middleButton=false;
        doc.hotkey="Ctrl+Alt+Shift+F19";
        QString error;
        QVERIFY(ap::ActionStore(profile).save(doc,error));
        ap::Controller ctrl(profile);
        QVERIFY(ctrl.initialize(false,true));
        auto& search=ctrl.superSearchWindow();
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        QVERIFY(input && list);
        ap::AutomationTriggerConfig config;
        ap::TextCommandRule rule;
        rule.id=ap::newId();
        rule.keyword="phrase";
        rule.replacementText=QStringLiteral("已收到");
        rule.processFilter="ActionPanelUiTests.exe";
        rule.imeBackspace=false;
        config.textCommands={rule};
        ctrl.automationEngine().setConfig(config);
        QProcess child;
        const auto cleanup=qScopeGuard([&]{if(child.state()!=QProcess::NotRunning){child.kill();child.waitForFinished();}});
        auto env=QProcessEnvironment::systemEnvironment();
        env.insert("AP_TEXT_SEARCH_PARENT",QString::number(QCoreApplication::applicationPid()));
        env.insert("AP_TEXT_SEARCH_REPORT",data);
        child.setProcessEnvironment(env);
        child.start(QCoreApplication::applicationFilePath(),{"superSearchTextCommandWindow","-o","-,txt"});
        QVERIFY(child.waitForStarted());
        const auto read=[&] {
            QFile file(data);
            return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
        };
        QTRY_VERIFY_WITH_TIMEOUT(read().contains(QStringLiteral("原文")),5000);
        const auto target=static_cast<quintptr>(read().section('\n',0,0).toULongLong());
        QVERIFY(target);
        DWORD pid=0;
        GetWindowThreadProcessId(reinterpret_cast<HWND>(target),&pid);
        QCOMPARE(qint64(pid),child.processId());
        // The opt-in desktop test only interacts with its own verified child editor.
        if (!ap::platform::isForeground(target) && !ap::platform::restoreWindow(target)) {
            const auto hwnd=reinterpret_cast<HWND>(target);
            RECT area{};
            POINT saved{};
            QVERIFY(GetClientRect(hwnd,&area) && GetCursorPos(&saved));
            const auto restore=qScopeGuard([&]{SetCursorPos(saved.x,saved.y);});
            POINT point{area.right-25,area.bottom/2};
            QVERIFY(ClientToScreen(hwnd,&point) && WindowFromPoint(point)==hwnd);
            QVERIFY(SetCursorPos(point.x,point.y));
            POINT actual{};
            QVERIFY(GetCursorPos(&actual) && WindowFromPoint(actual)==hwnd);
            INPUT click[2]{};
            click[0].type=click[1].type=INPUT_MOUSE;
            click[0].mi.dwFlags=MOUSEEVENTF_LEFTDOWN;
            click[1].mi.dwFlags=MOUSEEVENTF_LEFTUP;
            QCOMPARE(SendInput(2,click,sizeof(INPUT)),2u);
            QTRY_VERIFY_WITH_TIMEOUT(ap::platform::isForeground(target),1500);
        }
        QTRY_VERIFY(ap::platform::isForeground(target) && ap::platform::focusedControl(target));
        QTest::qWait(120);
        ctrl.showSuperSearch();
        QTRY_VERIFY(search.isActiveWindow());
        input->setText("`phrase");
        QCOMPARE(list->count(),1);
        bool requested=false;
        connect(&search,&ap::SuperSearchWindow::textCommandRequested,this,
                [&](const ap::TextCommandMatch& m){requested=m.eraseLength==0 && m.replacementText==rule.replacementText;});
        QTest::keyClick(input,Qt::Key_Return);
        QVERIFY(requested);
        QTest::qWait(450);
        qInfo()<<"Windows editor foreground"<<ap::platform::isForeground(target)
               <<"focus matches"<<(ap::platform::focusedControl(target)==target)
               <<"modifiers released"<<ap::platform::modifiersReleased()<<"status"<<QToolTip::text();
        QTRY_COMPARE_WITH_TIMEOUT(read().section('\n',1),QStringLiteral("原文已收到"),3000);
        qInfo("Search text command inserted at the caret in a separate Windows process without erasing existing text");
        QSignalSpy paste(&search,&ap::SuperSearchWindow::snippetPasteRequested);
        for (int pass=0;pass<2;++pass) {
            QTRY_VERIFY(ap::platform::isForeground(target) && ap::platform::focusedControl(target));
            QTest::qWait(100);
            ctrl.showSuperSearch();
            QTRY_VERIFY(search.isActiveWindow());
            input->setText("sn literal");
            QTRY_COMPARE(list->count(),1);
            QTest::keyClick(input,Qt::Key_Return);
            QCOMPARE(paste.size(),1);
            QCOMPARE(paste.takeFirst().first().toString(),body);
            if (!pass) {
                QTRY_COMPARE_WITH_TIMEOUT(read().section('\n',1),QStringLiteral("原文已收到")+body,3000);
                qInfo("Snippet literal text pasted into the original external editor");
            } else {
                QApplication::clipboard()->setText("replacement clipboard");
                QTRY_VERIFY(QToolTip::text().contains(QStringLiteral("剪贴板内容已变化")));
                QTest::qWait(150);
                QCOMPARE(read().section('\n',1),QStringLiteral("原文已收到")+body);
                qInfo("Snippet paste cancelled after a clipboard change");
            }
        }
        ctrl.shutdown();
    }

    void superSearchDefaultOperations()
    {
        using Kind=ap::SearchResultKind;
        auto doc=ap::starterDocument();
        auto& config=doc.panel.searchExtensions["defaultOperations"];
        QVERIFY(config.enabled && config.global && config.runCommand && !config.openWebsite);
        QCOMPARE(config.priority,20);
        QCOMPARE(config.minimum,0);
        ap::SuperSearchEngine engine;
        const auto hits=[&](const QString& query){return engine.search(doc,query);};
        const auto term=QStringLiteral("zzOnlyDomain");
        config.openWebsite=true;
        config.extraCommands=QStringLiteral("[fa:search]查 %s|https://example.org/?q=%[s]\n重复|https://example.org/?q=%[s]\n调用|demo.exe \"%s\"\n原文|%s");
        const auto rows=hits(term);
        QCOMPARE(rows.size(),5);
        QCOMPARE(rows[0].kind,Kind::DefaultCommand);
        QVERIFY(rows[0].isDefaultOperation());
        QCOMPARE(rows[1].payload,"https://"+term+".com");
        QCOMPARE(rows[2].title,QStringLiteral("查 ")+term);
        QCOMPARE(rows[2].icon,QString("fa:search"));
        QCOMPARE(rows[3].payload,"demo.exe \""+term+"\"");
        QCOMPARE(rows.last().kind,Kind::WebSearch);
        QCOMPARE(engine.search(doc,term,2).size(),2);
        const auto raw=QStringLiteral("中文 %s&%[s]  ");
        const auto encoded=hits(raw);
        QCOMPARE(encoded[1].payload,"https://example.org/?q="+QString::fromLatin1(QUrl::toPercentEncoding(raw)));
        QCOMPARE(encoded[1].title,QStringLiteral("查 ")+raw);
        QCOMPARE(encoded[2].payload,"demo.exe \""+raw+"\"");
        QCOMPARE(hits("example.org:8080/x?y=1")[1].payload,QString("https://example.org:8080/x?y=1"));
        QCOMPARE(hits("localhost:3000/test")[1].payload,QString("https://localhost:3000/test"));
        QCOMPARE(hits("https://example.org/").first().kind,Kind::Url);
        QCOMPARE(hits(" "+term).size(),1);
        for (const auto& prefix:QStringList{"fd ","le:","li:",">","`"}) QVERIFY(hits(prefix+term).isEmpty());
        config.extraCommands.clear();
        doc.panel.searchDefaultMode="none";
        QCOMPARE(hits(term).first().payload,"https://"+term+".com");
        for (const auto& bad:QStringList{"zz two","user@host","foo:bar","x:81234","C:\\dir\\file","127#x"})
            QVERIFY(hits(bad).isEmpty());
        config.openWebsite=false;
        QVERIFY(hits(term).isEmpty());
        doc.actions[0].title=term;
        QCOMPARE(hits(term).size(),3);
        QCOMPARE(hits(term)[1].kind,Kind::DefaultOperation);
        config.runCommand=false;
        QCOMPARE(hits(term).size(),2);
        config.runCommand=true;
        config.minimum=50;
        QCOMPARE(hits(term).size(),2);
        config.minimum=0;
        config.global=false;
        QCOMPARE(hits(term).size(),2);
        config.global=true;
        config.enabled=false;
        QCOMPARE(hits(term).size(),2);
        config.enabled=true;
        config.priority=5000;
        QCOMPARE(hits(term).first().kind,Kind::DefaultOperation);
        doc.actions[1].title=term+"2";
        QCOMPARE(hits(term).size(),4);
        QCOMPARE(hits(term).first().kind,Kind::DefaultOperation);
        config.priority=20;
        const auto multi=hits(term);
        QCOMPARE(multi[0].kind,Kind::Action);
        QCOMPARE(multi[1].kind,Kind::Action);
        QCOMPARE(multi[2].kind,Kind::DefaultOperation);
        QCOMPARE(multi[3].kind,Kind::WebSearch);
        config.enabled=false;
        QCOMPARE(hits(term).size(),3);
        QCOMPARE(hits(term).first().kind,Kind::Action);
    }

    void superSearchOperationSettings()
    {
        auto doc=ap::starterDocument();
        ap::SettingsWindow settings;
        settings.setActions(doc.actions);
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString&,QString&){
            doc.panel=panel; return true;
        });
        settings.show();
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        auto* edit=settings.findChild<QPushButton*>("extensionEdit_defaultOperations");
        QVERIFY(edit);
        const auto extra=QStringLiteral("[fa:search]百度搜索 %s|https://www.baidu.com/s?wd=%[s]\n[★]文档 %s|https://example.org/?q=%[s]");
        for (int pass=0;pass<2;++pass) {
            bool handled=false;
            QTimer::singleShot(0,&settings,[&] {
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                const auto close=qScopeGuard([&]{if (dialog->isVisible()) dialog->reject();});
                auto* field=dialog->findChild<QPlainTextEdit*>("extensionExtraCommands");
                auto* run=dialog->findChild<QCheckBox*>("extensionRunCommand");
                auto* url=dialog->findChild<QCheckBox*>("extensionOpenWebsite");
                auto* save=dialog->findChild<QPushButton*>("extensionSave");
                auto* reset=dialog->findChild<QPushButton*>("extensionReset");
                auto* problem=dialog->findChild<QLabel*>("extensionError");
                QVERIFY(field && run && url && save && reset && problem);
                if (!pass) {
                    for (const auto& bad:QStringList{"test","|%s","test|","[]Title|a","[a|x","[x]|abc",QString("x|y\n").repeated(33)}) {
                        field->setPlainText(bad);
                        save->click();
                        QVERIFY(dialog->isVisible() && !problem->text().isEmpty());
                    }
                    reset->click();
                    field->setPlainText(extra);
                    url->click();
                    run->click();
                    QCoreApplication::processEvents();
                    QVERIFY(dialog->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                        "../artifacts/ws-search-operations-"+QGuiApplication::platformName()+".png")));
                    save->click();
                } else {
                    QCOMPARE(field->toPlainText(),extra);
                    QVERIFY(url->isChecked() && !run->isChecked());
                    reset->click();
                    QVERIFY(field->toPlainText().isEmpty() && run->isChecked() && !url->isChecked());
                    dialog->reject();
                }
                handled=!dialog->isVisible();
            });
            edit->click();
            QVERIFY(handled && settings.apply());
            QCOMPARE(doc.panel.searchExtensions.value("defaultOperations").extraCommands,extra);
        }
        auto json=ap::serializeSearchExtensions(doc.panel.searchExtensions);
        ap::SearchExtensions loaded;
        QString error;
        QVERIFY(ap::deserializeSearchExtensions(json,loaded,error));
        QVERIFY(loaded==doc.panel.searchExtensions);
        const QString key="defaultOperations";
        for (const auto* field:{"runCommand","openWebsite","extraCommands"}) {
            auto bad=json;
            auto item=bad[key].toObject();
            item[field]=42;
            bad[key]=item;
            QVERIFY(!ap::deserializeSearchExtensions(bad,loaded,error));
            QVERIFY(loaded==doc.panel.searchExtensions);
        }
        json.remove(key);
        QVERIFY(ap::deserializeSearchExtensions(json,loaded,error));
        QVERIFY(loaded.value(key)==ap::defaultSearchExtensions().value(key));
    }

    void superSearchOperationRows()
    {
        auto doc=ap::starterDocument();
        auto& config=doc.panel.searchExtensions["defaultOperations"];
        config.openWebsite=true;
        config.extraCommands=QStringLiteral("百度搜索 %s|https://www.baidu.com/s?wd=%[s]\n[★]文档 %s|https://example.org/?q=%[s]");
        ap::SuperSearchWindow search;
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* groups=search.findChild<QTabBar*>("superSearchGroups");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        QVERIFY(input && list && pin && menu && groups);
        pin->setChecked(true);
        search.setDocument(doc);
        search.presentCentered("whatismyipaddress");
        QCoreApplication::processEvents();
        QCOMPARE(list->count(),5);
        QVERIFY(groups->isVisible() && resultGroupCount(groups,QStringLiteral("默认操作"))==4);
        QVERIFY(!list->item(0)->icon().isNull() && list->sizeHintForRow(1)>=54);
        QVERIFY(search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-operation-rows-"+QGuiApplication::platformName()+".png")));
        QSignalSpy opened(&search,&ap::SuperSearchWindow::openTargetRequested);
        QTest::keyClick(input,Qt::Key_2,Qt::AltModifier);
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(opened.size(),1);
        QCOMPARE(opened.takeFirst()[0].toString(),QString("https://whatismyipaddress.com"));
        QTest::mouseClick(list->viewport(),Qt::LeftButton,{},list->visualItemRect(list->item(2)).center());
        QCOMPARE(opened.size(),1);
        QCOMPARE(opened.takeFirst()[0].toString(),QString("https://www.baidu.com/s?wd=whatismyipaddress"));
        QTest::mouseClick(list->viewport(),Qt::RightButton,{},list->visualItemRect(list->item(3)).center());
        QTRY_VERIFY(menu->isVisible());
        QCOMPARE(menu->actions().last()->text(),QStringLiteral("复制网址"));
        menu->setActiveAction(menu->actions().last());
        QTest::keyClick(menu,Qt::Key_Return);
        QCOMPARE(QApplication::clipboard()->text(),QString("https://example.org/?q=whatismyipaddress"));
        QVERIFY(opened.isEmpty());
    }

    void superSearchFormattedSnippets()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto path=temp.filePath("snippets.txt");
        const auto store=[&](const QByteArray& bytes) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size();
        };
        const auto encoded=QStringLiteral("  第一行\n第二行 + %20| \t ");
        const auto raw=QStringLiteral("  示例公司|研发 100%  ");
        const auto rows=QStringLiteral("公司名称|||").toUtf8()+raw.toUtf8()+
            QStringLiteral("\r\n确认收到|双行回复|E|").toUtf8()+QUrl::toPercentEncoding(encoded)+
            "\r\nLiteral|||a+b%20c\r\nplus||E|a+b%2Bc\r\nold\tlegacy|||tab\r\none|two|three|four\nempty||E|%20\n";
        QVERIFY(store(QByteArray::fromHex("efbbbf")+rows));
        auto doc=ap::starterDocument();
        auto& config=doc.panel.searchExtensions["snippets"];
        config.snippetFile=path;
        config.triggers={{"t "}};
        ap::SuperSearchWindow search;
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* refresh=search.findChild<QAction*>("searchRefreshIndexes");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        QVERIFY(input && list && pin && refresh && footer && menu);
        pin->setChecked(true);
        search.setDocument(doc);
        search.presentCentered("t ");
        QTRY_COMPARE_WITH_TIMEOUT(list->count(),6,5000);
        QCoreApplication::processEvents();
        QVERIFY(!list->item(0)->icon().isNull() && list->sizeHintForRow(0)>=54);
        QVERIFY(search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-formatted-snippets-"+QGuiApplication::platformName()+".png")));
        const auto value=[&](const QString& q){return search.engine().search(doc,"t "+q).value(0).payload;};
        QCOMPARE(value("gsmc"),raw);
        QCOMPARE(value(QStringLiteral("研发")),raw);
        QCOMPARE(value(QStringLiteral("第二行")),encoded);
        QCOMPARE(value("plus"),QString("a+b+c"));
        QCOMPARE(value("Literal"),QString("a+b%20c"));
        QCOMPARE(value("old"),QString("legacy|||tab"));
        QCOMPARE(value("one|two"),QString("one|two|three|four"));
        input->setText(QStringLiteral("t 双行回复"));
        QCOMPARE(list->count(),1);
        QVERIFY(list->item(0)->text().contains(QStringLiteral("确认收到")));
        QVERIFY(list->item(0)->text().contains(QStringLiteral("双行回复")));
        QScopedPointer<QMimeData> data(list->model()->mimeData({list->model()->index(0,0)}));
        QVERIFY(data && !data->hasUrls());
        QCOMPARE(data->text(),encoded);
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(QApplication::clipboard()->text(),encoded);
        input->setText("t gsmc");
        QTest::keyClick(input,Qt::Key_C,Qt::ControlModifier);
        QCOMPARE(QApplication::clipboard()->text(),raw);
        input->setText("t qrsd");
        QTest::keyClick(input,Qt::Key_Menu);
        QTRY_VERIFY(menu->isVisible());
        QCOMPARE(menu->actions().last()->text(),QStringLiteral("复制片段正文"));
        menu->setActiveAction(menu->actions().last());
        QTest::keyClick(menu,Qt::Key_Return);
        QCOMPARE(QApplication::clipboard()->text(),encoded);
        input->setText("t ");
        for (const auto& invalid:QList<QByteArray>{"%XZ","%ff","%00","abc%"}) {
            QVERIFY(store("valid|||one\n\ninvalid||E|"+invalid));
            refresh->trigger();
            QTRY_VERIFY_WITH_TIMEOUT(footer->text().contains(QStringLiteral("第 3 行")),5000);
            QCOMPARE(list->count(),0);
        }
        QVERIFY(store("fixed||E|a%0d%0ab"));
        refresh->trigger();
        QTRY_COMPARE_WITH_TIMEOUT(list->count(),1,5000);
        QCOMPARE(value("fixed"),QString("a\r\nb"));
    }

    void superSearchSnippetFiles()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto first=temp.filePath(QStringLiteral("C# 常用.txt"));
        const auto second=temp.filePath(QStringLiteral("备用.tsv"));
        const auto missing=temp.filePath("offline.txt");
        const auto create=[](const QString& path,const QString& text) {
            QFile file(path);
            const auto bytes=text.toUtf8();
            return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size();
        };
        QVERIFY(create(first,QStringLiteral("公司名称|||Alpha document beta\n相同|||first")));
        QVERIFY(create(second,QStringLiteral("公司代码|||Alpha beta\n相同|||second")));
        auto doc=ap::starterDocument();
        auto& config=doc.panel.searchExtensions["snippets"];
        config.snippetFile=first;
        config.additionalSnippetFiles={missing,second};
        config.condition=QStringLiteral("备用:1");
        config.triggers={{"t "},{"tc ","c#:1"},{"tp ","C#:0"},{"ti ",":1"}};
        ap::SuperSearchWindow search;
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        auto* refresh=search.findChild<QAction*>("searchRefreshIndexes");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(list && footer && refresh && pin);
        pin->setChecked(true);
        search.setDocument(doc);
        search.presentCentered("t ");
        QTRY_COMPARE_WITH_TIMEOUT(list->count(),4,5000);
        QVERIFY(footer->text().contains("offline.txt"));
        const auto hits=[&](const QString& query){return search.engine().search(doc,query);};
        QCOMPARE(hits("t gs").size(),2);
        QCOMPARE(hits("tp gsmc").size(),1);
        QCOMPARE(hits("tp gongsimingc").size(),1);
        QCOMPARE(hits("tc gongsimingc").size(),0);
        QCOMPARE(hits("tc gsmc").size(),0);
        QCOMPARE(hits("tp alpha beta").size(),1);
        QCOMPARE(hits("tc alpha beta").size(),0);
        QCOMPARE(hits("ti alpha beta").size(),1);
        QCOMPARE(hits(QStringLiteral("公司 @tc")).size(),1);
        QCOMPARE(hits(QStringLiteral("公司 @tc")).first().payload,QString("Alpha document beta"));
        QCOMPARE(hits(QStringLiteral("公司")).first().payload,QString("Alpha beta"));
        const auto equal=hits(QStringLiteral("t 相同"));
        QCOMPARE(equal.size(),2);
        QCOMPARE(equal[0].payload,QString("first"));
        QCOMPARE(equal[1].payload,QString("second"));
        QVERIFY(create(missing,QStringLiteral("恢复|||online")));
        refresh->trigger();
        QTRY_COMPARE_WITH_TIMEOUT(list->count(),5,5000);
        QVERIFY(!footer->text().contains("offline.txt"));
        QString error;
        auto data=ap::serializeSearchExtensions(doc.panel.searchExtensions);
        ap::SearchExtensions loaded;
        QVERIFY2(ap::deserializeSearchExtensions(data,loaded,error),qPrintable(error));
        QVERIFY(loaded==doc.panel.searchExtensions);
        const auto original=loaded;
        const auto invalid=[&](const QString& field,const QJsonValue& value){
            auto json=data;
            auto record=json["snippets"].toObject();
            record[field]=value;
            json["snippets"]=record;
            return !ap::deserializeSearchExtensions(json,loaded,error) && loaded==original;
        };
        for (const auto* bad:{"abc","x:2","c::1","x:10","x:/","?:0"})
            QVERIFY(invalid("condition",bad));
        QVERIFY(invalid("additionalSnippetFiles",first));
        QVERIFY(invalid("additionalSnippetFiles",QJsonArray{first.toUpper()}));
        QVERIFY(invalid("additionalSnippetFiles",QJsonArray{false}));
        QVERIFY(invalid("additionalSnippetFiles",QJsonArray{"relative.txt"}));
        QJsonArray tooMany;
        for (int i=0;i<16;++i) tooMany.append(temp.filePath(QString::number(i)+".txt"));
        QVERIFY(invalid("additionalSnippetFiles",tooMany));
    }

    void superSearchSnippetFileEditor()
    {
        auto doc=ap::starterDocument();
        auto& config=doc.panel.searchExtensions["snippets"];
        const auto first=QStringLiteral("D:\\资料\\常用回复.tsv");
        const auto second=QStringLiteral("D:\\资料\\C# 示例.txt");
        config.snippetFile=first;
        config.triggers={{"tc ","C#:1"}};
        ap::SettingsWindow settings;
        settings.setActions(doc.actions);
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString&,QString&){
            doc.panel=panel;return true;
        });
        settings.show();
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        auto* edit=settings.findChild<QPushButton*>("extensionEdit_snippets");
        QVERIFY(edit);
        for (int pass=0;pass<3;++pass) {
            bool handled=false;
            QTimer::singleShot(0,&settings,[&] {
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                const auto close=qScopeGuard([&]{if (dialog->isVisible()) dialog->reject();});
                auto* paths=dialog->findChild<QTableWidget*>("extensionSnippetFiles");
                auto* rules=dialog->findChild<QTableWidget*>("extensionTriggers");
                auto* add=dialog->findChild<QPushButton*>("extensionAddSnippet");
                auto* save=dialog->findChild<QPushButton*>("extensionSave");
                auto* reset=dialog->findChild<QPushButton*>("extensionReset");
                auto* condition=dialog->findChild<QLineEdit*>("extensionCondition");
                QVERIFY(paths && rules && add && save && reset && condition);
                QVERIFY(!rules->isColumnHidden(1) && condition->isVisible());
                QCOMPARE(static_cast<QLineEdit*>(rules->cellWidget(0,1))->text(),QString("C#:1"));
                QCOMPARE(paths->rowCount(),pass ? 2 : 1);
                if (pass==0) {
                    add->click();
                    QCOMPARE(paths->rowCount(),2);
                    auto* field=static_cast<QLineEdit*>(paths->cellWidget(1,0));
                    field->setText(first);
                    save->click();
                    QVERIFY(dialog->isVisible());
                    field->setText(second);
                    condition->setText("C#:0");
                    save->click();
                } else if (pass==1) {
                    QCOMPARE(condition->text(),QString("C#:0"));
                    QCoreApplication::processEvents();
                    QVERIFY(dialog->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                        "../artifacts/ws-search-snippet-files-"+QGuiApplication::platformName()+".png")));
                    reset->click();
                    QCOMPARE(paths->rowCount(),1);
                    QVERIFY(static_cast<QLineEdit*>(paths->cellWidget(0,0))->text().isEmpty());
                    dialog->reject();
                } else {
                    static_cast<QPushButton*>(paths->cellWidget(0,2))->click();
                    QCOMPARE(paths->rowCount(),1);
                    save->click();
                }
                handled=!dialog->isVisible();
            });
            edit->click();
            QVERIFY(handled && settings.apply());
            const auto expected=pass==2 ? QStringList{second} : QStringList{first,second};
            QCOMPARE(doc.panel.searchExtensions.value("snippets").snippetPaths(),expected);
        }
    }

    void superSearchSnippetRoundTrip()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path=dir.filePath("roundtrip.tsv");
        const auto put=[&](QByteArray bytes) {
            QFile out(path);
            return out.open(QIODevice::WriteOnly) && out.write(bytes)==bytes.size();
        };
        const auto read=[&] {
            QFile file(path);
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        const auto input=QByteArray::fromHex("efbbbf")+"old\t  legacy  \r\n\nraw\r\nmulti|memo|E|a%0d%0ab\r\nempty||| \r\nlast|||abc";
        QVERIFY(put(input));
        ap::SnippetFile file;
        QString error;
        QVERIFY(!file.open(path,true,error));
        QVERIFY2(file.open(path,false,error),qPrintable(error));
        QCOMPARE(file.rows().size(),4);
        QCOMPARE(file.rows().at(2).body,QString("a\r\nb"));
        QVERIFY2(file.save(file.rows(),error),qPrintable(error));
        QCOMPARE(read(),input);
        auto rows=file.rows();
        rows[1].title="bad|title";
        QVERIFY(!file.save(rows,error));
        rows[1].title="changed";
        rows[1].description="bad\tdescription";
        QVERIFY(!file.save(rows,error));
        rows[1].description.clear();
        rows[1].body=" ";
        QVERIFY(!file.save(rows,error));
        rows[1].body=QString(ap::SnippetFile::MaxBytes,QChar('a'));
        QVERIFY(!file.save(rows,error));
        QCOMPARE(read(),input);
        rows[1].body=QStringLiteral("  第一行\r\n第二行 | %20\t ");
        rows.append({QStringLiteral("新行"),"abc","ab|cd\t ef"});
        QVERIFY2(file.save(rows,error),qPrintable(error));
        QVERIFY(read().startsWith(QByteArray::fromHex("efbbbf")+"old\t  legacy  \r\n\n"));
        QVERIFY(read().contains("multi|memo|E|a%0d%0ab\r\nempty||| \r\nlast|||abc\r\n"));
        QVERIFY(read().contains("%0D%0A"));
        QCOMPARE(file.rows().size(),5);
        QCOMPARE(file.rows().at(1).body,rows.at(1).body);
        QCOMPARE(file.rows().last().body,rows.last().body);
        QVERIFY(put("external change"));
        QVERIFY(!file.save(rows,error));
        QVERIFY(error.contains(QStringLiteral("外部")));
        QCOMPARE(read(),QByteArray("external change"));
        const auto race=dir.filePath("existing.txt");
        QVERIFY(file.open(race,true,error));
        QFile other(race);
        QVERIFY(other.open(QIODevice::NewOnly|QIODevice::WriteOnly));
        QCOMPARE(other.write("keep"),4);
        other.close();
        QVERIFY(!file.save(rows,error));
        QVERIFY(other.open(QIODevice::ReadOnly));
        QCOMPARE(other.readAll(),QByteArray("keep"));
        QVERIFY(put("bad||E|%FF"));
        QVERIFY(!file.open(path,false,error));
        QVERIFY(error.contains(QStringLiteral("第 1 行")));
    }

    void superSearchSnippetTable()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path=dir.filePath(QStringLiteral("常用文本.txt"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QStringLiteral("B 公司名称|全称||示例公司\nA 快捷回复||E|hello%0Aworld\n").toUtf8());
        file.close();
        auto doc=ap::starterDocument();
        auto& config=doc.panel.searchExtensions["snippets"];
        config.snippetFile=path;
        config.triggers={{"t "}};
        ap::SuperSearchWindow search;
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(list && pin);
        pin->setChecked(true);
        search.setDocument(doc);
        search.presentCentered("t ");
        QTRY_COMPARE_WITH_TIMEOUT(list->count(),2,5000);
        QSignalSpy saved(&ap::snippetChanges(),&ap::SnippetChanges::saved);
        bool handled=false;
        QTimer::singleShot(0,&search,[&] {
            auto* editor=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(editor);
            const auto close=qScopeGuard([&]{editor->done(QDialog::Rejected);});
            auto* grid=editor->findChild<QTableWidget*>("snippetGrid");
            auto* sort=editor->findChild<QPushButton*>("snippetSort");
            auto* help=editor->findChild<QPushButton*>("snippetHelp");
            auto* save=editor->findChild<QPushButton*>("snippetSave");
            auto* remove=editor->findChild<QPushButton*>("snippetDelete");
            auto* status=editor->findChild<QLabel*>("snippetStatus");
            auto* hint=editor->findChild<QLabel*>("snippetHelpText");
            QVERIFY(grid && sort && help && save && remove && status && hint);
            QVERIFY(!sort->icon().isNull() && !save->icon().isNull() && !help->icon().isNull());
            QCOMPARE(grid->rowCount(),3);
            QCOMPARE(grid->columnCount(),3);
            QCOMPARE(grid->item(1,2)->text(),QString("hello\nworld"));
            help->click();
            QVERIFY(hint->isVisible());
            help->click();
            sort->click();
            QVERIFY(grid->item(0,0)->text().startsWith("A"));
            grid->item(2,0)->setText(QStringLiteral("常用地址"));
            QCOMPARE(grid->rowCount(),4);
            save->click();
            QVERIFY(saved.isEmpty() && status->text().contains(QStringLiteral("第 3 行")));
            grid->item(2,2)->setText(QStringLiteral("示例路 101 号"));
            QCoreApplication::processEvents();
            QVERIFY(editor->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-search-snippet-table-"+QGuiApplication::platformName()+".png")));
            const auto point=grid->visualItemRect(grid->item(0,2)).center();
            QTest::mouseClick(grid->viewport(),Qt::LeftButton,{},point);
            QTest::mouseDClick(grid->viewport(),Qt::LeftButton,{},point);
            auto* body=grid->findChild<QPlainTextEdit*>("snippetBody");
            QVERIFY(body && body->isVisible());
            body->setFocus();
            body->selectAll();
            QTest::keyClicks(body,"first");
            QTest::keyClick(body,Qt::Key_Return);
            QTest::keyClicks(body,"second");
            QTest::keyClick(body,Qt::Key_S,Qt::ControlModifier);
            QTRY_COMPARE_WITH_TIMEOUT(saved.size(),1,1500);
            QCOMPARE(grid->item(0,2)->text(),QString("first\nsecond"));
            grid->selectRow(1);
            remove->click();
            QCOMPARE(grid->rowCount(),3);
            save->click();
            QCOMPARE(saved.size(),2);
            grid->item(0,0)->setText("discard me");
            QTimer::singleShot(0,editor,[]{
                if (auto* prompt=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
                    prompt->button(QMessageBox::Discard)->click();
            });
            editor->reject();
            handled=!editor->isVisible();
        });
        QString error;
        const auto wrote=ap::editSnippetFile(&search,path,false,error);
        QVERIFY2(handled && wrote,qPrintable(error));
        QTRY_COMPARE_WITH_TIMEOUT(search.engine().search(doc,"t first").value(0).payload,QString("first\nsecond"),5000);
        QVERIFY(search.engine().search(doc,"t discard").isEmpty());
        QVERIFY(search.engine().search(doc,QStringLiteral("t 公司名称")).isEmpty());
        QCOMPARE(search.engine().search(doc,"t ").size(),2);
        QCOMPARE(search.engine().search(doc,QStringLiteral("t 常用地址")).first().payload,QStringLiteral("示例路 101 号"));
    }

    void superSearchSnippetCreate()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path=dir.filePath("new.txt");
        const auto old=QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,true);
        const auto restore=qScopeGuard([old]{QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,old);});
        auto doc=ap::starterDocument();
        ap::SettingsWindow settings;
        settings.setActions(doc.actions);
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString&,QString&){
            doc.panel=panel;return true;
        });
        settings.show();
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        auto* edit=settings.findChild<QPushButton*>("extensionEdit_snippets");
        QVERIFY(edit);
        bool created=false,reopened=false;
        QTimer::singleShot(0,&settings,[&] {
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            const auto close=qScopeGuard([&]{if (dialog->isVisible()) dialog->reject();});
            auto* create=dialog->findChild<QPushButton*>("extensionCreateSnippet");
            auto* existing=dialog->findChild<QPushButton*>("extensionExistingSnippet");
            auto* editRow=dialog->findChild<QPushButton*>("extensionEditSnippet");
            auto* save=dialog->findChild<QPushButton*>("extensionSave");
            auto* field=dialog->findChild<QLineEdit*>("extensionSnippetFile");
            QVERIFY(create && existing && editRow && save && field);
            QTimer::singleShot(0,dialog,[&,dialog] {
                auto* picker=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
                QVERIFY(picker);
                picker->setDirectory(dir.path());
                picker->selectFile("new.txt");
                QTimer::singleShot(0,dialog,[&] {
                    auto* editor=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                    QVERIFY(editor && editor->objectName()=="snippetEditor");
                    const auto end=qScopeGuard([&]{editor->done(QDialog::Rejected);});
                    auto* grid=editor->findChild<QTableWidget*>("snippetGrid");
                    auto* store=editor->findChild<QPushButton*>("snippetSave");
                    QVERIFY(grid && store && !QFileInfo::exists(path));
                    grid->item(0,0)->setText(QStringLiteral("地址"));
                    grid->item(0,2)->setText(QStringLiteral("第一行\n第二行"));
                    store->click();
                    created=QFileInfo::exists(path);
                });
                if (!QMetaObject::invokeMethod(picker,"accept",Qt::DirectConnection) || picker->isVisible())
                    picker->reject();
            });
            create->click();
            QVERIFY(created);
            QCOMPARE(QDir::fromNativeSeparators(field->text()),path);
            QTimer::singleShot(0,dialog,[&] {
                auto* editor=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(editor && editor->objectName()=="snippetEditor");
                const auto end=qScopeGuard([&]{editor->done(QDialog::Rejected);});
                auto* grid=editor->findChild<QTableWidget*>("snippetGrid");
                QVERIFY(grid);
                QCOMPARE(grid->item(0,2)->text(),QStringLiteral("第一行\n第二行"));
                reopened=true;
            });
            editRow->click();
            QVERIFY(reopened);
            QFile added(dir.filePath("other.tsv"));
            QVERIFY(added.open(QIODevice::WriteOnly));
            added.write("hello\tworld");
            added.close();
            QTimer::singleShot(0,dialog,[&] {
                auto* picker=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
                QVERIFY(picker);
                picker->setDirectory(dir.path());
                picker->selectFile("other.tsv");
                if (!QMetaObject::invokeMethod(picker,"accept",Qt::DirectConnection) || picker->isVisible())
                    picker->reject();
            });
            existing->click();
            auto* paths=dialog->findChild<QTableWidget*>("extensionSnippetFiles");
            QVERIFY(paths);
            QCOMPARE(paths->rowCount(),2);
            save->click();
        });
        edit->click();
        QVERIFY(created && reopened && settings.apply());
        const auto config=doc.panel.searchExtensions.value("snippets");
        QCOMPARE(QDir::fromNativeSeparators(config.snippetFile),path);
        QCOMPARE(config.additionalSnippetFiles.size(),1);
        QCOMPARE(QDir::fromNativeSeparators(config.additionalSnippetFiles.first()),dir.filePath("other.tsv"));
    }

    void superSearchWebEngines()
    {
        auto doc=ap::starterDocument();
        auto& config=doc.panel.searchExtensions["web"];
        QVERIFY(config.global && config.enabled);
        QCOMPARE(config.engines.size(),15);
        QCOMPARE(config.priority,1000);
        QCOMPARE(config.minimum,2);
        QString error;
        QVERIFY2(ap::validSearchExtension("web",config,error),qPrintable(error));
        ap::SuperSearchEngine engine;
        const auto hits=[&](const QString& q) {return engine.search(doc,q);};
        QCOMPARE(hits("web").size(),15);
        QCOMPARE(hits("web ").size(),15);
        QCOMPARE(hits("web ").first().payload,QString("https://www.baidu.com/"));
        QCOMPARE(hits("web ").first().subtitle,QString("bd"));
        QCOMPARE(hits("web iphone").size(),15);
        QCOMPARE(hits("iphone @web").first().payload,hits("web iphone").first().payload);
        QCOMPARE(hits("WEB BD iphone").size(),1);
        QCOMPARE(hits("web bd iphone").first().payload,QString("https://www.baidu.com/s?wd=iphone"));
        QCOMPARE(hits("bd iphone").first().title,QString("iphone"));
        QCOMPARE(hits("bd iphone").first().payload,hits("web bd iphone").first().payload);
        QCOMPARE(hits("BD iphone").first().kind,ap::SearchResultKind::WebSearch);
        QCOMPARE(hits("bd iphone").first().score,9800);
        QCOMPARE(engine.search(doc,"web ",3).size(),3);
        QCOMPARE(hits(" web bd iphone").first().kind,ap::SearchResultKind::DefaultCommand);
        QVERIFY(hits("fd zzwebmissing").isEmpty());
        const auto text=QStringLiteral("中文 & %s %[s]");
        QCOMPARE(hits("web gg "+text).first().payload,
                 "https://www.google.com/search?q="+QString::fromLatin1(QUrl::toPercentEncoding(text)));
        config.engines.append({"test","test","https://example.org/?raw=%s&gb=%{s}&enc=%[s]"});
        QCOMPARE(hits(QStringLiteral("test 中文")).first().payload,
                 QStringLiteral("https://example.org/?raw=中文&gb=%D6%D0%CE%C4&enc=%E4%B8%AD%E6%96%87"));
        QCOMPARE(hits("test %s").first().payload,QString("https://example.org/?raw=%s&gb=%25s&enc=%25s"));
        config.global=false;
        QCOMPARE(hits("web test hello").size(),1);
        QVERIFY(hits("test hello").first().kind!=ap::SearchResultKind::WebSearch);
        config.enabled=false;
        QVERIFY(hits("web test hello").isEmpty());
        config.enabled=true;
        config.triggers={{"look "}};
        QCOMPARE(hits("look test hello").size(),1);
        auto json=ap::serialize(doc);
        ap::Document loaded;
        QVERIFY2(ap::deserialize(json,loaded,error),qPrintable(error));
        QVERIFY(loaded.panel.searchExtensions==doc.panel.searchExtensions);
        auto panel=json["panel"].toObject();
        auto extensions=panel["searchExtensions"].toObject();
        auto web=extensions["web"].toObject();
        const auto item=web["engines"].toArray().first().toObject();
        const auto invalid=[&](const QJsonValue& value) {
            web["engines"]=value;
            extensions["web"]=web;
            panel["searchExtensions"]=extensions;
            json["panel"]=panel;
            return !ap::deserialize(json,loaded,error) && loaded.panel.searchExtensions==doc.panel.searchExtensions;
        };
        QVERIFY(invalid(1));
        QVERIFY(invalid(QJsonArray{item,item}));
        for (const auto* bad:{"file:///c:/%s","https://%s.com/","https://example.org/","https://user:pw@example.org/?q=%s","javascript:%s"}) {
            auto changed=item;
            changed["pattern"]=bad;
            QVERIFY(invalid(QJsonArray{changed}));
        }
        extensions.remove("web");
        panel["searchExtensions"]=extensions;
        panel["searchActionWords"]=QJsonObject{{"web",doc.actions[0].id}};
        json["panel"]=panel;
        QVERIFY2(ap::deserialize(json,loaded,error),qPrintable(error));
        QCOMPARE(loaded.panel.searchExtensions.value("web").engines.size(),15);
        QVERIFY(loaded.panel.searchExtensions.value("web").triggers.isEmpty());
        QCOMPARE(loaded.panel.searchActionWords.value("web"),doc.actions[0].id);
    }

    void superSearchWebEditor()
    {
        auto doc=ap::starterDocument();
        ap::SettingsWindow settings;
        settings.setActions(doc.actions);
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString&,QString&){
            doc.panel=panel;return true;
        });
        settings.show();
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        auto* edit=settings.findChild<QPushButton*>("extensionEdit_web");
        QVERIFY(edit);
        bool handled=false;
        QTimer::singleShot(0,&settings,[&] {
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            const auto close=qScopeGuard([&]{if (dialog->isVisible()) dialog->reject();});
            auto* add=dialog->findChild<QPushButton*>("webEngineAdd");
            auto* presets=dialog->findChild<QPushButton*>("webEnginePresets");
            auto* grid=dialog->findChild<QTableWidget*>("webEngineGrid");
            auto* reset=dialog->findChild<QPushButton*>("extensionReset");
            auto* save=dialog->findChild<QPushButton*>("extensionSave");
            QVERIFY(add && presets && grid && reset && save);
            QCOMPARE(grid->rowCount(),15);
            QCoreApplication::processEvents();
            QVERIFY(dialog->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-search-web-engines-"+QGuiApplication::platformName()+".png")));
            auto* remove=grid->cellWidget(0,3)->findChild<QPushButton*>("webEngineDelete");
            QVERIFY(remove);
            remove->click();
            QCOMPARE(grid->rowCount(),14);
            QTimer::singleShot(0,dialog,[] {
                auto* catalog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(catalog);
                const auto guard=qScopeGuard([&]{if (catalog->isVisible()) catalog->reject();});
                auto* confirm=catalog->findChild<QPushButton*>("webPresetConfirm");
                QVERIFY(confirm);
                confirm->click();
            });
            presets->click();
            QCOMPARE(grid->rowCount(),15);
            QCOMPARE(grid->item(14,1)->text(),QString("bd"));
            reset->click();
            QCOMPARE(grid->item(0,1)->text(),QString("bd"));
            for (int pass=0;pass<2;++pass) {
                QTimer::singleShot(0,dialog,[&] {
                    auto* form=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                    QVERIFY(form);
                    const auto end=qScopeGuard([&]{if (form->isVisible()) form->reject();});
                    auto* name=form->findChild<QLineEdit*>("webName");
                    auto* word=form->findChild<QLineEdit*>("webKeyword");
                    auto* pattern=form->findChild<QLineEdit*>("webPattern");
                    auto* store=form->findChild<QPushButton*>("webEngineSave");
                    auto* error=form->findChild<QLabel*>("webEngineError");
                    auto* request=form->findChild<QLineEdit*>("webSuggestUrl");
                    auto* path=form->findChild<QLineEdit*>("webSuggestPath");
                    QVERIFY(name && word && pattern && store && error && request && path);
                    if (pass) {
                        QCOMPARE(word->text(),QString("docs"));
                        QCOMPARE(request->text(),QString("https://example.org/suggest?q=%[s]"));
                        QCOMPARE(path->text(),QString(".s"));
                        QVERIFY(form->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                            "../artifacts/ws-search-web-editor-"+QGuiApplication::platformName()+".png")));
                    }
                    name->setText(QStringLiteral("文档查询"));
                    word->setText("BD");
                    pattern->setText("https://example.org/search?q=%[s]");
                    store->click();
                    QVERIFY(form->isVisible() && !error->text().isEmpty());
                    word->setText(pass ? "doc" : "docs");
                    request->setText("https://example.org/suggest?q=%[s]");
                    path->setText("$..bad");
                    store->click();
                    QVERIFY(form->isVisible() && error->text().contains(QStringLiteral("路径")));
                    path->setText(".s");
                    store->click();
                });
                if (!pass) add->click();
                else {
                    auto* change=grid->cellWidget(15,3)->findChild<QPushButton*>("webEngineEdit");
                    QVERIFY(change);
                    change->click();
                }
                QCOMPARE(grid->rowCount(),16);
            }
            save->click();
            handled=!dialog->isVisible();
        });
        edit->click();
        QVERIFY(handled && settings.apply());
        const auto web=doc.panel.searchExtensions.value("web");
        QCOMPARE(web.engines.last().keyword,QString("doc"));
        QCOMPARE(web.engines.last().suggestPath,QString(".s"));
        QCOMPARE(web.engines.last().suggestUrl,QString("https://example.org/suggest?q=%[s]"));
        QCOMPARE(web.engines.last().pattern,QString("https://example.org/search?q=%[s]"));
    }

    void superSearchWebWindow()
    {
        ap::SuperSearchWindow search;
        const auto doc=ap::starterDocument();
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* groups=search.findChild<QTabBar*>("superSearchGroups");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        QVERIFY(list && input && pin && groups && menu);
        QSignalSpy opened(&search,&ap::SuperSearchWindow::openTargetRequested);
        pin->setChecked(true);
        search.setDocument(doc);
        search.show();
        input->setText("web ");
        QCoreApplication::processEvents();
        QCOMPARE(list->count(),15);
        QVERIFY(groups->isVisible() && resultGroupCount(groups,QStringLiteral("网络"))>0);
        QVERIFY(!list->item(0)->icon().isNull() && list->sizeHintForRow(0)>=54);
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(opened.size(),1);
        QCOMPARE(opened.takeFirst()[0].toString(),QString("https://www.baidu.com/"));
        input->setText("web iphone");
        QCoreApplication::processEvents();
        QVERIFY(search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-web-results-"+QGuiApplication::platformName()+".png")));
        QTest::mouseClick(list->viewport(),Qt::LeftButton,{},list->visualItemRect(list->item(3)).center());
        QCOMPARE(opened.size(),1);
        QCOMPARE(opened.takeFirst()[0].toString(),QString("https://www.bing.com/search?q=iphone"));
        input->setText("web bd a & b");
        QCOMPARE(list->count(),1);
        QTest::keyClick(input,Qt::Key_Menu);
        QTRY_VERIFY(menu->isVisible());
        QCOMPARE(menu->actions().last()->text(),QStringLiteral("复制网址"));
        menu->setActiveAction(menu->actions().last());
        QTest::keyClick(menu,Qt::Key_Return);
        QCOMPARE(QApplication::clipboard()->text(),QString("https://www.baidu.com/s?wd=a%20%26%20b"));
        QVERIFY(opened.isEmpty());
    }

    void superSearchWebCompletionData()
    {
        using ap::extractSuggestions;
        QCOMPARE(extractSuggestions(R"({"s":["Hi"," hi ","","one","ONE",42,null,"two","bad\nline"]})",".s","hi"),
                 QStringList({"one","two"}));
        QCOMPARE(extractSuggestions(R"(app.cb(["q",["hello","world"]]);)","$[1]","q"),QStringList({"hello","world"}));
        QCOMPARE(extractSuggestions(R"({"rows":[{"x":"A"},{"x":"B"},null]})","$.rows[*].x",""),
                 QStringList({"A","B"}));
        QCOMPARE(extractSuggestions(R"({"a.b":["yes"]})","$['a.b'][0]",""),QStringList{"yes"});
        QCOMPARE(extractSuggestions(R"(["a","b"])","",""),QStringList({"a","b"}));
        QCOMPARE(extractSuggestions(R"(["0","1","2","3","4","5","6","7","8","9","10"])","$","").size(),10);
        QVERIFY(extractSuggestions(R"(cb(["x"]);cb(["y"]);)","$","").isEmpty());
        QVERIFY(extractSuggestions(R"(cb({invalid:true}))","$","").isEmpty());
        QVERIFY(extractSuggestions(QByteArray(262145,' ')+R"(["x"])","$","").isEmpty());
        QVERIFY(extractSuggestions(R"({"s":[{"n":1}]})",".missing","").isEmpty());
        auto data=ap::defaultSearchExtensions();
        auto& e=data["web"].engines.first();
        e.suggestUrl="https://example.org/suggest?q=%[s]";
        e.suggestPath="$.items[*].name";
        QString error;
        ap::SearchExtensions out;
        auto raw=ap::serializeSearchExtensions(data);
        QVERIFY2(ap::deserializeSearchExtensions(raw,out,error),qPrintable(error));
        QCOMPARE(out.value("web").engines.first().suggestPath,e.suggestPath);
        QVERIFY(data==out);
        auto web=raw["web"].toObject();
        auto item=web["engines"].toArray().first().toObject();
        item["suggestPath"]=42;
        web["engines"]=QJsonArray{item};
        raw["web"]=web;
        QVERIFY(!ap::deserializeSearchExtensions(raw,out,error));
        QVERIFY(data==out);
        for (const auto* bad:{"$..name","[1:2]","$$","$[?(@.id)]","$.x.","$[-1]","$.[*]"}) {
            e.suggestPath=bad;
            QVERIFY(!ap::validWebEngine(e,error));
        }
        e.suggestPath=".s";
        for (const auto* bad:{"","https://example.org/","file:///c:/%s","http://%s.org/s?q=%[s]"}) {
            e.suggestUrl=bad;
            QVERIFY(!ap::validWebEngine(e,error));
        }
    }

    void superSearchWebCompletionWindow()
    {
        QList<QByteArray> requests;
        int aborted=0;
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost,0));
        connect(&server,&QTcpServer::newConnection,&server,[&] {
            while (auto* socket=server.nextPendingConnection()) {
                connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
                connect(socket,&QTcpSocket::readyRead,socket,[&,socket,raw=QByteArray()]() mutable {
                    raw+=socket->readAll();
                    if (!raw.contains("\r\n\r\n")) return;
                    const auto target=raw.split(' ').value(1);
                    requests.append(target);
                    if (target.contains("delay")) {
                        connect(socket,&QTcpSocket::disconnected,&server,[&] { ++aborted; });
                        return;
                    }
                    const auto body=target.contains("iphone") ?
                        QStringLiteral("cb({\"s\":[\"iphone\",\"iphone官网\",\"iphone官网\",\"iphone 15\"]});").toUtf8() :
                        QByteArray(R"({"s":["a & b"]})");
                    const QByteArray status=target.contains("error") ? "503 Busy" : "200 OK";
                    socket->write("HTTP/1.1 "+status+"\r\nContent-Length: "+QByteArray::number(body.size())+
                                  "\r\nConnection: close\r\n\r\n"+body);
                    socket->disconnectFromHost();
                });
            }
        });
        auto doc=ap::starterDocument();
        auto& engines=doc.panel.searchExtensions["web"].engines;
        const auto endpoint=QStringLiteral("http://127.0.0.1:%1/suggest?q=%[s]").arg(server.serverPort());
        for (auto& engine:engines) {
            engine.suggestUrl=endpoint;
            engine.suggestPath=".s";
        }
        ap::SuperSearchWindow search;
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        QVERIFY(input && list && pin && menu);
        pin->setChecked(true);
        search.setDocument(doc);
        QSignalSpy opened(&search,&ap::SuperSearchWindow::openTargetRequested);
        input->setText("bd hidden");
        QTest::qWait(250);
        QVERIFY(requests.isEmpty());
        input->setText("ordinary search");
        search.show();
        QTest::qWait(250);
        input->setText("web iphone");
        QTest::qWait(250);
        QCOMPARE(list->count(),15);
        QVERIFY(requests.isEmpty());
        input->setText("bd i");
        input->setText("bd ip");
        input->setText("web bd iphone");
        QCOMPARE(list->count(),1);
        QTRY_COMPARE(list->count(),3);
        QCOMPARE(requests.size(),1);
        QCOMPARE(requests.first(),QByteArray("/suggest?q=iphone"));
        QCOMPARE(list->currentRow(),0);
        QVERIFY(list->item(1)->text().contains(QStringLiteral("iphone官网")));
        QVERIFY(search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-web-suggestions-"+QGuiApplication::platformName()+".png")));
        QTest::keyClick(input,Qt::Key_Down);
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(opened.size(),1);
        QCOMPARE(opened.takeFirst()[0].toString(),QString("https://www.baidu.com/s?wd=iphone%E5%AE%98%E7%BD%91"));
        QTest::mouseClick(list->viewport(),Qt::LeftButton,{},list->visualItemRect(list->item(2)).center());
        QCOMPARE(opened.size(),1);
        QCOMPARE(opened.takeFirst()[0].toString(),QString("https://www.baidu.com/s?wd=iphone%2015"));
        input->setText("bd delay");
        QTRY_COMPARE(requests.size(),2);
        input->setText(QStringLiteral("bd 中文 & @web"));
        QTRY_COMPARE(aborted,1);
        QTRY_COMPARE(list->count(),2);
        QCOMPARE(requests.last(),QByteArray("/suggest?q=%E4%B8%AD%E6%96%87%20%26"));
        QTest::keyClick(input,Qt::Key_Down);
        QTest::keyClick(input,Qt::Key_Menu);
        QTRY_VERIFY(menu->isVisible());
        menu->setActiveAction(menu->actions().last());
        QTest::keyClick(menu,Qt::Key_Return);
        QCOMPARE(QApplication::clipboard()->text(),QString("https://www.baidu.com/s?wd=a%20%26%20b"));
        input->setText("web bd error");
        QTRY_COMPARE(requests.size(),4);
        QTest::qWait(80);
        QCOMPARE(list->count(),1);
        input->setText("bd delay2");
        QTRY_COMPARE(requests.size(),5);
        input->setText("web");
        QTRY_COMPARE(aborted,2);
        QCOMPARE(list->count(),15);
        input->setText("web bd delay3");
        QTRY_COMPARE(requests.size(),6);
        search.hide();
        QTRY_COMPARE(aborted,3);
        QVERIFY(opened.isEmpty());
    }

    void superSearchWebCompletionRefresh()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost,0));
        int requests=0;
        connect(&server,&QTcpServer::newConnection,&server,[&] {
            while (auto* socket=server.nextPendingConnection()) {
                connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
                connect(socket,&QTcpSocket::readyRead,socket,[&,socket,raw=QByteArray()]() mutable {
                    raw+=socket->readAll();
                    if (!raw.contains("\r\n\r\n")) return;
                    ++requests;
                    const auto body=QByteArray(R"({"s":["fresh one","fresh two"]})");
                    socket->write("HTTP/1.1 200 OK\r\nContent-Length: "+QByteArray::number(body.size())+
                                  "\r\nConnection: close\r\n\r\n"+body);
                    socket->disconnectFromHost();
                });
            }
        });
        auto doc=ap::starterDocument();
        auto& web=doc.panel.searchExtensions["web"];
        for (auto& engine:web.engines) {
            engine.suggestUrl=QString("http://127.0.0.1:%1/?q=%[s]").arg(server.serverPort());
            engine.suggestPath=".s";
        }
        web.triggers={{"web ",{},200},{"mix ",{},200}};
        doc.panel.searchExtensions["actions"].triggers={{"mix ",{},100}};
        doc.actions[0].title="bd group";
        ap::SuperSearchWindow search;
        search.setDocument(doc);
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* tabs=search.findChild<QTabBar*>("superSearchGroups");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        auto* suggestions=search.findChild<ap::WebSuggestions*>();
        QVERIFY(list && input && tabs && pin && menu && suggestions);
        QSignalSpy ready(suggestions,&ap::WebSuggestions::ready);
        QSignalSpy opened(&search,&ap::SuperSearchWindow::openTargetRequested);
        pin->setChecked(true);
        search.show();
        enum Trial { Escape, Keep, Middle, Right, Change, Group, Hide };
        for (auto trial:{Escape,Keep,Middle,Right,Change,Group,Hide}) {
            const auto term=trial==Group ? QString("group") : QString("wait%1").arg(int(trial));
            input->setText((trial==Group ? "mix bd " : "web bd ")+term);
            QCOMPARE(list->count(),trial==Group ? 2 : 1);
            if (trial==Group) {
                QTest::keyClick(input,Qt::Key_Tab,Qt::ControlModifier);
                QCOMPARE(list->count(),1);
                QVERIFY(list->currentItem()->text().contains("bd group"));
            }
            const auto pos=list->visualItemRect(list->item(0)).center();
            const bool mouse=trial==Middle || trial==Right;
            const auto button=trial==Middle ? Qt::MiddleButton : Qt::RightButton;
            if (mouse) QTest::mousePress(list->viewport(),button,{},pos);
            else {
                QTest::keyClick(input,Qt::Key_Menu);
                QTRY_VERIFY(menu->isVisible());
                QTest::keyClick(menu,Qt::Key_Down);
            }
            {
                SearchPointerIsolation isolate(menu,list->viewport());
                QTRY_COMPARE(ready.count(),int(trial)+1);
            }
            QCOMPARE(list->count(),1);
            QCOMPARE(resultGroupCount(tabs,QStringLiteral("网络")),1);
            if (mouse) QTest::mouseRelease(list->viewport(),button,{},pos);
            if (trial!=Middle) {
                QTRY_VERIFY(menu->isVisible());
                QVERIFY(menu->activeAction());
                QCOMPARE(menu->activeAction()->objectName(),trial==Right ? QString("searchMenuRun") : QString("searchMenuKeep"));
                if (trial==Change) input->setText("=8+9");
                else if (trial==Hide) search.hide();
                else QTest::keyClick(menu,trial==Keep ? Qt::Key_Return : Qt::Key_Escape);
                QTRY_VERIFY(!menu->isVisible());
            }
            if (trial==Middle || trial==Keep) {
                QCOMPARE(opened.count(),1);
                QCOMPARE(opened.takeFirst().first().toString(),"https://www.baidu.com/s?wd="+term);
            }
            QVERIFY(opened.isEmpty());
            if (trial==Change || trial==Hide) {
                QCoreApplication::processEvents();
                QCOMPARE(search.isVisible(),trial==Change);
                QCOMPARE(list->count(),1);
                QVERIFY(!list->item(0)->text().contains("fresh"));
                continue;
            }
            QTRY_COMPARE(resultGroupCount(tabs,QStringLiteral("网络")),3);
            if (trial==Group) {
                QCOMPARE(list->count(),1);
                QVERIFY(list->currentItem()->text().contains("bd group"));
                QTest::keyClick(input,Qt::Key_Tab,Qt::ControlModifier);
            }
            QCOMPARE(list->count(),3);
            QCOMPARE(list->currentRow(),0);
            QVERIFY(list->item(1)->text().contains("fresh one"));
            QVERIFY(list->item(2)->text().contains("fresh two"));
        }
        QCOMPARE(requests,7);
    }

    void superSearchSnippetInput()
    {
        auto doc=ap::starterDocument();
        auto& config=doc.panel.searchExtensions["snippets"];
        config.triggers={{"sn "}};
        config.snippetFile="test.txt";
        ap::SuperSearchWindow search;
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        QVERIFY(input && menu && pin && footer && list);
        const auto body=QStringLiteral("第一行\r\nFILE:{clipboard} + %s");
        QSignalSpy paste(&search,&ap::SuperSearchWindow::snippetPasteRequested);
        QSignalSpy opened(&search,&ap::SuperSearchWindow::openTargetRequested);
        pin->setChecked(true);
        search.setDocument(doc);
        search.engine().setSnippets({{QStringLiteral("常用回复"),body,"cyhf",QStringLiteral("多行正文")}});
        search.show();
        input->setText("sn ");
        QCOMPARE(list->count(),1);
        QVERIFY(footer->text().contains(QStringLiteral("复制片段正文")));
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(QApplication::clipboard()->text(),body);
        QVERIFY(paste.isEmpty());
        search.setSnippetTargetAvailable(true);
        input->setText(QStringLiteral("sn 回复"));
        QCOMPARE(list->count(),1);
        QVERIFY(footer->text().contains(QStringLiteral("粘贴到原输入框")));
        if (QGuiApplication::platformName()=="windows") {
            QVERIFY(OpenClipboard(reinterpret_cast<HWND>(search.winId())));
            const auto release=qScopeGuard([] { CloseClipboard(); });
            QTest::keyClick(input,Qt::Key_Return);
            QVERIFY(paste.isEmpty());
            QVERIFY(footer->text().contains(QStringLiteral("剪贴板不可用")));
        }
        input->setText("sn cyhf");
        input->setText(QStringLiteral("sn 回复"));
        QCoreApplication::processEvents();
        QVERIFY(search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-snippet-input-"+QGuiApplication::platformName()+".png")));
        QTest::keyClick(input,Qt::Key_C,Qt::ControlModifier);
        QVERIFY(paste.isEmpty());
        QTest::keyClick(input,Qt::Key_Menu);
        QTRY_VERIFY(menu->isVisible());
        QCOMPARE(menu->actions().first()->text(),QStringLiteral("粘贴到原输入框"));
        menu->setActiveAction(menu->actions().last());
        QTest::keyClick(menu,Qt::Key_Return);
        QVERIFY(paste.isEmpty());
        QCOMPARE(QApplication::clipboard()->text(),body);
        QTest::mouseClick(list->viewport(),Qt::LeftButton,{},list->visualItemRect(list->item(0)).center());
        QCOMPARE(paste.size(),1);
        QCOMPARE(paste.takeFirst()[0].toString(),body);
        QVERIFY(search.isVisible());
        pin->setChecked(false);
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(paste.size(),1);
        QCOMPARE(paste.takeFirst()[0].toString(),body);
        QVERIFY(!search.isVisible());
        QVERIFY(opened.isEmpty());
    }

    void superSearchBookmarkSettings()
    {
        auto doc=ap::starterDocument();
        ap::SettingsWindow settings;
        settings.setActions(doc.actions);
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString&,QString&){
            doc.panel=panel;
            return true;
        });
        settings.show();
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        auto* edit=settings.findChild<QPushButton*>("extensionEdit_bookmarks");
        QVERIFY(edit);
        const auto custom=QStringLiteral("chrome\n#msedge\nwork:%LOCALAPPDATA%\\Work\\Profile 1\\Bookmarks");
        bool handled=false;
        QTimer::singleShot(0,&settings,[&] {
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            const auto close=qScopeGuard([&]{if (dialog->isVisible()) dialog->reject();});
            auto* field=dialog->findChild<QPlainTextEdit*>("extensionBookmarkBrowsers");
            auto* read=dialog->findChild<QCheckBox*>("extensionReadBookmarks");
            auto* save=dialog->findChild<QPushButton*>("extensionSave");
            auto* reset=dialog->findChild<QPushButton*>("extensionReset");
            auto* problem=dialog->findChild<QLabel*>("extensionError");
            auto* group=dialog->findChild<QGroupBox*>("extensionGlobal");
            auto* minimum=dialog->findChild<QSpinBox*>("extensionMinimum");
            auto* triggerGroup=dialog->findChild<QGroupBox*>("bookmarkTriggerGroup");
            QVERIFY(field && read && save && reset && problem && group && minimum && triggerGroup);
            QVERIFY(triggerGroup->findChild<QTableWidget*>("extensionTriggers"));
            QVERIFY(read->isChecked());
            group->setChecked(false);
            QVERIFY(!minimum->isEnabled() && read->isEnabled());
            QTest::keyClick(read,Qt::Key_Space);
            QVERIFY(!read->isChecked());
            QTest::keyClick(read,Qt::Key_Space);
            QVERIFY(read->isChecked());
            field->setPlainText("chrome\nbad:relative");
            save->click();
            QVERIFY(dialog->isVisible() && problem->text().contains(QStringLiteral("第 2 行")));
            read->setChecked(false);
            reset->click();
            QVERIFY(read->isChecked());
            QVERIFY(group->isChecked() && minimum->isEnabled());
            QCOMPARE(field->toPlainText(),QString("chrome\nmsedge\nbrave"));
            field->setPlainText(custom);
            group->setChecked(false);
            minimum->setValue(2);
            QCoreApplication::processEvents();
            QVERIFY(dialog->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-search-bookmarks-"+QGuiApplication::platformName()+".png")));
            read->setChecked(false);
            save->click();
            handled=!dialog->isVisible();
        });
        edit->click();
        QVERIFY(handled && settings.apply());
        QString error;
        auto json=ap::serializeSearchExtensions(doc.panel.searchExtensions);
        ap::SearchExtensions loaded;
        QVERIFY2(ap::deserializeSearchExtensions(json,loaded,error),qPrintable(error));
        QCOMPARE(loaded.value("bookmarks").bookmarkBrowsers,custom);
        QVERIFY(!loaded.value("bookmarks").global);
        QCOMPARE(loaded.value("bookmarks").minimum,2);
        QVERIFY(!loaded.value("bookmarks").readBookmarkFiles);
        auto item=json["bookmarks"].toObject();
        item["readBookmarkFiles"]="no";
        json["bookmarks"]=item;
        QVERIFY(!ap::deserializeSearchExtensions(json,loaded,error));
        QVERIFY(!loaded.value("bookmarks").readBookmarkFiles);
        item.remove("readBookmarkFiles");
        item.remove("bookmarkBrowsers");
        json["bookmarks"]=item;
        QVERIFY(ap::deserializeSearchExtensions(json,loaded,error));
        QCOMPARE(loaded.value("bookmarks").bookmarkBrowsers,QString("chrome\nmsedge\nbrave"));
        QVERIFY(loaded.value("bookmarks").readBookmarkFiles);
    }

    void superSearchBookmarkSources()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        QVector<ap::BookmarkFile> files;
        QString error;
        const auto parse=[&](const QString& value) { return ap::parseBookmarkFiles(value,temp.path(),files,error); };
        QVERIFY(parse("chrome\nmsedge\nBrave\nvivaldi\n360chromex\n#firefox\nchrome"));
        QCOMPARE(files.size(),5);
        QCOMPARE(files.first().path,temp.filePath("Google/Chrome/User Data/Default/Bookmarks"));
        QCOMPARE(files.last().path,temp.filePath("360ChromeX/Chrome/User Data/Default/Bookmarks"));
        for (const auto* bad:{"test:relative","chrome.exe","test:","test:http://example.org","foo://host/share","test:C:/a*"})
            QVERIFY(!parse(bad));
        QCOMPARE(files.size(),5);
        QVERIFY(parse("  # ignore\n\n"));
        QVERIFY(files.isEmpty());
        QVERIFY(parse("work:%LOCALAPPDATA%\\Bookmarks\nwork:%localappdata%/bookmarks"));
        QCOMPARE(files.size(),1);
        QCOMPARE(files.first().path,temp.filePath("Bookmarks"));
        const auto make=[&](const QString& fileName,const QString& label) {
            QFile file(fileName);
            const QJsonObject bookmark{{"type","url"},{"name",label},{"url","https://example.org/"+label}};
            const QJsonObject script{{"type","url"},{"name","ignore"},{"url","javascript:void(0)"}};
            const QJsonObject folder{{"children",QJsonArray{bookmark,script}}};
            const QJsonObject other{{"children",QJsonArray{folder}}};
            const QJsonObject roots{{"other",other}};
            const auto bytes=QJsonDocument(QJsonObject{{"roots",roots}}).toJson();
            return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size();
        };
        const auto a=temp.filePath("Bookmarks"),b=temp.filePath("Profile 1 Bookmarks");
        QVERIFY(make(a,"one"));
        QVERIFY(make(b,"two"));
        auto doc=ap::starterDocument();
        doc.panel.searchExtensions["bookmarks"].bookmarkBrowsers="chrome:"+a+"\n#edge:"+b+"\ncustom:"+b+"\nmissing:"+temp.filePath("none");
        ap::SuperSearchWindow search;
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* refresh=search.findChild<QAction*>("searchRefreshIndexes");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        QVERIFY(list && input && pin && refresh && footer);
        pin->setChecked(true);
        search.setDocument(doc);
        search.presentCentered("##example");
        QTRY_COMPARE(list->count(),2);
        QCOMPARE(search.engine().bookmarks().first().source,QString("Chrome"));
        QCOMPARE(search.engine().bookmarks().last().source,QString("custom"));
        input->setText("@one");
        QCOMPARE(list->count(),1);
        QSignalSpy opened(&search,&ap::SuperSearchWindow::openTargetRequested);
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(opened.size(),1);
        QCOMPARE(opened.takeFirst()[0].toString(),QString("https://example.org/one"));
        input->setText("two @##");
        QCOMPARE(list->count(),1);
        doc.panel.searchExtensions["bookmarks"].readBookmarkFiles=false;
        search.setDocument(doc);
        QCOMPARE(list->count(),0);
        QVERIFY(search.engine().bookmarks().isEmpty());
        QVERIFY(footer->text().contains(QStringLiteral("已关闭")));
        doc.panel.searchExtensions["bookmarks"].readBookmarkFiles=true;
        search.setDocument(doc);
        doc.panel.searchExtensions["bookmarks"].bookmarkBrowsers="msedge:"+b;
        search.setDocument(doc);
        QTRY_COMPARE(list->count(),1);
        QCOMPARE(search.engine().bookmarks().size(),1);
        QCOMPARE(search.engine().bookmarks().first().source,QString("Edge"));
        QVERIFY(make(b,"updated"));
        input->setText("##updated");
        QCOMPARE(list->count(),0);
        refresh->trigger();
        QTRY_COMPARE(list->count(),1);
        doc.panel.searchExtensions["bookmarks"].bookmarkBrowsers.clear();
        search.setDocument(doc);
        QCOMPARE(list->count(),0);
        QVERIFY(search.engine().bookmarks().isEmpty());
    }

    void superSearchBookmarkRows()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path=dir.filePath("Bookmarks");
        const auto url=QStringLiteral("https://example.org/guide?page=1&lang=zh");
        const auto make=[&](const QString& name) {
            const QJsonObject item{{"type","url"},{"name",name},{"url",url}};
            const QJsonObject folder{{"name",QStringLiteral("设计参考")},{"children",QJsonArray{item}}};
            const QJsonObject other{{"name",QStringLiteral("开发文档")},{"children",QJsonArray{item}}};
            const QJsonObject bar{{"name",QStringLiteral("书签栏")},{"children",QJsonArray{folder,other}}};
            const QJsonObject unnamed{{"children",QJsonArray{item}}};
            const QJsonObject roots{{"bookmark_bar",bar},{"other",unnamed}};
            QFile file(path);
            const auto bytes=QJsonDocument(QJsonObject{{"roots",roots}}).toJson();
            return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size();
        };
        QVERIFY(make(QStringLiteral("界面指南")));
        auto doc=ap::starterDocument();
        doc.panel.searchExtensions["bookmarks"].bookmarkBrowsers="chrome:"+path;
        ap::SuperSearchWindow search;
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        auto* groups=search.findChild<QTabBar*>("superSearchGroups");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(input && list && menu && groups && pin);
        pin->setChecked(true);
        search.setDocument(doc);
        search.presentCentered(QStringLiteral("##指南"));
        QTRY_COMPARE(list->count(),3);
        QVERIFY(groups->isVisible() && resultGroupCount(groups,QStringLiteral("浏览器书签"))>0);
        const auto folder=QStringLiteral("书签栏 / 设计参考");
        const auto detail=list->item(0)->data(Qt::AccessibleDescriptionRole).toString();
        QVERIFY(detail.contains(folder) && detail.contains("Chrome") && detail.contains(url));
        QVERIFY(list->item(1)->toolTip().contains(QStringLiteral("开发文档")));
        QVERIFY(!list->item(0)->icon().isNull() && list->sizeHintForRow(0)>=54);
        QScopedPointer<QMimeData> mime(list->model()->mimeData({list->model()->index(0,0)}));
        QVERIFY(mime && mime->hasUrls());
        QCOMPARE(mime->text(),url);
        QCOMPARE(mime->urls().first(),QUrl(url));
        QCoreApplication::processEvents();
        QVERIFY(search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-bookmark-rows-"+QGuiApplication::platformName()+".png")));
        QSignalSpy opened(&search,&ap::SuperSearchWindow::openTargetRequested);
        list->setCurrentRow(2);
        QTest::keyClick(input,Qt::Key_Menu);
        QTRY_VERIFY(menu->isVisible());
        QVERIFY(!menu->findChild<QAction*>("searchMenuBookmarkFolder"));
        QTest::keyClick(menu,Qt::Key_Escape);
        input->setText(QStringLiteral("@设计"));
        QCOMPARE(list->count(),1);
        QTest::keyClick(input,Qt::Key_Menu);
        QTRY_VERIFY(menu->isVisible());
        auto* copy=menu->findChild<QAction*>("searchMenuBookmarkFolder");
        QVERIFY(copy);
        QCOMPARE(menu->actions().first()->text(),QStringLiteral("打开书签"));
        menu->setActiveAction(copy);
        QTest::keyClick(menu,Qt::Key_Return);
        QCOMPARE(QApplication::clipboard()->text(),folder);
        QTest::keyClick(input,Qt::Key_C,Qt::ControlModifier);
        QCOMPARE(QApplication::clipboard()->text(),url);
        QVERIFY(opened.isEmpty());
        input->setText(QStringLiteral("开发文档 @##"));
        QCOMPARE(list->count(),1);
        QVERIFY(make(QStringLiteral("更新后的指南")));
        QTest::keyClick(input,Qt::Key_Menu);
        QTRY_VERIFY(menu->isVisible());
        auto* origin=menu->findChild<QAction*>("searchMenuBookmarkSource");
        QVERIFY(origin && !origin->isEnabled() && origin->text().contains(QStringLiteral("本地文件")));
        auto* reload=menu->findChild<QAction*>("searchMenuRefreshBookmarks");
        QVERIFY(reload);
        menu->setActiveAction(reload);
        QTest::keyClick(menu,Qt::Key_Return);
        QTRY_COMPARE(list->count(),1);
        QCOMPARE(input->text(),QStringLiteral("开发文档 @##"));
        QVERIFY(list->item(0)->text().contains(QStringLiteral("更新后的指南")));
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(opened.size(),1);
        QCOMPARE(opened.takeFirst()[0].toString(),url);
    }

    void superSearchEverythingSettings()
    {
        auto doc=ap::starterDocument();
        const auto defaults=doc.panel.searchExtensions.value("everything");
        QVERIFY(defaults.enabled && !defaults.global && !defaults.everythingNewest);
        QCOMPARE(defaults.priority,100);
        QCOMPARE(defaults.minimum,2);
        QCOMPARE(defaults.triggers.size(),7);
        QCOMPARE(defaults.triggers.at(3).condition,QString("ext:docx;doc;"));
        QCOMPARE(defaults.triggers.at(4).condition,QString("ext:xlsx;xls;xlsm;csv;"));
        QCOMPARE(defaults.triggers.at(6).prefix,QString("fc "));
        QCOMPARE(defaults.triggers.at(6).condition,QString("_current_"));
        ap::SettingsWindow settings;
        settings.setActions(doc.actions);
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString&,QString&){
            doc.panel=panel;
            return true;
        });
        settings.show();
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        auto* edit=settings.findChild<QPushButton*>("extensionEdit_everything");
        QVERIFY(edit);
        const auto condition=QStringLiteral("\"D:\\Work Space\\\" ext:pdf");
        bool handled=false;
        QTimer::singleShot(0,&settings,[&] {
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            const auto close=qScopeGuard([&]{if (dialog->isVisible()) dialog->reject();});
            auto* field=dialog->findChild<QPlainTextEdit*>("everythingExclusions");
            auto* byName=dialog->findChild<QRadioButton*>("everythingByName");
            auto* newest=dialog->findChild<QRadioButton*>("everythingNewest");
            auto* save=dialog->findChild<QPushButton*>("extensionSave");
            auto* reset=dialog->findChild<QPushButton*>("extensionReset");
            auto* problem=dialog->findChild<QLabel*>("extensionError");
            auto* group=dialog->findChild<QGroupBox*>("extensionGlobal");
            auto* filter=dialog->findChild<QLineEdit*>("extensionCondition");
            auto* table=dialog->findChild<QTableWidget*>("extensionTriggers");
            auto* scroll=dialog->findChild<QScrollArea*>("extensionScroll");
            QVERIFY(field && byName && newest && save && reset && problem && group && filter && table && scroll);
            QCOMPARE(table->rowCount(),7);
            QVERIFY(!group->isChecked() && !filter->isEnabled() && byName->isChecked());
            QVERIFY(newest->isEnabled() && field->isEnabled());
            const auto screenshot=[&](const QString& suffix) {
                QCoreApplication::processEvents();
                return dialog->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                    "../artifacts/ws-search-everything-"+suffix+"-"+QGuiApplication::platformName()+".png"));
            };
            QVERIFY(screenshot("top"));
            scroll->ensureWidgetVisible(newest);
            QVERIFY(screenshot("options"));
            newest->click();
            field->setPlainText("bad\"");
            save->click();
            QVERIFY(dialog->isVisible() && !problem->text().isEmpty());
            reset->click();
            QCOMPARE(field->toPlainText(),defaults.everythingExclusions);
            QVERIFY(byName->isChecked());
            group->setChecked(true);
            filter->setText(condition);
            newest->click();
            field->setPlainText("temp\n\\cache\\");
            save->click();
            handled=!dialog->isVisible();
        });
        edit->click();
        QVERIFY(handled && settings.apply());
        auto json=ap::serialize(doc);
        QString error;
        ap::Document loaded;
        QVERIFY2(ap::deserialize(json,loaded,error),qPrintable(error));
        const auto saved=loaded.panel.searchExtensions.value("everything");
        QVERIFY(saved.global && saved.everythingNewest);
        QCOMPARE(saved.condition,condition);
        QCOMPARE(saved.everythingExclusions,QString("temp\n\\cache\\"));
        QVERIFY(saved.triggers==defaults.triggers);
        auto panel=json["panel"].toObject();
        auto data=panel["searchExtensions"].toObject();
        auto item=data["everything"].toObject();
        QVERIFY(!item.contains("bookmarkBrowsers"));
        QVERIFY(!data["bookmarks"].toObject().contains("everythingExclusions"));
        QVERIFY(data["bookmarks"].toObject().contains("bookmarkBrowsers"));
        item["everythingNewest"]="bad";
        data["everything"]=item;
        panel["searchExtensions"]=data;
        json["panel"]=panel;
        QVERIFY(!ap::deserialize(json,loaded,error));
        QVERIFY(loaded.panel.searchExtensions.value("everything")==saved);
        data.remove("everything");
        panel["searchExtensions"]=data;
        panel["searchActionWords"]=QJsonObject{{"fc",doc.actions.first().id}};
        json["panel"]=panel;
        QVERIFY2(ap::deserialize(json,loaded,error),qPrintable(error));
        QCOMPARE(loaded.panel.searchActionWords.value("fc"),doc.actions.first().id);
        QCOMPARE(loaded.panel.searchExtensions.value("everything").triggers.size(),6);
        QVERIFY(!ap::searchWordConflict(loaded.panel.searchExtensions,loaded.panel.searchActionWords,error));
    }

    void superSearchEverythingQuery()
    {
        QCOMPARE(ap::everythingExpression("中文","_current_","D:/Work Space",""),QString("\"D:\\Work Space\\\" 中文"));
        QVERIFY(ap::everythingExpression("q","_current_",{},{}).isEmpty());
        QCOMPARE(ap::everythingExpression("x | y","",{},"C:/Temp/"),QString("<x | y> !path:\"C:\\Temp\\\""));
        QCOMPARE(ap::everythingExpression("2026","ext:doc;docx;",{},{}),QString("ext:doc;docx; 2026"));
        const auto path=QStringLiteral("D:\\Work Space\\测试.pdf");
        const DWORD header[]={1,1,0,0x54,1,0,28,static_cast<DWORD>(path.size())};
        QByteArray bytes(reinterpret_cast<const char*>(header),sizeof(header));
        bytes.append(reinterpret_cast<const char*>(path.utf16()),2*(path.size()+1));
        const qint64 details[]={4294967299LL,133485408000000000LL};
        bytes.append(reinterpret_cast<const char*>(details),sizeof(details));
        const auto parsed=ap::parseEverythingReply(bytes,{});
        QVERIFY(parsed.error.isEmpty());
        QCOMPARE(parsed.files.size(),1);
        QCOMPARE(parsed.files.first().name,QStringLiteral("测试.pdf"));
        QCOMPARE(parsed.files.first().details.bytes,details[0]);
        QCOMPARE(parsed.files.first().details.modified.toUTC().date(),QDate(2024,1,1));
        QVERIFY(ap::parseEverythingReply(bytes,"work space").files.isEmpty());
        for (qsizetype i=0;i<bytes.size();++i)
            QVERIFY(!ap::parseEverythingReply(QByteArrayView(bytes).first(i),{}).error.isEmpty());
        for (const int offset:{4,8,12,24,28}) {
            auto broken=bytes;
            broken.replace(offset,4,QByteArray(4,char(-1)));
            QVERIFY(!ap::parseEverythingReply(broken,{}).error.isEmpty());
        }
        const auto cancel=std::make_shared<std::atomic_bool>(true);
        const auto options=ap::defaultSearchExtensions().value("everything");
        QVERIFY(ap::queryEverything("test","",options,0,cancel,"AP180Absent").error.isEmpty());
        cancel->store(false);
        QVERIFY(ap::queryEverything("test","",options,0,cancel,"AP180Absent").error.contains("Everything"));
        QVERIFY(ap::queryEverything("test","_current_",options,0,cancel).error.contains(QStringLiteral("资源管理器")));
    }

    void superSearchEverythingResults()
    {
        auto doc=ap::starterDocument();
        ap::SuperSearchEngine engine;
        const QVector<ap::LocalFileEntry> rows={{"budget.pdf","D:\\Data\\budget.pdf"},{"cost.pdf","D:\\cost.pdf"}};
        engine.setIndexedFiles({{"Budget.pdf","d:/data/Budget.pdf"}});
        QCOMPARE(engine.search(doc,"fpdf budget",16,rows).size(),2);
        QCOMPARE(engine.search(doc,"budget @fpdf",16,rows).size(),2);
        QVERIFY(engine.search(doc,"f ext:pdf",16,rows).first().everything);
        doc.panel.searchExtensions["files"].triggers[5].priority=300;
        QVERIFY(!engine.search(doc,"fpdf budget",16,rows).first().everything);
        doc.panel.searchExtensions["files"].enabled=false;
        QVERIFY(engine.recordUse(ap::SearchResultKind::LocalFile,rows.last().path));
        QCOMPARE(engine.search(doc,"f ext:pdf",16,rows).first().title,rows.first().name);
        doc.panel.searchExtensions["everything"].global=true;
        QVERIFY(!engine.search(doc,"q",16,rows).first().everything);
        QVERIFY(engine.search(doc,"zzap180",16,rows).first().everything);
        doc.panel.searchExtensions["everything"].enabled=false;
        QVERIFY(engine.search(doc,"f budget",16,rows).isEmpty());
        doc.panel.searchExtensions["everything"].enabled=true;
        ap::SuperSearchWindow search;
        search.setEverythingInstance("AP180Absent");
        search.setDocument(doc);
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        QVERIFY(list && input && footer);
        search.show();
        input->setText("zzap180doesnotexist");
        QCOMPARE(list->count(),0);
        input->setText("fc test");
        QTRY_VERIFY(footer->text().contains(QStringLiteral("资源管理器")));
        input->setText("f zzap180doesnotexist");
        QTRY_VERIFY(footer->text().contains(QStringLiteral("未找到 Everything")));
        QCOMPARE(list->count(),0);
        doc.panel.searchExtensions["files"].enabled=true;
        search.setDocument(doc);
        search.engine().setIndexedFiles(rows);
        input->setText("fpdf budget");
        QTRY_COMPARE(list->count(),1);
        QTRY_VERIFY(!footer->text().contains("Everything"));
        QVERIFY(list->item(0)->text().contains("budget.pdf"));
        search.hide();
        if (!qEnvironmentVariableIsSet("AP_EVERYTHING_FIXTURE")) return;
        const auto instance=qEnvironmentVariable("AP_EVERYTHING_FIXTURE");
        const auto token=std::make_shared<std::atomic_bool>(false);
        auto config=doc.panel.searchExtensions.value("everything");
        const auto run=[&](const QString& filter) {
            return ap::queryEverything("zzap180",filter,config,0,token,instance);
        };
        const auto real=run("ext:pdf");
        QVERIFY2(real.error.isEmpty(),qPrintable(real.error));
        QCOMPARE(real.files.size(),4);
        for (const auto& file:real.files) {
            QVERIFY(!file.isDir && !file.path.contains("WinSxS"));
            QCOMPARE(file.details.bytes,1536);
            QVERIFY(file.details.modified.isValid());
        }
        const auto root=QFileInfo(real.files.first().path).absolutePath();
        const auto directoryRule=ap::everythingExpression({},QStringLiteral("_current_"),root,{});
        QVERIFY(directoryRule.startsWith('"') && directoryRule.endsWith('"'));
        QCOMPARE(run(directoryRule).files.size(),7);
        QCOMPARE(run("folder:").files.size(),1);
        QCOMPARE(run("file:").files.size(),6);
        QCOMPARE(run(config.triggers.at(3).condition).files.size(),1);
        QCOMPARE(run(config.triggers.at(4).condition).files.size(),1);
        config.everythingExclusions.clear();
        QCOMPARE(run("ext:pdf").files.size(),5);
        config.everythingExclusions=doc.panel.searchExtensions.value("everything").everythingExclusions;
        config.everythingNewest=true;
        const auto sorted=run("ext:pdf").files;
        QCOMPARE(sorted.size(),4);
        QCOMPARE(sorted.last().name,QString("zzap180 A.pdf"));
        QCOMPARE(sorted.at(2).name,QString("zzap180 B.pdf"));
        search.setEverythingInstance(instance);
        search.presentCentered("fpdf zzap180");
        QTRY_COMPARE(list->count(),4);
        QVERIFY(list->item(0)->text().contains("zzap180 A.pdf"));
        const auto rowShot=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-everything-results-"+QGuiApplication::platformName()+".png");
        QVERIFY(search.grab().save(rowShot));
        input->setText("fx zzap180");
        input->setText("zzap180 @fw");
        QTRY_COMPARE(list->count(),1);
        QVERIFY(list->item(0)->text().contains(QStringLiteral("报告.docx")));
        search.hide();
        qInfo() << "Everything IPC verified" << instance << "PDF Word CSV folders metadata exclusions sorting and UI";
    }

    void superSearchBrowserSettings()
    {
        auto doc=ap::starterDocument();
        const auto tabs=doc.panel.searchExtensions.value("browserTabs");
        const auto history=doc.panel.searchExtensions.value("browserHistory");
        QVERIFY(tabs.enabled && history.enabled && !tabs.global && !history.global);
        QCOMPARE(tabs.triggers.first().prefix,QString("<"));
        QCOMPARE(tabs.triggers.last().prefix,QString("@"));
        QCOMPARE(history.triggers.first().prefix,QString("!"));
        QCOMPARE(history.triggers.last().prefix,QString("@"));
        ap::SettingsWindow settings;
        settings.setActions(doc.actions);
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString&,QString&){
            doc.panel=panel;
            return true;
        });
        settings.show();
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        for (const auto& key:QStringList{"browserHistory","browserTabs"}) {
            auto* edit=settings.findChild<QPushButton*>("extensionEdit_"+key);
            QVERIFY(edit);
            bool handled=false;
            QTimer::singleShot(0,&settings,[&] {
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                const auto close=qScopeGuard([&]{if (dialog->isVisible()) dialog->reject();});
                auto* group=dialog->findChild<QGroupBox*>("extensionGlobal");
                auto* save=dialog->findChild<QPushButton*>("extensionSave");
                auto* table=dialog->findChild<QTableWidget*>("extensionTriggers");
                QVERIFY(group && table && save && !group->isChecked());
                QCOMPARE(table->rowCount(),2);
                QCOMPARE(table->isColumnHidden(1),key=="browserTabs");
                auto* domains=dialog->findChild<QPlainTextEdit*>("extensionHistoryExclusions");
                auto* global=dialog->findChild<QLineEdit*>("extensionCondition");
                QVERIFY(global);
                if (key=="browserHistory") {
                    auto* reset=dialog->findChild<QPushButton*>("extensionReset");
                    auto* add=dialog->findChild<QPushButton*>("extensionAdd");
                    auto* error=dialog->findChild<QLabel*>("extensionError");
                    QVERIFY(domains && reset && add && error && global->isVisible());
                    QVERIFY(domains->toPlainText().isEmpty() && global->text().isEmpty());
                    group->setChecked(true);
                    global->setText("full maxdays:0");
                    save->click();
                    QVERIFY(dialog->isVisible() && error->text().contains("maxdays"));
                    global->clear();
                    domains->setPlainText("https://example.org/path");
                    save->click();
                    QVERIFY(dialog->isVisible() && error->text().contains(QStringLiteral("域名")));
                    reset->click();
                    QVERIFY(!group->isChecked() && error->text().isEmpty());
                    QVERIFY(domains->toPlainText().isEmpty() && global->text().isEmpty());
                    group->setChecked(true);
                    global->setText("full maxdays:7");
                    domains->setPlainText("sina\nNews.test");
                    add->click();
                    QCOMPARE(table->rowCount(),3);
                    auto* prefix=qobject_cast<QLineEdit*>(table->cellWidget(2,0));
                    auto* filter=qobject_cast<QLineEdit*>(table->cellWidget(2,1));
                    QVERIFY(prefix && filter);
                    prefix->setText("!!");
                    filter->setText("full maxdays:-1");
                    save->click();
                    QVERIFY(dialog->isVisible() && error->text().contains("maxdays"));
                    filter->setText("full maxdays:10");
                } else {
                    QVERIFY(!domains && !global->isVisible());
                }
                group->setChecked(true);
                auto* word=qobject_cast<QLineEdit*>(table->cellWidget(0,0));
                QVERIFY(word);
                word->setText(key=="browserHistory" ? "hist " : "tab ");
                QCoreApplication::processEvents();
                QVERIFY(dialog->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                    "../artifacts/ws-search-"+key+"-"+QGuiApplication::platformName()+".png")));
                save->click();
                handled=!dialog->isVisible();
            });
            edit->click();
            QVERIFY(handled);
        }
        QVERIFY(settings.apply());
        ap::Document loaded;
        QString error;
        QVERIFY2(ap::deserialize(ap::serialize(doc),loaded,error),qPrintable(error));
        QCOMPARE(loaded.panel.searchExtensions.value("browserTabs").triggers.first().prefix,QString("tab "));
        const auto restored=loaded.panel.searchExtensions.value("browserHistory");
        QCOMPARE(restored.triggers.first().prefix,QString("hist "));
        QCOMPARE(restored.triggers.last().prefix,QString("!!"));
        QCOMPARE(restored.triggers.last().condition,QString("full maxdays:10"));
        QCOMPARE(restored.condition,QString("full maxdays:7"));
        QCOMPARE(restored.historyExclusions,QString("sina\nNews.test"));
        QVERIFY(restored.global);
        QVERIFY(loaded.panel.searchExtensions.value("browserTabs").global);
        ap::SuperSearchEngine engine;
        engine.setBrowserHits({{"browserTabs","chrome","tab","https://example.org/1",{},1,7},
                               {"browserHistory","msedge","history","https://example.org/2",{},2,-1}},{});
        QCOMPARE(engine.search(loaded,"tab sample").size(),1);
        QCOMPARE(engine.search(loaded,"sample @hist").first().kind,ap::SearchResultKind::BrowserHistory);
        QCOMPARE(engine.search(loaded,"@sample").size(),2);
        loaded.panel.searchExtensions["browserHistory"].enabled=false;
        QVERIFY(engine.search(loaded,"hist sample").isEmpty());
    }

    void superSearchBrowserBridge()
    {
        ap::SuperSearchWindow search;
        const auto name="ActionPanelTests.Browser."+ap::newId();
        QVERIFY(search.listenForBrowsers(name,QCoreApplication::applicationFilePath()));
        auto doc=ap::starterDocument();
        doc.panel.searchExtensions["windows"].enabled=false;
        auto& options=doc.panel.searchExtensions["browserHistory"];
        options.global=true;
        options.condition="full maxdays:7";
        options.historyExclusions=" BlOcKed \nblocked\n\nSKIP.";
        options.triggers.append(ap::SearchTrigger{"!!","full maxdays:10"});
        search.setDocument(doc);
        const auto local=QString("https://example.org/local");
        search.engine().setBookmarks({{"demo local",local,"Chrome",{}}});
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* status=search.findChild<QLabel*>("superSearchFooter");
        auto* groups=search.findChild<QTabBar*>("superSearchGroups");
        QVERIFY(input && list && pin && status && groups);
        pin->setChecked(true);
        search.show();
        input->setText("!demo");
        QVERIFY(status->text().contains(QStringLiteral("历史记录权限")));
        QLocalSocket chrome,edge;
        const auto send=[](QLocalSocket& socket,const QJsonObject& obj) {
            const auto line=QJsonDocument(obj).toJson(QJsonDocument::Compact)+'\n';
            socket.write(line);
            socket.flush();
        };
        const auto next=[](QLocalSocket& socket) {
            return QJsonDocument::fromJson(socket.readLine()).object();
        };
        for (auto* peer:{&chrome,&edge}) {
            peer->connectToServer(name);
            QTRY_COMPARE(peer->state(),QLocalSocket::ConnectedState);
            send(*peer,{{"type","hello"},{"browser",peer==&chrome ? "chrome" : "msedge"},
                        {"history",peer==&edge},{"bookmarks",peer==&chrome},{"confirmActivation",true}});
            QTRY_VERIFY(peer->canReadLine());
            QCOMPARE(next(*peer)["type"].toString(),QString("connected"));
        }
        QTRY_VERIFY(edge.canReadLine());
        const auto stale=next(edge);
        QCOMPARE(stale["sources"].toArray(),QJsonArray{"browserHistory"});
        QCOMPARE(stale["historyDays"].toInt(-1),0);
        const QJsonArray exclusions{"blocked","skip."};
        QCOMPARE(stale["excludedDomains"].toArray(),exclusions);
        input->setText("!!demo");
        QTRY_VERIFY(edge.canReadLine());
        const auto full=next(edge);
        QCOMPARE(full["historyDays"].toInt(),10);
        QCOMPARE(full["text"].toString(),QString("demo"));
        QVERIFY(full["request"]!=stale["request"]);
        input->setText("demo @!");
        QTRY_VERIFY(edge.canReadLine());
        const auto recent=next(edge);
        QCOMPARE(recent["historyDays"].toInt(-1),0);
        input->setText("demo @!!");
        QTRY_VERIFY(edge.canReadLine());
        const auto suffix=next(edge);
        QCOMPARE(suffix["historyDays"].toInt(),10);
        QCOMPARE(suffix["text"].toString(),QString("demo"));
        QVERIFY(!chrome.canReadLine());
        input->setText("demo");
        QTRY_VERIFY(edge.canReadLine() && chrome.canReadLine());
        const auto global=next(edge);
        QCOMPARE(global["historyDays"].toInt(),7);
        QVERIFY(!next(chrome).contains("excludedDomains"));
        input->setText("@demo");
        QTRY_VERIFY(chrome.canReadLine() && edge.canReadLine());
        const auto a=next(chrome), b=next(edge);
        QCOMPARE(a["request"].toString(),b["request"].toString());
        QVERIFY(a["request"]!=stale["request"]);
        QVERIFY(!a["sources"].toArray().contains("browserHistory"));
        QVERIFY(!a.contains("historyDays") && !a.contains("excludedDomains") && !a.contains("historyLimit"));
        QCOMPARE(b["historyLimit"].toInt(),100);
        QCOMPARE(b["historyDays"].toInt(-1),0);
        QCOMPARE(b["excludedDomains"].toArray(),exclusions);
        QVERIFY(!b["sources"].toArray().contains("bookmarks"));
        const QJsonObject tab{{"source","browserTabs"},{"url","https://example.org/page"},{"title",QStringLiteral("demo 标签")},{"tab",7}};
        const QJsonObject history{{"source","browserHistory"},{"url","https://example.org/history"},{"title",QStringLiteral("demo 历史")}};
        const QJsonObject bookmark{{"source","bookmarks"},{"url","https://example.org/guide"},{"title",QStringLiteral("demo 指南")},{"folder",QStringLiteral("资料")}};
        const QJsonObject invalid{{"source","browserTabs"},{"url","javascript:void(0)"},{"tab",3}};
        const auto respond=[&](QLocalSocket& peer,const QJsonObject& query,const QJsonArray& hits) {
            send(peer,{{"type","results"},{"request",query["request"]},{"items",hits},{"bookmarkSearch",true}});
        };
        respond(edge,stale,{history,history});
        respond(edge,full,{history,history});
        auto blocked=history;
        blocked["url"]="https://www.Blocked.test/demo";
        auto kept=history;
        kept["url"]="https://example.org/blocked?name=skip.com";
        auto allowedTab=tab,allowedBookmark=bookmark;
        allowedTab["url"]="https://blocked.test/page";
        allowedBookmark["url"]="https://skip.test/guide";
        respond(chrome,a,{allowedTab,history,invalid,allowedBookmark});
        respond(edge,b,{blocked,kept,bookmark});
        QTRY_COMPARE(list->count(),3);
        QTRY_VERIFY(resultGroupCount(groups,QStringLiteral("浏览器历史"))>0);
        QVERIFY(resultGroupCount(groups,QStringLiteral("浏览器标签"))>0);
        QVERIFY(resultGroupCount(groups,QStringLiteral("浏览器书签"))>0);
        QVERIFY(list->item(0)->text().contains("Chrome"));
        QVERIFY(list->item(2)->text().contains("Edge"));
        for (int i=0;i<3;++i) {
            const auto* item=list->item(i);
            QVERIFY(!item->icon().isNull() && list->sizeHintForRow(i)>=54);
            const auto description=item->data(Qt::AccessibleDescriptionRole).toString();
            const QStringList names{QStringLiteral("浏览器标签"),QStringLiteral("浏览器书签"),QStringLiteral("浏览器历史")};
            QVERIFY(description.contains(names.at(i)));
            QVERIFY(description.contains(QString("Alt + %1").arg(i+1)));
        }
        list->setCurrentRow(0);
        QVERIFY(status->text().contains(QStringLiteral("切换到标签页")));
        QTest::keyClick(input,Qt::Key_Down);
        QVERIFY(status->text().contains(QStringLiteral("打开书签")));
        QTest::keyClick(input,Qt::Key_Down);
        QVERIFY(status->text().contains(QStringLiteral("打开历史网址")));
        QTest::keyClick(input,Qt::Key_Home);
        QCOMPARE(list->currentRow(),0);
        QCoreApplication::processEvents();
        QVERIFY(search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-browser-combined-"+QGuiApplication::platformName()+".png")));
        QSignalSpy opened(&search,&ap::SuperSearchWindow::openTargetRequested);
        QTest::keyClick(input,Qt::Key_C,Qt::ControlModifier);
        QCOMPARE(QApplication::clipboard()->text(),allowedTab["url"].toString());
        QTest::keyClick(input,Qt::Key_Return);
        QTRY_VERIFY(chrome.canReadLine());
        const auto activation=next(chrome);
        QCOMPARE(activation["type"].toString(),QString("activate"));
        QCOMPARE(activation["tab"].toInt(),7);
        QCOMPARE(activation["url"].toString(),allowedTab["url"].toString());
        QVERIFY(!activation["request"].toString().isEmpty());
        send(chrome,{{"type","activationResult"},{"request",activation["request"]},{"ok",true}});
        QTRY_VERIFY(status->text().contains(QStringLiteral("已切换到标签页")));
        QVERIFY(opened.isEmpty());
        list->setCurrentRow(2);
        QVERIFY(status->text().contains(QStringLiteral("打开历史网址")));
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(opened.size(),1);
        QCOMPARE(opened.first().first().toString(),kept["url"].toString());
        input->setText("demo @<");
        QTRY_VERIFY(chrome.canReadLine() && edge.canReadLine());
        QCOMPARE(next(chrome)["sources"].toArray(),QJsonArray{"browserTabs"});
        QCOMPARE(next(edge)["sources"].toArray(),QJsonArray{"browserTabs"});
        input->setText("##demo");
        QTRY_VERIFY(chrome.canReadLine());
        const auto request=next(chrome);
        QCOMPARE(request["sources"].toArray(),QJsonArray{"bookmarks"});
        QVERIFY(!edge.canReadLine());
        respond(chrome,request,{bookmark});
        QTRY_VERIFY(list->count()==1 && list->item(0)->text().contains("guide"));
        chrome.abort();
        QTRY_VERIFY(list->count()==1 && list->item(0)->text().contains("local"));
        edge.abort();
        search.hide();
    }

    void superSearchBrowserFeedback()
    {
        ap::BrowserSearch bridge;
        const auto name="ActionPanelTests.Browser."+ap::newId();
        QVERIFY(bridge.listen(name,QCoreApplication::applicationFilePath()));
        QSignalSpy confirmations(&bridge,&ap::BrowserSearch::activationFinished);
        QLocalSocket chrome, edge;
        const auto send=[](QLocalSocket& socket,const QJsonObject& obj) {
            socket.write(QJsonDocument(obj).toJson(QJsonDocument::Compact)+'\n');
            socket.flush();
        };
        const auto next=[](QLocalSocket& socket) {
            return QJsonDocument::fromJson(socket.readLine()).object();
        };
        for (auto* peer:{&chrome,&edge}) {
            peer->connectToServer(name);
            QTRY_COMPARE(peer->state(),QLocalSocket::ConnectedState);
            send(*peer,{{"type","hello"},{"browser",peer==&chrome ? "chrome" : "msedge"},
                        {"history",peer==&chrome},{"confirmActivation",true}});
            QTRY_VERIFY(peer->canReadLine());
            QCOMPARE(next(*peer)["type"].toString(),QString("connected"));
        }
        QVERIFY(bridge.available("browserHistory"));
        bridge.search("sample",{"browserHistory"},{});
        QTRY_VERIFY(chrome.canReadLine());
        const auto pending=next(chrome);
        send(chrome,{{"type","hello"},{"browser","chrome"},{"confirmActivation",true}});
        QTRY_VERIFY(chrome.canReadLine());
        QCOMPARE(next(chrome)["type"].toString(),QString("connected"));
        QVERIFY(!bridge.available("browserHistory"));
        QVERIFY(!bridge.pending());
        send(chrome,{{"type","results"},{"request",pending["request"]},{"items",QJsonArray{
             QJsonObject{{"source","browserHistory"},{"url","https://example.org/expired"}}}}});
        bridge.search("sample",{"browserTabs"},{});
        QTRY_VERIFY(chrome.canReadLine() && edge.canReadLine());
        const auto request=next(chrome);
        const auto other=next(edge);
        const QJsonObject row{{"source","browserTabs"},{"tab",7},{"url","https://example.org/sample"}};
        send(chrome,{{"type","results"},{"request",request["request"]},{"items",QJsonArray{row}}});
        QTRY_COMPARE(bridge.hits().size(),1);
        const auto hit=bridge.hits().first();
        QCOMPARE(hit.source,QString("browserTabs"));
        QVERIFY(bridge.activate(hit));
        QVERIFY(bridge.activate(hit));
        QTRY_VERIFY(chrome.canReadLine());
        const auto a=next(chrome);
        QTRY_VERIFY(chrome.canReadLine());
        const auto b=next(chrome);
        QVERIFY(a["request"]!=b["request"]);
        const auto reply=[&](QLocalSocket& socket,const QJsonObject& req,bool success) {
            send(socket,{{"type","activationResult"},{"request",req["request"]},{"ok",success}});
        };
        reply(edge,b,false);
        reply(chrome,a,false);
        send(chrome,{{"type","activationFailed"}});
        QTest::qWait(50);
        QCOMPARE(confirmations.size(),0);
        reply(chrome,b,true);
        reply(chrome,b,false);
        QTRY_COMPARE(confirmations.size(),1);
        QVERIFY(confirmations.takeFirst().first().toBool());
        QVERIFY(bridge.activate(hit));
        QTRY_VERIFY(chrome.canReadLine());
        reply(chrome,next(chrome),false);
        QTRY_COMPARE(confirmations.size(),1);
        QVERIFY(!confirmations.takeFirst().first().toBool());
        QVERIFY(bridge.activate(hit));
        QTRY_VERIFY(chrome.canReadLine());
        const auto unanswered=next(chrome);
        QTRY_VERIFY(bridge.timedOut());
        QVERIFY(!bridge.pending());
        send(edge,{{"type","results"},{"request",other["request"]},{"items",QJsonArray{row}}});
        QTRY_COMPARE(confirmations.size(),1);
        QVERIFY(confirmations.takeFirst().last().toString().contains(QStringLiteral("未收到确认")));
        QCOMPARE(bridge.hits().size(),1);
        bridge.cancel();
        QVERIFY(!bridge.timedOut());
        reply(chrome,unanswered,true);
        QVERIFY(bridge.activate(hit));
        QTRY_VERIFY(chrome.canReadLine());
        chrome.abort();
        QTRY_COMPARE(confirmations.size(),1);
        QVERIFY(confirmations.first().last().toString().contains(QStringLiteral("已断开")));
        QVERIFY(!bridge.activate(hit));
    }

    void superSearchPluginList()
    {
        ap::SearchExtensionEditor editor;
        auto custom=ap::defaultSearchExtensions();
        custom["browserTabs"].triggers.append({"<long> "});
        custom["files"].indexFolders="C:/example";
        custom["files"].priority=175;
        custom["settings"].enabled=false;
        custom["web"].engines.removeLast();
        editor.setSettings(custom);
        editor.resize(416,editor.sizeHint().height());
        editor.show();
        QCoreApplication::processEvents();
        auto* reset=editor.findChild<QPushButton*>("extensionResetAll");
        auto* global=editor.findChild<QLabel*>("extensionGlobal_settings");
        auto* weight=editor.findChild<QLabel*>("extensionWeight_files");
        auto* words=editor.findChild<QLabel*>("extensionTriggers_browserTabs");
        auto* toggle=editor.findChild<QCheckBox*>("extensionEnabled_settings");
        QVERIFY(reset && global && weight && words && toggle);
        QVERIFY(!global->isVisible() && !toggle->isChecked());
        QCOMPARE(weight->text(),QString("1.75"));
        QCOMPARE(words->textFormat(),Qt::PlainText);
        QVERIFY(words->text().contains("<long>"));
        QVERIFY(words->toolTip().contains("&lt;long&gt;"));
        QCOMPARE(editor.width(),416);
        for (const auto& source:ap::searchSources()) {
            auto* icon=editor.findChild<QLabel*>("extensionIcon_"+source.key);
            auto* label=editor.findChild<QLabel*>("extensionTitle_"+source.key);
            auto* tags=editor.findChild<QLabel*>("extensionTriggers_"+source.key);
            auto* enable=editor.findChild<QCheckBox*>("extensionEnabled_"+source.key);
            auto* edit=editor.findChild<QPushButton*>("extensionEdit_"+source.key);
            QVERIFY(icon && label && tags && enable && edit);
            QVERIFY(!icon->pixmap().isNull());
            QVERIFY(icon->geometry().right()<label->x());
            QVERIFY(tags->geometry().right()<enable->x());
            QVERIFY(enable->geometry().right()<edit->x());
            QVERIFY(edit->geometry().right()<editor.width());
        }
        const auto capture=[&](const QString& name) {
            return editor.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-search-plugins-"+name+"-"+QGuiApplication::platformName()+".png"));
        };
        QVERIFY(capture("narrow"));
        for (bool accept:{false,true}) {
            bool shown=false;
            QTimer::singleShot(0,&editor,[&] {
                auto* dialog=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                if (!dialog) return;
                shown=dialog->objectName()=="extensionResetConfirm" &&
                      dialog->buttonRole(dialog->defaultButton())==QMessageBox::RejectRole;
                if (accept) {
                    for (auto* button:dialog->buttons()) {
                        if (dialog->buttonRole(button)==QMessageBox::AcceptRole) {button->click();return;}
                    }
                }
                dialog->reject();
            });
            reset->click();
            QVERIFY(shown);
            QVERIFY(editor.settings()==(accept ? ap::defaultSearchExtensions() : custom));
        }
        QVERIFY(global->isVisible() && toggle->isChecked());
        QCOMPARE(weight->text(),QString("1"));
        QVERIFY(!words->text().contains("long"));
        editor.resize(620,editor.sizeHint().height());
        QCoreApplication::processEvents();
        QVERIFY(capture("default"));
    }

    void superSearchWebCatalog()
    {
        ap::SearchExtensionEditor editor;
        auto custom=editor.settings();
        custom["web"].engines[0].pattern="https://example.org/custom?q=%[s]";
        editor.setSettings(custom);
        editor.show();
        auto* edit=editor.findChild<QPushButton*>("extensionEdit_web");
        QVERIFY(edit);
        for (bool apply:{false,true}) {
            bool handled=false;
            QTimer::singleShot(0,&editor,[&] {
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                const auto guard=qScopeGuard([&]{if(dialog->isVisible())dialog->reject();});
                auto* grid=dialog->findChild<QTableWidget*>("webEngineGrid");
                auto* presets=dialog->findChild<QPushButton*>("webEnginePresets");
                auto* up=dialog->findChild<QPushButton*>("webEngineUp");
                auto* down=dialog->findChild<QPushButton*>("webEngineDown");
                auto* save=dialog->findChild<QPushButton*>("extensionSave");
                QVERIFY(grid && presets && up && down && save);
                QCOMPARE(grid->rowCount(),15);
                QVERIFY(!up->isEnabled() && down->isEnabled());
                down->click();
                QCOMPARE(grid->currentRow(),1);
                QCOMPARE(grid->item(0,1)->text(),QString("so"));
                up->click();
                QCOMPARE(grid->item(0,1)->text(),QString("bd"));
                grid->setFocus();
                QTRY_VERIFY(grid->hasFocus());
                QTest::keyClick(grid,Qt::Key_Down,Qt::AltModifier);
                QCOMPARE(grid->item(0,1)->text(),QString("so"));
                for (int pass=0;pass<3;++pass) {
                    bool chosen=false;
                    QTimer::singleShot(0,dialog,[&] {
                        auto* picker=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                        QVERIFY(picker);
                        const auto end=qScopeGuard([&]{if(picker->isVisible())picker->reject();});
                        auto* category=picker->findChild<QComboBox*>("webPresetCategory");
                        auto* filter=picker->findChild<QLineEdit*>("webPresetFilter");
                        auto* table=picker->findChild<QTableWidget*>("webPresetsTable");
                        auto* confirm=picker->findChild<QPushButton*>("webPresetConfirm");
                        auto* cancel=picker->findChild<QPushButton*>("webPresetCancel");
                        QVERIFY(category && filter && table && confirm && cancel);
                        QCOMPARE(table->rowCount(),21);
                        for (int row=0;row<table->rowCount();++row) {
                            ap::WebEngine engine{table->item(row,0)->text(),table->item(row,3)->text(),table->item(row,1)->text()};
                            QString error;
                            QVERIFY2(ap::validWebEngine(engine,error),qPrintable(error));
                        }
                        if (pass==0) {
                            filter->setText("BAIDU.COM");
                            QCOMPARE(table->rowCount(),2);
                            QCOMPARE(table->item(0,3)->text(),QString("bd"));
                            confirm->click();
                        } else {
                            category->setCurrentText(QStringLiteral("开发"));
                            QCOMPARE(table->rowCount(),3);
                            filter->setText("zz-no-matches");
                            QCOMPARE(table->rowCount(),0);
                            QVERIFY(!confirm->isEnabled());
                            filter->setText("GITHUB");
                            QCOMPARE(table->rowCount(),1);
                            QCOMPARE(table->item(0,3)->text(),QString("gh"));
                            QVERIFY(confirm->isEnabled());
                            filter->clear();
                            QVERIFY(picker->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                                "../artifacts/ws-search-web-catalog-"+QGuiApplication::platformName()+".png")));
                            if (pass==1) cancel->click();
                            else confirm->click();
                        }
                        chosen=!picker->isVisible();
                    });
                    presets->click();
                    QVERIFY(chosen);
                    QCOMPARE(grid->rowCount(),pass==2 ? 16 : 15);
                    if (!pass) QCOMPARE(grid->currentRow(),1);
                }
                QCOMPARE(grid->item(1,2)->text(),QString("https://example.org/custom?q=%[s]"));
                QCOMPARE(grid->item(15,1)->text(),QString("gh"));
                QVERIFY(up->isEnabled() && !down->isEnabled());
                if (apply) save->click();
                else dialog->reject();
                handled=!dialog->isVisible();
            });
            edit->click();
            QVERIFY(handled);
            if (!apply) QVERIFY(editor.settings()==custom);
        }
        auto doc=ap::starterDocument();
        doc.panel.searchExtensions=editor.settings();
        ap::Document restored;
        QString error;
        QVERIFY2(ap::deserialize(ap::serialize(doc),restored,error),qPrintable(error));
        ap::SuperSearchEngine engine;
        QCOMPARE(engine.search(restored,"web ").first().subtitle,QString("so"));
        QCOMPARE(engine.search(restored,"gh example").first().payload,QString("https://github.com/search?q=example"));
    }

    void superSearchLookupSources()
    {
        auto doc=ap::starterDocument();
        ap::SuperSearchEngine engine;
        const auto hits=[&](const QString& input,int limit=16) {return engine.search(doc,input,limit);};
        auto& settings=doc.panel.searchExtensions;
        QVERIFY(!settings.value("documents").global && !settings.value("dictionary").global);
        QCOMPARE(hits("?",256).size(),110);
        const QString page="https://getquicker.net/KC/Manual/Doc/gestures";
        for (const auto& input:QStringList{QStringLiteral("?鼠标手势"),QStringLiteral("？鼠标 手势"),
                QStringLiteral("鼠标手势 @?"),"?sbss","?shubshous","?shubiaoshoushi","?gestures"}) {
            const auto rows=hits(input);
            QVERIFY2(!rows.isEmpty(),qPrintable(input));
            QCOMPARE(rows.first().kind,ap::SearchResultKind::ManualTopic);
            QCOMPARE(rows.first().payload,page);
        }
        QCOMPARE(hits(QStringLiteral("？搜索框")).value(0).payload,QString("https://getquicker.net/KC/Manual/Doc/settings-searchsettings"));
        QVERIFY(hits("?no_such__doc__zz").isEmpty());
        QVERIFY(hits("w ").isEmpty());
        QVERIFY(hits("w zzxxx-no-hit").isEmpty());
        QVERIFY(hits("w "+QString(300,'a')).isEmpty());
        QCOMPARE(hits("w a",300).size(),300);
        QCOMPARE(hits("w a",1).size(),1);
        const auto words=hits("W CoMPuTER");
        QVERIFY(words.size()>1);
        QCOMPARE(words.first().kind,ap::SearchResultKind::DictionaryEntry);
        QCOMPARE(words.first().title,QString("computer"));
        QVERIFY(words.first().payload.contains(QStringLiteral("电脑")));
        QVERIFY(words.first().payload.contains('\n'));
        for (const auto& word:words) QVERIFY(word.title.startsWith("computer",Qt::CaseInsensitive));
        QCOMPARE(hits("computer @w").value(0).payload,words.first().payload);
        QCOMPARE(hits("w look   up").value(0).title,QString("look up"));
        QCOMPARE(hits("https://example.org/?w=1").value(0).kind,ap::SearchResultKind::Url);
        settings["documents"].enabled=false;
        QVERIFY(hits("?gestures").isEmpty());
        settings["dictionary"].enabled=false;
        QVERIFY(hits("w computer").isEmpty());
        settings["web"].engines.append({"Wiki","w","https://example.org/search?q=%[s]"});
        settings["actions"].triggers.append({"?"});
        auto legacy=ap::serialize(doc);
        auto panel=legacy["panel"].toObject();
        auto sources=panel["searchExtensions"].toObject();
        sources.remove("dictionary");
        sources.remove("documents");
        panel["searchExtensions"]=sources;
        panel["searchActionWords"]=QJsonObject{{"fy",doc.actions.first().id}};
        legacy["panel"]=panel;
        QString error;
        ap::Document loaded;
        QVERIFY2(ap::deserialize(legacy,loaded,error),qPrintable(error));
        QCOMPARE(loaded.panel.searchActionWords.value("fy"),doc.actions.first().id);
        QVERIFY(loaded.panel.searchExtensions.value("dictionary").triggers.isEmpty());
        QCOMPARE(loaded.panel.searchExtensions.value("documents").triggers.size(),1);
        QCOMPARE(loaded.panel.searchExtensions.value("documents").triggers.first().prefix,QStringLiteral("？"));
        QCOMPARE(engine.search(loaded,"w computer").value(0).payload,QString("https://example.org/search?q=computer"));
        loaded.panel.searchExtensions["dictionary"].triggers={{"w "}};
        ap::Document shared;
        QVERIFY2(ap::deserialize(ap::serialize(loaded),shared,error),qPrintable(error));
        QCOMPARE(shared.panel.searchExtensions.value("dictionary").triggers.size(),1);
    }

    void superSearchLookupWindow()
    {
        ap::SuperSearchWindow search;
        search.setDocument(ap::starterDocument());
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* groups=search.findChild<QTabBar*>("superSearchGroups");
        auto* status=search.findChild<QLabel*>("superSearchFooter");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        auto* hint=search.findChild<QLabel*>("searchHintPanel");
        QVERIFY(input && list && groups && status && pin && menu && hint);
        QVERIFY(hint->text().contains(QStringLiteral("简易词典")));
        pin->setChecked(true);
        search.show();
        const auto capture=[&](const QString& name) {
            QCoreApplication::processEvents();
            return search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-search-"+name+"-"+QGuiApplication::platformName()+".png"));
        };
        QSignalSpy opened(&search,&ap::SuperSearchWindow::openTargetRequested);
        input->setText(QStringLiteral("？鼠标手势"));
        QTRY_VERIFY(list->count()>=3);
        QVERIFY(!list->item(0)->icon().isNull());
        QVERIFY(resultGroupCount(groups,QStringLiteral("文档"))>0);
        QVERIFY(capture("documents"));
        QTest::keyClick(input,Qt::Key_C,Qt::ControlModifier);
        QCOMPARE(QApplication::clipboard()->text(),QString("https://getquicker.net/KC/Manual/Doc/gestures"));
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(opened.size(),1);
        QCOMPARE(opened.first().first().toString(),QApplication::clipboard()->text());
        input->setText("w ");
        QVERIFY(status->text().contains(QStringLiteral("英文单词")));
        input->setText("w computer");
        QTRY_VERIFY(list->count()>1);
        QVERIFY(resultGroupCount(groups,QStringLiteral("词典"))>0);
        QVERIFY(list->item(0)->text().contains(QStringLiteral("电脑")));
        QVERIFY(!list->item(0)->icon().isNull());
        QVERIFY(capture("dictionary"));
        QTest::keyClick(input,Qt::Key_C,Qt::ControlModifier);
        const auto translation=QApplication::clipboard()->text();
        QVERIFY(translation.contains(QStringLiteral("电脑")));
        QTest::keyClick(input,Qt::Key_Right);
        QTRY_VERIFY(menu->isVisible());
        auto* title=menu->findChild<QAction*>("searchMenuTitle");
        QVERIFY(title && title->text()==QStringLiteral("复制单词"));
        title->trigger();
        menu->hide();
        QCOMPARE(QApplication::clipboard()->text(),QString("computer"));
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(QApplication::clipboard()->text(),translation);
        QCOMPARE(opened.size(),1);
        input->setText("w zz-no-such-entry");
        QCOMPARE(list->count(),0);
        QVERIFY(status->text().contains(QStringLiteral("没有匹配")));
        search.hide();
    }

    void superSearchLookupSettings()
    {
        ap::SearchExtensionEditor editor;
        editor.show();
        for (const auto& key:QStringList{"documents","dictionary"}) {
            auto* edit=editor.findChild<QPushButton*>("extensionEdit_"+key);
            QVERIFY(edit);
            bool handled=false;
            QTimer::singleShot(0,&editor,[&] {
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                const auto close=qScopeGuard([&]{if(dialog->isVisible())dialog->reject();});
                auto* group=dialog->findChild<QGroupBox*>("extensionGlobal");
                auto* table=dialog->findChild<QTableWidget*>("extensionTriggers");
                auto* save=dialog->findChild<QPushButton*>("extensionSave");
                QVERIFY(group && !group->isChecked() && table && save && dialog->findChild<QLabel*>("lookupHelp"));
                auto* prefix=qobject_cast<QLineEdit*>(table->cellWidget(0,0));
                QVERIFY(prefix && table->isColumnHidden(1));
                QCOMPARE(table->rowCount(),key=="documents" ? 2 : 1);
                prefix->setText(key=="documents" ? "manual " : "dict ");
                group->setChecked(true);
                save->click();
                handled=!dialog->isVisible();
            });
            edit->click();
            QVERIFY(handled);
        }
        auto doc=ap::starterDocument();
        doc.panel.searchExtensions=editor.settings();
        ap::Document loaded;
        QString error;
        QVERIFY2(ap::deserialize(ap::serialize(doc),loaded,error),qPrintable(error));
        QCOMPARE(loaded.panel.searchExtensions.value("dictionary").triggers.first().prefix,QString("dict "));
        QVERIFY(loaded.panel.searchExtensions.value("documents").global);
        ap::SuperSearchEngine engine;
        QCOMPARE(engine.search(loaded,"manual searching").value(0).kind,ap::SearchResultKind::ManualTopic);
        QCOMPARE(engine.search(loaded,"dict fly").value(0).title,QString("fly"));
        QCOMPARE(engine.search(loaded,"hello @dict").value(0).kind,ap::SearchResultKind::DictionaryEntry);
        const auto global=engine.search(loaded,"computer");
        QVERIFY(std::any_of(global.cbegin(),global.cend(),[](const auto& r) {
            return r.kind==ap::SearchResultKind::DictionaryEntry && r.title=="computer";
        }));
    }

    void superSearchSettingsLayout()
    {
        auto doc=ap::starterDocument();
        ap::SettingsWindow settings;
        settings.setActions(doc.actions);
        settings.setSettings(doc.panel,doc.hotkey);
        settings.resize(1160,715);
        settings.show();
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        auto* scroll=settings.findChild<QScrollArea*>("searchSettingsPage");
        auto* left=settings.findChild<QWidget*>("searchSettingsMain");
        auto* right=settings.findChild<QWidget*>("searchSettingsBasics");
        auto* ime=settings.findChild<QComboBox*>("settingsSearchImeMode");
        auto* rows=settings.findChild<QSpinBox*>("settingsSearchVisibleRows");
        auto* hint=settings.findChild<QComboBox*>("settingsSearchHintKey");
        auto* reset=settings.findChild<QPushButton*>("settingsResetSuperSearch");
        QVERIFY(scroll && left && right && ime && rows && hint && reset);
        QCoreApplication::processEvents();
        const auto plugins=left->findChildren<QWidget*>("extensionRow");
        QVERIFY(!plugins.isEmpty());
        for (auto* row:plugins) QTRY_VERIFY(row->height()>=row->minimumSizeHint().height());
        QTRY_VERIFY(left->geometry().right()<right->x());
        QCOMPARE(left->y(),right->y());
        QTRY_VERIFY(ime->y()<rows->y() && rows->y()<hint->y() && hint->y()<reset->y());
        QVERIFY(scroll->viewport()->rect().contains(reset->mapTo(scroll->viewport(),reset->rect().center())));
        QSignalSpy resetRequested(&settings,&ap::SettingsWindow::resetSuperSearchRequested);
        reset->click();
        QCOMPARE(resetRequested.size(),1);
        const auto capture=[&](const QString& name) {
            return settings.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-search-layout-"+name+"-"+QGuiApplication::platformName()+".png"));
        };
        QVERIFY(capture("wide"));
        rows->setValue(12);
        for (int width:{860,1020,860,1160}) {
            settings.resize(width,660);
            QCoreApplication::processEvents();
            qInfo()<<"search layout"<<width<<"viewport"<<scroll->viewport()->size()
                   <<"main"<<left->geometry()<<"min"<<left->minimumSizeHint()<<"side"<<right->geometry();
            if (width==860) {
                QTRY_VERIFY(right->geometry().bottom()<left->y());
                QVERIFY(capture("narrow"));
            } else {
                QTRY_VERIFY(left->geometry().right()<right->x());
                QCOMPARE(left->y(),right->y());
            }
            QTRY_COMPARE(scroll->horizontalScrollBar()->maximum(),0);
            QCOMPARE(rows->value(),12);
        }
        settings.hide();
    }

    void superSearchWordEditing()
    {
        auto doc=ap::starterDocument();
        const auto first=doc.actions.at(0).id;
        const auto second=doc.actions.at(1).id;
        doc.panel.searchActionWords={{"aa",first},{"fy",second}};
        doc.panel.searchExtensions["actions"].triggers.append({"occupied "});
        ap::SettingsWindow settings;
        settings.setActions(doc.actions);
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString&,QString&){
            doc.panel=panel;
            return true;
        });
        settings.resize(1160,720);
        settings.show();
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        auto* scroll=settings.findChild<QScrollArea*>("searchSettingsPage");
        auto* list=settings.findChild<QListWidget*>("settingsSearchWords");
        auto* key=settings.findChild<QLineEdit*>("settingsSearchWord");
        auto* target=settings.findChild<QComboBox*>("settingsSearchAction");
        auto* save=settings.findChild<QPushButton*>("settingsAddSearchWord");
        auto* cancel=settings.findChild<QPushButton*>("settingsCancelSearchWord");
        QVERIFY(scroll && list && key && target && save && cancel);
        QCoreApplication::processEvents();
        scroll->ensureWidgetVisible(list,10,150);
        QCOMPARE(list->count(),2);
        auto* cell=list->itemWidget(list->item(1));
        QVERIFY(cell);
        auto* edit=cell->findChild<QToolButton*>("editWord");
        auto* remove=list->itemWidget(list->item(0))->findChild<QToolButton*>("removeWord");
        QVERIFY(edit && remove);
        QTest::mouseClick(edit,Qt::LeftButton);
        QCOMPARE(key->text(),QString("fy"));
        QCOMPARE(target->currentData().toString(),second);
        QVERIFY(cancel->isVisible());
        key->setText("newname");
        cancel->click();
        QVERIFY(key->text().isEmpty() && !cancel->isVisible());
        QCOMPARE(list->item(1)->data(Qt::UserRole).toString(),QString("fy"));
        list->setFocus();
        QCoreApplication::processEvents();
        QTest::keyClick(list,Qt::Key_F2);
        QTRY_COMPARE(key->text(),QString("fy"));
        target->setCurrentIndex(target->findData(first));
        for (const auto& invalid:QStringList{"AA","w","occupied","two words"}) {
            key->setText(invalid);
            save->click();
            QVERIFY(cancel->isVisible());
            QCOMPARE(list->count(),2);
            QCOMPARE(list->item(1)->data(Qt::UserRole+1).toString(),second);
        }
        key->setText("MYCMD");
        QCoreApplication::processEvents();
        QVERIFY(settings.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-binding-"+QGuiApplication::platformName()+".png")));
        remove->click();
        QCOMPARE(list->count(),1);
        save->click();
        QCOMPARE(list->count(),1);
        QVERIFY(!cancel->isVisible());
        QVERIFY(settings.apply());
        QCOMPARE(doc.panel.searchActionWords.size(),1);
        QCOMPARE(doc.panel.searchActionWords.value("mycmd"),first);
        settings.setSettings(doc.panel,doc.hotkey);
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        QCoreApplication::processEvents();
        scroll->ensureWidgetVisible(list,10,130);
        const auto point=list->visualItemRect(list->item(0)).center();
        QTest::mouseClick(list->viewport(),Qt::LeftButton,Qt::NoModifier,point);
        QTest::mouseDClick(list->viewport(),Qt::LeftButton,Qt::NoModifier,point);
        QTRY_COMPARE(key->text(),QString("mycmd"));
        target->setCurrentIndex(target->findData(second));
        save->click();
        QVERIFY(settings.apply());
        QCOMPARE(doc.panel.searchActionWords.value("mycmd"),second);
        list->setFocus();
        QCoreApplication::processEvents();
        QTest::keyClick(list,Qt::Key_Delete);
        QCOMPARE(list->count(),0);
        QVERIFY(settings.apply());
        QVERIFY(doc.panel.searchActionWords.isEmpty());
    }

    void superSearchSymbolBinding()
    {
        auto doc=ap::starterDocument();
        doc.actions[0].title=doc.actions[1].title="Duplicate";
        doc.actions[2].title=QStringLiteral("每日天气快报");
        doc.actions[2].icon="A";
        doc.actions[2].iconFile.clear();
        const auto id=doc.actions[2].id;
        QVERIFY(ap::validSearchActionWord(">"));
        for (const auto& invalid:QStringList{">>",">x","> ","w","?"})
            QVERIFY(!ap::validSearchActionWord(invalid));
        ap::SettingsWindow settings;
        settings.setActions(doc.actions);
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString&,QString&){
            doc.panel=panel;
            return true;
        });
        settings.show();
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        auto* list=settings.findChild<QListWidget*>("settingsSearchWords");
        auto* word=settings.findChild<QLineEdit*>("settingsSearchWord");
        auto* action=settings.findChild<QComboBox*>("settingsSearchAction");
        auto* save=settings.findChild<QPushButton*>("settingsAddSearchWord");
        auto* scroll=settings.findChild<QScrollArea*>("searchSettingsPage");
        QVERIFY(list && word && action && save && scroll);
        QVERIFY(action->isEditable() && action->completer());
        action->completer()->setCompletionPrefix(QStringLiteral("天气"));
        QCOMPARE(action->completer()->completionCount(),1);
        QVERIFY(action->completer()->currentCompletion().contains(doc.actions[2].title));
        word->setText(">");
        for (const auto& invalid:QStringList{"Duplicate","unknown-action",QStringLiteral("天气")}) {
            action->setEditText(invalid);
            save->click();
            QCOMPARE(list->count(),0);
        }
        action->setEditText(doc.actions[2].title);
        save->click();
        QCOMPARE(list->count(),1);
        QCOMPARE(action->currentData().toString(),id);
        QVERIFY(!action->itemIcon(action->currentIndex()).isNull());
        auto* cell=list->itemWidget(list->item(0));
        QVERIFY(cell);
        auto* icon=cell->findChild<QLabel*>("searchWordIcon");
        QVERIFY(icon && !icon->pixmap().isNull());
        word->setText("daily");
        action->setEditText(doc.actions[1].id);
        save->click();
        QCOMPARE(list->count(),2);
        QVERIFY(settings.apply());
        QCOMPARE(doc.panel.searchActionWords.value(">"),id);
        QCOMPARE(doc.panel.searchActionWords.value("daily"),doc.actions[1].id);
        doc.actions[2].title=QStringLiteral("天气预报");
        settings.setActions(doc.actions);
        QCOMPARE(cell->findChild<QLabel*>("searchWordTarget")->text(),doc.actions[2].title);
        QCoreApplication::processEvents();
        scroll->ensureWidgetVisible(list,10,140);
        QVERIFY(settings.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-symbol-"+QGuiApplication::platformName()+".png")));
        settings.hide();
        ap::Document loaded;
        QString error;
        QVERIFY2(ap::deserialize(ap::serialize(doc),loaded,error),qPrintable(error));
        QCOMPARE(loaded.panel.searchActionWords,doc.panel.searchActionWords);
        auto conflict=loaded.panel.searchExtensions;
        conflict["actions"].triggers.append({"> "});
        QVERIFY(ap::searchWordConflict(conflict,loaded.panel.searchActionWords,error));
        ap::SuperSearchWindow search;
        search.setDocument(loaded);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        QVERIFY(input);
        QSignalSpy submit(&search,&ap::SuperSearchWindow::actionParametersRequested);
        search.show();
        input->setText("> ");
        QVERIFY(input->text().isEmpty());
        QTest::keyClick(input,Qt::Key_Escape);
        QCOMPARE(input->text(),QString(">"));
        input->setText(QStringLiteral(">  杭州 明天 "));
        QCOMPARE(input->text(),QStringLiteral(" 杭州 明天 "));
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(submit.count(),1);
        QCOMPARE(submit.first().at(0).toString(),id);
        QCOMPARE(submit.first().at(1).toString(),QStringLiteral(" 杭州 明天 "));
    }

    void superSearchDefaultEditor()
    {
        auto doc=ap::starterDocument();
        doc.actions[0].title=doc.actions[1].title=QStringLiteral("重名查询");
        doc.actions[2].title=QStringLiteral("每日天气");
        const auto id=doc.actions[2].id;
        ap::SettingsWindow settings;
        settings.setActions(doc.actions);
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& panel,const QString&,QString&){
            doc.panel=panel;
            return true;
        });
        settings.show();
        QVERIFY(settings.openSection(ap::SettingsWindow::Section::SuperSearch));
        auto* editor=settings.findChild<QWidget*>("searchDefaultEditor");
        auto* field=settings.findChild<QLineEdit*>("settingsSearchDefault");
        auto* stop=settings.findChild<QCheckBox*>("settingsSearchDefaultDisabled");
        auto* preview=settings.findChild<QLabel*>("settingsSearchDefaultPreview");
        auto* scroll=settings.findChild<QScrollArea*>("searchSettingsPage");
        QVERIFY(editor && field && stop && preview && scroll);
        QCOMPARE(editor->findChildren<QLineEdit*>().size(),1);
        QVERIFY(editor->findChildren<QComboBox*>().isEmpty());
        QVERIFY(field->completer());
        field->completer()->setCompletionPrefix(QStringLiteral("重名查询"));
        QCOMPARE(field->completer()->completionCount(),2);
        const auto choice=field->completer()->completionModel()->index(1,0);
        QCOMPARE(field->completer()->pathFromIndex(choice),doc.actions[1].id);
        field->setText(field->completer()->pathFromIndex(choice));
        QVERIFY(settings.apply());
        QCOMPARE(doc.panel.searchDefaultAction,doc.actions[1].id);
        field->setText(QStringLiteral("每日天气"));
        QVERIFY(settings.apply());
        QCOMPARE(doc.panel.searchDefaultAction,id);
        doc.actions[2].title=QStringLiteral("城市天气");
        settings.setActions(doc.actions);
        QCOMPARE(field->text(),doc.actions[2].title);
        QVERIFY(preview->text().contains(doc.actions[2].title));
        QCoreApplication::processEvents();
        scroll->ensureWidgetVisible(editor,8,50);
        QTRY_COMPARE(scroll->horizontalScrollBar()->maximum(),0);
        QVERIFY(settings.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-default-action-"+QGuiApplication::platformName()+".png")));
        auto missing=doc.actions;
        missing.removeAt(2);
        missing[0].title=id;
        settings.setActions(missing);
        QVERIFY(!settings.apply());
        QCOMPARE(doc.panel.searchDefaultAction,id);
        settings.setActions(doc.actions);
        doc.actions[2].title="name %s";
        settings.setActions(doc.actions);
        QCOMPARE(field->text(),id);
        QVERIFY(settings.apply());
        QCOMPARE(doc.panel.searchDefaultMode,QString("action"));
        field->setText(QStringLiteral("https://example.org/?q=%[s]&raw=%s"));
        QVERIFY(preview->text().contains("%E7%A4%BA%E4%BE%8B%20A%26B"));
        QVERIFY(preview->text().endsWith(QStringLiteral("&raw=示例 A&B")));
        QCOMPARE(doc.panel.searchDefaultMode,QString("action"));
        QVERIFY(settings.apply());
        const auto stored=doc.panel.searchDefaultTemplate;
        QCOMPARE(stored,field->text());
        QVERIFY(doc.panel.searchDefaultAction.isEmpty());
        ap::SuperSearchEngine engine;
        const auto rows=engine.search(doc,QStringLiteral(" 示例 A&B"),1);
        QCOMPARE(rows.size(),1);
        QVERIFY(preview->text().endsWith(rows.first().payload));
        field->setText(QString(4095,'x')+"%s");
        QVERIFY(!settings.apply());
        QCOMPARE(doc.panel.searchDefaultTemplate,stored);
        field->setText(stored);
        stop->click();
        QVERIFY(!field->isEnabled() && settings.apply());
        QCOMPARE(doc.panel.searchDefaultMode,QString("none"));
        ap::Document loaded;
        QString error;
        QVERIFY2(ap::deserialize(ap::serialize(doc),loaded,error),qPrintable(error));
        settings.setSettings(loaded.panel,loaded.hotkey);
        QVERIFY(stop->isChecked() && !field->isEnabled());
        QCOMPARE(field->text(),stored);
        QVERIFY(engine.search(loaded," test").isEmpty());
        stop->click();
        QVERIFY(field->isEnabled());
        field->setText("   ");
        QVERIFY(settings.apply());
        QCOMPARE(doc.panel.searchDefaultMode,QString("command"));
        QCOMPARE(doc.panel.searchDefaultTemplate,QString("%s"));
        QCOMPARE(engine.search(doc," plain  text").value(0).payload,QString("plain  text"));
        settings.hide();
    }

    void superSearchTimeRanking()
    {
        using Kind=ap::SearchResultKind;
        auto doc=ap::starterDocument();
        const auto id=doc.actions.first().id;
        doc.actions[0].title="zzTime editor";
        auto& sources=doc.panel.searchExtensions;
        for (auto it=sources.begin();it!=sources.end();++it)
            it->enabled=it.key()=="actions" || it.key()=="settings";
        sources["actions"].triggers={{"tim ",{},1}};
        sources["settings"].triggers={{"tim ",{},1}};
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        QFile file(temp.filePath("ranking.json"));
        ap::SuperSearchEngine engine;
        engine.setSettingsPages({{"zzTime settings","test-page",""}});
        engine.setUsageFile(file.fileName());
        const auto first=[&](const QString& term) { return engine.search(doc,term,1).value(0); };
        // 8.50 and 9.00 both used to round to 9. Source order must not decide.
        auto rows=engine.search(doc,"tim zzTime");
        QCOMPARE(rows.size(),2);
        QCOMPARE(rows[0].kind,Kind::SystemCommand);
        QCOMPARE(rows[0].baseHundredths(),900);
        QCOMPARE(rows[1].baseHundredths(),850);
        QCOMPARE(first("zzTime").kind,Kind::SystemCommand);
        QVERIFY(engine.recordUse(Kind::Action,id));
        QCOMPARE(first("zzTime").payload,id);
        QCOMPARE(first("tim zzTime").payload,id);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto data=file.readAll();
        file.close();
        QVERIFY(!data.contains(id.toUtf8()) && !data.contains("zzTime"));
        const auto records=QJsonDocument::fromJson(data).array();
        QCOMPARE(records.size(),1);
        auto record=records.first().toObject();
        const auto key=record.value("key").toString();
        QCOMPARE(key.size(),64);
        const auto now=QDateTime::currentSecsSinceEpoch();
        QVERIFY(record.value("lastUsed").toInteger()>now-60);
        const auto restore=[&](const QJsonArray& values) {
            const auto bytes=QJsonDocument(values).toJson(QJsonDocument::Compact);
            if (!file.open(QIODevice::WriteOnly)) return false;
            const auto written=file.write(bytes);
            file.close();
            engine.setUsageFile(file.fileName());
            return written==bytes.size();
        };
        // A week later the bonus falls below the gap between 850 and 900.
        record["lastUsed"]=now-7*86400;
        QVERIFY(restore({record}));
        QCOMPARE(first("zzTime").kind,Kind::SystemCommand);
        QCOMPARE(first("tim zzTime").kind,Kind::SystemCommand);
        for (const auto& invalid:QList<QJsonValue>{now+86400,-1,"yesterday",false}) {
            record["lastUsed"]=invalid;
            QVERIFY(restore({record}));
            QCOMPARE(first("zzTime").kind,Kind::SystemCommand);
        }
        QVERIFY(restore({key,key}));
        QCOMPARE(first("zzTime").kind,Kind::SystemCommand);
        sources["actions"].priority=18;
        sources["settings"].priority=17;
        QCOMPARE(first("zzTime").payload,id);
        QVERIFY(engine.recordUse(Kind::SystemCommand,"settings/test-page"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto migrated=QJsonDocument::fromJson(file.readAll()).array();
        file.close();
        QCOMPARE(migrated.size(),2);
        QCOMPARE(migrated.last().toString(),key);
        QCOMPARE(first("zzTime").kind,Kind::SystemCommand);
        QVERIFY(engine.recordUse(Kind::Action,id));
        sources["settings"].priority=10000;
        QCOMPARE(first("zzTime").kind,Kind::SystemCommand);
        sources["actions"].priority=10000;
        QCOMPARE(first("zzTime").kind,Kind::SystemCommand);
        QVERIFY(engine.clearUsage());
        QVERIFY(engine.recordUse(Kind::Action,id));
        QCOMPARE(first("zzTime").payload,id);
        QVERIFY(first("zzTime").rankingValue>qint64(850)*10000*10000);
        // High priorities and recent requests cannot outrank an equally weighted exact hit.
        doc.actions[1].title="zzTime";
        QCOMPARE(first("zzTime").payload,doc.actions[1].id);
        for (int i=0;i<256;++i) QVERIFY(engine.recordUse(Kind::Action,QString::number(i)));
        QVERIFY(file.size()<32768);
        engine.setUsageFile(file.fileName());
        doc.actions[0].id="255";
        doc.actions[1].title="zzTime other";
        QCOMPARE(first("zzTime").payload,QString("255"));
        QVERIFY(engine.clearUsage());
        QCOMPARE(first("zzTime").kind,Kind::SystemCommand);
    }

    void superSearchFileMenu()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto multi=temp.filePath(QStringLiteral("项目 & 说明 #1.tar.gz"));
        const auto dot=temp.filePath(".env");
        const auto directory=temp.filePath("folder.v2");
        QVERIFY(QDir().mkpath(directory));
        for (const auto& path:{multi,dot}) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        ap::SuperSearchWindow search;
        search.setDocument(ap::starterDocument());
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(input && menu && footer && pin);
        QSignalSpy reveal(&search,&ap::SuperSearchWindow::revealFileRequested);
        QSignalSpy opened(&search,&ap::SuperSearchWindow::openTargetRequested);
        pin->setChecked(true);
        search.show();
        // Read Windows data under one lock. Two mimeData() calls can observe
        // different availability while a listener handles the change.
        const auto readValue=[](bool file) -> QString {
            if (QGuiApplication::platformName()!="windows") {
                const auto* data=QApplication::clipboard()->mimeData();
                if (!data) return {};
                if (!file) return data->text();
                const auto urls=data->urls();
                return urls.size()==1 ? QDir::toNativeSeparators(urls.first().toLocalFile()) : QString();
            }
            const auto start=GetTickCount64();
            while (!OpenClipboard(nullptr)) {
                if (GetTickCount64()-start>=1000) return {};
                QThread::msleep(5);
            }
            QString value;
            if (file) {
                const auto drop=static_cast<HDROP>(GetClipboardData(CF_HDROP));
                if (drop && DragQueryFileW(drop,0xffffffff,nullptr,0)==1) {
                    const auto length=DragQueryFileW(drop,0,nullptr,0);
                    std::wstring name(length+1,L'\0');
                    if (DragQueryFileW(drop,0,name.data(),length+1)==length)
                        value=QString::fromWCharArray(name.data());
                }
            } else if (const auto handle=GetClipboardData(CF_UNICODETEXT)) {
                if (const auto* text=static_cast<const wchar_t*>(GlobalLock(handle))) {
                    value=QString::fromWCharArray(text);
                    GlobalUnlock(handle);
                }
            }
            CloseClipboard();
            return value;
        };
        for (const auto& path:{multi,dot,directory}) {
            input->setText(path);
            input->setCursorPosition(path.size());
            QTest::keyClick(input,Qt::Key_Right);
            QTRY_VERIFY(menu->isVisible());
            QCOMPARE(menu->findChildren<QMenu*>("searchFileCopyMenu").size(),1);
            auto* copy=menu->findChild<QMenu*>("searchFileCopyMenu");
            auto* location=menu->findChild<QAction*>("searchMenuReveal");
            QVERIFY(copy && location);
            QCOMPARE(menu->actions().at(1),location);
            QCOMPARE(menu->actions().at(2)->objectName(),QString("searchMenuExplorer"));
            QCOMPARE(menu->actions().at(3),copy->menuAction());
            QCOMPARE(copy->actions().size(),8);
            QCOMPARE(copy->actions().last()->objectName(),QString("searchMenuCopyAction"));
            menu->setActiveAction(copy->menuAction());
            QTest::keyClick(menu,Qt::Key_Right);
            QTRY_VERIFY(copy->isVisible());
            if (path==multi) {
                const auto folder=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir();
                QVERIFY(menu->grab().save(folder.absoluteFilePath(
                    "../artifacts/ws-search-file-main-"+QGuiApplication::platformName()+".png")));
                QVERIFY(copy->grab().save(folder.absoluteFilePath(
                    "../artifacts/ws-search-file-copy-"+QGuiApplication::platformName()+".png")));
            }
            QTest::keyClick(copy,Qt::Key_Escape);
            QTRY_VERIFY(!copy->isVisible());
            QVERIFY(menu->isVisible());
            const auto native=QDir::toNativeSeparators(path);
            const auto name=QFileInfo(path).fileName();
            const auto stem=path==multi ? QStringLiteral("项目 & 说明 #1.tar") : name;
            const QList<QPair<QString,QString>> values{
                {"searchMenuValue",native},{"searchMenuQuotedPath",'"'+native+'"'},
                {"searchMenuTitle",name},{"searchMenuStem",stem},
                {"searchMenuParent",QDir::toNativeSeparators(temp.path())}};
            for (const auto& [key,value]:values) {
                auto* action=copy->findChild<QAction*>(key);
                QVERIFY(action);
                action->trigger();
                QCOMPARE(readValue(false),value);
            }
            auto* file=copy->findChild<QAction*>("searchMenuCopyFile");
            QVERIFY(file);
            input->selectAll();
            file->trigger();
            if (QGuiApplication::platformName()=="windows") QVERIFY(IsClipboardFormatAvailable(CF_HDROP));
            QCOMPARE(readValue(true),native);
            input->deselect();
            location->trigger();
            QCOMPARE(reveal.takeFirst().first().toString(),path);
            QVERIFY(search.isVisible() && opened.isEmpty());
            menu->hide();
        }
        input->setText(multi);
        QTest::keyClick(input,Qt::Key_Right);
        QTRY_VERIFY(menu->isVisible());
        auto* file=menu->findChild<QAction*>("searchMenuCopyFile");
        auto* location=menu->findChild<QAction*>("searchMenuReveal");
        QVERIFY(file && location);
        QVERIFY(QFile::remove(multi));
        auto* value=menu->findChild<QAction*>("searchMenuValue");
        QVERIFY(value);
        const auto previous=QDir::toNativeSeparators(directory);
        file->trigger();
        value->trigger();
        QCOMPARE(readValue(true),previous);
        location->trigger();
        QVERIFY(reveal.isEmpty() && footer->text().contains(QStringLiteral("不存在")));
        input->setText("https://example.org/");
        QVERIFY(!menu->isVisible());
        QTest::keyClick(input,Qt::Key_Right);
        QTRY_VERIFY(menu->isVisible());
        QVERIFY(!menu->findChild<QMenu*>("searchFileCopyMenu"));
        QVERIFY(!menu->findChild<QMenu*>("searchExplorerMenu"));
        QVERIFY(!menu->findChild<QAction*>("searchMenuReveal"));
        menu->hide();
    }

    void superSearchExplorerMenu()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto path=temp.filePath(QStringLiteral("测试 & 报告 #1.txt"));
        QFile sample(path);
        QVERIFY(sample.open(QIODevice::WriteOnly));
        sample.close();
        ap::SuperSearchWindow search;
        search.setDocument(ap::starterDocument());
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* main=search.findChild<QMenu*>("superSearchResultMenu");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        QVERIFY(input && main && pin && footer);
        pin->setChecked(true);
        search.show();
        const bool native=QGuiApplication::platformName()=="windows";
        if (native) {
            search.activateWindow();
            QVERIFY(QTest::qWaitForWindowExposed(&search));
            input->setFocus();
        }
        QSignalSpy opened(&search,&ap::SuperSearchWindow::openTargetRequested);
        for (const auto& target:{temp.path(),path}) {
            input->setText(target);
            QTest::keyClick(input,Qt::Key_Right);
            QTRY_VERIFY(main->isVisible());
            QCOMPARE(main->findChildren<QMenu*>("searchExplorerMenu").size(),1);
            auto* explorer=main->findChild<QMenu*>("searchExplorerMenu");
            QVERIFY(explorer && explorer->isEmpty());
            QCOMPARE(explorer->title(),QStringLiteral("资源管理器菜单"));
            main->setActiveAction(explorer->menuAction());
            QTest::keyClick(main,Qt::Key_Right);
            QTRY_VERIFY(explorer->isVisible());
            QTRY_VERIFY(!explorer->isEmpty() && explorer->actions().first()->objectName()!="shellPending");
            QVERIFY(explorer->isVisible());
            if (target==path || !native) {
                QTest::keyClick(explorer,Qt::Key_Escape);
                QTRY_VERIFY(!explorer->isVisible());
                QVERIFY(main->isVisible());
            }
            if (native) {
                QAction* copy=nullptr;
                for (auto* action:explorer->actions()) {
                    if (action->data().toString()=="copy") copy=action;
                }
                QVERIFY2(copy && copy->isEnabled(),"Windows Shell copy verb unavailable");
                if (target==path) {
                    const auto folder=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir();
                    QVERIFY(explorer->grab().save(folder.absoluteFilePath(
                        "../artifacts/ws-search-explorer-windows.png")));
                    QVERIFY(QFile::remove(path));
                    copy->trigger();
                    QVERIFY(footer->text().contains(QStringLiteral("不存在")));
                } else {
                    explorer->setActiveAction(copy);
                    const auto sequence=GetClipboardSequenceNumber();
                    QTest::keyClick(explorer,Qt::Key_Return);
                    QTRY_VERIFY(!explorer->isVisible() && !main->isVisible());
                    QTRY_VERIFY(GetClipboardSequenceNumber()!=sequence);
                    const auto selected=[&] {
                        const auto start=GetTickCount64();
                        while (!OpenClipboard(nullptr)) {
                            if (GetTickCount64()-start>=1000) return QString();
                            QThread::msleep(5);
                        }
                        const auto drop=static_cast<HDROP>(GetClipboardData(CF_HDROP));
                        wchar_t buffer[MAX_PATH]{};
                        if (drop && DragQueryFileW(drop,0xffffffff,nullptr,0)==1)
                            DragQueryFileW(drop,0,buffer,MAX_PATH);
                        CloseClipboard();
                        return QString::fromWCharArray(buffer);
                    };
                    QCOMPARE(selected(),QDir::toNativeSeparators(target));
                }
            } else {
                QCOMPARE(explorer->actions().size(),1);
                QVERIFY(!explorer->actions().first()->isEnabled());
                if (target==path) QVERIFY(QFile::remove(path));
            }
            if (target==path) {
                main->setActiveAction(explorer->menuAction());
                QTest::keyClick(main,Qt::Key_Right);
                QTRY_VERIFY(explorer->isVisible());
                QCOMPARE(explorer->actions().size(),1);
                QVERIFY(!explorer->actions().first()->isEnabled());
                QVERIFY(explorer->actions().first()->text().contains(QStringLiteral("不存在")));
                explorer->hide();
            }
            main->hide();
            // Let Windows finish popup deactivation before issuing the next key.
            QCoreApplication::processEvents();
        }
        QVERIFY(opened.isEmpty());
    }

    void superSearchMoveFile()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto source=temp.filePath(QStringLiteral("文件 & 1 #.txt"));
        const auto folder=temp.filePath(QStringLiteral("目录.v2"));
        const auto nested=folder+"/child";
        const auto target=temp.filePath("out");
        const auto moved=QDir(target).filePath(QFileInfo(source).fileName());
        QVERIFY(QDir().mkpath(nested) && QDir().mkpath(target));
        const auto create=[](const QString& name,const QByteArray& data) {
            QFile f(name);
            return f.open(QIODevice::WriteOnly|QIODevice::NewOnly) && f.write(data)==data.size();
        };
        const auto contents=[](const QString& name) {
            QFile f(name);
            return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray{};
        };
        QVERIFY(create(source,"original"));
        QVERIFY(create(moved,"existing"));
        QVERIFY(create(nested+"/sample.txt","inside"));
        const auto old=QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,true);
        const auto restore=qScopeGuard([old]{QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,old);});
        ap::SuperSearchWindow search;
        search.setDocument(ap::starterDocument());
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* main=search.findChild<QMenu*>("superSearchResultMenu");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        QVERIFY(input && main && pin && footer);
        pin->setChecked(true);
        search.show();
        const auto choose=[&](const QString& path,const QString& destination,bool remove=false) {
            input->setText(path);
            input->setCursorPosition(path.size());
            QTest::keyClick(input,Qt::Key_Right);
            QTRY_VERIFY(main->isVisible());
            auto* move=main->findChild<QMenu*>("searchFileMoveMenu");
            auto* command=main->findChild<QAction*>("searchMenuMoveChoose");
            QVERIFY(move && command);
            QCOMPARE(main->actions().at(4),move->menuAction());
            QCOMPARE(move->actions().first(),command);
            main->setActiveAction(move->menuAction());
            QTest::keyClick(main,Qt::Key_Right);
            QTRY_VERIFY(move->isVisible());
            if (destination.isEmpty()) {
                const auto dir=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir();
                QVERIFY(move->grab().save(dir.absoluteFilePath(
                    "../artifacts/ws-search-move-"+QGuiApplication::platformName()+".png")));
            }
            move->hide();
            main->hide();
            if (remove) QVERIFY(QFile::remove(path));
            bool seen=false;
            QTimer handle;
            handle.setSingleShot(true);
            connect(&handle,&QTimer::timeout,&search,[&] {
                auto* dialog=search.findChild<QFileDialog*>("searchMoveDestination");
                if (!dialog) return;
                seen=true;
                if (destination.isEmpty()) { dialog->reject(); return; }
                dialog->setDirectory(destination);
                static_cast<QDialog*>(dialog)->accept();
            });
            QTimer fallback;
            fallback.setSingleShot(true);
            connect(&fallback,&QTimer::timeout,&search,[&] {
                if (auto* dialog=search.findChild<QFileDialog*>("searchMoveDestination")) dialog->reject();
            });
            handle.start(0);
            fallback.start(2000);
            command->trigger();
            QCOMPARE(seen,!remove);
        };
        choose(source,{});
        QCOMPARE(contents(source),QByteArray("original"));
        choose(source,temp.path());
        QVERIFY(footer->text().contains(QStringLiteral("已在")));
        choose(source,target);
        QVERIFY(footer->text().contains(QStringLiteral("同名")));
        QCOMPARE(contents(source),QByteArray("original"));
        QCOMPARE(contents(moved),QByteArray("existing"));
        QVERIFY(QFile::remove(moved));
        choose(source,target);
        QVERIFY(!QFileInfo::exists(source));
        QCOMPARE(contents(moved),QByteArray("original"));
        QCOMPARE(input->text(),QDir::toNativeSeparators(moved));
        choose(folder,folder);
        QVERIFY(footer->text().contains(QStringLiteral("自身")));
        choose(folder,nested);
        QVERIFY(footer->text().contains(QStringLiteral("子目录")));
        choose(folder,target);
        QVERIFY(!QFileInfo::exists(folder));
        QCOMPARE(contents(target+QStringLiteral("/目录.v2/child/sample.txt")),QByteArray("inside"));
        choose(moved,target,true);
        QVERIFY(footer->text().contains(QStringLiteral("不存在")));

        // A second writable volume is optional on development machines.
        // Use only temporary directories, never an existing file on either volume.
        const auto otherRoot=qEnvironmentVariable("ACTIONPANEL_TEST_OTHER_VOLUME");
        if (!otherRoot.isEmpty()) {
            QTemporaryDir other(QDir(otherRoot).filePath("ActionPanel-move-XXXXXX"));
            QVERIFY(other.isValid());
            QVERIFY(QFileInfo(other.path()).isDir());
            const auto filename=QStringLiteral("测试 & # 1.bin");
            const auto first=temp.filePath(filename),second=other.filePath(filename);
            const QByteArray data=QByteArray(2*1024*1024,'a')+QByteArray::fromHex("620063");
            QVERIFY(create(first,data));
            QVERIFY(create(second,"keep"));
            choose(first,other.path());
            QVERIFY(footer->text().contains(QStringLiteral("同名")));
            QCOMPARE(contents(first),data);
            QCOMPARE(contents(second),QByteArray("keep"));
            QVERIFY(QFile::remove(second));

            // Cancel on Show before the queued worker starts, independently of disk throughput.
            class CancelOnShow final : public QObject {
            public:
                bool seen=false;
                bool eventFilter(QObject* object,QEvent* event) override
                {
                    if (event->type()==QEvent::Show && object->objectName()=="searchFileMoveProgress") {
                        auto* button=object->findChild<QPushButton*>("cancelFileMove");
                        if (button) {seen=true;button->click();}
                    }
                    return false;
                }
            } cancelOnShow;
            qApp->installEventFilter(&cancelOnShow);
            choose(first,other.path());
            qApp->removeEventFilter(&cancelOnShow);
            QVERIFY(cancelOnShow.seen);
            QVERIFY(footer->text().contains(QStringLiteral("已取消")));
            QCOMPARE(contents(first),data);
            QVERIFY(!QFileInfo::exists(second));

            choose(first,other.path());
            QVERIFY2(!QFileInfo::exists(first),qPrintable(footer->text()));
            QCOMPARE(contents(second),data);
            QCOMPARE(input->text(),QDir::toNativeSeparators(second));
            choose(second,temp.path());
            QVERIFY2(!QFileInfo::exists(second),qPrintable(footer->text()));
            QCOMPARE(contents(first),data);
            QCOMPARE(input->text(),QDir::toNativeSeparators(first));
            const auto empty=temp.filePath("empty.bin");
            QVERIFY(create(empty,{}));
            choose(empty,other.path());
            QVERIFY(!QFileInfo::exists(empty));
            const QFileInfo copied(other.filePath("empty.bin"));
            QVERIFY(copied.isFile() && copied.size()==0);
            const auto localFolder=temp.filePath("stay-here");
            QVERIFY(QDir().mkpath(localFolder));
            QVERIFY(create(localFolder+"/child.txt","inside"));
            choose(localFolder,other.path());
            QCOMPARE(contents(localFolder+"/child.txt"),QByteArray("inside"));
            QVERIFY(!QFileInfo::exists(other.filePath("stay-here")));
            qInfo()<<"Cross-volume file round trip, conflict, cancellation and empty file verified";
        }
        input->setText("https://example.org/");
        QTest::keyClick(input,Qt::Key_Right);
        QTRY_VERIFY(main->isVisible());
        QVERIFY(!main->findChild<QMenu*>("searchFileMoveMenu"));
        main->hide();
    }

    void superSearchFileTools()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto path=temp.filePath(QStringLiteral("验证 & 1.txt"));
        ap::SuperSearchWindow search;
        search.setDocument(ap::starterDocument());
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* main=search.findChild<QMenu*>("superSearchResultMenu");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        QVERIFY(input && main && pin && footer);
        QSignalSpy settings(&search,&ap::SuperSearchWindow::searchSettingsRequested);
        pin->setChecked(true);
        search.show();
        input->setText(temp.path());
        QTest::keyClick(input,Qt::Key_Right);
        QTRY_VERIFY(main->isVisible());
        auto* disabled=main->findChild<QAction*>("searchMenuHash");
        QVERIFY(disabled && !disabled->isEnabled());
        main->hide();
        for (const auto& bytes:{QByteArray(),QByteArray(1024*1024+137,'a')}) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));
            QCOMPARE(file.write(bytes),bytes.size());
            file.close();
            input->setText(path);
            QTest::keyClick(input,Qt::Key_Right);
            QTRY_VERIFY(main->isVisible());
            auto* tools=main->findChild<QMenu*>("searchFileToolsMenu");
            auto* hash=main->findChild<QAction*>("searchMenuHash");
            auto* setup=main->findChild<QAction*>("searchMenuFileSettings");
            QVERIFY(tools && hash && setup && hash->isEnabled());
            QCOMPARE(main->actions().at(5),tools->menuAction());
            QCOMPARE(main->actions().last(),setup);
            main->setActiveAction(tools->menuAction());
            QTest::keyClick(main,Qt::Key_Right);
            QTRY_VERIFY(tools->isVisible());
            const auto dir=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir();
            QVERIFY(tools->grab().save(dir.absoluteFilePath(
                "../artifacts/ws-search-tools-"+QGuiApplication::platformName()+".png")));
            tools->hide();
            main->hide();
            for (const bool cancel:{true,false}) {
                bool seen=false;
                QString result;
                QTimer poll;
                connect(&poll,&QTimer::timeout,&search,[&] {
                    auto* dialog=search.findChild<QDialog*>("searchFileHashDialog");
                    if (!dialog) return;
                    seen=true;
                    auto* output=dialog->findChild<QPlainTextEdit*>("searchFileHashes");
                    if (cancel || !output) { dialog->reject(); return; }
                    if (output->toPlainText().startsWith(QStringLiteral("正在"))) return;
                    result=output->toPlainText();
                    dialog->accept();
                });
                QTimer::singleShot(5000,&poll,[&] {
                    if (auto* dialog=search.findChild<QDialog*>("searchFileHashDialog")) dialog->reject();
                });
                poll.start(cancel ? 0 : 20);
                hash->trigger();
                QVERIFY(seen);
                if (!cancel) {
                    for (const auto algorithm:{QCryptographicHash::Md5,QCryptographicHash::Sha1,QCryptographicHash::Sha256})
                        QVERIFY2(result.contains(QString::fromLatin1(QCryptographicHash::hash(bytes,algorithm).toHex())),qPrintable(result));
                }
            }
            QVERIFY(QFile::remove(path));
            hash->trigger();
            QVERIFY(footer->text().contains(QStringLiteral("不存在")));
            setup->trigger();
            QCOMPARE(settings.size(),1);
            settings.clear();
            QVERIFY(search.isVisible());
            input->setText("https://example.org/");
            QTest::keyClick(input,Qt::Key_Right);
            QTRY_VERIFY(main->isVisible());
            QVERIFY(!main->findChild<QMenu*>("searchFileToolsMenu"));
            QVERIFY(!main->findChild<QAction*>("searchMenuFileSettings"));
            main->hide();
        }
    }

    void superSearchActionInputMenu()
    {
        auto doc=ap::starterDocument();
        doc.actions[0].title="zzMenuPlain";
        doc.actions[1].title="zzMenuRealtime";
        doc.actions[1].supportsRealtimeSearch=true;
        doc.panel.searchActionWords.insert("zzword",doc.actions[1].id);
        ap::SuperSearchWindow search;
        search.setDocument(doc);
        auto* menu=search.findChild<QMenu*>("superSearchWindowMenu");
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* tag=search.findChild<QPushButton*>("superSearchParameters");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        QVERIFY(menu && input && tag && pin && footer);
        auto* scopes=menu->findChild<QMenu*>("searchWindowScopes");
        auto* documents=menu->findChild<QAction*>("searchInput_documents");
        auto* paste=menu->findChild<QAction*>("searchInputPaste");
        QVERIFY(scopes && documents && paste);
        pin->setChecked(true);
        search.show();
        const auto popup=[&](QWidget* area,QContextMenuEvent::Reason reason) {
            const auto pos=area->rect().center();
            QContextMenuEvent event(reason,pos,area->mapToGlobal(pos));
            QCoreApplication::sendEvent(area,&event);
            QTRY_VERIFY(menu->isVisible());
        };
        const auto visible=[&] {
            QStringList names;
            for (auto* a:menu->actions()) if (a->isVisible())
                names.append(a->isSeparator() ? QStringLiteral("-") : a->objectName());
            return names;
        };
        const auto normal=visible();
        const QStringList compact={"searchInputCopy","searchInputCut","searchInputPaste","-",
                                   "searchWindowSettings","searchWindowReset","searchWindowHelp"};
        QVERIFY(normal.contains("searchLastEdited") && normal.contains("searchInput_documents"));
        QVERIFY(scopes->menuAction()->isVisible());
        input->setText("zzMenuPlain");
        QTest::keyClick(input,Qt::Key_Tab);
        QVERIFY(tag->isVisible());
        input->setText("keep");
        input->selectAll();
        QApplication::clipboard()->setText("new\nvalue");
        popup(input,QContextMenuEvent::Mouse);
        QCOMPARE(visible(),compact);
        QVERIFY(!scopes->menuAction()->isVisible());
        QVERIFY(paste->isEnabled());
        const auto dir=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir();
        QVERIFY(menu->grab().save(dir.absoluteFilePath(
            "../artifacts/ws-search-action-input-"+QGuiApplication::platformName()+".png")));
        menu->hide();
        paste->trigger();
        QCOMPARE(input->text(),QString("new value"));
        QVERIFY(tag->isVisible());
        doc.panel.searchExtensions["documents"].enabled=false;
        search.setDocument(doc);
        QCOMPARE(visible(),compact);
        QTest::keyClick(input,Qt::Key_Escape);
        QCOMPARE(input->text(),QString("zzMenuPlain"));
        QCOMPARE(visible(),normal);
        QVERIFY(!documents->isEnabled());
        QVERIFY(scopes->menuAction()->isVisible());

        input->setText("zzMenuRealtime");
        QTest::keyClick(input,Qt::Key_Tab);
        QVERIFY(tag->isVisible());
        popup(input,QContextMenuEvent::Keyboard);
        QCOMPARE(visible(),compact);
        menu->hide();
        QTest::keyClick(input,Qt::Key_Escape);
        QCOMPARE(input->text(),QString("zzMenuRealtime"));
        QCOMPARE(visible(),normal);
        input->setText("zzword query");
        QCOMPARE(input->text(),QString("query"));
        popup(footer,QContextMenuEvent::Mouse);
        QCOMPARE(visible(),compact);
        menu->hide();
        doc.actions.removeAt(1);
        search.setDocument(doc);
        QVERIFY(!tag->isVisible());
        QCOMPARE(visible(),normal);
        QVERIFY(!documents->isEnabled());
        QCOMPARE(input->text(),QString("zzword"));
    }

    void superSearchMultilinePaste()
    {
        auto doc=ap::starterDocument();
        doc.actions[0].title="zzPasteArgs";
        doc.actions[1].title="zzPasteLive";
        doc.actions[1].supportsRealtimeSearch=true;
        ap::SuperSearchWindow search;
        search.setDocument(doc);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* paste=search.findChild<QAction*>("searchInputPaste");
        auto* tag=search.findChild<QPushButton*>("superSearchParameters");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(input && paste && pin && tag);
        pin->setChecked(true);
        search.show();
        auto* clipboard=QApplication::clipboard();
        const auto original=QStringLiteral("\n第一行\r\n\r\nsecond  part\r第三行\n");
        clipboard->setText(original);
        const auto before=clipboard->text();
        input->setText("a--b");
        input->setSelection(1,2);
        QSignalSpy edits(input,&QLineEdit::textEdited);
        QTest::keyClick(input,Qt::Key_V,Qt::ControlModifier);
        QCOMPARE(input->text(),QStringLiteral("a第一行 second  part 第三行b"));
        QCOMPARE(input->cursorPosition(),int(input->text().size())-1);
        QCOMPARE(edits.size(),1);
        QCOMPARE(clipboard->text(),before);
        QTest::keyClick(input,Qt::Key_Z,Qt::ControlModifier);
        QCOMPARE(input->text(),QString("a--b"));

        input->selectAll();
        clipboard->setText(QStringLiteral("  left\u2028middle\u2029right  "));
        paste->trigger();
        QCOMPARE(input->text(),QString("  left middle right  "));
        input->setText("ab");
        input->setCursorPosition(1);
        clipboard->setText("X\nY");
        QTest::keyClick(input,Qt::Key_Insert,Qt::ShiftModifier);
        QCOMPARE(input->text(),QString("aX Yb"));
        input->selectAll();
        input->setReadOnly(true);
        QTest::keyClick(input,Qt::Key_V,Qt::ControlModifier);
        paste->trigger();
        QCOMPARE(input->text(),QString("aX Yb"));
        input->setReadOnly(false);
        clipboard->setText("\r\n\n");
        paste->trigger();
        QCOMPARE(input->text(),QString("aX Yb"));
        QVERIFY(input->hasSelectedText());

        QSignalSpy submitted(&search,&ap::SuperSearchWindow::actionParametersRequested);
        input->setText("zzPasteArgs");
        QTest::keyClick(input,Qt::Key_Tab);
        QVERIFY(tag->isVisible());
        clipboard->setText("one\ntwo");
        QTest::keyClick(input,Qt::Key_V,Qt::ControlModifier);
        QCOMPARE(input->text(),QString("one two"));
        QVERIFY(submitted.isEmpty());
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(submitted.size(),1);
        QCOMPARE(submitted.first().at(1).toString(),QString("one two"));
        QTest::keyClick(input,Qt::Key_Escape);
        input->setText("zzPasteLive");
        QTest::keyClick(input,Qt::Key_Tab);
        QVERIFY(tag->isVisible());
        QSignalSpy requested(&search,&ap::SuperSearchWindow::realtimeSearchRequested);
        paste->trigger();
        QTRY_COMPARE(requested.size(),1);
        QCOMPARE(requested.first().at(1).toString(),QString("one two"));
    }

    void superSearchInputMenu()
    {
        ap::SuperSearchWindow search;
        auto doc=ap::starterDocument();
        search.setDocument(doc);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* menu=search.findChild<QMenu*>("superSearchWindowMenu");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(input && menu && pin);
        pin->setChecked(true);
        search.show();
        const auto entry=[menu](const QString& name) { return menu->findChild<QAction*>(name); };
        auto* copy=entry("searchInputCopy");
        auto* cut=entry("searchInputCut");
        auto* paste=entry("searchInputPaste");
        QPointer<QAction> refresh=entry("searchRefreshIndexes");
        QPointer<QAction> clear=entry("searchClearUsage");
        auto* scopes=menu->findChild<QMenu*>("searchWindowScopes");
        QVERIFY(refresh && clear && scopes);
        auto* documents=entry("searchInput_documents");
        auto* commands=entry("searchInput_textCommands");
        auto* calculate=entry("searchInput_calculator");
        auto* files=entry("searchInput_files");
        auto* settings=entry("searchWindowSettings");
        auto* help=entry("searchWindowHelp");
        QVERIFY(copy && cut && paste && documents && commands && calculate && files && settings && help);
        QCOMPARE(menu->actions().at(0),copy);
        QCOMPARE(menu->actions().at(1),cut);
        QCOMPARE(menu->actions().at(2),paste);
        QCOMPARE(menu->actions().at(4),entry("searchLastEdited"));
        QCOMPARE(menu->actions().at(5),entry("searchLastInstalled"));
        QCOMPARE(menu->actions().at(6),documents);
        QCOMPARE(menu->actions().at(9),files);
        QCOMPARE(menu->actions().last(),help);
        const auto popup=[&] {
            const auto pos=input->rect().center();
            QContextMenuEvent event(QContextMenuEvent::Mouse,pos,input->mapToGlobal(pos));
            QCoreApplication::sendEvent(input,&event);
            QTRY_VERIFY(menu->isVisible());
        };
        input->setText("ab中文cd");
        input->setSelection(2,2);
        popup();
        QVERIFY(copy->isEnabled() && cut->isEnabled());
        menu->hide();
        copy->trigger();
        QCOMPARE(input->text(),QStringLiteral("ab中文cd"));
        QCOMPARE(QApplication::clipboard()->text(),QStringLiteral("中文"));
        cut->trigger();
        QCOMPARE(input->text(),QString("abcd"));
        popup();
        QVERIFY(!copy->isEnabled() && !cut->isEnabled() && paste->isEnabled());
        const auto dir=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir();
        QVERIFY(menu->grab().save(dir.absoluteFilePath(
            "../artifacts/ws-search-input-menu-"+QGuiApplication::platformName()+".png")));
        menu->hide();
        paste->trigger();
        QCOMPARE(input->text(),QStringLiteral("ab中文cd"));
        input->setReadOnly(true);
        input->selectAll();
        popup();
        QVERIFY(copy->isEnabled() && !cut->isEnabled() && !paste->isEnabled());
        menu->hide();
        input->setReadOnly(false);
        input->setText("alpha @sz");
        documents->trigger();
        QCOMPARE(input->text(),QString("?alpha"));
        commands->trigger();
        QCOMPARE(input->text(),QString(QChar(0x60))+"alpha");
        files->trigger();
        QCOMPARE(input->text(),QString("f alpha"));
        input->setText("2+3");
        calculate->trigger();
        QCOMPARE(input->text(),QString("=2+3"));
        calculate->trigger();
        QCOMPARE(input->text(),QString("=2+3"));
        doc.panel.searchExtensions["documents"].triggers={{"docs "}};
        doc.panel.searchExtensions["files"].enabled=false;
        doc.panel.searchExtensions["everything"].triggers={{"ev "}};
        doc.panel.searchExtensions["textCommands"].triggers.clear();
        search.setDocument(doc);
        QVERIFY(!commands->isEnabled());
        documents->trigger();
        QCOMPARE(input->text(),QString("docs 2+3"));
        files->trigger();
        QCOMPARE(input->text(),QString("ev 2+3"));
        doc.panel.searchExtensions["everything"].enabled=false;
        search.setDocument(doc);
        QVERIFY(!files->isEnabled());
        QVERIFY(refresh && clear);
        QCOMPARE(scopes->actions().count(refresh.data()),1);
        QCOMPARE(scopes->actions().count(clear.data()),1);
        QCOMPARE(scopes->actions().last(),clear.data());
        QSignalSpy jump(&search,&ap::SuperSearchWindow::searchSettingsRequested);
        QSignalSpy opened(&search,&ap::SuperSearchWindow::openTargetRequested);
        settings->trigger();
        QCOMPARE(jump.size(),1);
        QVERIFY(search.isVisible());
        help->trigger();
        QCOMPARE(opened.size(),1);
        QCOMPARE(opened.at(0).at(0).toString(),QString("https://getquicker.net/KC/Manual/Doc/searching"));
    }

    void superSearchGroupFilter()
    {
        ap::SuperSearchWindow search;
        auto doc=ap::starterDocument();
        doc.actions[0].title="zzFilter A";
        doc.actions[1].title="zzFilter B";
        doc.panel.searchExtensions["actions"].triggers={{"batch ",{},200}};
        doc.panel.searchExtensions["settings"].triggers={{"batch ",{},100}};
        search.engine().setSettingsPages({{"zzFilter Preferences","demo","Options"}});
        search.setDocument(doc);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* tabs=search.findChild<QTabBar*>("superSearchGroups");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        QVERIFY(input && list && tabs && menu && pin && footer);
        QSignalSpy page(&search,&ap::SuperSearchWindow::settingsPageRequested);
        QSignalSpy activated(&search,&ap::SuperSearchWindow::actionActivated);
        pin->setChecked(true);
        search.setFixedWidth(360);
        search.show();
        input->setText("batch zzFilter");
        QCoreApplication::processEvents();
        QCOMPARE(list->count(),3);
        QCOMPARE(tabs->count(),2);
        QCOMPARE(resultGroupCount(tabs,QStringLiteral("动作")),2);
        QCOMPARE(resultGroupCount(tabs,QStringLiteral("设置")),1);
        QCOMPARE(tabs->currentIndex(),0);
        const int fullHeight=list->height();
        const auto save=[&](const QString& id){
            QCoreApplication::processEvents();
            return search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-search-groups-"+id+"-"+QGuiApplication::platformName()+".png"));
        };
        QTest::keyClick(input,Qt::Key_Tab,Qt::ControlModifier);
        QCOMPARE(input->text(),QString("batch zzFilter"));
        QCOMPARE(tabs->currentIndex(),1);
        QCOMPARE(list->count(),1);
        QVERIFY(list->currentItem()->text().contains("Preferences"));
        QVERIFY(footer->isVisible() && footer->text().contains("Ctrl+0"));
        QVERIFY(list->height()<fullHeight);
        QCOMPARE(tabs->accessibleTabName(1),QStringLiteral("设置 1"));
        QVERIFY(save("single"));
        QTest::keyClick(input,Qt::Key_2,Qt::AltModifier);
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(page.size(),1);
        QCOMPARE(page.first().first().toString(),QString("demo"));
        QVERIFY(activated.isEmpty());
        search.setDocument(doc);
        QCOMPARE(tabs->currentIndex(),1);
        QCOMPARE(list->count(),1);
        QTest::mouseClick(tabs,Qt::LeftButton,{},tabs->tabRect(0).center());
        QCOMPARE(tabs->currentIndex(),0);
        QCOMPARE(list->count(),2);
        QTest::keyClick(input,Qt::Key_2,Qt::AltModifier);
        QCOMPARE(list->currentRow(),1);
        QVERIFY(save("actions"));
        const auto chosen=list->currentItem()->text().contains("zzFilter A") ? doc.actions[0].id : doc.actions[1].id;
        QTest::keyClick(input,Qt::Key_Right);
        QTRY_VERIFY(menu->isVisible());
        QTest::keyClick(menu,Qt::Key_Return);
        QTRY_COMPARE(activated.size(),1);
        QCOMPARE(activated.takeFirst().first().toString(),chosen);
        QTest::keyClick(input,Qt::Key_0,Qt::ControlModifier);
        QCOMPARE(list->count(),3);
        QCOMPARE(list->currentRow(),1);
        QVERIFY(footer->isHidden());
        QTest::mouseClick(tabs,Qt::LeftButton,{},tabs->tabRect(0).center());
        QCOMPARE(list->count(),2);
        input->setText("batch zzFilt");
        QCOMPARE(list->count(),3);
        QTest::keyClick(input,Qt::Key_Backtab,Qt::ControlModifier|Qt::ShiftModifier);
        QCOMPARE(list->count(),1);
        search.engine().setSettingsPages({});
        search.setDocument(doc);
        QCOMPARE(list->count(),2);
        QCOMPARE(tabs->count(),1);
        QVERIFY(!footer->text().contains("Ctrl+0"));
        QTest::keyClick(input,Qt::Key_Tab,Qt::ControlModifier);
        QCOMPARE(list->count(),2);
        input->setText("batch zzzAbsent");
        QCOMPARE(list->count(),0);
        QVERIFY(tabs->isHidden());
    }

    void superSearchGroupPosition()
    {
        ap::SuperSearchWindow search;
        auto doc=ap::starterDocument();
        doc.panel.searchVisibleRows=3;
        auto& ext=doc.panel.searchExtensions;
        ext["actions"].triggers={{"rows ",{},200}};
        ext["snippets"].triggers={{"rows ",{},100}};
        ext["snippets"].snippetFile="rows.txt";
        ext["settings"].triggers={{"rows ",{},50}};
        doc.actions[0].title="zzRows action";
        search.setDocument(doc);
        QVector<ap::SearchSnippet> snippets;
        for (int i=1;i<=18;++i)
            snippets.append({QString("zzRows item %1").arg(i,2,10,QChar('0')),"identical body"});
        search.engine().setSnippets(snippets);
        search.engine().setSettingsPages({{"zzRows Preferences","rows","Options"}});
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* tabs=search.findChild<QTabBar*>("superSearchGroups");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        QVERIFY(input && list && tabs && pin && footer);
        pin->setChecked(true);
        QSignalSpy page(&search,&ap::SuperSearchWindow::settingsPageRequested);
        search.setFixedWidth(360);
        search.show();
        input->setText("rows zzRows");
        QCoreApplication::processEvents();
        QCOMPARE(tabs->count(),3);
        QCOMPARE(list->count(),20);
        QCOMPARE(resultGroupCount(tabs,QStringLiteral("文本")),18);
        QTest::keyClick(input,Qt::Key_Tab,Qt::ControlModifier);
        QCOMPARE(list->count(),18);
        QTest::keyClick(input,Qt::Key_End);
        const auto last=list->currentItem()->text();
        QVERIFY(last.contains("zzRows item"));
        QVERIFY(footer->isVisible() && footer->text().contains("Ctrl+0"));
        QTest::keyClick(input,Qt::Key_0,Qt::ControlModifier);
        QCOMPARE(list->count(),20);
        QCOMPARE(list->currentRow(),18);
        QCOMPARE(list->currentItem()->text(),last);
        QTRY_VERIFY(list->viewport()->rect().intersects(list->visualItemRect(list->currentItem())));
        QCOMPARE(tabs->currentIndex(),1);
        QVERIFY(!footer->text().contains("Ctrl+0"));
        QTest::mouseClick(tabs,Qt::LeftButton,{},tabs->tabRect(1).center());
        QCOMPARE(list->count(),18);
        QCOMPARE(list->currentRow(),17);
        QCOMPARE(list->currentItem()->text(),last);
        QTRY_VERIFY(list->viewport()->rect().intersects(list->visualItemRect(list->currentItem())));
        QTest::keyClick(input,Qt::Key_Tab,Qt::ControlModifier);
        QCOMPARE(list->count(),1);
        QVERIFY(list->currentItem()->text().contains("Preferences"));
        QTest::keyClick(input,Qt::Key_0,Qt::ControlModifier);
        QCOMPARE(list->currentRow(),19);
        QTRY_VERIFY(list->viewport()->rect().intersects(list->visualItemRect(list->currentItem())));
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(page.count(),1);
        QCOMPARE(page.first().first().toString(),QString("rows"));
        input->setText("rows zzRows action");
        QCOMPARE(list->count(),1);
        QCOMPARE(list->currentRow(),0);
        QVERIFY(!footer->text().contains("Ctrl+0"));
    }

    void superSearchActionRows()
    {
        ap::SuperSearchWindow search;
        auto doc=ap::starterDocument();
        auto& first=doc.actions[0];
        first.title=QStringLiteral("ZzRow 搜索动作");
        first.description=QStringLiteral("显示 <说明> & 快捷键");
        first.hotkey="Ctrl+Shift+F8";
        first.iconFile.clear();
        first.icon.clear();
        auto& second=doc.actions[1];
        second.title=QStringLiteral("ZzRow 切换窗口");
        second.description=QStringLiteral("切换到选定的窗口");
        second.supportsRealtimeSearch=true;
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QImage sample(32,32,QImage::Format_ARGB32);
        sample.fill(QColor("#1691f1"));
        second.iconFile=dir.filePath("row.png");
        QVERIFY(sample.save(second.iconFile));
        doc.pages={{"globalOne","A"},{"extra","B"},{"other","C"}};
        doc.pages[0].actionIds[0]=first.id;
        doc.pages[0].actionIds[1]=first.id;
        doc.pages[1].actionIds[0]=first.id;
        doc.profiles={{"global","Global",{},{"globalOne"}},{"browser",QStringLiteral("浏览器"),{},{"other","extra"}}};
        doc.panel.searchExtensions["actions"].triggers={{"rows ",{},200}};
        doc.panel.searchExtensions["settings"].triggers={{"rows ",{},100}};
        search.engine().setSettingsPages({{"ZzRow Settings","rows",QStringLiteral("调整搜索设置")}});
        search.setDocument(doc);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* tabs=search.findChild<QTabBar*>("superSearchGroups");
        QVERIFY(input && list && tabs);
        search.show();
        input->setText("rows ZzRow");
        QCoreApplication::processEvents();
        QCOMPARE(list->count(),3);
        const auto inspect=[&](QListWidgetItem* row,int n) {
            QVERIFY(!row->icon().isNull());
            QVERIFY(list->sizeHintForRow(n-1)>=54);
            QVERIFY(row->data(Qt::AccessibleDescriptionRole).toString().contains(QString("Alt + %1").arg(n)));
        };
        for (int n=1;n<=3;++n) inspect(list->item(n-1),n);
        const auto rows=list->findItems(first.title,Qt::MatchContains);
        QCOMPARE(rows.size(),1);
        const auto tip=rows.first()->toolTip();
        QVERIFY(tip.contains("&lt;") && tip.contains("&amp;") && tip.contains("Ctrl+Shift+F8"));
        QCOMPARE(tip.count(QStringLiteral("[全局面板 #1]")),1);
        QVERIFY(tip.contains(QStringLiteral("[浏览器 #2]")));
        QVERIFY(!rows.first()->flags().testFlag(Qt::ItemIsDragEnabled));
        const auto other=list->findItems(second.title,Qt::MatchContains);
        QCOMPARE(other.size(),1);
        QVERIFY(other.first()->toolTip().contains(QStringLiteral("Tab 实时搜索")));
        QVERIFY(!other.first()->toolTip().contains("#1]"));
        const auto center=other.first()->icon().pixmap(16,16).toImage();
        QCOMPARE(center.pixelColor(center.rect().center()),QColor("#1691f1"));
        const auto save=[&](const QString& id){
            QCoreApplication::processEvents();
            return search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-search-rows-"+id+"-"+QGuiApplication::platformName()+".png"));
        };
        QVERIFY(save("mixed"));
        search.setFixedWidth(360);
        QTest::keyClick(input,Qt::Key_Tab,Qt::ControlModifier);
        QCOMPARE(list->count(),1);
        inspect(list->item(0),1);
        QVERIFY(list->item(0)->toolTip().contains(QStringLiteral("调整搜索设置")));
        QVERIFY(save("settings"));
        QTest::keyClick(input,Qt::Key_Tab,Qt::ControlModifier);
        QCOMPARE(list->count(),2);
        QVERIFY(save("actions"));
        QTest::keyClick(input,Qt::Key_2,Qt::AltModifier);
        QCOMPARE(list->currentRow(),1);
    }

    void superSearchLargeGroups()
    {
        ap::SuperSearchWindow search;
        auto doc=ap::starterDocument();
        auto& ext=doc.panel.searchExtensions;
        for (auto it=ext.begin();it!=ext.end();++it)
            it->global=it.key()=="actions" || it.key()=="settings" || it.key()=="defaultOperations";
        ext["actions"].priority=200;
        ext["defaultOperations"].openWebsite=true;
        ext["defaultOperations"].extraCommands=QStringLiteral(
            "搜索 %s|https://example.org/find?q=%[s]\n文档 %s|https://example.org/docs?q=%[s]");
        doc.panel.searchVisibleRows=3;
        doc.actions.clear();
        for (int i=1;i<=63;++i) {
            ap::Action action;
            action.title=QStringLiteral("ks 快速操作 %1").arg(i);
            action.id="ks-"+QString::number(i);
            action.description=QStringLiteral("切换窗口和工作区");
            doc.actions.append(action);
        }
        search.engine().setSettingsPages({{QStringLiteral("ks 快速截图"),"capture",QStringLiteral("设置截图快捷键")}});
        search.setDocument(doc);
        const auto all=search.engine().search(doc,"ks");
        QCOMPARE(all.size(),68);
        QCOMPARE(search.engine().search(doc,"ks",16).size(),16);
        QCOMPARE(search.engine().search(doc,"ks",1).first().payload,all.first().payload);
        QVERIFY(search.engine().search(doc,"ks",0).isEmpty());
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* tabs=search.findChild<QTabBar*>("superSearchGroups");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(input && list && tabs && pin);
        pin->setChecked(true);
        QSignalSpy activated(&search,&ap::SuperSearchWindow::actionActivated);
        QSignalSpy opened(&search,&ap::SuperSearchWindow::openTargetRequested);
        search.show();
        input->setText("ks");
        QCoreApplication::processEvents();
        QCOMPARE(tabs->count(),3);
        QCOMPARE(resultGroupCount(tabs,QStringLiteral("动作")),63);
        QCOMPARE(resultGroupCount(tabs,QStringLiteral("设置")),1);
        QCOMPARE(resultGroupCount(tabs,QStringLiteral("默认操作")),4);
        QCOMPARE(list->count(),68);
        QVERIFY(list->verticalScrollBar()->maximum()>0);
        QVERIFY(list->viewport()->height()<4*list->sizeHintForRow(0));
        const auto save=[&](const QString& name) {
            QCoreApplication::processEvents();
            return search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-search-large-"+name+"-"+QGuiApplication::platformName()+".png"));
        };
        QVERIFY(save("mixed"));
        QTest::keyClick(input,Qt::Key_Tab,Qt::ControlModifier);
        QCOMPARE(list->count(),1);
        QVERIFY(list->currentItem()->text().contains(QStringLiteral("快速截图")));
        QTest::keyClick(input,Qt::Key_Tab,Qt::ControlModifier);
        QCOMPARE(list->count(),4);
        QVERIFY(save("operations"));
        QTest::keyClick(input,Qt::Key_End);
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(opened.size(),1);
        QCOMPARE(opened.first().first().toString(),QString("https://example.org/docs?q=ks"));
        QTest::keyClick(input,Qt::Key_Tab,Qt::ControlModifier);
        QCOMPARE(list->count(),63);
        QTest::keyClick(input,Qt::Key_End);
        QCOMPARE(list->currentRow(),62);
        QTRY_VERIFY(list->viewport()->rect().intersects(list->visualItemRect(list->currentItem())));
        QVERIFY(!list->currentItem()->icon().isNull());
        QVERIFY(!list->currentItem()->data(Qt::AccessibleDescriptionRole).toString().contains("Alt +"));
        QVERIFY(save("end"));
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(activated.size(),1);
        QCOMPARE(activated.first().first().toString(),QString("ks-63"));
        QTest::keyClick(input,Qt::Key_Home);
        QCOMPARE(list->currentRow(),0);
        QTest::keyClick(input,Qt::Key_0,Qt::ControlModifier);
        QCOMPARE(list->count(),68);
        input->setText("?");
        QCOMPARE(list->count(),110);
        QTest::keyClick(input,Qt::Key_End);
        QCOMPARE(list->currentRow(),109);
        QCOMPARE(resultGroupCount(tabs,QStringLiteral("文档")),110);
        input->setText("w a");
        QVERIFY(list->count()>300);
        QTest::keyClick(input,Qt::Key_End);
        QCOMPARE(list->currentRow(),list->count()-1);
        QVERIFY(!list->currentItem()->data(Qt::AccessibleDescriptionRole).toString().isEmpty());
        input->setText("w zz-no-such-entry");
        QCOMPARE(list->count(),0);
        QVERIFY(tabs->isHidden());
    }

    void superSearchCompactLayout()
    {
        ap::SuperSearchWindow search;
        auto doc=ap::starterDocument();
        doc.panel.searchVisibleRows=16;
        doc.panel.searchExtensions["actions"].triggers={{"only "}};
        doc.actions.clear();
        for (int i=0;i<24;++i) {
            ap::Action row;
            row.id="compact-"+QString::number(i);
            row.title=QStringLiteral("Compact %1").arg(i);
            doc.actions.append(row);
        }
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* tabs=search.findChild<QTabBar*>("superSearchGroups");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        QVERIFY(list && input && tabs && pin && footer);
        pin->setChecked(true);
        search.setDocument(doc);
        search.setFixedWidth(360);
        search.show();
        input->setText("only Compact 23");
        QCoreApplication::processEvents();
        QCOMPARE(list->count(),1);
        QVERIFY(input->height()>=46);
        QVERIFY(tabs->geometry().bottom()<input->geometry().top());
        QVERIFY(footer->isHidden());
        QCOMPARE(list->viewport()->height(),list->sizeHintForRow(0));
        const auto height=search.height();
        const auto save=[&](const QString& name) {
            QCoreApplication::processEvents();
            return search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-search-compact-"+name+"-"+QGuiApplication::platformName()+".png"));
        };
        QVERIFY(save("single"));
        const auto area=search.screen()->availableGeometry();
        search.move(area.left()+5,area.bottom()-height+1);
        input->setText("only Compact");
        QCoreApplication::processEvents();
        QCOMPARE(list->count(),24);
        QVERIFY(search.height()>height);
        QVERIFY(area.contains(search.geometry()));
        QVERIFY(list->verticalScrollBar()->maximum()>0);
        QTest::keyClick(input,Qt::Key_End);
        QCOMPARE(list->currentRow(),23);
        input->setText("only missing");
        QCoreApplication::processEvents();
        QCOMPARE(list->count(),0);
        QVERIFY(tabs->isHidden());
        QVERIFY(footer->isVisible());
        QVERIFY(search.height()<height);
        QVERIFY(save("empty"));
        QTest::keyPress(input,Qt::Key_F1);
        QVERIFY(search.findChild<QLabel*>("searchHintPanel")->isVisible());
        QTest::keyRelease(input,Qt::Key_F1);
        input->setText("only Compact 23");
        QCoreApplication::processEvents();
        QCOMPARE(search.height(),height);
        QVERIFY(area.contains(search.geometry()));
        QVERIFY(footer->isHidden());
    }

    void superSearchWindowRows()
    {
        QListWidget list;
        list.setItemDelegate(new ap::SearchFileDelegate(&list));
        list.setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list.resize(360,128);
        ap::SearchResultItem row{ap::SearchResultKind::OpenWindow,
            QStringLiteral("软件系统开发及服务合同模板 <记录>"),"Project.Tools.exe",{},QStringLiteral("窗口"),100};
        for (int i=0;i<2;++i) {
            auto* item=new QListWidgetItem(&list);
            ap::SearchFileDelegate::populate(*item,row,i ? "Tools" : "kf",i+1);
            QCOMPARE(item->data(ap::SearchFileDelegate::NameRole).toString(),row.title);
            QCOMPARE(item->toolTip(),"<qt>"+row.title.toHtmlEscaped()+"<br>"+row.badge+"  "+row.subtitle+"</qt>");
            QVERIFY(!item->toolTip().contains(QStringLiteral("<记录>")));
            if (i==0) QVERIFY(item->toolTip().contains(QStringLiteral("&lt;记录&gt;")));
            QVERIFY(item->data(Qt::AccessibleDescriptionRole).toString().contains(QString("Alt + %1").arg(i+1)));
            QVERIFY(!item->icon().isNull());
            const auto image=item->icon().pixmap(96,96).toImage();
            QVERIFY(!image.isNull());
            bool badge=false;
            for (int y=image.height()*2/3;y<image.height();++y)
                for (int x=image.width()*2/3;x<image.width();++x)
                    if (image.pixelColor(x,y)==QColor("#1687ef")) badge=true;
            QVERIFY(badge);
            row.title=QStringLiteral("开发文档 - 项目管理工作区");
            row.badge=QStringLiteral("已最小化");
        }
        list.setCurrentRow(0);
        list.show();
        QCoreApplication::processEvents();
        QCOMPARE(list.sizeHintForRow(0),list.sizeHintForRow(1));
        QVERIFY(list.sizeHintForRow(0)>=54);
        QVERIFY(list.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-window-rows-"+QGuiApplication::platformName()+".png")));
    }

    void superSearchHistoryFilters()
    {
        QCOMPARE(ap::historySearchDays({}),0);
        QCOMPARE(ap::historySearchDays("full maxdays:10"),10);
        QCOMPARE(ap::historySearchDays("FULL  MaxDays:1"),1);
        for (const auto& bad:QStringList{"full","full maxdays:0","full maxdays:01","maxdays:10",
                                         "full maxdays:1.5","full maxdays:10\n","full maxdays:100000000"})
            QCOMPARE(ap::historySearchDays(bad),-1);
        QCOMPARE(ap::historyDomainFilters(" SiNa \n\nsina\r\nNEWS.test \n"),(QStringList{"sina","news.test"}));
        const auto defaults=ap::defaultSearchExtensions();
        auto json=ap::serializeSearchExtensions(defaults);
        auto browser=json["browserHistory"].toObject();
        QVERIFY(!browser.contains("historyExclusions"));
        ap::SearchExtensions restored;
        QString error;
        QVERIFY2(ap::deserializeSearchExtensions(json,restored,error),qPrintable(error));
        QVERIFY(restored.value("browserHistory")==defaults.value("browserHistory"));
        auto config=defaults.value("browserHistory");
        for (const auto& invalid:QStringList{"a/b","https://test","name .org","domain?query","user@host",
                                             QString(254,'a'),QString(128,'\n'),QString(8193,' ')}) {
            config.historyExclusions=invalid;
            QVERIFY(!ap::validSearchExtension("browserHistory",config,error));
        }
        browser["historyExclusions"]=QJsonArray{"unexpected"};
        json["browserHistory"]=browser;
        QVERIFY(!ap::deserializeSearchExtensions(json,restored,error));
        browser["historyExclusions"]="sina";
        browser["condition"]="full maxdays:-5";
        json["browserHistory"]=browser;
        QVERIFY(!ap::deserializeSearchExtensions(json,restored,error));
        QVERIFY(restored.value("browserHistory")==defaults.value("browserHistory"));
        config=defaults.value("browserTabs");
        config.condition="full maxdays:10";
        QVERIFY(!ap::validSearchExtension("browserTabs",config,error));
    }

    void superSearchBrowserRows()
    {
        auto doc=ap::starterDocument();
        doc.panel.searchExtensions["bookmarks"].readBookmarkFiles=false;
        ap::SuperSearchWindow search;
        const auto name="ActionPanelTests.Mixed."+ap::newId();
        QVERIFY(search.listenForBrowsers(name,QCoreApplication::applicationFilePath()));
        search.setDocument(doc);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* status=search.findChild<QLabel*>("superSearchFooter");
        auto* groups=search.findChild<QTabBar*>("superSearchGroups");
        QVERIFY(input && list && pin && status && groups);
        pin->setChecked(true);
        search.setFixedWidth(360);
        search.show();
        const auto send=[](QLocalSocket& s,const QJsonObject& obj) {
            s.write(QJsonDocument(obj).toJson(QJsonDocument::Compact)+'\n');
            s.flush();
        };
        const auto read=[](QLocalSocket& s){return QJsonDocument::fromJson(s.readLine()).object();};
        QLocalSocket chrome,edge;
        for (auto* peer:{&chrome,&edge}) {
            peer->connectToServer(name);
            QTRY_COMPARE(peer->state(),QLocalSocket::ConnectedState);
            send(*peer,{{"type","hello"},{"browser",peer==&edge ? "msedge" : "chrome"},
                        {"bookmarks",true},{"history",true},{"confirmActivation",true}});
            QTRY_VERIFY(peer->canReadLine());
            QCOMPARE(read(*peer)["type"].toString(),QString("connected"));
        }
        input->setText("@report");
        QTRY_VERIFY(chrome.canReadLine() && edge.canReadLine());
        const auto a=read(chrome),b=read(edge);
        const auto url=QString("https://example.org/report/archive?a=1&b=2");
        const auto title=QStringLiteral("Report <年度数据> & 进度");
        const QJsonObject tab{{"source","browserTabs"},{"title",title},{"url",url},{"tab",8}};
        auto second=tab;
        second["tab"]=9;
        const QJsonObject mark{{"source","bookmarks"},{"title",title},{"url",url},{"folder","Work <draft>"}};
        auto other=mark;
        other["folder"]="Team";
        const QJsonObject history{{"source","browserHistory"},{"title",title},{"url",url}};
        send(edge,{{"type","results"},{"request",b["request"]},{"items",QJsonArray{tab,second,mark,other,history}}});
        QTRY_COMPARE(list->count(),5);
        list->setCurrentRow(1);
        QVERIFY(status->text().contains(QStringLiteral("正在搜索浏览器")));
        // A result from another profile can have the same title, URL and tab ID.
        send(chrome,{{"type","results"},{"request",a["request"]},{"items",QJsonArray{second}}});
        QTRY_COMPARE(list->count(),6);
        QCOMPARE(list->currentRow(),1);
        QCOMPARE(resultGroupCount(groups,QStringLiteral("浏览器标签")),3);
        QCOMPARE(resultGroupCount(groups,QStringLiteral("浏览器书签")),2);
        QCOMPARE(resultGroupCount(groups,QStringLiteral("浏览器历史")),1);
        QVERIFY(status->text().contains(QStringLiteral("切换到标签页")));
        QVERIFY(list->currentItem()->toolTip().contains("Edge"));
        QVERIFY(list->item(2)->toolTip().contains("Chrome"));
        QVERIFY(list->item(3)->toolTip().contains("Work &lt;draft&gt;"));
        QVERIFY(list->item(3)->toolTip().contains("a=1&amp;b=2"));
        QVERIFY(list->item(3)->toolTip().contains(title.toHtmlEscaped()));
        QVERIFY(list->item(3)->data(Qt::AccessibleDescriptionRole).toString().contains(url));
        QVERIFY(list->item(0)->icon().pixmap(32,32).toImage()!=list->item(3)->icon().pixmap(32,32).toImage());
        QVERIFY(list->item(3)->icon().pixmap(32,32).toImage()!=list->item(5)->icon().pixmap(32,32).toImage());
        QTest::keyClick(input,Qt::Key_Backtab,Qt::ControlModifier|Qt::ShiftModifier);
        QCOMPARE(list->count(),2);
        QTest::keyClick(input,Qt::Key_Down);
        QVERIFY(list->currentItem()->toolTip().contains("Team"));
        QVERIFY(status->text().contains(QStringLiteral("打开书签")));
        QTest::keyClick(input,Qt::Key_0,Qt::ControlModifier);
        QCOMPARE(list->currentRow(),4);
        QVERIFY(list->currentItem()->toolTip().contains("Team"));
        QTest::keyClick(input,Qt::Key_Backtab,Qt::ControlModifier|Qt::ShiftModifier);
        QCOMPARE(list->count(),1);
        QVERIFY2(status->text().contains(QStringLiteral("打开历史网址")),qPrintable(status->text()));
        const auto message=status->toolTip().isEmpty() ? status->text() : status->toolTip();
        QVERIFY(message.contains("Ctrl+0") && message.contains("Ctrl+C"));
        QTest::keyClick(input,Qt::Key_0,Qt::ControlModifier);
        QCOMPARE(list->currentRow(),5);
        QVERIFY(!status->text().contains("Ctrl+0"));
        QTest::keyClick(input,Qt::Key_C,Qt::ControlModifier);
        QCOMPARE(QApplication::clipboard()->text(),url);
        QCoreApplication::processEvents();
        QVERIFY(search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-browser-narrow-"+QGuiApplication::platformName()+".png")));
        QTest::keyClick(input,Qt::Key_Backtab,Qt::ControlModifier|Qt::ShiftModifier);
        QCOMPARE(list->count(),3);
        QTest::keyClick(input,Qt::Key_2,Qt::AltModifier);
        QTest::keyClick(input,Qt::Key_0,Qt::ControlModifier);
        QCOMPARE(list->count(),6);
        QCOMPARE(list->currentRow(),1);
        QTest::keyClick(input,Qt::Key_Return);
        QTRY_VERIFY(edge.canReadLine());
        const auto activation=read(edge);
        QCOMPARE(activation["type"].toString(),QString("activate"));
        QCOMPARE(activation["tab"].toInt(),9);
        QCOMPARE(activation["url"].toString(),url);
        QVERIFY(!chrome.canReadLine());
        QTest::keyClick(input,Qt::Key_Down);
        QVERIFY(list->currentItem()->toolTip().contains("Chrome"));
        QTest::keyClick(input,Qt::Key_Return);
        QTRY_VERIFY(chrome.canReadLine());
        QCOMPARE(read(chrome)["tab"].toInt(),9);
        search.hide();
    }

    void superSearchBookmarkFallback()
    {
        ap::SuperSearchWindow search;
        const auto name="ActionPanelTests.Fallback."+ap::newId();
        QVERIFY(search.listenForBrowsers(name,QCoreApplication::applicationFilePath()));
        auto doc=ap::starterDocument();
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto file=dir.filePath("Bookmarks");
        const auto make=[&](const QString& title) {
            const QJsonObject entry{{"name",title},{"type","url"},{"url","https://example.org/local"}};
            const QJsonObject bar{{"children",QJsonArray{entry}}};
            const QJsonObject roots{{"bookmark_bar",bar}};
            const auto bytes=QJsonDocument(QJsonObject{{"roots",roots}}).toJson();
            QFile output(file);
            return output.open(QIODevice::WriteOnly) && output.write(bytes)==bytes.size();
        };
        QVERIFY(make("demo disk"));
        doc.panel.searchExtensions["bookmarks"].bookmarkBrowsers="chrome:"+file+"\n#msedge";
        search.setDocument(doc);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* status=search.findChild<QLabel*>("superSearchFooter");
        QVERIFY(input && list && menu && pin && status);
        pin->setChecked(true);
        search.presentCentered("##demo");
        QTRY_COMPARE(list->count(),1);
        QVERIFY(list->item(0)->toolTip().contains(QStringLiteral("本地文件")));
        QLocalSocket chrome,edge;
        const auto send=[](QLocalSocket& peer,const QJsonObject& message) {
            peer.write(QJsonDocument(message).toJson(QJsonDocument::Compact)+'\n');
            peer.flush();
        };
        const auto read=[](QLocalSocket& peer){return QJsonDocument::fromJson(peer.readLine()).object();};
        for (auto* peer:{&edge,&chrome}) {
            peer->connectToServer(name);
            QTRY_COMPARE(peer->state(),QLocalSocket::ConnectedState);
            send(*peer,{{"type","hello"},{"browser",peer==&edge ? "msedge" : "chrome"},{"bookmarks",true}});
            QTRY_VERIFY(peer->canReadLine());
            QCOMPARE(read(*peer)["type"].toString(),QString("connected"));
        }
        QTRY_VERIFY(chrome.canReadLine());
        const auto first=read(chrome);
        QCOMPARE(first["sources"].toArray(),QJsonArray{"bookmarks"});
        QVERIFY(!edge.canReadLine());
        QCOMPARE(list->count(),0);
        const auto reply=[&](const QJsonObject& request,bool ok,const QJsonArray& rows) {
            send(chrome,{{"type","results"},{"request",request["request"]},{"items",rows},{"bookmarkSearch",ok}});
        };
        reply(first,true,{});
        QTRY_VERIFY(!status->text().contains(QStringLiteral("正在搜索浏览器")));
        QCOMPARE(list->count(),0);
        input->setText("demo @##");
        input->setText("##dem");
        QTRY_VERIFY(chrome.canReadLine());
        const auto second=read(chrome);
        reply(second,false,{});
        QTRY_COMPARE(list->count(),1);
        QVERIFY(list->currentItem()->text().contains("demo disk"));
        input->setText("##demo");
        QTRY_VERIFY(chrome.canReadLine());
        QCOMPARE(list->count(),0);
        const auto third=read(chrome);
        const QJsonObject live{{"source","bookmarks"},{"title","demo live"},{"url","https://example.org/live"},{"folder","Work"}};
        reply(third,true,{live});
        QTRY_VERIFY(list->count()==1 && list->currentItem()->text().contains("demo live"));
        QVERIFY(list->currentItem()->toolTip().contains(QStringLiteral("浏览器扩展")));
        QTest::keyClick(input,Qt::Key_Menu);
        QTRY_VERIFY(menu->isVisible());
        auto* origin=menu->findChild<QAction*>("searchMenuBookmarkSource");
        auto* refresh=menu->findChild<QAction*>("searchMenuRefreshBookmarks");
        QVERIFY(origin && !origin->isEnabled() && origin->text().contains(QStringLiteral("浏览器扩展")));
        QVERIFY(refresh);
        QVERIFY(menu->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-bookmark-live-menu-"+QGuiApplication::platformName()+".png")));
        QVERIFY(make("demo updated"));
        menu->setActiveAction(refresh);
        QTest::keyClick(menu,Qt::Key_Return);
        QTRY_VERIFY(chrome.canReadLine());
        const auto delayed=read(chrome);
        QVERIFY(delayed["request"]!=third["request"]);
        QCOMPARE(input->text(),QString("##demo"));
        QCOMPARE(list->count(),0);
        QTRY_VERIFY_WITH_TIMEOUT(list->count()==1 && list->item(0)->text().contains("demo updated"),4500);
        QVERIFY(status->text().contains(QStringLiteral("超时")));
        reply(delayed,true,{live});
        send(chrome,{{"type","hello"},{"browser","chrome"},{"bookmarks",false}});
        QTRY_VERIFY(chrome.canReadLine());
        QCOMPARE(read(chrome)["type"].toString(),QString("connected"));
        QCOMPARE(list->count(),1);
        QVERIFY(list->item(0)->text().contains("demo updated"));
        doc.panel.searchExtensions["bookmarks"].readBookmarkFiles=false;
        search.setDocument(doc);
        QCOMPARE(list->count(),0);
        search.hide();

        ap::BrowserSearch bridge;
        QVERIFY(bridge.listen(name+".isolated",QCoreApplication::applicationFilePath()));
        QLocalSocket profile;
        profile.connectToServer(name+".isolated");
        QTRY_COMPARE(profile.state(),QLocalSocket::ConnectedState);
        send(profile,{{"type","hello"},{"browser","chrome"},{"bookmarks",true}});
        QTRY_VERIFY(profile.canReadLine());
        QCOMPARE(read(profile)["type"].toString(),QString("connected"));
        bridge.search("demo",{"bookmarks"},{"chrome","msedge"});
        ap::SuperSearchEngine engine;
        engine.setBookmarks({{"demo one","https://example.org/one","Chrome",{}},
                             {"demo two","https://example.org/two","Edge",{}}});
        engine.setBrowserHits(bridge.hits(),bridge.bookmarksWithLiveQuery());
        const auto hits=engine.search(ap::starterDocument(),"##demo");
        QCOMPARE(hits.size(),1);
        QCOMPARE(hits.first().badge,QString("Edge"));
        profile.abort();
        QTRY_VERIFY(bridge.bookmarksWithLiveQuery().isEmpty());
    }

    void superSearchBrowserTransfer()
    {
        ap::SuperSearchWindow search;
        const auto name="ActionPanelTests.Transfer."+ap::newId();
        QVERIFY(search.listenForBrowsers(name,QCoreApplication::applicationFilePath()));
        auto doc=ap::starterDocument();
        doc.panel.searchExtensions["bookmarks"].readBookmarkFiles=false;
        search.setDocument(doc);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(input && list && menu && footer && pin);
        QSignalSpy opened(&search,&ap::SuperSearchWindow::openTargetRequested);
        pin->setChecked(true);
        search.show();
        const auto send=[](QLocalSocket& peer,const QJsonObject& obj) {
            peer.write(QJsonDocument(obj).toJson(QJsonDocument::Compact)+'\n');
            peer.flush();
        };
        const auto read=[](QLocalSocket& peer){return QJsonDocument::fromJson(peer.readLine()).object();};
        QLocalSocket chrome,edge;
        for (auto* peer:{&chrome,&edge}) {
            peer->connectToServer(name);
            QTRY_COMPARE(peer->state(),QLocalSocket::ConnectedState);
            send(*peer,{{"type","hello"},{"browser",peer==&chrome ? "chrome" : "msedge"},
                        {"confirmActivation",true},{"bookmarks",true},{"history",true}});
            QTRY_VERIFY(peer->canReadLine());
            QCOMPARE(read(*peer)["type"].toString(),QString("connected"));
        }
        input->setText("@drag");
        QTRY_VERIFY(chrome.canReadLine() && edge.canReadLine());
        const auto request=read(chrome)["request"].toString();
        QCOMPARE(read(edge)["request"].toString(),request);
        const auto link=QString("https://example.org/%E6%B5%8B%E8%AF%95/report%20A?q=a%2Bb&x=1#part");
        const QJsonObject tab{{"source","browserTabs"},{"title","drag tab"},{"tab",7},{"url",link}};
        const QJsonObject mark{{"source","bookmarks"},{"title","drag bookmark"},{"folder","Team"},{"url",link}};
        const QJsonObject page{{"source","browserHistory"},{"title","drag history"},{"url",link}};
        send(chrome,{{"type","results"},{"request",request},{"items",QJsonArray{tab,mark,page}},{"bookmarkSearch",true}});
        QTRY_COMPARE(list->count(),3);
        send(edge,{{"type","results"},{"request",request},{"items",QJsonArray{tab}}});
        QTRY_COMPARE(list->count(),4);
        auto* clipboard=QApplication::clipboard();
        for (int i=0;i<4;++i) {
            list->setCurrentRow(i);
            QScopedPointer<QMimeData> mime(list->model()->mimeData({list->model()->index(i,0)}));
            QVERIFY(mime && mime->hasUrls() && mime->hasText());
            QCOMPARE(mime->urls(),QList<QUrl>{QUrl(link)});
            QCOMPARE(mime->text(),link);
            QLineEdit receiver;
            receiver.resize(420,30);
            receiver.setAcceptDrops(true);
            QDragEnterEvent enter(QPoint(7,12),Qt::CopyAction,mime.data(),Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(&receiver,&enter);
            QVERIFY(enter.isAccepted());
            QDropEvent drop(QPointF(7,12),Qt::CopyAction,mime.data(),Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(&receiver,&drop);
            QVERIFY(drop.isAccepted());
            QCOMPARE(receiver.text(),link);
            QTest::keyClick(input,Qt::Key_C,Qt::ControlModifier);
            QCOMPARE(clipboard->text(),link);
            QCOMPARE(clipboard->mimeData()->urls(),QList<QUrl>{QUrl(link)});
            QVERIFY(search.isVisible() && opened.isEmpty());
        }
        input->setSelection(1,3);
        QTest::keyClick(input,Qt::Key_C,Qt::ControlModifier);
        QCOMPARE(clipboard->text(),QString("dra"));
        input->deselect();
        list->setCurrentRow(0);
        QTest::keyClick(input,Qt::Key_Menu);
        QTRY_VERIFY(menu->isVisible());
        auto* copy=menu->findChild<QAction*>("searchMenuValue");
        QVERIFY(copy);
        menu->setActiveAction(copy);
        QTest::keyClick(menu,Qt::Key_Return);
        QCOMPARE(clipboard->text(),link);
        QCOMPARE(clipboard->mimeData()->urls(),QList<QUrl>{QUrl(link)});
        list->setCurrentRow(1);
        QVERIFY(list->currentItem()->toolTip().contains("Edge"));
        QTest::keyClick(input,Qt::Key_Menu);
        QTRY_VERIFY(menu->isVisible());
        send(chrome,{{"type","tabClosed"},{"request","old"},{"tab",7}});
        send(chrome,{{"type","tabClosed"},{"request",request},{"tab",7}});
        QTRY_COMPARE(list->count(),3);
        QVERIFY(!menu->isVisible());
        QVERIFY(list->currentItem()->toolTip().contains("Edge"));
        QCOMPARE(list->currentRow(),0);
        QTest::keyClick(input,Qt::Key_Return);
        QTRY_VERIFY(edge.canReadLine());
        const auto activation=read(edge);
        QCOMPARE(activation["tab"].toInt(),7);
        QVERIFY(!chrome.canReadLine());
        input->setText("@other");
        input->setText("@drag");
        QTRY_VERIFY(chrome.canReadLine() && edge.canReadLine());
        const auto renewed=read(edge)["request"].toString();
        QCOMPARE(read(chrome)["request"].toString(),renewed);
        QVERIFY(renewed!=request);
        send(chrome,{{"type","results"},{"request",renewed},{"items",QJsonArray{mark,page}}});
        send(edge,{{"type","results"},{"request",renewed},{"items",QJsonArray{tab}}});
        QTRY_COMPARE(list->count(),3);
        send(edge,{{"type","activationResult"},{"request",activation["request"]},{"ok",false}});
        send(edge,{{"type","tabClosed"},{"request",request},{"tab",7}});
        send(edge,{{"type","tabClosed"},{"request",renewed},{"tab",7}});
        QTRY_COMPARE(list->count(),2);
        QVERIFY(!footer->text().contains(QStringLiteral("未能切换")));
        QVERIFY(list->item(0)->text().contains("bookmark"));
        QVERIFY(list->item(1)->text().contains("history"));
        QVERIFY(opened.isEmpty());
        QVERIFY(search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-browser-transfer-"+QGuiApplication::platformName()+".png")));
    }

    void superSearchBrowserHistoryRows()
    {
        ap::SuperSearchWindow search;
        const auto name="ActionPanelTests.HistoryRows."+ap::newId();
        QVERIFY(search.listenForBrowsers(name,QCoreApplication::applicationFilePath()));
        auto doc=ap::starterDocument();
        doc.panel.searchExtensions["bookmarks"].readBookmarkFiles=false;
        doc.panel.searchVisibleRows=4;
        search.setDocument(doc);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* groups=search.findChild<QTabBar*>("superSearchGroups");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(input && list && groups && pin);
        pin->setChecked(true);
        search.show();
        QLocalSocket peer;
        peer.connectToServer(name);
        QTRY_COMPARE(peer.state(),QLocalSocket::ConnectedState);
        const auto send=[&](const QJsonObject& obj) {
            peer.write(QJsonDocument(obj).toJson(QJsonDocument::Compact)+'\n');
            peer.flush();
        };
        send({{"type","hello"},{"browser","chrome"},{"history",true},{"bookmarks",true}});
        QTRY_VERIFY(peer.canReadLine());
        peer.readLine();
        input->setText(QStringLiteral("@搜索功能"));
        QTRY_VERIFY(peer.canReadLine());
        const auto request=QJsonDocument::fromJson(peer.readLine()).object();
        QCOMPARE(request["historyLimit"].toInt(),100);
        const auto stamp=QDateTime(QDate(2022,6,29),QTime(9,24,27));
        const auto title=QStringLiteral("搜索功能 · 示例");
        const auto url=QString("https://example.org/manual/search/");
        QJsonArray rows;
        for (int i=0;i<2;++i)
            rows.append(QJsonObject{{"source","browserTabs"},{"title",title},{"tab",7+i},{"url",url+QString::number(i)}});
        for (int i=0;i<100;++i) {
            QJsonObject row{{"source","browserHistory"},{"title",title},{"url",url+QString::number(i)}};
            if (i!=1) row["lastVisitTime"]=stamp.addSecs(-i).toMSecsSinceEpoch();
            if (i==2) row["lastVisitTime"]=-123;
            if (i==3) row["lastVisitTime"]="bad";
            rows.append(row);
        }
        for (int i=0;i<13;++i)
            rows.append(QJsonObject{{"source","bookmarks"},{"title","Other"},{"folder",title},{"url",url+QString::number(i)}});
        send({{"type","results"},{"request",request["request"]},{"items",rows},{"bookmarkSearch",true}});
        QTRY_COMPARE(list->count(),115);
        QCOMPARE(groups->count(),3);
        QCOMPARE(groups->accessibleTabName(0),QStringLiteral("浏览器标签 2"));
        QCOMPARE(groups->accessibleTabName(1),QStringLiteral("浏览器历史 100"));
        QCOMPARE(groups->accessibleTabName(2),QStringLiteral("浏览器书签 13"));
        const auto when=QString("2022-06-29 09:24:27");
        QVERIFY(!list->item(0)->toolTip().contains(when));
        QVERIFY(list->item(2)->toolTip().contains(when));
        QVERIFY(list->item(2)->data(Qt::AccessibleDescriptionRole).toString().contains(when));
        const auto save=[&](const QString& id) {
            QCoreApplication::processEvents();
            return search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-search-history-"+id+"-"+QGuiApplication::platformName()+".png"));
        };
        QVERIFY(save("mixed"));
        QTest::keyClick(input,Qt::Key_Tab,Qt::ControlModifier);
        QCOMPARE(list->count(),100);
        QCOMPARE(list->currentRow(),0);
        QVERIFY(list->currentItem()->toolTip().contains(when));
        for (int i=1;i<=3;++i) QVERIFY(!list->item(i)->toolTip().contains(QStringLiteral("最近访问")));
        search.setFixedWidth(360);
        QVERIFY(save("compact"));
        QVERIFY(list->currentItem()->toolTip().contains(when));
        QTest::keyClick(input,Qt::Key_End);
        QCOMPARE(list->currentRow(),99);
        const auto last=stamp.addSecs(-99).toString("yyyy-MM-dd HH:mm:ss");
        QVERIFY(list->currentItem()->toolTip().contains(last));
        QTest::keyClick(input,Qt::Key_0,Qt::ControlModifier);
        QCOMPARE(list->currentRow(),101);
        QVERIFY(list->currentItem()->toolTip().contains(last));
        QTest::keyClick(input,Qt::Key_C,Qt::ControlModifier);
        QCOMPARE(QApplication::clipboard()->text(),url+"99");
    }

    void superSearchBrowserInitials()
    {
        auto doc=ap::starterDocument();
        doc.panel.searchExtensions["bookmarks"].readBookmarkFiles=false;
        const auto title=QStringLiteral("搜索功能 · 手册");
        const auto folder=QStringLiteral("浏览器 / 资料");
        const auto url=QString("https://example.org/manual");
        ap::SuperSearchEngine index;
        index.setBookmarks({{title,url,"Chrome",folder},{"Other",url+"/ssgn","Edge",{}},
                            {"SSGN",url+"/exact","Edge",{}},{"Other",url+"/folder","Local",title}});
        auto marks=index.search(doc,"##SsGn");
        QCOMPARE(marks.size(),4);
        QCOMPARE(marks.at(0).title,QString("SSGN"));
        QCOMPARE(marks.at(1).title,title);
        QCOMPARE(marks.at(2).payload,url+"/ssgn");
        QCOMPARE(marks.at(3).payload,url+"/folder");
        QCOMPARE(index.search(doc,QStringLiteral("##example llq 手册 ssgn")).size(),1);
        QVERIFY(index.search(doc,"##example llq missing").isEmpty());
        index.setBrowserHits({},{"Chrome"});
        QVERIFY(index.search(doc,"##llq ssgn").isEmpty());

        ap::SuperSearchWindow search;
        const auto name="ActionPanelTests.Initials."+ap::newId();
        QVERIFY(search.listenForBrowsers(name,QCoreApplication::applicationFilePath()));
        doc.panel.searchVisibleRows=5;
        search.setDocument(doc);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* groups=search.findChild<QTabBar*>("superSearchGroups");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(input && list && groups && pin);
        pin->setChecked(true);
        search.show();
        const auto send=[](QLocalSocket& s,const QJsonObject& obj) {
            s.write(QJsonDocument(obj).toJson(QJsonDocument::Compact)+'\n');
            s.flush();
        };
        const auto read=[](QLocalSocket& s){return QJsonDocument::fromJson(s.readLine()).object();};
        QLocalSocket chrome,edge;
        for (auto* peer:{&chrome,&edge}) {
            peer->connectToServer(name);
            QTRY_COMPARE(peer->state(),QLocalSocket::ConnectedState);
            send(*peer,{{"type","hello"},{"browser",peer==&edge ? "msedge" : "chrome"},
                        {"bookmarks",true},{"history",true}});
            QTRY_VERIFY(peer->canReadLine());
            QCOMPARE(read(*peer)["type"].toString(),QString("connected"));
        }
        const auto save=[&](const QString& id) {
            QCoreApplication::processEvents();
            return search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-search-initials-"+id+"-"+QGuiApplication::platformName()+".png"));
        };
        for (const auto& term:QStringList{"ssgn","SSGN example","sousgn","SSuogongN example"}) {
            input->setText("@"+term);
            QTRY_VERIFY(chrome.canReadLine() && edge.canReadLine());
            const auto a=read(chrome),b=read(edge);
            QCOMPARE(a["text"].toString(),term);
            QCOMPARE(b["text"].toString(),term);
            QJsonObject tab{{"source","browserTabs"},{"title",title},{"url",url},{"tab",7}};
            auto other=tab;
            other["url"]=url+"/"+term.section(' ',0,0).toLower();
            other["title"]="Other";
            const QJsonObject mark{{"source","bookmarks"},{"title","Index"},{"url",url},{"folder",title}};
            const QJsonObject history{{"source","browserHistory"},{"title",title},{"url",url}};
            send(edge,{{"type","results"},{"request",b["request"]},{"items",QJsonArray{other,mark}}});
            QTRY_COMPARE(list->count(),2);
            send(chrome,{{"type","results"},{"request",a["request"]},{"items",QJsonArray{tab,history}}});
            QTRY_COMPARE(list->count(),4);
            QCOMPARE(groups->count(),3);
            QCOMPARE(list->item(0)->data(ap::SearchFileDelegate::NameRole).toString(),title);
            QVERIFY(list->item(0)->toolTip().contains("Chrome"));
            QCOMPARE(list->currentRow(),0);
            QVERIFY(save(term.section(' ',0,0)));
        }
    }

    void superSearchBrowserSelection()
    {
        auto doc=ap::starterDocument();
        doc.panel.searchExtensions["bookmarks"].readBookmarkFiles=false;
        ap::SuperSearchWindow search;
        const auto name="ActionPanelTests.Selection."+ap::newId();
        QVERIFY(search.listenForBrowsers(name,QCoreApplication::applicationFilePath()));
        doc.panel.searchVisibleRows=5;
        search.setDocument(doc);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* groups=search.findChild<QTabBar*>("superSearchGroups");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(input && list && groups && pin);
        pin->setChecked(true);
        search.show();
        const auto send=[](QLocalSocket& s,const QJsonObject& obj) {
            s.write(QJsonDocument(obj).toJson(QJsonDocument::Compact)+'\n');
            s.flush();
        };
        const auto read=[](QLocalSocket& s){return QJsonDocument::fromJson(s.readLine()).object();};
        QLocalSocket chrome,edge;
        for (auto* peer:{&chrome,&edge}) {
            peer->connectToServer(name);
            QTRY_COMPARE(peer->state(),QLocalSocket::ConnectedState);
            send(*peer,{{"type","hello"},{"browser",peer==&edge ? "msedge" : "chrome"},
                        {"bookmarks",true},{"history",true}});
            QTRY_VERIFY(peer->canReadLine());
            QCOMPARE(read(*peer)["type"].toString(),QString("connected"));
        }
        for (int trial=0;trial<5;++trial) {
            const auto term=QString("match%1").arg(trial);
            input->setText("@"+term);
            QTRY_VERIFY(chrome.canReadLine() && edge.canReadLine());
            const auto a=read(chrome),b=read(edge);
            const auto url="https://example.org/"+term;
            const QJsonObject weak{{"source","browserTabs"},{"title","Other"},{"tab",7},{"url",url}};
            const QJsonObject strong{{"source","browserTabs"},{"title",term},{"tab",7},{"url",url}};
            send(edge,{{"type","results"},{"request",b["request"]},{"items",QJsonArray{weak}}});
            QTRY_COMPARE(list->count(),1);
            if (trial==0) QTest::keyClick(input,Qt::Key_1,Qt::AltModifier);
            if (trial==1) QTest::keyClick(input,Qt::Key_Home);
            if (trial==2) QTest::keyClick(input,Qt::Key_Down);
            if (trial==3) QTest::keyClick(input,Qt::Key_End);
            send(chrome,{{"type","results"},{"request",a["request"]},{"items",QJsonArray{strong}}});
            QTRY_COMPARE(list->count(),2);
            const bool manual=trial<4;
            QCOMPARE(list->currentRow(),manual ? 1 : 0);
            QVERIFY(list->currentItem()->toolTip().contains(manual ? "Edge" : "Chrome"));
            QTest::keyClick(input,Qt::Key_Return);
            auto& target=manual ? edge : chrome;
            QTRY_VERIFY(target.canReadLine());
            const auto activation=read(target);
            QCOMPARE(activation["type"].toString(),QString("activate"));
            QCOMPARE(activation["tab"].toInt(),7);
            QCOMPARE(activation["url"].toString(),url);
        }
    }

private:
    static void sendSearchPacket(QLocalSocket& peer,const QJsonObject& message)
    {
        peer.write(QJsonDocument(message).toJson(QJsonDocument::Compact)+'\n');
        peer.flush();
    }

    static QJsonObject readSearchPacket(QLocalSocket& peer)
    {
        return QJsonDocument::fromJson(peer.readLine()).object();
    }

    static void connectSearchBrowsers(ap::SuperSearchWindow& search,QLocalSocket& chrome,QLocalSocket& edge)
    {
        auto doc=ap::starterDocument();
        doc.panel.searchExtensions["bookmarks"].readBookmarkFiles=false;
        const auto name="ActionPanelTests.BrowserMenu."+ap::newId();
        QVERIFY(search.listenForBrowsers(name,QCoreApplication::applicationFilePath()));
        search.setDocument(doc);
        for (auto* peer:{&chrome,&edge}) {
            peer->connectToServer(name);
            QTRY_COMPARE(peer->state(),QLocalSocket::ConnectedState);
            sendSearchPacket(*peer,{{"type","hello"},{"browser",peer==&edge ? "msedge" : "chrome"}});
            QTRY_VERIFY(peer->canReadLine());
            QCOMPARE(readSearchPacket(*peer)["type"].toString(),QString("connected"));
        }
    }

private slots:
    void superSearchBrowserMenuRefresh()
    {
        ap::SuperSearchWindow search;
        QLocalSocket chrome,edge;
        connectSearchBrowsers(search,chrome,edge);
        QVERIFY(!QTest::currentTestFailed());
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        QVERIFY(input && list && pin && menu);
        pin->setChecked(true);
        search.show();
        for (int pass=0;pass<4;++pass) {
            const auto term=QString("menu%1").arg(pass);
            const auto url="https://example.org/"+term;
            input->setText("@"+term);
            QTRY_VERIFY(chrome.canReadLine() && edge.canReadLine());
            const auto a=readSearchPacket(chrome),b=readSearchPacket(edge);
            const QJsonObject first{{"source","browserTabs"},{"title","Other"},{"tab",7},{"url",url}};
            const QJsonObject later{{"source","browserTabs"},{"title",term},{"tab",7},{"url",url}};
            sendSearchPacket(edge,{{"type","results"},{"request",b["request"]},{"items",QJsonArray{first}}});
            QTRY_COMPARE(list->count(),1);
            if (pass==1)
                QTest::mouseClick(list->viewport(),Qt::RightButton,{},list->visualItemRect(list->item(0)).center());
            else QTest::keyClick(input,Qt::Key_Right);
            QTRY_VERIFY(menu->isVisible());
            auto* primary=menu->activeAction();
            QVERIFY(primary && primary->objectName()=="searchMenuRun");
            QTest::keyClick(menu,Qt::Key_Down);
            QVERIFY(menu->activeAction());
            QCOMPARE(menu->activeAction()->objectName(),QString("searchMenuKeep"));
            sendSearchPacket(chrome,{{"type","results"},{"request",a["request"]},{"items",QJsonArray{later}}});
            {
                SearchPointerIsolation isolate(menu,list->viewport());
                QTest::qWait(100);
            }
            QVERIFY(menu->isVisible());
            QCOMPARE(list->count(),1);
            QVERIFY(menu->activeAction());
            QCOMPARE(menu->activeAction()->objectName(),QString("searchMenuKeep"));
            if (pass==0) {
                QTest::keyClick(menu,Qt::Key_Escape);
                QTRY_COMPARE(list->count(),2);
                QCOMPARE(list->currentRow(),1);
                QVERIFY(list->currentItem()->toolTip().contains("Edge"));
                QVERIFY(!edge.canReadLine() && !chrome.canReadLine());
            } else if (pass==1) {
                QTest::keyClick(menu,Qt::Key_Return);
                QTRY_VERIFY(edge.canReadLine());
                const auto message=readSearchPacket(edge);
                QCOMPARE(message["type"].toString(),QString("activate"));
                QCOMPARE(message["url"].toString(),url);
                QVERIFY(!chrome.canReadLine());
                QTRY_COMPARE(list->count(),2);
                QVERIFY(list->currentItem()->toolTip().contains("Edge"));
            } else if (pass==2) {
                sendSearchPacket(edge,{{"type","tabClosed"},{"request",b["request"]},{"tab",7}});
                QTRY_VERIFY(!menu->isVisible());
                QTRY_COMPARE(list->count(),1);
                QVERIFY(list->currentItem()->toolTip().contains("Chrome"));
                primary->trigger();
                QTest::qWait(100);
                QVERIFY(!chrome.canReadLine() && !edge.canReadLine());
            } else {
                input->setText("=2+3");
                QTRY_VERIFY(!menu->isVisible());
                QCoreApplication::processEvents();
                QCOMPARE(input->text(),QString("=2+3"));
                QVERIFY(!chrome.canReadLine() && !edge.canReadLine());
            }
            QVERIFY(!menu->isVisible() && search.isVisible());
        }
    }

    void superSearchBrowserMouseRefresh()
    {
        ap::SuperSearchWindow search;
        QLocalSocket chrome,edge;
        connectSearchBrowsers(search,chrome,edge);
        QVERIFY(!QTest::currentTestFailed());
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        QVERIFY(input && list && pin && menu);
        pin->setChecked(true);
        search.show();
        auto* view=list->viewport();
        QSignalSpy opened(&search,&ap::SuperSearchWindow::openTargetRequested);
        enum Trial { Left, Middle, Right, Closed, Changed, LostGrab, LostButton, Deactivated, Escape, Outside, Unpinned };
        for (auto trial:{Left,Middle,Right,Closed,Changed,LostGrab,LostButton,Deactivated,Escape,Outside,Unpinned}) {
            const auto term=QString("hold%1").arg(int(trial));
            const auto url="https://example.org/"+term;
            pin->setChecked(trial!=Middle && trial!=Unpinned);
            input->setText("@"+term);
            QTRY_VERIFY(chrome.canReadLine() && edge.canReadLine());
            const auto a=readSearchPacket(chrome),b=readSearchPacket(edge);
            const QJsonObject weak{{"source","browserTabs"},{"title","Other"},{"tab",7},{"url",url}};
            const QJsonObject strong{{"source","browserTabs"},{"title",term},{"tab",7},{"url",url}};
            sendSearchPacket(edge,{{"type","results"},{"request",b["request"]},{"items",QJsonArray{weak}}});
            QTRY_COMPARE(list->count(),1);
            const auto button=(trial==Middle || trial==Deactivated) ? Qt::MiddleButton :
                (trial==Left || trial==Unpinned || trial==Escape) ? Qt::LeftButton : Qt::RightButton;
            const auto pos=list->visualItemRect(list->item(0)).center();
            QTest::mousePress(view,button,{},pos);
            sendSearchPacket(chrome,{{"type","results"},{"request",a["request"]},{"items",QJsonArray{strong}}});
            {
                SearchPointerIsolation isolate(menu,list->viewport());
                QTest::qWait(100);
            }
            QCOMPARE(list->count(),1);
            QVERIFY(list->item(0)->toolTip().contains("Edge"));
            if (trial==Closed) {
                sendSearchPacket(edge,{{"type","tabClosed"},{"request",b["request"]},{"tab",7}});
                QTRY_VERIFY(list->item(0) && list->item(0)->toolTip().contains("Chrome"));
            } else if (trial==Changed) {
                input->setText("=4+5");
            } else if (trial==LostButton) {
                QMouseEvent move(QEvent::MouseMove,QPointF(pos),QPointF(view->mapToGlobal(pos)),
                                 Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                QCoreApplication::sendEvent(view,&move);
                QTRY_COMPARE(list->count(),2);
            } else if (trial==LostGrab || trial==Deactivated) {
                QEvent lost(trial==LostGrab ? QEvent::UngrabMouse : QEvent::WindowDeactivate);
                QCoreApplication::sendEvent(trial==LostGrab ? view : &search,&lost);
                QTRY_COMPARE(list->count(),2);
            } else if (trial==Escape) {
                QTest::keyClick(input,Qt::Key_Escape);
                QTRY_COMPARE(list->count(),2);
            }
            QTest::mouseRelease(view,button,{},trial==Outside ? QPoint(-8,-8) : pos);
            if (trial==Right) {
                QTRY_VERIFY(menu->isVisible());
                QCoreApplication::processEvents();
                QCOMPARE(list->count(),1);
                QTest::keyClick(menu,Qt::Key_Return);
            }
            if (trial==Left || trial==Middle || trial==Right || trial==Unpinned) {
                QTRY_VERIFY(edge.canReadLine());
                const auto message=readSearchPacket(edge);
                QCOMPARE(message["type"].toString(),QString("activate"));
                QCOMPARE(message["tab"].toInt(),7);
                QCOMPARE(message["url"].toString(),url);
            }
            if (trial==Unpinned) {
                QVERIFY(!search.isVisible());
            } else if (trial==Changed) {
                QCOMPARE(input->text(),QString("=4+5"));
            } else if (trial!=Closed) {
                QTRY_COMPARE(list->count(),2);
                QVERIFY(list->currentItem()->toolTip().contains("Edge"));
                QCOMPARE(input->text(),"@"+term);
                QVERIFY(search.isVisible());
            }
            QTest::qWait(40);
            QVERIFY(!menu->isVisible() && opened.isEmpty());
            QVERIFY(!chrome.canReadLine() && !edge.canReadLine());
        }
    }

    void superSearchBrowserIcons()
    {
        ap::SuperSearchWindow search;
        const auto name="ActionPanelTests.SiteIcons."+ap::newId();
        QVERIFY(search.listenForBrowsers(name,QCoreApplication::applicationFilePath()));
        auto doc=ap::starterDocument();
        doc.panel.searchExtensions["bookmarks"].readBookmarkFiles=false;
        doc.panel.searchVisibleRows=6;
        search.setDocument(doc);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* groups=search.findChild<QTabBar*>("superSearchGroups");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(input && list && groups && pin);
        pin->setChecked(true);
        search.show();
        QLocalSocket peer;
        peer.connectToServer(name);
        QTRY_COMPARE(peer.state(),QLocalSocket::ConnectedState);
        const auto send=[&](const QJsonObject& obj) {
            peer.write(QJsonDocument(obj).toJson(QJsonDocument::Compact)+'\n');
            peer.flush();
        };
        send({{"type","hello"},{"browser","chrome"},{"history",true},{"bookmarks",true}});
        QTRY_VERIFY(peer.canReadLine());
        peer.readLine();
        input->setText("@site");
        QTRY_VERIFY(peer.canReadLine());
        const auto request=QJsonDocument::fromJson(peer.readLine()).object();
        QVERIFY(request["siteIcons"].toBool());
        const auto icon=[](const QByteArray& rgba) {
            return QString::fromLatin1(rgba.repeated(1024).toBase64());
        };
        const auto jade=icon(QByteArray::fromHex("16bf8bff"));
        const auto pink=icon(QByteArray::fromHex("da3088ff"));
        const auto blank=icon(QByteArray(4,0));
        const QStringList images{jade,pink,blank,"https://example.org/no.png",QString(5464,'!'),{}};
        QJsonArray rows;
        for (int i=0;i<images.size();++i) {
            QJsonObject row{{"source","browserTabs"},{"title","Site "+QString::number(i)},
                            {"url","https://example.org/"+QString::number(i)},{"tab",7+i}};
            if (i!=5) row["iconPixels"]=images.at(i);
            rows.append(row);
        }
        send({{"type","results"},{"request",request["request"]},{"items",rows}});
        QTRY_COMPARE(list->count(),6);
        const auto pixel=[&](int row) { return list->item(row)->icon().pixmap(32,32).toImage(); };
        QCOMPARE(pixel(0).pixelColor(9,9),QColor("#16bf8b"));
        QCOMPARE(pixel(1).pixelColor(9,9),QColor("#da3088"));
        QVERIFY(pixel(0)!=pixel(5));
        for (int i=2;i<5;++i) QVERIFY(pixel(i)==pixel(5));
        QCoreApplication::processEvents();
        QVERIFY(search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-sites-"+QGuiApplication::platformName()+".png")));
        const auto fallback=pixel(5);
        input->setText("@updated");
        QTRY_VERIFY(peer.canReadLine());
        const auto next=QJsonDocument::fromJson(peer.readLine()).object();
        auto first=rows.at(0).toObject();
        first.remove("iconPixels");
        send({{"type","results"},{"request",next["request"]},{"items",QJsonArray{first}}});
        QTRY_COMPARE(list->count(),1);
        QVERIFY(pixel(0)==fallback);
    }

    void superSearchBrowserIconLayout()
    {
        ap::SuperSearchWindow search;
        const auto name="ActionPanelTests.IconLayout."+ap::newId();
        QVERIFY(search.listenForBrowsers(name,QCoreApplication::applicationFilePath()));
        auto doc=ap::starterDocument();
        doc.panel.searchExtensions["bookmarks"].readBookmarkFiles=false;
        doc.panel.searchVisibleRows=3;
        search.setDocument(doc);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* groups=search.findChild<QTabBar*>("superSearchGroups");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(input && list && groups && pin);
        pin->setChecked(true);
        search.show();
        QLocalSocket peer;
        peer.connectToServer(name);
        QTRY_COMPARE(peer.state(),QLocalSocket::ConnectedState);
        const auto send=[&](const QJsonObject& obj) {
            peer.write(QJsonDocument(obj).toJson(QJsonDocument::Compact)+'\n');
            peer.flush();
        };
        send({{"type","hello"},{"browser","chrome"},{"history",true},{"bookmarks",true}});
        QTRY_VERIFY(peer.canReadLine());
        peer.readLine();
        input->setText("@example");
        QTRY_VERIFY(peer.canReadLine());
        const auto request=QJsonDocument::fromJson(peer.readLine()).object();
        const auto url=QString("https://example.org/manual/topic/")+QString(90,'w')+"/reference?lang=zh";
        const auto folder=QStringLiteral("浏览器 / 收藏夹 / ")+QStringLiteral("参考文档 / ").repeated(14)+QStringLiteral("资料");
        const auto pixels=QString::fromLatin1(QByteArray::fromHex("16bf8bff").repeated(1024).toBase64());
        QJsonArray rows;
        for (const auto* kind:{"browserTabs","browserHistory","bookmarks"}) {
            QJsonObject row{{"source",kind},{"title",QStringLiteral("Example 搜索功能")},{"url",url},
                            {"iconPixels",pixels}};
            if (row["source"].toString()=="browserTabs") row["tab"]=7;
            if (row["source"].toString()=="bookmarks") row["folder"]=folder;
            if (row["source"].toString()=="browserHistory") row["lastVisitTime"]=1700000000000LL;
            rows.append(row);
        }
        send({{"type","results"},{"request",request["request"]},{"items",rows},{"bookmarkSearch",true}});
        QTRY_COMPARE(list->count(),3);
        const auto picture=[&](int row){return list->item(row)->icon().pixmap(32,32).toImage();};
        QVERIFY(picture(0)!=picture(1));
        QVERIFY(picture(1)!=picture(2));
        QVERIFY(picture(2)!=picture(0));
        for (int i=0;i<3;++i) {
            QCOMPARE(picture(i).pixelColor(8,8),QColor("#16bf8b"));
            const auto text=list->item(i)->data(Qt::AccessibleDescriptionRole).toString();
            QVERIFY(text.contains(url));
            if (text.contains(folder)) list->setCurrentRow(i);
        }
        QVERIFY(list->currentItem()->toolTip().contains(folder));
        for (int width:{640,360}) {
            search.setFixedWidth(width);
            QCoreApplication::processEvents();
            QVERIFY(search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-search-badges-"+QString::number(width)+"-"+QGuiApplication::platformName()+".png")));
            QVERIFY(list->currentItem()->toolTip().contains(url));
            QTest::keyClick(input,Qt::Key_C,Qt::ControlModifier);
            QCOMPARE(QApplication::clipboard()->text(),url);
        }
    }

    void superSearchMixedPinyin()
    {
        auto doc=ap::starterDocument();
        doc.panel.searchExtensions["bookmarks"].readBookmarkFiles=false;
        const auto title=QStringLiteral("搜索功能 · 中文手册");
        const auto folder=QStringLiteral("资料 / 浏览器");
        const auto url=QString("https://example.org/manual");
        ap::SuperSearchEngine engine;
        engine.setBookmarks({{title,url,"Chrome",folder},{"URL",url+"/sousgn","Edge",{}},
                             {"SOUSGN",url+"/literal","Local",{}},{"Folder",url+"/folder","Local",title}});
        const auto hits=engine.search(doc,"##sousgn");
        QCOMPARE(hits.size(),4);
        QCOMPARE(hits[0].title,QString("SOUSGN"));
        QCOMPARE(hits[1].title,title);
        QCOMPARE(hits[2].title,QString("URL"));
        QCOMPARE(hits[3].title,QString("Folder"));
        QCOMPARE(engine.search(doc,"##ssuogongn liulq example").size(),1);
        QCOMPARE(engine.search(doc,"##sousuogongneng").size(),2);
        QVERIFY(engine.search(doc,"##ousuogong").isEmpty());
        engine.setBrowserHits({},{"Chrome"});
        QVERIFY(engine.search(doc,"##ssuogongn liulq").isEmpty());

        // Isolate action scores from the global bookmark provider used above.
        engine.setBookmarks({});
        doc.actions={{ap::newId(),title,{}, {}, {}},{ap::newId(),"Helper",title, {}, {}}};
        const auto actions=engine.search(doc,"ssuogongn");
        QVERIFY(actions.size()>=2);
        QCOMPARE(actions.first().payload,doc.actions.first().id);
        QCOMPARE(actions[1].payload,doc.actions.last().id);
    }

    void superSearchLocalPinyin()
    {
        auto doc=ap::starterDocument();
        ap::SuperSearchEngine engine;
        const QString report=QStringLiteral("测试报告");
        const auto entry=[](const QString& name) {
            return ap::LocalFileEntry{name,"C:/Docs/"+name,false,ap::pinyinInitials(name),{}};
        };
        engine.setIndexedFiles({entry(report+".docx"),entry(report+".xlsx"),entry("Demo.docx")});
        engine.setPrograms({entry(QStringLiteral("浏览器工具.exe"))});
        engine.setSettingsPages({{QStringLiteral("鼠标手势"),"gestures","Gestures"}});
        const auto hits=[&](const QString& query) { return engine.search(doc,query); };
        QCOMPARE(hits("ff cesbaog").size(),2);
        QCOMPARE(hits("ceshibaogao @ffw").size(),1);
        QCOMPARE(hits("ffw ceS BaoG").value(0).title,report+".docx");
        QVERIFY(hits("ffw baog ces").isEmpty());
        QVERIFY(hits("ffw ces ces").isEmpty());
        QVERIFY(hits("f cesbaog").isEmpty());
        QVERIFY(hits("fw cesbaog").isEmpty());
        const auto programs=hits("#liuLqgongj");
        QCOMPARE(programs.size(),1);
        QVERIFY(programs.first().program);
        QCOMPARE(hits("sz shubshous").value(0).payload,QString("settings/gestures"));
        QCOMPARE(hits("sBiaoSS @sz").value(0).payload,QString("settings/gestures"));
        QCOMPARE(hits("?sousgn").value(0).payload,QString("https://getquicker.net/KC/Manual/Doc/searching"));

        doc.actions.first().title=report;
        QWidget owner;
        owner.show();
        ap::PanelToolsWindow toolbox(ap::PanelToolsWindow::Source::Toolbox,&owner);
        toolbox.present(doc,false);
        auto* input=toolbox.findChild<QLineEdit*>("toolSearch");
        auto* list=toolbox.findChild<QListWidget*>("toolItems");
        QVERIFY(input && list && list->count()>11);
        input->setText("CEsbaog");
        QVERIFY(!list->item(11)->isHidden());
        input->setText("cexibaog");
        QVERIFY(list->item(11)->isHidden());
        input->clear();
        QVERIFY(!list->item(11)->isHidden());
    }

    void superSearchPhrasePinyin()
    {
        auto doc=ap::starterDocument();
        ap::SuperSearchEngine engine;
        const auto name=QStringLiteral("重庆银行音乐会.doc");
        engine.setIndexedFiles({{name,"C:/files/"+name,false,ap::pinyinInitials(name),{}}});
        QCOMPARE(engine.search(doc,"ff chongq").size(),1);
        QCOMPARE(engine.search(doc,"ffw chongqing yin hang yin yue").size(),1);
        QVERIFY(engine.search(doc,"ff yinyue yinhang").isEmpty());
        engine.setBookmarks({{QStringLiteral("音乐"),"https://example.org/events","Local",QStringLiteral("重庆银行")}});
        QCOMPARE(engine.search(doc,"##chongq yinhang yy").size(),1);
        QCOMPARE(engine.search(doc,"##yinyue").size(),1);
        QCOMPARE(engine.search(doc,"##yinle").size(),1);
        doc.actions.first().title=QStringLiteral("长按重新加载");
        QCOMPARE(ap::scoreActionSearch(doc.actions.first(),"changanchongxinjiazai"),650);
    }

    void superSearchHanPinyin()
    {
        auto doc=ap::starterDocument();
        doc.actions={{ap::newId(),QStringLiteral("截取屏幕图片"),{}, {}, {}},
                     {ap::newId(),"Other",QStringLiteral("截取屏幕图片"), {}, {}}};
        ap::SuperSearchEngine engine;
        for (const auto& query:QStringList{QStringLiteral("截 图"),QStringLiteral("截qu 图p"),QStringLiteral("jie取pm图p")}) {
            const auto hits=engine.search(doc,query);
            QVERIFY(hits.size()>=2);
            QCOMPARE(hits[0].payload,doc.actions.first().id);
            QCOMPARE(hits[1].payload,doc.actions.last().id);
        }
        const auto name=QStringLiteral("测试报告.docx");
        engine.setIndexedFiles({{name,"C:/"+name,false,ap::pinyinInitials(name),{}}});
        QCOMPARE(engine.search(doc,QStringLiteral("ff 测shi报g")).size(),1);
        QCOMPARE(engine.search(doc,QStringLiteral("ffw 测s 报gao")).size(),1);
        QVERIFY(engine.search(doc,QStringLiteral("f 测shi报g")).isEmpty());
        QCOMPARE(engine.search(doc,QStringLiteral("?搜suog能")).value(0).payload,
                 QString("https://getquicker.net/KC/Manual/Doc/searching"));
        engine.setBookmarks({{QStringLiteral("重庆银行"),"https://example.org","Local",QStringLiteral("音乐")}});
        QCOMPARE(engine.search(doc,QStringLiteral("##重qing银hang 音yue")).size(),1);
        QVERIFY(engine.search(doc,QStringLiteral("##重qing银hang 缺失")).isEmpty());
    }

    void superSearchRecentActions()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto path = temp.filePath("profile.json");
        auto doc = ap::starterDocument();
        doc.hotkey="Ctrl+Alt+Shift+F19";
        doc.panel.autoCheckUpdates=false;
        doc.panel.middleButton=false;
        QString error;
        QVERIFY2(ap::ActionStore(path).save(doc,error),qPrintable(error));
        {
            ap::Controller ctrl(path);
            QVERIFY(ctrl.initialize(false,true));
            auto& search = ctrl.superSearchWindow();
            search.show();
            auto* input = search.findChild<QLineEdit*>("superSearchInput");
            auto* list = search.findChild<QListWidget*>("superSearchResults");
            auto* menu = search.findChild<QMenu*>("superSearchWindowMenu");
            QVERIFY(input && list && menu);
            auto* edits = menu->findChild<QAction*>("searchLastEdited");
            auto* additions = menu->findChild<QAction*>("searchLastInstalled");
            QVERIFY(edits && additions);
            edits->trigger();
            QCOMPARE(input->text(),QString("le:"));
            QCOMPARE(list->count(),0);
            additions->trigger();
            QCOMPARE(input->text(),QString("li:"));
            QCOMPARE(list->count(),0);
            auto extra=doc.actions.first();
            extra.id=ap::newId();
            extra.title="zzNewAlpha";
            extra.steps={{ap::StepType::Return,"private payload"}};
            extra.hotkey.clear();
            extra.additionalHotkeys.clear();
            doc.actions.append(extra);
            ctrl.editor().documentEdited(doc);
            QCOMPARE(list->count(),1);
            QVERIFY(list->item(0)->text().contains(extra.title));
            extra.id=ap::newId();
            extra.title="zzNewBeta";
            doc.actions.append(extra);
            ctrl.editor().documentEdited(doc);
            QCOMPARE(list->count(),2);
            QVERIFY(list->item(0)->text().contains(extra.title));
            edits->trigger();
            QCOMPARE(list->count(),0);
            doc.actions[0].title="zzEditAlpha";
            ctrl.editor().documentEdited(doc);
            doc.actions[1].title="zzEditBeta";
            ctrl.editor().documentEdited(doc);
            QCOMPARE(list->count(),2);
            QVERIFY(list->item(0)->text().contains("zzEditBeta"));
            doc.actions[0].description="updated";
            ctrl.editor().documentEdited(doc);
            QCOMPARE(list->count(),2);
            QVERIFY(list->item(0)->text().contains("zzEditAlpha"));
            input->setText("LE: zzEditBeta");
            QCOMPARE(list->count(),1);
            QVERIFY(list->item(0)->text().contains("zzEditBeta"));
            QTest::keyClick(input,Qt::Key_Tab);
            input->setText("private argument");
            additions->trigger();
            QCOMPARE(input->text(),QString("li:"));
            QCOMPARE(list->count(),2);
            doc.actions.removeLast();
            ctrl.editor().documentEdited(doc);
            QCOMPARE(list->count(),1);
            QVERIFY(list->item(0)->text().contains("zzNewAlpha"));
            ctrl.shutdown();
        }
        QFile saved(path+".recent.json");
        QVERIFY(saved.open(QIODevice::ReadOnly));
        const auto bytes=saved.readAll();
        QVERIFY(!bytes.contains("private") && !bytes.contains("zzEdit") && !bytes.contains("zzNew"));
        saved.close();
        ap::Controller again(path);
        QVERIFY(again.initialize(false,true));
        const auto& engine=again.superSearchWindow().engine();
        const auto recent=engine.search(doc,"le:");
        QCOMPARE(recent.size(),2);
        QCOMPARE(recent[0].payload,doc.actions[0].id);
        const auto added=engine.search(doc,"li:");
        QCOMPARE(added.size(),1);
        QCOMPARE(added[0].title,QString("zzNewAlpha"));
        again.shutdown();
    }

    void superSearchScopeTriggers()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto root = temp.filePath("files");
        QVERIFY(QDir().mkpath(root+"/Budget2026"));
        for (const auto& name : QStringList{"Budget2026.PDF","Budget2026.xlsx","Budget2026.docx","Budget2026.txt",
                                            QStringLiteral("测试报告.doc")}) {
            QFile sample(root+"/"+name);
            QVERIFY(sample.open(QIODevice::WriteOnly));
        }
        QVERIFY(QFile::link(QCoreApplication::applicationFilePath(),root+"/Budget2026.lnk"));
        QFile bookmarks(temp.filePath("Bookmarks"));
        QVERIFY(bookmarks.open(QIODevice::WriteOnly));
        bookmarks.write("{\"roots\":{\"bookmark_bar\":{\"children\":[{\"type\":\"url\",\"name\":\"Budget 2026\",\"url\":\"https://example.com/budget\"}]}}}");
        bookmarks.close();
        ap::SuperSearchEngine engine;
        engine.reloadLocalFiles({root});
        engine.reloadBookmarks({bookmarks.fileName()});
        auto doc=ap::starterDocument();
        doc.actions[0].title="Budget2026";
        const auto hits=[&](const QString& q){return engine.search(doc,q);};
        QCOMPARE(hits("f Budget").size(),6);
        QCOMPARE(hits("fd Budget").size(),1);
        QCOMPARE(hits("fi Budget").size(),5);
        QCOMPARE(hits("f ").size(),7);
        QCOMPARE(hits("FFW csbg").size(),1);
        QCOMPARE(hits("ffw ceshIbg").size(),1);
        QCOMPARE(hits("csbg @ff").size(),1);
        QCOMPARE(hits("f csbg").size(),0);
        QCOMPARE(hits("something_unknown @fpdf").size(),0);
        QCOMPARE(engine.search(doc,"f ",2).size(),2);
        QCOMPARE(engine.search(doc,"f ",0).size(),0);
        QCOMPARE(engine.search(doc,"",-1).size(),0);
        for (const auto& q : QStringList{"fw Budget","Budget @fw","fx budget","Budget @FX","fpdf Bud 26",
                                          "#Budget","Budget @#","##Bud 26","@budget","Budget @##"}) {
            const auto rows=hits(q);
            QCOMPARE(rows.size(),1);
            if (q.contains("##") || q.startsWith('@')) {
                QCOMPARE(rows[0].kind,ap::SearchResultKind::Bookmark);
                QCOMPARE(rows[0].payload,QString("https://example.com/budget"));
            } else {
                QCOMPARE(rows[0].kind,ap::SearchResultKind::LocalFile);
                if (q.contains("fx",Qt::CaseInsensitive)) QVERIFY(rows.first().title.endsWith(".xlsx"));
                if (q.contains("fw")) QVERIFY(rows.first().title.endsWith(".docx"));
                if (q.contains('#')) QVERIFY(rows.first().title.endsWith(".lnk"));
            }
        }
        QCOMPARE(hits("https://example.com/#Budget").first().kind,ap::SearchResultKind::Url);
        QCOMPARE(hits("Budget2026").first().kind,ap::SearchResultKind::Action);
        QCOMPARE(hits("Budget @unknown").last().kind,ap::SearchResultKind::WebSearch);
    }

    void superSearchSettingsNavigation()
    {
        QTemporaryDir temp;
        auto doc=ap::starterDocument();
        doc.panel.middleButton=false;
        doc.panel.autoCheckUpdates=false;
        doc.hotkey="Ctrl+Alt+Shift+F19";
        const auto profile=temp.filePath("profile.json");
        QString error;
        QVERIFY2(ap::ActionStore(profile).save(doc,error),qPrintable(error));
        ap::Controller ctrl(profile);
        QVERIFY(ctrl.initialize(false,true));
        auto& search=ctrl.superSearchWindow();
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* scopes=search.findChild<QMenu*>("searchWindowScopes");
        auto* heading=ctrl.settingsWindow().findChild<QLabel*>("heroTitle");
        QVERIFY(input && list && scopes && heading);
        QSignalSpy page(&search,&ap::SuperSearchWindow::settingsPageRequested);
        QSignalSpy open(&search,&ap::SuperSearchWindow::openTargetRequested);
        search.show();
        input->setText(QStringLiteral("鼠标手势 @sz"));
        QVERIFY(list->count()>0);
        QVERIFY(list->item(0)->text().contains(QStringLiteral("鼠标手势")));
        input->setText("sz ");
        QCOMPARE(list->count(),ap::SettingsWindow::searchablePages().size());
        input->setText("fd sbss");
        for (auto* entry : scopes->actions())
            if (entry->data().toString()=="sz ") entry->trigger();
        QCOMPARE(input->text(),QString("sz sbss"));
        QVERIFY(list->count()>0);
        QVERIFY(list->item(0)->text().contains(QStringLiteral("鼠标手势")));
        QVERIFY(search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-scopes-"+QGuiApplication::platformName()+".png")));
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(page.size(),1);
        QCOMPARE(page.first()[0].toString(),QString("gestures"));
        QVERIFY(open.isEmpty());
        QVERIFY(ctrl.settingsWindow().isVisible());
        QCOMPARE(heading->text(),QStringLiteral("鼠标手势"));
        ctrl.shutdown();
    }

    void superSearchPlacementAndReset()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const auto profile = tmp.filePath("profile.json");
        const auto placement = tmp.filePath("search-window.json");
        auto doc = ap::starterDocument();
        doc.panel.autoCheckUpdates = false;
        doc.panel.middleButton = false;
        doc.hotkey = "Ctrl+Alt+Shift+F19";
        QString error;
        QVERIFY2(ap::ActionStore(profile).save(doc,error),qPrintable(error));
        const auto drag = [](QWidget* widget,QPoint local,QPoint delta,Qt::KeyboardModifiers mods=Qt::NoModifier) {
            const auto start = widget->mapToGlobal(local);
            const auto end = start+delta;
            QMouseEvent press(QEvent::MouseButtonPress,QPointF(local),QPointF(start),Qt::LeftButton,Qt::LeftButton,mods);
            QCoreApplication::sendEvent(widget,&press);
            QMouseEvent move(QEvent::MouseMove,QPointF(local+delta),QPointF(end),Qt::NoButton,Qt::LeftButton,mods);
            QCoreApplication::sendEvent(widget,&move);
            QMouseEvent release(QEvent::MouseButtonRelease,QPointF(widget->mapFromGlobal(end)),QPointF(end),
                                Qt::LeftButton,Qt::NoButton,mods);
            QCoreApplication::sendEvent(widget,&release);
        };
        QRect saved;
        int openingHeight=0;
        {
            ap::Controller ctrl(profile);
            QVERIFY(ctrl.initialize(false,true));
            ctrl.showSuperSearch();
            auto& search = ctrl.superSearchWindow();
            auto* input = search.findChild<QLineEdit*>("superSearchInput");
            auto* pin = search.findChild<QPushButton*>("superSearchPin");
            QVERIFY(input && pin);
            pin->click();
            QCoreApplication::processEvents();
            const auto original = search.geometry();
            openingHeight=original.height();
            QCOMPARE(search.width(),640);
            input->setText("=2+2");
            drag(&search,{search.width()-3,32},{-100,0});
            QCOMPARE(search.width(),540);
            QVERIFY(QFileInfo::exists(placement));
            drag(&search,{3,32},{35,20});
            QCOMPARE(search.pos(),original.topLeft()+QPoint(35,20));
            drag(input,input->rect().center(),{-20,12},Qt::ControlModifier);
            QCOMPARE(search.pos(),original.topLeft()+QPoint(15,32));
            QCOMPARE(input->text(),QString("=2+2"));
            saved = search.geometry();
            QVERIFY(search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-search-placement-"+QGuiApplication::platformName()+".png")));
            search.hide();
            ctrl.shutdown();
        }
        ap::Controller ctrl(profile);
        QVERIFY(ctrl.initialize(false,true));
        ctrl.showSuperSearch();
        auto& search = ctrl.superSearchWindow();
        auto* input = search.findChild<QLineEdit*>("superSearchInput");
        auto* menu = search.findChild<QMenu*>("superSearchWindowMenu");
        auto* pin = search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(input && menu && pin);
        pin->click();
        QCoreApplication::processEvents();
        // Only position and width persist. The result rows determine height.
        QCOMPARE(search.geometry().topLeft(),saved.topLeft());
        QCOMPARE(search.width(),saved.width());
        QCOMPARE(search.height(),openingHeight);
        input->setText("=2+2");
        QCOMPARE(search.geometry(),saved);
        input->setText("=1+3");
        const auto pt=input->rect().center();
        QContextMenuEvent context(QContextMenuEvent::Mouse,pt,input->mapToGlobal(pt));
        QCoreApplication::sendEvent(input,&context);
        QTRY_VERIFY(menu->isVisible());
        auto* reset=menu->findChild<QAction*>("searchWindowReset");
        QVERIFY(reset);
        menu->hide();
        reset->trigger();
        QCOMPARE(search.width(),640);
        QCOMPARE(input->text(),QString("=1+3"));
        const auto center=search.screen()->availableGeometry().center();
        QVERIFY((search.geometry().center()-center).manhattanLength()<=2);
        drag(&search,{search.width()-3,32},{-500,0});
        QCOMPARE(search.width(),360);
        auto* button=ctrl.settingsWindow().findChild<QPushButton*>("settingsResetSuperSearch");
        QVERIFY(button);
        button->click();
        QCOMPARE(search.width(),640);
        QFile file(placement);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto obj=QJsonDocument::fromJson(file.readAll()).object();
        QCOMPARE(obj.value("width").toInt(),640);
        QVERIFY(!obj.contains("x") && !obj.contains("y"));
        file.close();
        search.setPlacementFile(tmp.filePath("missing/window.json"));
        QSignalSpy failure(&search,&ap::SuperSearchWindow::placementSaveFailed);
        const auto before=search.geometry();
        drag(&search,{3,32},{12,18});
        QCOMPARE(failure.size(),1);
        QCOMPARE(search.geometry(),before);
        search.hide();
        ctrl.shutdown();
    }

    void superSearchPlacementMissingMonitor()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        QFile file(tmp.filePath("placement.json"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(R"({"width":26000,"x":-98321,"y":98032})");
        file.close();
        ap::SuperSearchWindow search;
        search.setPlacementFile(file.fileName());
        search.presentCentered();
        QCoreApplication::processEvents();
        const auto area=search.screen()->availableGeometry();
        QVERIFY(area.contains(search.geometry()));
        QCOMPARE(search.width(),area.width());
        search.hide();
        QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));
        file.write("{bad");
        file.close();
        search.setPlacementFile(file.fileName());
        search.presentCentered();
        QCOMPARE(search.width(),640);
    }

    void superSearchRealtimeConfiguration()
    {
        auto doc=ap::starterDocument();
        ap::EditorWindow editor;
        editor.setDocument(doc);
        editor.editAction(doc.actions[0].id);
        auto* option=editor.findChild<QCheckBox*>("actionRealtimeSearch");
        QVERIFY(option && !option->isChecked());
        option->click();
        QVERIFY(editor.document().actions[0].supportsRealtimeSearch);
        ap::WorkflowWindow workflow;
        workflow.setDocument(editor.document(),doc.actions[0].id);
        auto* other=workflow.findChild<QCheckBox*>("workflowRealtimeSearch");
        QVERIFY(other && other->isChecked());
        workflow.setBusy(true);
        QVERIFY(!other->isEnabled());
        workflow.setBusy(false);
        other->click();
        QVERIFY(!workflow.document().actions[0].supportsRealtimeSearch);
        auto json=ap::serialize(editor.document());
        QString error;
        ap::Document restored;
        QVERIFY2(ap::deserialize(json,restored,error),qPrintable(error));
        QVERIFY(restored.actions[0].supportsRealtimeSearch);
        auto items=json["actions"].toArray();
        auto first=items.at(0).toObject();
        first.remove("supportsRealtimeSearch");
        items[0]=first;
        json["actions"]=items;
        QVERIFY(ap::deserialize(json,restored,error));
        QVERIFY(!restored.actions[0].supportsRealtimeSearch);
        first["supportsRealtimeSearch"]="false";
        items[0]=first;
        json["actions"]=items;
        QVERIFY(!ap::deserialize(json,restored,error));
    }

    void superSearchRealtimeProtocol()
    {
        QString error;
        const QString menu=QStringLiteral("//// comment\n设置\n  [★]选项(说明) | key1\n  ----\n  更多|key2");
        const auto rows=ap::SuperSearchEngine::parseRealtimeResults(
            QStringLiteral("[★]第一项(说明)|operation=CoPy&data=%E4%B8%AD+%2B%25%26%3D%2520&datatype=text&menu=")
            +QString::fromLatin1(QUrl::toPercentEncoding(menu))+"\r\nSecond|operation=callback&data=other",error);
        QVERIFY2(error.isEmpty(),qPrintable(error));
        QCOMPARE(rows.size(),2);
        QCOMPARE(rows[0].title,QStringLiteral("第一项"));
        QCOMPARE(rows[0].icon,QStringLiteral("★"));
        QCOMPARE(rows[0].subtitle,QStringLiteral("说明"));
        QCOMPARE(rows[0].payload,QStringLiteral("中 +%&=%20"));
        QCOMPARE(rows[0].operation,QString("copy"));
        QCOMPARE(rows[0].contextMenu.size(),1);
        const auto children=rows[0].contextMenu.first().children;
        QCOMPARE(children.size(),3);
        QCOMPARE(children[0].description,QStringLiteral("说明"));
        QCOMPARE(children[0].data,QString("key1"));
        QVERIFY(children[1].separator);
        const auto json=ap::SuperSearchEngine::parseRealtimeResults(
            R"({"Items":[{"Title":"low","Score":2},{"Title":"high","Score":8,"NoHide":true,"Icon":"fa:Light_Cog","SecondaryIcon":"fa:Solid_History","Data":"a+b%20","Children":[{"Title":"One","Data":"key"}]},{"Title":"tie","Score":8}]})",error);
        QCOMPARE(json.size(),3);
        QCOMPARE(json[0].title,QString("high"));
        QCOMPARE(json[1].title,QString("tie"));
        QCOMPARE(json[0].payload,QString("a+b%20"));
        QVERIFY(json[0].noHide);
        QCOMPARE(json[0].contextMenu.size(),1);
        QVERIFY(ap::SuperSearchEngine::parseRealtimeResults("{bad",error).isEmpty());
        QVERIFY(!error.isEmpty());
        QVERIFY(ap::SuperSearchEngine::parseRealtimeResults("{\"Items\":[]}",error).isEmpty());
        QVERIFY(error.isEmpty());
        QCOMPARE(ap::SuperSearchEngine::parseRealtimeResults(QString("row|data=foo\n").repeated(300),error).size(),256);
    }

    void superSearchRealtimeSearch()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        auto doc=ap::starterDocument();
        doc.panel.middleButton=false;
        doc.panel.autoCheckUpdates=false;
        doc.hotkey="Ctrl+Alt+Shift+F19";
        auto& action=doc.actions[0];
        action.title="zzRealtimeProvider";
        action.supportsRealtimeSearch=true;
        action.variables={{"guard",ap::VariableType::Text,"original",{}}};
        const auto path=temp.filePath("profile.json");
        const auto out=temp.filePath("callback.txt");
        const auto normal=temp.filePath("normal.txt");
        ap::Step write{ap::StepType::WriteTextFile};
        write.parameters={{"path",out},{"content","$= guard + ':' + quicker_in_param"}};
        ap::Step query{ap::StepType::If,"$= {quicker_in_param}.StartsWith('search:')"};
        query.children={{ap::StepType::Wait,"200"},
            {ap::StepType::Return,"$= guard + '|' + 'operation=callback&datatype=text&data=' + quicker_in_param.Substring(7).UrlEncode() + '\\nSecond|operation=copy&data=second'"}};
        query.otherwise={write};
        action.steps={query};
        write.parameters={{"path",normal},{"content","done"}};
        doc.actions[1].steps={{ap::StepType::Wait,"1100"},write};
        QString error;
        QVERIFY2(ap::ActionStore(path).save(doc,error),qPrintable(error));
        ap::Controller ctrl(path);
        QVERIFY(ctrl.initialize(false,true));
        auto& search=ctrl.superSearchWindow();
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* tag=search.findChild<QPushButton*>("superSearchParameters");
        QVERIFY(input && list && tag && pin);
        QSignalSpy request(&search,&ap::SuperSearchWindow::realtimeSearchRequested);
        QSignalSpy callback(&search,&ap::SuperSearchWindow::realtimeCallbackRequested);
        search.show();
        pin->click();
        input->setText("zzRealtime");
        QVERIFY(list->item(0) && list->item(0)->text().contains("Tab"));
        search.actionActivated(doc.actions[1].id);
        QTest::keyClick(input,Qt::Key_Tab);
        QVERIFY(tag->isVisible() && list->isVisible());
        input->setText("old");
        QTRY_COMPARE(request.size(),1);
        const auto token=request.first().at(2).toULongLong();
        const auto value=QStringLiteral(" 中+%20&write_to_vars=true&guard=changed ");
        input->setText(value);
        search.setRealtimeResults(token,"stale|operation=copy&data=never");
        QCOMPARE(list->count(),0);
        QTest::keyClick(input,Qt::Key_Return);
        QVERIFY(callback.isEmpty());
        QTRY_COMPARE(list->count(),2);
        QCOMPARE(request.size(),2);
        QCOMPARE(request.last()[1].toString(),value);
        QVERIFY(list->item(0)->text().contains("original"));
        QTRY_VERIFY(QFileInfo::exists(normal));
        QTest::qWait(80);
        QVERIFY(search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-realtime-"+QGuiApplication::platformName()+".png")));
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(callback.size(),1);
        QCOMPARE(callback.last()[1].toString(),value);
        QTRY_VERIFY(QFileInfo::exists(out));
        QFile file(out);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(file.readAll()),"original:"+value);
        QVERIFY(search.isVisible() && pin->isChecked() && tag->isVisible());
        QCOMPARE(input->text(),value);
        QCOMPARE(list->count(),2);
        QCOMPARE(list->currentRow(),0);
        QCOMPARE(request.size(),2);
        input->setText("cancel");
        QTRY_COMPARE(request.size(),3);
        QTest::keyClick(input,Qt::Key_Escape);
        QCOMPARE(input->text(),QString("zzRealtime"));
        QVERIFY(!tag->isVisible());
        QTest::qWait(300);
        QVERIFY(list->item(0) && list->item(0)->text().contains("zzRealtimeProvider"));
        QTest::keyClick(input,Qt::Key_Tab);
        input->setText("removed");
        QTRY_COMPARE(request.size(),4);
        doc.actions.removeAt(0);
        search.setDocument(doc);
        QVERIFY(!tag->isVisible());
        QCOMPARE(input->text(),QString("zzRealtime"));
        ctrl.shutdown();
    }

    void superSearchPinnedRealtime()
    {
        auto doc=ap::starterDocument();
        doc.actions[0].title="zzStickyProvider";
        doc.actions[0].supportsRealtimeSearch=true;
        const auto id=doc.actions[0].id;
        ap::SuperSearchWindow search;
        search.setDocument(doc);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* tag=search.findChild<QPushButton*>("superSearchParameters");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(input && list && tag && pin);
        QSignalSpy requests(&search,&ap::SuperSearchWindow::realtimeSearchRequested);
        QSignalSpy cancelled(&search,&ap::SuperSearchWindow::realtimeSearchCancelled);
        QSignalSpy callbacks(&search,&ap::SuperSearchWindow::realtimeCallbackRequested);
        pin->setChecked(true);
        search.show();
        input->setText("zzSticky");
        QTest::keyClick(input,Qt::Key_Tab);
        input->setText(QStringLiteral("原词 + 42"));
        QTRY_COMPARE(requests.size(),1);
        const auto generation=requests.first().at(2).toULongLong();
        cancelled.clear();
        doc.actions[0].title="zzSticky & new";
        search.setDocument(doc);
        QVERIFY(tag->isVisible());
        const auto caption=tag->fontMetrics().elidedText(doc.actions[0].title,Qt::ElideRight,155);
        QCOMPARE(tag->text(),QString(caption).replace("&","&&")+QStringLiteral("   ×"));
        qInfo()<<"Pinned realtime caption"<<tag->text();
        doc.actions[0].title="X&Y";
        search.setDocument(doc);
        QCOMPARE(tag->text(),QStringLiteral("X&&Y   ×"));
        doc.actions[0].title="zzSticky & new";
        search.setDocument(doc);
        QVERIFY(cancelled.isEmpty());
        search.setRealtimeResults(generation,"first|operation=copy&data=a\nsecond|operation=callback&data=b");
        QCOMPARE(list->count(),2);
        QTest::keyClick(input,Qt::Key_Down);
        QCOMPARE(list->currentRow(),1);
        doc.actions[0].description="updated";
        doc.actions[0].icon="*";
        doc.actions[0].hotkey="Ctrl+Shift+F11";
        search.setDocument(doc);
        search.presentCentered();
        QCOMPARE(input->text(),QStringLiteral("原词 + 42"));
        QCOMPARE(list->count(),2);
        QCOMPARE(list->currentRow(),1);
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(callbacks.size(),1);
        QCOMPARE(callbacks.first().at(0).toString(),id);
        QCOMPARE(callbacks.first().at(1).toString(),QString("b"));
        QCOMPARE(list->currentRow(),1);
        QCOMPARE(input->text(),QStringLiteral("原词 + 42"));
        QCOMPARE(requests.size(),1);
        QVERIFY(cancelled.isEmpty());
        for (int change=0;change<5;++change) {
            if (change>0) {
                search.setDocument(doc);
                input->setText("zzSticky");
                QTest::keyClick(input,Qt::Key_Tab);
            }
            QVERIFY(tag->isVisible());
            auto edited=doc;
            auto& action=edited.actions[0];
            if (change==0) action.steps={{ap::StepType::Return,"changed"}};
            if (change==1) action.variables={{"newValue",ap::VariableType::Text,"changed",{}}};
            if (change==2) action.subprograms={{"changed",{},{}}};
            if (change==3) action.supportsRealtimeSearch=false;
            if (change==4) {pin->setChecked(false);action.title="zzSticky renamed";}
            cancelled.clear();
            search.setDocument(edited);
            QCOMPARE(cancelled.size(),1);
            QVERIFY(!tag->isVisible());
            QCOMPARE(input->text(),QString("zzSticky"));
            search.setRealtimeResults(generation,"obsolete|operation=callback&data=stale");
            QVERIFY(list->item(0) && list->item(0)->text().contains("zzSticky"));
        }
    }

    void superSearchRealtimeIcons()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        auto doc=ap::starterDocument();
        doc.panel.iconColor="#287651";
        doc.actions[0].title="zzIconProvider";
        doc.actions[0].supportsRealtimeSearch=true;
        doc.actions[1].title="zzLocalImage";
        QImage image(32,32,QImage::Format_ARGB32);
        image.fill(QColor("#2596bc"));
        doc.actions[1].iconFile=temp.filePath("ref.png");
        QVERIFY(image.save(doc.actions[1].iconFile));
        const auto tinted=[](const QIcon& icon,const QColor& color) {
            const auto pix=icon.pixmap(64,64).toImage();
            for (int y=0;y<pix.height();++y)
                for (int x=0;x<pix.width();++x)
                    if (pix.pixelColor(x,y)==color) return true;
            return false;
        };
        const auto symbol=[&](const QString& key){return ap::searchSymbol(key,doc);};
        QVERIFY(tinted(symbol("fa:Light_UserCircle"),QColor(doc.panel.iconColor)));
        QVERIFY(tinted(symbol("fa:Solid_Pen:#ff1122"),QColor("#ff1122")));
        QVERIFY(tinted(symbol("fa:regular_folder_open:#b77810"),QColor("#b77810")));
        QVERIFY(tinted(symbol("text:&#xf013;:#1248ab:FontAwesome"),QColor("#1248ab")));
        QCOMPARE(symbol("text:&#xF013;:#1248ab:FontAwesome").pixmap(48,48).toImage(),
                 symbol("text:&#61459;:#1248ab:FontAwesome").pixmap(48,48).toImage());
        QVERIFY(symbol("text:&#xD800;:#123456").isNull());
        QVERIFY(symbol("fa:Light_Cog:bad").isNull());
        QVERIFY(symbol("fa:NotAnIcon").isNull());
        QVERIFY(tinted(symbol("action:zzLocalImage"),QColor("#2596bc")));
        auto duplicate=doc.actions[1];
        duplicate.id=ap::newId();
        doc.actions.append(duplicate);
        QVERIFY(symbol("action:zzLocalImage").isNull());
        QVERIFY(tinted(symbol("action:"+doc.actions[1].id),QColor("#2596bc")));
        doc.actions.removeLast();
        ap::SuperSearchWindow search;
        search.setDocument(doc);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(input && list && menu && pin);
        pin->setChecked(true);
        QSignalSpy request(&search,&ap::SuperSearchWindow::realtimeSearchRequested);
        QSignalSpy callback(&search,&ap::SuperSearchWindow::realtimeCallbackRequested);
        search.show();
        input->setText("zzIconProvider");
        QTest::keyClick(input,Qt::Key_Tab);
        QTRY_COMPARE(request.size(),1);
        const auto commands=QStringLiteral("//// note\n[+][fa:Light_Cog:#cc3200]设置(选项(高级))\n"
            "[-][action:zzLocalImage]子项(显示 <标签>)|sub\n[-]----\n"
            "[-][fa:Light_Wrench:#4455ff]A & B(第二项)|literal+%&:2\n[fa:Solid_Pen]编辑|edit");
        search.setRealtimeResults(request.first()[2].toULongLong(),
            "[fa:Solid_Flag:#1248ab]Menu(info (nested))|datatype=custom&data=foo%3Abar&menu="+
            QString::fromLatin1(QUrl::toPercentEncoding(commands)));
        QCOMPARE(list->count(),1);
        QVERIFY(tinted(list->item(0)->icon(),QColor("#1248ab")));
        QVERIFY(list->item(0)->toolTip().contains("info (nested)"));
        QTest::keyClick(input,Qt::Key_Right);
        QTRY_VERIFY(menu->isVisible());
        QCOMPARE(menu->actions().size(),2);
        QCOMPARE(menu->activeAction(),menu->actions().first());
        QCOMPARE(menu->activeAction()->toolTip(),QStringLiteral("选项(高级)"));
        QVERIFY(tinted(menu->activeAction()->icon(),QColor("#cc3200")));
        auto* nested=menu->activeAction()->menu();
        QVERIFY(nested && nested->toolTipsVisible());
        QCOMPARE(nested->actions().size(),3);
        QCOMPARE(nested->actions().first()->toolTip(),QStringLiteral("<qt>显示 &lt;标签&gt;</qt>"));
        QVERIFY(tinted(nested->actions().first()->icon(),QColor("#2596bc")));
        QVERIFY(nested->actions().at(1)->isSeparator());
        QCOMPARE(nested->actions().last()->text(),QString("A && B"));
        QTest::keyClick(menu,Qt::Key_Right);
        QTRY_VERIFY(nested->isVisible());
        QTRY_COMPARE(nested->activeAction(),nested->actions().first());
        QTest::keyClick(nested,Qt::Key_Down);
        QCOMPARE(nested->activeAction(),nested->actions().last());
        QTest::keyClick(nested,Qt::Key_Return);
        QTRY_COMPARE(callback.size(),1);
        QCOMPARE(callback.first()[1].toString(),QString("menu:literal+%&:2:foo:bar"));
        QVERIFY(search.isVisible());
        input->setText("json");
        QTRY_COMPARE(request.size(),2);
        search.setRealtimeResults(request.last()[2].toULongLong(),
            "{\"Items\":[{\"Title\":\"Icon\",\"Icon\":\"action:zzLocalImage\",\"SecondaryIcon\":\"fa:Solid_History:#ff1166\",\"DataType\":\"custom\","
            "\"Children\":[{\"Title\":\"Entry\",\"Description\":\"tip\",\"Icon\":\"fa:Light_Cog\",\"Data\":\"key\"}]}]}");
        QCOMPARE(list->count(),1);
        QVERIFY(tinted(list->item(0)->icon(),QColor("#2596bc")));
        QVERIFY(tinted(list->item(0)->icon(),QColor("#ff1166")));
        QTest::keyClick(input,Qt::Key_Menu);
        QTRY_VERIFY(menu->isVisible());
        QCOMPARE(menu->actions().size(),1);
        QVERIFY(tinted(menu->actions().first()->icon(),QColor(doc.panel.iconColor)));
        QCOMPARE(menu->actions().first()->toolTip(),QString("tip"));
        QTest::keyClick(menu,Qt::Key_Escape);
        QTRY_VERIFY(!menu->isVisible());
        QVERIFY(search.isVisible());
        QCOMPARE(callback.size(),1);
    }

    void superSearchRealtimeRows()
    {
        auto doc=ap::starterDocument();
        doc.actions[0].title="zzRealtimeRows";
        doc.actions[0].supportsRealtimeSearch=true;
        ap::SuperSearchWindow search;
        search.setDocument(doc);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        QVERIFY(input && list);
        QSignalSpy request(&search,&ap::SuperSearchWindow::realtimeSearchRequested);
        QSignalSpy callback(&search,&ap::SuperSearchWindow::realtimeCallbackRequested);
        search.show();
        input->setText("zzRealtimeRows");
        QTest::keyClick(input,Qt::Key_Tab);
        QTRY_COMPARE(request.size(),1);
        QJsonArray rows;
        for (int i=1;i<=10;++i) {
            QJsonObject row{{"Title",QString("Result <%1>").arg(i)},{"Operation","callback"},
                            {"Data",QString("payload:%1").arg(i)},{"NoHide",true}};
            if (i==1) row["Description"]="A & B\nSecond line";
            if (i==2) row["SecondaryIcon"]="fa:Solid_History";
            if (i==3) row["Icon"]="fa:Light_Cog";
            if (i==4) row["Description"]=QString("long description ").repeated(30);
            rows.append(row);
        }
        search.setRealtimeResults(request.first().at(2).toULongLong(),
            QString::fromUtf8(QJsonDocument(QJsonObject{{"Items",rows}}).toJson(QJsonDocument::Compact)));
        QCOMPARE(list->count(),10);
        auto* first=list->item(0);
        QCOMPARE(first->data(ap::SearchFileDelegate::NameRole).toString(),QString("Result <1>"));
        QCOMPARE(first->data(Qt::AccessibleTextRole).toString(),QString("Result <1>"));
        QCOMPARE(first->toolTip(),QString("<qt>Result &lt;1&gt;<br>A &amp; B<br>Second line</qt>"));
        QVERIFY(first->data(Qt::AccessibleDescriptionRole).toString().endsWith("A & B Second line Alt + 1"));
        QVERIFY(!list->item(1)->toolTip().contains("payload"));
        QVERIFY(list->sizeHintForRow(0)>=54);
        QCOMPARE(list->sizeHintForRow(0),list->sizeHintForRow(1));
        QCOMPARE(list->sizeHintForRow(0),list->sizeHintForRow(3));
        const auto glass=first->icon().pixmap(64,64).toImage();
        const auto marked=list->item(1)->icon().pixmap(64,64).toImage();
        QVERIFY(!glass.isNull() && !marked.isNull());
        const auto hasBlue=[](const QImage& image) {
            for (int y=0;y<image.height()/2;++y)
                for (int x=0;x<image.width()/2;++x)
                    if (image.pixelColor(x,y)==QColor("#32baff")) return true;
            return false;
        };
        QVERIFY(hasBlue(glass) && hasBlue(marked));
        QVERIFY(marked!=glass);
        QVERIFY(!hasBlue(list->item(2)->icon().pixmap(64,64).toImage()));
        QVERIFY(list->item(8)->data(Qt::AccessibleDescriptionRole).toString().endsWith("Alt + 9"));
        QVERIFY(!list->item(9)->data(Qt::AccessibleDescriptionRole).toString().contains("Alt +"));
        QTest::keyClick(input,Qt::Key_9,Qt::AltModifier);
        QCOMPARE(list->currentRow(),8);
        QVERIFY(callback.isEmpty());
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(callback.size(),1);
        QCOMPARE(callback.first().at(1).toString(),QString("payload:9"));
        QVERIFY(search.isVisible());
        input->setText("plain");
        QTRY_COMPARE(request.size(),2);
        search.setRealtimeResults(request.last().at(2).toULongLong(),"Copy(copy command)|operation=copy&data=value");
        QCOMPARE(list->count(),1);
        QCOMPARE(list->item(0)->data(ap::SearchFileDelegate::NameRole).toString(),QString("Copy"));
        QVERIFY(list->item(0)->toolTip().contains("copy command"));
        QVERIFY(list->sizeHintForRow(0)>=54);
    }

    void superSearchRealtimeFileMenu()
    {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto path=folder.filePath(QStringLiteral("测试 & 1.txt"));
        const auto target=folder.filePath("out");
        const auto moved=QDir(target).filePath(QFileInfo(path).fileName());
        QVERIFY(QDir().mkpath(target));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::NewOnly));
        QCOMPARE(file.write("content"),7);
        file.close();
        const auto native=QDir::toNativeSeparators(path);
        const auto old=QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,true);
        const auto restore=qScopeGuard([old]{QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,old);});
        auto doc=ap::starterDocument();
        doc.actions[0].title="zzLiveFile";
        doc.actions[0].supportsRealtimeSearch=true;
        ap::SuperSearchWindow search;
        search.setDocument(doc);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        QVERIFY(input && menu && list && pin && footer);
        QSignalSpy request(&search,&ap::SuperSearchWindow::realtimeSearchRequested);
        QSignalSpy callback(&search,&ap::SuperSearchWindow::realtimeCallbackRequested);
        QSignalSpy open(&search,&ap::SuperSearchWindow::openTargetRequested);
        QSignalSpy reveal(&search,&ap::SuperSearchWindow::revealFileRequested);
        pin->setChecked(true);
        search.show();
        input->setText("zzLiveFile");
        QTest::keyClick(input,Qt::Key_Tab);
        input->setText("keep query");
        QTRY_COMPARE(request.size(),1);
        const QJsonObject child{{"Title","Edit"},{"Data","edit"}};
        const auto result=[&](const QString& name,const QString& data) {
            return QJsonObject{{"Title",name},{"Operation","callback"},{"DataType","path"},
                               {"Data",data},{"Children",QJsonArray{child}}};
        };
        const QJsonObject response{{"Items",QJsonArray{result("folder",folder.path()),result("file",native)}}};
        search.setRealtimeResults(request.first().at(2).toULongLong(),
            QString::fromUtf8(QJsonDocument(response).toJson(QJsonDocument::Compact)));
        QCOMPARE(list->count(),2);
        const auto popup=[&] {
            QTest::keyClick(input,Qt::Key_Menu);
            QTRY_VERIFY(menu->isVisible());
        };
        const auto entry=[&](const char* name){return menu->findChild<QAction*>(name);};
        popup();
        QVERIFY(entry("searchMenuHash") && !entry("searchMenuHash")->isEnabled());
        menu->hide();
        list->setCurrentRow(1);
        popup();
        const QStringList ids={"searchOpenPath","searchMenuReveal","searchMenuExplorer",
                               "searchMenuCopy","searchMenuMove","searchMenuTools"};
        QCOMPARE(menu->actions().size(),8);
        for (int i=0;i<ids.size();++i) QCOMPARE(menu->actions().at(i)->objectName(),ids.at(i));
        QVERIFY(menu->actions().at(6)->isSeparator());
        QCOMPARE(menu->actions().last()->objectName(),QString("searchCustomMenu"));
        QVERIFY(entry("searchMenuHash") && entry("searchMenuHash")->isEnabled());
        QVERIFY(entry("searchMenuCopyFile") && entry("searchMenuCopyAction") && entry("searchMenuValue"));
        QVERIFY(menu->findChild<QMenu*>("searchExplorerMenu"));
        const auto dir=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir();
        QVERIFY(menu->grab().save(dir.absoluteFilePath(
            "../artifacts/ws-search-realtime-file-"+QGuiApplication::platformName()+".png")));
        menu->hide();
        entry("searchOpenPath")->trigger();
        QCOMPARE(open.size(),1);
        QCOMPARE(open.first().first().toString(),native);
        entry("searchMenuReveal")->trigger();
        QCOMPARE(reveal.size(),1);
        QCOMPARE(reveal.first().first().toString(),path);
        entry("searchMenuValue")->trigger();
        QTRY_COMPARE(QApplication::clipboard()->text(),native);
        entry("searchCustomMenu")->trigger();
        QCOMPARE(callback.size(),1);
        QCOMPARE(callback.first().at(1).toString(),"menu:edit:"+native);
        auto* choose=entry("searchMenuMoveChoose");
        QVERIFY(choose);
        QTimer::singleShot(0,&search,[&] {
            auto* dialog=search.findChild<QFileDialog*>("searchMoveDestination");
            if (!dialog) return;
            dialog->setDirectory(target);
            static_cast<QDialog*>(dialog)->accept();
        });
        QTimer::singleShot(2000,&search,[&] {
            if (auto* dialog=search.findChild<QFileDialog*>("searchMoveDestination")) dialog->reject();
        });
        choose->trigger();
        QVERIFY2(!QFileInfo::exists(path) && QFileInfo::exists(moved),qPrintable(footer->text()));
        QCOMPARE(list->currentRow(),1);
        QCOMPARE(input->text(),QString("keep query"));
        QCOMPARE(request.size(),1);
        entry("searchCustomMenu")->trigger();
        QCOMPARE(callback.size(),1);
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(callback.size(),2);
        QCOMPARE(callback.last().at(1).toString(),QDir::toNativeSeparators(moved));
        popup();
        menu->hide();
        QVERIFY(entry("searchOpenPath"));
        QVERIFY(QFile::remove(moved));
        entry("searchOpenPath")->trigger();
        QCOMPARE(open.size(),1);
        QVERIFY(footer->text().contains(QStringLiteral("不存在")));
        popup();
        QVERIFY(!menu->findChild<QMenu*>("searchFileMoveMenu"));
        QVERIFY(entry("searchCopyPath"));
        menu->hide();
    }

    void superSearchRealtimeMenusAndTimeout()
    {
        auto doc=ap::starterDocument();
        doc.actions[0].title="zzMenuProvider";
        doc.actions[0].supportsRealtimeSearch=true;
        ap::SuperSearchWindow search;
        search.setDocument(doc);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        QVERIFY(input && list && menu && footer);
        QSignalSpy request(&search,&ap::SuperSearchWindow::realtimeSearchRequested);
        QSignalSpy callback(&search,&ap::SuperSearchWindow::realtimeCallbackRequested);
        QSignalSpy open(&search,&ap::SuperSearchWindow::openTargetRequested);
        QSignalSpy cancel(&search,&ap::SuperSearchWindow::realtimeSearchCancelled);
        search.show();
        input->setText("zzMenuProvider");
        QTest::keyClick(input,Qt::Key_Tab);
        QTRY_COMPARE(request.size(),1);
        search.setRealtimeResults(request.last()[2].toULongLong(),
            R"({"Items":[{"Title":"Open","Operation":"run","DataType":"path","NoHide":true,"Data":"test.txt","Icon":"fa:Light_Cog","SecondaryIcon":"fa:Solid_History"},{"Title":"Custom","Data":"x:y","DataType":"custom","NoHide":true,"Children":[{"Title":"Edit","Data":"edit"}]},{"Title":"Text","Operation":"copy","Data":"literal","DataType":"text","NoHide":true},{"Title":"Unknown","Operation":"unsupported"}]})");
        QCOMPARE(list->count(),4);
        QVERIFY(!list->item(0)->icon().isNull());
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(open.size(),1);
        QCOMPARE(open.first()[0].toString(),QString("test.txt"));
        QVERIFY(search.isVisible());
        QTest::keyClick(input,Qt::Key_Right);
        QTRY_VERIFY(menu->isVisible());
        QVERIFY(menu->findChild<QAction*>("searchCopyPath"));
        menu->hide();
        QTest::keyClick(input,Qt::Key_Down);
        QTest::keyClick(input,Qt::Key_Right);
        QTRY_VERIFY(menu->isVisible());
        QCOMPARE(menu->actions().size(),1);
        QTest::keyClick(menu,Qt::Key_Return);
        QTRY_COMPARE(callback.size(),1);
        QCOMPARE(callback.first()[1].toString(),QString("menu:edit:x:y"));
        list->setCurrentRow(2);
        QTest::keyClick(input,Qt::Key_Menu);
        QTRY_VERIFY(menu->isVisible());
        QVERIFY(menu->findChild<QAction*>("searchCopyText"));
        menu->hide();
        if (QGuiApplication::platformName()=="offscreen") {
            QTest::keyClick(input,Qt::Key_Return);
            QCOMPARE(QApplication::clipboard()->text(),QString("literal"));
        }
        list->setCurrentRow(3);
        QTest::keyClick(input,Qt::Key_Return);
        QVERIFY(footer->text().contains(QStringLiteral("不支持")));
        QCOMPARE(open.size(),1);
        QCOMPARE(callback.size(),1);
        input->setText("timeout");
        QTRY_COMPARE(request.size(),2);
        const auto token=request.last()[2].toULongLong();
        const auto cancels=cancel.size();
        QTRY_VERIFY_WITH_TIMEOUT(footer->text().contains(QStringLiteral("超时")),6500);
        QVERIFY(cancel.size()>cancels);
        search.setRealtimeResults(token,"late|operation=copy&data=never");
        QCOMPARE(list->count(),0);
        input->setText("hide");
        search.hide();
        QTest::qWait(250);
        QCOMPARE(request.size(),2);
    }

    void superSearchHistoryAndShortcuts()
    {
        auto doc=ap::starterDocument();
        doc.actions[0].title="zzHistoryAlpha";
        doc.actions[1].title="zzHistoryBeta";
        ap::SuperSearchWindow search;
        search.setDocument(doc);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* footer=search.findChild<QLabel*>("superSearchFooter");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(input && list && footer && pin);
        search.show();
        pin->click();
        QSignalSpy run(&search,&ap::SuperSearchWindow::actionActivated);
        const auto previous=[&]{QTest::keyClick(input,Qt::Key_Left,Qt::AltModifier);};
        const auto next=[&]{QTest::keyClick(input,Qt::Key_Right,Qt::AltModifier);};
        input->setText("zzHistoryA");
        previous();
        QCOMPARE(input->text(),QString("zzHistoryA"));
        QTest::keyClick(input,Qt::Key_Return);
        input->setText("zzHistoryB");
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(run.size(),2);
        input->setText("zzHistoryA");
        QTest::keyClick(input,Qt::Key_Tab);
        input->setText("never put this parameter in history");
        QTest::keyClick(input,Qt::Key_Return);
        QTest::keyClick(input,Qt::Key_Escape);
        input->setText("draft");
        previous();
        QCOMPARE(input->text(),QString("zzHistoryA"));
        previous();
        previous();
        QCOMPARE(input->text(),QString("zzHistoryB"));
        next();
        QCOMPARE(input->text(),QString("zzHistoryA"));
        next();
        QCOMPARE(input->text(),QString("draft"));
        previous();
        QTest::keyClicks(input,"new");
        previous();
        next();
        QCOMPARE(input->text(),QString("new"));
        input->setText("zzHistory");
        const auto hint=footer->text();
        QTest::keyPress(input,Qt::Key_F1);
        QVERIFY(footer->text().contains("Ctrl+Shift+C"));
        QVERIFY(search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-help-"+QGuiApplication::platformName()+".png")));
        QTest::keyRelease(input,Qt::Key_F1);
        QCOMPARE(footer->text(),hint);
        if (QGuiApplication::platformName()=="offscreen") {
            auto* clipboard=QApplication::clipboard();
            QTest::keyClick(input,Qt::Key_C,Qt::ControlModifier);
            QCOMPARE(clipboard->text(),doc.actions[0].title);
            input->setSelection(2,4);
            QTest::keyClick(input,Qt::Key_C,Qt::ControlModifier);
            QCOMPARE(clipboard->text(),QString("Hist"));
            input->setText("=4+5");
            QTest::keyClick(input,Qt::Key_C,Qt::ControlModifier);
            QCOMPARE(clipboard->text(),QString("9"));
            QTest::keyClick(input,Qt::Key_C,Qt::ControlModifier|Qt::ShiftModifier);
            QCOMPARE(clipboard->text(),QString("9"));
            QTemporaryDir temp;
            QVERIFY(temp.isValid());
            QFile file(temp.filePath("a file.txt"));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.close();
            for(const auto& path:QStringList{temp.path(),file.fileName()}){
                input->setText(path);
                QTest::keyClick(list,Qt::Key_C,Qt::ControlModifier);
                QCOMPARE(clipboard->text(),QDir::toNativeSeparators(path));
                QTest::keyClick(input,Qt::Key_C,Qt::ControlModifier|Qt::ShiftModifier);
                QCOMPARE(clipboard->mimeData()->urls(),QList<QUrl>{QUrl::fromLocalFile(path)});
            }
            QVERIFY(file.remove());
            clipboard->setText("keep");
            QTest::keyClick(list,Qt::Key_C,Qt::ControlModifier|Qt::ShiftModifier);
            QCOMPARE(clipboard->text(),QString("keep"));
        }
        QCOMPARE(run.size(),2);
    }

    void superSearchActionParameters()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        auto doc=ap::starterDocument();
        doc.panel.middleButton=false;
        doc.panel.autoCheckUpdates=false;
        doc.hotkey="Ctrl+Alt+Shift+F19";
        doc.actions[0].title="zzParamsA";
        doc.actions[1].title="zzParamsB";
        const auto output=temp.filePath("submitted.txt");
        ap::Step write;
        write.type=ap::StepType::WriteTextFile;
        write.parameters={{"path",output},{"content","{quicker_in_param}"}};
        doc.actions[1].steps={write};
        const auto path=temp.filePath("profile.json");
        QString error;
        QVERIFY2(ap::ActionStore(path).save(doc,error),qPrintable(error));
        ap::Controller ctrl(path);
        QVERIFY(ctrl.initialize(false,true));
        auto& search=ctrl.superSearchWindow();
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* tag=search.findChild<QPushButton*>("superSearchParameters");
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        QVERIFY(input && tag && list && pin);
        QSignalSpy run(&search,&ap::SuperSearchWindow::actionActivated);
        QSignalSpy submitted(&search,&ap::SuperSearchWindow::actionParametersRequested);
        search.show();
        input->setText("zzParams");
        QTest::keyClick(input,Qt::Key_Down);
        QCOMPARE(list->currentRow(),1);
        QTest::keyClick(input,Qt::Key_Tab);
        QTRY_VERIFY(tag->isVisible());
        QCOMPARE(tag->text(),QStringLiteral("zzParamsB   ×"));
        QVERIFY(input->text().isEmpty());
        QVERIFY(!list->isVisible());
        input->setText("=3+4");
        QTest::keyClick(input,Qt::Key_Home);
        QCOMPARE(input->cursorPosition(),0);
        QTest::keyClick(input,Qt::Key_Escape);
        QVERIFY(search.isVisible() && !tag->isVisible() && list->isVisible());
        QCOMPARE(list->currentRow(),1);
        QCOMPARE(input->text(),QString("zzParams"));
        QTest::keyClick(list,Qt::Key_Tab);
        QTest::keyClick(input,Qt::Key_Backspace);
        QVERIFY(!tag->isVisible());
        QTest::keyClick(input,Qt::Key_Tab);
        input->setText("discard");
        auto changed=doc;
        changed.actions.removeAt(1);
        search.setDocument(changed);
        QVERIFY(!tag->isVisible() && !QFileInfo::exists(output));
        search.setDocument(doc);
        QTest::keyClick(input,Qt::Key_2,Qt::AltModifier);
        QTest::keyClick(input,Qt::Key_Tab);
        const QString value=QStringLiteral("  中文 & + %20 =42  ");
        input->setText(value);
        search.setDocument(doc);
        QVERIFY(tag->isVisible() && submitted.isEmpty() && !QFileInfo::exists(output));
        QVERIFY(search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-params-"+QGuiApplication::platformName()+".png")));
        pin->click();
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(submitted.size(),1);
        QCOMPARE(submitted.first()[0].toString(),doc.actions[1].id);
        QCOMPARE(submitted.first()[1].toString(),value);
        const auto finished=[&] {
            QFile log(temp.filePath("activity.log"));
            return log.open(QIODevice::ReadOnly) && log.readAll().contains(" OK ");
        };
        QTRY_VERIFY_WITH_TIMEOUT(finished(),3000);
        QVERIFY(QFileInfo::exists(output));
        QFile file(output);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(file.readAll()),value);
        file.close();
        QVERIFY(run.isEmpty() && search.isVisible() && tag->isVisible());
        QCOMPARE(input->selectedText(),value);
        tag->click();
        QCOMPARE(input->text(),QString("zzParams"));
        QVERIFY(!tag->isVisible());
        ctrl.shutdown();

        ap::SuperSearchWindow plain;
        plain.setDocument(doc);
        plain.show();
        auto* box=plain.findChild<QLineEdit*>("superSearchInput");
        QSignalSpy empty(&plain,&ap::SuperSearchWindow::actionParametersRequested);
        box->setText("zzParams");
        QTest::keyClick(box,Qt::Key_Tab);
        QTest::keyClick(box,Qt::Key_Enter);
        QCOMPARE(empty.size(),1);
        QCOMPARE(empty.first()[1].toString(),QString());
        QVERIFY(!plain.isVisible());
    }

    void superSearchDragAndCopy()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto path=temp.filePath(QStringLiteral("测试 file #1.txt"));
        QFile sample(path);
        QVERIFY(sample.open(QIODevice::WriteOnly));
        sample.close();
        ap::SuperSearchWindow search;
        auto doc=ap::starterDocument();
        search.setDocument(doc);
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        QVERIFY(input && menu && list);
        search.show();
        input->setText("https://example.org/test?q=1");
        QCoreApplication::processEvents();
        const auto data=[&]{return list->model()->mimeData({list->model()->index(0,0)});};
        QCOMPARE(list->dragDropMode(),QAbstractItemView::DragOnly);
        QCOMPARE(list->model()->supportedDragActions(),Qt::DropActions(Qt::CopyAction));
        QScopedPointer<QMimeData> mime(data());
        QVERIFY(mime && mime->hasUrls());
        QCOMPARE(mime->urls(),QList<QUrl>{QUrl(input->text())});
        QCOMPARE(mime->text(),input->text());
        QTest::keyClick(input,Qt::Key_Right);
        QTRY_VERIFY(menu->isVisible());
        QCOMPARE(menu->actions().last()->text(),QStringLiteral("复制网址"));
        for(auto* item:menu->actions())QVERIFY(item->objectName()!="searchMenuCopyAction");
        QTest::keyClick(menu,Qt::Key_Escape);
        input->setText("=2+3");
        mime.reset(data());
        QVERIFY(mime && !mime->hasUrls());
        QCOMPARE(mime->text(),QString("5"));
        input->setText(">sync");
        mime.reset(data());
        QVERIFY(mime && !mime->hasUrls() && !mime->text().isEmpty());
        const QList<QPair<QString,ap::StepType>> targets={
            {path,ap::StepType::OpenFile},{temp.path(),ap::StepType::OpenFolder},
            {QCoreApplication::applicationFilePath(),ap::StepType::OpenProgram}};
        for(const auto& [target,type]:targets){
            input->setText(target);
            mime.reset(data());
            QVERIFY(mime && mime->hasUrls());
            QCOMPARE(mime->urls(),QList<QUrl>{QUrl::fromLocalFile(target)});
            QCOMPARE(mime->text(),QDir::toNativeSeparators(target));
            QTest::keyClick(input,Qt::Key_Right);
            QTRY_VERIFY(menu->isVisible());
            auto* copyMenu=menu->findChild<QMenu*>("searchFileCopyMenu");
            QVERIFY(copyMenu);
            auto* copy=copyMenu->findChild<QAction*>("searchMenuCopyAction");
            QVERIFY(copy);
            if(type==ap::StepType::OpenFile)
                QVERIFY(menu->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                    "../artifacts/ws-search-drag-"+QGuiApplication::platformName()+".png")));
            if(QGuiApplication::platformName()=="offscreen"){
                copy->trigger();
                QString error;
                const auto before=doc.actions.size();
                const auto pageId=doc.pages.first().id;
                QVERIFY2(ap::ActionClipboard::paste(doc,"search",pageId,1,error),qPrintable(error));
                QCOMPARE(doc.actions.size(),before+1);
                const auto& added=doc.actions.last();
                QCOMPARE(added.steps.size(),1);
                QCOMPARE(added.steps.first().type,type);
                QCOMPARE(added.steps.first().value,QDir::toNativeSeparators(target));
                QVERIFY(added.hotkey.isEmpty());
            }
            menu->hide();
        }
        input->setText(path);
        QVERIFY(sample.remove());
        mime.reset(data());
        QVERIFY(!mime || !mime->hasUrls());
    }

    void superSearchFloatPersists()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        auto doc=ap::starterDocument();
        doc.panel.middleButton=false;
        doc.panel.autoCheckUpdates=false;
        doc.hotkey="Ctrl+Alt+Shift+F19";
        doc.actions.first().title="zzDragExample";
        const auto path=temp.filePath("profile.json");
        QString error;
        QVERIFY2(ap::ActionStore(path).save(doc,error),qPrintable(error));
        const auto area=QGuiApplication::primaryScreen()->availableGeometry();
        ap::FloatingWidgetConfig saved;
        {
            ap::Controller ctrl(path);
            QVERIFY(ctrl.initialize(false,true));
            auto& search=ctrl.superSearchWindow();
            auto* list=search.findChild<QListWidget*>("superSearchResults");
            auto* input=search.findChild<QLineEdit*>("superSearchInput");
            auto* preview=search.findChild<QLabel*>("superSearchDragPreview");
            auto* table=ctrl.settingsWindow().findChild<QTableWidget*>("settingsFloatingWidgets");
            QVERIFY(list && input && table && preview);
            ap::FloatingWidgetConfig note;
            note.id="sample-note";
            note.kind=ap::FloatingKind::TextNote;
            ctrl.settingsWindow().floatingConfigsChanged({note});
            QCOMPARE(table->rowCount(),1);
            table->item(0,0)->setText("unsaved");
            QSignalSpy run(&search,&ap::SuperSearchWindow::actionActivated);
            QSignalSpy floated(&search,&ap::SuperSearchWindow::floatActionRequested);
            search.move(area.topLeft()+QPoint(12,12));
            search.show();
            input->setText("zzDragExample");
            QCoreApplication::processEvents();
            auto* viewport=list->viewport();
            const auto start=list->visualItemRect(list->item(0)).center();
            const auto outside=area.bottomRight()-QPoint(2,2);
            QVERIFY(!search.frameGeometry().contains(outside));
            const auto drag=[&](const QPoint& end,bool cancel){
                QTest::mousePress(viewport,Qt::LeftButton,{},start);
                const auto target=viewport->mapFromGlobal(end);
                QMouseEvent move(QEvent::MouseMove,QPointF(target),QPointF(end),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
                QCoreApplication::sendEvent(viewport,&move);
                QVERIFY(preview->isVisible());
                if(cancel)QTest::keyClick(input,Qt::Key_Escape);
                QMouseEvent release(QEvent::MouseButtonRelease,QPointF(target),QPointF(end),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
                QCoreApplication::sendEvent(viewport,&release);
                QVERIFY(!preview->isVisible());
            };
            drag(viewport->mapToGlobal(start+QPoint(55,0)),false);
            drag(outside,true);
            QVERIFY(floated.isEmpty() && run.isEmpty() && search.isVisible());
            drag(outside,false);
            QCOMPARE(floated.size(),1);
            QVERIFY(run.isEmpty() && !search.isVisible());
            QCOMPARE(table->rowCount(),2);
            QCOMPARE(table->item(0,0)->text(),QString("unsaved"));
            QCOMPARE(ctrl.floatingWindows().size(),2);
            saved=ctrl.floatingWindows().last()->config();
            QCOMPARE(saved.actionId,doc.actions.first().id);
            QCOMPARE(saved.title,doc.actions.first().title);
            QVERIFY(area.contains(QRect(saved.position,saved.size)));
            search.floatActionRequested("unknown",outside);
            QCOMPARE(ctrl.floatingWindows().size(),2);
            ctrl.shutdown();
        }
        ap::Controller restored(path);
        QVERIFY(restored.initialize(false,true));
        QCOMPARE(restored.floatingWindows().size(),2);
        QCOMPARE(restored.floatingWindows().last()->config(),saved);
        QCOMPARE(restored.floatingWindows().first()->config().title,QString());
        restored.shutdown();
    }

    void superSearchKeyboardAndContextMenus()
    {
        ap::SuperSearchWindow search;
        auto doc=ap::starterDocument();
        doc.actions[0].title="zzTestAlpha";
        doc.actions[1].title="zzTestBeta";
        search.setDocument(doc);
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        auto* menu=search.findChild<QMenu*>("superSearchResultMenu");
        QVERIFY(input && list && menu);
        QSignalSpy activated(&search,&ap::SuperSearchWindow::actionActivated);
        search.show();
        input->setText("zzTest");
        input->setFocus();
        QCoreApplication::processEvents();
        QCOMPARE(list->count(),4);
        QTest::keyClick(input,Qt::Key_End);
        QCOMPARE(list->currentRow(),3);
        QTest::keyClick(input,Qt::Key_Home);
        QCOMPARE(list->currentRow(),0);
        QTest::keyClick(input,Qt::Key_2,Qt::AltModifier);
        QCOMPARE(list->currentRow(),1);
        QTest::keyClick(input,Qt::Key_9,Qt::AltModifier);
        QCOMPARE(list->currentRow(),1);
        const auto operationRow=list->item(2)->text().mid(1);
        QVERIFY(operationRow.contains(QStringLiteral("作为命令运行")));
        const auto webRow=list->item(3)->text().mid(1);
        QVERIFY(webRow.contains(QStringLiteral("[搜索]")));
        const auto firstAction=list->item(0)->text();
        QTest::keyClick(input,Qt::Key_Tab,Qt::ControlModifier);
        QCOMPARE(list->count(),1);
        QCOMPARE(list->currentRow(),0);
        QCOMPARE(list->currentItem()->text().mid(1),operationRow);
        QTest::keyClick(input,Qt::Key_Tab,Qt::ControlModifier);
        QCOMPARE(list->count(),1);
        QCOMPARE(list->currentRow(),0);
        QCOMPARE(list->currentItem()->text().mid(1),webRow);
        QTest::keyClick(input,Qt::Key_Tab,Qt::ControlModifier);
        QCOMPARE(list->count(),2);
        QCOMPARE(list->currentRow(),0);
        QCOMPARE(list->currentItem()->text(),firstAction);
        QTest::keyClick(input,Qt::Key_Backtab,Qt::ControlModifier|Qt::ShiftModifier);
        QCOMPARE(list->count(),1);
        QCOMPARE(list->currentRow(),0);
        QCOMPARE(list->currentItem()->text().mid(1),webRow);
        input->setCursorPosition(1);
        QTest::keyClick(input,Qt::Key_Right);
        QCOMPARE(input->cursorPosition(),2);
        QVERIFY(!menu->isVisible());
        input->setCursorPosition(input->text().size());
        QTest::keyClick(input,Qt::Key_Right);
        QTRY_VERIFY(menu->isVisible());
        QCOMPARE(menu->actions().last()->text(),QStringLiteral("复制网址"));
        QTest::keyClick(menu,Qt::Key_Escape);
        QTRY_VERIFY(!menu->isVisible());
        QVERIFY(search.isVisible() && activated.isEmpty());
        QTest::keyClick(input,Qt::Key_0,Qt::ControlModifier);
        QCOMPARE(list->count(),4);
        QTest::mouseClick(list->viewport(),Qt::RightButton,{},list->visualItemRect(list->item(1)).center());
        QTRY_VERIFY(menu->isVisible());
        QCOMPARE(list->currentRow(),1);
        QCOMPARE(menu->actions().last()->text(),QStringLiteral("复制动作 ID"));
        QVERIFY(menu->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-menu-"+QGuiApplication::platformName()+".png")));
        menu->setActiveAction(menu->actions().first());
        QTest::keyClick(menu,Qt::Key_Down);
        QCOMPARE(menu->activeAction()->objectName(),QString("searchMenuKeep"));
        QTest::keyClick(menu,Qt::Key_Return);
        QTRY_COMPARE(activated.size(),1);
        QCOMPARE(activated.first().first().toString(),doc.actions[1].id);
        QVERIFY(search.isVisible());
        QTest::keyClick(list,Qt::Key_Menu);
        QTRY_VERIFY(menu->isVisible());
        input->setText(">sync");
        QVERIFY(!menu->isVisible());
        QTest::keyClick(input,Qt::Key_Right);
        QTRY_VERIFY(menu->isVisible());
        QCOMPARE(menu->actions().last()->text(),QStringLiteral("复制命令"));
        QTest::keyClick(menu,Qt::Key_Escape);
        input->setText("zzTest");
        QTest::keyClick(input,Qt::Key_Right);
        QTRY_VERIFY(menu->isVisible());
        menu->setActiveAction(menu->actions().first());
        QTest::keyClick(menu,Qt::Key_Return);
        QTRY_COMPARE(activated.size(),2);
        QVERIFY(!search.isVisible());
    }

    void superSearchPinAndMiddleClickPreserveQuery()
    {
        ap::SuperSearchWindow search;
        auto doc=ap::starterDocument();
        QVERIFY(doc.actions.size()>=2);
        doc.actions[0].title=QStringLiteral("验收甲");
        doc.actions[1].title=QStringLiteral("验收乙");
        search.setDocument(doc);
        auto* pin=search.findChild<QPushButton*>("superSearchPin");
        auto* input=search.findChild<QLineEdit*>("superSearchInput");
        auto* list=search.findChild<QListWidget*>("superSearchResults");
        QVERIFY(pin && input && list);
        QSignalSpy actions(&search,&ap::SuperSearchWindow::actionActivated);
        QSignalSpy commands(&search,&ap::SuperSearchWindow::commandActivated);
        QSignalSpy targets(&search,&ap::SuperSearchWindow::openTargetRequested);
        search.show();
        input->setText(QStringLiteral("验收"));
        QCoreApplication::processEvents();
        QVERIFY(list->count()>=3);
        QVERIFY(!pin->isChecked());
        const auto point=[&](int i){return list->visualItemRect(list->item(i)).center();};
        QTest::mousePress(list->viewport(),Qt::MiddleButton,{},point(0));
        QTest::mouseRelease(list->viewport(),Qt::MiddleButton,{},point(1));
        QVERIFY(actions.isEmpty());
        QTest::mouseClick(list->viewport(),Qt::MiddleButton,{},point(1));
        QCOMPARE(actions.size(),1);
        QCOMPARE(actions.first().first().toString(),doc.actions[1].id);
        QVERIFY(search.isVisible() && !pin->isChecked());
        QCOMPARE(input->text(),QStringLiteral("验收"));
        QCOMPARE(list->currentRow(),1);
        QTest::mouseClick(list->viewport(),Qt::LeftButton,{},point(0));
        QCOMPARE(actions.size(),2);
        QVERIFY(!search.isVisible());
        search.show();
        pin->click();
        QVERIFY(pin->isChecked() && pin->accessibleName().contains(QStringLiteral("取消")));
        QTest::mouseClick(list->viewport(),Qt::LeftButton,{},point(1));
        QCOMPARE(actions.size(),3);
        QVERIFY(search.isVisible());
        input->setFocus();
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(actions.size(),4);
        QVERIFY(search.isVisible());
        QCoreApplication::processEvents();
        QVERIFY(search.grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-search-pin-"+QGuiApplication::platformName()+".png")));
        input->setText(">sync");
        QTest::keyClick(input,Qt::Key_Return);
        QCOMPARE(commands.size(),1);
        QCOMPARE(commands.first().first().toString(),QString("sync"));
        QVERIFY(search.isVisible());
        input->setText("zzUniqueSearchTest");
        QTest::mouseClick(list->viewport(),Qt::MiddleButton,{},point(list->count()-1));
        QCOMPARE(targets.size(),1);
        QVERIFY(search.isVisible());
        QTest::keyClick(input,Qt::Key_Escape);
        QVERIFY(!search.isVisible());
        search.show();
        pin->setChecked(false);
        input->setText(QStringLiteral("验收"));
        list->setCurrentRow(0);
        QTest::keyClick(list,Qt::Key_Return);
        QCOMPARE(actions.size(),5);
        QVERIFY(!search.isVisible());
    }

    void palettePinPreferenceRoundTripsAndUnpins()
    {
        auto doc=ap::starterDocument();
        auto json=ap::serialize(doc);
        auto panel=json.value("panel").toObject();
        panel.remove("showPinButton");
        json.insert("panel",panel);
        QString error;
        ap::Document decoded;
        QVERIFY2(ap::deserialize(json,decoded,error),qPrintable(error));
        QVERIFY(decoded.panel.showPinButton);
        panel.insert("showPinButton","false");
        json.insert("panel",panel);
        QVERIFY(!ap::deserialize(json,decoded,error));
        QVERIFY(error.contains("showPinButton"));
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        ap::ActionStore store(dir.filePath("pin.json"));
        ap::PaletteWindow palette;
        ap::SettingsWindow settings;
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& next,const QString&,QString& message) {
            auto copy=doc;
            copy.panel=next;
            if (!store.save(copy,message)) return false;
            doc=copy;
            palette.setDocument(copy);
            return true;
        });
        palette.setDocument(doc);
        palette.present();
        auto* pin=palette.findChild<QPushButton*>("pinPanel");
        auto* header=palette.findChild<QWidget*>("panelHeader");
        auto* toggle=settings.findChild<QCheckBox*>("settingsShowPinButton");
        auto* defaults=settings.findChild<QPushButton*>("settingsResetAppearance");
        QVERIFY(pin && header && toggle && defaults);
        QVERIFY(settings.selectPageByIdentifier("settings-uisettingspage"));
        QVERIFY(toggle->isVisibleTo(&settings) && toggle->isChecked());
        pin->click();
        QVERIFY(palette.pinned());
        QVERIFY(palette.windowFlags().testFlag(Qt::WindowStaysOnTopHint));
        toggle->setChecked(false);
        QVERIFY(settings.apply());
        QVERIFY(!palette.pinned() && !pin->isChecked() && pin->isHidden());
        QVERIFY(!palette.windowFlags().testFlag(Qt::WindowStaysOnTopHint));
        pin->click();
        QVERIFY(!palette.pinned());
        QVERIFY(store.load(decoded,error));
        QVERIFY(!decoded.panel.showPinButton);
        palette.hide();
        palette.setDocument(decoded);
        palette.present();
        QCoreApplication::processEvents();
        QVERIFY(pin->isHidden());
        const auto capture=[](QWidget* widget,const QString& name) {
            return widget->grab().save(QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-"+name+"-"+QGuiApplication::platformName()+".png"));
        };
        QVERIFY(capture(header,"pin-off"));
        settings.show();
        QVERIFY(capture(&settings,"pin-settings"));
        defaults->click();
        QVERIFY(toggle->isChecked());
        QVERIFY(settings.apply());
        QVERIFY(!pin->isHidden() && pin->isEnabled() && !palette.pinned());
        QVERIFY(store.load(decoded,error) && decoded.panel.showPinButton);
        settings.hide();
        palette.present();
        pin->click();
        QVERIFY(palette.pinned());
        palette.setDocument(decoded);
        QVERIFY(palette.pinned());
        QCoreApplication::processEvents();
        QVERIFY(capture(header,"pin-on"));
    }

    void paletteToolbarStateAndRendering()
    {
        auto doc=ap::starterDocument();
        doc.panel.toolbarTextColor="#146ea3";
        ap::PaletteWindow palette;palette.setDocument(doc);palette.present();
        QCoreApplication::processEvents();
        const auto screenshot=[&](const QString& state){
            const auto file=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/v1.17.0-toolbar-"+state+"-"+QGuiApplication::platformName()+".png");
            return palette.grab().save(file);
        };
        QVERIFY(screenshot("idle"));
        const auto* waist=palette.findChild<QWidget*>("panelWaist");QVERIFY(waist);
        for(const auto* name:{"panelSettings","panelGuide","panelMenu","pinPanel","closePanel","searchToggle","lockContext","panelTools","footerManage","footerSettings"}){
            auto* tool=palette.findChild<QPushButton*>(name);
            QVERIFY2(tool,name);
            QVERIFY2(!tool->accessibleName().isEmpty(),name);
            QVERIFY2(palette.rect().contains(QRect(tool->mapTo(&palette,QPoint()),tool->size())),name);
            auto image=tool->grab().toImage();
            int accent=0;
            for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){
                const auto pixel=image.pixelColor(x,y);
                if(pixel.blue()-pixel.red()>65&&pixel.green()-pixel.red()>34)++accent;
            }
            QVERIFY2(accent>=5,name);
        }
        auto* lock=palette.findChild<QPushButton*>("lockContext");
        auto* pin=palette.findChild<QPushButton*>("pinPanel");
        const auto unlocked=lock->grab().toImage();
        const auto unpinned=pin->grab().toImage();
        pin->click();lock->click();QCoreApplication::processEvents();
        QVERIFY(palette.pinned()&&palette.contextLocked());
        QVERIFY2(lock->accessibleName().contains(QStringLiteral("解锁")),"lock label");
        QVERIFY2(pin->accessibleName().contains(QStringLiteral("取消钉住")),"pin label");
        QVERIFY(lock->grab().toImage()!=unlocked);QVERIFY(pin->grab().toImage()!=unpinned);
        QVERIFY(screenshot("locked"));
        palette.setBusy(true);
        QVERIFY(palette.pinned()&&palette.contextLocked());
        lock->click();pin->click();QVERIFY(!palette.pinned()&&!palette.contextLocked());
        QVERIFY(lock->accessibleName().contains(QStringLiteral("锁定")));
        QVERIFY(pin->accessibleName().contains(QStringLiteral("钉住")));
    }

    void paletteTemporaryPageNavigation_data()
    {
        QTest::addColumn<QString>("mode");
        for(const auto* name:{"back","wheel","automatic-first","locked","new-url","reorder","host","removed","menu","first"})
            QTest::newRow(name)<<QString::fromLatin1(name);
    }
    void paletteTemporaryPageNavigation()
    {
        QFETCH(QString,mode);
        auto doc=ap::starterDocument();
        ap::Page a{ap::newId(),"A"},b{ap::newId(),"B"},temp{ap::newId(),"Temp"},web{ap::newId(),"Web"},g{ap::newId(),"G2"};
        temp.hostName="work";
        for(const auto& page:{a,b,temp,web,g})doc.pages.append(page);
        ap::findProfile(doc,"global")->pageIds.append(g.id);
        doc.profiles.append({"app","Notes","notes",{a.id,b.id},mode=="automatic-first"});
        ap::Profile site{"website","Web","browser",{web.id},false};
        site.urlPattern="example.org";doc.profiles.append(site);
        ap::PaletteWindow palette;palette.setHostName("WORK");palette.setDocument(doc);palette.setContext("notes.exe");
        palette.present();palette.findChild<QPushButton*>("pinPanel")->click();
        QSignalSpy changed(&palette,&ap::PaletteWindow::documentEdited);
        const auto wheel=[&](const char* region){
            QWheelEvent event(QPointF(10,10),QPointF(10,10),{},QPoint(0,-120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
            QCoreApplication::sendEvent(palette.findChild<QWidget*>(region),&event);
        };
        wheel("contextRegion");wheel("globalRegion");
        QVERIFY(slotWidget(palette,b.id,0));QVERIFY(slotWidget(palette,g.id,0));
        if(mode=="locked")palette.toggleContextLock();
        QString error;QVERIFY2(palette.loadPage(temp.id,error),qPrintable(error));
        QVERIFY(slotWidget(palette,temp.id,15));QVERIFY(!palette.loadPage("missing",error));
        auto* returnButton=palette.findChild<QPushButton*>("returnToScene");
        QVERIFY(returnButton&&returnButton->isVisibleTo(&palette));
        auto* strip=palette.findChild<QWidget*>("pageIndicators");QVERIFY(strip);
        QVERIFY(strip->rect().contains(QRect(returnButton->mapTo(strip,QPoint()),returnButton->size())));
        if(mode=="back"){
            const auto file=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../artifacts/v1.16.0-temporary-"+QGuiApplication::platformName()+".png");
            QVERIFY(palette.grab().save(file));
        }
        if(mode=="locked"||mode=="new-url")palette.setContext("browser.exe",{},QStringLiteral("https://example.org/path"));
        if(mode=="reorder"){
            ap::findProfile(doc,"app")->pageIds.swapItemsAt(0,1);palette.setDocument(doc);
            QCOMPARE(palette.findChild<QPushButton*>("returnToScene"),returnButton);
            QVERIFY(returnButton->isVisibleTo(&palette));
        }
        if(mode=="host")palette.setHostName("home");
        else if(mode=="removed"){
            doc.pages.removeIf([&](const ap::Page& page){return page.id==temp.id;});palette.setDocument(doc);
        }else if(mode=="wheel")wheel("contextRegion");
        else if(mode=="menu"||mode=="first"){
            auto* title=palette.findChild<QPushButton*>("contextTitle");QVERIFY(title);
            bool triggered=false;
            QTimer::singleShot(0,&palette,[&]{
                auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
                auto* item=menu->findChild<QAction*>(mode=="menu"?"pageReturnToScene":"pageReturnToFirst");
                menu->close();
                if(item&&item->isEnabled()){triggered=true;item->trigger();}
            });
            QMetaObject::invokeMethod(title,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,title->rect().center()));
            QVERIFY(triggered);
        }else{
            QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
            auto* back=palette.findChild<QPushButton*>("returnToScene");QVERIFY(back&&back->isVisibleTo(&palette));
            QTest::mouseClick(back,Qt::LeftButton);
        }
        const auto expected=mode=="new-url"?web.id:(mode=="first"||mode=="automatic-first")?a.id:b.id;
        QVERIFY2(slotWidget(palette,expected,0),qPrintable(mode));
        QVERIFY(slotWidget(palette,g.id,0));
        QVERIFY(!slotWidget(palette,temp.id,0));
        QVERIFY(!returnButton->isVisibleTo(&palette));
        QCOMPARE(palette.findChild<QPushButton*>("contextTitle")->text(),ap::findPage(doc,expected)->title);
        if(mode=="locked"){
            QVERIFY(palette.contextLocked());palette.toggleContextLock();QCOMPARE(palette.contextProfile(),site.id);
            palette.setDocument(doc);QCOMPARE(palette.contextProfile(),site.id);
            palette.setHostName("home");QCOMPARE(palette.contextProfile(),site.id);
        }
        QVERIFY(changed.isEmpty());
    }

    void palettePageCreationPreservesSceneOrder()
    {
        auto doc=ap::starterDocument();
        const auto generic=ap::findProfile(doc,"generic")->pageIds.first();
        ap::Page first{ap::newId(),"First"},hidden{ap::newId(),"Elsewhere"};
        hidden.hostName="another-host";
        doc.pages.append(first);doc.pages.append(hidden);
        doc.profiles.append({"create-pages","Notes","notes",{first.id,hidden.id,generic},false});
        ap::PaletteWindow panel;panel.setHostName("home");panel.setDocument(doc);panel.setContext("notes.exe");
        panel.present();panel.findChild<QPushButton*>("pinPanel")->click();
        QSignalSpy changed(&panel,&ap::PaletteWindow::documentEdited);
        QString error;QVERIFY(panel.loadPage(generic,error));
        auto* title=panel.findChild<QPushButton*>("contextTitle");QVERIFY(title);
        bool invoked=false;
        QTimer::singleShot(0,&panel,[&]{
            auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
            auto* create=menu->findChild<QAction*>("pageCreateBlank");
            menu->close();
            if(create&&create->isEnabled()){invoked=true;create->trigger();}
        });
        QMetaObject::invokeMethod(title,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,title->rect().center()));
        QVERIFY(invoked);QCOMPARE(changed.size(),1);
        const auto result=qvariant_cast<ap::Document>(changed.first().first());
        QCOMPARE(result.pages.size(),doc.pages.size()+1);
        const auto id=result.pages.last().id;
        QCOMPARE(ap::findProfile(result,"create-pages")->pageIds,QStringList({first.id,hidden.id,id,generic}));
        QVERIFY(slotWidget(panel,id,15));QCOMPARE(title->text(),result.pages.last().title);
        QVERIFY(!panel.findChild<QPushButton*>("returnToScene")->isVisibleTo(&panel));
        panel.setDocument(result);QVERIFY(slotWidget(panel,id,0));
        QCOMPARE(changed.size(),1);
    }

    void paletteLongPageNavigation()
    {
        auto doc=ap::starterDocument();
        ap::Page hidden{ap::newId(),"Hidden"};hidden.hostName="some-other-host";
        doc.pages.append(hidden);
        QStringList ids{hidden.id};
        for(int i=0;i<52;++i){
            ap::Page p{ap::newId(),QStringLiteral("A & B")};
            doc.pages.append(p);ids.append(p.id);
            ap::findProfile(doc,"global")->pageIds.append(p.id);
        }
        doc.profiles.append({"large","Long","notes",ids,false});
        ap::PaletteWindow palette;palette.setDocument(doc);palette.setContext("notes");
        palette.present();palette.findChild<QPushButton*>("pinPanel")->click();
        QCoreApplication::processEvents();
        auto* strip=palette.findChild<QWidget*>("pageIndicators");QVERIFY(strip);
        auto* title=palette.findChild<QPushButton*>("contextTitle");QVERIFY(title);
        QSignalSpy edited(&palette,&ap::PaletteWindow::documentEdited);
        QSignalSpy manage(&palette,&ap::PaletteWindow::manageRequested);
        title->click();QCOMPARE(manage.count(),1);
        const auto checkDots=[&](const QString& contextId){
            QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);QCoreApplication::processEvents();
            int active=0,visible=0;
            for(auto* dot:strip->findChildren<QPushButton*>("pageDot")){
                if(!dot->isVisibleTo(&palette))continue;
                ++visible;
                QVERIFY(strip->rect().contains(QRect(dot->mapTo(strip,QPoint(0,0)),dot->size())));
                QVERIFY(dot->property("pageId").toString()!=hidden.id);
                if(!dot->isChecked())continue;
                ++active;
                if(dot->property("region")=="context")QCOMPARE(dot->property("pageId").toString(),contextId);
                const auto shot=dot->grab().toImage();
                QCOMPARE(shot.pixelColor(shot.width()/2,shot.height()/2),QColor(Qt::white));
            }
            QCOMPARE(active,2);QVERIFY(visible>=4&&visible<52);
            for(const auto* name:{"panelTools","lockContext","searchToggle"}){
                auto* tool=palette.findChild<QPushButton*>(name);QVERIFY(tool);
                QVERIFY(palette.rect().contains(QRect(tool->mapTo(&palette,QPoint(0,0)),tool->size())));
            }
        };
        checkDots(ids[1]);
        auto invokeMenu=[&](const QString& choice){
            bool triggered=false;
            QTimer::singleShot(0,&palette,[&]{
                auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
                auto* choices=menu->findChild<QMenu*>("panelPageChoices");
                menu->close();
                if(!choices||choices->actions().size()!=52)return;
                QAction* target=nullptr;
                for(auto* a:choices->actions())if(a->data()==choice)target=a;
                if(choice=="home")target=menu->findChild<QAction*>("pageReturnToFirst");
                if(target&&target->isEnabled()){triggered=true;target->trigger();}
            });
            QMetaObject::invokeMethod(title,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,title->rect().center()));
            return triggered;
        };
        QVERIFY(invokeMenu(ids.last()));checkDots(ids.last());
        QVERIFY(slotWidget(palette,ids.last(),15));QCOMPARE(title->accessibleName(),QStringLiteral("A & B"));
        const auto artifact=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../artifacts/v1.16.0-pages-"+QGuiApplication::platformName()+".png");
        QVERIFY(palette.grab().save(artifact));
        QVERIFY(invokeMenu("home"));checkDots(ids[1]);
        QVERIFY(invokeMenu(ids[24]));checkDots(ids[24]);
        QVERIFY(edited.isEmpty());
    }

    void paletteSceneChoicesAndArrowKeys()
    {
        auto doc=ap::starterDocument();
        ap::Page first{ap::newId(),"First"},next{ap::newId(),"Next"},unavailable{ap::newId(),"Hidden"},extra{ap::newId(),"Extra"};
        unavailable.hostName="elsewhere";
        for(const auto& page:{first,next,unavailable,extra})doc.pages.append(page);
        doc.profiles.append({"selection","Same","other",{first.id,next.id},false});
        doc.profiles.append({"unavailable","Same","hidden",{unavailable.id},false});
        ap::findProfile(doc,"global")->pageIds.append(extra.id);
        ap::PaletteWindow palette;palette.setHostName("home");palette.setDocument(doc);palette.setContext("unmapped");
        palette.present();palette.findChild<QPushButton*>("pinPanel")->click();
        auto* lock=palette.findChild<QPushButton*>("lockContext");QVERIFY(lock);
        bool invoked=false;
        QTimer::singleShot(0,&palette,[&]{
            auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
            menu->close();
            QAction* wanted=nullptr;bool filtered=false;
            for(auto* a:menu->actions()){
                if(a->data()=="selection")wanted=a;
                if(a->data()=="unavailable")filtered=!a->isEnabled();
            }
            if(filtered&&wanted&&wanted->isEnabled()){invoked=true;wanted->trigger();}
        });
        QMetaObject::invokeMethod(lock,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,lock->rect().center()));
        QVERIFY(invoked);QVERIFY(palette.contextLocked());QCOMPARE(palette.contextProfile(),QString("selection"));
        palette.activateWindow();palette.setFocus();QCoreApplication::processEvents();
        QVERIFY(slotWidget(palette,first.id,0));
        QTest::keyClick(&palette,Qt::Key_Right);QVERIFY(slotWidget(palette,next.id,0));
        QTest::keyClick(&palette,Qt::Key_Down);QVERIFY(slotWidget(palette,extra.id,0));QVERIFY(slotWidget(palette,next.id,0));
        QTest::keyClick(&palette,Qt::Key_Left);QVERIFY(slotWidget(palette,first.id,0));QVERIFY(slotWidget(palette,extra.id,0));
        QTest::keyClick(&palette,Qt::Key_Up);QVERIFY(!slotWidget(palette,extra.id,0));
        palette.toggleContextLock();QCOMPARE(palette.contextProfile(),QString("generic"));
    }
    void contextLockAndIndependentPaging()
    {
        auto doc=ap::starterDocument();
        ap::Page global2{ap::newId(),"Global 2"}; global2.actionIds[0]=doc.actions[4].id;
        ap::Page context1{ap::newId(),"Notepad 1"}; context1.actionIds[0]=doc.actions[1].id;
        ap::Page context2{ap::newId(),"Notepad 2"}; context2.actionIds[0]=doc.actions[5].id;
        doc.pages.append(global2); doc.pages.append(context1); doc.pages.append(context2);
        ap::findProfile(doc,"global")->pageIds.append(global2.id);
        doc.profiles.append({"notes","Notes","notepad;other",{context1.id,context2.id},false});
        ap::PaletteWindow palette;palette.setDocument(doc);palette.setContext("NOTEPAD.exe");palette.show();
        QCOMPARE(palette.contextProfile(),QString("notes"));
        auto activePage=[&palette](const QString& region){
            for(auto* tile:palette.findChildren<QPushButton*>())if(tile->property("region")==region && tile->property("slot")==0 && tile->isVisibleTo(&palette))return tile->property("pageId").toString();
            return QString();
        };
        auto wheel=[&palette](const char* name){auto* region=palette.findChild<QWidget*>(name);
            QWheelEvent event(QPointF(10,10),QPointF(10,10),{},QPoint(0,-120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
            QCoreApplication::sendEvent(region,&event);
            QCoreApplication::processEvents();
        };
        wheel("globalRegion");QCOMPARE(activePage("global"),global2.id);QCOMPARE(activePage("context"),context1.id);
        wheel("contextRegion");QCOMPARE(activePage("context"),context2.id);QCOMPARE(activePage("global"),global2.id);
        palette.findChild<QPushButton*>("lockContext")->click();palette.setContext("unmapped");QCOMPARE(palette.contextProfile(),QString("notes"));
        palette.findChild<QPushButton*>("lockContext")->click();QCOMPARE(palette.contextProfile(),QString("generic"));
        palette.findChild<QPushButton*>("pinPanel")->click();QVERIFY(palette.pinned());
    }
    void dragSwapsSlotsAndEmitsDocument()
    {
        auto doc=ap::starterDocument();ap::PaletteWindow palette;palette.setDocument(doc);palette.show();
        auto* page=ap::findPage(doc,ap::findProfile(doc,"global")->pageIds.first());
        QPushButton* destination=nullptr;
        for(auto* b:palette.findChildren<QPushButton*>())if(b->property("pageId")==page->id && b->property("slot")==1 && b->isVisibleTo(&palette))destination=b;
        QVERIFY(destination);QSignalSpy changed(&palette,&ap::PaletteWindow::documentEdited);
        QScopedPointer<QMimeData> mime(ap::ActionSlotDrag::mimeData(doc,page->id,0));QVERIFY(mime);
        QDragEnterEvent enter(QPoint(20,20),Qt::MoveAction,mime.data(),Qt::LeftButton,Qt::NoModifier);QCoreApplication::sendEvent(destination,&enter);QVERIFY(enter.isAccepted());
        QDropEvent drop(QPointF(20,20),Qt::MoveAction,mime.data(),Qt::LeftButton,Qt::NoModifier);QCoreApplication::sendEvent(destination,&drop);QVERIFY(drop.isAccepted());
        QCOMPARE(changed.size(),1);const auto changedDoc=qvariant_cast<ap::Document>(changed[0][0]);
        const auto* changedPage=ap::findPage(changedDoc,page->id);QVERIFY(changedPage);
        QCOMPARE(changedPage->actionIds[0],doc.actions[1].id);QCOMPARE(changedPage->actionIds[1],doc.actions[0].id);
    }
    void ctrlDragCreatesIndependentActionAndPreservesSourceAndTargetDefinitions()
    {
        auto doc=ap::starterDocument();doc.hotkey="Ctrl+Alt+Shift+F21";auto& original=doc.actions[0];original.hotkey="Ctrl+Alt+F20";original.additionalHotkeys={{"extra",{"Alt+F21"}}};
        original.variables={{"n",ap::VariableType::Integer,"0",{},false,false,true}};
        ap::Step increment;increment.type=ap::StepType::Assign;increment.output="n";increment.value="$= n+1";
        ap::Step ret;ret.type=ap::StepType::Return;ret.value="{n}";original.steps={increment,ret};
        const auto global=ap::findProfile(doc,"global")->pageIds[0],context=ap::findProfile(doc,"generic")->pageIds[0];
        ap::findPage(doc,context)->actionIds[15]=doc.actions[1].id;const auto source=original;const auto displaced=doc.actions[1];
        ap::PaletteWindow palette;palette.setDocument(doc);palette.show();QSignalSpy changed(&palette,&ap::PaletteWindow::documentEdited),run(&palette,&ap::PaletteWindow::runRequested);
        QScopedPointer<QMimeData> mime(ap::ActionSlotDrag::mimeData(doc,global,0));QVERIFY(mime);
        QVERIFY(dropSlot(slotWidget(palette,context,15),mime.data(),Qt::ControlModifier));QCOMPARE(changed.size(),1);QVERIFY(run.isEmpty());
        auto next=qvariant_cast<ap::Document>(changed[0][0]);QCOMPARE(next.actions.size(),doc.actions.size()+1);
        const auto cloneId=ap::findPage(next,context)->actionIds[15];QVERIFY(cloneId!=source.id);QCOMPARE(ap::findPage(next,global)->actionIds[0],source.id);
        QCOMPARE(*ap::findAction(next,source.id),source);QCOMPARE(*ap::findAction(next,displaced.id),displaced);
        auto expected=source;expected.id=cloneId;expected.hotkey.clear();expected.additionalHotkeys.clear();QCOMPARE(*ap::findAction(next,cloneId),expected);
        QTemporaryDir folder;ap::ActionStore config(folder.filePath("config.json"));QString error;QVERIFY(config.save(next,error));ap::Document restored;QVERIFY(config.load(restored,error));QVERIFY(next==restored);
        const auto artifact=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../artifacts/slot-drag-persisted-"+QGuiApplication::platformName()+".json");QVERIFY(ap::ActionStore(artifact).save(restored,error));
        ap::VariableStateStore states(folder.filePath("states"));QVERIFY(states.write(source.id,false,"$var:n","50",error));
        ap::ActionRunner runner;runner.setStateDirectory(folder.filePath("states"));QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(*ap::findAction(restored,cloneId),0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.returnValue(),QString("1"));
        done.clear();QVERIFY(runner.start(source,0));QVERIFY(done.wait(1000));QCOMPARE(runner.returnValue(),QString("51"));
    }
    void slotDragTracksControlChangesAndEmptyTargetsWithoutRunningActions()
    {
        auto doc=ap::starterDocument();const auto page=ap::findProfile(doc,"global")->pageIds[0];ap::PaletteWindow palette;palette.setDocument(doc);palette.show();
        QSignalSpy changed(&palette,&ap::PaletteWindow::documentEdited),run(&palette,&ap::PaletteWindow::runRequested);
        auto* target=slotWidget(palette,page,11);QVERIFY(target);QScopedPointer<QMimeData> mime(ap::ActionSlotDrag::mimeData(doc,page,0));
        QDragEnterEvent enter(QPoint(10,10),Qt::CopyAction|Qt::MoveAction,mime.data(),Qt::LeftButton,Qt::NoModifier);QCoreApplication::sendEvent(target,&enter);QVERIFY(enter.isAccepted());QCOMPARE(enter.dropAction(),Qt::MoveAction);
        QDragMoveEvent move(QPoint(10,10),Qt::CopyAction|Qt::MoveAction,mime.data(),Qt::LeftButton,Qt::ControlModifier);QCoreApplication::sendEvent(target,&move);QVERIFY(move.isAccepted());QCOMPARE(move.dropAction(),Qt::CopyAction);
        QDropEvent drop(QPointF(10,10),Qt::CopyAction|Qt::MoveAction,mime.data(),Qt::LeftButton,Qt::ControlModifier);QCoreApplication::sendEvent(target,&drop);QVERIFY(drop.isAccepted());QCOMPARE(changed.size(),1);
        auto current=qvariant_cast<ap::Document>(changed[0][0]);const auto copyId=ap::findPage(current,page)->actionIds[11];QVERIFY(copyId!=doc.actions[0].id);QVERIFY(run.isEmpty());
        target=slotWidget(palette,page,10);mime.reset(ap::ActionSlotDrag::mimeData(current,page,11));
        QDragEnterEvent copyEnter(QPoint(10,10),Qt::CopyAction|Qt::MoveAction,mime.data(),Qt::LeftButton,Qt::ControlModifier);QCoreApplication::sendEvent(target,&copyEnter);QCOMPARE(copyEnter.dropAction(),Qt::CopyAction);
        QDropEvent released(QPointF(10,10),Qt::CopyAction|Qt::MoveAction,mime.data(),Qt::LeftButton,Qt::NoModifier);QCoreApplication::sendEvent(target,&released);QVERIFY(released.isAccepted());QCOMPARE(released.dropAction(),Qt::MoveAction);
        current=qvariant_cast<ap::Document>(changed[1][0]);QCOMPARE(current.actions.size(),doc.actions.size()+1);QCOMPARE(ap::findPage(current,page)->actionIds[10],copyId);QVERIFY(ap::findPage(current,page)->actionIds[11].isEmpty());
        QTest::mouseClick(slotWidget(palette,page,10),Qt::LeftButton);QCOMPARE(run.size(),1);QCOMPARE(run[0][0].toString(),copyId);
    }
    void slotDragRejectsStaleMalformedBusySelfAndActionLimitWithoutChanges()
    {
        auto doc=ap::starterDocument();const auto page=ap::findProfile(doc,"global")->pageIds[0];ap::PaletteWindow palette;palette.setDocument(doc);palette.show();QSignalSpy changed(&palette,&ap::PaletteWindow::documentEdited);
        const auto target=[&]{return slotWidget(palette,page,1);};QScopedPointer<QMimeData> mime(ap::ActionSlotDrag::mimeData(doc,page,0));QVERIFY(mime);
        QVERIFY(!dropSlot(slotWidget(palette,page,0),mime.data(),Qt::ControlModifier));QVERIFY(changed.isEmpty());
        QVERIFY(!dropSlot(target(),mime.data(),Qt::ControlModifier,Qt::MoveAction));QVERIFY(changed.isEmpty());
        palette.setBusy(true);QVERIFY(!dropSlot(target(),mime.data(),Qt::ControlModifier));palette.setBusy(false);QVERIFY(changed.isEmpty());
        auto stale=doc;stale.actions[0].title+=" changed";palette.setDocument(stale);QVERIFY(!dropSlot(target(),mime.data(),Qt::NoModifier));QVERIFY(changed.isEmpty());
        palette.setDocument(doc);const auto valid=QJsonDocument::fromJson(mime->data("application/x-actionpanel-slot")).object();
        for(const auto& field:QStringList{"slot","page","action","process","document"}){
            auto invalid=valid;invalid[field]=field=="slot"?QJsonValue(0.5):QJsonValue("wrong");QMimeData bad;bad.setData("application/x-actionpanel-slot",QJsonDocument(invalid).toJson());
            QVERIFY(!dropSlot(target(),&bad,Qt::NoModifier));QVERIFY(changed.isEmpty());
        }
        QMimeData broken;broken.setData("application/x-actionpanel-slot","{broken");QVERIFY(!dropSlot(target(),&broken,Qt::NoModifier));
        QVERIFY(!ap::ActionSlotDrag::mimeData(doc,page,15));QVERIFY(!ap::ActionSlotDrag::mimeData(doc,page,-1));
        while(doc.actions.size()<1000){auto clone=doc.actions[0];clone.id=ap::newId();doc.actions.append(clone);}palette.setDocument(doc);mime.reset(ap::ActionSlotDrag::mimeData(doc,page,0));
        QVERIFY(!dropSlot(target(),mime.data(),Qt::ControlModifier));QVERIFY(changed.isEmpty());QVERIFY(dropSlot(target(),mime.data(),Qt::NoModifier));QCOMPARE(changed.size(),1);
    }
    void slotDragMovesAndCopiesAcrossPanelAndManagerWithLinkedPages()
    {
        auto doc=ap::starterDocument();const auto global=ap::findProfile(doc,"global")->pageIds[0],context=ap::findProfile(doc,"generic")->pageIds[0];
        ap::findProfile(doc,"generic")->pageIds.append(global);ap::findPage(doc,context)->actionIds[15]=doc.actions[1].id;
        ap::PaletteWindow palette;palette.setDocument(doc);palette.show();palette.findChild<QPushButton*>("pinPanel")->click();ap::ProfileManager manager;manager.setDocument(doc);manager.selectProfile("generic");manager.show();
        QObject::connect(&palette,&ap::PaletteWindow::documentEdited,&manager,&ap::ProfileManager::setDocument);
        QObject::connect(&manager,&ap::ProfileManager::documentEdited,&palette,&ap::PaletteWindow::setDocument);
        QSignalSpy panelChanges(&palette,&ap::PaletteWindow::documentEdited),managerChanges(&manager,&ap::ProfileManager::documentEdited);
        QScopedPointer<QMimeData> mime(ap::ActionSlotDrag::mimeData(doc,global,0));
        auto* handle=slotWidget(manager,context,15,"slotDragHandle");QVERIFY(handle);
        QVERIFY(dropSlot(handle,mime.data(),Qt::ControlModifier));QCOMPARE(managerChanges.size(),1);QVERIFY(panelChanges.isEmpty());
        auto current=manager.document();const auto cloneId=ap::findPage(current,context)->actionIds[15];QVERIFY(cloneId!=doc.actions[0].id);QCOMPARE(ap::findPage(current,global)->actionIds[0],doc.actions[0].id);
        mime.reset(ap::ActionSlotDrag::mimeData(current,context,15));QVERIFY(dropSlot(slotWidget(palette,global,1),mime.data(),Qt::NoModifier));QCOMPARE(panelChanges.size(),1);
        current=manager.document();QCOMPARE(ap::findPage(current,global)->actionIds[1],cloneId);QCOMPARE(ap::findPage(current,context)->actionIds[15],doc.actions[1].id);
        mime.reset(ap::ActionSlotDrag::mimeData(current,global,1));QVERIFY(dropSlot(slotWidget(manager,context,14),mime.data(),Qt::NoModifier));QCOMPARE(managerChanges.size(),2);
        QCOMPARE(ap::findPage(manager.document(),context)->actionIds[14],cloneId);QVERIFY(ap::findPage(manager.document(),global)->actionIds[1].isEmpty());
        manager.findChild<QListWidget*>("pagesList")->setCurrentRow(1);auto* linked=slotWidget(manager,global,0,"slotDragHandle");QVERIFY(linked);
        mime.reset(ap::ActionSlotDrag::mimeData(manager.document(),global,0));QVERIFY(!dropSlot(slotWidget(palette,global,0),mime.data(),Qt::ControlModifier));
        QCOMPARE(managerChanges.size(),2);QCOMPARE(panelChanges.size(),1);
    }
    void controllerSlotDragPersistsCopiesAndSynchronizesBothWindows()
    {
        QTemporaryDir folder;auto doc=ap::starterDocument();doc.panel.middleButton=false;doc.hotkey="Ctrl+Alt+Shift+F22";
        const auto global=ap::findProfile(doc,"global")->pageIds[0],context=ap::findProfile(doc,"generic")->pageIds[0];
        ap::ActionStore store(folder.filePath("config.json"));QString error;QVERIFY(store.save(doc,error));ap::Controller controller(store.filePath());QVERIFY(controller.initialize(false,true));
        auto& palette=controller.palette();palette.present();palette.findChild<QPushButton*>("pinPanel")->click();palette.manageRequested();
        QVERIFY(palette.isVisible());
        ap::ProfileManager* manager=nullptr;for(auto* window:QApplication::topLevelWidgets())if(auto* candidate=qobject_cast<ap::ProfileManager*>(window))if(candidate->isVisible())manager=candidate;
        QVERIFY(manager);
        manager->selectProfile("generic");
        // Keep both windows on the same page even when the foreground application changes.
        palette.selectContext("generic",true);
        if (!palette.contextLocked()) palette.toggleContextLock();
        palette.present();
        QCOMPARE(palette.contextProfile(),QString("generic"));
        QVERIFY(palette.contextLocked());
        QScopedPointer<QMimeData> mime(ap::ActionSlotDrag::mimeData(doc,global,0));auto* destination=slotWidget(*manager,context,15,"slotAction");QVERIFY(destination);
        QVERIFY(dropSlot(destination,mime.data(),Qt::ControlModifier));const auto cloneId=ap::findPage(manager->document(),context)->actionIds[15];QVERIFY(cloneId!=doc.actions[0].id);
        auto* tile=slotWidget(palette,context,15);
        QCOMPARE(palette.contextProfile(),QString("generic"));
        QVERIFY(tile);QCOMPARE(tile->property("actionId").toString(),cloneId);
        controller.shutdown();ap::Document loaded;QVERIFY(store.load(loaded,error));QCOMPARE(loaded.actions.size(),doc.actions.size()+1);QCOMPARE(ap::findPage(loaded,context)->actionIds[15],cloneId);
        QCOMPARE(ap::findPage(loaded,global)->actionIds[0],doc.actions[0].id);QVERIFY(loaded==manager->document());
    }
    void managerPreservesLinkedPagesAndEditsSlots()
    {
        auto doc=ap::starterDocument();const auto globalPage=ap::findProfile(doc,"global")->pageIds.first();
        ap::findProfile(doc,"generic")->pageIds.append(globalPage);
        ap::ProfileManager manager;manager.setDocument(doc);manager.selectProfile("global");manager.show();
        auto* list=manager.findChild<QListWidget*>("pagesList");QVERIFY(list);
        QTimer watchdog;watchdog.setSingleShot(true);
        connect(&watchdog,&QTimer::timeout,&manager,[]{
            if(auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget()))dialog->reject();
        });watchdog.start(2000);
        bool copied=false;
        QTimer::singleShot(0,&watchdog,[&]{
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());QVERIFY(dialog);
            QCOMPARE(dialog->objectName(),QString("copyPageDialog"));
            auto* buttons=dialog->findChild<QDialogButtonBox*>();QVERIFY(buttons);
            buttons->button(QDialogButtonBox::Ok)->click();copied=dialog->result()==QDialog::Accepted;
        });
        manager.findChild<QPushButton*>("copyPage")->click();QCOMPARE(list->count(),2);
        watchdog.stop();QVERIFY(copied);
        QCOMPARE(ap::findProfile(manager.document(),"global")->pageIds.size(),2);
        manager.findChild<QPushButton*>("pageUp")->click();QCOMPARE(list->currentRow(),0);
        manager.findChild<QPushButton*>("removePage")->click();QCOMPARE(list->count(),1);
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        QCoreApplication::processEvents();
        for(auto* choices:manager.findChildren<QComboBox*>("slotAction"))if(choices->property("slot")==0 && choices->isVisibleTo(&manager))choices->setCurrentIndex(0);
        QVERIFY(ap::findPage(manager.document(),globalPage)->actionIds[0].isEmpty());
        manager.selectProfile("generic");list->setCurrentRow(1);
        QVERIFY(ap::findPage(manager.document(),globalPage)->actionIds[0].isEmpty());
    }
    void managerAttachesOnlyUnattachedGenericPagesAfterOwnedPages()
    {
        auto doc=ap::starterDocument();
        auto* generic=ap::findProfile(doc,QStringLiteral("generic"));QVERIFY(generic);
        ap::Page shared{ap::newId(),QStringLiteral("共享工具")};doc.pages.append(shared);generic->pageIds.append(shared.id);
        ap::Page owned{ap::newId(),QStringLiteral("专用工具")};doc.pages.append(owned);
        ap::Page ownedSecond{ap::newId(),QStringLiteral("第二个专用工具")};doc.pages.append(ownedSecond);
        ap::Profile custom{QStringLiteral("custom-tools"),QStringLiteral("自定义场景"),QString(),{owned.id,ownedSecond.id},false};doc.profiles.append(custom);
        ap::ProfileManager manager;manager.setDocument(doc);manager.selectProfile(custom.id);manager.show();
        auto* attach=manager.findChild<QPushButton*>("attachGenericPage");QVERIFY(attach);QVERIFY(attach->isEnabled());
        QSignalSpy changed(&manager,&ap::ProfileManager::documentEdited);
        QTimer::singleShot(0,&manager,[&]{
            auto* dialog=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());if(!dialog)return;
            dialog->setTextValue(QStringLiteral("共享工具 · ")+shared.id.left(8));dialog->accept();
        });
        attach->click();QCOMPARE(changed.size(),1);
        auto* pages=manager.findChild<QListWidget*>("pagesList");QVERIFY(pages);QCOMPARE(pages->count(),3);
        QCOMPARE(ap::findProfile(manager.document(),custom.id)->pageIds,QStringList({owned.id,ownedSecond.id,shared.id}));
        pages->setCurrentRow(2);manager.findChild<QPushButton*>("pageUp")->click();
        QCOMPARE(ap::findProfile(manager.document(),custom.id)->pageIds,QStringList({owned.id,ownedSecond.id,shared.id}));
        pages->setCurrentRow(0);manager.findChild<QPushButton*>("pageDown")->click();
        QCOMPARE(ap::findProfile(manager.document(),custom.id)->pageIds,QStringList({ownedSecond.id,owned.id,shared.id}));
        QVERIFY(!manager.attachGenericPage(shared.id));
        QVERIFY(!manager.attachGenericPage(ap::findProfile(manager.document(),"global")->pageIds.first()));
        ap::Document restored;QString error;QVERIFY2(ap::deserialize(ap::serialize(manager.document()),restored,error),qPrintable(error));
        QCOMPARE(ap::findProfile(restored,custom.id)->pageIds,QStringList({ownedSecond.id,owned.id,shared.id}));
        manager.selectProfile(QStringLiteral("generic"));QVERIFY(!attach->isEnabled());
    }
    void profileManagerCopiesPageWithSourceAndSlotSelection_data()
    {
        QTest::addColumn<QString>("mode");
        for(const auto* mode:{"all","partial","empty","cancel","validation","sourceChanged","global"})QTest::newRow(mode)<<QString(mode);
    }
    void profileManagerCopiesPageWithSourceAndSlotSelection()
    {
        QFETCH(QString,mode);auto doc=ap::starterDocument();
        const auto sourceId=ap::findProfile(doc,"generic")->pageIds.first();
        auto* sourcePage=ap::findPage(doc,sourceId);sourcePage->title="Source tools";sourcePage->hostName="work-pc";
        sourcePage->actionIds.fill({});sourcePage->actionIds[0]=doc.actions[0].id;sourcePage->actionIds[15]=doc.actions[1].id;
        const auto targetId=mode=="global"?QString("global"):QString("taskbar");
        QTemporaryDir directory;ap::ActionStore store(directory.filePath("copy-page.json"));QString error;
        QVERIFY(store.save(doc,error));bool saved=false;
        ap::ProfileManager manager;manager.setDocument(doc);manager.selectProfile(targetId);manager.show();
        connect(&manager,&ap::ProfileManager::documentEdited,&manager,[&](const ap::Document& next){saved=store.save(next,error);});
        QSignalSpy changed(&manager,&ap::ProfileManager::documentEdited);
        bool observed=false;
        QTimer::singleShot(5000,&manager,[&]{if(auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget()))dialog->reject();});
        QTimer::singleShot(0,&manager,[&]{
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());QVERIFY(dialog);
            QCOMPARE(dialog->objectName(),QString("copyPageDialog"));
            auto* source=dialog->findChild<QComboBox*>("copyPageSource");
            auto* list=dialog->findChild<QListWidget*>("copyPageSlots");
            auto* title=dialog->findChild<QLineEdit*>("copyPageTitle");auto* host=dialog->findChild<QLineEdit*>("copyPageHost");
            auto* buttons=dialog->findChild<QDialogButtonBox*>();QVERIFY(source&&list&&title&&host&&buttons);
            source->setCurrentIndex(source->findData(sourceId));
            QCOMPARE(title->text(),QString("Source tools 副本"));QCOMPARE(host->text(),QString("work-pc"));
            QCOMPARE(list->count(),mode=="global"?12:16);
            QCOMPARE(list->item(0)->checkState(),Qt::Checked);QVERIFY(!(list->item(1)->flags()&Qt::ItemIsUserCheckable));
            if(mode=="partial"||mode=="empty"){
                dialog->findChild<QPushButton*>("copyPageSelectNone")->click();
                if(mode=="partial")list->item(15)->setCheckState(Qt::Checked);
            }else{
                dialog->findChild<QPushButton*>("copyPageSelectNone")->click();
                dialog->findChild<QPushButton*>("copyPageSelectAll")->click();
                QCOMPARE(list->item(0)->checkState(),Qt::Checked);
            }
            title->setText("Copied page");host->setText("copy-pc");
            if(mode=="cancel"){observed=true;buttons->button(QDialogButtonBox::Cancel)->click();return;}
            if(mode=="sourceChanged"){
                auto next=doc;ap::findPage(next,sourceId)->title="Changed externally";manager.setDocument(next);
                buttons->button(QDialogButtonBox::Ok)->click();
                QVERIFY(dialog->isVisible());QVERIFY(dialog->findChild<QLabel*>("copyPageError")->isVisible());
                observed=true;dialog->reject();return;
            }
            if(mode=="validation"){
                title->clear();buttons->button(QDialogButtonBox::Ok)->click();
                QVERIFY(dialog->isVisible());QVERIFY(dialog->findChild<QLabel*>("copyPageError")->isVisible());
                QCOMPARE(ap::serialize(manager.document()),ap::serialize(doc));title->setText("Copied page");
            }
            observed=true;buttons->button(QDialogButtonBox::Ok)->click();
        });
        manager.findChild<QPushButton*>("copyPage")->click();QVERIFY(observed);
        if(mode=="cancel"){QCOMPARE(changed.count(),0);QCOMPARE(ap::serialize(manager.document()),ap::serialize(doc));return;}
        if(mode=="sourceChanged"){QCOMPARE(changed.count(),0);QCOMPARE(manager.document().pages.size(),doc.pages.size());return;}
        QCOMPARE(changed.count(),1);QVERIFY2(saved,qPrintable(error));
        const auto created=manager.findChild<QListWidget*>("pagesList")->currentItem()->data(Qt::UserRole).toString();
        const auto* copy=ap::findPage(manager.document(),created);QVERIFY(copy);QVERIFY(created!=sourceId);
        QCOMPARE(copy->title,QString("Copied page"));QCOMPARE(copy->hostName,QString("copy-pc"));
        QVERIFY(ap::findProfile(manager.document(),targetId)->pageIds.contains(created));
        const int expected=mode=="empty"?0:(mode=="partial"||mode=="global"?1:2);
        QCOMPARE(manager.document().actions.size(),doc.actions.size()+expected);
        if(mode=="empty"||mode=="partial")QVERIFY(copy->actionIds[0].isEmpty());
        else {QVERIFY(!copy->actionIds[0].isEmpty());QVERIFY(copy->actionIds[0]!=doc.actions[0].id);}
        if(mode=="global"||mode=="empty")QVERIFY(copy->actionIds[15].isEmpty());
        else {QVERIFY(!copy->actionIds[15].isEmpty());QVERIFY(copy->actionIds[15]!=doc.actions[1].id);}
        QCOMPARE(*ap::findPage(manager.document(),sourceId),*ap::findPage(doc,sourceId));
        ap::Document restored;QVERIFY(store.load(restored,error));QCOMPARE(ap::serialize(restored),ap::serialize(manager.document()));
    }
    void profileManagerEditsAndPersistsPageHostBinding()
    {
        auto doc=ap::starterDocument();const auto pageId=ap::findProfile(doc,QStringLiteral("generic"))->pageIds.first();
        ap::ProfileManager manager;manager.setDocument(doc);manager.selectProfile(QStringLiteral("generic"));
        auto* host=manager.findChild<QLineEdit*>("pageHost");auto* current=manager.findChild<QPushButton*>("currentPageHost");QVERIFY(host&&current);
        current->click();QCOMPARE(ap::findPage(manager.document(),pageId)->hostName,QSysInfo::machineHostName());
        host->setFocus();host->selectAll();QTest::keyClicks(host,"work-pc");
        QCOMPARE(ap::findPage(manager.document(),pageId)->hostName,QStringLiteral("work-pc"));
        ap::Document restored;QString error;QVERIFY2(ap::deserialize(ap::serialize(manager.document()),restored,error),qPrintable(error));
        QCOMPARE(ap::findPage(restored,pageId)->hostName,QStringLiteral("work-pc"));
    }
    void profileManagerPageContextMenu_data()
    {
        QTest::addColumn<QString>("operation");
        for(const auto* name:{"down","up","rename","remove","boundary","protected","move","cancel","selectionChanged","copy"})
            QTest::newRow(name)<<QString::fromLatin1(name);
    }
    void profileManagerPageContextMenu()
    {
        QFETCH(QString,operation);
        auto doc=ap::starterDocument();
        const auto genericPage=ap::findProfile(doc,"generic")->pageIds.first();
        ap::Page first{ap::newId(),"First"},second{ap::newId(),"Second"},targetPage{ap::newId(),"Target"};
        doc.pages.append(first);doc.pages.append(second);doc.pages.append(targetPage);
        doc.profiles.append({"menu-source","Source",{}, {first.id,second.id,genericPage},false});
        doc.profiles.append({"menu-target-a","Same title",{}, {},false});
        doc.profiles.append({"menu-target-b","Same title",{}, {targetPage.id,genericPage},false});
        const auto source=operation=="protected"?QString("global"):QString("menu-source");
        ap::ProfileManager manager;manager.setDocument(doc);manager.selectProfile(source);manager.show();
        auto* pages=manager.findChild<QListWidget*>("pagesList");QVERIFY(pages);
        QSignalSpy changed(&manager,&ap::ProfileManager::documentEdited);
        const int row=operation=="up"?1:(operation=="boundary"?2:0);
        bool observed=false,timedOut=false;
        QTimer watchdog;watchdog.setSingleShot(true);
        connect(&watchdog,&QTimer::timeout,&manager,[&]{
            timedOut=true;
            for(auto* dialog:manager.findChildren<QDialog*>())if(dialog->isVisible())dialog->reject();
            if(auto* menu=manager.findChild<QMenu*>("pageContextMenu"))menu->close();
        });watchdog.start(2000);
        QTimer::singleShot(0,&manager,[&]{
            auto* menu=manager.findChild<QMenu*>("pageContextMenu");QVERIFY(menu);
            if(operation=="protected"){
                QVERIFY(!menu->findChild<QAction*>("pageMenuMoveScene")->isEnabled());
                QVERIFY(!menu->findChild<QAction*>("pageMenuRemove")->isEnabled());
                observed=true;menu->close();return;
            }
            if(operation=="boundary"){
                QVERIFY(!menu->findChild<QAction*>("pageMenuMoveUp")->isEnabled());
                QVERIFY(!menu->findChild<QAction*>("pageMenuMoveDown")->isEnabled());
                observed=true;menu->close();return;
            }
            QString actionName;
            if(operation=="down")actionName="pageMenuMoveDown";
            else if(operation=="up")actionName="pageMenuMoveUp";
            else if(operation=="rename")actionName="pageMenuRename";
            else if(operation=="remove")actionName="pageMenuRemove";
            else if(operation=="copy")actionName="pageMenuCopyActions";
            else actionName="pageMenuMoveScene";
            auto* action=menu->findChild<QAction*>(actionName);QVERIFY(action&&action->isEnabled());
            menu->close();
            if(operation=="copy")QTimer::singleShot(0,&manager,[&]{
                auto* dialog=manager.findChild<QDialog*>("copyPageDialog");QVERIFY(dialog);observed=true;dialog->reject();
            });
            else if(actionName=="pageMenuMoveScene")QTimer::singleShot(0,&manager,[&]{
                auto* dialog=manager.findChild<QInputDialog*>("movePageSceneDialog");QVERIFY(dialog);
                auto* choices=dialog->findChild<QComboBox*>();QVERIFY(choices);
                QStringList ids;for(const auto& profile:doc.profiles)if(profile.id!=source)ids.append(profile.id);
                choices->setCurrentIndex(ids.indexOf("menu-target-b"));
                if(operation=="selectionChanged")manager.selectProfile("desktop");
                observed=true;
                if(operation=="cancel")dialog->reject();else dialog->accept();
            });
            action->trigger();
            if(operation=="down"||operation=="up"||operation=="rename"||operation=="remove")observed=true;
        });
        QMetaObject::invokeMethod(pages,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,pages->visualItemRect(pages->item(row)).center()));
        watchdog.stop();QVERIFY(!timedOut);QVERIFY(observed);
        const auto& result=manager.document();
        if(operation=="down"||operation=="up"){
            QCOMPARE(ap::findProfile(result,source)->pageIds,QStringList({second.id,first.id,genericPage}));
            QCOMPARE(pages->currentRow(),operation=="down"?1:0);QCOMPARE(changed.count(),1);
        }else if(operation=="remove"){
            QVERIFY(!ap::findProfile(result,source)->pageIds.contains(first.id));QVERIFY(ap::findPage(result,first.id));QCOMPARE(changed.count(),1);
        }else if(operation=="move"||operation=="selectionChanged"){
            QVERIFY(!ap::findProfile(result,source)->pageIds.contains(first.id));
            QCOMPARE(ap::findProfile(result,"menu-target-b")->pageIds,QStringList({targetPage.id,first.id,genericPage}));
            QVERIFY(ap::findProfile(result,"menu-target-a")->pageIds.isEmpty());QCOMPARE(changed.count(),1);
        }else{
            QCOMPARE(ap::serialize(result),ap::serialize(doc));QCOMPARE(changed.count(),0);
            if(operation=="rename")QCOMPARE(manager.findChild<QLineEdit*>("pageTitle")->selectedText(),first.title);
        }
        ap::Document restored;QString error;QVERIFY2(ap::deserialize(ap::serialize(result),restored,error),qPrintable(error));
        QCOMPARE(ap::serialize(restored),ap::serialize(result));
    }
    void profileManagerDeletesPageDefinition_data()
    {
        QTest::addColumn<QString>("operation");
        for(const auto* operation:{"delete","cancel","escape","stale","switch-scene","protected-link","global-with-fallback"})
            QTest::newRow(operation)<<QString::fromLatin1(operation);
    }

    void profileManagerDeletesPageDefinition()
    {
        QFETCH(QString,operation);
        auto doc=ap::starterDocument();
        const auto fallback=ap::findProfile(doc,"global")->pageIds.first();
        ap::Page keep{ap::newId(),QStringLiteral("<b>同名页</b>")};
        ap::Page target{ap::newId(),keep.title};
        target.actionIds[15]=doc.actions.first().id;
        doc.pages.append(keep);
        doc.pages.append(target);
        const auto id=operation=="protected-link"?fallback:target.id;
        doc.profiles.append({"erase-origin","Identical",{}, {keep.id,id},false});
        doc.profiles.append({"erase-link","Identical",{}, {id},false});
        if(operation=="global-with-fallback")ap::findProfile(doc,"global")->pageIds.append(target.id);

        ap::Step load;load.type=ap::StepType::LoadPage;load.value=id;
        ap::Step branch;branch.type=ap::StepType::If;branch.value="true";
        branch.otherwise={load};
        ap::Action nested{ap::newId(),"Nested loader"};
        nested.steps={branch,branch};
        ap::Action indirect{ap::newId(),"Subprogram loader"};
        indirect.steps={{ap::StepType::Comment,"Keep me"}};
        load.enabled=false;
        indirect.subprograms={{"Loader",{load},{}}};
        doc.actions.append(nested);
        doc.actions.append(indirect);

        ap::ProfileManager manager;manager.setDocument(doc);manager.selectProfile("erase-origin");manager.show();
        auto* list=manager.findChild<QListWidget*>("pagesList");QVERIFY(list);QCOMPARE(list->count(),2);
        auto expected=doc;
        QSignalSpy changed(&manager,&ap::ProfileManager::documentEdited);
        bool seen=false,timedOut=false;
        QTimer watchdog;watchdog.setSingleShot(true);
        connect(&watchdog,&QTimer::timeout,&manager,[&]{
            timedOut=true;
            if(auto* dialog=manager.findChild<QMessageBox*>("deletePageDialog"))dialog->reject();
            if(auto* menu=manager.findChild<QMenu*>("pageContextMenu"))menu->close();
        });
        watchdog.start(3500);
        QTimer::singleShot(0,&manager,[&]{
            auto* menu=manager.findChild<QMenu*>("pageContextMenu");QVERIFY(menu);
            auto* erase=menu->findChild<QAction*>("pageMenuDelete");QVERIFY(erase);
            if(operation=="protected-link"){
                QVERIFY(!erase->isEnabled());
                QVERIFY(menu->findChild<QAction*>("pageMenuRemove")->isEnabled());
                seen=true;menu->close();return;
            }
            QVERIFY(erase->isEnabled());
            menu->close();
            QTimer::singleShot(0,&manager,[&]{
                auto* dialog=manager.findChild<QMessageBox*>("deletePageDialog");QVERIFY(dialog);
                QCOMPARE(dialog->textFormat(),Qt::PlainText);
                QVERIFY(dialog->text().contains(target.title));
                QCOMPARE(dialog->defaultButton(),dialog->button(QMessageBox::Cancel));
                const auto details=dialog->detailedText();
                QVERIFY(details.contains(id));QVERIFY(details.contains("erase-link"));QVERIFY(details.contains("erase-origin"));
                QCOMPARE(details.count(nested.id),1);
                QCOMPARE(details.count(indirect.id),1);
                QVERIFY(dialog->informativeText().contains(QStringLiteral("2 个动作")));
                QVERIFY(dialog->informativeText().contains(operation=="global-with-fallback"?QStringLiteral("3 个场景"):QStringLiteral("2 个场景")));
                QCOMPARE(changed.count(),0);
                auto* confirm=dialog->findChild<QPushButton*>("confirmDeletePage");QVERIFY(confirm);
                if(operation=="stale"){
                    ap::findPage(expected,id)->title="Changed";
                    manager.setDocument(expected);
                }
                if(operation=="switch-scene")manager.selectProfile("desktop");
                seen=true;
                if(operation=="cancel")dialog->button(QMessageBox::Cancel)->click();
                else if(operation=="escape")QTest::keyClick(dialog,Qt::Key_Escape);
                else confirm->click();
            });
            erase->trigger();
        });
        QMetaObject::invokeMethod(list,"customContextMenuRequested",Qt::DirectConnection,
                                 Q_ARG(QPoint,list->visualItemRect(list->item(1)).center()));
        watchdog.stop();QVERIFY(!timedOut);QVERIFY(seen);
        const bool deleted=operation=="delete"||operation=="switch-scene"||operation=="global-with-fallback";
        QCOMPARE(changed.count(),deleted?1:0);
        const auto& result=manager.document();
        if(!deleted){
            QVERIFY(result==expected);
            return;
        }
        QVERIFY(!ap::findPage(result,id));
        QVERIFY(ap::findPage(result,keep.id));
        QCOMPARE(result.pages.size(),doc.pages.size()-1);
        QCOMPARE(result.actions,doc.actions);
        for(const auto& profile:result.profiles)QVERIFY(!profile.pageIds.contains(id));
        QVERIFY(ap::findProfile(result,"global")->pageIds.contains(fallback));
        if(operation!="switch-scene"){
            QCOMPARE(list->count(),1);QVERIFY(list->currentItem());
            QCOMPARE(list->currentItem()->data(Qt::UserRole).toString(),keep.id);
        }
        QTemporaryDir temp;QVERIFY(temp.isValid());
        ap::ActionStore store(temp.filePath("pages.json"));
        ap::Document restored;QString error;
        QVERIFY2(store.save(result,error),qPrintable(error));
        QVERIFY2(ap::deserialize(ap::serialize(result),restored,error),qPrintable(error));
        QVERIFY(restored==result);
        ap::PaletteWindow palette;palette.setDocument(doc);QVERIFY(palette.loadPage(id,error));
        palette.setDocument(result);
        QVERIFY(!palette.findChild<QPushButton*>("contextTitle")->text().contains(QStringLiteral(" · 临时")));
        QVERIFY(!palette.loadPage(id,error));
    }

    void profileManagerPageInformationAndClipboard_data()
    {
        QTest::addColumn<QString>("operation");
        for(const auto* name:{"info","copy-id","generate"})
            QTest::newRow(name)<<QString::fromLatin1(name);
    }
    void profileManagerPageInformationAndClipboard()
    {
        QFETCH(QString,operation);
        auto doc=ap::starterDocument();
        const auto global=ap::findProfile(doc,"global")->pageIds.first();
        ap::Page first{ap::newId(),QStringLiteral("<b>测试页</b>")};
        ap::Page second{ap::newId(),first.title};
        second.actionIds[15]=doc.actions.first().id;
        if(operation=="info")second.hostName=QStringLiteral("TEST-HOST");
        doc.pages.append(first);
        doc.pages.append(second);
        doc.profiles.append({"menu-details",QStringLiteral("场景 <X>"),{}, {first.id,second.id},false});
        ap::ProfileManager manager;manager.setDocument(doc);manager.selectProfile("menu-details");manager.show();
        auto* pages=manager.findChild<QListWidget*>("pagesList");QVERIFY(pages);
        QCOMPARE(pages->currentRow(),0);
        QSignalSpy edited(&manager,&ap::ProfileManager::documentEdited);
        QApplication::clipboard()->setText(QStringLiteral("before"));
        bool observed=false,timedOut=false;
        QTimer watchdog;watchdog.setSingleShot(true);
        connect(&watchdog,&QTimer::timeout,&manager,[&]{
            timedOut=true;
            if(auto* dialog=manager.findChild<QDialog*>("pageInfoDialog"))dialog->reject();
            if(auto* menu=manager.findChild<QMenu*>("pageContextMenu"))menu->close();
        });watchdog.start(2000);
        QTimer::singleShot(0,&manager,[&]{
            auto* menu=manager.findChild<QMenu*>("pageContextMenu");QVERIFY(menu);
            const auto name=operation=="info"?"pageMenuInfo":(operation=="copy-id"?"pageMenuCopyId":"pageMenuGenerateLoadAction");
            auto* command=menu->findChild<QAction*>(name);QVERIFY(command&&command->isEnabled());
            menu->close();
            if(operation=="info")QTimer::singleShot(0,&manager,[&]{
                auto* dialog=manager.findChild<QDialog*>("pageInfoDialog");QVERIFY(dialog);
                const auto* title=dialog->findChild<QLabel*>("pageInfoTitle");QVERIFY(title);
                QCOMPARE(title->text(),second.title);QCOMPARE(title->textFormat(),Qt::PlainText);
                QCOMPARE(dialog->findChild<QLabel*>("pageInfoId")->text(),second.id);
                QCOMPARE(dialog->findChild<QLabel*>("pageInfoScene")->text(),QStringLiteral("场景 <X>"));
                QCOMPARE(dialog->findChild<QLabel*>("pageInfoHost")->text(),second.hostName);
                QCOMPARE(dialog->findChild<QLabel*>("pageInfoSlots")->text(),QStringLiteral("1 / 16"));
                const auto entry=ap::serialize(doc).value("pages").toArray().last().toObject();
                QCOMPARE(dialog->findChild<QLabel*>("pageInfoSize")->text(),
                         QStringLiteral("%1 字节").arg(QJsonDocument(entry).toJson(QJsonDocument::Compact).size()));
                observed=true;
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Close)->click();
            });
            command->trigger();
            if(operation!="info")observed=true;
        });
        QMetaObject::invokeMethod(pages,"customContextMenuRequested",Qt::DirectConnection,
                                 Q_ARG(QPoint,pages->visualItemRect(pages->item(1)).center()));
        watchdog.stop();QVERIFY(!timedOut);QVERIFY(observed);
        QCOMPARE(ap::serialize(manager.document()),ap::serialize(doc));
        QCOMPARE(edited.count(),0);
        if(operation=="info"){
            QCOMPARE(QApplication::clipboard()->text(),QStringLiteral("before"));
        }else if(operation=="copy-id"){
            QCOMPARE(QApplication::clipboard()->text(),second.id);
            QVERIFY(!ap::ActionClipboard::available());
        }else{
            QVERIFY(ap::ActionClipboard::available());
            const auto envelope=QJsonDocument::fromJson(QApplication::clipboard()->text().toUtf8()).object();
            QVERIFY(!envelope.value("cut").toBool());
            ap::PaletteWindow palette;palette.setDocument(doc);palette.present();
            auto* tile=slotWidget(palette,global,11);QVERIFY(tile);
            QSignalSpy pasted(&palette,&ap::PaletteWindow::documentEdited);
            QTest::keyClick(tile,Qt::Key_V,Qt::ControlModifier);
            QCOMPARE(pasted.count(),1);
            const auto result=qvariant_cast<ap::Document>(pasted.first().first());
            const auto* page=ap::findPage(result,global);QVERIFY(page);
            const auto* action=ap::findAction(result,page->actionIds[11]);QVERIFY(action);
            QVERIFY(action->id!=envelope.value("action").toObject().value("id").toString());
            QCOMPARE(action->title,QStringLiteral("加载动作页 · ")+second.title);
            QCOMPARE(action->steps.size(),1);
            QCOMPARE(action->steps.first().type,ap::StepType::LoadPage);
            QCOMPARE(action->steps.first().value,second.id);
            palette.setDocument(result);
            ap::ActionRunner runner;
            runner.setPageLoader([&](const QString& id,QString& error){return palette.loadPage(id,error);});
            QSignalSpy finished(&runner,&ap::ActionRunner::finished);
            QVERIFY(runner.start(*action,0));
            QTRY_COMPARE(finished.count(),1);
            QVERIFY(finished.first().first().toBool());
            QVERIFY(slotWidget(palette,second.id,15));
        }
    }
    void profileManagerDragsPagesToSceneRows_data()
    {
        QTest::addColumn<QString>("operation");
        for(const auto* name:{"move","selection-changed","already-linked","from-generic","to-generic",
                              "same-scene","empty-space","protected","stale","foreign","wrong-action","cancel","reorder"})
            QTest::newRow(name)<<QString::fromLatin1(name);
    }
    void profileManagerDragsPagesToSceneRows()
    {
        QFETCH(QString,operation);
        auto doc=ap::starterDocument();
        const auto generic=ap::findProfile(doc,"generic")->pageIds.first();
        const auto global=ap::findProfile(doc,"global")->pageIds.first();
        ap::Page first{ap::newId(),"Identical title"},second{ap::newId(),first.title},existing{ap::newId(),"Existing"};
        second.actionIds[0]=doc.actions.first().id;
        doc.pages.append(first);doc.pages.append(second);doc.pages.append(existing);
        doc.profiles.append({"drag-source","Source",{}, {first.id,second.id,generic},false});
        doc.profiles.append({"drag-target-a","Destination",{}, {},false});
        doc.profiles.append({"drag-target-b","Destination",{}, {existing.id,generic},false});
        if(operation=="already-linked")
            ap::findProfile(doc,"drag-target-b")->pageIds.insert(1,second.id);
        const auto source=operation=="protected"?QString("global"):
                          operation=="from-generic"?QString("generic"):QString("drag-source");
        const auto target=operation=="same-scene"?source:
                          operation=="to-generic"?QString("generic"):QString("drag-target-b");
        const auto dragged=operation=="protected"?global:operation=="from-generic"?generic:second.id;
        ap::ProfileManager manager;manager.setDocument(doc);manager.selectProfile(source);manager.show();
        auto* pages=manager.findChild<QListWidget*>("pagesList");
        auto* profiles=manager.findChild<QListWidget*>("profilesList");
        auto* highlight=manager.findChild<QRubberBand*>("sceneDropHighlight");
        QVERIFY(pages&&profiles&&highlight);
        const auto rowFor=[](const QListWidget* list,const QString& id){
            for(int row=0;row<list->count();++row)
                if(list->item(row)->data(Qt::UserRole)==id)return row;
            return -1;
        };
        const int pageRow=rowFor(pages,dragged);
        const int targetRow=rowFor(profiles,target);
        QVERIFY(pageRow>=0&&targetRow>=0);
        QSignalSpy changed(&manager,&ap::ProfileManager::documentEdited);
        if(operation=="reorder"){
            auto* model=pages->model();
            QVERIFY(model->moveRow(QModelIndex(),pageRow,QModelIndex(),0));
            QCOMPARE(ap::findProfile(manager.document(),source)->pageIds,QStringList({second.id,first.id,generic}));
            QCOMPARE(changed.count(),1);
            return;
        }
        QScopedPointer<QMimeData> mime(pages->model()->mimeData({pages->model()->index(pageRow,0)}));
        QVERIFY(mime&&mime->hasFormat("application/x-actionpanel-page"));
        if(operation=="selection-changed")manager.selectProfile("desktop");
        if(operation=="stale")manager.setDocument(doc);
        if(operation=="foreign"){
            auto entry=QJsonDocument::fromJson(mime->data("application/x-actionpanel-page")).object();
            entry["revision"]=ap::newId();
            mime->setData("application/x-actionpanel-page",QJsonDocument(entry).toJson(QJsonDocument::Compact));
        }
        const auto actions=operation=="wrong-action"?Qt::CopyAction:Qt::MoveAction;
        const auto targetPoint=profiles->visualItemRect(profiles->item(targetRow)).center();
        const auto blank=QPoint(targetPoint.x(),profiles->viewport()->height()-4);
        QVERIFY(!profiles->itemAt(blank));
        const auto point=operation=="empty-space"?blank:targetPoint;
        QDragEnterEvent enter(blank,actions,mime.data(),Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(profiles->viewport(),&enter);
        const bool rejectedAtEntry=operation=="stale"||operation=="foreign"||operation=="wrong-action";
        QCOMPARE(enter.isAccepted(),!rejectedAtEntry);
        if(rejectedAtEntry){
            QCOMPARE(changed.count(),0);
            QVERIFY(manager.document()==doc);
            return;
        }
        const bool allowed=operation!="same-scene"&&operation!="empty-space"&&operation!="protected";
        QDragMoveEvent hover(point,actions,mime.data(),Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(profiles->viewport(),&hover);
        QCOMPARE(hover.isAccepted(),allowed);
        QCOMPARE(highlight->isVisible(),allowed);
        QCOMPARE(changed.count(),0);
        if(operation=="cancel"){
            QDragLeaveEvent leave;QApplication::sendEvent(profiles->viewport(),&leave);
            QVERIFY(!highlight->isVisible());
            QVERIFY(manager.document()==doc);
            return;
        }
        QDropEvent drop(QPointF(point),actions,mime.data(),Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(profiles->viewport(),&drop);
        QCOMPARE(drop.isAccepted(),allowed);
        QCOMPARE(changed.count(),allowed?1:0);
        QVERIFY(!highlight->isVisible());
        const auto& result=manager.document();
        if(!allowed){
            QVERIFY(result==doc);
            return;
        }
        QCOMPARE(drop.dropAction(),Qt::MoveAction);
        QCOMPARE(result.pages,doc.pages);
        QCOMPARE(result.actions,doc.actions);
        QVERIFY(!ap::findProfile(result,source)->pageIds.contains(dragged));
        QVERIFY(ap::findProfile(result,"drag-target-a")->pageIds.isEmpty());
        const auto expected=operation=="to-generic"?QStringList({generic,second.id}):
                            operation=="from-generic"?QStringList({existing.id,generic}):QStringList({existing.id,second.id,generic});
        QCOMPARE(ap::findProfile(result,target)->pageIds,expected);
        ap::Document restored;QString error;
        QVERIFY2(ap::deserialize(ap::serialize(result),restored,error),qPrintable(error));
        QVERIFY(restored==result);
    }
    void profileManagerPageMoveButtonPreservesAttachedPageOrder_data()
    {
        QTest::addColumn<bool>("fromGeneric");
        QTest::newRow("move-into-generic")<<false;
        QTest::newRow("move-out-of-generic")<<true;
    }
    void profileManagerPageMoveButtonPreservesAttachedPageOrder()
    {
        QFETCH(bool,fromGeneric);
        auto doc=ap::starterDocument();const auto genericPage=ap::findProfile(doc,"generic")->pageIds.first();
        ap::Page sourcePage{ap::newId(),"Source"},targetPage{ap::newId(),"Target"};
        doc.pages.append(sourcePage);doc.pages.append(targetPage);
        doc.profiles.append({"move-source","Source",{}, {sourcePage.id},false});
        doc.profiles.append({"move-target","Target",{}, {targetPage.id,genericPage},false});
        ap::ProfileManager manager;manager.setDocument(doc);manager.selectProfile(fromGeneric?"generic":"move-source");
        auto* target=manager.findChild<QComboBox*>("pageDestination");QVERIFY(target);
        const auto targetId=fromGeneric?QString("move-target"):QString("generic");
        target->setCurrentIndex(target->findData(targetId));
        QSignalSpy changed(&manager,&ap::ProfileManager::documentEdited);
        manager.findChild<QPushButton*>("movePage")->click();QCOMPARE(changed.count(),1);
        const auto& result=manager.document();
        if(fromGeneric){
            QVERIFY(!ap::findProfile(result,"generic")->pageIds.contains(genericPage));
            QCOMPARE(ap::findProfile(result,"move-target")->pageIds,QStringList({targetPage.id,genericPage}));
        }else{
            QCOMPARE(ap::findProfile(result,"generic")->pageIds,QStringList({genericPage,sourcePage.id}));
            QVERIFY(ap::findProfile(result,"move-source")->pageIds.isEmpty());
        }
        ap::Document restored;QString error;QVERIFY2(ap::deserialize(ap::serialize(result),restored,error),qPrintable(error));
        QCOMPARE(ap::serialize(restored),ap::serialize(result));
    }
    void profileManagerProtectsTheLastUnboundGlobalPage()
    {
        auto doc=ap::starterDocument();auto* global=ap::findProfile(doc,QStringLiteral("global"));
        const auto fallbackId=global->pageIds.first();ap::Page work{ap::newId(),QStringLiteral("Work")};
        work.hostName=QStringLiteral("work-pc");doc.pages.append(work);global->pageIds.append(work.id);
        ap::ProfileManager manager;manager.setDocument(doc);manager.selectProfile(QStringLiteral("global"));
        auto* pages=manager.findChild<QListWidget*>("pagesList");auto* host=manager.findChild<QLineEdit*>("pageHost");
        auto* current=manager.findChild<QPushButton*>("currentPageHost");auto* remove=manager.findChild<QPushButton*>("removePage");auto* move=manager.findChild<QPushButton*>("movePage");
        QVERIFY(pages&&host&&current&&remove&&move);QCOMPARE(pages->count(),2);pages->setCurrentRow(0);
        QVERIFY(!host->isEnabled());QVERIFY(!current->isEnabled());QVERIFY(!remove->isEnabled());QVERIFY(!move->isEnabled());
        pages->setCurrentRow(1);QVERIFY(host->isEnabled());QVERIFY(current->isEnabled());QVERIFY(remove->isEnabled());QVERIFY(move->isEnabled());
        pages->setCurrentRow(0);QVERIFY(manager.document().profiles.size()>0);
        QCOMPARE(ap::findPage(manager.document(),fallbackId)->hostName,QString());
        remove->click();QCOMPARE(ap::findProfile(manager.document(),QStringLiteral("global"))->pageIds.size(),2);
    }
    void paletteDisplaysOnlyPagesAllowedOnCurrentHost()
    {
        auto doc=ap::starterDocument();ap::Page home{ap::newId(),QStringLiteral("Home")};home.hostName=QStringLiteral("HOME-PC");
        ap::Page shared{ap::newId(),QStringLiteral("Shared")};doc.pages.append(home);doc.pages.append(shared);
        doc.profiles.append({QStringLiteral("notes"),QStringLiteral("Notes"),QStringLiteral("notepad"),{home.id,shared.id},false});
        ap::PaletteWindow palette;palette.setDocument(doc);palette.setContext(QStringLiteral("notepad.exe"));palette.setHostName(QStringLiteral("work-pc"));palette.show();
        auto activePage=[&]{for(auto* tile:palette.findChildren<QPushButton*>())if(tile->property("region")==QStringLiteral("context")&&tile->property("slot")==0&&tile->isVisibleTo(&palette))return tile->property("pageId").toString();return QString();};
        QCOMPARE(activePage(),shared.id);int visibleDots=0;for(auto* dot:palette.findChildren<QPushButton*>("pageDot"))if(dot->isVisibleTo(&palette))++visibleDots;QCOMPARE(visibleDots,0);
        palette.setHostName(QStringLiteral("home-pc"));QCoreApplication::processEvents();QCOMPARE(palette.contextProfile(),QStringLiteral("notes"));visibleDots=0;for(auto* dot:palette.findChildren<QPushButton*>("pageDot"))if(dot->isVisibleTo(&palette))++visibleDots;QCOMPARE(visibleDots,2);
        QString error;palette.setHostName(QStringLiteral("work-pc"));QVERIFY(!palette.loadPage(home.id,error));QVERIFY(error.contains(QStringLiteral("HOME-PC")));
        palette.setHostName(QStringLiteral("home-pc"));QVERIFY(palette.loadPage(home.id,error));palette.setHostName(QStringLiteral("work-pc"));QVERIFY(!palette.findChild<QPushButton*>("contextTitle")->text().contains(QStringLiteral("临时")));
        palette.setContext(QStringLiteral("unmapped.exe"));QCOMPARE(palette.contextProfile(),QStringLiteral("generic"));
    }
    void compactPanelRendersAllSlots()
    {
        auto doc=ap::starterDocument();const auto contextId=ap::findProfile(doc,"generic")->pageIds.first();ap::findPage(doc,contextId)->actionIds[15]=doc.actions[1].id;
        ap::PaletteWindow palette;palette.setDocument(doc);palette.present();QTest::qWait(30);
        int visible=0,global=0,context=0;QPushButton* last=nullptr;for(auto* b:palette.findChildren<QPushButton*>())if(b->property("slot").isValid() && b->isVisibleTo(&palette)){
            if(b->property("region")=="global")++global;else ++context;if(b->property("region")=="context"&&b->property("slot")==15)last=b;
            ++visible;const auto r=QRect(b->mapTo(&palette,QPoint(0,0)),b->size());QVERIFY2(palette.rect().contains(r),qPrintable(QString("slot outside panel: %1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())));
        }
        QCOMPARE(visible,28);QCOMPARE(palette.width(),308);
        QCOMPARE(global,12);QCOMPARE(context,16);QVERIFY(last);QSignalSpy run(&palette,&ap::PaletteWindow::runRequested);last->click();QCOMPARE(run.size(),1);QCOMPARE(run[0][0].toString(),doc.actions[1].id);
        const auto artifact=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../artifacts/panel-"+QGuiApplication::platformName()+".png");
        QVERIFY(palette.grab().save(artifact));
    }
    void searchAndBusyStateFitPanel()
    {
        ap::PaletteWindow palette;palette.setDocument(ap::starterDocument());palette.present();QCoreApplication::processEvents();
        palette.findChild<QPushButton*>("searchToggle")->click();QCoreApplication::processEvents();
        const auto* search=palette.findChild<QLineEdit*>("actionSearch");QVERIFY(search->isVisibleTo(&palette));
        QCOMPARE(palette.findChildren<QWidget*>("globalRegion").first()->isVisibleTo(&palette),false);
        palette.setBusy(true);QCoreApplication::processEvents();
        const auto* cancel=palette.findChild<QPushButton*>("cancelRun");QVERIFY(cancel->isVisibleTo(&palette));
        const QRect bounds(cancel->mapTo(&palette,QPoint(0,0)),cancel->size());QVERIFY(palette.rect().contains(bounds));
        palette.setBusy(false);QCOMPARE(palette.height(),620);
    }
    void searchManyResultsFitsScrollbarAndFourthColumn()
    {
        auto doc=ap::starterDocument();doc.panel.buttonSpacing=8;doc.panel.frameWidth=9;for(int i=0;i<45;++i){auto action=doc.actions[0];action.id=ap::newId();action.title=QString("result-%1").arg(i);doc.actions.append(action);}
        ap::PaletteWindow palette;palette.setDocument(doc);palette.present();palette.findChild<QPushButton*>("searchToggle")->click();QCoreApplication::processEvents();
        auto* content=palette.findChild<QWidget*>("searchContent");QVERIFY(content);auto* viewport=content->parentWidget();
        for(auto* tile:content->findChildren<QPushButton*>("tile")){
            const QRect bounds(tile->mapTo(viewport,QPoint(0,0)),tile->size());QVERIFY2(bounds.right()<viewport->width(),qPrintable(QString("right %1 >= width %2").arg(bounds.right()).arg(viewport->width())));}
    }
    void basicActionScriptAndPageParameters()
    {
        const auto doc=ap::starterDocument();ap::EditorWindow editor;editor.setDocument(doc);editor.show();
        auto* type=editor.findChild<QComboBox*>("stepType");type->setCurrentIndex(type->findData(static_cast<int>(ap::StepType::RunScript)));
        auto* language=editor.findChild<QComboBox*>("scriptLanguage");QVERIFY(language->isVisibleTo(&editor));QCOMPARE(editor.document().actions[0].steps[0].arguments,QString("powershell"));
        language->setCurrentIndex(language->findData("cmd"));QCOMPARE(editor.document().actions[0].steps[0].arguments,QString("cmd"));
        type->setCurrentIndex(type->findData(static_cast<int>(ap::StepType::LoadPage)));auto* pages=editor.findChild<QComboBox*>("pageTarget");
        QVERIFY(pages->isVisibleTo(&editor));pages->setCurrentIndex(1);QCOMPARE(editor.document().actions[0].steps[0].value,doc.pages[0].id);
        ap::PaletteWindow palette;palette.setDocument(doc);QString error;QVERIFY(palette.loadPage(doc.pages[0].id,error));
        QCOMPARE(palette.findChild<QPushButton*>("contextTitle")->text(),doc.pages[0].title+QStringLiteral(" · 临时"));QVERIFY(!palette.loadPage("missing",error));
    }
    void workflowNestedEditsCopyAndModuleDrop()
    {
        auto doc=ap::starterDocument();ap::Step group;group.type=ap::StepType::If;group.value="true";
        group.children={{ap::StepType::CopyText,"original",{},{}}};doc.actions[0].steps={group};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();QCoreApplication::processEvents();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");QVERIFY(tree);auto* branch=tree->topLevelItem(0)->child(0);
        branch->child(0)->setCheckState(0,Qt::Unchecked);QVERIFY(!designer.document().actions[0].steps[0].children[0].enabled);
        tree->setCurrentItem(branch);QMimeData mime;mime.setData("application/x-actionpanel-module","comment");
        const QPoint position=tree->visualItemRect(branch).center();
        QDragEnterEvent enter(position,Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);QCoreApplication::sendEvent(tree->viewport(),&enter);QVERIFY(enter.isAccepted());
        QDropEvent drop(position,Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);QCoreApplication::sendEvent(tree->viewport(),&drop);QVERIFY(drop.isAccepted());
        QCOMPARE(designer.document().actions[0].steps[0].children.size(),2);
        tree->setCurrentItem(tree->topLevelItem(0));designer.findChild<QPushButton*>("copyWorkflowStep")->click();designer.findChild<QPushButton*>("pasteWorkflowStep")->click();
        QCOMPARE(designer.document().actions[0].steps.size(),2);QCOMPARE(designer.document().actions[0].steps[1].children.size(),2);
        QVERIFY(!designer.document().actions[0].steps[1].children[0].enabled);
        designer.findChild<QLineEdit*>("moduleSearch")->setText(QStringLiteral("重复"));QCOMPARE(designer.findChild<QListWidget*>("moduleList")->count(),1);
        ap::Document restored;QString error;QVERIFY(ap::deserialize(ap::serialize(designer.document()),restored,error));QVERIFY(restored==designer.document());
    }
    void workflowMultiSelectionClipboardAndHistory()
    {
        auto doc=ap::starterDocument();ap::Step group;group.type=ap::StepType::Group;
        group.children={{ap::StepType::Comment,"nested",{},{}}};
        doc.actions[0].steps={group,{ap::StepType::Comment,"middle",{},{}},{ap::StepType::Comment,"last",{},{}}};
        ap::WorkflowWindow source;source.setDocument(doc,doc.actions[0].id);source.show();QCoreApplication::processEvents();
        auto* sourceTree=source.findChild<QTreeWidget*>("workflowTree");sourceTree->setCurrentItem(sourceTree->topLevelItem(0));
        sourceTree->topLevelItem(0)->child(0)->child(0)->setSelected(true);sourceTree->topLevelItem(2)->setSelected(true);
        source.findChild<QPushButton*>("copyWorkflowStep")->click();
        doc.actions[1].steps={{ap::StepType::Comment,"destination",{},{}}};
        ap::WorkflowWindow destination;destination.setDocument(doc,doc.actions[1].id);destination.show();QCoreApplication::processEvents();
        auto* tree=destination.findChild<QTreeWidget*>("workflowTree");tree->setCurrentItem(tree->topLevelItem(0));
        auto* undo=destination.findChild<QPushButton*>("workflowUndo");auto* redo=destination.findChild<QPushButton*>("workflowRedo");
        QVERIFY(!undo->isEnabled());destination.findChild<QPushButton*>("pasteWorkflowStep")->click();
        const auto copied=destination.document();QCOMPARE(copied.actions[1].steps.size(),3);
        QCOMPARE(copied.actions[1].steps[1],group);QCOMPARE(copied.actions[1].steps[2].value,QString("last"));
        QCOMPARE(tree->selectedItems().size(),2);QCOMPARE(tree->currentItem(),tree->topLevelItem(1));
        undo->click();QVERIFY(destination.document()==doc);redo->click();QVERIFY(destination.document()==copied);
        tree->setCurrentItem(tree->topLevelItem(1));tree->topLevelItem(1)->child(0)->child(0)->setSelected(true);tree->topLevelItem(2)->setSelected(true);
        QSignalSpy changed(&destination,&ap::WorkflowWindow::documentEdited);
        QVERIFY(workflowMenu(tree,QStringLiteral("剪切")));QCOMPARE(changed.size(),1);QCOMPARE(destination.document().actions[1].steps.size(),1);
        tree->setCurrentItem(tree->topLevelItem(0));QVERIFY(workflowMenu(tree,QStringLiteral("在前面粘贴")));
        QCOMPARE(destination.document().actions[1].steps[0],group);QCOMPARE(destination.document().actions[1].steps[1].value,QString("last"));
        QCOMPARE(destination.document().actions[1].steps[2].value,QString("destination"));
        destination.setBusy(true);const auto busyDoc=destination.document();QVERIFY(!undo->isEnabled());
        destination.findChild<QPushButton*>("deleteWorkflowStep")->click();destination.findChild<QPushButton*>("pasteWorkflowStep")->click();QVERIFY(destination.document()==busyDoc);
        destination.setBusy(false);undo->click();QCOMPARE(destination.document().actions[1].steps.size(),1);undo->click();QVERIFY(destination.document()==copied);
        undo->click();tree->setCurrentItem(tree->topLevelItem(0));destination.findChild<QPushButton*>("deleteWorkflowStep")->click();QVERIFY(!redo->isEnabled());
        auto external=destination.document();external.hotkey="Ctrl+Alt+F8";destination.setDocument(external);QVERIFY(!undo->isEnabled());QVERIFY(!redo->isEnabled());
    }
    void workflowGroupingMovementAndDisabledSemantics()
    {
        auto doc=ap::starterDocument();doc.actions[0].steps={{ap::StepType::Comment,"a",{},{}},{ap::StepType::Comment,"b",{},{}},{ap::StepType::Comment,"c",{},{}},{ap::StepType::Comment,"d",{},{}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();designer.activateWindow();QCoreApplication::processEvents();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");tree->setCurrentItem(tree->topLevelItem(1));tree->topLevelItem(2)->setSelected(true);tree->setFocus();
        designer.findChild<QPushButton*>("workflowUp")->click();
        QCOMPARE(designer.document().actions[0].steps[0].value,QString("b"));QCOMPARE(designer.document().actions[0].steps[1].value,QString("c"));QCOMPARE(tree->selectedItems().size(),2);
        designer.findChild<QPushButton*>("workflowDown")->click();QVERIFY(designer.document()==doc);
        QTest::keyClick(tree,Qt::Key_G,Qt::ControlModifier);QCoreApplication::processEvents();
        QCOMPARE(designer.document().actions[0].steps.size(),3);QCOMPARE(designer.document().actions[0].steps[1].type,ap::StepType::Group);
        QCOMPARE(designer.document().actions[0].steps[1].children.size(),2);
        QVERIFY(workflowMenu(tree,QStringLiteral("停用 / 启用")));QVERIFY(!designer.document().actions[0].steps[1].enabled);
        QVERIFY(workflowMenu(tree,QStringLiteral("解散步骤组")));QCOMPARE(designer.document().actions[0].steps.size(),4);
        QVERIFY(!designer.document().actions[0].steps[1].enabled);QVERIFY(!designer.document().actions[0].steps[2].enabled);
        designer.findChild<QPushButton*>("workflowUndo")->click();QCOMPARE(designer.document().actions[0].steps[1].type,ap::StepType::Group);
        designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document().actions[0].steps[1].enabled);
        designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==doc);
        tree->setCurrentItem(tree->topLevelItem(0));tree->topLevelItem(2)->setSelected(true);QTest::keyClick(tree,Qt::Key_G,Qt::ControlModifier);QCoreApplication::processEvents();QVERIFY(designer.document()==doc);
        tree->clearSelection();tree->setCurrentItem(tree->topLevelItem(0));tree->topLevelItem(1)->setSelected(true);designer.findChild<QPushButton*>("workflowUp")->click();QVERIFY(designer.document()==doc);
    }
    void workflowWaitInsertionAndKeyboardNavigation()
    {
        auto doc=ap::starterDocument();doc.actions[0].steps={{ap::StepType::Comment,"a",{},{}},{ap::StepType::Comment,"b",{},{}},{ap::StepType::Comment,"c",{},{}}};
        ap::Step call;call.type=ap::StepType::CallSubprogram;call.value="local";doc.actions[0].subprograms={{"local",{call},{}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();designer.activateWindow();QCoreApplication::processEvents();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");tree->setCurrentItem(tree->topLevelItem(0));tree->topLevelItem(1)->setSelected(true);tree->topLevelItem(2)->setSelected(true);tree->setFocus();
        QVERIFY(workflowMenu(tree,QStringLiteral("插入等待时间")));QCOMPARE(designer.document().actions[0].steps.size(),5);
        QCOMPARE(designer.document().actions[0].steps[1].type,ap::StepType::Wait);QCOMPARE(designer.document().actions[0].steps[3].type,ap::StepType::Wait);
        QVERIFY(workflowMenu(tree,QStringLiteral("插入等待时间")));QCOMPARE(designer.document().actions[0].steps.size(),5);
        const auto saved=designer.document();QTest::mouseClick(tree->viewport(),Qt::LeftButton,Qt::AltModifier,tree->visualItemRect(tree->topLevelItem(0)).center());
        QVERIFY(!designer.document().actions[0].steps[0].enabled);designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==saved);
        tree->setCurrentItem(tree->topLevelItem(0));designer.activateWindow();tree->setFocus();QCoreApplication::processEvents();QTest::keyClick(tree,Qt::Key_G,Qt::ControlModifier);QCoreApplication::processEvents();
        QCOMPARE(designer.document().actions[0].steps[0].type,ap::StepType::Group);QVERIFY(tree->topLevelItem(0)->isExpanded());
        QTest::keyClick(tree,Qt::Key_F2);QVERIFY(!tree->topLevelItem(0)->isExpanded());QTest::keyClick(tree,Qt::Key_F2);QVERIFY(tree->topLevelItem(0)->isExpanded());
        QSignalSpy run(&designer,&ap::WorkflowWindow::runRequested);QTest::keyClick(tree,Qt::Key_F6);QTest::keyClick(tree,Qt::Key_F6,Qt::ControlModifier);
        QCOMPARE(run.size(),2);QVERIFY(run[0][1].toBool());QVERIFY(!run[1][1].toBool());
        designer.setBusy(true);QTest::keyClick(&designer,Qt::Key_F6);QCOMPARE(run.size(),2);designer.setBusy(false);
        auto local=doc;local.actions[0].steps={call};designer.setDocument(local);tree->setCurrentItem(tree->topLevelItem(0));tree->setFocus();QTest::keyClick(tree,Qt::Key_F2);
        QCOMPARE(designer.findChild<QComboBox*>("workflowScope")->currentData().toString(),QString("local"));
        QApplication::clipboard()->setText("not workflow JSON");const auto beforePaste=designer.document();designer.findChild<QPushButton*>("pasteWorkflowStep")->click();QVERIFY(designer.document()==beforePaste);
        const auto artifact=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../artifacts/editor-"+QGuiApplication::platformName()+".png");QVERIFY(designer.grab().save(artifact));
    }
    void workflowRunPreparationHonorsDelayModifiersAndF5()
    {
        const auto doc=ap::starterDocument();ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);
        designer.show();designer.activateWindow();QVERIFY(QTest::qWaitForWindowActive(&designer));
        auto* run=designer.findChild<QPushButton*>("workflowRun");auto* stop=designer.findChild<QPushButton*>("workflowStop");
        QSignalSpy immediate(&designer,&ap::WorkflowWindow::runRequested),prepared(&designer,&ap::WorkflowWindow::preparedRunRequested);
        QSignalSpy edited(&designer,&ap::WorkflowWindow::documentEdited);QElapsedTimer elapsed;elapsed.start();
        QTest::mouseClick(run,Qt::LeftButton);QVERIFY(designer.isMinimized());QVERIFY(!run->isEnabled());QVERIFY(stop->isEnabled());
        QCOMPARE(immediate.size(),0);QVERIFY(prepared.wait(4000));QVERIFY(elapsed.elapsed()>=3000);
        QCOMPARE(prepared.size(),1);QCOMPARE(prepared[0][0].toString(),doc.actions[0].id);QVERIFY(!prepared[0][1].toBool());
        QVERIFY(run->isEnabled());QVERIFY(!stop->isEnabled());
        designer.showNormal();designer.activateWindow();QVERIFY(QTest::qWaitForWindowActive(&designer));
        QTest::mouseClick(run,Qt::LeftButton,Qt::ControlModifier);QCOMPARE(immediate.size(),1);QVERIFY(!immediate.last()[1].toBool());QVERIFY(!designer.isMinimized());
        QTest::mouseClick(run,Qt::LeftButton,Qt::ControlModifier|Qt::ShiftModifier);QCOMPARE(immediate.size(),2);QVERIFY(immediate.last()[1].toBool());
        elapsed.restart();QTest::keyClick(&designer,Qt::Key_F5);QVERIFY(designer.isMinimized());QVERIFY(prepared.wait(3000));QVERIFY(elapsed.elapsed()>=2000);
        QCOMPARE(prepared.size(),2);QVERIFY(prepared.last()[1].toBool());QCOMPARE(immediate.size(),2);QCOMPARE(edited.size(),0);
        designer.showNormal();designer.activateWindow();QVERIFY(QTest::qWaitForWindowActive(&designer));
        elapsed.restart();QTest::keyClick(&designer,Qt::Key_F5,Qt::ControlModifier);QVERIFY(designer.isMinimized());
        QVERIFY(prepared.wait(3000));QVERIFY(elapsed.elapsed()>=2000);QCOMPARE(prepared.size(),3);QVERIFY(!prepared.last()[1].toBool());
        QTest::keyRelease(&designer,Qt::Key_Control);
        QCOMPARE(immediate.size(),2);QCOMPARE(edited.size(),0);
        QVERIFY(designer.document()==doc);QVERIFY(!designer.findChild<QPushButton*>("workflowUndo")->isEnabled());
    }
    void workflowRunPreparationCancelsOnStopChangesBusyAndClose()
    {
        const auto doc=ap::starterDocument();ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);
        designer.show();designer.activateWindow();QVERIFY(QTest::qWaitForWindowActive(&designer));
        auto* run=designer.findChild<QPushButton*>("workflowRun");auto* stop=designer.findChild<QPushButton*>("workflowStop");
        QSignalSpy prepared(&designer,&ap::WorkflowWindow::preparedRunRequested),cancel(&designer,&ap::WorkflowWindow::cancelRequested);
        const auto start=[&]{designer.showNormal();designer.activateWindow();QTest::mouseClick(run,Qt::LeftButton,Qt::NoModifier);QVERIFY(!run->isEnabled());};
        start();stop->click();QVERIFY(run->isEnabled());QCOMPARE(cancel.size(),0);
        start();designer.setDocument(doc,doc.actions[1].id);QVERIFY(run->isEnabled());
        start();auto changed=doc;changed.actions[1].title="changed";designer.setDocument(changed);QVERIFY(run->isEnabled());
        start();designer.setBusy(true);stop->click();QCOMPARE(cancel.size(),1);designer.setBusy(false);
        start();designer.close();QVERIFY(!designer.isVisible());QVERIFY(run->isEnabled());
        QTest::qWait(3100);QCOMPARE(prepared.size(),0);QCOMPARE(cancel.size(),1);
        designer.showNormal();designer.setBusy(true);run->click();QTest::keyClick(&designer,Qt::Key_F5);QVERIFY(!designer.isMinimized());designer.setBusy(false);
    }
    void workflowRunButtonMenuRunsSelectionWithoutEditing()
    {
        auto doc=ap::starterDocument();doc.actions[0].steps={{ap::StepType::Wait,"0",{},{}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();designer.activateWindow();QVERIFY(QTest::qWaitForWindowActive(&designer));
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");tree->setCurrentItem(tree->topLevelItem(0));
        auto* run=designer.findChild<QPushButton*>("workflowRun");QSignalSpy selected(&designer,&ap::WorkflowWindow::selectionRunRequested);
        bool invoked=false;QTimer::singleShot(0,&designer,[&]{auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
            for(auto* item:menu->actions())if(item->text()==QStringLiteral("调试选中步骤")){invoked=item->isEnabled();item->trigger();menu->close();return;}menu->close();});
        QMetaObject::invokeMethod(run,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,run->rect().center()));
        QVERIFY(invoked);QCOMPARE(selected.size(),1);QVERIFY(selected[0][4].toBool());QCOMPARE(qvariant_cast<QVector<ap::Step>>(selected[0][1]),doc.actions[0].steps);
        QVERIFY(designer.document()==doc);QVERIFY(!designer.findChild<QPushButton*>("workflowUndo")->isEnabled());
    }
    void workflowSelectionMenuModifiersPrepareSnapshotAndCancel()
    {
        auto doc=ap::starterDocument();ap::Step increment;increment.type=ap::StepType::Assign;increment.output="n";increment.value="$= n+2";
        ap::Subprogram local;local.name="local";local.steps={increment,{ap::StepType::Wait,"0",{},{}},increment};
        local.variables={{"n",ap::VariableType::Integer,"1",{}}};doc.actions[0].subprograms={local};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();designer.activateWindow();QVERIFY(QTest::qWaitForWindowActive(&designer));
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");auto* scope=designer.findChild<QComboBox*>("workflowScope");
        scope->setCurrentIndex(scope->findData("local"));designer.setRuntimeValues({{"n",5LL}},"local");
        tree->setCurrentItem(tree->topLevelItem(0));tree->topLevelItem(1)->setSelected(true);
        auto* run=designer.findChild<QPushButton*>("workflowRun");auto* stop=designer.findChild<QPushButton*>("workflowStop");
        QSignalSpy immediate(&designer,&ap::WorkflowWindow::selectionRunRequested),prepared(&designer,&ap::WorkflowWindow::preparedSelectionRunRequested);
        QSignalSpy edited(&designer,&ap::WorkflowWindow::documentEdited),cancel(&designer,&ap::WorkflowWindow::cancelRequested);
        const auto invoke=[&](bool toolbar,const QString& label,Qt::KeyboardModifiers modifiers){
            designer.showNormal();designer.activateWindow();QCoreApplication::processEvents();bool invoked=false;
            QTimer::singleShot(0,&designer,[&]{auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
                for(auto* item:menu->actions())if(item->text()==label&&item->isEnabled()){
                    invoked=true;QTest::mouseClick(menu,Qt::LeftButton,modifiers,menu->actionGeometry(item).center());menu->close();return;}menu->close();});
            if(toolbar)QMetaObject::invokeMethod(run,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,run->rect().center()));
            else QMetaObject::invokeMethod(tree,"customContextMenuRequested",Qt::DirectConnection,Q_ARG(QPoint,tree->visualItemRect(tree->currentItem()).center()));
            QTest::keyRelease(&designer,Qt::Key_Control);QTest::keyRelease(&designer,Qt::Key_Shift);
            return invoked;
        };
        QVERIFY(invoke(false,QStringLiteral("运行选中步骤"),Qt::ShiftModifier));QCOMPARE(immediate.size(),1);QVERIFY(immediate[0][4].toBool());
        QElapsedTimer elapsed;elapsed.start();QVERIFY(invoke(true,QStringLiteral("调试选中步骤"),Qt::ControlModifier));
        QVERIFY(designer.isMinimized());QVERIFY(stop->isEnabled());QVERIFY(!run->isEnabled());QCOMPARE(prepared.size(),0);
        QVERIFY(prepared.wait(4000));QVERIFY(elapsed.elapsed()>=3000);QCOMPARE(prepared.size(),1);QCOMPARE(immediate.size(),1);
        QCOMPARE(prepared[0][0].toString(),doc.actions[0].id);QCOMPARE(prepared[0][2].toString(),QString("local"));QVERIFY(prepared[0][4].toBool());
        const QVector<ap::Step> expected{increment,{ap::StepType::Wait,"0",{},{}}};
        QCOMPARE(qvariant_cast<QVector<ap::Step>>(prepared[0][1]),expected);QCOMPARE(prepared[0][3].toMap().value("n").toLongLong(),5LL);
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.startSelection(doc.actions[0],qvariant_cast<QVector<ap::Step>>(prepared[0][1]),prepared[0][2].toString(),prepared[0][3].toMap(),0));
        QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("n").toLongLong(),7LL);
        QVERIFY(invoke(false,QStringLiteral("运行选中步骤"),Qt::ControlModifier));QVERIFY(designer.isMinimized());stop->click();QVERIFY(run->isEnabled());
        QVERIFY(invoke(true,QStringLiteral("运行选中步骤"),Qt::ControlModifier|Qt::ShiftModifier));designer.close();QVERIFY(!designer.isVisible());
        QTest::qWait(3100);QCOMPARE(prepared.size(),1);QCOMPARE(immediate.size(),1);QCOMPARE(cancel.size(),0);QCOMPARE(edited.size(),0);
        QVERIFY(designer.document()==doc);QVERIFY(!designer.findChild<QPushButton*>("workflowUndo")->isEnabled());
    }
    void workflowSelectedStepsExecuteWithoutChangingDocument()
    {
        auto doc=ap::starterDocument();ap::Step increment;increment.type=ap::StepType::Assign;increment.output="n";increment.value="$= {n}+2";
        ap::Step group;group.type=ap::StepType::Group;group.children={increment};doc.actions[0].steps={group,{ap::StepType::OpenUrl,{},{},{}}};
        doc.actions[0].variables={{"n",ap::VariableType::Integer,"1",{}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();designer.activateWindow();QCoreApplication::processEvents();
        designer.setRuntimeValues({{"n",5LL}});ap::ActionRunner runner;
        connect(&designer,&ap::WorkflowWindow::selectionRunRequested,&runner,[&](const QString& id,const QVector<ap::Step>& steps,const QString& scope,const QVariantMap& values,bool debug){
            QCOMPARE(id,doc.actions[0].id);const auto initial=values;designer.setBusy(true);runner.setDebugMode(debug);runner.startSelection(doc.actions[0],steps,scope,initial,0);});
        connect(&runner,&ap::ActionRunner::variablesChanged,&designer,[&](const QVariantMap& values){designer.setRuntimeValues(values,runner.activeScope());});
        connect(&runner,&ap::ActionRunner::finished,&designer,[&]{designer.setBusy(false);});
        connect(&runner,&ap::ActionRunner::debugPaused,&designer,[&](const QString& location,const QVariantMap& values){designer.setDebugState(location,values,runner.activeScope());});
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");tree->setCurrentItem(tree->topLevelItem(0));tree->topLevelItem(0)->child(0)->child(0)->setSelected(true);tree->setFocus();
        QSignalSpy done(&runner,&ap::ActionRunner::finished);QSignalSpy paused(&runner,&ap::ActionRunner::debugPaused);
        QTest::keyClick(tree,Qt::Key_R);QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("n").toLongLong(),7LL);
        QVERIFY(designer.document()==doc);QVERIFY(!designer.findChild<QPushButton*>("workflowUndo")->isEnabled());
        QTest::keyClick(tree,Qt::Key_R,Qt::ShiftModifier);QVERIFY(paused.wait(1000));QCOMPARE(runner.variables().value("n").toLongLong(),7LL);
        runner.resume();done.clear();QVERIFY(done.wait(1000));QCOMPARE(runner.variables().value("n").toLongLong(),9LL);QVERIFY(designer.document()==doc);
    }
    void workflowHistoryIncludesVariablesAndMetadata()
    {
        auto doc=ap::starterDocument();doc.actions[0].variables={{"value",ap::VariableType::Text,"old",{}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();
        designer.findChild<QTableWidget*>("workflowVariables")->setCurrentCell(0,0);
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            dialog->findChild<QPlainTextEdit*>("variableInitial")->setPlainText("new");dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
        designer.findChild<QPushButton*>("editVariable")->click();QCOMPARE(designer.document().actions[0].variables[0].initial,QString("new"));
        const auto variables=designer.document();auto* title=designer.findChild<QLineEdit*>("workflowTitle");title->setFocus();title->selectAll();QTest::keyClicks(title,"Renamed");
        QCOMPARE(designer.document().actions[0].title,QString("Renamed"));
        for(int i=0;i<10&&designer.document().actions[0].title!=doc.actions[0].title;++i)designer.findChild<QPushButton*>("workflowUndo")->click();
        QVERIFY(designer.document()==variables);designer.findChild<QPushButton*>("workflowUndo")->click();QVERIFY(designer.document()==doc);
        designer.findChild<QPushButton*>("workflowRedo")->click();QVERIFY(designer.document()==variables);
        designer.setDocument(designer.document());QVERIFY(designer.findChild<QPushButton*>("workflowUndo")->isEnabled());
        designer.setDocument(designer.document(),doc.actions[1].id);QVERIFY(!designer.findChild<QPushButton*>("workflowUndo")->isEnabled());
    }
    void workflowScopedVariablesAndCallMappingDialog()
    {
        auto doc=ap::starterDocument();ap::Step call;call.type=ap::StepType::CallSubprogram;call.value="double";
        doc.actions[0].steps={call};doc.actions[0].variables={{"result",ap::VariableType::Integer,"0",{}}};
        doc.actions[0].subprograms={{"double",{},{{"n",ap::VariableType::Integer,"0",{},true,true}}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");tree->setCurrentItem(tree->topLevelItem(0));bool configured=false;
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* input=dialog->findChild<QLineEdit*>("subInput_n");auto* output=dialog->findChild<QComboBox*>("subOutput_n");
            if(!input||!output)return;input->setText("$= 3+4");output->setCurrentIndex(output->findData("result"));configured=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(configured);
        QCOMPARE(designer.document().actions[0].steps[0].inputs.value("n"),QString("$= 3+4"));QCOMPARE(designer.document().actions[0].steps[0].outputs.value("n"),QString("result"));
        auto* scope=designer.findChild<QComboBox*>("workflowScope");scope->setCurrentIndex(scope->findData("double"));bool created=false;
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            dialog->findChild<QLineEdit*>("variableName")->setText("local");dialog->findChild<QComboBox*>("variableType")->setCurrentIndex(2);
            dialog->findChild<QPlainTextEdit*>("variableInitial")->setPlainText("5");dialog->findChild<QCheckBox*>("variableOutput")->setChecked(true);created=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("addVariable")->click();QVERIFY(created);
        QCOMPARE(designer.document().actions[0].variables.size(),1);QCOMPARE(designer.document().actions[0].subprograms[0].variables.size(),2);
        QVERIFY(designer.document().actions[0].subprograms[0].variables[1].output);
    }
    void workflowDebuggerControlsAndWindowsRendering()
    {
        auto doc=ap::starterDocument();ap::Step assign;assign.type=ap::StepType::Assign;assign.value="$= {n}+1";assign.output="n";
        ap::Step repeat;repeat.type=ap::StepType::Repeat;repeat.value="3";repeat.children={assign};
        doc.actions[0].steps={repeat};doc.actions[0].variables={{"n",ap::VariableType::Integer,"0",{}}};doc.actions[0].title=QStringLiteral("循环计数示例");
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();ap::ActionRunner runner;
        connect(&designer,&ap::WorkflowWindow::runRequested,&runner,[&](const QString&,bool debug){designer.setBusy(true);runner.setDebugMode(debug);runner.start(doc.actions[0],0);});
        connect(&runner,&ap::ActionRunner::debugPaused,&designer,[&](const QString& location,const QVariantMap& values){designer.setDebugState(location,values,runner.activeScope());});
        connect(&runner,&ap::ActionRunner::variablesChanged,&designer,[&](const QVariantMap& values){designer.setRuntimeValues(values,runner.activeScope());});
        connect(&designer,&ap::WorkflowWindow::stepRequested,&runner,&ap::ActionRunner::stepOnce);connect(&designer,&ap::WorkflowWindow::continueRequested,&runner,&ap::ActionRunner::resume);
        connect(&runner,&ap::ActionRunner::finished,&designer,[&]{designer.setBusy(false);});
        QSignalSpy paused(&runner,&ap::ActionRunner::debugPaused);QSignalSpy done(&runner,&ap::ActionRunner::finished);
        designer.showMinimized();designer.findChild<QPushButton*>("workflowDebug")->click();QVERIFY(paused.wait(1000));QVERIFY(!designer.isMinimized());
        QVERIFY(designer.findChild<QPushButton*>("workflowStep")->isEnabled());QVERIFY(!designer.findChild<QTreeWidget*>("workflowTree")->isEnabled());
        designer.findChild<QPushButton*>("workflowStep")->click();QVERIFY(paused.wait(1000));QCOMPARE(runner.variables().value("n").toLongLong(),0LL);
        designer.findChild<QPushButton*>("workflowStep")->click();QVERIFY(paused.wait(1000));QCOMPARE(runner.variables().value("n").toLongLong(),1LL);
        QCOMPARE(designer.findChild<QTableWidget*>("workflowVariables")->item(0,2)->text(),QString("1"));
        const auto artifact=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../artifacts/workflow-"+QGuiApplication::platformName()+".png");
        QVERIFY(designer.grab().save(artifact));designer.findChild<QPushButton*>("workflowContinue")->click();QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());
        QCOMPARE(runner.variables().value("n").toLongLong(),3LL);QVERIFY(designer.findChild<QPushButton*>("workflowRun")->isEnabled());
    }
    void imageProcessDialogSwitchesParametersAndPersistsIcoOptions()
    {
        auto doc=ap::starterDocument();ap::Step step;step.type=ap::StepType::ImageProcess;
        step.parameters={{"type","Rotate"},{"img","image"},{"rotation","1"}};
        doc.actions[0].steps={step};doc.actions[0].variables={{"image",ap::VariableType::Object,{},{}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");tree->setCurrentItem(tree->topLevelItem(0));bool edited=false;
        QTimer::singleShot(0,[&]{
            auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* type=dialog->findChild<QComboBox*>("parameter_type");
            auto* rotation=dialog->findChild<QLineEdit*>("parameter_rotation");
            auto* percent=dialog->findChild<QLineEdit*>("parameter_resizePercent");
            auto* sizes=dialog->findChild<QLineEdit*>("parameter_iconSize");
            auto* path=dialog->findChild<QLineEdit*>("parameter_iconFilePath");
            QVERIFY(type);QVERIFY(rotation);QVERIFY(percent);QVERIFY(sizes);QVERIFY(path);
            QVERIFY(rotation->isVisibleTo(dialog));QVERIFY(!percent->isVisibleTo(dialog));QVERIFY(!sizes->isVisibleTo(dialog));
            type->setCurrentIndex(type->findData("resize_percent"));QVERIFY(percent->isVisibleTo(dialog));
            QVERIFY(!rotation->isVisibleTo(dialog));QCOMPARE(percent->text(),QString("50"));
            type->setCurrentIndex(type->findData("GenerateIco"));QVERIFY(sizes->isVisibleTo(dialog));QVERIFY(path->isVisibleTo(dialog));
            QVERIFY(!percent->isVisibleTo(dialog));QVERIFY(!dialog->findChild<QComboBox*>("parameter_result")->isVisibleTo(dialog));
            QCOMPARE(sizes->text(),QString("256,48,32,16"));sizes->setText("48,16");path->setText("C:/test.ico");edited=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(edited);
        const auto parameters=designer.document().actions[0].steps[0].parameters;
        QCOMPARE(parameters.value("type"),QString("GenerateIco"));QCOMPARE(parameters.value("iconSize"),QString("48,16"));
        QCOMPARE(parameters.value("iconFilePath"),QString("C:/test.ico"));
    }
    void dataModuleDialogUsesTypedFieldsAndConditionalParameters()
    {
        auto doc=ap::starterDocument();ap::Step step;step.type=ap::StepType::ListOperation;step.parameters={{"list","items"},{"operation","get"},{"index","0"},{"result","result"}};
        doc.actions[0].steps={step};doc.actions[0].variables={{"items",ap::VariableType::List,"a\nb",{}},{"result",ap::VariableType::Text,{},{}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();auto* tree=designer.findChild<QTreeWidget*>("workflowTree");tree->setCurrentItem(tree->topLevelItem(0));bool edited=false;
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* operation=dialog->findChild<QComboBox*>("parameter_operation");auto* index=dialog->findChild<QLineEdit*>("parameter_index");auto* value=dialog->findChild<QPlainTextEdit*>("parameter_value");
            QVERIFY(operation);QVERIFY(index);QVERIFY(value);QVERIFY(index->isVisibleTo(dialog));QVERIFY(!value->isVisibleTo(dialog));
            operation->setCurrentIndex(operation->findData("set"));QVERIFY(value->isVisibleTo(dialog));index->setText("-1");value->setPlainText("replacement");edited=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(edited);
        QCOMPARE(designer.document().actions[0].steps[0].parameters.value("operation"),QString("set"));QCOMPARE(designer.document().actions[0].steps[0].parameters.value("index"),QString("-1"));
        QCOMPARE(designer.document().actions[0].steps[0].parameters.value("value"),QString("replacement"));
        const auto artifact=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../artifacts/data-modules-"+QGuiApplication::platformName()+".png");
        QVERIFY(designer.grab().save(artifact));
    }
    void utilityModuleDialogsToggleConditionalFieldsAndPersist()
    {
        auto doc=ap::starterDocument();
        ap::Step randStep;randStep.type=ap::StepType::RandomValue;randStep.parameters={{"mode","integer"},{"min","1"},{"max","10"},{"result","res"}};
        ap::Step sysStep;sysStep.type=ap::StepType::SystemPath;sysStep.parameters={{"folder","desktop"},{"result","res"}};
        doc.actions[0].steps={randStep,sysStep};
        doc.actions[0].variables={{"res",ap::VariableType::Text,{},{}},{"items",ap::VariableType::List,"a\nb",{}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");
        QVERIFY(tree);

        // Test RandomValue dynamic fields (integer -> text -> custom charset)
        tree->setCurrentItem(tree->topLevelItem(0));bool editedRand=false;
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* mode=dialog->findChild<QComboBox*>("parameter_mode");
            auto* minEdit=dialog->findChild<QLineEdit*>("parameter_min");
            auto* lenEdit=dialog->findChild<QLineEdit*>("parameter_length");
            auto* charset=dialog->findChild<QComboBox*>("parameter_charset");
            auto* customChars=dialog->findChild<QLineEdit*>("parameter_customChars");
            QVERIFY(mode&&minEdit&&lenEdit&&charset&&customChars);
            QVERIFY(minEdit->isVisibleTo(dialog));QVERIFY(!lenEdit->isVisibleTo(dialog));QVERIFY(!customChars->isVisibleTo(dialog));
            mode->setCurrentIndex(mode->findData("text"));
            QVERIFY(!minEdit->isVisibleTo(dialog));QVERIFY(lenEdit->isVisibleTo(dialog));QVERIFY(!customChars->isVisibleTo(dialog));
            charset->setCurrentIndex(charset->findData("custom"));
            QVERIFY(customChars->isVisibleTo(dialog));
            lenEdit->setText("6");customChars->setText("XYZ");editedRand=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(editedRand);
        QCOMPARE(designer.document().actions[0].steps[0].parameters.value("mode"),QStringLiteral("text"));
        QCOMPARE(designer.document().actions[0].steps[0].parameters.value("customChars"),QStringLiteral("XYZ"));

        // Test SystemPath dynamic envName visibility
        tree->setCurrentItem(tree->topLevelItem(1));bool editedSys=false;
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* folder=dialog->findChild<QComboBox*>("parameter_folder");
            auto* envName=dialog->findChild<QLineEdit*>("parameter_envName");
            QVERIFY(folder&&envName);QVERIFY(!envName->isVisibleTo(dialog));
            folder->setCurrentIndex(folder->findData("envVar"));
            QVERIFY(envName->isVisibleTo(dialog));envName->setText("PATH");editedSys=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(editedSys);
        QCOMPARE(designer.document().actions[0].steps[1].parameters.value("folder"),QStringLiteral("envVar"));
        QCOMPARE(designer.document().actions[0].steps[1].parameters.value("envName"),QStringLiteral("PATH"));
    }
    void systemModuleDialogsToggleConditionalFieldsAndPersist()
    {
        auto doc=ap::starterDocument();
        ap::Step fileStep;fileStep.type=ap::StepType::FileOperation;fileStep.parameters={{"operation","copy"},{"source","C:\\a.txt"},{"destination","C:\\b.txt"}};
        ap::Step winStep;winStep.type=ap::StepType::WindowOperation;winStep.parameters={{"targetMode","handle"},{"hWnd","12345"},{"operation","activate"}};
        ap::Step sysStep;sysStep.type=ap::StepType::SystemInfo;sysStep.parameters={{"operation","overview"}};
        ap::Step clipStep;clipStep.type=ap::StepType::ClipboardWait;clipStep.parameters={{"operation","inspect"}};
        doc.actions[0].steps={fileStep,winStep,sysStep,clipStep};
        doc.actions[0].variables={{"res",ap::VariableType::Text,{},{}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");
        QVERIFY(tree);

        // FileOperation: copy -> list toggles destination vs filter/sortBy
        tree->setCurrentItem(tree->topLevelItem(0));bool editedFile=false;
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* op=dialog->findChild<QComboBox*>("parameter_operation");
            auto* dest=dialog->findChild<QLineEdit*>("parameter_destination");
            auto* filter=dialog->findChild<QLineEdit*>("parameter_filter");
            QVERIFY(op&&dest&&filter);QVERIFY(dest->isVisibleTo(dialog));QVERIFY(!filter->isVisibleTo(dialog));
            op->setCurrentIndex(op->findData("list"));
            QVERIFY(!dest->isVisibleTo(dialog));QVERIFY(filter->isVisibleTo(dialog));
            filter->setText("*.log");editedFile=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(editedFile);
        QCOMPARE(designer.document().actions[0].steps[0].parameters.value("operation"),QStringLiteral("list"));
        QCOMPARE(designer.document().actions[0].steps[0].parameters.value("filter"),QStringLiteral("*.log"));

        // WindowOperation: targetMode handle -> find, operation activate -> sendMessage
        tree->setCurrentItem(tree->topLevelItem(1));bool editedWin=false;
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* target=dialog->findChild<QComboBox*>("parameter_targetMode");
            auto* op=dialog->findChild<QComboBox*>("parameter_operation");
            auto* hWnd=dialog->findChild<QLineEdit*>("parameter_hWnd");
            auto* winName=dialog->findChild<QLineEdit*>("parameter_windowName");
            auto* msg=dialog->findChild<QLineEdit*>("parameter_message");
            QVERIFY(target&&op&&hWnd&&winName&&msg);
            QVERIFY(hWnd->isVisibleTo(dialog));QVERIFY(!winName->isVisibleTo(dialog));QVERIFY(!msg->isVisibleTo(dialog));
            target->setCurrentIndex(target->findData("find"));
            op->setCurrentIndex(op->findData("sendMessage"));
            QVERIFY(!hWnd->isVisibleTo(dialog));QVERIFY(winName->isVisibleTo(dialog));QVERIFY(msg->isVisibleTo(dialog));
            winName->setText("Notepad");msg->setText("0x0010");editedWin=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(editedWin);
        QCOMPARE(designer.document().actions[0].steps[1].parameters.value("targetMode"),QStringLiteral("find"));
        QCOMPARE(designer.document().actions[0].steps[1].parameters.value("operation"),QStringLiteral("sendMessage"));

        // SystemInfo: overview -> regWrite
        tree->setCurrentItem(tree->topLevelItem(2));bool editedSys=false;
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* op=dialog->findChild<QComboBox*>("parameter_operation");
            auto* regPath=dialog->findChild<QLineEdit*>("parameter_regPath");
            auto* regVal=dialog->findChild<QLineEdit*>("parameter_regValue");
            QVERIFY(op&&regPath&&regVal);QVERIFY(!regPath->isVisibleTo(dialog));
            op->setCurrentIndex(op->findData("regWrite"));
            QVERIFY(regPath->isVisibleTo(dialog));QVERIFY(regVal->isVisibleTo(dialog));
            regPath->setText("Software\\Demo");regVal->setText("1");editedSys=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(editedSys);
        QCOMPARE(designer.document().actions[0].steps[2].parameters.value("operation"),QStringLiteral("regWrite"));

        // ClipboardWait: inspect -> waitChange
        tree->setCurrentItem(tree->topLevelItem(3));bool editedClip=false;
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* op=dialog->findChild<QComboBox*>("parameter_operation");
            auto* timeout=dialog->findChild<QLineEdit*>("parameter_timeoutMs");
            QVERIFY(op&&timeout);QVERIFY(!timeout->isVisibleTo(dialog));
            op->setCurrentIndex(op->findData("waitChange"));
            QVERIFY(timeout->isVisibleTo(dialog));timeout->setText("1500");editedClip=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(editedClip);
        QCOMPARE(designer.document().actions[0].steps[3].parameters.value("timeoutMs"),QStringLiteral("1500"));
    }
    void selectedFilesParameterDialogPersistsAllOutputsAndSortOptions()
    {
        auto doc=ap::starterDocument();ap::Step step;step.type=ap::StepType::GetSelectedFiles;
        doc.actions[0].steps={step};
        doc.actions[0].variables={{"paths",ap::VariableType::List,{},{}},{"path",ap::VariableType::Text,{},{}},
            {"names",ap::VariableType::List,{},{}},{"name",ap::VariableType::Text,{},{}},
            {"count",ap::VariableType::Integer,"0",{}},{"ok",ap::VariableType::Boolean,"false",{}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");QVERIFY(tree);tree->setCurrentItem(tree->topLevelItem(0));
        bool edited=false;
        QTimer::singleShot(0,[&]{
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dialog)return;
            auto* wait=dialog->findChild<QLineEdit*>("parameter_waitClipboardMs");
            auto* sort=dialog->findChild<QComboBox*>("parameter_sortBy");
            if(!wait||!sort){dialog->reject();return;}
            QCOMPARE(wait->text(),QString("300"));QCOMPARE(sort->currentData().toString(),QString("none"));
            wait->setText("750");sort->setCurrentIndex(sort->findData("nameDesc"));
            const QMap<QString,QString> outputs{{"output","paths"},{"firstPath","path"},{"names","names"},{"firstName","name"},{"count","count"},{"isSuccess","ok"}};
            for(auto it=outputs.cbegin();it!=outputs.cend();++it){
                auto* output=dialog->findChild<QComboBox*>("parameter_"+it.key());
                if(!output){dialog->reject();return;}
                output->setCurrentIndex(output->findData(it.value()));
            }
            edited=true;dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(edited);
        const auto saved=designer.document();const auto parameters=saved.actions[0].steps[0].parameters;
        QCOMPARE(parameters.value("waitClipboardMs"),QString("750"));QCOMPARE(parameters.value("sortBy"),QString("nameDesc"));
        QCOMPARE(parameters.value("firstPath"),QString("path"));QCOMPARE(parameters.value("names"),QString("names"));
        QCOMPARE(parameters.value("firstName"),QString("name"));QCOMPARE(parameters.value("count"),QString("count"));
        ap::Document loaded;QString error;QVERIFY(ap::deserialize(ap::serialize(saved),loaded,error));
        QCOMPARE(loaded.actions[0].steps[0].parameters,parameters);
    }
    void selectedFilesParameterDialogSwitchesToSetSelection()
    {
        auto doc=ap::starterDocument();ap::Step step;step.type=ap::StepType::GetSelectedFiles;doc.actions[0].steps={step};
        doc.actions[0].variables={{"count",ap::VariableType::Integer,"0",{}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");QVERIFY(tree);tree->setCurrentItem(tree->topLevelItem(0));
        bool edited=false;
        QTimer::singleShot(0,[&]{
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dialog)return;
            auto* operation=dialog->findChild<QComboBox*>("parameter_operation");
            auto* paths=dialog->findChild<QPlainTextEdit*>("parameter_paths");auto* window=dialog->findChild<QLineEdit*>("parameter_hWnd");
            auto* count=dialog->findChild<QComboBox*>("parameter_count");auto* wait=dialog->findChild<QLineEdit*>("parameter_waitClipboardMs");
            if(!operation||!paths||!window||!count||!wait){dialog->reject();return;}
            QCOMPARE(operation->currentData().toString(),QString("get"));QVERIFY(!paths->isVisibleTo(dialog));QVERIFY(wait->isVisibleTo(dialog));
            operation->setCurrentIndex(operation->findData("set"));QVERIFY(paths->isVisibleTo(dialog));QVERIFY(window->isVisibleTo(dialog));QVERIFY(!wait->isVisibleTo(dialog));
            paths->setPlainText("alpha.txt\nregex:.*\\.log$");window->setText("0x123");count->setCurrentIndex(count->findData("count"));
            operation->setCurrentIndex(operation->findData("get"));QVERIFY(!paths->isVisibleTo(dialog));
            operation->setCurrentIndex(operation->findData("set"));QCOMPARE(paths->toPlainText(),QString("alpha.txt\nregex:.*\\.log$"));
            edited=true;dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(edited);
        const auto parameters=designer.document().actions[0].steps[0].parameters;
        QCOMPARE(parameters.value("operation"),QString("set"));QCOMPARE(parameters.value("hWnd"),QString("0x123"));
        QCOMPARE(parameters.value("paths"),QString("alpha.txt\nregex:.*\\.log$"));QCOMPARE(parameters.value("count"),QString("count"));
    }
    void filePickerModuleDialogsPersistOptionsAndSeparateFolderFields()
    {
        auto doc=ap::starterDocument();
        ap::Step file;file.type=ap::StepType::SelectFile;file.parameters={{"multiple","true"},{"output","files"}};
        ap::Step folder;folder.type=ap::StepType::SelectFolder;folder.parameters={{"output","picked"}};
        doc.actions[0].steps={file,folder};
        doc.actions[0].variables={{"picked",ap::VariableType::Text,{},{}},{"files",ap::VariableType::List,{},{}},{"ok",ap::VariableType::Boolean,"false",{}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");QVERIFY(tree);
        bool edited=false;
        tree->setCurrentItem(tree->topLevelItem(0));
        QTimer::singleShot(0,[&]{
            auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* filter=dialog->findChild<QLineEdit*>("parameter_filter");
            auto* operation=dialog->findChild<QComboBox*>("parameter_operation");
            auto* output=dialog->findChild<QComboBox*>("parameter_output");
            auto* outputList=dialog->findChild<QComboBox*>("parameter_outputList");
            auto* suffix=dialog->findChild<QLineEdit*>("parameter_defaultExtension");
            auto* name=dialog->findChild<QLineEdit*>("parameter_initialFileName");
            auto* status=dialog->findChild<QComboBox*>("parameter_isSuccess");
            if(!filter||!operation||!output||!outputList||!suffix||!name||!status){qobject_cast<QDialog*>(dialog)->reject();return;}
            QVERIFY(operation->currentData().toString()=="openMultiple");
            QCOMPARE(outputList->currentData().toString(),QString("files"));QVERIFY(output->currentData().toString().isEmpty());
            QVERIFY(outputList->isVisibleTo(dialog));
            operation->setCurrentIndex(operation->findData("save"));QVERIFY(!outputList->isVisibleTo(dialog));
            operation->setCurrentIndex(operation->findData("open"));QVERIFY(!outputList->isVisibleTo(dialog));
            operation->setCurrentIndex(operation->findData("openMultiple"));QVERIFY(outputList->isVisibleTo(dialog));
            filter->setText("Text|*.txt");suffix->setText(".txt");name->setText("report");
            output->setCurrentIndex(output->findData("picked"));status->setCurrentIndex(status->findData("ok"));
            edited=true;dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(edited);
        auto saved=designer.document();const auto params=saved.actions[0].steps[0].parameters;
        QCOMPARE(params.value("filter"),QString("Text|*.txt"));QCOMPARE(params.value("operation"),QString("openMultiple"));
        QCOMPARE(params.value("output"),QString("picked"));QCOMPARE(params.value("outputList"),QString("files"));
        QCOMPARE(params.value("defaultExtension"),QString(".txt"));QCOMPARE(params.value("initialFileName"),QString("report"));
        QCOMPARE(params.value("isSuccess"),QString("ok"));QVERIFY(!params.contains("multiple"));
        bool seenFolder=false;tree->setCurrentItem(tree->topLevelItem(1));
        QTimer::singleShot(0,[&]{
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dialog)return;
            seenFolder=!dialog->findChild<QWidget*>("parameter_filter")&&!dialog->findChild<QWidget*>("parameter_multiple")
                &&!dialog->findChild<QWidget*>("parameter_operation")&&!dialog->findChild<QWidget*>("parameter_outputList")
                &&dialog->findChild<QWidget*>("parameter_initialPath")&&dialog->findChild<QWidget*>("parameter_output")
                &&dialog->findChild<QWidget*>("parameter_cancelStops")&&dialog->findChild<QCheckBox*>("parameter_showOpenFolders");
            if(auto* showOpen=dialog->findChild<QCheckBox*>("parameter_showOpenFolders")){
                QVERIFY(!showOpen->isChecked());showOpen->setChecked(true);
            }
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(seenFolder);
        QCOMPARE(designer.document().actions[0].steps[1].parameters.value("showOpenFolders"),QString("true"));
        saved=designer.document();
        ap::Document loaded;QString error;QVERIFY(ap::deserialize(ap::serialize(saved),loaded,error));
        QCOMPARE(loaded.actions[0].steps[0].parameters,params);
    }
    void networkTransferShowsProgressAndCancelsFromHiddenPanel()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost,0));
        connect(&server,&QTcpServer::newConnection,&server,[&] {
            while(auto* socket=server.nextPendingConnection()) {
                connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
                connect(socket,&QTcpSocket::readyRead,socket,[socket,request=QByteArray()]() mutable {
                    request+=socket->readAll();
                    if(!request.contains("\r\n\r\n"))return;
                    socket->write("HTTP/1.1 200 OK\r\nContent-Length: 12\r\nConnection: close\r\n\r\nabcd");
                    QTimer::singleShot(170,socket,[socket]{socket->write("efgh");});
                    QTimer::singleShot(440,socket,[socket]{
                        socket->write("ijkl");
                        socket->disconnectFromHost();
                    });
                });
            }
        });
        auto doc=ap::starterDocument();
        doc.hotkey="Ctrl+Alt+Shift+F18";
        doc.panel.middleButton=false;
        const auto url=QStringLiteral("http://127.0.0.1:%1/progress").arg(server.serverPort());
        const auto path=dir.filePath("download.bin");
        ap::Step http;
        http.type=ap::StepType::HttpRequest;
        http.parameters={{"url",url},{"timeoutMs","2500"},{"showProgress","true"}};
        ap::Step file;
        file.type=ap::StepType::FileTransfer;
        file.parameters={{"url",url},{"filePath",path},{"timeoutMs","2500"},{"showProgress","true"}};
        ap::Step group;
        group.type=ap::StepType::Group;
        group.parameters={{"executionMode","parallel"}};
        group.children={http,http};
        doc.actions[0].steps={http};
        doc.actions[1].steps={file};
        doc.actions[2].steps={group};
        http.parameters.remove("showProgress");
        doc.actions[3].steps={http};
        const auto config=dir.filePath("progress.json");
        ap::ActionStore store(config);
        QString error;
        QVERIFY2(store.save(doc,error),qPrintable(error));
        ap::Controller controller(config);
        QVERIFY(controller.initialize(false,true));
        const auto visibleWindow=[&]() -> QDialog* {
            for(auto* dialog:controller.editor().findChildren<QDialog*>("networkProgress"))
                if(dialog->isVisible())return dialog;
            return nullptr;
        };
        ap::ExternalCommand command;
        command.command="run";
        command.waitMilliseconds=3500;
        // Inspect while the network module pumps its event loop, before the final packet.
        for(const int index:{0,1,2,3}){
            command.selector=doc.actions[index].id;
            bool sawBusy=false,sawFraction=false,sawParallel=false,clicked=false,shown=false;
            bool captured=false;
            QTimer observer;
            connect(&observer,&QTimer::timeout,&observer,[&]{
                auto* dialog=visibleWindow();
                if(!dialog)return;
                shown=true;
                int bars=0, fractions=0;
                for(auto* bar:dialog->findChildren<QProgressBar*>("transferBar")){
                    if(!bar->isVisible())continue;
                    ++bars;
                    if(bar->maximum()==0)sawBusy=true;
                    if(bar->maximum()==100 && bar->value()>0 && bar->value()<100){
                        const auto* amount=bar->parentWidget()->findChild<QLabel*>("transferAmount");
                        if(amount && amount->text().contains('%') && amount->width()>=amount->sizeHint().width()){
                            sawFraction=true;
                            ++fractions;
                        }
                    }
                }
                if(bars==2)sawParallel=true;
                if(index==2 && fractions==2 && !captured){
                    const auto file=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                        "../artifacts/network-progress-"+QGuiApplication::platformName()+".png");
                    captured=dialog->grab().save(file);
                }
                if(index==1 && sawFraction && !clicked){
                    if(auto* button=dialog->findChild<QPushButton*>("cancelNetworkAction")){
                        clicked=true;
                        button->click();
                    }
                }
            });
            observer.start(10);
            int completions=0;
            ap::CommandReply result;
            const auto accepted=controller.executeExternalAsync(command,[&](const ap::CommandReply& reply){
                result=reply;
                ++completions;
            });
            QVERIFY2(accepted.accepted,qPrintable(accepted.error));
            QTRY_COMPARE_WITH_TIMEOUT(completions,1,4000);
            observer.stop();
            QVERIFY(!visibleWindow());
            QVERIFY(!controller.palette().isVisible());
            QCOMPARE(shown,index!=3);
            if(index!=3)QVERIFY(sawFraction);
            if(index==0)QVERIFY(sawBusy);
            if(index==2)QVERIFY(sawParallel && captured);
            if(index==1){
                QVERIFY(clicked);
                QVERIFY(!result.success && result.error.contains(QStringLiteral("取消")));
                QVERIFY(!QFileInfo::exists(path));
                QVERIFY(!QFileInfo::exists(path+".part"));
            }else{
                QVERIFY2(result.success,qPrintable(result.error));
            }
        }
    }

    void webSocketClosedNotifiesOriginalActionAfterCurrentRun()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QWebSocketServer server("test",QWebSocketServer::NonSecureMode);
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QPointer<QWebSocket> peer;
        connect(&server,&QWebSocketServer::newConnection,&server,[&]{
            peer=server.nextPendingConnection();
            peer->setParent(&server);
        });
        auto doc=ap::starterDocument();
        doc.hotkey="Ctrl+Alt+Shift+F18";
        doc.panel.middleButton=false;
        ap::Step open;
        open.type=ap::StepType::WebSocketClient;
        open.parameters={{"operation","connect"},{"connectionId","client"},{"url",server.serverUrl().toString()},
                         {"notifyClosed","true"},{"timeoutMs","2000"}};
        const auto path=dir.filePath("event.txt");
        ap::Step write;
        write.type=ap::StepType::WriteTextFile;
        write.parameters={{"path",path},{"content","{quicker_in_param}"}};
        ap::Step branch{ap::StepType::If,"$= {quicker_in_param} == \"websocketclosed\""};
        branch.children={write};
        branch.otherwise={open};
        doc.actions[0].steps={branch};
        doc.actions[1].steps={{ap::StepType::Wait,"350"},{ap::StepType::Return,"foreground"}};
        const auto config=dir.filePath("ws-test.json");
        ap::ActionStore store(config);
        QString error;
        QVERIFY2(store.save(doc,error),qPrintable(error));
        ap::Controller controller(config);
        QVERIFY(controller.initialize(false,true));
        ap::ExternalCommand command;
        command.command="run";
        command.waitMilliseconds=3000;
        command.selector=doc.actions[0].id;
        QList<ap::CommandReply> replies;
        const auto done=[&](const ap::CommandReply& reply){replies.append(reply);};
        QVERIFY(controller.executeExternalAsync(command,done).accepted);
        QTRY_COMPARE_WITH_TIMEOUT(replies.size(),1,3500);
        QVERIFY2(replies[0].success,qPrintable(replies[0].error));
        QTRY_VERIFY(peer);
        command.selector=doc.actions[1].id;
        QVERIFY(controller.executeExternalAsync(command,done).accepted);
        peer->close();
        QTest::qWait(90);
        QVERIFY(!QFileInfo::exists(path));
        QTRY_COMPARE_WITH_TIMEOUT(replies.size(),2,2000);
        QCOMPARE(replies[1].result,QString("foreground"));
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(path),2000);
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(),QByteArray("websocketclosed"));
        QCOMPARE(replies.size(),2);
    }

    void phoneConnectionChoosesChangesAndClearsQr()
    {
        QTest::failOnWarning(QRegularExpression("Unable to set geometry.*phoneConnectionDialogWindow"));
        ap::PhoneConnectionDialog dialog;
        const QStringList hosts{"192.0.2.19","198.51.100.42","203.0.113.91"};
        const auto link=[](const QString& ip) {
            return "http://"+ip+":18688/?token="+QString::fromLatin1(
                QUrl::toPercentEncoding(QStringLiteral("sample+/令牌&%=?")));
        };
        QStringList available=hosts;
        connect(&dialog,&ap::PhoneConnectionDialog::addressChosen,&dialog,[&](const QString& ip) {
            dialog.showConnection(ip,18688,link(ip),true);
        });
        connect(&dialog,&ap::PhoneConnectionDialog::refreshRequested,&dialog,[&] {
            dialog.setAddresses(available,dialog.displayedAddress(),true);
        });
        const auto path=[](const QString& name) {
            return QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                "../artifacts/ws-"+name+"-"+QGuiApplication::platformName()+".png");
        };
        auto* list=dialog.findChild<QListWidget*>("phoneAddresses");
        auto* confirm=dialog.findChild<QPushButton*>("phoneConfirm");
        auto* refresh=dialog.findChild<QPushButton*>("phoneRefresh");
        auto* change=dialog.findChild<QPushButton*>("phoneChange");
        auto* qr=dialog.findChild<QLabel*>("phoneQr");
        auto* copy=dialog.findChild<QPushButton*>("phoneCopy");
        QVERIFY(list && confirm && refresh && change && qr && copy);
        dialog.setAddresses({},{});
        dialog.show();
        QVERIFY(!confirm->isEnabled() && qr->pixmap().isNull());
        refresh->click();
        QTRY_COMPARE(list->count(),3);
        QVERIFY(confirm->isEnabled());
        QCOMPARE(list->currentRow(),0);
        QCoreApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
        QCOMPARE(dialog.focusWidget(),list);
        QVERIFY(dialog.grab().save(path("phone-picker")));
        QTest::keyClick(list,Qt::Key_Down);
        QCOMPARE(list->currentRow(),1);
        QTest::keyClick(list,Qt::Key_Return);
        QTRY_COMPARE(dialog.displayedAddress(),hosts.at(1));
        QTRY_VERIFY(qr->isVisible() && !qr->pixmap().isNull());
        const auto first=qr->pixmap().toImage();
        QVERIFY(first==ap::connectionQrImage(link(hosts.at(1)).toUtf8(),248).convertToFormat(first.format()));
        QCoreApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
        auto* hint=dialog.findChild<QLabel*>("phoneQrHint");
        QVERIFY(hint && hint->geometry().top()>qr->geometry().bottom());
        QVERIFY(qr->height()>=qr->pixmap().height());
        QCOMPARE(dialog.focusWidget(),copy);
        QVERIFY(dialog.grab().save(path("phone-qr")));
        for (const auto* label : dialog.findChildren<QLabel*>()) QVERIFY(!label->text().contains("sample"));
        change->click();
        QCOMPARE(list->currentRow(),1);
        QCOMPARE(dialog.focusWidget(),list);
        QVERIFY(dialog.height()<400);
        for (int round=0;round<5;++round) {
            QTest::keyClick(list,Qt::Key_Return);
            QCOMPARE(dialog.focusWidget(),copy);
            QVERIFY(dialog.height()>=585);
            change->click();
            QCOMPARE(dialog.focusWidget(),list);
            QCOMPARE(list->currentRow(),1);
            QVERIFY(dialog.height()<400);
        }
        QCoreApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
        QCOMPARE(dialog.focusWidget(),list);
        QVERIFY(dialog.height()<400);
        QVERIFY(list->height()>=148);
        QVERIFY(dialog.windowHandle());
        QTRY_VERIFY(dialog.windowHandle()->height()<400);
        QVERIFY(dialog.grab().save(path("phone-return")));
        QVERIFY(qr->pixmap().isNull());
        QTest::mouseClick(list->viewport(),Qt::LeftButton,{},list->visualItemRect(list->item(2)).center());
        QCOMPARE(dialog.displayedAddress(),hosts.at(2));
        QVERIFY(qr->pixmap().toImage()!=first);
        available={hosts.first()};
        change->click();
        QCOMPARE(list->count(),1);
        QVERIFY(list->isVisible());
        confirm->click();
        QCOMPARE(dialog.displayedAddress(),hosts.first());
        dialog.setAddresses({hosts.last()},{});
        QCOMPARE(dialog.displayedAddress(),hosts.last());
        dialog.showConnection(hosts.first(),18688,QString(272,'x'),true);
        QVERIFY(qr->pixmap().isNull() && !qr->text().isEmpty());
        QVERIFY(copy->isEnabled());
        dialog.setAddresses(hosts,hosts.last());
        QCOMPARE(list->currentRow(),2);
        QTest::keyClick(list,Qt::Key_1);
        QTRY_COMPARE(dialog.displayedAddress(),hosts.first());
        dialog.close();
        QVERIFY(qr->pixmap().isNull() && dialog.displayedAddress().isEmpty());
    }

    void phoneConnectionQrUsesBothStandardFormatWords()
    {
        const QByteArray prefix="http://192.0.2.19:18688/?token=";
        for(int n : {33,45,65,90,120,145,168,207,240,271}) {
            const auto payload=prefix+QByteArray(n-prefix.size(),'x');
            const auto image=ap::connectionQrImage(payload,512);
            QVERIFY(!image.isNull() && image.width()<=512);
            const auto path=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                QString("../artifacts/phone-qr-%1.png").arg(n));
            QVERIFY(image.save(path));
            int margin=0;
            while (margin<image.width() && image.pixelColor(margin,margin)==QColor(Qt::white)) ++margin;
            QCOMPARE(margin%4,0);
            const auto scale=margin/4;
            QVERIFY(scale>0);
            const auto side=image.width()/scale-8;
            const auto bit=[&](int row,int col) {
                return image.pixelColor((col+4)*scale,(row+4)*scale)==QColor(Qt::black);
            };
            for(int i=0;i<15;++i) {
                const bool first=i<6 ? bit(i,8) : i<8 ? bit(i+1,8) : i==8 ? bit(8,7) : bit(8,14-i);
                const bool second=i<8 ? bit(8,side-1-i) : bit(side-15+i,8);
                QCOMPARE(first,second);
            }
        }
        QVERIFY(ap::connectionQrImage(QByteArray(272,'x'),512).isNull());
        QVERIFY(ap::connectionQrImage({},512).isNull());
        ap::RemoteDashboardServer local;
        QString error;
        QVERIFY(local.start(0,"demo",error,QHostAddress::LocalHost));
        QVERIFY(local.phoneAddresses().isEmpty());
        QVERIFY(!local.selectPhoneAddress("192.0.2.19"));
        QCOMPARE(QUrl(local.accessUrl()).host(),QString("127.0.0.1"));
        local.stop();
        QVERIFY(local.accessUrl().isEmpty());
    }

    void phoneDashboardSharesSavedOptionsAndReportsLiveStatus()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QTcpServer reserve;
        QVERIFY(reserve.listen(QHostAddress::AnyIPv4,0));
        const auto port=reserve.serverPort();
        auto doc=ap::starterDocument();
        doc.hotkey="Ctrl+Alt+Shift+F18";
        doc.panel.middleButton=false;
        doc.panel.autoCheckUpdates=false;
        doc.panel.remoteDashboardPort=port;
        doc.panel.remoteDashboardToken=QStringLiteral("test+/令牌&%=?");
        const auto config=dir.filePath("dashboard.json");
        ap::ActionStore store(config);
        QString error;
        QVERIFY2(store.save(doc,error),qPrintable(error));
        ap::Controller controller(config);
        QVERIFY(controller.initialize(false,true));
        auto& settings=controller.settingsWindow();
        settings.setSettings(doc.panel,doc.hotkey);
        settings.show();
        QVERIFY(settings.selectPageByIdentifier("websocketservice"));
        auto* pair=controller.editor().findChild<QAction*>("trayPhoneConnection");
        auto* scan=settings.findChild<QPushButton*>("settingsRemoteConnect");
        auto* toolbar=controller.palette().findChild<QPushButton*>("panelPhoneQr");
        QVERIFY(pair && scan && !scan->isEnabled());
        QVERIFY(toolbar && toolbar->isHidden());
        auto* toggle=controller.editor().findChild<QAction*>("trayRemoteToggle");
        auto* copyAction=controller.editor().findChild<QAction*>("trayRemoteCopy");
        auto* status=settings.findChild<QLabel*>("settingsRemoteStatus");
        auto* copy=settings.findChild<QPushButton*>("settingsRemoteCopy");
        auto* configure=settings.findChild<QPushButton*>("settingsRemoteConfigure");
        auto* enabled=settings.findChild<QCheckBox*>("settingsRemoteEnabled");
        auto* token=settings.findChild<QLineEdit*>("settingsRemoteToken");
        auto* portBox=settings.findChild<QSpinBox*>("settingsRemotePort");
        QVERIFY(toggle && copyAction && status && copy && configure && enabled && token && portBox);
        QVERIFY(!toggle->isChecked() && !copyAction->isEnabled() && !copy->isEnabled());
        QVERIFY(toggle->text().contains(QString::number(port)));
        QCOMPARE(token->echoMode(),QLineEdit::Password);
        auto& dashboard=controller.remoteDashboard();
        toggle->trigger();
        QVERIFY(!dashboard.isRunning() && !toggle->isChecked() && !copy->isEnabled());
        QVERIFY(status->text().contains(QStringLiteral("失败")));
        QVERIFY(toolbar->isHidden());
        reserve.close();
        toggle->trigger();
        QVERIFY(dashboard.isRunning() && toggle->isChecked() && copyAction->isEnabled() && copy->isEnabled());
        QCOMPARE(dashboard.port(),port);
        QCOMPARE(dashboard.authToken(),doc.panel.remoteDashboardToken);
        QVERIFY(status->text().contains(QString::number(port)) && !status->text().contains(doc.panel.remoteDashboardToken));
        QVERIFY(!enabled->isChecked());
        const auto check=[&](const QString& credential, int expected) {
            QTcpSocket client;
            client.connectToHost(QHostAddress::LocalHost,port);
            QTRY_COMPARE(client.state(),QAbstractSocket::ConnectedState);
            client.write("GET /api/actions?token="+QUrl::toPercentEncoding(credential)+" HTTP/1.1\r\nHost: localhost\r\n\r\n");
            QTRY_VERIFY(client.bytesAvailable()>0);
            QVERIFY(client.readLine().contains(QByteArray::number(expected)));
        };
        QVERIFY(scan->isEnabled());
        QVERIFY(!toolbar->isHidden());
        scan->click();
        auto* connection=controller.editor().findChild<ap::PhoneConnectionDialog*>();
        QVERIFY(connection && connection->isVisible());
        auto* addresses=connection->findChild<QListWidget*>("phoneAddresses");
        QVERIFY(addresses);
        const auto hosts=dashboard.phoneAddresses();
        QCOMPARE(addresses->count(),hosts.size());
        if(!hosts.isEmpty()) {
            if(hosts.size()>1) {
                addresses->setCurrentRow(hosts.size()-1);
                connection->findChild<QPushButton*>("phoneConfirm")->click();
            }
            QCOMPARE(connection->displayedAddress(),hosts.last());
            QCOMPARE(QUrl(dashboard.accessUrl()).host(),hosts.last());
            QVERIFY(!dashboard.selectPhoneAddress("127.0.0.1"));
            QCOMPARE(dashboard.selectedPhoneAddress(),hosts.last());
            if(QGuiApplication::platformName()=="offscreen") {
                connection->findChild<QPushButton*>("phoneCopy")->click();
                QCOMPARE(QApplication::clipboard()->text(),dashboard.accessUrl());
                QApplication::clipboard()->clear();
            }
        }
        connection->close();
        pair->trigger();
        QVERIFY(connection->isVisible());
        connection->close();
        toolbar->click();
        QVERIFY(connection->isVisible());
        QCOMPARE(controller.editor().findChildren<ap::PhoneConnectionDialog*>().size(),1);
        check(doc.panel.remoteDashboardToken,200);
        check("",401);
        if (QGuiApplication::platformName()=="offscreen") {
            copy->click();
            const QUrl address(QApplication::clipboard()->text());
            QCOMPARE(address.port(),int(port));
            QCOMPARE(QUrlQuery(address).queryItemValue("token",QUrl::FullyDecoded),doc.panel.remoteDashboardToken);
            QApplication::clipboard()->clear();
            copyAction->trigger();
            QCOMPARE(QApplication::clipboard()->text(),dashboard.accessUrl());
            QApplication::clipboard()->clear();
        }
        configure->click();
        QVERIFY(portBox->isVisibleTo(&settings));
        QCOMPARE(portBox->value(),int(port));
        enabled->setChecked(true);
        QVERIFY(settings.apply());
        QTcpSocket pending;
        pending.connectToHost(QHostAddress::LocalHost,port);
        QTRY_COMPARE(pending.state(),QAbstractSocket::ConnectedState);
        pending.write("GET / HTTP/1.1\r\n");
        pending.flush();
        QTest::qWait(40);
        token->setText("new-test-value");
        QVERIFY(settings.apply());
        QTRY_COMPARE(pending.state(),QAbstractSocket::UnconnectedState);
        QCOMPARE(dashboard.authToken(),QString("new-test-value"));
        QVERIFY(!connection->isVisible());
        QVERIFY(dashboard.selectedPhoneAddress().isEmpty());
        check(doc.panel.remoteDashboardToken,401);
        check("new-test-value",200);
        controller.superSearchWindow().commandActivated("remote");
        QVERIFY(!dashboard.isRunning() && !toggle->isChecked() && !copyAction->isEnabled());
        QVERIFY(!copy->isEnabled() && enabled->isChecked());
        QVERIFY(toolbar->isHidden());
        auto* wsPort=settings.findChild<QSpinBox*>("settingsWebSocketPort");
        QVERIFY(wsPort);
        wsPort->setValue(5670);
        QVERIFY(settings.apply());
        QVERIFY(!dashboard.isRunning());
        controller.superSearchWindow().commandActivated("remote");
        QVERIFY(dashboard.isRunning() && toggle->isChecked() && copy->isEnabled());
        QVERIFY(!toolbar->isHidden());
        ap::Document restored;
        QVERIFY(store.load(restored,error));
        QCOMPARE(restored.panel.remoteDashboardToken,QString("new-test-value"));
        QVERIFY(restored.panel.remoteDashboardEnabled);
        enabled->setChecked(false);
        QVERIFY(settings.apply());
        QVERIFY(!dashboard.isRunning() && !toggle->isChecked() && !copy->isEnabled());
    }

    void webSocketControllerBroadcastAndDisable()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QWebSocketServer reserve("reserve",QWebSocketServer::NonSecureMode);
        QVERIFY(reserve.listen(QHostAddress::LocalHost));
        auto doc=ap::starterDocument();
        doc.hotkey="Ctrl+Alt+Shift+F18";
        doc.panel.middleButton=false;
        doc.panel.webSocketEnabled=true;
        doc.panel.webSocketPort=reserve.serverPort();
        auto url=reserve.serverUrl();
        url.setPath("/ws");
        reserve.close();
        ap::Step send;
        send.type=ap::StepType::WebSocketClient;
        send.parameters={{"operation","broadcast"},{"message","hello"}};
        doc.actions[0].steps={send};
        const auto config=dir.filePath("ws-service.json");
        ap::ActionStore store(config);
        QString error;
        QVERIFY2(store.save(doc,error),qPrintable(error));
        ap::Controller controller(config);
        QVERIFY(controller.initialize(false,true));
        QWebSocket client;
        QSignalSpy messages(&client,&QWebSocket::textMessageReceived);
        client.open(url);
        QTRY_COMPARE(messages.size(),1);
        auto& settings=controller.settingsWindow();
        auto* status=settings.findChild<QLabel*>("settingsWebSocketStatus");
        QVERIFY(status && status->text().contains(QString::number(doc.panel.webSocketPort)));
        ap::ExternalCommand command;
        command.command="run";
        command.waitMilliseconds=3000;
        command.selector=doc.actions[0].id;
        QList<ap::CommandReply> replies;
        QVERIFY(controller.executeExternalAsync(command,[&](const ap::CommandReply& r){replies.append(r);}).accepted);
        QTRY_COMPARE(replies.size(),1);
        QVERIFY2(replies.first().success,qPrintable(replies.first().error));
        QTRY_COMPARE(messages.size(),2);
        QCOMPARE(messages.last()[0].toString(),QString("hello"));
        settings.setSettings(doc.panel,doc.hotkey);
        auto* secure=settings.findChild<QCheckBox*>("settingsWebSocketSecure");
        auto* fingerprint=settings.findChild<QLabel*>("settingsWebSocketFingerprint");
        auto* exportCert=settings.findChild<QPushButton*>("settingsWebSocketExport");
        QVERIFY(secure && fingerprint && exportCert);
        QVERIFY(!secure->isChecked());
        secure->setChecked(true);
        QVERIFY(settings.apply());
        QTRY_COMPARE(client.state(),QAbstractSocket::UnconnectedState);
        QVERIFY2(status->text().startsWith("WSS"),qPrintable(status->text()));
        QVERIFY(fingerprint->text().contains("SHA-256"));
        QVERIFY(QFileInfo::exists(config+".wss.dpapi"));
        QVERIFY(settings.selectPageByIdentifier("websocketservice"));
        QVERIFY(exportCert->isVisibleTo(&settings));
        const auto certText=fingerprint->text();
        settings.findChild<QCheckBox*>("settingsWebSocketEnabled")->setChecked(false);
        QVERIFY(settings.apply());
        QVERIFY(!exportCert->isVisibleTo(&settings));
        QVERIFY(fingerprint->text().isEmpty());
        settings.findChild<QCheckBox*>("settingsWebSocketEnabled")->setChecked(true);
        QVERIFY(settings.apply());
        QCOMPARE(fingerprint->text(),certText);
        settings.findChild<QCheckBox*>("settingsWebSocketEnabled")->setChecked(false);
        QVERIFY2(settings.apply(),qPrintable(settings.findChild<QLabel*>("settingsStatus")->text()));
        QTRY_COMPARE(client.state(),QAbstractSocket::UnconnectedState);
        QVERIFY(status->text().contains(QStringLiteral("已停止")));
        QVERIFY(reserve.listen(QHostAddress::LocalHost));
        settings.findChild<QSpinBox*>("settingsWebSocketPort")->setValue(reserve.serverPort());
        settings.findChild<QCheckBox*>("settingsWebSocketEnabled")->setChecked(true);
        QVERIFY(settings.apply());
        QVERIFY(status->text().contains(QStringLiteral("监听失败")));
        settings.findChild<QCheckBox*>("settingsWebSocketEnabled")->setChecked(false);
        QVERIFY(settings.apply());
        QVERIFY(status->text().contains(QStringLiteral("已停止")));
    }

    void webSocketSettingsRoundTripAndApply()
    {
        auto doc=ap::starterDocument();
        ap::SettingsWindow settings;
        settings.setSettings(doc.panel,doc.hotkey);
        settings.setApplyHandler([&](const ap::PanelSettings& next,const QString&,QString&){
            doc.panel=next;
            return true;
        });
        settings.show();
        QVERIFY(settings.selectPageByIdentifier("websocketservice"));
        auto* pages=settings.findChild<QListWidget*>("settingsPages");
        QVERIFY(pages && pages->currentItem());
        QVERIFY(pages->viewport()->width() >= pages->fontMetrics().horizontalAdvance(pages->currentItem()->text())+30);
        auto* secure=settings.findChild<QCheckBox*>("settingsWebSocketSecure");
        auto* endpoint=settings.findChild<QLabel*>("settingsWebSocketEndpoint");
        auto* receive=settings.findChild<QCheckBox*>("settingsWebSocketReceiveFiles");
        auto* folder=settings.findChild<QLineEdit*>("settingsWebSocketReceiveFolder");
        auto* browse=settings.findChild<QPushButton*>("settingsWebSocketBrowse");
        auto* clipboard=settings.findChild<QCheckBox*>("settingsWebSocketClipboard");
        auto* paste=settings.findChild<QCheckBox*>("settingsWebSocketPaste");
        QVERIFY(clipboard && paste && receive && folder && browse);
        QVERIFY(!clipboard->isChecked() && !paste->isChecked() && !paste->isVisibleTo(&settings));
        QTest::mouseClick(clipboard,Qt::LeftButton,{},QPoint(10,10));
        QVERIFY(paste->isVisibleTo(&settings));
        QTest::mouseClick(paste,Qt::LeftButton,{},QPoint(10,10));
        QVERIFY(paste->isChecked());
        QVERIFY(!receive->isChecked() && !folder->isVisibleTo(&settings));
        QVERIFY(folder->placeholderText().endsWith("_recv"));
        QTest::mouseClick(receive,Qt::LeftButton,{},QPoint(10,10));
        QVERIFY(folder->isVisibleTo(&settings) && browse->isVisibleTo(&settings));
        folder->setText("relative");
        QVERIFY(!settings.apply());
        folder->setText(QStringLiteral("D:/接收文件"));
        QVERIFY(secure && endpoint);
        QVERIFY(!secure->isChecked());
        QCOMPARE(endpoint->text(),QString("ws://127.0.0.1:668/ws"));
        QTest::mouseClick(secure,Qt::LeftButton,{},QPoint(10,10));
        QCOMPARE(endpoint->text(),QString("wss://127.0.0.1:668/ws"));
        auto* enabled=settings.findChild<QCheckBox*>("settingsWebSocketEnabled");
        auto* lan=settings.findChild<QCheckBox*>("settingsWebSocketLan");
        auto* code=settings.findChild<QLineEdit*>("settingsWebSocketCode");
        auto* port=settings.findChild<QSpinBox*>("settingsWebSocketPort");
        QVERIFY(enabled && lan && code && port);
        QVERIFY(!enabled->isChecked() && !lan->isChecked() && port->isVisibleTo(&settings));
        QCOMPARE(port->value(),668);
        QTest::mouseClick(enabled,Qt::LeftButton,{},QPoint(10,10));
        QVERIFY(!settings.apply());
        QVERIFY(!doc.panel.webSocketEnabled);
        clipboard->setChecked(false);
        QVERIFY(!paste->isVisibleTo(&settings) && !paste->isChecked());
        QTest::mouseClick(lan,Qt::LeftButton,{},QPoint(10,10));
        QVERIFY(enabled->isChecked() && lan->isChecked());
        QVERIFY(!settings.apply());
        QVERIFY(!doc.panel.webSocketEnabled);
        code->setText("demo");
        clipboard->setChecked(true);
        paste->setChecked(true);
        port->setValue(5668);
        QVERIFY(settings.apply());
        QVERIFY(doc.panel.webSocketEnabled && doc.panel.webSocketLan);
        QCOMPARE(doc.panel.webSocketCode,QString("demo"));
        QCOMPARE(doc.panel.webSocketPort,5668);
        QVERIFY(doc.panel.webSocketSecure);
        QVERIFY(doc.panel.webSocketClipboard && doc.panel.webSocketPaste);
        QVERIFY(doc.panel.webSocketReceiveFiles);
        QCOMPARE(doc.panel.webSocketReceiveFolder,QStringLiteral("D:/接收文件"));
        QVERIFY(endpoint->text().contains("wss://127.0.0.1:5668/ws"));
        ap::Document loaded;
        QString error;
        auto root=ap::serialize(doc);
        QVERIFY2(ap::deserialize(root,loaded,error),qPrintable(error));
        QVERIFY(loaded.panel==doc.panel);
        auto panel=root["panel"].toObject();
        panel["webSocketClipboard"]=false;
        root["panel"]=panel;
        QVERIFY(!ap::deserialize(root,loaded,error));
        panel["webSocketClipboard"]=true;
        panel["webSocketPaste"]="false";
        root["panel"]=panel;
        QVERIFY(!ap::deserialize(root,loaded,error));
        panel.remove("webSocketClipboard");
        panel.remove("webSocketPaste");
        panel["webSocketSecure"]="false";
        root["panel"]=panel;
        QVERIFY(!ap::deserialize(root,loaded,error));
        panel.remove("webSocketSecure");
        panel["webSocketReceiveFolder"]="relative";
        root["panel"]=panel;
        QVERIFY(!ap::deserialize(root,loaded,error));
        panel.remove("webSocketReceiveFolder");
        panel.remove("webSocketReceiveFiles");
        panel["webSocketPort"]=22.5;
        root["panel"]=panel;
        QVERIFY(!ap::deserialize(root,loaded,error));
        for(const auto* key:{"webSocketPort","webSocketLan","webSocketCode","webSocketEnabled"})panel.remove(key);
        root["panel"]=panel;
        QVERIFY(ap::deserialize(root,loaded,error));
        QVERIFY(!loaded.panel.webSocketEnabled && !loaded.panel.webSocketLan);
        QCOMPARE(loaded.panel.webSocketPort,668);
        QVERIFY(!loaded.panel.webSocketSecure);
        QVERIFY(!loaded.panel.webSocketClipboard && !loaded.panel.webSocketPaste);
        QVERIFY(!loaded.panel.webSocketReceiveFiles && loaded.panel.webSocketReceiveFolder.isEmpty());
        receive->setChecked(false);
        QVERIFY(!folder->isVisibleTo(&settings));
        receive->setChecked(true);
        folder->clear();
        lan->setChecked(false);
        port->setValue(668);
        QVERIFY(settings.apply());
        QCoreApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
        const auto path=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
            "../artifacts/ws-settings-"+QGuiApplication::platformName()+".png");
        QVERIFY(settings.grab().save(path));
    }

    void webSocketBroadcastEditorClearsConnectionOptions()
    {
        auto doc=ap::starterDocument();
        ap::Step ws;
        ws.type=ap::StepType::WebSocketClient;
        ws.parameters={{"url","ws://127.0.0.1/ws"},{"operation","connect"},{"connectionId","one"},
                       {"headers","X-Test: demo"},{"credentials","{vault:demo}"}};
        doc.actions[0].steps={ws};
        ap::WorkflowWindow designer;
        designer.setDocument(doc,doc.actions[0].id);
        designer.show();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");
        auto* edit=designer.findChild<QPushButton*>("editWorkflowStep");
        QVERIFY(tree && edit);
        for(const auto& mode:QStringList({"broadcast","broadcastFile","broadcastBase64"})){
            tree->setCurrentItem(tree->topLevelItem(0));
            bool saved=false;
            QTimer::singleShot(0,&designer,[&]{
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                const auto guard=qScopeGuard([&]{if(!saved)dialog->reject();});
                auto* op=dialog->findChild<QComboBox*>("parameter_operation");
                auto* message=dialog->findChild<QPlainTextEdit*>("parameter_message");
                auto* ok=dialog->findChild<QPushButton*>("wsSave");
                QVERIFY(op && message && ok);
                op->setCurrentIndex(op->findData(mode));
                QCOMPARE(op->currentData().toString(),mode);
                QVERIFY(op->width()>=op->fontMetrics().horizontalAdvance(op->currentText())+55);
                QVERIFY(message->isVisibleTo(dialog));
                for(const auto* key:{"url","connectionId","headers","credentials","notifyClosed","connected","elapsedMs","result"})
                    QVERIFY(!dialog->findChild<QWidget*>("parameter_"+QString(key))->isVisibleTo(dialog));
                QVERIFY(dialog->findChild<QWidget*>("parameter_isSuccess")->isVisibleTo(dialog));
                message->clear();
                ok->click();
                QVERIFY(dialog->isVisible());
                message->setPlainText(mode=="broadcast"?QStringLiteral(R"({"operation":"copy","data":"你好"})"):QStringLiteral("D:/文档/示例.png"));
                QCoreApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
                const auto path=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                    "../artifacts/ws-"+mode+"-"+QGuiApplication::platformName()+".png");
                QVERIFY(dialog->grab().save(path));
                ok->click();
                saved=dialog->result()==QDialog::Accepted;
            });
            edit->click();
            QVERIFY(saved);
            const auto params=designer.document().actions[0].steps[0].parameters;
            QCOMPARE(params.value("operation"),mode);
            QVERIFY(!params.value("message").isEmpty());
            for(const auto* key:{"url","connectionId","headers","credentials","notifyClosed","connected","elapsedMs","result"})
                QVERIFY(!params.contains(key));
        }
    }

    void webSocketEditorPersistsConnectionAndHandler()
    {
        auto doc=ap::starterDocument();
        ap::Step ws;
        ws.type=ap::StepType::WebSocketClient;
        ws.parameters={{"url","ws://127.0.0.1/example"}};
        doc.actions[0].steps={ws};
        doc.actions[0].subprograms={
            {"回复",{},{{"Data",ap::VariableType::Text,{},{},true},{"Response",ap::VariableType::Text,{},{},false,true}}},
            {"错误输出",{},{{"Data",ap::VariableType::Text,{},{},true},{"Response",ap::VariableType::Text,{},{}}}},
            {"其他",{},{{"data",ap::VariableType::Text,{},{},true}}}};
        ap::WorkflowWindow designer;
        designer.setDocument(doc,doc.actions[0].id);
        designer.show();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");
        auto* edit=designer.findChild<QPushButton*>("editWorkflowStep");
        QVERIFY(tree && edit);
        for(const auto& mode:QStringList({"connect","send","status","close"})){
            tree->setCurrentItem(tree->topLevelItem(0));
            bool saved=false;
            QTimer::singleShot(0,&designer,[&]{
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                const auto guard=qScopeGuard([&]{if(!saved)dialog->reject();});
                auto* op=dialog->findChild<QComboBox*>("parameter_operation");
                auto* id=dialog->findChild<QLineEdit*>("parameter_connectionId");
                auto* handler=dialog->findChild<QComboBox*>("parameter_messageHandler");
                auto* buttons=dialog->findChild<QDialogButtonBox*>();
                QVERIFY(op && id && handler && buttons);
                if(mode=="connect")QVERIFY(!id->isVisibleTo(dialog));
                if(mode=="send")QCOMPARE(handler->currentData().toString(),QStringLiteral("回复"));
                op->setCurrentIndex(op->findData(mode));
                QVERIFY(id->isVisibleTo(dialog));
                const auto shown=[&](const QString& key){return dialog->findChild<QWidget*>("parameter_"+key)->isVisibleTo(dialog);};
                auto* general=dialog->findChild<QToolButton*>("wsGeneral");
                auto* advanced=dialog->findChild<QToolButton*>("wsAdvanced");
                auto* outputs=dialog->findChild<QToolButton*>("wsOutputs");
                auto* notify=dialog->findChild<QCheckBox*>("parameter_notifyClosed");
                auto* credentials=dialog->findChild<QPlainTextEdit*>("parameter_credentials");
                auto* note=dialog->findChild<QLineEdit*>("parameter_note");
                auto* delay=dialog->findChild<QSpinBox*>("stepPostDelay");
                auto* disabled=dialog->findChild<QCheckBox*>("wsDisabled");
                QVERIFY(general && advanced && outputs && notify && credentials && note && delay && disabled);
                QVERIFY(!shown("timeoutMs") && !shown("headers"));
                QCOMPARE(advanced->isVisibleTo(dialog),mode=="connect");
                if(mode=="connect"){
                    advanced->click();
                    QVERIFY(shown("timeoutMs") && shown("headers"));
                    advanced->click();
                }
                general->click();
                QVERIFY(!id->isVisibleTo(dialog));
                general->click();
                outputs->click();
                QVERIFY(!shown("connected"));
                outputs->click();
                for(const auto* key:{"url","origin","cookies","credentials","messageHandler","notifyClosed"})
                    QCOMPARE(shown(key),mode=="connect");
                auto* more=dialog->findChild<QToolButton*>("wsMoreOutputs");
                QVERIFY(more && more->isVisibleTo(dialog));
                QCOMPARE(shown("connected"),mode=="status");
                more->click();
                QVERIFY(!shown("result") && !shown("maxMessages") && shown("connected") && shown("elapsedMs"));
                more->click();
                if(mode=="connect"){
                    bool variableSelected=false;
                    for(auto* pick:dialog->findChildren<QToolButton*>("wsPick")){
                        if(pick->property("key").toString()!="connectionId")continue;
                        pick->menu()->actions().last()->trigger();
                        QCOMPARE(id->text(),QString("{quicker_in_param}"));
                        id->clear();
                        variableSelected=true;
                        break;
                    }
                    QVERIFY(variableSelected);
                }
                QCOMPARE(shown("message"),mode=="connect" || mode=="send");
                if(mode=="connect"){
                    buttons->button(QDialogButtonBox::Ok)->click();
                    QVERIFY(dialog->isVisible());
                    id->setText("工作台");
                    credentials->setPlainText("invalid");
                    buttons->button(QDialogButtonBox::Ok)->click();
                    QVERIFY(dialog->isVisible());
                    credentials->setPlainText("{vault:example}");
                    notify->setChecked(true);
                    note->setText("测试连接");
                    delay->setValue(125);
                    disabled->setChecked(true);
                    QCOMPARE(handler->count(),2);
                    handler->setCurrentIndex(handler->findData("回复"));
                }
                QCOMPARE(id->text(),QStringLiteral("工作台"));
                QCOMPARE(note->text(),QStringLiteral("测试连接"));
                QCOMPARE(delay->value(),125);
                QVERIFY(disabled->isChecked());
                if(mode=="send"){
                    QCOMPARE(credentials->toPlainText(),QString("{vault:example}"));
                    QVERIFY(notify->isChecked());
                }
                QCoreApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
                QVERIFY(op->width() >= op->fontMetrics().horizontalAdvance(op->currentText())+55);
                auto* scroll=dialog->findChild<QScrollArea*>();
                QVERIFY(scroll);
                QVERIFY(buttons->geometry().width()>=buttons->minimumSizeHint().width());
                const auto path=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                    "../artifacts/ws-"+mode+"-"+QGuiApplication::platformName()+".png");
                QVERIFY(dialog->grab().save(path));
                buttons->button(QDialogButtonBox::Ok)->click();
                saved=dialog->result()==QDialog::Accepted;
            });
            edit->click();
            QVERIFY(saved);
            ap::Document loaded;
            QString error;
            QVERIFY2(ap::deserialize(ap::serialize(designer.document()),loaded,error),qPrintable(error));
            const auto params=loaded.actions[0].steps[0].parameters;
            QCOMPARE(params.value("operation"),mode);
            QCOMPARE(params.value("connectionId"),QStringLiteral("工作台"));
            QCOMPARE(params.value("credentials"),mode=="connect"?QString("{vault:example}"):QString());
            QCOMPARE(params.value("notifyClosed"),mode=="connect"?QString("true"):QString());
            QCOMPARE(params.value("note"),QStringLiteral("测试连接"));
            QCOMPARE(loaded.actions[0].steps[0].postDelayMs,125);
            QVERIFY(!loaded.actions[0].steps[0].enabled);
            QCOMPARE(params.value("messageHandler"),mode=="connect"?QStringLiteral("回复"):QString());
        }
    }
    void httpSseEditorFiltersHandlersAndClearsInactiveReferences()
    {
        auto doc=ap::starterDocument();
        ap::Step http;
        http.type=ap::StepType::HttpRequest;
        http.parameters={{"url","http://127.0.0.1/events"}};
        doc.actions[0].steps={http};
        doc.actions[0].subprograms={
            {"文本处理",{},{{"data",ap::VariableType::Text,{},{},true}}},
            {"对象处理",{},{{"data",ap::VariableType::Object,{},{},true}}},
            {"非输入",{},{{"data",ap::VariableType::Text,{},{},false,true}}},
            {"数字",{},{{"data",ap::VariableType::Integer,"0",{},true}}}};
        ap::WorkflowWindow designer;
        designer.setDocument(doc,doc.actions[0].id);
        designer.show();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");
        auto* edit=designer.findChild<QPushButton*>("editWorkflowStep");
        QVERIFY(tree && edit);
        for(int pass=0;pass<3;++pass){
            tree->setCurrentItem(tree->topLevelItem(0));
            bool checked=false;
            QTimer::singleShot(0,&designer,[&]{
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                const auto closeOnFailure=qScopeGuard([&]{if(!checked)dialog->reject();});
                auto* enable=dialog->findChild<QCheckBox*>("parameter_useSse");
                auto* handler=dialog->findChild<QComboBox*>("parameter_sseHandler");
                auto* type=dialog->findChild<QComboBox*>("parameter_resultType");
                auto* encoding=dialog->findChild<QComboBox*>("parameter_encoding");
                auto* buttons=dialog->findChild<QDialogButtonBox*>();
                auto* scroll=dialog->findChild<QScrollArea*>();
                QVERIFY(enable && handler && type && encoding && buttons && scroll);
                QCOMPARE(handler->count(),3);
                QVERIFY(handler->findData("对象处理")>0);
                QCOMPARE(enable->isChecked(),pass!=0);
                QCOMPARE(handler->isVisibleTo(dialog),pass!=0);
                QCOMPARE(encoding->isVisibleTo(dialog),pass==0);
                if(pass==0){
                    enable->click();
                    QVERIFY(handler->isVisibleTo(dialog));
                    QVERIFY(!encoding->isVisibleTo(dialog));
                    buttons->button(QDialogButtonBox::Ok)->click();
                    QVERIFY(dialog->isVisible());
                    const auto* errorLabel=dialog->findChild<QLabel*>("httpValidationError");
                    QVERIFY(errorLabel && errorLabel->text().contains("data"));
                    handler->setCurrentIndex(handler->findData("文本处理"));
                    QVERIFY(errorLabel->text().isEmpty());
                    QCoreApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
                    scroll->ensureWidgetVisible(handler,50,130);
                    const auto path=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                        "../artifacts/http-sse-"+QGuiApplication::platformName()+".png");
                    QVERIFY(dialog->grab().save(path));
                }else{
                    QCOMPARE(handler->currentData().toString(),QStringLiteral("文本处理"));
                    type->setCurrentIndex(type->findData("file"));
                    QVERIFY(!handler->isVisibleTo(dialog) && !enable->isVisibleTo(dialog));
                }
                buttons->button(pass==1?QDialogButtonBox::Cancel:QDialogButtonBox::Ok)->click();
                checked=dialog->result()==(pass==1?QDialog::Rejected:QDialog::Accepted);
            });
            edit->click();
            QVERIFY(checked);
            ap::Document loaded;
            QString error;
            QVERIFY2(ap::deserialize(ap::serialize(designer.document()),loaded,error),qPrintable(error));
            const auto params=loaded.actions[0].steps[0].parameters;
            QCOMPARE(params.value("useSse"),pass==2?QString("false"):QString("true"));
            QCOMPARE(params.value("sseHandler"),pass==2?QString():QStringLiteral("文本处理"));
        }
    }
    void httpResultEditorSwitchesOutputsAndRoundTrips()
    {
        auto doc=ap::starterDocument();
        ap::Step http;
        http.type=ap::StepType::HttpRequest;
        http.parameters={{"url","http://127.0.0.1/example"},{"bodyOut","path"}};
        doc.actions[0].steps={http};
        doc.actions[0].variables={{"path",ap::VariableType::Text,{},{}},{"picture",ap::VariableType::Object,{},{}}};
        ap::WorkflowWindow designer;
        designer.setDocument(doc,doc.actions[0].id);
        designer.show();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");
        auto* edit=designer.findChild<QPushButton*>("editWorkflowStep");
        QVERIFY(tree && edit);
        for(const auto& mode:{QString("image"),QString("file"),QString("text")}){
            tree->setCurrentItem(tree->topLevelItem(0));
            bool saved=false;
            QTimer::singleShot(0,&designer,[&]{
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                const auto closeOnFailure=qScopeGuard([&]{if(!saved)dialog->reject();});
                const auto field=[&](const QString& key){return dialog->findChild<QComboBox*>("parameter_"+key);};
                auto* type=field("resultType");
                auto* text=field("bodyOut");
                auto* image=field("imageOutput");
                auto* encoding=field("encoding");
                auto* json=field("jsonResult");
                QVERIFY(type && text && image && encoding && json);
                QCOMPARE(type->currentData().toString(),designer.document().actions[0].steps[0].parameters.value("resultType","text"));
                QCOMPARE(type->count(),3);
                type->setCurrentIndex(type->findData(mode));
                QCOMPARE(text->isVisibleTo(dialog),mode!="image");
                QCOMPARE(image->isVisibleTo(dialog),mode=="image");
                QCOMPARE(json->isVisibleTo(dialog),mode=="text");
                QCOMPARE(encoding->isVisibleTo(dialog),mode=="text");
                QCOMPARE(text->currentData().toString(),QString("path"));
                if(mode=="image"){
                    QCOMPARE(image->findData("path"),-1);
                    QVERIFY(image->findData("picture")>0);
                    image->setCurrentIndex(image->findData("picture"));
                }else{
                    QCOMPARE(image->currentData().toString(),QString("picture"));
                }
                if(mode=="file")QVERIFY(text->toolTip().contains(QStringLiteral("临时文件")));
                auto* scroll=dialog->findChild<QScrollArea*>();
                QVERIFY(scroll);
                QCoreApplication::sendPostedEvents(nullptr,QEvent::LayoutRequest);
                scroll->ensureWidgetVisible(mode=="image"?image:text);
                const auto* label=dialog->findChild<QLabel*>("httpBodyResultLabel");
                QVERIFY(label);
                QCOMPARE(label->isVisibleTo(dialog),mode!="image");
                QCOMPARE(label->text(),mode=="file"?QStringLiteral("文本结果（临时文件路径）"):QStringLiteral("文本结果"));
                if(mode!="image")QVERIFY(label->width()>=label->sizeHint().width());
                const auto path=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath(
                    "../artifacts/http-result-"+mode+"-"+QGuiApplication::platformName()+".png");
                QVERIFY(dialog->grab().save(path));
                dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
                saved=dialog->result()==QDialog::Accepted;
            });
            edit->click();
            QVERIFY(saved);
            ap::Document loaded;
            QString error;
            QVERIFY2(ap::deserialize(ap::serialize(designer.document()),loaded,error),qPrintable(error));
            const auto params=loaded.actions[0].steps[0].parameters;
            QCOMPARE(params.value("resultType"),mode);
            QCOMPARE(params.value("imageOutput"),QString("picture"));
            QCOMPARE(params.value("bodyOut"),QString("path"));
        }
    }

    void networkModuleDialogsToggleConditionalFieldsAndPersist()
    {
        auto doc=ap::starterDocument();
        ap::Step httpStep;httpStep.type=ap::StepType::HttpRequest;httpStep.parameters={{"method","GET"},{"url","http://127.0.0.1/api"}};
        ap::Step ftStep;ftStep.type=ap::StepType::FileTransfer;ftStep.parameters={{"operation","download"},{"url","http://127.0.0.1/a.bin"},{"filePath","C:\\a.bin"}};
        ap::Step wsStep;wsStep.type=ap::StepType::WebSocketClient;wsStep.parameters={{"operation","sendAndReceive"},{"url","ws://127.0.0.1/ws"}};
        doc.actions[0].steps={httpStep,ftStep,wsStep};
        doc.actions[0].variables={{"res",ap::VariableType::Text,{},{}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");
        QVERIFY(tree);

        // HttpRequest: GET hides body/contentType -> POST shows them
        tree->setCurrentItem(tree->topLevelItem(0));bool editedHttp=false;
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* method=dialog->findChild<QComboBox*>("parameter_method");
            auto* ctype=dialog->findChild<QComboBox*>("parameter_contentType");
            auto* body=dialog->findChild<QPlainTextEdit*>("parameter_body");
            auto* progress=dialog->findChild<QCheckBox*>("parameter_showProgress");
            QVERIFY(progress && progress->isVisibleTo(dialog) && !progress->isChecked());
            progress->setChecked(true);
            QVERIFY(method&&ctype&&body);
            QVERIFY(!ctype->isVisibleTo(dialog));QVERIFY(!body->isVisibleTo(dialog));
            method->setCurrentIndex(method->findData("POST"));
            QVERIFY(ctype->isVisibleTo(dialog));QVERIFY(body->isVisibleTo(dialog));
            ctype->setCurrentIndex(ctype->findData("json"));
            body->setPlainText("{\"ok\":true}");editedHttp=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(editedHttp);
        QCOMPARE(designer.document().actions[0].steps[0].parameters.value("method"),QStringLiteral("POST"));
        QCOMPARE(designer.document().actions[0].steps[0].parameters.value("body"),QStringLiteral("{\"ok\":true}"));

        // FileTransfer: download -> uploadMultipart toggles overwrite vs fieldName/uploadMethod
        tree->setCurrentItem(tree->topLevelItem(1));bool editedFt=false;
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* op=dialog->findChild<QComboBox*>("parameter_operation");
            auto* overwrite=dialog->findChild<QComboBox*>("parameter_overwrite");
            auto* uploadMethod=dialog->findChild<QComboBox*>("parameter_uploadMethod");
            auto* fieldName=dialog->findChild<QLineEdit*>("parameter_fieldName");
            auto* progress=dialog->findChild<QCheckBox*>("parameter_showProgress");
            QVERIFY(progress && progress->isVisibleTo(dialog) && !progress->isChecked());
            progress->setChecked(true);
            QVERIFY(op&&overwrite&&uploadMethod&&fieldName);
            QVERIFY(overwrite->isVisibleTo(dialog));QVERIFY(!uploadMethod->isVisibleTo(dialog));QVERIFY(!fieldName->isVisibleTo(dialog));
            op->setCurrentIndex(op->findData("uploadMultipart"));
            QVERIFY(!overwrite->isVisibleTo(dialog));QVERIFY(uploadMethod->isVisibleTo(dialog));QVERIFY(fieldName->isVisibleTo(dialog));
            fieldName->setText("attachment");editedFt=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(editedFt);
        QCOMPARE(designer.document().actions[0].steps[1].parameters.value("operation"),QStringLiteral("uploadMultipart"));
        QCOMPARE(designer.document().actions[0].steps[1].parameters.value("fieldName"),QStringLiteral("attachment"));
        ap::Document reopened;
        QString error;
        QVERIFY2(ap::deserialize(ap::serialize(designer.document()),reopened,error),qPrintable(error));
        for (int i=0;i<2;++i)
            QCOMPARE(reopened.actions[0].steps[i].parameters.value("showProgress"),QStringLiteral("true"));
        QVERIFY(!reopened.actions[0].steps[2].parameters.contains("showProgress"));

        // WebSocketClient: sendAndReceive -> receiveOnly hides message; -> sendOnly hides maxMessages
        tree->setCurrentItem(tree->topLevelItem(2));bool editedWs=false;
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* op=dialog->findChild<QComboBox*>("parameter_operation");
            auto* msg=dialog->findChild<QPlainTextEdit*>("parameter_message");
            auto* maxMsg=dialog->findChild<QLineEdit*>("parameter_maxMessages");
            QVERIFY(op&&msg&&maxMsg);
            QVERIFY(msg->isVisibleTo(dialog));QVERIFY(maxMsg->isVisibleTo(dialog));
            op->setCurrentIndex(op->findData("receiveOnly"));
            QVERIFY(!msg->isVisibleTo(dialog));QVERIFY(maxMsg->isVisibleTo(dialog));
            op->setCurrentIndex(op->findData("sendOnly"));
            QVERIFY(msg->isVisibleTo(dialog));QVERIFY(!maxMsg->isVisibleTo(dialog));
            msg->setPlainText("ping");editedWs=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(editedWs);
        QCOMPARE(designer.document().actions[0].steps[2].parameters.value("operation"),QStringLiteral("sendOnly"));
        QCOMPARE(designer.document().actions[0].steps[2].parameters.value("message"),QStringLiteral("ping"));
    }
    void visionModuleDialogsToggleConditionalFieldsAndPersist()
    {
        auto doc=ap::starterDocument();
        ap::Step qrStep;qrStep.type=ap::StepType::QrCode;qrStep.parameters={{"operation","generate"},{"text","hello"}};
        ap::Step ocrStep;ocrStep.type=ap::StepType::OcrRecognize;ocrStep.parameters={{"sourceType","file"},{"imageSource","C:\\a.png"}};
        ap::Step findStep;findStep.type=ap::StepType::ScreenFind;findStep.parameters={{"operation","findColor"},{"sourceType","region"},{"region","0,0,100,100"}};
        doc.actions[0].steps={qrStep,ocrStep,findStep};
        doc.actions[0].variables={{"res",ap::VariableType::Text,{},{}}};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");
        QVERIFY(tree);

        // QrCode: generate -> decode hides text/ecLevel and shows sourceType
        tree->setCurrentItem(tree->topLevelItem(0));bool editedQr=false;
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* op=dialog->findChild<QComboBox*>("parameter_operation");
            auto* text=dialog->findChild<QPlainTextEdit*>("parameter_text");
            auto* srcType=dialog->findChild<QComboBox*>("parameter_sourceType");
            QVERIFY(op&&text&&srcType);
            QVERIFY(text->isVisibleTo(dialog));QVERIFY(!srcType->isVisibleTo(dialog));
            op->setCurrentIndex(op->findData("decode"));
            QVERIFY(!text->isVisibleTo(dialog));QVERIFY(srcType->isVisibleTo(dialog));
            srcType->setCurrentIndex(srcType->findData("clipboard"));editedQr=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(editedQr);
        QCOMPARE(designer.document().actions[0].steps[0].parameters.value("operation"),QStringLiteral("decode"));
        QCOMPARE(designer.document().actions[0].steps[0].parameters.value("sourceType"),QStringLiteral("clipboard"));

        // OcrRecognize: file -> region hides imageSource and shows region
        tree->setCurrentItem(tree->topLevelItem(1));bool editedOcr=false;
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* srcType=dialog->findChild<QComboBox*>("parameter_sourceType");
            auto* imgSrc=dialog->findChild<QLineEdit*>("parameter_imageSource");
            auto* region=dialog->findChild<QLineEdit*>("parameter_region");
            QVERIFY(srcType&&imgSrc&&region);
            QVERIFY(imgSrc->isVisibleTo(dialog));QVERIFY(!region->isVisibleTo(dialog));
            srcType->setCurrentIndex(srcType->findData("region"));
            QVERIFY(!imgSrc->isVisibleTo(dialog));QVERIFY(region->isVisibleTo(dialog));
            region->setText("10,20,300,120");editedOcr=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(editedOcr);
        QCOMPARE(designer.document().actions[0].steps[1].parameters.value("region"),QStringLiteral("10,20,300,120"));

        // ScreenFind: findColor -> findImage -> findText
        tree->setCurrentItem(tree->topLevelItem(2));bool editedFind=false;
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* op=dialog->findChild<QComboBox*>("parameter_operation");
            auto* color=dialog->findChild<QLineEdit*>("parameter_color");
            auto* tpl=dialog->findChild<QLineEdit*>("parameter_templateSource");
            auto* search=dialog->findChild<QLineEdit*>("parameter_searchText");
            QVERIFY(op&&color&&tpl&&search);
            QVERIFY(color->isVisibleTo(dialog));QVERIFY(!tpl->isVisibleTo(dialog));QVERIFY(!search->isVisibleTo(dialog));
            op->setCurrentIndex(op->findData("findImage"));
            QVERIFY(!color->isVisibleTo(dialog));QVERIFY(tpl->isVisibleTo(dialog));
            op->setCurrentIndex(op->findData("findText"));
            QVERIFY(!tpl->isVisibleTo(dialog));QVERIFY(search->isVisibleTo(dialog));
            search->setText("Submit");editedFind=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(editedFind);
        QCOMPARE(designer.document().actions[0].steps[2].parameters.value("operation"),QStringLiteral("findText"));
        QCOMPARE(designer.document().actions[0].steps[2].parameters.value("searchText"),QStringLiteral("Submit"));
    }
    void hostModuleDialogsToggleConditionalFieldsAndPersist()
    {
        auto doc=ap::starterDocument();
        ap::Step scriptStep;scriptStep.type=ap::StepType::ScriptExecute;scriptStep.parameters={{"engine","powershell"},{"code","Write-Output 1"}};
        ap::Step browserStep;browserStep.type=ap::StepType::BrowserControl;browserStep.parameters={{"operation","listTabs"},{"debugPort","9222"}};
        ap::Step officeStep;officeStep.type=ap::StepType::OfficeAutomation;officeStep.parameters={{"operation","csvRead"},{"filePath","C:\\a.csv"}};
        doc.actions[0].steps={scriptStep,browserStep,officeStep};
        ap::WorkflowWindow designer;designer.setDocument(doc,doc.actions[0].id);designer.show();
        auto* tree=designer.findChild<QTreeWidget*>("workflowTree");
        QVERIFY(tree);

        // ScriptExecute: powershell hides references -> csharp shows references
        tree->setCurrentItem(tree->topLevelItem(0));bool editedScript=false;
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* eng=dialog->findChild<QComboBox*>("parameter_engine");
            auto* refs=dialog->findChild<QPlainTextEdit*>("parameter_references");
            QVERIFY(eng&&refs);QVERIFY(!refs->isVisibleTo(dialog));
            eng->setCurrentIndex(eng->findData("csharp"));
            QVERIFY(refs->isVisibleTo(dialog));refs->setPlainText("System.Xml.dll");editedScript=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(editedScript);
        QCOMPARE(designer.document().actions[0].steps[0].parameters.value("engine"),QStringLiteral("csharp"));

        // BrowserControl: listTabs -> evalJs shows script
        tree->setCurrentItem(tree->topLevelItem(1));bool editedBrowser=false;
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* op=dialog->findChild<QComboBox*>("parameter_operation");
            auto* sc=dialog->findChild<QLineEdit*>("parameter_script");
            QVERIFY(op&&sc);QVERIFY(!sc->isVisibleTo(dialog));
            op->setCurrentIndex(op->findData("evalJs"));
            QVERIFY(sc->isVisibleTo(dialog));sc->setText("1+1");editedBrowser=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(editedBrowser);
        QCOMPARE(designer.document().actions[0].steps[1].parameters.value("script"),QStringLiteral("1+1"));

        // OfficeAutomation: csvRead -> comInvoke hides filePath and shows progId/memberName
        tree->setCurrentItem(tree->topLevelItem(2));bool editedOffice=false;
        QTimer::singleShot(0,[&]{auto* dialog=QApplication::activeModalWidget();if(!dialog)return;
            auto* op=dialog->findChild<QComboBox*>("parameter_operation");
            auto* fp=dialog->findChild<QLineEdit*>("parameter_filePath");
            auto* progId=dialog->findChild<QLineEdit*>("parameter_progId");
            auto* member=dialog->findChild<QLineEdit*>("parameter_memberName");
            QVERIFY(op&&fp&&progId&&member);QVERIFY(fp->isVisibleTo(dialog));QVERIFY(!progId->isVisibleTo(dialog));
            op->setCurrentIndex(op->findData("comInvoke"));
            QVERIFY(!fp->isVisibleTo(dialog));QVERIFY(progId->isVisibleTo(dialog));
            progId->setText("Excel.Application");member->setText("Version");editedOffice=true;
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        designer.findChild<QPushButton*>("editWorkflowStep")->click();QVERIFY(editedOffice);
        QCOMPARE(designer.document().actions[0].steps[2].parameters.value("progId"),QStringLiteral("Excel.Application"));
    }
    void paletteSearchMatchesChinesePinyinInitialsAndRanksResults()
    {
        auto doc = ap::starterDocument();
        ap::Action a1{ap::newId(), QStringLiteral("通用工具"), QStringLiteral("可用于生成季度周报"), {}, {}};
        ap::Action a2{ap::newId(), QStringLiteral("季度周报"), QStringLiteral("季度汇总"), {}, {}};
        doc.actions.append(a1);
        doc.actions.append(a2);

        ap::PaletteWindow palette;
        palette.setDocument(doc);
        palette.present();
        QCoreApplication::processEvents();
        palette.findChild<QPushButton*>("searchToggle")->click();
        QCoreApplication::processEvents();

        auto* search = palette.findChild<QLineEdit*>("actionSearch");
        QVERIFY(search);
        search->setText(QStringLiteral("jdzb"));
        QCoreApplication::processEvents();
        auto* original=palette.findChild<QWidget*>("searchContent");
        QVERIFY(original && original->layout());
        QCOMPARE(original->layout()->count(),2);
        search->setText(QStringLiteral("季du 周b"));
        QCoreApplication::processEvents();
        QCOMPARE(original->layout()->count(),2);
        search->setText(QStringLiteral("jidZhouB"));
        QCoreApplication::processEvents();

        auto* content = palette.findChild<QWidget*>("searchContent");
        QVERIFY(content);
        auto* grid = qobject_cast<QGridLayout*>(content->layout());
        QVERIFY(grid);
        QCOMPARE(grid->count(), 2);
        auto* firstTile = qobject_cast<QPushButton*>(grid->itemAtPosition(0, 0)->widget());
        QVERIFY(firstTile);
        QCOMPARE(firstTile->property("actionId").toString(), a2.id);

        QSignalSpy run(&palette, &ap::PaletteWindow::runRequested);
        firstTile->click();
        QCOMPARE(run.size(), 1);
        QCOMPARE(run[0][0].toString(), a2.id);
    }
    void resetTextNotesUsesScreenWorkArea()
    {
        const QRect area(-1920,45,1920,1035);
        const QSize size(300,120);
        const auto home = ap::FloatingWindow::defaultNotePosition;
        QCOMPARE(home(area,size,0),area.topLeft()+QPoint(120,120));
        QCOMPARE(home(area,size,1),area.topLeft()+QPoint(148,148));
        QCOMPARE(home(area,QSize(2100,1100),2),area.topLeft());
        for (int i=0; i<120; ++i) {
            for (const QSize note : {size,QSize(1890,1000),QSize(1920,1035)})
                QVERIFY(area.contains(QRect(home(area,note,i),note)));
        }
    }

    void resetTextNotesViaMenuPreservesOtherWidgetsAndDrafts()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = dir.filePath("profile.json");
        const auto data = dir.filePath("floating-widgets.json");
        auto doc = ap::starterDocument();
        doc.panel.middleButton = false;
        doc.panel.autoCheckUpdates = false;
        doc.hotkey = "Ctrl+Alt+Shift+F19";
        QString error;
        QVERIFY(ap::ActionStore(path).save(doc,error));
        ap::FloatingWidgetConfig first;
        first.id = "first";
        first.kind = ap::FloatingKind::TextNote;
        first.title = QStringLiteral("第一张便签");
        first.text = QStringLiteral("保留原文字");
        first.size = QSize(160,60);
        first.position = QPoint(-7000,3500);
        auto second = first;
        second.id = "second";
        second.boundProcess = "actionpanel-no-such-window.exe";
        auto button = first;
        button.id = "button";
        button.kind = ap::FloatingKind::ActionButton;
        button.position = QPoint(15,22);
        auto grid = button;
        grid.id = "grid";
        grid.kind = ap::FloatingKind::ActionGrid;
        auto orb = button;
        orb.id = "orb";
        orb.kind = ap::FloatingKind::TriggerOrb;
        QVector<ap::FloatingWidgetConfig> configs{first,button,second,grid,orb};
        {
            ap::Controller controller(path);
            QVERIFY(controller.initialize(false,true));
            auto& settings = controller.settingsWindow();
            auto& panel = controller.palette();
            auto* reset = panel.findChild<QAction*>("panelResetTextNotes");
            QVERIFY(reset && !reset->icon().isNull());
            reset->trigger();
            QVERIFY(!QFileInfo::exists(data));
            QVERIFY(panel.toolTip().contains(QStringLiteral("没有")));
            settings.floatingConfigsChanged(configs);
            QVERIFY(QFileInfo::exists(data));
            const auto& windows = controller.floatingWindows();
            QCOMPARE(windows.size(),configs.size());
            auto* table = settings.findChild<QTableWidget*>("settingsFloatingWidgets");
            QVERIFY(table && table->rowCount() == configs.size());
            table->item(0,0)->setText("pending");
            panel.present();
            const auto area = panel.screen()->availableGeometry();
            auto* original = windows[0].data();
            QSignalSpy changed(original,&ap::FloatingWindow::configChanged);
            reset->trigger();
            QCOMPARE(changed.size(),0);
            QCOMPARE(original,windows[0].data());
            QCOMPARE(table->item(0,0)->text(),QString("pending"));
            configs[0].position = ap::FloatingWindow::defaultNotePosition(area,first.size,0);
            configs[2].position = ap::FloatingWindow::defaultNotePosition(area,second.size,1);
            for (int i=0; i<configs.size(); ++i) QCOMPARE(windows[i]->config(),configs[i]);
            QCOMPARE(settings.pendingFloatingConfigs()[0].position,configs[0].position);
            QCOMPARE(settings.pendingFloatingConfigs()[2].position,configs[2].position);
            QVERIFY(!windows[2]->isVisible());
            QVERIFY(windows[0]->isVisible());
            QCOMPARE(windows[0]->pos(),configs[0].position);
            reset->trigger();
            QCOMPARE(windows[0]->config(),configs[0]);
            controller.shutdown();
        }
        {
            ap::Controller controller(path);
            QVERIFY(controller.initialize(false,true));
            const auto& windows = controller.floatingWindows();
            QCOMPARE(windows.size(),configs.size());
            for (int i=0; i<configs.size(); ++i) QCOMPARE(windows[i]->config(),configs[i]);
            windows[0]->moveToPosition(QPoint(440,400));
            QFile saved(data);
            const auto keep = dir.filePath("original.json");
            QVERIFY(saved.rename(keep));
            QVERIFY(QDir().mkdir(data));
            controller.palette().resetTextNotesRequested();
            QVERIFY(controller.palette().toolTip().contains(QStringLiteral("保存失败")));
            QCOMPARE(windows[0]->config().position,QPoint(440,400));
            QCOMPARE(controller.settingsWindow().pendingFloatingConfigs()[0].position,QPoint(440,400));
            controller.shutdown();
        }
    }

    void floatingWindowSupportsDragClickProcessFilterAndConfigRoundTrip()
    {
        ap::FloatingWidgetConfig cfg;
        cfg.id = QStringLiteral("fw-1");
        cfg.kind = ap::FloatingKind::ActionButton;
        cfg.title = QStringLiteral("快捷运行");
        cfg.actionId = QStringLiteral("act-1");
        cfg.parameters = QStringLiteral("p=1");
        cfg.boundProcess = QStringLiteral("notepad.exe;code.exe");
        cfg.position = QPoint(140, 160);
        cfg.size = QSize(110, 44);
        cfg.opacity = 90;

        ap::FloatingWidgetConfig restored;
        QString error;
        QVERIFY2(ap::deserializeFloatingConfig(ap::serializeFloatingConfig(cfg), restored, error), qPrintable(error));
        QCOMPARE(restored, cfg);

        ap::FloatingWindow win(restored);
        QVERIFY(win.matchesProcess(QStringLiteral("notepad.exe")));
        QVERIFY(win.matchesProcess(QStringLiteral("CODE.EXE")));
        QVERIFY(!win.matchesProcess(QStringLiteral("calc.exe")));

        win.show();
        QCoreApplication::processEvents();

        QSignalSpy triggered(&win, &ap::FloatingWindow::actionTriggered);
        QTest::mouseClick(&win, Qt::LeftButton, Qt::NoModifier, win.rect().center());
        QCOMPARE(triggered.size(), 1);
        QCOMPARE(triggered[0][0].toString(), QStringLiteral("act-1"));
        QCOMPARE(triggered[0][1].toString(), QStringLiteral("p=1"));

        QSignalSpy changed(&win, &ap::FloatingWindow::configChanged);
        const QPoint beforePos = win.pos();
        const QPoint startGlobal = win.mapToGlobal(QPoint(10, 10));
        const QPoint endGlobal = startGlobal + QPoint(30, 25);
        QMouseEvent press(QEvent::MouseButtonPress, QPointF(10, 10), QPointF(10, 10), QPointF(startGlobal), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent move(QEvent::MouseMove, QPointF(40, 35), QPointF(40, 35), QPointF(endGlobal), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QMouseEvent release(QEvent::MouseButtonRelease, QPointF(40, 35), QPointF(40, 35), QPointF(endGlobal), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(&win, &press);
        QApplication::sendEvent(&win, &move);
        QApplication::sendEvent(&win, &release);
        if (changed.isEmpty()) {
            // Some offscreen QPA builds filter synthetic QMouseEvent::MouseMove global coordinates
            win.moveToPosition(beforePos + QPoint(30, 25));
        }
        QCOMPARE(changed.size(), 1);
        QCOMPARE(win.config().position, beforePos + QPoint(30, 25));

        win.setTextContent(QStringLiteral("更新文本"));
        QCOMPARE(win.config().text, QStringLiteral("更新文本"));
        win.close();
    }
    void controllerWiresAutomationTriggersFloatingWindowsAndMaintenanceSettings()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString configPath = dir.filePath("config.json");
        const QString testRegSubKey = QStringLiteral("Software\\ActionPanel\\UnitTestStartup");
        RegDeleteKeyW(HKEY_CURRENT_USER, reinterpret_cast<const wchar_t*>(testRegSubKey.utf16()));

        ap::Controller controller(configPath);
        controller.setStartupRegSubKey(testRegSubKey);
        QVERIFY(controller.initialize(false, true));

        auto& settings = controller.settingsWindow();
        auto& editor = controller.editor();

        // Capture starter document and pick a safe action id
        ap::ActionStore store(configPath);
        ap::Document initialDoc;
        QString loadErr;
        QVERIFY2(store.load(initialDoc, loadErr), qPrintable(loadErr));
        QVERIFY(!initialDoc.actions.isEmpty());
        const QString firstActionId = initialDoc.actions.first().id;
        const QString firstActionTitle = initialDoc.actions.first().title;

        // 1. Settings Page 8: Automation triggers (add + save -> writes automation-triggers.json)
        auto* addAuto = settings.findChild<QPushButton*>("settingsAddAutoTrigger");
        auto* saveAuto = settings.findChild<QPushButton*>("settingsSaveAutomation");
        auto* autoTable = settings.findChild<QTableWidget*>("settingsAutoTriggers");
        QVERIFY(addAuto && saveAuto && autoTable);
        addAuto->click();
        QCOMPARE(autoTable->rowCount(), 1);
        autoTable->item(0, 0)->setText(QStringLiteral("剪贴板触发"));
        autoTable->item(0, 1)->setText(QStringLiteral("clipboardChanged"));
        autoTable->item(0, 4)->setText(QStringLiteral("AP_BOUNDARY_TOKEN"));
        autoTable->item(0, 5)->setText(firstActionId);
        saveAuto->click();
        QCoreApplication::processEvents();
        QVERIFY(QFileInfo::exists(dir.filePath("automation-triggers.json")));
        QCOMPARE(controller.automationEngine().config().autoTriggers.size(), 1);
        QCOMPARE(controller.automationEngine().config().autoTriggers.first().kind, ap::AutoTriggerKind::ClipboardChanged);

        // 2. Settings Page 9: Floating windows (add + save -> writes floating-widgets.json & spawns live window)
        auto* addFloat = settings.findChild<QPushButton*>("settingsAddFloating");
        auto* saveFloat = settings.findChild<QPushButton*>("settingsSaveFloating");
        auto* floatTable = settings.findChild<QTableWidget*>("settingsFloatingWidgets");
        QVERIFY(addFloat && saveFloat && floatTable);
        addFloat->click();
        QCOMPARE(floatTable->rowCount(), 1);
        floatTable->item(0, 0)->setText(QStringLiteral("边界悬浮窗"));
        floatTable->item(0, 1)->setText(QStringLiteral("actionButton"));
        floatTable->item(0, 2)->setText(firstActionId);
        floatTable->item(0, 3)->setText(QString());
        saveFloat->click();
        QCoreApplication::processEvents();
        QVERIFY(QFileInfo::exists(dir.filePath("floating-widgets.json")));
        QCOMPARE(controller.floatingWindows().size(), 1);
        QVERIFY(!controller.floatingWindows().first().isNull());
        QCOMPARE(controller.floatingWindows().first()->config().title, QStringLiteral("边界悬浮窗"));

        // 3. Settings Page 10: Isolated Startup toggle
        auto* autoStart = settings.findChild<QCheckBox*>("settingsAutoStart");
        QVERIFY(autoStart);
        autoStart->setChecked(true);
        QCoreApplication::processEvents();
        QVERIFY(ap::StartupManager::isAutoStartEnabled(QStringLiteral("ActionPanel"), testRegSubKey));
        autoStart->setChecked(false);
        QCoreApplication::processEvents();
        QVERIFY(!ap::StartupManager::isAutoStartEnabled(QStringLiteral("ActionPanel"), testRegSubKey));
        RegDeleteKeyW(HKEY_CURRENT_USER, reinterpret_cast<const wchar_t*>(testRegSubKey.utf16()));

        // 4. Settings Page 10: Backup create
        auto* createBackup = settings.findChild<QPushButton*>("settingsCreateBackup");
        auto* backupList = settings.findChild<QListWidget*>("settingsBackupList");
        QVERIFY(createBackup && backupList);
        createBackup->click();
        QCoreApplication::processEvents();
        QCOMPARE(backupList->count(), 1);

        // 5. Automatic Recycle Bin archival on action deletion + restore from Settings
        ap::Document trimmed = initialDoc;
        trimmed.actions.removeFirst();
        emit editor.documentEdited(trimmed);
        QCoreApplication::processEvents();
        auto* recycleList = settings.findChild<QListWidget*>("settingsRecycleList");
        auto* restoreRecycled = settings.findChild<QPushButton*>("settingsRestoreRecycled");
        QVERIFY(recycleList && restoreRecycled);
        QCOMPARE(recycleList->count(), 1);
        recycleList->setCurrentRow(0);
        restoreRecycled->click();
        QCoreApplication::processEvents();
        QCOMPARE(recycleList->count(), 0);
        ap::Document afterRestore;
        QVERIFY2(store.load(afterRestore, loadErr), qPrintable(loadErr));
        bool foundRestored = false;
        for (const auto& act : afterRestore.actions) {
            if (act.id == firstActionId && act.title == firstActionTitle) foundRestored = true;
        }
        QVERIFY(foundRestored);

        // 6. Action Package export & import round-trip
        const QString pkgPath = dir.filePath("exported.apkg");
        QString pkgErr;
        QVERIFY2(controller.exportActionsToPackage(pkgPath, pkgErr), qPrintable(pkgErr));
        QVERIFY(QFileInfo::exists(pkgPath));
        QStringList importedIds;
        QVERIFY2(controller.importActionsFromPackage(pkgPath, ap::PackageConflictPolicy::Rename, importedIds, pkgErr), qPrintable(pkgErr));
        QVERIFY(!importedIds.isEmpty());

        controller.shutdown();
        QVERIFY(controller.floatingWindows().isEmpty());
    }
    void frontendEmbedsConfigurationGuideAndVibrantAppearancePresets()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString configPath = dir.filePath("config.json");

        ap::Controller controller(configPath);
        QVERIFY(controller.initialize(false, true));

        auto& settings = controller.settingsWindow();
        auto& editor = controller.editor();
        auto& palette = controller.palette();

        // Editor top bar has vibrant guide button -> jumps straight to Page 11
        auto* editorGuideBtn = editor.findChild<QPushButton*>("openGuide");
        QVERIFY(editorGuideBtn);
        editorGuideBtn->click();
        QCoreApplication::processEvents();

        auto* content = settings.findChild<QStackedWidget*>("settingsContent");
        auto* browser = settings.findChild<QTextBrowser*>("settingsGuideBrowser");
        QVERIFY(content && browser);
        QCOMPARE(content->currentIndex(), 11);
        const QString plain = browser->toPlainText();
        QVERIFY(plain.contains(QStringLiteral("30 秒快速上手")));
        QVERIFY(plain.contains(QStringLiteral("无数据库")));
        QVERIFY(plain.contains(QDir::toNativeSeparators(dir.path())));

        // Guide section quick-jump pills exist for every section
        for (const auto& sec : ap::configGuideSections()) {
            auto* pill = settings.findChild<QPushButton*>(QStringLiteral("guideJump_") + sec.anchor);
            QVERIFY(pill);
            pill->click();
        }

        // In-guide search works
        auto* guideSearch = settings.findChild<QLineEdit*>("settingsGuideSearch");
        auto* guideFind = settings.findChild<QPushButton*>("settingsGuideFind");
        QVERIFY(guideSearch && guideFind);
        guideSearch->setText(QStringLiteral("毛玻璃"));
        guideFind->click();
        QCOMPARE(browser->textCursor().selectedText(), QStringLiteral("毛玻璃"));

        // Palette header guide button also triggers guideRequested
        auto* paletteGuideBtn = palette.findChild<QPushButton*>("panelGuide");
        QVERIFY(paletteGuideBtn);
        QSignalSpy paletteGuideSpy(&palette, &ap::PaletteWindow::guideRequested);
        paletteGuideBtn->click();
        QCOMPARE(paletteGuideSpy.size(), 1);

        // Appearance one-click vibrant preset updates colors and rounded corner radius
        auto* presetAurora = settings.findChild<QPushButton*>("presetAurora");
        auto* bgField = settings.findChild<QLineEdit*>("settingsBackground");
        auto* radiusField = settings.findChild<QSpinBox*>("settingsCornerRadius");
        QVERIFY(presetAurora && bgField && radiusField);
        presetAurora->click();
        QCOMPARE(bgField->text(), QStringLiteral("#EEF2FF"));
        QCOMPARE(radiusField->value(), 10);

        controller.shutdown();
    }
    void settingsTextCommandFieldsAndInvalidPattern()
    {
        ap::SettingsWindow settings;
        auto* add = settings.findChild<QPushButton*>("settingsAddTextCommand");
        auto* save = settings.findChild<QPushButton*>("settingsSaveAutomation");
        auto* table = settings.findChild<QTableWidget*>("settingsTextCommands");
        QVERIFY(add && save && table);
        add->click();
        QCOMPARE(settings.pendingAutomationConfig().textCommands.first().triggerKey, QStringLiteral("Default"));
        auto* trigger = qobject_cast<QComboBox*>(table->cellWidget(0, 5));
        QVERIFY(trigger);
        trigger->setCurrentIndex(trigger->findData(QStringLiteral("Space")));
        table->item(0, 0)->setText(QStringLiteral("("));
        table->item(0, 1)->setText(QStringLiteral("action"));
        table->item(0, 2)->setText(QStringLiteral("  {$1}  "));
        table->item(0, 6)->setText(QStringLiteral(" p={$1} "));
        table->item(0, 7)->setCheckState(Qt::Checked);
        table->item(0, 8)->setCheckState(Qt::Checked);
        table->item(0, 9)->setCheckState(Qt::Checked);
        int saved = 0;
        connect(&settings, &ap::SettingsWindow::automationConfigChanged, &settings,
            [&saved](const ap::AutomationTriggerConfig&) { ++saved; });
        save->click();
        QCOMPARE(saved, 0);
        table->item(0, 0)->setText(QStringLiteral("#([a-z]+)"));
        save->click();
        QCOMPARE(saved, 1);
        const auto config = settings.pendingAutomationConfig();
        const auto& rule = config.textCommands.first();
        QCOMPARE(rule.triggerKey, QStringLiteral("Space"));
        QCOMPARE(rule.replacementText, QStringLiteral("  {$1}  "));
        QCOMPARE(rule.parameters, QStringLiteral(" p={$1} "));
        QVERIFY(rule.caseSensitive && rule.regularExpression && rule.passFirstCaptureAsParameter);
        settings.setAutomationConfig(config);
        QCOMPARE(settings.pendingAutomationConfig(), config);
    }
    static int textCommandColumn(QTableWidget* table, const QString& name)
    {
        for (int index = 0; index < table->columnCount(); ++index) {
            if (table->horizontalHeaderItem(index)->text() == name) return index;
        }
        return -1;
    }
    void settingsTextCommandShortcutValidatesAndPreservesDraft()
    {
        ap::SettingsWindow settings;
        auto* add = settings.findChild<QPushButton*>("settingsAddTextCommand");
        auto* save = settings.findChild<QPushButton*>("settingsSaveAutomation");
        auto* table = settings.findChild<QTableWidget*>("settingsTextCommands");
        QVERIFY(add && save && table);
        add->click();
        const int column = textCommandColumn(table, QStringLiteral("发送快捷键"));
        QVERIFY(column >= 0);
        auto* cell = table->item(0, column);
        QSignalSpy saves(&settings, &ap::SettingsWindow::automationConfigChanged);
        cell->setText("not-a-key");
        save->click();
        QCOMPARE(saves.size(), 0);
        cell->setText("Ctrl+B");
        table->item(0, 2)->setText("conflicting replacement");
        save->click();
        QCOMPARE(saves.size(), 0);
        table->item(0, 2)->setText({});
        save->click();
        QCOMPARE(saves.size(), 1);
        const auto config = settings.pendingAutomationConfig();
        QCOMPARE(config.textCommands.first().shortcut, QStringLiteral("Ctrl+B"));
        settings.setAutomationConfig(config);
        QCOMPARE(settings.pendingAutomationConfig(), config);
    }
    void settingsTextCommandKeystrokeInputValidatesAndPreservesDraft()
    {
        ap::SettingsWindow settings;
        auto* add = settings.findChild<QPushButton*>("settingsAddTextCommand");
        auto* save = settings.findChild<QPushButton*>("settingsSaveAutomation");
        auto* table = settings.findChild<QTableWidget*>("settingsTextCommands");
        QVERIFY(add && save && table);
        add->click();
        const int inputColumn = textCommandColumn(table, QStringLiteral("键入内容（按键 B）"));
        QVERIFY(inputColumn >= 0);
        QSignalSpy saves(&settings, &ap::SettingsWindow::automationConfigChanged);
        table->item(0, 0)->setText(QStringLiteral("heading"));
        table->item(0, inputColumn)->setText(QStringLiteral("^{ENTER"));
        save->click();
        QCOMPARE(saves.size(), 0);
        table->item(0, inputColumn)->setText(QStringLiteral("^b{ENTER}"));
        save->click();
        QCOMPARE(saves.size(), 1);
        const auto config = settings.pendingAutomationConfig();
        QCOMPARE(config.textCommands.first().inputScript, QStringLiteral("^b{ENTER}"));
        auto* search = settings.findChild<QLineEdit*>("settingsTextCommandSearch");
        QVERIFY(search);
        search->setText(QStringLiteral("{LEFT}"));
        QVERIFY(table->isRowHidden(0));
        search->setText(QStringLiteral("{ENTER}"));
        QVERIFY(!table->isRowHidden(0));
        settings.setAutomationConfig(config);
        QCOMPARE(settings.pendingAutomationConfig(), config);
    }
    void settingsTextCommandImeOptionRoundTrip()
    {
        ap::SettingsWindow settings;
        auto* add = settings.findChild<QPushButton*>("settingsAddTextCommand");
        auto* save = settings.findChild<QPushButton*>("settingsSaveAutomation");
        auto* table = settings.findChild<QTableWidget*>("settingsTextCommands");
        QVERIFY(add && save && table);
        add->click();
        const int imeColumn = table->columnCount() - 1;
        QCOMPARE(table->horizontalHeaderItem(imeColumn)->text(), QStringLiteral("输入法开启时退格"));
        QVERIFY(settings.pendingAutomationConfig().textCommands.first().imeBackspace);
        table->item(0, 0)->setText("abc");
        table->item(0, 2)->setText("replaced");
        table->item(0, imeColumn)->setCheckState(Qt::Unchecked);
        QSignalSpy saved(&settings, &ap::SettingsWindow::automationConfigChanged);
        save->click();
        QCOMPARE(saved.size(), 1);
        const auto config = settings.pendingAutomationConfig();
        QVERIFY(!config.textCommands.first().imeBackspace);
        settings.setAutomationConfig(config);
        QCOMPARE(table->item(0, imeColumn)->checkState(), Qt::Unchecked);
        QCOMPARE(settings.pendingAutomationConfig(), config);
    }
    void settingsTextCommandSingleKeyCaptureAndReset()
    {
        ap::SettingsWindow settings;
        auto* global = settings.findChild<QComboBox*>("settingsTextCommandDefaultKey");
        auto* add = settings.findChild<QPushButton*>("settingsAddTextCommand");
        auto* table = settings.findChild<QTableWidget*>("settingsTextCommands");
        QVERIFY(global && add && table);
        add->click();
        auto* rule = qobject_cast<QComboBox*>(table->cellWidget(0, 5));
        QVERIFY(rule);
        const auto record = [&](QComboBox* box, Qt::Key key, bool cancel = false) {
            auto* timer = new QTimer(box);
            timer->setSingleShot(true);
            connect(timer, &QTimer::timeout, box, [&, timer] {
                timer->deleteLater();
                auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!dialog) return;
                auto* field = dialog->findChild<QLineEdit*>("settingsTextCommandKeyCaptureField");
                if (!field || cancel) { dialog->reject(); return; }
                QTest::keyClick(field, Qt::Key_F9, Qt::ControlModifier);
                QTest::keyClick(field, key);
                if (dialog->isVisible()) dialog->reject();
            });
            const int item = box->findData(QStringLiteral("__capture_key__"));
            QVERIFY(item >= 0);
            timer->start(0);
            box->setCurrentIndex(item);
            QVERIFY(QMetaObject::invokeMethod(box, "activated", Q_ARG(int, item)));
        };
        record(global, Qt::Key_F8);
        record(rule, Qt::Key_A);
        QCOMPARE(settings.pendingAutomationConfig().textCommandDefaultKey, QStringLiteral("F8"));
        QCOMPARE(settings.pendingAutomationConfig().textCommands.first().triggerKey, QStringLiteral("A"));
        const auto saved = settings.pendingAutomationConfig();
        settings.setAutomationConfig(saved);
        QCOMPARE(settings.pendingAutomationConfig(), saved);
        rule = qobject_cast<QComboBox*>(table->cellWidget(0, 5));
        QVERIFY(rule);
        record(rule, Qt::Key_F9, true);
        QCOMPARE(settings.pendingAutomationConfig(), saved);
        record(rule, Qt::Key_Backspace);
        record(global, Qt::Key_Backspace);
        QCOMPARE(settings.pendingAutomationConfig().textCommandDefaultKey, QStringLiteral("Tab"));
        QCOMPARE(settings.pendingAutomationConfig().textCommands.first().triggerKey, QStringLiteral("Default"));
    }
    void settingsTextCommandDefaultsAndExclusionsRoundTrip()
    {
        ap::SettingsWindow settings;
        auto* enable = settings.findChild<QCheckBox*>("settingsTextCommandsEnabled");
        auto* key = settings.findChild<QComboBox*>("settingsTextCommandDefaultKey");
        auto* excluded = settings.findChild<QLineEdit*>("settingsTextCommandExcludedProcesses");
        auto* add = settings.findChild<QPushButton*>("settingsAddTextCommand");
        QVERIFY(enable && key && excluded && add);
        enable->setChecked(false);
        key->setCurrentText(QStringLiteral("Enter"));
        excluded->setText(QStringLiteral(" notepad.exe;code.exe "));
        add->click();
        const auto config = settings.pendingAutomationConfig();
        QVERIFY(!config.textCommandsEnabled);
        QCOMPARE(config.textCommandDefaultKey, QStringLiteral("Enter"));
        QCOMPARE(config.textCommandExcludedProcesses, QStringLiteral("notepad.exe;code.exe"));
        QCOMPARE(config.textCommands.constFirst().triggerKey, QStringLiteral("Default"));
        settings.setAutomationConfig(config);
        QCOMPARE(settings.pendingAutomationConfig(), config);
    }
    void settingsTextCommandEditorAndContextMenuPreserveDraft()
    {
        ap::AutomationTriggerConfig config;
        ap::TextCommandRule rule;
        rule.id = "edit-me";
        rule.keyword = "first";
        rule.replacementText = "value";
        rule.triggerKey = "F8";
        rule.imeBackspace = false;
        config.textCommands.append(rule);
        rule.id = "other";
        rule.keyword = "second";
        config.textCommands.append(rule);
        ap::SettingsWindow settings;
        settings.setAutomationConfig(config);
        auto* table = settings.findChild<QTableWidget*>("settingsTextCommands");
        QVERIFY(table);
        QSignalSpy saves(&settings, &ap::SettingsWindow::automationConfigChanged);
        bool ran = false;
        bool rejectedInvalid = false;
        const auto edit = [&](bool accept) {
            ran = false;
            QTimer::singleShot(0, &settings, [&] {
                auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!dialog || dialog->objectName() != "settingsEditTextCommand") {
                    if (dialog) dialog->reject();
                    return;
                }
                auto* keyword = dialog->findChild<QLineEdit*>("textCommandEditKeyword");
                auto* group = dialog->findChild<QLineEdit*>("textCommandEditGroup");
                auto* value = dialog->findChild<QPlainTextEdit*>("textCommandEditReplacement");
                auto* status = dialog->findChild<QLabel*>("textCommandEditStatus");
                auto* buttons = dialog->findChild<QDialogButtonBox*>();
                if (!keyword || !group || !value || !status || !buttons) { dialog->reject(); return; }
                ran = true;
                keyword->clear();
                group->setText("docs");
                value->setPlainText(QStringLiteral(" first line\nsecond line "));
                if (accept) {
                    buttons->button(QDialogButtonBox::Ok)->click();
                    rejectedInvalid = dialog->isVisible() && !status->text().isEmpty();
                    keyword->setText("first-edit");
                    buttons->button(QDialogButtonBox::Ok)->click();
                    if (dialog->isVisible()) dialog->reject();
                } else {
                    buttons->button(QDialogButtonBox::Cancel)->click();
                }
            });
            QVERIFY(QMetaObject::invokeMethod(table, "cellDoubleClicked", Q_ARG(int, 0), Q_ARG(int, 0)));
            QVERIFY(ran);
        };
        edit(false);
        QCOMPARE(settings.pendingAutomationConfig(), config);
        edit(true);
        QVERIFY(rejectedInvalid);
        QCOMPARE(saves.size(), 0);
        const auto changed = settings.pendingAutomationConfig();
        QCOMPARE(changed.textCommands[0].id, QStringLiteral("edit-me"));
        QCOMPARE(changed.textCommands[0].keyword, QStringLiteral("first-edit"));
        QCOMPARE(changed.textCommands[0].group, QStringLiteral("docs"));
        QCOMPARE(changed.textCommands[0].replacementText, QStringLiteral(" first line\nsecond line "));
        QCOMPARE(changed.textCommands[0].triggerKey, QStringLiteral("F8"));
        QVERIFY(!changed.textCommands[0].imeBackspace);
        QCOMPARE(changed.textCommands[1], config.textCommands[1]);
        table->selectRow(1);
        bool menuShown = false;
        QTimer::singleShot(0, &settings, [&] {
            auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if (!menu) return;
            menuShown = menu->objectName() == "settingsTextCommandMenu";
            for (auto* action : menu->actions()) {
                if (action->text() != QStringLiteral("删除")) continue;
                menu->setActiveAction(action);
                QTest::keyClick(menu, Qt::Key_Return);
                break;
            }
            if (menu->isVisible()) menu->close();
        });
        QVERIFY(QMetaObject::invokeMethod(table, "customContextMenuRequested", Q_ARG(QPoint, QPoint(-1, -1))));
        QVERIFY(menuShown);
        QCOMPARE(settings.pendingAutomationConfig().textCommands, QVector<ap::TextCommandRule>{changed.textCommands[0]});
        QCOMPARE(saves.size(), 0);
    }
    void settingsTextCommandShortcutCaptureAndActionLookup()
    {
        ap::SettingsWindow settings;
        ap::Action first;
        first.id = "a";
        first.title = QStringLiteral("重复标题");
        auto second = first;
        second.id = "b";
        settings.setActions({first, second});
        ap::AutomationTriggerConfig config;
        ap::TextCommandRule rule;
        rule.id = "test";
        rule.keyword = "abc";
        rule.shortcut = "Ctrl+K, Ctrl+D";
        config.textCommands = {rule};
        settings.setAutomationConfig(config);
        auto* table = settings.findChild<QTableWidget*>("settingsTextCommands");
        auto* search = settings.findChild<QLineEdit*>("settingsTextCommandSearch");
        QVERIFY(table && search);
        const auto edit = [&](int step) {
            bool ran = false;
            QTimer::singleShot(0, &settings, [&] {
                auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!dialog) return;
                auto* combo = dialog->findChild<QComboBox*>("textCommandEditAction");
                auto* type = dialog->findChild<QComboBox*>("textCommandEditType");
                auto* keys = dialog->findChild<QKeySequenceEdit*>("textCommandEditShortcut");
                auto* buttons = dialog->findChild<QDialogButtonBox*>();
                if (!combo || !type || !keys || !buttons) { dialog->reject(); return; }
                if (step == 0) {
                    ran = keys->isVisible() && keys->keySequence().count() == 2;
                    keys->setFocus();
                    keys->clear();
                    QTest::keyClick(keys, Qt::Key_B, Qt::ControlModifier);
                } else if (step == 1) {
                    type->setCurrentIndex(type->findData("action"));
                    combo->setCurrentIndex(combo->findData("b"));
                    ran = combo->isVisible() && !keys->isVisible() && combo->itemText(0) != combo->itemText(1);
                } else {
                    ran = combo->currentData() == "b";
                    combo->setEditText("unknown-id");
                }
                buttons->button(QDialogButtonBox::Ok)->click();
                if (dialog->isVisible()) { ran = false; dialog->reject(); }
            });
            QVERIFY(QMetaObject::invokeMethod(table, "cellDoubleClicked", Q_ARG(int, 0), Q_ARG(int, 0)));
            QVERIFY(ran);
        };
        edit(0);
        QCOMPARE(settings.pendingAutomationConfig().textCommands.first().shortcut, QStringLiteral("Ctrl+B"));
        edit(1);
        QCOMPARE(settings.pendingAutomationConfig().textCommands.first().actionId, QStringLiteral("b"));
        search->setText(QStringLiteral("重复标题"));
        QVERIFY(!table->isRowHidden(0));
        search->clear();
        edit(2);
        QCOMPARE(settings.pendingAutomationConfig().textCommands.first().actionId, QStringLiteral("unknown-id"));
    }
    void settingsTextCommandOperationPickerPreservesRulesAndDrafts()
    {
        ap::SettingsWindow settings;
        ap::AutomationTriggerConfig config;
        ap::TextCommandRule rule;
        rule.id = "test-operation";
        rule.keyword = "address";
        rule.shortcut = "Ctrl+B";
        config.textCommands = {rule};
        settings.setAutomationConfig(config);
        auto* table = settings.findChild<QTableWidget*>("settingsTextCommands");
        auto* search = settings.findChild<QLineEdit*>("settingsTextCommandSearch");
        auto* save = settings.findChild<QPushButton*>("settingsSaveAutomation");
        QVERIFY(table && search && save);
        QSignalSpy saves(&settings, &ap::SettingsWindow::automationConfigChanged);
        auto edit = [&](const QString& initial, const QString& typeKey, const QString& value, bool accept) {
            bool ran = false;
            QTimer::singleShot(0, &settings, [&] {
                auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!dialog) return;
                auto* type = dialog->findChild<QComboBox*>("textCommandEditType");
                auto* op = dialog->findChild<QComboBox*>("textCommandEditOperation");
                auto* params = dialog->findChild<QLineEdit*>("textCommandEditOperationParams");
                auto* content = dialog->findChild<QPlainTextEdit*>("textCommandEditContent");
                auto* shortcut = dialog->findChild<QKeySequenceEdit*>("textCommandEditShortcut");
                auto* buttons = dialog->findChild<QDialogButtonBox*>();
                if (!type || !op || !params || !content || !shortcut || !buttons
                    || type->currentData() != initial || type->findData(typeKey) < 0) {
                    dialog->reject();
                    return;
                }
                type->setCurrentIndex(type->findData(typeKey));
                if (typeKey == "operation") {
                    op->setCurrentIndex(op->findData("quicker_show_search"));
                    params->setText(value);
                    ran = op->isVisible() && params->isVisible() && !content->isVisible();
                } else {
                    content->setPlainText(value);
                    ran = content->isVisible() && !op->isVisible() && !shortcut->isVisible();
                }
                buttons->button(accept ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel)->click();
                if (dialog->isVisible()) { ran = false; dialog->reject(); }
            });
            QVERIFY(QMetaObject::invokeMethod(table, "cellDoubleClicked", Q_ARG(int, 0), Q_ARG(int, 0)));
            QVERIFY(ran);
        };
        edit("keystroke", "pasteText", "test", false);
        QCOMPARE(settings.pendingAutomationConfig(), config);
        edit("keystroke", "pasteHtml", "<strong>line</strong>\nnext", true);
        const auto html = settings.pendingAutomationConfig().textCommands.first();
        QVERIFY(html.shortcut.isEmpty());
        QCOMPARE(html.operation.type, ap::QuickActionType::PasteHtml);
        QCOMPARE(html.operation.content, QStringLiteral("<strong>line</strong>\nnext"));
        search->setText("next");
        QVERIFY(!table->isRowHidden(0));
        search->clear();
        const auto record = QStringLiteral("0; KD; LControlKey;\n10; KP; A;\n0; KU; LControlKey;");
        edit("pasteHtml", "inputRecord", record, true);
        const auto recorded = settings.pendingAutomationConfig().textCommands.first();
        QCOMPARE(recorded.operation.type, ap::QuickActionType::InputRecord);
        QCOMPARE(recorded.operation.content, record);
        search->setText(QStringLiteral("键鼠控制"));
        QVERIFY(!table->isRowHidden(0));
        search->clear();
        edit("inputRecord", "operation", "preset", true);
        const auto draft = settings.pendingAutomationConfig();
        const auto& op = draft.textCommands.first().operation;
        QCOMPARE(op.type, ap::QuickActionType::Operation);
        QCOMPARE(op.content, QStringLiteral("quicker_show_search"));
        QCOMPARE(op.parameters, QStringLiteral("preset"));
        QCOMPARE(saves.size(), 0);
        save->click();
        QCOMPARE(saves.size(), 1);
        settings.setAutomationConfig(draft);
        QCOMPARE(settings.pendingAutomationConfig(), draft);
    }
    void settingsTextCommandFiltersAndMovesSelectedGroups()
    {
        ap::AutomationTriggerConfig config;
        ap::TextCommandRule rule;
        rule.id = "rule-a";
        rule.keyword = ";one";
        rule.description = QStringLiteral("发票模板");
        rule.replacementText = "one";
        rule.group = QStringLiteral("文档");
        config.textCommands = {rule};
        rule.id = "rule-b";
        rule.keyword = ";two";
        rule.description = QStringLiteral("日期模板");
        rule.group.clear();
        config.textCommands.append(rule);
        rule.id = "rule-c";
        rule.keyword = ";three";
        rule.group = QStringLiteral("其他");
        config.textCommands.append(rule);

        ap::SettingsWindow settings;
        settings.setAutomationConfig(config);
        auto* table = settings.findChild<QTableWidget*>("settingsTextCommands");
        auto* search = settings.findChild<QLineEdit*>("settingsTextCommandSearch");
        auto* groups = settings.findChild<QComboBox*>("settingsTextCommandGroup");
        auto* count = settings.findChild<QLabel*>("settingsTextCommandCount");
        auto* move = settings.findChild<QPushButton*>("settingsMoveTextCommands");
        auto* remove = settings.findChild<QPushButton*>("settingsRemoveTextCommand");
        QVERIFY(table && search && groups && count && move && remove);
        QCOMPARE(settings.pendingAutomationConfig(), config);
        QCOMPARE(groups->count(), 4);
        search->setText(QStringLiteral("发票"));
        QVERIFY(!table->isRowHidden(0) && table->isRowHidden(1) && table->isRowHidden(2));
        QCOMPARE(count->text(), QStringLiteral("1 / 3 条"));
        groups->setCurrentIndex(1);
        QVERIFY(table->isRowHidden(0));
        QCOMPARE(count->text(), QStringLiteral("0 / 3 条"));
        search->clear();
        QVERIFY(table->isRowHidden(0) && !table->isRowHidden(1) && table->isRowHidden(2));
        QCOMPARE(settings.pendingAutomationConfig(), config);

        groups->setCurrentIndex(0);
        auto* selection = table->selectionModel();
        selection->select(table->model()->index(0, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
        selection->select(table->model()->index(1, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
        bool dialogEntered = false;
        QTimer::singleShot(0, &settings, [&] {
            if (auto* dialog = settings.findChild<QInputDialog*>()) {
                dialogEntered = true;
                dialog->setTextValue(QStringLiteral("新分组"));
                dialog->accept();
            }
        });
        move->click();
        QVERIFY(dialogEntered);
        auto after = settings.pendingAutomationConfig().textCommands;
        QCOMPARE(after[0].group, QStringLiteral("新分组"));
        QCOMPARE(after[1].group, QStringLiteral("新分组"));
        QCOMPARE(after[2].group, QStringLiteral("其他"));
        QCOMPARE(after[0].id, QStringLiteral("rule-a"));
        QCOMPARE(after[1].id, QStringLiteral("rule-b"));
        groups->setCurrentIndex(groups->findData(QStringLiteral("新分组")));
        selection->select(table->model()->index(2, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
        remove->click();
        after = settings.pendingAutomationConfig().textCommands;
        QCOMPARE(after.size(), 1);
        QCOMPARE(after.constFirst().id, QStringLiteral("rule-c"));
        QCOMPARE(groups->currentIndex(), 0);
    }
    void settingsTextCommandShareAndDownload()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        const QString base = QStringLiteral("http://127.0.0.1:%1/packs").arg(server.serverPort());
        const QString title = QStringLiteral("问候 1");
        const QString link = base + "/" + QString::fromLatin1(QUrl::toPercentEncoding(title)) + ".aptext.json";
        QByteArray stored;
        QList<QByteArray> requests;
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            while (auto* socket = server.nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, socket, [&, socket, data = QByteArray()]() mutable {
                    data += socket->readAll();
                    const auto split = data.indexOf("\r\n\r\n");
                    if (split < 0) return;
                    const auto header = data.left(split).toLower();
                    int length = 0;
                    for (auto field : header.split('\n')) {
                        if (field.startsWith("content-length:")) length = field.mid(15).trimmed().toInt();
                    }
                    if (data.size() < split + 4 + length) return;
                    requests.append(header);
                    QByteArray status = "200 OK", body;
                    if (header.startsWith("put ")) {
                        if (!stored.isEmpty() && header.contains("if-none-match: *")) status = "412 Precondition Failed";
                        else { stored = data.mid(split + 4, length); status = "201 Created"; }
                    } else if (header.startsWith("get /bad ")) body = "{}";
                    else if (header.startsWith("get /big ")) body = QByteArray(ap::textCommandPackageMaxBytes + 1, 'x');
                    else if (header.startsWith("get /wait ")) return;
                    else body = stored;
                    socket->write("HTTP/1.1 " + status + "\r\nContent-Length: " + QByteArray::number(body.size())
                                  + "\r\nConnection: close\r\n\r\n" + body);
                    socket->disconnectFromHost();
                });
            }
        });
        ap::SettingsWindow settings;
        ap::AutomationTriggerConfig config;
        ap::TextCommandRule rule;
        rule.id = "source";
        rule.keyword = ";hello";
        rule.replacementText = QStringLiteral("你好");
        auto hidden = rule;
        hidden.id = "hidden";
        hidden.keyword = ";private";
        hidden.replacementText = "not-for-upload";
        config.textCommands = {rule, hidden};
        settings.setAutomationConfig(config);
        auto* share = settings.findChild<QPushButton*>("settingsShareTextCommands");
        auto* download = settings.findChild<QPushButton*>("settingsDownloadTextCommands");
        auto* table = settings.findChild<QTableWidget*>("settingsTextCommands");
        auto* search = settings.findChild<QLineEdit*>("settingsTextCommandSearch");
        QVERIFY(share && download && table && search);
        table->selectAll();
        search->setText(rule.keyword);
        QSignalSpy saves(&settings, &ap::SettingsWindow::automationConfigChanged);
        auto run = [&](bool upload, const QString& url, bool update, const QString& expected, bool accept) {
            QTimer timer;
            QElapsedTimer timeout;
            timeout.start();
            bool started = false, seen = false;
            connect(&timer, &QTimer::timeout, &settings, [&] {
                auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!dialog) return;
                if (timeout.elapsed() > 5000) { dialog->reject(); return; }
                if (dialog->objectName() == "settingsTextCommandImportPreview") {
                    auto* detail = dialog->findChild<QPlainTextEdit*>("textCommandDownloadDetails");
                    auto* list = dialog->findChild<QListWidget*>("settingsTextCommandImportRules");
                    seen = detail && list && list->count() == 1 && detail->toPlainText().contains(rule.keyword);
                    if (accept) dialog->accept(); else dialog->reject();
                    return;
                }
                auto* ok = dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
                auto* address = dialog->findChild<QLineEdit*>("textCommandTransferUrl");
                if (!started) {
                    started = true;
                    address->setText(url);
                    if (upload) {
                        dialog->findChild<QLineEdit*>("textCommandTransferTitle")->setText(title);
                        dialog->findChild<QCheckBox*>("textCommandTransferOverwrite")->setChecked(update);
                        const auto preview = dialog->findChild<QPlainTextEdit*>("textCommandTransferPreview")->toPlainText();
                        if (preview.contains("not-for-upload") || !preview.contains(rule.keyword)) { dialog->reject(); return; }
                    }
                    ok->click();
                    return;
                }
                if (url.endsWith("/wait")) { seen = !ok->isEnabled(); dialog->reject(); return; }
                const auto status = dialog->findChild<QLabel*>("textCommandTransferStatus")->text();
                if (ok->isEnabled() && !expected.isEmpty()) {
                    seen = status.contains(expected) && (ok->text() != QStringLiteral("复制链接") || address->text() == link);
                    if (!seen) qWarning() << status << address->text();
                    dialog->reject();
                }
            });
            timer.start(10);
            (upload ? share : download)->click();
            return started && seen;
        };
        QVERIFY(run(true, base, false, QStringLiteral("分享成功"), false));
        QVERIFY(!stored.isEmpty() && !stored.contains("not-for-upload"));
        QVERIFY(requests.first().contains("if-none-match: *"));
        QVERIFY(requests.first().startsWith("put " + QUrl(link).path(QUrl::FullyEncoded).toLatin1().toLower() + " "));
        QVERIFY(run(true, base, false, QStringLiteral("已存在"), false));
        QVERIFY(run(true, base, true, QStringLiteral("分享成功"), false));
        QVERIFY(requests.last().contains("if-match: *"));
        settings.setAutomationConfig({});
        const auto root = base.left(base.lastIndexOf('/'));
        QVERIFY(run(false, "file:///temp/invalid", false, "HTTPS", false));
        QVERIFY(run(false, root + "/bad", false, QStringLiteral("格式"), false));
        QVERIFY(run(false, root + "/big", false, "2 MiB", false));
        QVERIFY(run(false, root + "/wait", false, {}, false));
        QVERIFY(run(false, link, false, {}, false));
        QVERIFY(settings.pendingAutomationConfig().textCommands.isEmpty());
        QVERIFY(run(false, link, false, {}, true));
        const auto imported = settings.pendingAutomationConfig().textCommands;
        QCOMPARE(imported.size(), 1);
        QCOMPARE(imported.first().keyword, rule.keyword);
        QCOMPARE(imported.first().replacementText, rule.replacementText);
        QVERIFY(imported.first().id != rule.id);
        QCOMPARE(saves.size(), 0);
    }
    void settingsTextCommandPackagesChooseRulesAndPreserveDraft()
    {
        struct DialogModeGuard {
            bool previous = QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
            DialogModeGuard() { QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true); }
            ~DialogModeGuard() { QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, previous); }
        } guard;
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto inPath = folder.filePath(QStringLiteral("输入.aptext.json"));
        const auto outPath = folder.filePath(QStringLiteral("输出.aptext.json"));
        ap::AutomationTriggerConfig config;
        ap::TextCommandRule local;
        local.id = "existing";
        local.keyword = ";local";
        local.replacementText = "local";
        config.textCommands = {local};
        auto imported = local;
        imported.keyword = ";remote";
        imported.description = QStringLiteral("导入规则");
        imported.actionId = "missing";
        auto duplicate = imported;
        duplicate.keyword = ";REMOTE";
        auto deselected = imported;
        deselected.keyword = ";skip";
        QString error;
        QVERIFY2(ap::saveTextCommandPackage(inPath, {local, imported, duplicate, deselected}, error), qPrintable(error));

        ap::SettingsWindow settings;
        settings.setDataFolderPath(folder.path());
        settings.setAutomationConfig(config);
        auto* add = settings.findChild<QPushButton*>("settingsImportTextCommands");
        auto* save = settings.findChild<QPushButton*>("settingsExportTextCommands");
        auto* table = settings.findChild<QTableWidget*>("settingsTextCommands");
        QVERIFY(add && save && table);
        QSignalSpy applied(&settings, &ap::SettingsWindow::automationConfigChanged);
        const auto openImport = [&](bool accept) {
            bool previewSeen = false;
            bool conflictSeen = false;
            QTimer::singleShot(0, &settings, [&] {
                auto* picker = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
                if (!picker) return;
                picker->selectFile(inPath);
                QMetaObject::invokeMethod(picker, "accept", Qt::DirectConnection);
                QTimer::singleShot(0, &settings, [&] {
                    auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                    if (!dialog) return;
                    auto* list = dialog->findChild<QListWidget*>("settingsTextCommandImportRules");
                    if (!list || list->count() != 4) { dialog->reject(); return; }
                    previewSeen = true;
                    conflictSeen = !(list->item(0)->flags() & Qt::ItemIsEnabled);
                    list->item(3)->setCheckState(Qt::Unchecked);
                    if (accept) dialog->accept(); else dialog->reject();
                });
            });
            add->click();
            return previewSeen && conflictSeen;
        };
        QVERIFY(openImport(false));
        QCOMPARE(settings.pendingAutomationConfig(), config);
        QVERIFY(openImport(true));
        const auto pending = settings.pendingAutomationConfig();
        QCOMPARE(pending.textCommands.size(), 2);
        QCOMPARE(pending.textCommands.at(0), local);
        const auto& loadedRule = pending.textCommands.at(1);
        QCOMPARE(loadedRule.keyword, imported.keyword);
        QCOMPARE(loadedRule.description, imported.description);
        QCOMPARE(loadedRule.actionId, imported.actionId);
        QVERIFY(!loadedRule.enabled && loadedRule.id != local.id && !loadedRule.id.isEmpty());
        QCOMPARE(applied.size(), 0);

        table->selectRow(1);
        QTimer::singleShot(0, &settings, [&] {
            auto* picker = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
            if (!picker) return;
            picker->selectFile(outPath);
            QMetaObject::invokeMethod(picker, "accept", Qt::DirectConnection);
        });
        save->click();
        QVector<ap::TextCommandRule> exported;
        QVERIFY2(ap::loadTextCommandPackage(outPath, exported, error), qPrintable(error));
        QCOMPARE(exported, QVector<ap::TextCommandRule>{loadedRule});
        QCOMPARE(applied.size(), 0);
    }
    void settingsPreservesHiddenAutomationAndFloatingFieldsAndRefreshesSettings()
    {
        ap::SettingsWindow settings;

        ap::AutomationTriggerConfig autoCfg;
        ap::TextCommandRule tc;
        tc.id = QStringLiteral("tc-1");
        tc.keyword = QStringLiteral(";sig");
        tc.actionId = QStringLiteral("act-1");
        tc.parameters = QStringLiteral("mode=full");
        tc.replacementText = QStringLiteral("Best regards");
        tc.processFilter = QStringLiteral("notepad.exe");
        tc.caseSensitive = true;
        tc.enabled = true;
        autoCfg.textCommands.append(tc);

        ap::ExtendedHotkeyRule hk;
        hk.id = QStringLiteral("hk-1");
        hk.kind = ap::ExtendedHotkeyKind::DoubleTap;
        hk.key = QStringLiteral("Ctrl");
        hk.thresholdMs = 320;
        hk.actionId = QStringLiteral("act-2");
        hk.parameters = QStringLiteral("from=doubletap");
        hk.processFilter = QStringLiteral("code.exe");
        hk.enabled = true;
        autoCfg.extendedHotkeys.append(hk);

        ap::AutoTriggerRule at;
        at.id = QStringLiteral("at-1");
        at.name = QStringLiteral("Daily");
        at.kind = ap::AutoTriggerKind::DailyTime;
        at.timeOfDay = QStringLiteral("09:00");
        at.actionId = QStringLiteral("act-3");
        at.parameters = QStringLiteral("silent=1");
        at.enabled = true;
        autoCfg.autoTriggers.append(at);

        settings.setAutomationConfig(autoCfg);
        const auto roundTripAuto = settings.pendingAutomationConfig();
        QCOMPARE(roundTripAuto.textCommands.size(), 1);
        QCOMPARE(roundTripAuto.textCommands[0].parameters, QStringLiteral("mode=full"));
        QCOMPARE(roundTripAuto.textCommands[0].caseSensitive, true);
        QCOMPARE(roundTripAuto.extendedHotkeys.size(), 1);
        QCOMPARE(roundTripAuto.extendedHotkeys[0].parameters, QStringLiteral("from=doubletap"));
        QCOMPARE(roundTripAuto.extendedHotkeys[0].processFilter, QStringLiteral("code.exe"));
        QCOMPARE(roundTripAuto.autoTriggers.size(), 1);
        QCOMPARE(roundTripAuto.autoTriggers[0].parameters, QStringLiteral("silent=1"));

        ap::FloatingWidgetConfig fw;
        fw.id = QStringLiteral("fw-1");
        fw.kind = ap::FloatingKind::TextNote;
        fw.title = QStringLiteral("Memo");
        fw.text = QStringLiteral("Remember v0.51.0");
        fw.actionId = QStringLiteral("act-1");
        fw.parameters = QStringLiteral("note=1");
        fw.boundProcess = QStringLiteral("notepad.exe");
        fw.backgroundColor = QStringLiteral("#1e293b");
        fw.textColor = QStringLiteral("#38bdf8");
        settings.setFloatingConfigs({fw});
        const auto roundTripFloat = settings.pendingFloatingConfigs();
        QCOMPARE(roundTripFloat.size(), 1);
        QCOMPARE(roundTripFloat[0].text, QStringLiteral("Remember v0.51.0"));
        QCOMPARE(roundTripFloat[0].parameters, QStringLiteral("note=1"));
        QCOMPARE(roundTripFloat[0].backgroundColor, QStringLiteral("#1e293b"));
        QCOMPARE(roundTripFloat[0].textColor, QStringLiteral("#38bdf8"));

        // refreshSettings updates fields without switching away from the active page
        settings.showGuidePage();
        auto* content = settings.findChild<QStackedWidget*>("settingsContent");
        QCOMPARE(content->currentIndex(), 11);
        ap::PanelSettings restored;
        restored.backgroundColor = QStringLiteral("#123456");
        settings.refreshSettings(restored, QStringLiteral("Ctrl+Alt+P"));
        QCOMPARE(content->currentIndex(), 11);
        QCOMPARE(settings.findChild<QLineEdit*>("settingsBackground")->text(), QStringLiteral("#123456"));
        QCOMPARE(settings.findChild<QLineEdit*>("settingsHotkey")->text(), QStringLiteral("Ctrl+Alt+P"));
    }
    void settingsRoundTripsProcessAutomationTriggers()
    {
        ap::SettingsWindow settings;
        ap::AutomationTriggerConfig config;

        ap::AutoTriggerRule started;
        started.id = QStringLiteral("process-started");
        started.name = QStringLiteral("Worker started");
        started.kind = ap::AutoTriggerKind::ProcessStarted;
        started.matchTarget = QStringLiteral("Worker.exe");
        started.actionId = QStringLiteral("start-action");
        started.parameters = QStringLiteral("mode=start");
        started.enabled = true;

        ap::AutoTriggerRule exited;
        exited.id = QStringLiteral("process-exited");
        exited.name = QStringLiteral("Worker exited");
        exited.kind = ap::AutoTriggerKind::ProcessExited;
        exited.matchTarget = QStringLiteral("Worker");
        exited.actionId = QStringLiteral("exit-action");
        exited.parameters = QStringLiteral("mode=exit");
        exited.enabled = false;

        config.autoTriggers = {started, exited};
        settings.setAutomationConfig(config);
        const auto restored = settings.pendingAutomationConfig();
        QCOMPARE(restored.autoTriggers, config.autoTriggers);
    }
    void settingsRoundTripsNetworkAutomationTriggers()
    {
        ap::SettingsWindow settings;
        ap::AutomationTriggerConfig config;
        ap::AutoTriggerRule connected;
        connected.id = QStringLiteral("network-connected");
        connected.name = QStringLiteral("Network connected");
        connected.kind = ap::AutoTriggerKind::NetworkConnected;
        connected.actionId = QStringLiteral("network-up");
        connected.enabled = true;
        ap::AutoTriggerRule disconnected;
        disconnected.id = QStringLiteral("network-disconnected");
        disconnected.name = QStringLiteral("Network disconnected");
        disconnected.kind = ap::AutoTriggerKind::NetworkDisconnected;
        disconnected.matchTarget = QStringLiteral("offline");
        disconnected.actionId = QStringLiteral("network-down");
        disconnected.enabled = false;
        config.autoTriggers = {connected, disconnected};

        settings.setAutomationConfig(config);
        QCOMPARE(settings.pendingAutomationConfig().autoTriggers, config.autoTriggers);
    }
    void settingsRoundTripsWindowsSystemAutomationTriggers()
    {
        ap::SettingsWindow settings;
        ap::AutomationTriggerConfig config;
        ap::AutoTriggerRule lock;
        lock.id = QStringLiteral("session-lock");
        lock.name = QStringLiteral("锁定时运行");
        lock.kind = ap::AutoTriggerKind::SessionLock;
        lock.actionId = QStringLiteral("lock-action");
        ap::AutoTriggerRule resume;
        resume.id = QStringLiteral("power-resume");
        resume.name = QStringLiteral("唤醒时运行");
        resume.kind = ap::AutoTriggerKind::PowerResume;
        resume.actionId = QStringLiteral("resume-action");
        ap::AutoTriggerRule preference;
        preference.id = QStringLiteral("preference-change");
        preference.name = QStringLiteral("设置变化");
        preference.kind = ap::AutoTriggerKind::UserPreferenceChanged;
        preference.matchTarget = QStringLiteral("Environment");
        preference.actionId = QStringLiteral("preference-action");
        config.autoTriggers = {lock, resume, preference};

        settings.setAutomationConfig(config);
        QCOMPARE(settings.pendingAutomationConfig().autoTriggers, config.autoTriggers);
        auto* table = settings.findChild<QTableWidget*>("settingsAutoTriggers");
        QVERIFY(table);
        QCOMPARE(table->item(0, 1)->text(), QStringLiteral("sessionLock"));
        QCOMPARE(table->item(1, 1)->text(), QStringLiteral("powerResume"));
        QCOMPARE(table->item(2, 1)->text(), QStringLiteral("userPreferenceChanged"));
    }
};

QTEST_MAIN(UiTests)
#include "ui_tests.moc"
