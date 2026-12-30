#include "circlemodel.h"
#include "circlewindow.h"
#include "circleeditor.h"
#include "actionrunner.h"
#include "actionslotdrag.h"
#include "actionstore.h"
#include "paneltrigger.h"
#include "platform.h"
#include "quickactionrunner.h"
#include "quickactioneditor.h"
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDropEvent>
#include <QFileInfo>
#include <QFile>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QScreen>
#include <QSignalSpy>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <cmath>
#include <memory>
#include <numbers>

class CircleTests : public QObject {
    Q_OBJECT
    Q_SLOT void freeCircleRecognizesOneLoop()
    {
        const auto sample=[](int i,int rx,int ry){
            const double a=i*std::numbers::pi/32;
            return QPoint(-1200+qRound(rx*std::cos(a)),-700+qRound(ry*std::sin(a)));
        };
        const auto draw=[&](int rx,int ry,int direction){
            ap::PanelTrigger::FreeCircle detector;
            int count=0;
            for(int i=0;i<=128;++i){
                if(detector.move(sample(direction*i,rx,ry),1000+8*i))++count;
            }
            return count;
        };
        QCOMPARE(draw(25,25,1),1);
        QCOMPARE(draw(200,200,-1),1);
        QCOMPARE(draw(85,74,1),1);
        QCOMPARE(draw(10,10,1),0);
        QCOMPARE(draw(250,250,-1),0);
        QCOMPARE(draw(150,40,1),0);
        ap::PanelTrigger::FreeCircle interrupted,reverse,straight,rectangle;
        for(int i=0;i<=64;++i){
            QVERIFY(!interrupted.move(sample(i,80,80),1000+8*i+(i>=32?200:0)));
            QVERIFY(!reverse.move(sample(i>32?64-i:i,80,80),1000+8*i));
            QVERIFY(!straight.move({i*4,i*3},1000+8*i));
            const QPoint box=i<16?QPoint(i*8,0):i<32?QPoint(128,(i-16)*8):
                i<48?QPoint((48-i)*8,128):QPoint(0,(64-i)*8);
            QVERIFY(!rectangle.move(box,1000+8*i));
        }
        ap::PanelTrigger trigger;
        QSignalSpy opened(&trigger,&ap::PanelTrigger::activated);
        const auto loop=[&](DWORD flags=0){
            for(int i=0;i<=64;++i){
                auto p=sample(i,80,80);
                MSLLHOOKSTRUCT mouse{};
                mouse.pt={p.x(),p.y()};
                mouse.flags=flags;
                ap::PanelTrigger::mouseProc(HC_ACTION,WM_MOUSEMOVE,reinterpret_cast<LPARAM>(&mouse));
            }
            QCoreApplication::processEvents();
        };
        loop();
        QVERIFY(opened.isEmpty());
        trigger.settings_.freeCirclePanel=true;
        loop(LLMHF_INJECTED);
        QVERIFY(opened.isEmpty());
        loop();
        QCOMPARE(opened.size(),1);
        QVERIFY(opened[0][0].toBool());
        QCOMPARE(opened[0][3].toULongLong(),quint64(0));
        loop();
        QCOMPARE(opened.size(),1);
        trigger.freeCircle_.last=GetTickCount64()-300;
        loop();
        QCOMPARE(opened.size(),2);
        trigger.setPaused(true);
        loop();
        trigger.setPaused(false);
        trigger.setApplicationBlocked(true);
        loop();
        trigger.setApplicationBlocked(false);
        trigger.leftDragTracking_=true;
        trigger.freeCircle_.last=GetTickCount64()-300;
        loop();
        trigger.leftDragTracking_=false;
        trigger.setMouseTestArea([](POINT){return true;});
        trigger.freeCircle_.last=GetTickCount64()-300;
        loop();
        QCOMPARE(opened.size(),2);
    }

    Q_SLOT void panelHoldAndDragRespectThresholds()
    {
        ap::PanelTrigger trigger;
        auto& settings=trigger.settings_;
        settings.middleButton=false;
        settings.holdMiddlePanel=true;
        settings.holdRightPanel=true;
        settings.dragRightPanel=true;
        settings.runOnPanelRelease=true;
        settings.triggerHoldMs=100;
        settings.triggerDistance=12;
        QStringList returned;
        trigger.replayPanelMouse_=[&](bool middle,bool released){
            returned.append(QString(middle?"middle":"right")+(released?"-click":"-down"));
            return true;
        };
        QSignalSpy opened(&trigger,&ap::PanelTrigger::activated);
        QSignalSpy released(&trigger,&ap::PanelTrigger::panelButtonReleased);
        const auto send=[&](WPARAM message,int dx=0){
            MSLLHOOKSTRUCT mouse{};
            mouse.pt={-32000+dx,-32000};
            const auto result=ap::PanelTrigger::mouseProc(HC_ACTION,message,reinterpret_cast<LPARAM>(&mouse));
            QCoreApplication::processEvents();
            return result;
        };
        QCOMPARE(send(WM_MBUTTONDOWN),LRESULT(1));
        QVERIFY(trigger.panelPressTimer_.isActive());
        QCOMPARE(send(WM_MBUTTONUP),LRESULT(1));
        QCOMPARE(returned,QStringList{"middle-click"});
        QVERIFY(!trigger.panelPressTimer_.isActive() && opened.isEmpty());
        QCOMPARE(send(WM_RBUTTONDOWN),LRESULT(1));
        send(WM_MOUSEMOVE,11);
        QVERIFY(opened.isEmpty());
        send(WM_MOUSEMOVE,12);
        QCOMPARE(opened.size(),1);
        QVERIFY(!trigger.panelPressTimer_.isActive());
        QCOMPARE(send(WM_RBUTTONUP,35),LRESULT(1));
        QCOMPARE(released.size(),1);
        QCOMPARE(released.first().first().toULongLong(),opened.first().last().toULongLong());
        QCOMPARE(returned.size(),1);
        QCOMPARE(send(WM_MBUTTONDOWN),LRESULT(1));
        QTRY_COMPARE_WITH_TIMEOUT(opened.size(),2,1200);
        QCOMPARE(send(WM_MBUTTONUP,0),LRESULT(1));
        QCOMPARE(released.size(),1);
        QCOMPARE(send(WM_RBUTTONDOWN),LRESULT(1));
        QTRY_COMPARE_WITH_TIMEOUT(opened.size(),3,1200);
        QCOMPARE(send(WM_RBUTTONUP,25),LRESULT(1));
        QCOMPARE(released.size(),2);
        QCOMPARE(send(WM_MBUTTONDOWN),LRESULT(1));
        send(WM_MOUSEMOVE,15);
        QVERIFY(!trigger.deferredRelease_ && trigger.consumedMouseUps_.isEmpty());
        QCOMPARE(returned.last(),QString("middle-down"));
        send(WM_MBUTTONUP,22);
        settings.holdRightPanel=false;
        QCOMPARE(send(WM_RBUTTONDOWN),LRESULT(1));
        trigger.deferredTime_=GetTickCount64()-200;
        send(WM_MOUSEMOVE,15);
        QCOMPARE(returned.last(),QString("right-down"));
        send(WM_RBUTTONUP,16);
        QCOMPARE(send(WM_RBUTTONDOWN),LRESULT(1));
        QCOMPARE(send(WM_RBUTTONUP),LRESULT(1));
        QCOMPARE(returned.last(),QString("right-click"));
        QCOMPARE(returned.size(),4);
        QCOMPARE(send(WM_RBUTTONDOWN),LRESULT(1));
        trigger.setApplicationBlocked(true);
        QVERIFY(!trigger.panelPressTimer_.isActive());
        QCOMPARE(send(WM_RBUTTONUP),LRESULT(1));
        send(WM_MBUTTONDOWN);
        QVERIFY(!trigger.deferredRelease_);
        trigger.setApplicationBlocked(false);
        QCOMPARE(send(WM_MBUTTONDOWN),LRESULT(1));
        trigger.setPaused(true);
        QCOMPARE(send(WM_MBUTTONUP),LRESULT(1));
        trigger.setPaused(false);
        QCOMPARE(send(WM_RBUTTONDOWN),LRESULT(1));
        KBDLLHOOKSTRUCT esc{};
        esc.vkCode=VK_ESCAPE;
        ap::PanelTrigger::keyboardProc(HC_ACTION,WM_KEYDOWN,reinterpret_cast<LPARAM>(&esc));
        QCOMPARE(send(WM_RBUTTONUP),LRESULT(1));
        QVERIFY(!trigger.deferredRelease_ && trigger.consumedMouseUps_.isEmpty());
        trigger.setMouseTestArea([](POINT){return true;});
        send(WM_RBUTTONDOWN);
        QVERIFY(!trigger.deferredRelease_);
        QCOMPARE(opened.size(),3);
        QCOMPARE(returned.size(),4);
    }

    Q_SLOT void blockedAppSuppressesNewPanelPressOnly()
    {
        ap::PanelTrigger trigger;
        trigger.settings_.middleButton=true;
        trigger.settings_.x1PanelTrigger=true;
        trigger.settings_.ctrlRightPanelTrigger=true;
        trigger.settings_.wheelLeftPanelTrigger=true;
        trigger.settings_.runOnPanelRelease=true;
        trigger.settings_.blockExtendedHotkeys=true;
        QSignalSpy opened(&trigger,&ap::PanelTrigger::activated);
        QSignalSpy released(&trigger,&ap::PanelTrigger::panelButtonReleased);
        auto send=[&](WPARAM msg,int data=0){
            MSLLHOOKSTRUCT event{};
            event.pt=POINT{-32000,-32000};
            event.mouseData=static_cast<DWORD>(static_cast<WORD>(data))<<16;
            const auto result=ap::PanelTrigger::mouseProc(HC_ACTION,msg,reinterpret_cast<LPARAM>(&event));
            QCoreApplication::processEvents();
            return result;
        };
        QCOMPARE(send(WM_MBUTTONDOWN),LRESULT(1));
        QCOMPARE(opened.size(),1);
        trigger.setApplicationBlocked(true);
        QVERIFY(!trigger.isPaused() && trigger.applicationBlocked());
        QCOMPARE(send(WM_MBUTTONUP),LRESULT(1));
        QVERIFY(!trigger.middleCaptured_ && released.isEmpty());
        send(WM_MBUTTONDOWN);
        send(WM_RBUTTONDOWN);
        send(WM_XBUTTONDOWN,XBUTTON1);
        send(WM_MOUSEHWHEEL,-120);
        QVERIFY(!trigger.middleCaptured_ && trigger.consumedMouseUps_.isEmpty());
        QCOMPARE(opened.size(),1);
        trigger.setApplicationBlocked(false);
        QCOMPARE(send(WM_XBUTTONDOWN,XBUTTON1),LRESULT(1));
        QCOMPARE(send(WM_XBUTTONUP,XBUTTON1),LRESULT(1));
        QCOMPARE(opened.size(),2);
    }

    Q_SLOT void panelButtonReleaseMatchesItsOpeningPress()
    {
        ap::PanelTrigger trigger;
        trigger.settings_.middleButton=true;
        trigger.settings_.x1PanelTrigger=true;
        trigger.settings_.x2PanelTrigger=true;
        QSignalSpy opened(&trigger,&ap::PanelTrigger::activated);
        QSignalSpy released(&trigger,&ap::PanelTrigger::panelButtonReleased);
        const auto send=[&](WPARAM msg,int x,int button=0){
            MSLLHOOKSTRUCT mouse{};
            mouse.pt=POINT{x,-32000};
            mouse.mouseData=static_cast<DWORD>(button)<<16;
            const auto result=ap::PanelTrigger::mouseProc(HC_ACTION,msg,reinterpret_cast<LPARAM>(&mouse));
            QCoreApplication::processEvents();
            return result;
        };
        QCOMPARE(send(WM_MBUTTONDOWN,-32000),LRESULT(1));
        QCOMPARE(opened.size(),1);
        QCOMPARE(opened.last().last().toULongLong(),0ULL);
        QCOMPARE(send(WM_MBUTTONUP,-31900),LRESULT(1));
        QVERIFY(released.isEmpty());
        trigger.settings_.runOnPanelRelease=true;
        QCOMPARE(send(WM_MBUTTONDOWN,-32000),LRESULT(1));
        const auto first=opened.last().last().toULongLong();
        QVERIFY(first>0);
        QCOMPARE(send(WM_MBUTTONUP,-31997),LRESULT(1));
        QVERIFY(released.isEmpty());
        QCOMPARE(send(WM_XBUTTONDOWN,-32000,XBUTTON1),LRESULT(1));
        const auto side=opened.last().last().toULongLong();
        QVERIFY(side>first);
        send(WM_XBUTTONUP,-31990,XBUTTON2);
        QVERIFY(released.isEmpty());
        QCOMPARE(send(WM_XBUTTONUP,-31980,XBUTTON1),LRESULT(1));
        QCOMPARE(released.size(),1);
        QCOMPARE(released.last().first().toULongLong(),side);
        QCOMPARE(released.last().last().toPoint(),QPoint(-31980,-32000));
        QCOMPARE(send(WM_MBUTTONDOWN,-32000),LRESULT(1));
        QCOMPARE(send(WM_MBUTTONUP,-31990),LRESULT(1));
        QCOMPARE(released.size(),2);
        QCOMPARE(released.last().first().toULongLong(),opened.last().last().toULongLong());
        QCOMPARE(send(WM_XBUTTONDOWN,-32000,XBUTTON2),LRESULT(1));
        trigger.setPaused(true);
        trigger.setPaused(false);
        QCOMPARE(send(WM_XBUTTONUP,-31980,XBUTTON2),LRESULT(1));
        QCOMPARE(released.size(),2);
        QCOMPARE(send(WM_MBUTTONDOWN,-32000),LRESULT(1));
        trigger.settings_.runOnPanelRelease=false;
        QCOMPARE(send(WM_MBUTTONUP,-31980),LRESULT(1));
        QCOMPARE(released.size(),2);
    }

    Q_SLOT void popupMouseOptionsRespectTestAreaAndReleases()
    {
        ap::PanelTrigger trigger;
        auto& panel=trigger.settings_;
        panel.middleButton=false;
        panel.x1PanelTrigger=true;
        panel.wheelLeftPanelTrigger=true;
        panel.ctrlMiddlePanelTrigger=true;
        QVERIFY(trigger.matchesPanelChord(WM_MBUTTONDOWN,true));
        QVERIFY(!trigger.matchesPanelChord(WM_MBUTTONDOWN,false));
        QVERIFY(!trigger.matchesPanelChord(WM_RBUTTONDOWN,true));
        panel.ctrlRightPanelTrigger=true;
        QVERIFY(trigger.matchesPanelChord(WM_RBUTTONDOWN,true));
        QVERIFY(!trigger.matchesPanelChord(WM_RBUTTONUP,true));
        QSignalSpy activated(&trigger,&ap::PanelTrigger::activated);
        MSLLHOOKSTRUCT mouse{};
        mouse.pt=POINT{-32000,-32000};
        const auto send=[&](WPARAM event,int data){
            mouse.mouseData=static_cast<DWORD>(static_cast<WORD>(data))<<16;
            const auto result=ap::PanelTrigger::mouseProc(HC_ACTION,event,reinterpret_cast<LPARAM>(&mouse));
            QCoreApplication::processEvents();
            return result;
        };
        trigger.setMouseTestArea([](POINT){return true;});
        send(WM_XBUTTONDOWN,XBUTTON1);
        send(WM_MOUSEHWHEEL,-120);
        QVERIFY(activated.isEmpty() && trigger.consumedMouseUps_.isEmpty());
        trigger.setMouseTestArea({});
        send(WM_XBUTTONDOWN,XBUTTON2);
        send(WM_MOUSEHWHEEL,120);
        QVERIFY(activated.isEmpty());
        QCOMPARE(send(WM_XBUTTONDOWN,XBUTTON1),LRESULT(1));
        QCOMPARE(activated.size(),1);
        panel.x1PanelTrigger=false;
        panel.x2PanelTrigger=true;
        send(WM_XBUTTONUP,XBUTTON2);
        QCOMPARE(trigger.consumedMouseUps_.size(),1);
        QCOMPARE(send(WM_XBUTTONUP,XBUTTON1),LRESULT(1));
        QVERIFY(trigger.consumedMouseUps_.isEmpty());
        QCOMPARE(send(WM_XBUTTONDOWN,XBUTTON2),LRESULT(1));
        QCOMPARE(send(WM_XBUTTONUP,XBUTTON2),LRESULT(1));
        QCOMPARE(send(WM_MOUSEHWHEEL,-120),LRESULT(1));
        QCOMPARE(activated.size(),3);
        trigger.setPaused(true);
        send(WM_MOUSEHWHEEL,-120);
        send(WM_XBUTTONDOWN,XBUTTON2);
        QCOMPARE(activated.size(),3);
    }

    Q_SLOT void middleButtonRoutesPanelClicksLocallyAndCapturesOutsidePairs()
    {
        ap::PanelTrigger trigger;
        trigger.setPaused(false);
        trigger.settings_.middleButton=true;
        trigger.settings_.quickCaptureEnabled=false;
        trigger.circleSettings_.mouseButton="none";
        trigger.gestureSettings_.mouseButton="none";
        QSignalSpy activated(&trigger,&ap::PanelTrigger::activated);
        QSignalSpy captures(&trigger,&ap::PanelTrigger::quickCaptureRequested);
        MSLLHOOKSTRUCT mouse{};
        auto send=[&](WPARAM event){
            return ap::PanelTrigger::mouseProc(HC_ACTION,event,reinterpret_cast<LPARAM>(&mouse));
        };
        quintptr panelId=0;
        trigger.setPanelWindowProvider([&]{return panelId;});
        QWidget window(nullptr,Qt::Tool|Qt::FramelessWindowHint|Qt::WindowStaysOnTopHint);
        if(QGuiApplication::platformName()=="windows"){
            window.resize(160,90);
            window.move(QGuiApplication::primaryScreen()->availableGeometry().center()-QPoint(80,45));
            window.show();window.raise();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            panelId=window.internalWinId();
            RECT frame{};
            QVERIFY(GetWindowRect(reinterpret_cast<HWND>(panelId),&frame));
            mouse.pt=POINT{(frame.left+frame.right)/2,(frame.top+frame.bottom)/2};
            QTRY_COMPARE(reinterpret_cast<quintptr>(GetAncestor(WindowFromPoint(mouse.pt),GA_ROOT)),panelId);
            send(WM_MBUTTONDOWN);
            QVERIFY(!trigger.middleCaptured_);
            send(WM_MBUTTONUP);
            QCoreApplication::processEvents();
            QVERIFY(activated.isEmpty());
            const auto searchId=panelId;
            panelId=0;
            trigger.setSearchWindowProvider([searchId]{return searchId;});
            trigger.settings_.quickCaptureEnabled=true;
            trigger.settings_.quickCaptureTrigger="middle";
            send(WM_MBUTTONDOWN);
            QVERIFY(!trigger.middleCaptured_ && !trigger.quickCaptureCaptured_);
            send(WM_MBUTTONUP);
            QCoreApplication::processEvents();
            QVERIFY(activated.isEmpty() && captures.isEmpty());
            trigger.settings_.quickCaptureEnabled=false;
            trigger.setSearchWindowProvider({});
            panelId=searchId;
        }
        const auto inside=mouse.pt;
        mouse.pt=POINT{-32000,-32000};
        QCOMPARE(send(WM_MBUTTONDOWN),LRESULT(1));
        QVERIFY(trigger.middleCaptured_);
        mouse.pt=inside;
        QCOMPARE(send(WM_MBUTTONUP),LRESULT(1));
        QVERIFY(!trigger.middleCaptured_);
        QTRY_COMPARE(activated.count(),1);
        QVERIFY(activated.first().first().toBool());
        panelId=0;
        QCOMPARE(send(WM_MBUTTONDOWN),LRESULT(1));
        QCOMPARE(send(WM_MBUTTONUP),LRESULT(1));
        QTRY_COMPARE(activated.count(),2);
        trigger.settings_.middleButton=false;
        send(WM_MBUTTONDOWN);send(WM_MBUTTONUP);
        QCoreApplication::processEvents();
        QCOMPARE(activated.count(),2);
        QVERIFY(captures.isEmpty());
        QVERIFY(!trigger.quickCaptureCaptured_);
    }

    Q_SLOT void quickCaptureRespectsEnablementAcrossMousePressAndRelease()
    {
        ap::PanelTrigger trigger;
        trigger.setPaused(false);
        trigger.settings_.middleButton=true;
        trigger.settings_.quickCaptureTrigger="middle";
        trigger.settings_.quickCaptureAdornKey.clear();
        trigger.settings_.quickCaptureEnabled=true;
        trigger.circleSettings_.mouseButton="none";
        trigger.gestureSettings_.mouseButton="none";
        QSignalSpy panel(&trigger,&ap::PanelTrigger::activated);
        QSignalSpy capture(&trigger,&ap::PanelTrigger::quickCaptureRequested);
        MSLLHOOKSTRUCT mouse{};
        auto send=[&](WPARAM message){
            return ap::PanelTrigger::mouseProc(HC_ACTION,message,reinterpret_cast<LPARAM>(&mouse));
        };
        QCOMPARE(send(WM_MBUTTONDOWN),LRESULT(1));
        QVERIFY(trigger.quickCaptureCaptured_);
        QVERIFY(!trigger.middleCaptured_);
        QCOMPARE(send(WM_MBUTTONUP),LRESULT(1));
        QTRY_COMPARE(capture.count(),1);
        QVERIFY(panel.isEmpty());
        QVERIFY(!trigger.quickCaptureCaptured_);

        // Disable an in-flight capture. Suppress its up event but do not run either command.
        QCOMPARE(send(WM_MBUTTONDOWN),LRESULT(1));
        trigger.settings_.quickCaptureEnabled=false;
        QCOMPARE(send(WM_MBUTTONUP),LRESULT(1));
        QCoreApplication::processEvents();
        QCOMPARE(capture.count(),1);
        QVERIFY(panel.isEmpty());
        QVERIFY(!trigger.quickCaptureCaptured_);
        QVERIFY(trigger.quickCaptureButton_.isEmpty());
        QCOMPARE(trigger.quickCaptureTarget_,quintptr(0));

        // A press that opened the panel should still own its release after capture is enabled.
        QCOMPARE(send(WM_MBUTTONDOWN),LRESULT(1));
        QVERIFY(trigger.middleCaptured_);
        trigger.settings_.quickCaptureEnabled=true;
        QCOMPARE(send(WM_MBUTTONUP),LRESULT(1));
        QTRY_COMPARE(panel.count(),1);
        QVERIFY(!trigger.middleCaptured_);
        QCOMPARE(capture.count(),1);

        // A queued capture may also be disabled before the event loop dispatches it.
        QCOMPARE(send(WM_MBUTTONDOWN),LRESULT(1));
        QCOMPARE(send(WM_MBUTTONUP),LRESULT(1));
        trigger.settings_.quickCaptureEnabled=false;
        QCoreApplication::processEvents();
        QCOMPARE(capture.count(),1);
        QCOMPARE(panel.count(),1);
    }

    Q_SLOT void textCommandHookConsumesMatchedKeyAndIgnoresInjectedEvents()
    {
        ap::PanelTrigger trigger;
        trigger.setPaused(false);
        int calls = 0;
        int resets = 0;
        trigger.setTextCommandHandler([&](QChar ch, const QString& key, quintptr, quintptr) {
            if (ch.isNull() && key.isEmpty()) { ++resets; return false; }
            ++calls;
            return key == QStringLiteral("Tab") || key == QStringLiteral("F8");
        });
        KBDLLHOOKSTRUCT key{};
        key.vkCode = VK_TAB;
        key.flags = LLKHF_INJECTED;
        const auto raw = reinterpret_cast<LPARAM>(&key);
        ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYDOWN, raw);
        QCOMPARE(calls, 0);
        key.flags = 0;
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYDOWN, raw), LRESULT(1));
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYDOWN, raw), LRESULT(1));
        QCOMPARE(calls, 1);
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYUP, raw), LRESULT(1));
        QVERIFY(trigger.consumedKeys_.isEmpty());
        key.vkCode = VK_RETURN;
        QVERIFY(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYDOWN, raw) != LRESULT(1));
        QCOMPARE(calls, 2);
        key.vkCode = VK_F8;
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYDOWN, raw), LRESULT(1));
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYUP, raw), LRESULT(1));
        QCOMPARE(calls, 3);
        key.flags = LLKHF_ALTDOWN;
        QVERIFY(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_SYSKEYDOWN, raw) != LRESULT(1));
        QCOMPARE(calls, 3);
        QCOMPARE(resets, 1);
        key.flags = 0;
        trigger.setPaused(true);
        QCOMPARE(resets, 2);
        ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYDOWN, raw);
        QCOMPARE(calls, 3);
    }
    Q_SLOT void leftButtonAssistMapsCommandsAndIgnoresPausedInput()
    {
        const QHash<DWORD, QString> commands{
            {'C', QStringLiteral("Ctrl+C")}, {'X', QStringLiteral("Ctrl+X")},
            {'V', QStringLiteral("Ctrl+V")}, {'A', QStringLiteral("Ctrl+A")},
            {'S', QStringLiteral("Search")}, {'D', QStringLiteral("Delete")},
            {'R', QStringLiteral("Run")}, {'B', QStringLiteral("Ctrl+B")},
            {'Z', QStringLiteral("Ctrl+Z")}, {'I', QStringLiteral("Ctrl+I")},
            {'U', QStringLiteral("Ctrl+U")}, {VK_CAPITAL, QStringLiteral("Enter")}};
        for (auto it = commands.cbegin(); it != commands.cend(); ++it)
            QCOMPARE(ap::PanelTrigger::leftButtonAssistCommand(it.key()), it.value());
        QCOMPARE(ap::PanelTrigger::leftButtonAssistCommand(VK_F8), QString());
        QCOMPARE(ap::normalizeLeftButtonAssistKey(QStringLiteral("escape")), QStringLiteral("Esc"));
        QCOMPARE(ap::PanelTrigger::leftButtonAssistVirtualKey(QStringLiteral("ESCAPE")), VK_ESCAPE);
        QCOMPARE(ap::PanelTrigger::leftButtonAssistVirtualKey(QStringLiteral("Esc")), VK_ESCAPE);
        QCOMPARE(ap::PanelTrigger::leftButtonAssistMouseCommand(WM_XBUTTONDOWN, XBUTTON1 << 16), QStringLiteral("Ctrl+V"));
        QCOMPARE(ap::PanelTrigger::leftButtonAssistMouseCommand(WM_XBUTTONDOWN, XBUTTON2 << 16), QStringLiteral("Ctrl+V"));
        QCOMPARE(ap::PanelTrigger::leftButtonAssistMouseCommand(WM_XBUTTONUP, XBUTTON1 << 16), QString());
        QCOMPARE(ap::PanelTrigger::leftButtonAssistMouseCommand(WM_RBUTTONDOWN, 0), QStringLiteral("CopyOrPaste"));

        ap::PanelTrigger trigger;
        trigger.setSelectionAssistEnabled(true);
        trigger.setPaused(true);
        KBDLLHOOKSTRUCT key{};
        key.vkCode = 'C';
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYDOWN, reinterpret_cast<LPARAM>(&key)), LRESULT(0));
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYUP, reinterpret_cast<LPARAM>(&key)), LRESULT(0));
        QVERIFY(trigger.consumedKeys_.isEmpty());
    }
    Q_SLOT void leftButtonAssistRoutesOnceBeforeReleaseAndCancelsStaleCommands()
    {
        const auto target = ap::platform::foregroundWindow();
        if (!ap::platform::isExternalWindow(target) || !ap::platform::modifiersReleased())
            QSKIP("Requires an external foreground window with released modifiers.");
        ap::PanelTrigger trigger;
        trigger.selectionAssistEnabled_ = true;
        trigger.leftDragTracking_ = true;
        trigger.leftButtonTarget_ = target;
        trigger.trackedKeyVk_ = 'A';
        trigger.trackedKeyClean_ = true;
        int textCalls = 0;
        trigger.textCommandHandler_ = [&](QChar, const QString&, quintptr, quintptr) {
            ++textCalls;
            return false;
        };
        QSignalSpy commands(&trigger, &ap::PanelTrigger::leftButtonAssistTriggered);
        QSignalSpy selections(&trigger, &ap::PanelTrigger::selectionGestureFinished);
        KBDLLHOOKSTRUCT key{};
        key.vkCode = 'C';
        const auto raw = reinterpret_cast<LPARAM>(&key);
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYDOWN, raw), LRESULT(1));
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYDOWN, raw), LRESULT(1));
        QCOMPARE(textCalls, 0);
        QCOMPARE(trigger.trackedKeyVk_, DWORD(0));
        QCoreApplication::processEvents();
        QCOMPARE(commands.size(), 1);
        QCOMPARE(commands.first()[0].toString(), QStringLiteral("Ctrl+C"));
        QCOMPARE(commands.first()[1].value<quintptr>(), target);
        QVERIFY(trigger.leftDragTracking_);
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYUP, raw), LRESULT(1));
        QVERIFY(trigger.consumedKeys_.isEmpty());

        MSLLHOOKSTRUCT mouse{};
        mouse.pt = {100, 100};
        ap::PanelTrigger::mouseProc(HC_ACTION, WM_LBUTTONUP, reinterpret_cast<LPARAM>(&mouse));
        QCoreApplication::processEvents();
        QCOMPARE(selections.size(), 0);
        QVERIFY(!trigger.leftDragTracking_);

        trigger.leftDragTracking_ = true;
        trigger.leftButtonTarget_ = target;
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYDOWN, raw), LRESULT(1));
        trigger.setPaused(true);
        trigger.setPaused(false);
        QCoreApplication::processEvents();
        QCOMPARE(commands.size(), 1);
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYUP, raw), LRESULT(1));
        QVERIFY(!trigger.leftDragTracking_);

        trigger.leftDragTracking_ = true;
        trigger.leftButtonTarget_ = target;
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYDOWN, raw), LRESULT(1));
        trigger.setSelectionAssistEnabled(false);
        QCoreApplication::processEvents();
        QCOMPARE(commands.size(), 1);
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYUP, raw), LRESULT(1));
        QVERIFY(trigger.consumedKeys_.isEmpty());
    }

    Q_SLOT void leftButtonAssistRulesSelectProcessOverrideAndBlacklist()
    {
        const auto target = ap::platform::foregroundWindow();
        if (!ap::platform::isExternalWindow(target))
            QSKIP("Requires an external foreground window.");
        const auto process = ap::platform::processName(target);
        QVERIFY(!process.isEmpty());
        ap::PanelTrigger trigger;
        ap::LeftButtonAssistRule global;
        global.id = QStringLiteral("global-c");
        global.key = QStringLiteral("C");
        global.pressAction = {ap::QuickActionType::Keystroke, QStringLiteral("Ctrl+C"), {}};
        ap::LeftButtonAssistRule specific = global;
        specific.id = QStringLiteral("specific-c");
        specific.processFilter = process;
        specific.pressAction = {ap::QuickActionType::Keystroke, QStringLiteral("Ctrl+X"), {}};
        trigger.leftButtonAssistRules_ = {global, specific};
        QCOMPARE(trigger.leftButtonAssistRule('C', target)->id, QStringLiteral("specific-c"));
        trigger.leftButtonAssistExcludedProcesses_ = process;
        QVERIFY(!trigger.leftButtonAssistProcessAllowed(target));
        QVERIFY(trigger.leftButtonAssistRule('C', target) == nullptr);
        if (!ap::platform::modifiersReleased()) QSKIP("Requires released modifiers for hook routing.");
        trigger.selectionAssistEnabled_ = true;
        trigger.leftDragTracking_ = true;
        trigger.leftButtonTarget_ = target;
        trigger.leftButtonAssistRules_.clear();
        trigger.leftButtonAssistRulesConfigured_ = false;
        QSignalSpy commands(&trigger, &ap::PanelTrigger::leftButtonAssistTriggered);
        KBDLLHOOKSTRUCT key{};
        key.vkCode = 'C';
        QVERIFY(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYDOWN, reinterpret_cast<LPARAM>(&key)) != LRESULT(1));
        QVERIFY(trigger.consumedKeys_.isEmpty());
        MSLLHOOKSTRUCT mouse{};
        mouse.mouseData = XBUTTON1 << 16;
        QVERIFY(ap::PanelTrigger::mouseProc(HC_ACTION, WM_XBUTTONDOWN, reinterpret_cast<LPARAM>(&mouse)) != LRESULT(1));
        QCoreApplication::processEvents();
        QVERIFY(commands.isEmpty());
    }

    Q_SLOT void leftButtonAssistLongPressTriggersConfiguredActionOnce()
    {
        const auto target = ap::platform::foregroundWindow();
        if (!ap::platform::isExternalWindow(target) || !ap::platform::modifiersReleased())
            QSKIP("Requires an external foreground window with released modifiers.");
        ap::PanelTrigger trigger;
        trigger.selectionAssistEnabled_ = true;
        trigger.leftDragTracking_ = true;
        trigger.leftButtonTarget_ = target;
        ap::LeftButtonAssistRule rule;
        rule.id = QStringLiteral("long-c");
        rule.key = QStringLiteral("C");
        rule.pressAction = {};
        rule.longPressAction = {ap::QuickActionType::InputText, QStringLiteral("long press"), {}};
        rule.longPressMs = 100;
        trigger.leftButtonAssistRules_ = {rule};
        QSignalSpy actions(&trigger, &ap::PanelTrigger::leftButtonAssistActionTriggered);
        KBDLLHOOKSTRUCT key{};
        key.vkCode = 'C';
        const auto raw = reinterpret_cast<LPARAM>(&key);
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYDOWN, raw), LRESULT(1));
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYDOWN, raw), LRESULT(1));
        QTRY_COMPARE_WITH_TIMEOUT(actions.size(), 1, 500);
        const auto action = actions.first()[0].value<ap::QuickAction>();
        QCOMPARE(action.type, ap::QuickActionType::InputText);
        QCOMPARE(action.content, QStringLiteral("long press"));
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYUP, raw), LRESULT(1));
        QVERIFY(!trigger.leftButtonAssistTimer_.isActive());
        rule.preserveOriginal = true;
        trigger.leftButtonAssistRules_ = {rule};
        QVERIFY(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYDOWN, raw) != LRESULT(1));
        QTest::qWait(50);
        QVERIFY(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYDOWN, raw) != LRESULT(1));
        QTRY_COMPARE_WITH_TIMEOUT(actions.size(), 2, 300);
        QVERIFY(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYUP, raw) != LRESULT(1));
        QVERIFY(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYDOWN, raw) != LRESULT(1));
        ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYUP, raw);
        QTest::qWait(140);
        QCOMPARE(actions.size(), 2);
        QVERIFY(ap::PanelTrigger::keyboardProc(HC_ACTION, WM_KEYDOWN, raw) != LRESULT(1));
        MSLLHOOKSTRUCT mouse{};
        ap::PanelTrigger::mouseProc(HC_ACTION, WM_LBUTTONUP, reinterpret_cast<LPARAM>(&mouse));
        QVERIFY(!trigger.leftButtonAssistTimer_.isActive());
        QCOMPARE(trigger.leftButtonAssistKeyVk_, DWORD(0));
    }

    static ap::Document document()
    {
        auto result=ap::starterDocument();
        result.circle.moveCursor=false;
        result.circle.timeoutMs=0;
        ap::findProfile(result,"global")->circle.positions[0]={result.actions[0].id,"direct",{}};
        ap::findProfile(result,"global")->circle.positions[24]={result.actions[1].id,"expanded",{}};
        return result;
    }
    static void select(ap::CircleWindow& wheel,int position)
    {
        wheel.track(wheel.mapToGlobal(wheel.positionCenter(position).toPoint()));
    }
private slots:
    void quickActionTypesRoundTripAndValidationIsTransactional()
    {
        const auto doc=document();
        const QSet<QString> ids{doc.actions[0].id};
        const QHash<ap::QuickActionType,QString> contents{
            {ap::QuickActionType::Keystroke,"Ctrl+Alt+D1"},
            {ap::QuickActionType::SendKeys,"^(kc){ENTER}"},
            {ap::QuickActionType::InputText,QStringLiteral("你好\nworld")},
            {ap::QuickActionType::InputScript,"input:test\ndelay:50\nhotkey:Ctrl+S"},
            {ap::QuickActionType::InputRecord,"0; KD; LShiftKey;\n50; KP; D1;\n10; KU; LShiftKey;"},
            {ap::QuickActionType::PasteText,"{cliptext}:{0:yyyy}"},
            {ap::QuickActionType::PasteHtml,"<b>hello</b>"},
            {ap::QuickActionType::RunOrOpen,"%LOCALAPPDATA%"},
            {ap::QuickActionType::Operation,"quicker_show_search"},
            {ap::QuickActionType::Action,doc.actions[0].id}};
        QString error;
        for(const auto type:ap::quickActionTypes()){
            const ap::QuickAction source{type,contents.value(type),type==ap::QuickActionType::Action?QString("raw=1"):QString()};
            ap::QuickAction restored;
            QVERIFY2(ap::deserializeQuickAction(ap::serializeQuickAction(source),ids,restored,error),qPrintable(error));
            QVERIFY(restored==source);
            QVERIFY(!ap::quickActionTypeKey(type).isEmpty());
            QVERIFY(!ap::quickActionTypeLabel(type).isEmpty());
        }
        ap::QuickAction unchanged{ap::QuickActionType::PasteText,"keep",{}};
        const auto original=unchanged;
        auto invalid=ap::serializeQuickAction({ap::QuickActionType::Action,"missing",{}});
        QVERIFY(!ap::deserializeQuickAction(invalid,ids,unchanged,error));QVERIFY(unchanged==original);
        invalid=ap::serializeQuickAction(original);invalid["type"]="invalid";
        QVERIFY(!ap::deserializeQuickAction(invalid,ids,unchanged,error));QVERIFY(unchanged==original);
        invalid=ap::serializeQuickAction(original);invalid["parameters"]=42;
        QVERIFY(!ap::deserializeQuickAction(invalid,ids,unchanged,error));QVERIFY(unchanged==original);
        QVERIFY(!ap::validateQuickAction({ap::QuickActionType::Operation,"missing",{}},ids).isEmpty());
        QVERIFY(!ap::validateQuickAction({ap::QuickActionType::SendKeys,"^(broken",{}},ids).isEmpty());
        QVERIFY(ap::validateQuickAction({ap::QuickActionType::SendKeys,"FILE:C:/later.txt",{}},ids).isEmpty());
    }
    void recordedInputCompilesAndRejectsInvalidData()
    {
        using T = ap::InputCommandType;
        const auto data = QStringLiteral("// 输入\n0; KD; LShiftKey;\n50; KP; D1;\n0; KU; LShiftKey;\n"
            "2; MC; Left,150,220,1;\n0; MW; None,,,-120;\n0; MH; ,-99999,-99999,120;\n"
            "0; MVD; None,-10,0,0;\n0; MD; XButton2,,,0;\n3; MU; XButton2,,,0;\n0; TI; {cliptext};");
        QString error;
        QVector<ap::InputCommand> out;
        QVERIFY2(ap::compileInputRecord(data, out, error), qPrintable(error));
        QCOMPARE(out.size(), 16);
        QCOMPARE(out[0].value, int(VK_LSHIFT));
        QCOMPARE(out[1].type, T::Delay);
        QCOMPARE(out[1].value, 50);
        QCOMPARE(out[2].type, T::KeyDown);
        QCOMPARE(out[2].value, int('1'));
        QCOMPARE(out[3].type, T::KeyUp);
        QCOMPARE(out[4].value, int(VK_LSHIFT));
        QCOMPARE(out[6].type, T::MouseMoveTo);
        QCOMPARE(out[6].x, 150.);
        QCOMPARE(out[6].y, 220.);
        QCOMPARE(out[7].type, T::MouseDown);
        QCOMPARE(out[8].type, T::MouseUp);
        QCOMPARE(out[9].type, T::Wheel);
        QCOMPARE(out[9].value, -120);
        QCOMPARE(out[10].type, T::HorizontalWheel);
        QCOMPARE(out[11].type, T::MouseMove);
        QCOMPARE(out[11].x, -10.);
        QCOMPARE(out[12].value, 4);
        QCOMPARE(out[14].type, T::MouseUp);
        QCOMPARE(out[15].text, QStringLiteral("{cliptext}"));
        ap::QuickActionEditor editor(document());
        const ap::QuickAction record{ap::QuickActionType::InputRecord, data, {}};
        editor.setAction(record);
        QCOMPARE(editor.action(), record);
        auto* content = editor.findChild<QPlainTextEdit*>("quickActionContent");
        QVERIFY(content && !content->isHidden() && content->placeholderText().contains("KP;"));
        const auto json = QStringLiteral(R"({"version":1,"events":[{"type":"keyPress","delay":0,"code":65}]})");
        QVERIFY(ap::compileInputRecord(json, out, error));
        QCOMPARE(out.size(), 2);
        for (const auto* bad : {"// ignored", "1;DL;;", "0;KP;F25;", "0;KD;Shift;", "0;KU;Shift;",
                 "0;MD;Right,1,2,0;", "0;MU;Right,1,2,0;", "0;MC;None,1,2,0;", "0;XX;test;",
                 R"({"events":[{"type":"unknown","delay":0}]})",
                 R"({"events":[{"type":"keyPress","delay":0,"code":4294967361}]})",
                 R"({"events":[{"type":"mouseClick","delay":0,"x":"x","y":0,"code":1}]})"}) {
            QVERIFY2(!ap::compileInputRecord(bad, out, error), bad);
            QVERIFY(!error.isEmpty());
            QCOMPARE(out.size(), 2);
            QCOMPARE(out[0].value, 65);
            QVERIFY(!ap::validateQuickAction({ap::QuickActionType::InputRecord, bad, {}}, {}).isEmpty());
        }
    }
    void quickTextFilesExpandOnceAndKeepReplacementContentLiteral()
    {
        QTemporaryDir folder;QVERIFY(folder.isValid());
        const auto path=folder.filePath("text.txt");QFile file(path);QVERIFY(file.open(QIODevice::WriteOnly));
        const auto content=QStringLiteral("FILE:literal {cliptext} | {selection} | {0:yyyy-MM-dd}");
        QCOMPARE(file.write(content.toUtf8()),content.toUtf8().size());file.close();
        QString loaded,result,error;
        QVERIFY2(ap::readQuickText("FILE:"+path,loaded,error),qPrintable(error));QCOMPARE(loaded,content);
        const QDateTime now(QDate(2026,12,19),QTime(12,30));
        QVERIFY2(ap::expandQuickText(loaded,"{0:yyyy}","{cliptext}",now,result,error),qPrintable(error));
        QCOMPARE(result,QString("FILE:literal {0:yyyy} | {cliptext} | 2026-12-19"));
        QVERIFY(file.open(QIODevice::WriteOnly));QCOMPARE(file.write(QByteArray::fromHex("fffe604f7d59")),6);file.close();
        QVERIFY(ap::readQuickText("FILE:"+path,loaded,error));QCOMPARE(loaded,QStringLiteral("你好"));
        QVERIFY(file.open(QIODevice::WriteOnly));QCOMPARE(file.write(QByteArray::fromHex("c0ff")),2);file.close();
        loaded="keep";QVERIFY(!ap::readQuickText("FILE:"+path,loaded,error));QCOMPARE(loaded,QString("keep"));
        QVERIFY(!ap::readQuickText("FILE:"+folder.filePath("missing"),loaded,error));
    }
    void sendKeysCompileGroupsEscapesRepeatsAndUnicode()
    {
        QVector<ap::InputCommand> commands;QString error;
        QVERIFY2(ap::compileSendKeys("^(kc){LEFT 2}{+}{{}{}}",commands,error),qPrintable(error));
        QCOMPARE(commands.first().type,ap::InputCommandType::KeyDown);QCOMPARE(commands.first().value,int(VK_CONTROL));
        QCOMPARE(commands[5].type,ap::InputCommandType::KeyUp);QCOMPARE(commands[5].value,int(VK_CONTROL));
        int leftDown=0;QSet<int> held;
        for(const auto& command:commands){
            if(command.type==ap::InputCommandType::KeyDown){held.insert(command.value);if(command.value==VK_LEFT)++leftDown;}
            if(command.type==ap::InputCommandType::KeyUp)QVERIFY(held.remove(command.value));
        }
        QCOMPARE(leftDown,2);QVERIFY(held.isEmpty());
        QVERIFY(ap::compileSendKeys(QString::fromUcs4(U"😀"),commands,error));
        QCOMPARE(commands.size(),1);QCOMPARE(commands[0].type,ap::InputCommandType::Text);QCOMPARE(commands[0].text.size(),2);
        const auto unchanged=commands;
        for(const auto& invalid:QStringList{"^","(a","a)","{BADKEY}","{F17}","{WIN}","{#175}","{LEFT -1}","["}){
            QVERIFY2(!ap::compileSendKeys(invalid,commands,error),qPrintable(invalid));
            QCOMPARE(commands.size(),unchanged.size());QVERIFY(!error.isEmpty());
        }
        QVERIFY2(ap::compileKeystroke("Ctrl+Alt+D1",commands,error),qPrintable(error));
        QCOMPARE(commands[2].value,int('1'));QCOMPARE(commands.size(),6);
    }
    void inputScriptCompilesAllCommandsAndRejectsUnbalancedInputs()
    {
        QVector<ap::InputCommand> commands;QString error;
        const QString source="// comment\ninput: hello\ninput2:a\\r\\nb\\t\\\\\nsendkeys:{LEFT 2}\ndelay:15\npaste:text\n"
            "keydown:Ctrl\nkeypress:A\nkeyup:Ctrl\nhotkey:Ctrl+D1\nmoveto:50%,25%\nmove:10,-10\n"
            "click:left\ndbclick:x1\ndown:right\nup:right\nwheel:2\nwheeldelta:-2\nhwheel:3\nhwheeldelta:-3\n"
            "pastefile:C:/file.txt\npasteimage:C:/image.png";
        QVERIFY2(ap::compileInputScript(source,commands,error),qPrintable(error));
        QCOMPARE(commands[0].text,QString(" hello"));QCOMPARE(commands[1].text,QString("a\r\nb\t\\"));
        bool coordinates=false,wheel=false;
        for(const auto& item:commands){
            if(item.type==ap::InputCommandType::MouseMoveTo){coordinates=true;QVERIFY(item.percentX);QVERIFY(item.percentY);QCOMPARE(item.x,50.0);}
            if(item.type==ap::InputCommandType::Wheel&&item.value==240)wheel=true;
        }
        QVERIFY(coordinates);QVERIFY(wheel);QCOMPARE(commands.last().type,ap::InputCommandType::PasteImage);
        for(const auto& invalid:QStringList{"keydown:A","keyup:A","down:left","up:left","keydown:A\nkeypress:A\nkeyup:A",
                "keydown:Ctrl\nhotkey:Ctrl+C\nkeyup:Ctrl","move:10%,0","moveto:nan,1","delay:-1","input2:a\\x","unknown:a"}){
            QVector<ap::InputCommand> unchanged{{ap::InputCommandType::Text,"keep"}};
            QVERIFY2(!ap::compileInputScript(invalid,unchanged,error),qPrintable(invalid));
            QCOMPARE(unchanged.size(),1);QCOMPARE(unchanged[0].text,QString("keep"));
        }
        QVERIFY(ap::compileInputScript("input:a;;delay:1;;input:b",commands,error));QCOMPARE(commands.size(),3);
        QVERIFY(!ap::compileInputScript("sendkeys:{LEFT 70000}\nsendkeys:{LEFT 70000}",commands,error));
    }
    void quickOperationLayoutInheritanceRulesAndDeletion()
    {
        auto doc=document();const auto id=doc.actions[0].id;
        auto& local=ap::findProfile(doc,"generic")->circle.positions[0];
        local.operation=ap::QuickAction{ap::QuickActionType::None,{},{}};
        QCOMPARE(ap::circlePosition(doc,"generic",0),&local);
        local.operation->type=ap::QuickActionType::InheritGlobal;
        QCOMPARE(ap::circlePosition(doc,"generic",0),&ap::findProfile(doc,"global")->circle.positions[0]);
        local.operation=ap::QuickAction{ap::QuickActionType::PasteText,"local",{}};
        local.rules={{"WheelUp",{},{},ap::QuickAction{ap::QuickActionType::InputText,"wheel",{}}},
                     {"F1",{},{},ap::QuickAction{ap::QuickActionType::Action,id,"parameter"}}};
        ap::Document restored;QString error;
        QVERIFY2(ap::deserialize(ap::serialize(doc),restored,error),qPrintable(error));QVERIFY(restored==doc);
        ap::removePlacements(doc,id);doc.actions.removeFirst();
        QCOMPARE(local.rules.size(),1);QCOMPARE(local.operation->content,QString("local"));
        QVERIFY(ap::deserialize(ap::serialize(doc),restored,error));
        ap::CircleLayout invalid=ap::findProfile(doc,"generic")->circle;invalid.positions[0].actionId=doc.actions[0].id;
        ap::CircleLayout unchanged;unchanged.availability=1;
        QSet<QString> ids;for(const auto& action:doc.actions)ids.insert(action.id);
        QVERIFY(!ap::deserializeCircleLayout(ap::serializeCircleLayout(invalid),ids,unchanged,error));QCOMPARE(unchanged.availability,1);
    }
    void wheelQuickActionsExecuteDirectRepeatedRuleAndInheritedOperations()
    {
        auto doc=document();auto& global=ap::findProfile(doc,"global")->circle.positions[0];
        global={};global.operation=ap::QuickAction{ap::QuickActionType::PasteText,"direct",{}};
        global.rules={{"F1",{},{},ap::QuickAction{ap::QuickActionType::InputText,"global-rule",{}}}};
        auto& local=ap::findProfile(doc,"generic")->circle.positions[0];
        local.rules={{"F1",{},{},ap::QuickAction{ap::QuickActionType::InheritGlobal,{},{}}},
                     {"Any",{},{},ap::QuickAction{ap::QuickActionType::PasteText,"literal",{}}}};
        ap::CircleWindow wheel;wheel.setDocument(doc);
        QSignalSpy quick(&wheel,&ap::CircleWindow::quickActionRequested);QSignalSpy run(&wheel,&ap::CircleWindow::runRequested);
        QVERIFY(wheel.presentAt({400,400},"generic"));select(wheel,0);
        QVERIFY(wheel.trigger("F1"));QCOMPARE(quick.size(),1);QCOMPARE(quick[0][0].value<ap::QuickAction>().content,QString("global-rule"));
        QVERIFY(wheel.trigger("F2"));QCOMPARE(quick.size(),2);QCOMPARE(quick[1][0].value<ap::QuickAction>().content,QString("literal"));
        wheel.release();QCOMPARE(quick.size(),2);QVERIFY(run.isEmpty());
        local={};wheel.setDocument(doc);QVERIFY(wheel.presentAt({400,400},"generic"));select(wheel,0);wheel.release();
        QCOMPARE(quick.size(),3);QCOMPARE(quick.last()[0].value<ap::QuickAction>().content,QString("direct"));
        local.operation=ap::QuickAction{};wheel.setDocument(doc);QVERIFY(wheel.presentAt({400,400},"generic"));select(wheel,0);wheel.release();QCOMPARE(quick.size(),3);
    }
    void quickRunnerCancellationDiscardsQueuedPreviousRun()
    {
        ap::QuickActionRunner runner;QString error;
        QSignalSpy finished(&runner,&ap::QuickActionRunner::finished);
        QSignalSpy application(&runner,&ap::QuickActionRunner::applicationOperationRequested);
        QVERIFY(runner.start({ap::QuickActionType::ShowPanel,{},{}},0,error));QVERIFY(runner.busy());
        QVERIFY(!runner.start({ap::QuickActionType::None,{},{}},0,error));
        runner.cancel();QCOMPARE(finished.size(),1);QVERIFY(!runner.busy());
        const ap::QuickAction search{ap::QuickActionType::Operation,"quicker_show_search",QStringLiteral("预置查询")};
        QSignalSpy searchFinished(&runner,&ap::QuickActionRunner::finished);
        QVERIFY(runner.start(search,0,error));
        QTRY_COMPARE(application.size(),1);QVERIFY(runner.busy());QCOMPARE(finished.size(),1);
        const auto firstRequestId=application[0][1].toULongLong();
        QVERIFY(runner.finishApplicationOperation(firstRequestId,true,QStringLiteral("已打开搜索。")));
        QCOMPARE(searchFinished.size(),1);QVERIFY(searchFinished[0][0].toBool());QVERIFY(!runner.busy());
        QCOMPARE(finished.size(),2);QCOMPARE(application[0][0].value<ap::QuickAction>(),search);
        QVERIFY(runner.start(search,0,error));QTRY_COMPARE(application.size(),2);
        const auto secondRequestId=application[1][1].toULongLong();QVERIFY(secondRequestId!=firstRequestId);
        QVERIFY(!runner.finishApplicationOperation(firstRequestId,true,QStringLiteral("迟到的回执")));
        runner.cancel();QVERIFY(!runner.finishApplicationOperation(secondRequestId,true,QStringLiteral("已取消的回执")));
        QCOMPARE(finished.size(),3);QVERIFY(!finished[2][0].toBool());QVERIFY(!runner.busy());
        QVERIFY(!runner.start({ap::QuickActionType::Action,"missing",{}},0,error));QVERIFY(!runner.busy());
    }
    void clickToSelectCircleShowsAtCursorAndExecutesPosition()
    {
        auto doc=document();
        auto* global=ap::findProfile(doc,"global");
        global->circle.positions[0].operation=ap::QuickAction{ap::QuickActionType::Operation,"quicker_show_search",QStringLiteral("wheel selection")};
        ap::CircleWindow wheel;wheel.setDocument(doc);
        QSignalSpy quick(&wheel,&ap::CircleWindow::quickActionRequested);
        QVERIFY(wheel.presentAt({400,400},"global",true));QVERIFY(wheel.isVisible());
        QTest::mouseClick(&wheel,Qt::LeftButton,Qt::NoModifier,wheel.positionCenter(0).toPoint());
        QTRY_COMPARE(quick.size(),1);
        QCOMPARE(quick[0][0].value<ap::QuickAction>().parameters,QStringLiteral("wheel selection"));
        QVERIFY(!wheel.isVisible());
    }
    void operationParameterEditorOnlyShowsSupportedParameters()
    {
        const auto doc=document();ap::QuickActionEditor editor(doc);
        editor.setAction({ap::QuickActionType::Operation,"quicker_show_search",QStringLiteral("preset")});
        auto* parameterLabel=editor.findChild<QLabel*>("quickActionParametersLabel");QVERIFY(parameterLabel);
        auto* operation=editor.findChild<QComboBox*>("quickOperation");QVERIFY(operation);
        auto* parameters=editor.findChild<QLineEdit*>("circleDirectParameters");QVERIFY(parameters);
        QVERIFY(!parameters->isHidden());QCOMPARE(parameters->placeholderText(),QStringLiteral("直接以某个触发词开始搜索"));
        QCOMPARE(editor.action().parameters,QStringLiteral("preset"));
        QCOMPARE(parameterLabel->text(),QStringLiteral("预置搜索词"));
        editor.setAction({ap::QuickActionType::Operation,"showConfigWindow",{}});
        QVERIFY(parameters->isHidden());
        editor.setAction({ap::QuickActionType::Operation,"showCircleMenu",QStringLiteral("desktop")});
        QVERIFY(!parameters->isHidden());
        QCOMPARE(parameters->placeholderText(),QStringLiteral("选择场景标识，留空为前台程序场景"));
        QCOMPARE(editor.action().parameters,QStringLiteral("desktop"));
        QCOMPARE(parameterLabel->text(),QStringLiteral("场景标识"));
        const auto searchIndex=operation->findData(QStringLiteral("quicker_show_search"));QVERIFY(searchIndex>=0);
        operation->setCurrentIndex(searchIndex);QCOMPARE(parameterLabel->text(),QStringLiteral("预置搜索词"));
    }
    void monitorBrightnessUsesAdjacentWmiLevelAndNormalizedDdcRange()
    {
        quint8 target=255;
        QVERIFY(ap::nextMonitorBrightness(43,{0,25,50,75,100},0.05,target));QCOMPARE(target,quint8(50));
        QVERIFY(ap::nextMonitorBrightness(43,{0,25,50,75,100},-0.05,target));QCOMPARE(target,quint8(25));
        QVERIFY(ap::nextMonitorBrightness(98,{0,25,50,75,100},0.05,target));QCOMPARE(target,quint8(100));
        QVERIFY(ap::nextMonitorBrightness(2,{0,25,50,75,100},-0.05,target));QCOMPARE(target,quint8(0));
        QVERIFY(ap::nextMonitorBrightness(50,{0,25,50,75,100},0.05,target));QCOMPARE(target,quint8(75));
        QVERIFY(ap::nextMonitorBrightness(50,{0,25,50,75,100},-0.05,target));QCOMPARE(target,quint8(25));
        QVERIFY(!ap::nextMonitorBrightness(100,{0,25,50,75,100},0.05,target));
        QVERIFY(!ap::nextMonitorBrightness(0,{0,25,50,75,100},-0.05,target));
        quint32 ddcTarget=0;
        QVERIFY(ap::adjustedMonitorBrightnessValue(10,50,210,0.05,ddcTarget));QCOMPARE(ddcTarget,quint32(60));
        QVERIFY(ap::adjustedMonitorBrightnessValue(10,50,210,-0.05,ddcTarget));QCOMPARE(ddcTarget,quint32(40));
        QVERIFY(ap::adjustedMonitorBrightnessValue(10,10,210,-0.05,ddcTarget));QCOMPARE(ddcTarget,quint32(10));
        QVERIFY(ap::adjustedMonitorBrightnessValue(10,210,210,0.05,ddcTarget));QCOMPARE(ddcTarget,quint32(210));
        QVERIFY(!ap::adjustedMonitorBrightnessValue(10,211,210,0.05,ddcTarget));
        QVERIFY(!ap::adjustedMonitorBrightnessValue(10,10,10,0.05,ddcTarget));
    }
    void configurationRoundTripAndLegacyDefaults()
    {
        auto source=document();source.circle.mouseButton="x2";source.circle.outer16=true;
        source.circle.backgroundOpacity=47;source.circle.overlayOpacity=18;
        source.circle.backgroundImage="C:/test image.png";source.circle.repeatKey="Ctrl+F2";
        ap::findProfile(source,"generic")->circle.availability=0;
        ap::findProfile(source,"generic")->circle.positions[23]={source.actions[2].id,"query",{{"WheelDown",source.actions[3].id,"next"},{"Any",source.actions[4].id,{}}}};
        ap::Document restored;QString error;
        QVERIFY2(ap::deserialize(ap::serialize(source),restored,error),qPrintable(error));QVERIFY(restored==source);
        QTemporaryDir folder;ap::ActionStore store(folder.filePath("actions.json"));
        QVERIFY2(store.save(source,error),qPrintable(error));QVERIFY(store.load(restored,error));QVERIFY(restored==source);
        auto legacy=ap::serialize(ap::starterDocument());legacy.remove("circle");
        auto profiles=legacy.value("profiles").toArray();
        for(int i=0;i<profiles.size();++i){auto entry=profiles[i].toObject();entry.remove("circle");profiles[i]=entry;}
        legacy.insert("profiles",profiles);QVERIFY(ap::deserialize(legacy,restored,error));
        QVERIFY(restored.circle==ap::CircleSettings{});
        for(const auto& profile:restored.profiles)QVERIFY(profile.circle==ap::CircleLayout{});
    }
    void malformedConfigurationLeavesDocumentUntouched()
    {
        const auto valid=document();const auto baseline=ap::serialize(valid);QString error;
        QList<QJsonObject> invalid;
        for(const auto& field:QStringList{"size","timeoutMs","overlayOpacity","backgroundOpacity"}){
            auto config=baseline;auto settings=config.value("circle").toObject();settings.insert(field,1.5);config.insert("circle",settings);invalid.append(config);
        }
        for(const auto& pair:QList<QPair<QString,QJsonValue>>{{"mouseButton","left"},{"repeatKey","Any"},{"repeatKey","bad"},{"labelColor","bad-color"},{"outer16",1}}){
            auto config=baseline;auto settings=config.value("circle").toObject();settings.insert(pair.first,pair.second);config.insert("circle",settings);invalid.append(config);
        }
        auto badReference=baseline;auto profiles=badReference.value("profiles").toArray();auto global=profiles[0].toObject();auto circle=global.value("circle").toObject();
        auto positions=circle.value("positions").toArray();auto first=positions[0].toObject();first.insert("actionId","missing");positions[0]=first;circle.insert("positions",positions);global.insert("circle",circle);profiles[0]=global;badReference.insert("profiles",profiles);invalid.append(badReference);
        auto duplicate=valid;auto& rules=ap::findProfile(duplicate,"global")->circle.positions[0].rules;
        rules={{"F2",valid.actions[0].id,{}},{"f2",valid.actions[1].id,{}}};invalid.append(ap::serialize(duplicate));
        for(const auto& config:invalid){auto target=valid;QVERIFY(!ap::deserialize(config,target,error));QVERIFY(target==valid);QVERIFY(!error.isEmpty());}
    }
    void contextualOverridesAndGlobalExpansion()
    {
        auto doc=document();
        ap::Profile app;app.id="app";app.title="App";app.processes="word.EXE;code";doc.profiles.append(app);
        QCOMPARE(ap::circleProfileForContext(doc,"C:/Apps/WORD.exe"),QString("app"));
        QCOMPARE(ap::profileForContext(doc,"word.exe"),QString("generic"));
        QCOMPARE(ap::circleProfileForContext(doc,"word.exe","desktop"),QString("desktop"));
        const auto first=doc.actions[0].id,second=doc.actions[1].id;
        QCOMPARE(ap::circlePosition(doc,"app",0)->actionId,first);
        auto* profile=ap::findProfile(doc,"app");profile->circle.positions[0].actionId=second;
        QCOMPARE(ap::circlePosition(doc,"app",0)->actionId,second);
        QCOMPARE(ap::circlePosition(doc,"app",0,ap::CircleDisplay::Global)->actionId,first);
        QVERIFY(ap::circlePosition(doc,"app",1,ap::CircleDisplay::Current)->actionId.isEmpty());
        profile->circle.positions[24].actionId=first;
        QCOMPARE(ap::circlePosition(doc,"app",24)->actionId,second);
        doc.circle.defaultDisabled=true;QVERIFY(!ap::circleEnabled(doc,"app"));
        profile->circle.availability=1;QVERIFY(ap::circleEnabled(doc,"app"));
        doc.circle.defaultDisabled=false;profile->circle.availability=0;QVERIFY(!ap::circleEnabled(doc,"app"));
        QVERIFY(!ap::circlePosition(doc,"app",-1));QVERIFY(!ap::circlePosition(doc,"app",32));
    }
    void deletingActionRemovesDirectAndKeyReferences()
    {
        auto doc=document();const auto id=doc.actions[0].id;
        auto& position=ap::findProfile(doc,"generic")->circle.positions[3];
        position={id,"old",{{"F2",id,"old"},{"F3",doc.actions[1].id,"keep"}}};
        ap::removePlacements(doc,id);doc.actions.removeFirst();
        QVERIFY(position.actionId.isEmpty());QVERIFY(position.parameters.isEmpty());QCOMPARE(position.rules.size(),1);
        QCOMPARE(position.rules[0].trigger,QString("F3"));ap::Document restored;QString error;
        QVERIFY2(ap::deserialize(ap::serialize(doc),restored,error),qPrintable(error));
    }
    void geometryCoversBothRingsAndEightExpansionDirections()
    {
        QCOMPARE(ap::circleHitTest({0,0},200,false),-1);
        QCOMPARE(ap::circleHitTest({0,-31},200,false),-1);
        for(bool outer16:{false,true}){
            for(int index=0;index<8;++index){
                const double angle=index*std::numbers::pi/4;
                const QPointF unit(std::sin(angle),-std::cos(angle));
                QCOMPARE(ap::circleHitTest(unit*72,200,outer16),index);
                QCOMPARE(ap::circleHitTest(unit*1000,200,outer16),24+index);
            }
            const int count=outer16?16:8;
            for(int index=0;index<count;++index){
                const double angle=index*2*std::numbers::pi/count;
                QCOMPARE(ap::circleHitTest({std::sin(angle)*150,-std::cos(angle)*150},200,outer16),8+index);
            }
        }
        QCOMPARE(ap::circleHitTest({0,-300},200,false,true),-1);
        QCOMPARE(ap::circleHitTest({0,-230},200,false,true),24);
    }
    void directReleaseExpansionAndDebug()
    {
        const auto doc=document();ap::CircleWindow wheel;wheel.setDocument(doc);
        QSignalSpy run(&wheel,&ap::CircleWindow::runRequested);QSignalSpy dismissed(&wheel,&ap::CircleWindow::dismissed);
        QVERIFY(wheel.presentAt({400,400},"generic"));select(wheel,0);QCOMPARE(wheel.selectedPosition(),0);
        wheel.release(false,true);QCOMPARE(run.size(),1);QCOMPARE(run[0][0].toString(),doc.actions[0].id);
        QCOMPARE(run[0][1].toString(),QString("direct"));QVERIFY(run[0][2].toBool());QVERIFY(!wheel.isVisible());QCOMPARE(dismissed.size(),1);
        QVERIFY(wheel.presentAt({400,400},"generic"));select(wheel,24);wheel.release();
        QCOMPARE(run.size(),2);QCOMPARE(run[1][0].toString(),doc.actions[1].id);
        QVERIFY(wheel.presentAt({400,400},"generic"));select(wheel,1);wheel.release();QCOMPARE(run.size(),2);
    }
    void repeatedKeysDoNotDuplicateOnReleaseAndRulesTakePriority()
    {
        auto doc=document();auto& position=ap::findProfile(doc,"global")->circle.positions[0];
        position.rules={{"WheelUp",doc.actions[1].id,"wheel"},{"F2",doc.actions[2].id,"key"}};
        ap::CircleWindow wheel;wheel.setDocument(doc);QSignalSpy run(&wheel,&ap::CircleWindow::runRequested);
        QVERIFY(wheel.presentAt({400,400},"generic"));select(wheel,0);
        QVERIFY(wheel.trigger("F1"));QVERIFY(wheel.trigger("F1"));QCOMPARE(run.size(),2);wheel.release();QCOMPARE(run.size(),2);
        QVERIFY(wheel.presentAt({400,400},"generic"));select(wheel,0);
        QVERIFY(wheel.trigger("WheelUp"));QCOMPARE(run.last()[0].toString(),doc.actions[1].id);QCOMPARE(wheel.display(),ap::CircleDisplay::Merged);
        QVERIFY(wheel.trigger("F2"));QCOMPARE(run.last()[0].toString(),doc.actions[2].id);wheel.release();QCOMPARE(run.size(),4);
        position.rules.prepend({"F1",doc.actions[3].id,"override"});wheel.setDocument(doc);
        QVERIFY(wheel.presentAt({400,400},"generic"));select(wheel,0);QVERIFY(wheel.trigger("F1"));QCOMPARE(run.last()[0].toString(),doc.actions[3].id);wheel.cancel();
    }
    void anyKeyPassesNameAndExactRuleWins()
    {
        auto doc=document();ap::findProfile(doc,"global")->circle.positions[0].rules={{"Any",doc.actions[1].id,"unused"},{"F2",doc.actions[2].id,"exact"}};
        ap::CircleWindow wheel;wheel.setDocument(doc);QSignalSpy run(&wheel,&ap::CircleWindow::runRequested);
        QVERIFY(wheel.presentAt({400,400},"generic"));select(wheel,0);QVERIFY(wheel.trigger("7"));
        QCOMPARE(run.last()[0].toString(),doc.actions[1].id);QCOMPARE(run.last()[1].toString(),QString("7"));
        QVERIFY(wheel.trigger("F2"));QCOMPARE(run.last()[0].toString(),doc.actions[2].id);QCOMPARE(run.last()[1].toString(),QString("exact"));
        QVERIFY(wheel.trigger("LeftButton"));QVERIFY(wheel.isVisible());QCOMPARE(run.last()[1].toString(),QString("LeftButton"));
        QVERIFY(wheel.trigger("ESCAPE"));QVERIFY(!wheel.isVisible());QCOMPARE(run.size(),3);
    }
    void extendedKeyNamesRoundTripAndReachRules()
    {
        for(const auto key:QList<unsigned int>{VK_NUMPAD0,VK_NUMPAD9,VK_ADD,VK_DECIMAL,VK_OEM_1,VK_OEM_PLUS,VK_MEDIA_PLAY_PAUSE,VK_VOLUME_UP,VK_BACK,0xe8}){
            const auto name=ap::circleVirtualKeyName(key);
            QVERIFY(!name.isEmpty());
            QCOMPARE(ap::normalizeCircleTrigger(name.toLower()),name);
            QCOMPARE(ap::normalizeCircleTrigger("shift+ctrl+"+name),"Ctrl+Shift+"+name);
        }
        QVERIFY(ap::circleVirtualKeyName(0).isEmpty());
        QVERIFY(ap::circleVirtualKeyName(256).isEmpty());
        auto doc=document();
        ap::findProfile(doc,"global")->circle.positions[0].rules={{"Any",doc.actions[1].id,{}},{"Ctrl+NumPad0",doc.actions[2].id,"numpad"}};
        ap::Document restored;
        QString error;
        QVERIFY(ap::deserialize(ap::serialize(doc),restored,error));
        ap::CircleWindow wheel;
        wheel.setDocument(restored);
        QSignalSpy run(&wheel,&ap::CircleWindow::runRequested);
        QVERIFY(wheel.presentAt({400,400},"generic"));
        select(wheel,0);
        QVERIFY(wheel.trigger("OemPlus"));
        QCOMPARE(run.last()[1].toString(),QString("OemPlus"));
        QVERIFY(wheel.trigger("Ctrl+NumPad0"));
        QCOMPARE(run.last()[1].toString(),QString("numpad"));
        QVERIFY(!wheel.trigger({}));
        QCOMPARE(run.size(),2);
        wheel.cancel();
    }
    void displaySwitchCancelMenuAndTimeout()
    {
        auto doc=document();ap::CircleWindow wheel;wheel.setDocument(doc);QSignalSpy run(&wheel,&ap::CircleWindow::runRequested);QSignalSpy menu(&wheel,&ap::CircleWindow::actionMenuRequested);
        QVERIFY(wheel.presentAt({400,400},"generic"));select(wheel,0);QVERIFY(wheel.trigger("WheelUp"));QCOMPARE(wheel.display(),ap::CircleDisplay::Global);
        wheel.trigger("WheelDown");QCOMPARE(wheel.display(),ap::CircleDisplay::Merged);wheel.trigger("WheelDown");QCOMPARE(wheel.display(),ap::CircleDisplay::Current);
        wheel.trigger("LeftButton");QVERIFY(!wheel.isVisible());QVERIFY(run.isEmpty());
        QVERIFY(wheel.presentAt({400,400},"generic"));select(wheel,0);wheel.release(true);QCOMPARE(menu.size(),1);QCOMPARE(menu[0][0].toString(),doc.actions[0].id);QVERIFY(run.isEmpty());
        doc.circle.timeoutMs=40;wheel.setDocument(doc);QVERIFY(wheel.presentAt({400,400},"generic"));QTRY_VERIFY(!wheel.isVisible());QVERIFY(run.isEmpty());
        doc.circle.defaultDisabled=true;wheel.setDocument(doc);QVERIFY(!wheel.presentAt({400,400},"generic"));
    }
    void screenConstraintAndNativeRendering()
    {
        auto doc=document();doc.circle.outer16=true;
        for(int i=0;i<32;++i)ap::findProfile(doc,"global")->circle.positions[i].actionId=doc.actions[i%doc.actions.size()].id;
        ap::CircleWindow wheel;wheel.setDocument(doc);const auto area=QGuiApplication::primaryScreen()->availableGeometry();
        QVERIFY(wheel.presentAt(area.topLeft(),"generic"));QVERIFY(area.contains(wheel.geometry()));
        const auto folder=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../artifacts");
        QVERIFY(wheel.grab().save(folder+"/circle-runtime-"+QGuiApplication::platformName()+".png"));wheel.cancel();
        ap::CircleManager manager;manager.setDocument(doc);manager.show();QCoreApplication::processEvents();
        QVERIFY(manager.grab().save(folder+"/circle-manager-"+QGuiApplication::platformName()+".png"));
    }
    void editorDragMoveCopyAndReferencedActionDrop()
    {
        auto doc=document();ap::CircleManager manager;manager.setDocument(doc);manager.show();auto* wheel=manager.findChild<ap::CircleWindow*>("circleEditor");QVERIFY(wheel);
        QSignalSpy changed(&manager,&ap::CircleManager::documentEdited);QCoreApplication::processEvents();
        const auto from=wheel->positionCenter(0).toPoint(),to=wheel->positionCenter(1).toPoint();
        QTest::mousePress(wheel,Qt::LeftButton,Qt::NoModifier,from);QTest::mouseRelease(wheel,Qt::LeftButton,Qt::NoModifier,to);
        QCOMPARE(changed.size(),1);auto next=qvariant_cast<ap::Document>(changed.last()[0]);
        QVERIFY(ap::findProfile(next,"global")->circle.positions[0].actionId.isEmpty());QCOMPARE(ap::findProfile(next,"global")->circle.positions[1].actionId,doc.actions[0].id);
        QTest::mousePress(wheel,Qt::LeftButton,Qt::ControlModifier,to);QTest::mouseRelease(wheel,Qt::LeftButton,Qt::ControlModifier,from);
        QCOMPARE(changed.size(),2);next=qvariant_cast<ap::Document>(changed.last()[0]);
        QCOMPARE(ap::findProfile(next,"global")->circle.positions[0].actionId,doc.actions[0].id);QCOMPARE(next.actions.size(),doc.actions.size());
        const auto page=ap::findProfile(next,"global")->pageIds.first();std::unique_ptr<QMimeData> mime(ap::ActionSlotDrag::mimeData(next,page,1));QVERIFY(mime);
        const auto destination=wheel->positionCenter(2).toPoint();
        QDragEnterEvent enter(destination,Qt::CopyAction|Qt::MoveAction,mime.get(),Qt::LeftButton,Qt::NoModifier);QCoreApplication::sendEvent(wheel,&enter);QVERIFY(enter.isAccepted());
        QDropEvent drop(destination,Qt::CopyAction|Qt::MoveAction,mime.get(),Qt::LeftButton,Qt::NoModifier);QCoreApplication::sendEvent(wheel,&drop);QVERIFY(drop.isAccepted());
        next=qvariant_cast<ap::Document>(changed.last()[0]);QCOMPARE(ap::findProfile(next,"global")->circle.positions[2].actionId,doc.actions[1].id);QCOMPARE(next.actions.size(),doc.actions.size());
        QCOMPARE(ap::findPage(next,page)->actionIds[1],doc.actions[1].id);
    }
    void positionDialogSavesRulesAndCancelPreservesDocument()
    {
        const auto doc=document();ap::CircleManager manager;manager.setDocument(doc);manager.show();QCoreApplication::processEvents();
        auto* wheel=manager.findChild<ap::CircleWindow*>("circleEditor");QSignalSpy changed(&manager,&ap::CircleManager::documentEdited);
        bool opened=false;
        QTimer::singleShot(0,[&]{
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dialog)return;opened=true;
            dialog->findChild<QComboBox*>("circleDirectAction")->setCurrentIndex(2);
            dialog->findChild<QLineEdit*>("circleDirectParameters")->setText("saved");dialog->findChild<QPushButton*>("circleAddRule")->click();
            auto* rules=dialog->findChild<QTableWidget*>("circleKeyRules");qobject_cast<QComboBox*>(rules->cellWidget(0,0))->setCurrentText("WheelDown");
            qobject_cast<QComboBox*>(rules->cellWidget(0,1))->setCurrentIndex(2);rules->item(0,2)->setText("rule");
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        QTest::mouseClick(wheel,Qt::LeftButton,Qt::NoModifier,wheel->positionCenter(0).toPoint());QVERIFY(opened);QCOMPARE(changed.size(),1);
        const auto next=qvariant_cast<ap::Document>(changed.last()[0]);const auto position=ap::findProfile(next,"global")->circle.positions[0];
        QCOMPARE(position.actionId,doc.actions[1].id);QCOMPARE(position.parameters,QString("saved"));QCOMPARE(position.rules.size(),1);QCOMPARE(position.rules[0].trigger,QString("WheelDown"));
        QTimer::singleShot(0,[]{if(auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget()))dialog->reject();});
        QTest::mouseClick(wheel,Qt::LeftButton,Qt::NoModifier,wheel->positionCenter(0).toPoint());QCOMPARE(changed.size(),1);
    }
    void positionQuickOperationEditorsValidateSaveReopenAndCancel()
    {
        const auto doc=document();
        ap::CircleManager manager;manager.setDocument(doc);manager.show();QCoreApplication::processEvents();
        auto* wheel=manager.findChild<ap::CircleWindow*>("circleEditor");QVERIFY(wheel);
        QSignalSpy changed(&manager,&ap::CircleManager::documentEdited);
        QTimer watchdog;watchdog.setInterval(3000);
        connect(&watchdog,&QTimer::timeout,[]{
            if(auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget()))dialog->reject();
        });
        watchdog.start();
        bool directRejected=false,ruleRejected=false,ruleCancelled=false;
        QTimer::singleShot(0,&manager,[&]{
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());QVERIFY(dialog);
            auto* editor=dialog->findChild<ap::QuickActionEditor*>("circleDirectOperation");QVERIFY(editor);
            auto* footer=dialog->findChild<QDialogButtonBox*>();QVERIFY(footer);
            editor->setAction({ap::QuickActionType::SendKeys,"^(broken",{}});
            footer->button(QDialogButtonBox::Ok)->click();
            directRejected=dialog->isVisible()&&!dialog->findChild<QLabel*>("circlePositionStatus")->text().isEmpty();
            QVERIFY(changed.isEmpty());
            editor->setAction({ap::QuickActionType::PasteHtml,"<b>{cliptext}</b>",{}});
            dialog->findChild<QPushButton*>("circleAddRule")->click();
            auto* rules=dialog->findChild<QTableWidget*>("circleKeyRules");QVERIFY(rules);
            qobject_cast<QComboBox*>(rules->cellWidget(0,0))->setCurrentText("WheelDown");
            auto* operation=qobject_cast<QPushButton*>(rules->cellWidget(0,3));QVERIFY(operation);
            QTimer::singleShot(0,&manager,[&]{
                auto* rule=qobject_cast<QDialog*>(QApplication::activeModalWidget());QVERIFY(rule);
                QCOMPARE(rule->objectName(),QString("circleRuleOperationDialog"));
                auto* content=rule->findChild<ap::QuickActionEditor*>();QVERIFY(content);
                auto* buttons=rule->findChild<QDialogButtonBox*>();QVERIFY(buttons);
                content->setAction({ap::QuickActionType::InputScript,"keydown:Ctrl",{}});
                buttons->button(QDialogButtonBox::Ok)->click();
                ruleRejected=rule->isVisible()&&!rule->findChild<QLabel*>("circleRuleOperationStatus")->text().isEmpty();
                content->setAction({ap::QuickActionType::InputText,QStringLiteral("规则内容"),{}});
                buttons->button(QDialogButtonBox::Ok)->click();
            });
            operation->click();
            QVERIFY(!rules->cellWidget(0,1)->isEnabled());
            QVERIFY(!(rules->item(0,2)->flags()&Qt::ItemIsEditable));
            const auto saved=operation->property("quickAction").value<ap::QuickAction>();
            QCOMPARE(saved.content,QStringLiteral("规则内容"));
            QTimer::singleShot(0,&manager,[&]{
                auto* rule=qobject_cast<QDialog*>(QApplication::activeModalWidget());QVERIFY(rule);
                rule->findChild<ap::QuickActionEditor*>()->setAction({ap::QuickActionType::None,{},{}});
                rule->reject();ruleCancelled=true;
            });
            operation->click();QVERIFY(operation->property("quickAction").value<ap::QuickAction>()==saved);
            QVERIFY(changed.isEmpty());footer->button(QDialogButtonBox::Ok)->click();
        });
        QTest::mouseClick(wheel,Qt::LeftButton,Qt::NoModifier,wheel->positionCenter(0).toPoint());
        QVERIFY(directRejected);QVERIFY(ruleRejected);QVERIFY(ruleCancelled);QCOMPARE(changed.size(),1);
        auto saved=qvariant_cast<ap::Document>(changed.last()[0]);
        auto position=ap::findProfile(saved,"global")->circle.positions[0];
        QVERIFY(position.actionId.isEmpty());QVERIFY(position.operation.has_value());
        QCOMPARE(position.operation->type,ap::QuickActionType::PasteHtml);QCOMPARE(position.operation->content,QString("<b>{cliptext}</b>"));
        QCOMPARE(position.rules.size(),1);QVERIFY(position.rules[0].operation.has_value());
        QCOMPARE(position.rules[0].trigger,QString("WheelDown"));QCOMPARE(position.rules[0].operation->content,QStringLiteral("规则内容"));
        QTemporaryDir directory;QVERIFY(directory.isValid());ap::ActionStore store(directory.filePath("quick.json"));QString error;
        QVERIFY2(store.save(saved,error),qPrintable(error));ap::Document restored;QVERIFY(store.load(restored,error));QVERIFY(restored==saved);
        manager.setDocument(restored);
        QTimer::singleShot(0,&manager,[&]{
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());QVERIFY(dialog);
            auto* editor=dialog->findChild<ap::QuickActionEditor*>("circleDirectOperation");QVERIFY(editor);
            QVERIFY(editor->action()==*position.operation);
            auto* rules=dialog->findChild<QTableWidget*>("circleKeyRules");
            QVERIFY(rules->cellWidget(0,3)->property("quickAction").value<ap::QuickAction>()==*position.rules[0].operation);
            editor->setAction({ap::QuickActionType::InputText,"discard",{}});dialog->reject();
        });
        QTest::mouseClick(wheel,Qt::LeftButton,Qt::NoModifier,wheel->positionCenter(0).toPoint());QCOMPARE(changed.size(),1);
        QTimer::singleShot(0,&manager,[&]{
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());QVERIFY(dialog);
            auto* rules=dialog->findChild<QTableWidget*>("circleKeyRules");
            QTimer::singleShot(0,&manager,[&]{
                auto* rule=qobject_cast<QDialog*>(QApplication::activeModalWidget());QVERIFY(rule);
                rule->findChild<ap::QuickActionEditor*>()->setAction({ap::QuickActionType::Action,doc.actions[1].id,"legacy"});
                rule->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
            });
            qobject_cast<QPushButton*>(rules->cellWidget(0,3))->click();
            QVERIFY(rules->cellWidget(0,1)->isEnabled());QVERIFY(rules->item(0,2)->flags()&Qt::ItemIsEditable);
            QVERIFY(!rules->cellWidget(0,3)->property("quickAction").isValid());
            dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        QTest::mouseClick(wheel,Qt::LeftButton,Qt::NoModifier,wheel->positionCenter(0).toPoint());QCOMPARE(changed.size(),2);
        saved=qvariant_cast<ap::Document>(changed.last()[0]);position=ap::findProfile(saved,"global")->circle.positions[0];
        QVERIFY(!position.rules[0].operation.has_value());QCOMPARE(position.rules[0].actionId,doc.actions[1].id);
        QCOMPARE(position.rules[0].parameters,QString("legacy"));
    }
    void releaseRunsSavedActionThroughNormalRunner()
    {
        auto doc=document();auto& action=doc.actions[0];
        action.steps={{ap::StepType::CopyText,"{quicker_in_param}",{},{}},{ap::StepType::Return,"{quicker_in_param}",{},{}}};
        ap::findProfile(doc,"global")->circle.positions[0].parameters="wheel parameter";
        QTemporaryDir folder;QString error;ap::ActionStore store(folder.filePath("actions.json"));QVERIFY(store.save(doc,error));QVERIFY(store.load(doc,error));
        ap::CircleWindow wheel;wheel.setDocument(doc);ap::ActionRunner runner;QSignalSpy finished(&runner,&ap::ActionRunner::finished);bool started=false;
        connect(&wheel,&ap::CircleWindow::runRequested,&runner,[&](const QString& id,const QString& parameters,bool debug){runner.setDebugMode(debug,false);started=runner.start(*ap::findAction(doc,id),0,parameters);});
        QVERIFY(wheel.presentAt({400,400},"generic"));select(wheel,0);wheel.release();QVERIFY(started);QTRY_COMPARE(finished.size(),1);
        QVERIFY(finished[0][0].toBool());QCOMPARE(runner.returnValue(),QString("wheel parameter"));QCOMPARE(QApplication::clipboard()->text(),QString("wheel parameter"));
        const auto artifact=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../artifacts/circle-persisted-"+QGuiApplication::platformName()+".json");
        ap::ActionStore artifactStore(artifact);
        QVERIFY2(artifactStore.save(doc,error),qPrintable(error));
    }
    void hookRequiresImmediateMovementAndPreservesInjectedInput()
    {
        ap::PanelTrigger trigger;trigger.circleSettings_.mouseButton="x2";trigger.circleSettings_.timeoutMs=0;
        trigger.setCircleEligibility([](quintptr,const QString&){return true;});QSignalSpy started(&trigger,&ap::PanelTrigger::circleStarted);QSignalSpy released(&trigger,&ap::PanelTrigger::circleReleased);
        MSLLHOOKSTRUCT mouse{};mouse.mouseData=XBUTTON2<<16;mouse.pt={100,100};
        QCOMPARE(ap::PanelTrigger::mouseProc(HC_ACTION,WM_XBUTTONDOWN,reinterpret_cast<LPARAM>(&mouse)),LRESULT(1));
        QVERIFY(trigger.circleCandidate_);mouse.pt={108,100};ap::PanelTrigger::mouseProc(HC_ACTION,WM_MOUSEMOVE,reinterpret_cast<LPARAM>(&mouse));
        QCoreApplication::processEvents();QCOMPARE(started.size(),1);QVERIFY(trigger.circleActive_);
        mouse.flags=LLMHF_INJECTED;ap::PanelTrigger::mouseProc(HC_ACTION,WM_XBUTTONUP,reinterpret_cast<LPARAM>(&mouse));QVERIFY(trigger.circleCaptured_);
        mouse.flags=0;QCOMPARE(ap::PanelTrigger::mouseProc(HC_ACTION,WM_XBUTTONUP,reinterpret_cast<LPARAM>(&mouse)),LRESULT(1));QCoreApplication::processEvents();QCOMPARE(released.size(),1);QVERIFY(!trigger.circleActive_);
        mouse.pt={100,100};ap::PanelTrigger::mouseProc(HC_ACTION,WM_XBUTTONDOWN,reinterpret_cast<LPARAM>(&mouse));trigger.circleTime_=GetTickCount64()-trigger.settings_.triggerHoldMs-50;
        mouse.pt={150,100};ap::PanelTrigger::mouseProc(HC_ACTION,WM_MOUSEMOVE,reinterpret_cast<LPARAM>(&mouse));QCoreApplication::processEvents();QCOMPARE(started.size(),1);
        trigger.finishCircle();QVERIFY(!trigger.circleCandidate_);trigger.circleCaptured_=false;
    }
    void hookConsumesKeyboardPairsAndCancelsWhenPaused()
    {
        ap::PanelTrigger trigger;trigger.circleActive_=true;QSignalSpy input(&trigger,&ap::PanelTrigger::circleInput);QSignalSpy cancelled(&trigger,&ap::PanelTrigger::circleCancelled);
        KBDLLHOOKSTRUCT key{};key.vkCode=VK_F1;
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION,WM_KEYDOWN,reinterpret_cast<LPARAM>(&key)),LRESULT(1));
        QCoreApplication::processEvents();QCOMPARE(input.size(),1);QVERIFY(input[0][0].toString().endsWith("F1"));
        trigger.setPaused(true);QCOMPARE(cancelled.size(),1);QVERIFY(!trigger.circleActive_);
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION,WM_KEYUP,reinterpret_cast<LPARAM>(&key)),LRESULT(1));QVERIFY(trigger.consumedKeys_.isEmpty());
        trigger.setPaused(false);trigger.circleActive_=true;key.vkCode=VK_ESCAPE;
        ap::PanelTrigger::keyboardProc(HC_ACTION,WM_KEYDOWN,reinterpret_cast<LPARAM>(&key));QCoreApplication::processEvents();QCOMPARE(input.last()[0].toString(),QString("ESCAPE"));
        trigger.finishCircle();ap::PanelTrigger::keyboardProc(HC_ACTION,WM_KEYUP,reinterpret_cast<LPARAM>(&key));
    }
    void hookRetainsCapturedButtonAfterConfigurationChanges()
    {
        ap::PanelTrigger trigger;
        trigger.circleSettings_.mouseButton="x2";
        MSLLHOOKSTRUCT mouse{};
        mouse.mouseData=XBUTTON2<<16;
        mouse.pt={100,100};
        QCOMPARE(ap::PanelTrigger::mouseProc(HC_ACTION,WM_XBUTTONDOWN,reinterpret_cast<LPARAM>(&mouse)),LRESULT(1));
        QCOMPARE(trigger.capturedCircleButton_,QString("x2"));
        ap::PanelSettings panel;
        panel.middleButton=false;
        panel.ctrlTap=false;
        ap::CircleSettings disabled;
        QString error;
        QVERIFY2(trigger.apply(panel,disabled,error),qPrintable(error));
        QVERIFY(trigger.mouse_);
        QVERIFY(!trigger.circleCandidate_);
        mouse.mouseData=XBUTTON1<<16;
        ap::PanelTrigger::mouseProc(HC_ACTION,WM_XBUTTONUP,reinterpret_cast<LPARAM>(&mouse));
        QVERIFY(trigger.circleCaptured_);
        mouse.mouseData=XBUTTON2<<16;
        QCOMPARE(ap::PanelTrigger::mouseProc(HC_ACTION,WM_XBUTTONUP,reinterpret_cast<LPARAM>(&mouse)),LRESULT(1));
        QVERIFY(!trigger.circleCaptured_);
        QVERIFY(trigger.capturedCircleButton_.isEmpty());
        QVERIFY(trigger.apply(panel,disabled,error));
        QVERIFY(!trigger.mouse_);
    }
    void hookDiscardsCancelledQueuedEventsAndKeepsLaterGestures()
    {
        ap::PanelTrigger trigger;
        trigger.circleSettings_.mouseButton="x2";
        QSignalSpy started(&trigger,&ap::PanelTrigger::circleStarted);
        QSignalSpy input(&trigger,&ap::PanelTrigger::circleInput);
        QSignalSpy moved(&trigger,&ap::PanelTrigger::circleMoved);
        QSignalSpy released(&trigger,&ap::PanelTrigger::circleReleased);
        MSLLHOOKSTRUCT mouse{};
        mouse.mouseData=XBUTTON2<<16;
        const auto begin=[&]{
            mouse.pt={100,100};
            ap::PanelTrigger::mouseProc(HC_ACTION,WM_XBUTTONDOWN,reinterpret_cast<LPARAM>(&mouse));
            mouse.pt={108,100};
            ap::PanelTrigger::mouseProc(HC_ACTION,WM_MOUSEMOVE,reinterpret_cast<LPARAM>(&mouse));
        };
        const auto end=[&]{
            ap::PanelTrigger::mouseProc(HC_ACTION,WM_XBUTTONUP,reinterpret_cast<LPARAM>(&mouse));
        };
        begin();
        ap::PanelTrigger::mouseProc(HC_ACTION,WM_MOUSEMOVE,reinterpret_cast<LPARAM>(&mouse));
        KBDLLHOOKSTRUCT key{};
        key.vkCode=VK_F1;
        ap::PanelTrigger::keyboardProc(HC_ACTION,WM_KEYDOWN,reinterpret_cast<LPARAM>(&key));
        end();
        trigger.setPaused(true);
        QCoreApplication::processEvents();
        QVERIFY(started.isEmpty());QVERIFY(input.isEmpty());QVERIFY(moved.isEmpty());QVERIFY(released.isEmpty());
        ap::PanelTrigger::keyboardProc(HC_ACTION,WM_KEYUP,reinterpret_cast<LPARAM>(&key));
        trigger.setPaused(false);
        connect(&trigger,&ap::PanelTrigger::circleReleased,&trigger,&ap::PanelTrigger::finishCircle);
        begin();end();
        begin();
        ap::PanelTrigger::mouseProc(HC_ACTION,WM_MOUSEMOVE,reinterpret_cast<LPARAM>(&mouse));
        end();
        QCoreApplication::processEvents();
        QCOMPARE(started.size(),2);QCOMPARE(released.size(),2);QCOMPARE(moved.size(),1);
        QVERIFY(!trigger.circleActive_);
        begin();
        trigger.finishCircle();
        end();
        QCoreApplication::processEvents();
        QCOMPARE(started.size(),2);QCOMPARE(released.size(),2);
        ap::CircleWindow wheel;
        wheel.setDocument(document());
        connect(&trigger,&ap::PanelTrigger::circleStarted,&wheel,[&](const QPoint& point){wheel.presentAt(point,"generic");});
        connect(&trigger,&ap::PanelTrigger::circleCancelled,&wheel,&ap::CircleWindow::cancel);
        connect(&wheel,&ap::CircleWindow::dismissed,&trigger,&ap::PanelTrigger::finishCircle);
        begin();
        QCoreApplication::processEvents();
        QVERIFY(wheel.isVisible());
        end();
        trigger.setPaused(true);
        QVERIFY(!wheel.isVisible());
        QCoreApplication::processEvents();
        QCOMPARE(released.size(),2);
    }
    void hookMatchesSideButtonReleasesAndCancelledKeyRepeats()
    {
        ap::PanelTrigger trigger;
        trigger.circleActive_=true;
        MSLLHOOKSTRUCT mouse{};
        mouse.mouseData=XBUTTON1<<16;
        QCOMPARE(ap::PanelTrigger::mouseProc(HC_ACTION,WM_XBUTTONDOWN,reinterpret_cast<LPARAM>(&mouse)),LRESULT(1));
        QCOMPARE(trigger.consumedMouseUps_.size(),1);
        trigger.finishCircle();
        mouse.mouseData=XBUTTON2<<16;
        ap::PanelTrigger::mouseProc(HC_ACTION,WM_XBUTTONUP,reinterpret_cast<LPARAM>(&mouse));
        QCOMPARE(trigger.consumedMouseUps_.size(),1);
        mouse.mouseData=XBUTTON1<<16;
        QCOMPARE(ap::PanelTrigger::mouseProc(HC_ACTION,WM_XBUTTONUP,reinterpret_cast<LPARAM>(&mouse)),LRESULT(1));
        QVERIFY(trigger.consumedMouseUps_.isEmpty());
        trigger.circleActive_=true;
        KBDLLHOOKSTRUCT key{};
        key.vkCode=VK_F1;
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION,WM_KEYDOWN,reinterpret_cast<LPARAM>(&key)),LRESULT(1));
        trigger.setPaused(true);
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION,WM_KEYDOWN,reinterpret_cast<LPARAM>(&key)),LRESULT(1));
        QCOMPARE(ap::PanelTrigger::keyboardProc(HC_ACTION,WM_KEYUP,reinterpret_cast<LPARAM>(&key)),LRESULT(1));
        QVERIFY(trigger.consumedKeys_.isEmpty());
    }

    void advancedLongPressStartsGesture()
    {
        ap::PanelTrigger trigger;
        ap::GestureSettings settings;
        settings.mouseButton = QStringLiteral("none");
        settings.advancedRules.append({QStringLiteral("long"), QStringLiteral("generic"), QStringLiteral("x1"), QStringLiteral("Ctrl"), true, 100, true});
        ap::PanelSettings panel;
        ap::CircleSettings circle;
        QString error;
        QVERIFY(trigger.apply(panel, circle, settings, error));
        trigger.setGestureEligibility([](quintptr, const QString&) { return true; });
        trigger.setGestureProfileResolver([](quintptr, const QString&) { return QStringLiteral("generic"); });
        QSignalSpy started(&trigger, &ap::PanelTrigger::gestureStartedForProfile);
        MSLLHOOKSTRUCT mouse{};
        mouse.mouseData = XBUTTON1 << 16;
        mouse.pt = {100, 100};
        QCOMPARE(ap::PanelTrigger::mouseProc(HC_ACTION, WM_XBUTTONDOWN, reinterpret_cast<LPARAM>(&mouse)), LRESULT(1));
        QTest::qWait(150);
        QCoreApplication::processEvents();
        QCOMPARE(started.size(), 1);
        QCOMPARE(started.last()[3].toString(), QStringLiteral("generic"));
        mouse.pt = {120, 100};
        ap::PanelTrigger::mouseProc(HC_ACTION, WM_MOUSEMOVE, reinterpret_cast<LPARAM>(&mouse));
        ap::PanelTrigger::mouseProc(HC_ACTION, WM_XBUTTONUP, reinterpret_cast<LPARAM>(&mouse));
        trigger.finishGesture();
    }
};
QTEST_MAIN(CircleTests)
#include "circle_tests.moc"
