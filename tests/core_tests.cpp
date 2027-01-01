#include "actionrunner.h"
#include "actionstore.h"
#include "hotkey.h"
#include "model.h"
#include "pageoperations.h"
#include "platform.h"
#include "externalcommand.h"
#include "debuglocation.h"
#include "actiondata.h"
#include "actionadornment.h"
#include "variablestate.h"
#include "quickcapture.h"
#include "pinyinsearch.h"
#include "automationtriggers.h"
#include "maintenance.h"
#include "ecosystem.h"
#include "clipboardhistory.h"
#include "credentialvault.h"
#include "floatingwindow.h"
#include "supersearch.h"
#include "uiamodules.h"
#include "uipicker.h"
#include "selectionassist.h"
#include <QImage>
#include <QMimeData>
#include <QTcpServer>
#include <QTcpSocket>

#include <QApplication>
#include <QClipboard>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QLockFile>
#include <QDir>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <windows.h>
#include <limits>

class CoreTests : public QObject {
    Q_OBJECT
private slots:
    void pageCopyCreatesIndependentActionsAndPreservesSelectedPositions()
    {
        auto doc=ap::starterDocument();
        const auto sourceId=ap::findProfile(doc,"generic")->pageIds.first();
        auto* page=ap::findPage(doc,sourceId);page->hostName="work-pc";
        const auto firstId=doc.actions[0].id;const auto secondId=doc.actions[1].id;
        page->actionIds.fill({});page->actionIds[0]=firstId;page->actionIds[5]=secondId;page->actionIds[15]=firstId;
        doc.actions[0].hotkey="Ctrl+Shift+F11";
        doc.actions[0].variables={{"saved",ap::VariableType::Text,"initial",{},false,false,true}};
        doc.profiles.append({"copy-target","Copy target",{}, {sourceId},false});
        const auto original=doc;QString created,error;
        QVERIFY2(ap::copyActionPage(doc,sourceId,"copy-target","  Copied tools  "," home-pc ",{15,0,15},created,error),qPrintable(error));
        const auto* copy=ap::findPage(doc,created);QVERIFY(copy);QVERIFY(created!=sourceId);
        QCOMPARE(copy->title,QString("Copied tools"));QCOMPARE(copy->hostName,QString("home-pc"));
        QCOMPARE(doc.actions.size(),original.actions.size()+1);
        QCOMPARE(copy->actionIds[0],copy->actionIds[15]);QVERIFY(copy->actionIds[0]!=firstId);
        for(int i=1;i<15;++i)QVERIFY(copy->actionIds[i].isEmpty());
        auto expected=original.actions[0];expected.id=copy->actionIds[0];expected.hotkey.clear();expected.additionalHotkeys.clear();
        QCOMPARE(*ap::findAction(doc,copy->actionIds[0]),expected);
        QCOMPARE(*ap::findPage(doc,sourceId),*ap::findPage(original,sourceId));
        QCOMPARE(ap::findProfile(doc,"copy-target")->pageIds,QStringList({created,sourceId}));
        ap::Document restored;QVERIFY2(ap::deserialize(ap::serialize(doc),restored,error),qPrintable(error));
        QCOMPARE(ap::serialize(restored),ap::serialize(doc));
        QTemporaryDir directory;ap::VariableStateStore state(directory.path());
        QVERIFY(state.write(firstId,false,"saved","source value",error));
        QString value;bool found=true;QVERIFY(state.read(expected.id,false,"saved",value,found,error));QVERIFY(!found);
        for(auto& action:doc.actions)if(action.id==expected.id)action.steps[0].value="copy only";
        QCOMPARE(*ap::findAction(doc,firstId),original.actions[0]);
        QVERIFY(state.read(firstId,false,"saved",value,found,error));QVERIFY(found);QCOMPARE(value,QString("source value"));
    }
    void pageCopyRejectsInvalidInputsAtomically_data()
    {
        QTest::addColumn<QString>("mode");
        for(const auto* mode:{"missingPage","missingProfile","blankTitle","negativeSlot","largeSlot","hiddenGlobalSlot",
                             "missingAction","pageLimit","actionLimit","longHost","largeConfig"})QTest::newRow(mode)<<QString(mode);
    }
    void pageCopyRejectsInvalidInputsAtomically()
    {
        QFETCH(QString,mode);auto doc=ap::starterDocument();
        auto sourceId=ap::findProfile(doc,"global")->pageIds.first();QString targetId="generic",title="Copy",host;
        ap::findPage(doc,sourceId)->actionIds[0]=doc.actions[0].id;QVector<int> positions{0};
        if(mode=="missingPage")sourceId="missing";
        if(mode=="missingProfile")targetId="missing";
        if(mode=="blankTitle")title="  ";
        if(mode=="negativeSlot")positions={-1};
        if(mode=="largeSlot")positions={16};
        if(mode=="hiddenGlobalSlot"){targetId="global";positions={12};}
        if(mode=="missingAction")ap::findPage(doc,sourceId)->actionIds[0]="missing";
        if(mode=="pageLimit")while(doc.pages.size()<1000)doc.pages.append({ap::newId(),"Extra"});
        if(mode=="actionLimit")while(doc.actions.size()<1000){auto action=doc.actions[0];action.id=ap::newId();doc.actions.append(action);}
        if(mode=="longHost")host=QString(256,'a');
        if(mode=="largeConfig")doc.actions[0].description=QString(8*1024*1024,'a');
        const auto before=ap::serialize(doc);QString created="old",error;
        QVERIFY(!ap::copyActionPage(doc,sourceId,targetId,title,host,positions,created,error));
        QVERIFY(created.isEmpty());QVERIFY(!error.isEmpty());QCOMPARE(ap::serialize(doc),before);
    }
    void pageCopyAllowsEmptyPageAndKeepsGlobalFallback()
    {
        auto doc=ap::starterDocument();const auto sourceId=ap::findProfile(doc,"global")->pageIds.first();QString created,error;
        QVERIFY(ap::copyActionPage(doc,sourceId,"global","Empty","other-pc",{},created,error));
        QCOMPARE(ap::findProfile(doc,"global")->pageIds,QStringList({sourceId,created}));
        QCOMPARE(ap::findPage(doc,created)->actionIds,QVector<QString>(ap::PageSlots));
        QVERIFY(ap::findPage(doc,sourceId)->hostName.isEmpty());
        ap::Document restored;QVERIFY2(ap::deserialize(ap::serialize(doc),restored,error),qPrintable(error));
        QCOMPARE(ap::findPage(restored,sourceId)->hostName,QString());
    }
    void pageActionMovePreservesIdentityAndMovesOnlySelectedSlots()
    {
        auto doc=ap::starterDocument();const auto sourceId=ap::findProfile(doc,"generic")->pageIds.first();
        ap::Page target{ap::newId(),QStringLiteral("目标")};doc.pages.append(target);
        auto* source=ap::findPage(doc,sourceId);source->actionIds[1]=doc.actions[0].id;source->actionIds[4]=doc.actions[1].id;
        doc.actions[0].hotkey="Ctrl+Shift+F11";const auto original=doc.actions[0];QString error;
        QVERIFY2(ap::movePageActions(doc,sourceId,target.id,{4,1,1},error),qPrintable(error));
        QCOMPARE(ap::findPage(doc,sourceId)->actionIds[1],QString());QCOMPARE(ap::findPage(doc,sourceId)->actionIds[4],QString());
        QCOMPARE(ap::findPage(doc,target.id)->actionIds[1],original.id);QCOMPARE(ap::findPage(doc,target.id)->actionIds[4],doc.actions[1].id);
        QCOMPARE(*ap::findAction(doc,original.id),original);
        ap::Document restored;QVERIFY2(ap::deserialize(ap::serialize(doc),restored,error),qPrintable(error));QCOMPARE(restored,doc);
    }
    void pageActionMoveRejectsInvalidInputsAtomically_data()
    {
        QTest::addColumn<QString>("mode");
        for(const auto* mode:{"missingSource","missingTarget","samePage","invalidSlot","hiddenGlobalSlot","occupiedTarget","missingAction"})QTest::newRow(mode)<<QString(mode);
    }
    void pageActionMoveRejectsInvalidInputsAtomically()
    {
        QFETCH(QString,mode);auto doc=ap::starterDocument();const auto sourceId=ap::findProfile(doc,"generic")->pageIds.first();
        ap::Page target{ap::newId(),QStringLiteral("目标")};doc.pages.append(target);QVector<int> selectedSlots{0};
        if(mode=="missingSource"){}else ap::findPage(doc,sourceId)->actionIds[0]=doc.actions[0].id;
        auto sourcePage=sourceId;auto destinationPage=target.id;
        if(mode=="missingSource")sourcePage="missing";
        if(mode=="missingTarget")destinationPage="missing";
        if(mode=="samePage")destinationPage=sourcePage;
        if(mode=="invalidSlot")selectedSlots=QVector<int>{-1};
        if(mode=="hiddenGlobalSlot"){sourcePage=ap::findProfile(doc,"global")->pageIds.first();destinationPage=target.id;ap::findPage(doc,sourcePage)->actionIds[12]=doc.actions[0].id;selectedSlots=QVector<int>{12};}
        if(mode=="occupiedTarget"){ap::findPage(doc,destinationPage)->actionIds[0]=doc.actions[1].id;}
        if(mode=="missingAction")ap::findPage(doc,sourceId)->actionIds[0]="missing";
        const auto before=ap::serialize(doc);QString error;
        QVERIFY(!ap::movePageActions(doc,sourcePage,destinationPage,selectedSlots,error));QVERIFY(!error.isEmpty());QCOMPARE(ap::serialize(doc),before);
    }
    void selectionAssistClassifiesContentAndActions()
    {
        QCOMPARE(ap::classifySelectionContent(QStringLiteral("https://example.com/a?q=1")), ap::SelectionContentKind::Url);
        QCOMPARE(ap::classifySelectionContent(QStringLiteral("person@example.com")), ap::SelectionContentKind::Email);
        QCOMPARE(ap::classifySelectionContent(QStringLiteral("C:/Work/report.txt")), ap::SelectionContentKind::FilePath);
        QCOMPARE(ap::classifySelectionContent(QStringLiteral("普通文本")), ap::SelectionContentKind::Text);
        QCOMPARE(ap::selectionContentKindKey(ap::SelectionContentKind::Url), QStringLiteral("url"));
        QCOMPARE(ap::selectionAssistActionIds(ap::SelectionContentKind::Email),
                 QStringList({QStringLiteral("selCopy"), QStringLiteral("selEmail"), QStringLiteral("selSearch"), QStringLiteral("selPanel")}));
        QVERIFY(!ap::selectionAssistActionIds(ap::SelectionContentKind::Text).contains(QStringLiteral("selOpen")));
        QVERIFY(ap::selectionAssistActionIds(ap::SelectionContentKind::FilePath).contains(QStringLiteral("selReveal")));

        ap::platform::SelectionCaptureResult rich;
        rich.text = QStringLiteral("formatted text");
        rich.html = QStringLiteral("<b>formatted text</b>");
        QCOMPARE(ap::classifySelectionContent(rich), ap::SelectionContentKind::RichText);
        QVERIFY(ap::selectionAssistActionIds(ap::SelectionContentKind::RichText).contains(QStringLiteral("selCopyRich")));
        ap::platform::SelectionCaptureResult files;
        files.urls = {QUrl::fromLocalFile(QStringLiteral("C:/Work/a.txt")), QUrl::fromLocalFile(QStringLiteral("C:/Work/b.txt"))};
        QCOMPARE(ap::classifySelectionContent(files), ap::SelectionContentKind::FileList);
        QVERIFY(ap::selectionAssistActionIds(ap::SelectionContentKind::FileList).contains(QStringLiteral("selOpenFiles")));
        ap::platform::SelectionCaptureResult image;
        image.image = QImage(4, 3, QImage::Format_ARGB32);
        QCOMPARE(ap::classifySelectionContent(image), ap::SelectionContentKind::Image);
        QCOMPARE(ap::selectionContentKindKey(ap::SelectionContentKind::Image), QStringLiteral("image"));
        image.urls = files.urls;
        QCOMPARE(ap::classifySelectionContent(image), ap::SelectionContentKind::FileList);
        ap::platform::SelectionCaptureResult link;
        link.urls = {QUrl(QStringLiteral("https://example.com/a?q=1"))};
        QCOMPARE(ap::classifySelectionContent(link), ap::SelectionContentKind::Url);
        rich.text.clear();
        QCOMPARE(ap::classifySelectionContent(rich), ap::SelectionContentKind::RichText);
        QCOMPARE(ap::selectionContentText(rich), QStringLiteral("formatted text"));
        QCOMPARE(ap::selectionContentText(link), QStringLiteral("https://example.com/a?q=1"));
        QCOMPARE(ap::selectionContentText(files), QStringLiteral("C:/Work/a.txt\nC:/Work/b.txt"));
        image.urls.clear();
        QCOMPARE(ap::selectionContentText(image), QString());
    }

    void quickCaptureSettingsRoundTripAndValidation()
    {
        auto document=ap::starterDocument();
        document.panel.quickCaptureEnabled=true;
        document.panel.quickCaptureTrigger="Ctrl+Alt+Shift+F23";
        document.panel.quickCaptureAutoCopy=false;
        document.panel.quickCaptureAutoSave=true;
        document.panel.quickCapturePinImage=true;
        document.panel.quickCaptureAutoShowMenu=false;
        document.panel.quickCaptureAutoRunAction=true;
        document.panel.quickCaptureActionId=document.actions.first().id;
        document.panel.quickCaptureAdornKey="capturePath";
        ap::Document restored;QString error;
        QVERIFY2(ap::deserialize(ap::serialize(document),restored,error),qPrintable(error));
        QCOMPARE(restored.panel,document.panel);
        auto invalid=ap::serialize(document);auto panel=invalid.value("panel").toObject();panel["quickCaptureTrigger"]="bad";invalid["panel"]=panel;
        QVERIFY(!ap::deserialize(invalid,restored,error));QVERIFY(!error.isEmpty());
        invalid=ap::serialize(document);panel=invalid.value("panel").toObject();panel["quickCaptureActionId"]="missing";invalid["panel"]=panel;
        QVERIFY(!ap::deserialize(invalid,restored,error));QVERIFY(!error.isEmpty());
    }
    void stateCacheDefersUntilTwoSecondsAfterLastWriteAndReadsPendingValues()
    {
        QTemporaryDir folder;ap::VariableStateStore disk(folder.path()),cache(folder.path(),ap::VariableStateStore::WriteMode::Deferred);QString error,value;bool found=false;
        QVERIFY(disk.write("A",false,"keep","old",error));QVERIFY(disk.write("A",false,"remove","old",error));
        QVERIFY(cache.write("A",false,"n","1",error));QVERIFY(cache.read("A",false,"n",value,found,error));QVERIFY(found);QCOMPARE(value,QString("1"));
        QVERIFY(disk.read("A",false,"n",value,found,error));QVERIFY(!found);
        QTest::qWait(1100);QVERIFY(cache.write("A",false,"n","2",error));QVERIFY(cache.write("A",false,"remove","*NULL*",error));
        QVERIFY(cache.write("A",true,"shared","global",error));QElapsedTimer lastWrite;lastWrite.start();
        QVERIFY(cache.read("B",true,"shared",value,found,error));QCOMPARE(value,QString("global"));
        QVERIFY(cache.read("A",false,"remove",value,found,error));QVERIFY(!found);
        QVERIFY(disk.write("A",false,"external","preserve",error));QVERIFY(cache.read("A",false,"external",value,found,error));QVERIFY(!found);
        QTest::qWait(1150);QVERIFY(disk.read("A",false,"n",value,found,error));QVERIFY(!found);QVERIFY(!QFile::exists(disk.globalFilePath()));
        QTRY_VERIFY_WITH_TIMEOUT(!cache.hasPendingWrites(),1800);QVERIFY(lastWrite.elapsed()>=2000);
        QVERIFY(disk.read("A",false,"n",value,found,error));QCOMPARE(value,QString("2"));QVERIFY(disk.read("A",false,"remove",value,found,error));QVERIFY(!found);
        QVERIFY(cache.read("A",false,"external",value,found,error));QCOMPARE(value,QString("preserve"));QVERIFY(disk.read("A",false,"keep",value,found,error));QCOMPARE(value,QString("old"));
        QVERIFY(disk.read("A",true,"shared",value,found,error));QCOMPARE(value,QString("global"));
    }
    void stateCacheRetainsDirtyValuesOnLockFailureAndAutomaticallyRetries()
    {
        QTemporaryDir folder;ap::VariableStateStore disk(folder.path()),cache(folder.path(),ap::VariableStateStore::WriteMode::Deferred);QString error,value;bool found=false;
        QVERIFY(cache.write("A",false,"key","pending",error));QSignalSpy failed(&cache,&ap::VariableStateStore::flushFailed);
        QLockFile lock(disk.filePath("A")+".lock");QVERIFY(lock.tryLock());QTRY_COMPARE_WITH_TIMEOUT(failed.size(),1,4000);
        QVERIFY(cache.hasPendingWrites());QVERIFY(!QFile::exists(disk.filePath("A")));QVERIFY(cache.read("A",false,"key",value,found,error));QCOMPARE(value,QString("pending"));
        lock.unlock();QTRY_VERIFY_WITH_TIMEOUT(!cache.hasPendingWrites(),3000);QVERIFY(disk.read("A",false,"key",value,found,error));QCOMPARE(value,QString("pending"));
        QVERIFY(cache.write("A",false,"key","later",error));QFile file(disk.filePath("A"));QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write("{broken");file.close();
        QVERIFY(!cache.flush(error));QVERIFY(cache.hasPendingWrites());QVERIFY(cache.read("A",false,"key",value,found,error));QCOMPARE(value,QString("later"));
        QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),QByteArray("{broken"));file.close();
        QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write("{\"external\":\"keep\"}");file.close();QVERIFY(cache.flush(error));
        QVERIFY(disk.read("A",false,"external",value,found,error));QCOMPARE(value,QString("keep"));QVERIFY(disk.read("A",false,"key",value,found,error));QCOMPARE(value,QString("later"));
    }
    void stateCacheFlushesOnDestructionRejectsOverflowAndEvictsOnlyCleanEntries()
    {
        QTemporaryDir folder;ap::VariableStateStore disk(folder.path());QString error,value;bool found=false;
        {ap::VariableStateStore cache(folder.path(),ap::VariableStateStore::WriteMode::Deferred);
            for(int i=0;i<128;++i)QVERIFY(cache.write(QString::number(i),false,"key",QString::number(i),error));
            QVERIFY(!cache.write("overflow",false,"key","refused",error));QVERIFY(!error.isEmpty());
            QVERIFY(cache.read("0",false,"key",value,found,error));QCOMPARE(value,QString("0"));
            QVERIFY(cache.flushAction("0",error));QVERIFY(cache.write("overflow",false,"key","accepted",error));
            QVERIFY(!cache.write("1",false,"large",QString(8*1024*1024,'x'),error));
            QVERIFY(cache.read("1",false,"key",value,found,error));QCOMPARE(value,QString("1"));
        }
        for(int i=0;i<128;++i){QVERIFY(disk.read(QString::number(i),false,"key",value,found,error));QVERIFY(found);QCOMPARE(value,QString::number(i));}
        QVERIFY(disk.read("overflow",false,"key",value,found,error));QCOMPARE(value,QString("accepted"));
        QVERIFY(disk.read("1",false,"large",value,found,error));QVERIFY(!found);
    }
    void actionDataClearPreservesOtherActionsGlobalAndUnknownAdornments()
    {
        QTemporaryDir folder;ap::ActionDataStore data(folder.path());ap::VariableStateStore states(folder.path());ap::AdornmentStore badges(folder.path());QString error;
        const auto a=QStringLiteral("../action-A");QVERIFY(states.write(a,false,"$var:n","12",error));QVERIFY(states.write(a,false,"manual","value",error));
        QVERIFY(states.write("B",false,"key","B",error));QVERIFY(states.write(a,true,"shared","global",error));ap::ActionAdornment badge;
        QVERIFY(badges.setText(a,"12","","",badge,error));QVERIFY(badges.setText("B","B","","",badge,error));
        QFile adorn(badges.filePath());QVERIFY(adorn.open(QIODevice::ReadOnly));auto json=QJsonDocument::fromJson(adorn.readAll()).object();adorn.close();
        auto other=json.value("B").toObject();other.insert("future",QJsonObject{{"keep",42}});json.insert("B",other);
        QVERIFY(adorn.open(QIODevice::WriteOnly|QIODevice::Truncate));adorn.write(QJsonDocument(json).toJson());adorn.close();
        QFile otherState(states.filePath("B")),global(states.globalFilePath());QVERIFY(otherState.open(QIODevice::ReadOnly));const auto otherBytes=otherState.readAll();otherState.close();
        QVERIFY(global.open(QIODevice::ReadOnly));const auto globalBytes=global.readAll();global.close();
        QCOMPARE(QFileInfo(data.statePath(a)).absolutePath(),folder.path());QVERIFY2(data.clear(a,error),qPrintable(error));QVERIFY(!QFile::exists(states.filePath(a)));
        QVERIFY(adorn.open(QIODevice::ReadOnly));const auto result=QJsonDocument::fromJson(adorn.readAll()).object();adorn.close();QVERIFY(!result.contains(a));QCOMPARE(result.value("B").toObject(),other);
        QVERIFY(otherState.open(QIODevice::ReadOnly));QCOMPARE(otherState.readAll(),otherBytes);QVERIFY(global.open(QIODevice::ReadOnly));QCOMPARE(global.readAll(),globalBytes);
        QVERIFY(data.clear(a,error));QVERIFY(data.clear("missing",error));QVERIFY(QDir(folder.path()).entryList({"*.clearing-*"},QDir::Files).isEmpty());
        QTemporaryDir empty;ap::ActionDataStore missing(empty.path());QVERIFY(missing.clear("none",error));QVERIFY(!QFile::exists(ap::AdornmentStore(empty.path()).filePath()));
        QVERIFY(!ap::ActionDataStore({}).clear(a,error));QVERIFY(!data.clear({},error));
    }
    void actionDataClearKeepsFilesWhenLockedCorruptOrStateRenameFails()
    {
        QTemporaryDir folder;ap::ActionDataStore data(folder.path());ap::VariableStateStore states(folder.path());ap::AdornmentStore badges(folder.path());QString error;ap::ActionAdornment badge;
        QVERIFY(states.write("A",false,"key","value",error));QVERIFY(badges.setText("A","12","","",badge,error));
        const auto bytes=[](const QString& path){QFile file(path);if(!file.open(QIODevice::ReadOnly))return QByteArray();return file.readAll();};
        const auto state=bytes(states.filePath("A")),adorn=bytes(badges.filePath());
        for(const auto& path:{states.filePath("A"),badges.filePath()}){
            QLockFile lock(path+".lock");QVERIFY(lock.tryLock());QVERIFY(!data.clear("A",error));QCOMPARE(bytes(states.filePath("A")),state);QCOMPARE(bytes(badges.filePath()),adorn);
        }
        const auto native=QDir::toNativeSeparators(states.filePath("A")).toStdWString();
        HANDLE handle=CreateFileW(native.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);QVERIFY(handle!=INVALID_HANDLE_VALUE);
        const bool cleared=data.clear("A",error);CloseHandle(handle);QVERIFY(!cleared);QCOMPARE(bytes(states.filePath("A")),state);QCOMPARE(bytes(badges.filePath()),adorn);
        QFile file(badges.filePath());QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write("{broken");file.close();
        QVERIFY(!data.clear("A",error));QCOMPARE(bytes(states.filePath("A")),state);QCOMPARE(bytes(badges.filePath()),QByteArray("{broken"));
        QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write(adorn);file.close();
        QFile broken(states.filePath("A"));QVERIFY(broken.open(QIODevice::WriteOnly|QIODevice::Truncate));broken.write("{broken-state");broken.close();
        QVERIFY(data.clear("A",error));QVERIFY(!QFile::exists(states.filePath("A")));QVERIFY(!QJsonDocument::fromJson(bytes(badges.filePath())).object().contains("A"));
    }
    void debugFileCommandsAcceptOnlyLocalGeneratedNames()
    {
        const auto profile=ap::commandProfileKey("C:/panel/custom.json");
        const QString name="20270101-104555-321-627c9014-83d2-4ea0-989a-4b8fe8016321.html";
        for(auto operation:{ap::DebugFileLink::Reveal,ap::DebugFileLink::Copy}){
            const auto uri=ap::debugFileUri({profile,name,operation});
            QVERIFY(uri.startsWith("actionpanel://debugfile/"));QVERIFY(!uri.contains("custom"));
            ap::DebugFileLink link;QVERIFY(ap::decodeDebugFile(uri,link));
            QCOMPARE(link.profile,profile);QCOMPARE(link.fileName,name);QCOMPARE(link.operation,operation);
            ap::ExternalCommand decoded,parsed;QString error;
            QVERIFY(ap::parseRunCommand(uri,parsed,error));QCOMPARE(parsed.command,QString("debugfile"));
            QVERIFY(ap::decodeCommand(ap::encodeCommand(parsed),decoded,error));QCOMPARE(decoded.selector,uri);
            auto bad=parsed;bad.waitMilliseconds=30;QVERIFY(!ap::decodeCommand(ap::encodeCommand(bad),decoded,error));
            bad=parsed;bad.parameters="extra";QVERIFY(!ap::decodeCommand(ap::encodeCommand(bad),decoded,error));
            bad=parsed;bad.debug=true;QVERIFY(!ap::decodeCommand(ap::encodeCommand(bad),decoded,error));
            bad=parsed;bad.command="debugstep";QVERIFY(!ap::decodeCommand(ap::encodeCommand(bad),decoded,error));
            for(const auto& invalid:QStringList{uri+"?x",uri+"#run",uri+"/copy",uri+"\n",
                    QString(uri).replace(name,"../"+name),QString(uri).replace(name,"%2e%2e%2f"+name),
                    QString(uri).replace(name,"test.html"),QString(uri).replace(".html",".txt"),
                    QString(uri).replace(profile,"other"),QString(uri).replace("actionpanel:","quicker:")}){
                QVERIFY2(!ap::parseRunCommand(invalid,decoded,error),qPrintable(invalid));
                QCOMPARE(decoded.selector,uri);
            }
        }
        QVERIFY(ap::debugFileUri({profile,"../"+name}).isEmpty());
        QVERIFY(ap::debugFileUri({profile,name+"/more"}).isEmpty());
    }
    void debugLocationCommandsAreStrictAndNeverRunActions()
    {
        const auto profile=ap::commandProfileKey("C:/panel/custom.json");
        QCOMPARE(profile,ap::commandProfileKey("c:/PANEL/custom.json"));
        ap::Step branch;branch.type=ap::StepType::If;branch.value="false";
        branch.otherwise={{ap::StepType::Comment,"second"}};
        const QVector<ap::Step> steps{branch};
        const auto revision=ap::debugScopeRevision(steps);
        const auto scope=ap::publicTarget(QStringLiteral("共享"));
        const auto location=QStringLiteral("子程序/")+scope+QStringLiteral("/1/否则/1");
        const auto uri=ap::debugStepUri({profile,QStringLiteral("动作?%/ #"),scope,location,revision});
        QVERIFY(!uri.isEmpty());QVERIFY(!uri.contains("custom.json"));QVERIFY(!uri.contains("second"));
        ap::ExternalCommand request,decoded;QString error;
        QVERIFY2(ap::parseRunCommand(uri,request,error),qPrintable(error));
        QCOMPARE(request.command,QString("debugstep"));QVERIFY(!request.debug);QVERIFY(request.parameters.isEmpty());
        QVERIFY(ap::decodeCommand(ap::encodeCommand(request),decoded,error));
        ap::DebugLocation link;
        QVERIFY(ap::decodeDebugStep(decoded.selector,link));
        QCOMPARE(link.profile,profile);QCOMPARE(link.scope,scope);QCOMPARE(link.actionId,QStringLiteral("动作?%/ #"));
        QCOMPARE(link.location,location);QCOMPARE(link.revision,revision);
        QCOMPARE(ap::debugStepAt(steps,link.location),&steps.first().otherwise.first());
        QVERIFY(!ap::debugStepAt(steps,QStringLiteral("主程序/1/1")));
        QVERIFY(!ap::debugStepAt(steps,QStringLiteral("主程序/1/如果/1")));
        QVERIFY(!ap::debugStepAt(steps,QStringLiteral("主程序/0")));
        for(const auto& invalid:QStringList{uri+"/",uri+"?runaction:other",uri+"#x",uri+"0",uri.left(uri.size()-1),
                "quicker:"+uri.mid(12),ap::debugStepUri({profile,"a",{},QStringLiteral("主程序/0"),revision}),
                ap::debugStepUri({profile,"a",{},QStringLiteral("主程序/../2"),revision})}){
            QVERIFY2(!ap::parseRunCommand(invalid,decoded,error),qPrintable(invalid));QCOMPARE(decoded.selector,uri);
        }
        auto bad=request;bad.debug=true;QVERIFY(!ap::decodeCommand(ap::encodeCommand(bad),decoded,error));
        bad=request;bad.waitMilliseconds=20;QVERIFY(!ap::decodeCommand(ap::encodeCommand(bad),decoded,error));
        bad=request;bad.parameters="runaction:other";QVERIFY(!ap::decodeCommand(ap::encodeCommand(bad),decoded,error));
        bad=request;bad.selector="runaction:id";QVERIFY(!ap::decodeCommand(ap::encodeCommand(bad),decoded,error));
    }

    void externalDebugCommandsRoundTripAndKeepLegacyRequests()
    {
        QString error;ap::ExternalCommand parsed;
        for(const auto& prefix:{QString("debugaction:"),QString("ACTIONPANEL:DEBUGACTION:")}){
            QVERIFY(ap::parseRunCommand(prefix+QStringLiteral("动作 有空格?  +%2B\n?参数  "),parsed,error));
            QVERIFY(parsed.debug);QCOMPARE(parsed.command,QString("run"));QCOMPARE(parsed.selector,QStringLiteral("动作 有空格"));
            QCOMPARE(parsed.parameters,QStringLiteral("  +%2B\n?参数  "));
            parsed.waitMilliseconds=500;ap::ExternalCommand decoded;QVERIFY(ap::decodeCommand(ap::encodeCommand(parsed),decoded,error));
            QVERIFY(decoded.debug);QCOMPARE(decoded.waitMilliseconds,500);QCOMPARE(decoded.parameters,parsed.parameters);
        }
        QVERIFY(ap::parseRunCommand("debugaction:id legacy text",parsed,error));QVERIFY(parsed.debug);QCOMPARE(parsed.parameters,QString("legacy text"));
        QVERIFY(ap::parseRunCommand("actionpanel:runaction:id?ordinary",parsed,error));QVERIFY(!parsed.debug);
        QVERIFY(ap::parseRunCommand("quicker:runaction:id?ordinary",parsed,error));QVERIFY(!parsed.debug);
        QVERIFY(ap::parseRunCommand("QUICKER:DEBUGACTION:id",parsed,error));QVERIFY(parsed.debug);
        QVERIFY(ap::parseRunCommand(QStringLiteral("actionpanel://runaction/%E5%8A%A8%E4%BD%9C%20%E6%9C%89%E7%A9%BA%E6%A0%BC?%E5%8F%82%E6%95%B0%3D%2B%252B"),parsed,error));
        QVERIFY(!parsed.debug);QCOMPARE(parsed.selector,QStringLiteral("动作 有空格"));QCOMPARE(parsed.parameters,QStringLiteral("参数=+%2B"));
        QVERIFY(ap::parseRunCommand(QStringLiteral("quicker:///debugaction/id?line%3Ftwo"),parsed,error));
        QVERIFY(parsed.debug);QCOMPARE(parsed.selector,QStringLiteral("id"));QCOMPARE(parsed.parameters,QStringLiteral("line?two"));
        QVERIFY(ap::parseRunCommand(QStringLiteral("quicker:exesettings:"),parsed,error));
        QVERIFY(!parsed.debug);QCOMPARE(parsed.command,QStringLiteral("manager"));
        QVERIFY(ap::parseRunCommand(QStringLiteral("quicker:showmessage:这是:普通信息"),parsed,error));
        QCOMPARE(parsed.selector,QStringLiteral("info"));QCOMPARE(parsed.parameters,QStringLiteral("这是:普通信息"));
        QVERIFY(ap::parseRunCommand(QStringLiteral("quicker:settings:settings-actionhotkeyssettingpage"),parsed,error));
        QCOMPARE(parsed.command,QStringLiteral("settings"));QCOMPARE(parsed.selector,QStringLiteral("settings-actionhotkeyssettingpage"));
        QVERIFY(ap::parseRunCommand(QStringLiteral("quicker://showmessage:warning:%E6%B5%8B%E8%AF%95%3A%E6%B6%88%E6%81%AF"),parsed,error));
        QCOMPARE(parsed.command,QStringLiteral("showmessage"));QCOMPARE(parsed.selector,QStringLiteral("warning"));
        QCOMPARE(parsed.parameters,QStringLiteral("测试:消息"));
        QVERIFY(ap::parseRunCommand(QStringLiteral("quicker:showmessage:purple:bad"),parsed,error));
        QCOMPARE(parsed.selector,QStringLiteral("info"));QCOMPARE(parsed.parameters,QStringLiteral("purple:bad"));
        QVERIFY(ap::parseRunCommand(QStringLiteral("debugaction:id"),parsed,error));
        int wait = 0;
        QVERIFY(ap::parseConsoleWaitOption("-c", wait, error));QCOMPARE(wait, 20000);
        QVERIFY(ap::parseConsoleWaitOption("-c30", wait, error));QCOMPARE(wait, 30000);
        QVERIFY(!ap::parseConsoleWaitOption("-c0", wait, error));
        QVERIFY(!ap::parseConsoleWaitOption("-c3601", wait, error));
        QVERIFY(!ap::parseConsoleWaitOption("-cabc", wait, error));
        auto object=QJsonDocument::fromJson(ap::encodeCommand(parsed)).object();object.remove("debug");parsed.debug=true;
        QVERIFY(ap::decodeCommand(QJsonDocument(object).toJson(),parsed,error));QVERIFY(!parsed.debug);const auto previous=ap::encodeCommand(parsed);
        for(const auto& value:{QJsonValue(1),QJsonValue("true"),QJsonValue(QJsonValue::Null)}){
            auto invalid=object;invalid["debug"]=value;QVERIFY(!ap::decodeCommand(QJsonDocument(invalid).toJson(),parsed,error));QCOMPARE(ap::encodeCommand(parsed),previous);
        }
        auto invalid=object;invalid["debug"]=true;invalid["command"]="editor";
        QVERIFY(!ap::decodeCommand(QJsonDocument(invalid).toJson(),parsed,error));QCOMPARE(ap::encodeCommand(parsed),previous);
        for(const auto& text:{QString("debugaction:?param"),QString("actionpanel:debugaction:"),QString("actionpanel:other:id"),QString("debugaction:id?")+QString(65537,'x')}){
            QVERIFY(!ap::parseRunCommand(text,parsed,error));QCOMPARE(ap::encodeCommand(parsed),previous);
        }
        ap::LocalCommandServer server;const auto name="ActionPanel-debug-"+ap::newId();bool received=false;
        QVERIFY(server.listenAsync(name,[&](const ap::ExternalCommand& command,ap::LocalCommandServer::Completion completion){
            received=command.debug;QTimer::singleShot(5,this,[completion]{completion({true,"id",{},true,true,"debug-result",false});});return ap::CommandReply{true,"id",{}};
        },error));
        parsed.debug=true;parsed.waitMilliseconds=100;ap::CommandReply reply;QVERIFY(ap::sendLocalCommand(name,parsed,reply,error,100));
        QVERIFY(received);QVERIFY(reply.completed);QCOMPARE(reply.result,QString("debug-result"));
    }
    void externalSelectorsAndCommandCodec()
    {
        auto doc=ap::starterDocument();QString error;doc.actions[0].title=QStringLiteral("动作 有空格");doc.actions[1].title=doc.actions[0].title;
        QCOMPARE(ap::resolveActionSelector(doc,doc.actions[0].id,error),doc.actions[0].id);
        QVERIFY(ap::resolveActionSelector(doc,doc.actions[0].title,error).isEmpty());QVERIFY(error.contains(QStringLiteral("重复")));
        doc.actions[1].title="other";QCOMPARE(ap::resolveActionSelector(doc,doc.actions[0].title,error),doc.actions[0].id);
        QVERIFY(ap::resolveActionSelector(doc,"missing",error).isEmpty());QVERIFY(!error.isEmpty());
        // An exact ID wins over a title equal to that ID.
        doc.actions[1].title=doc.actions[0].id;QCOMPARE(ap::resolveActionSelector(doc,doc.actions[0].id,error),doc.actions[0].id);
        ap::ExternalCommand command;QVERIFY(ap::parseRunCommand(QStringLiteral("runaction:动作 有空格?  a+%2B\n?b  "),command,error));
        QCOMPARE(command.selector,QStringLiteral("动作 有空格"));QCOMPARE(command.parameters,QString("  a+%2B\n?b  "));
        command.target=std::numeric_limits<ap::platform::Window>::max();
        ap::ExternalCommand decoded;QVERIFY(ap::decodeCommand(ap::encodeCommand(command),decoded,error));QCOMPARE(decoded.target,command.target);QCOMPARE(decoded.parameters,command.parameters);
        QVERIFY(ap::parseRunCommand("runaction:id legacy text",decoded,error));QCOMPARE(decoded.selector,QString("id"));QCOMPARE(decoded.parameters,QString("legacy text"));
        const auto previous=ap::encodeCommand(decoded);
        for(const auto& text:{QString("other:id"),QString("runaction:?p"),QString("runaction:id?")+QString(65537,'x')}){
            QVERIFY(!ap::parseRunCommand(text,decoded,error));QCOMPARE(ap::encodeCommand(decoded),previous);
        }
        auto object=QJsonDocument::fromJson(ap::encodeCommand(command)).object();
        for(const auto* field:{"version","command","selector","parameters","target"}){
            auto invalid=object;invalid[field]=true;QVERIFY(!ap::decodeCommand(QJsonDocument(invalid).toJson(),decoded,error));QCOMPARE(ap::encodeCommand(decoded),previous);
        }
        QVERIFY(!ap::decodeCommand("{",decoded,error));QVERIFY(!ap::decodeCommand(QByteArray(ap::MaxCommandBytes+1,'x'),decoded,error));
    }
    void localCommandsFragmentationAcknowledgementAndTimeout()
    {
        const auto name="ActionPanel-test-"+ap::newId();ap::LocalCommandServer server;QString error;int handled=0;
        ap::ExternalCommand received;
        QVERIFY(server.listen(name,[&](const ap::ExternalCommand& command){++handled;received=command;return ap::CommandReply{true,"resolved-id",{}};},error));
        QVERIFY(!server.listen(name+"-other",[](const ap::ExternalCommand&){return ap::CommandReply{};},error));
        ap::CommandReply reply;bool submitted=false;ap::ExternalCommand command{"run",QStringLiteral("中文动作"),QStringLiteral("  参数\n+%  "),0};
        QVERIFY(ap::sendLocalCommand(name,command,reply,error,1000,&submitted));QVERIFY(submitted);QVERIFY(reply.accepted);QCOMPARE(reply.actionId,QString("resolved-id"));QCOMPARE(handled,1);QCOMPARE(received.parameters,command.parameters);
        QLocalSocket raw;raw.connectToServer(name);QTRY_COMPARE(raw.state(),QLocalSocket::ConnectedState);
        const auto bytes=ap::encodeCommand(command);raw.write(bytes.first(17));raw.flush();QTest::qWait(20);QCOMPARE(handled,1);
        raw.write(bytes.mid(17));raw.flush();QTRY_VERIFY(raw.canReadLine());QVERIFY(QJsonDocument::fromJson(raw.readLine()).object()["accepted"].toBool());QCOMPARE(handled,2);
        QLocalSocket invalid;invalid.connectToServer(name);QTRY_COMPARE(invalid.state(),QLocalSocket::ConnectedState);invalid.write("{bad}\n");invalid.flush();QTRY_VERIFY(invalid.canReadLine());QVERIFY(!QJsonDocument::fromJson(invalid.readLine()).object()["accepted"].toBool());QCOMPARE(handled,2);
        QLocalSocket oversized;oversized.connectToServer(name);QTRY_COMPARE(oversized.state(),QLocalSocket::ConnectedState);
        oversized.write(QByteArray(ap::MaxCommandBytes+1,'x'));oversized.flush();QTRY_VERIFY(oversized.canReadLine());QVERIFY(!QJsonDocument::fromJson(oversized.readLine()).object()["accepted"].toBool());QCOMPARE(handled,2);
        QLocalServer silent;QVERIFY(silent.listen(name+"-silent"));
        QVERIFY(!ap::sendLocalCommand(name+"-silent",command,reply,error,40,&submitted));QVERIFY(submitted);QVERIFY(error.contains(QStringLiteral("超时")));
        QVERIFY(!ap::sendLocalCommand(name+"-missing",command,reply,error,40,&submitted));QVERIFY(!submitted);
    }
    void localCommandsWaitForCompletionTimeoutAndDisconnect()
    {
        ap::LocalCommandServer server;QString error;int handled=0;const auto name="ActionPanel-wait-"+ap::newId();
        QVERIFY(server.listenAsync(name,[&](const ap::ExternalCommand& command,ap::LocalCommandServer::Completion completion){
            ++handled;
            if(command.selector=="rejected")return ap::CommandReply{false,{},"rejected"};
            const auto result=command.selector=="large"?QString(ap::MaxCommandBytes,'x'):QStringLiteral("  中文+%\n结果  ");
            QTimer::singleShot(command.selector=="slow"?90:10,this,[completion,result]{completion({true,"id",{},true,true,result,false});});
            return ap::CommandReply{true,"id",{}};
        },error));
        ap::ExternalCommand command{"run","ok",{},0,200};ap::CommandReply reply;
        QVERIFY(ap::sendLocalCommand(name,command,reply,error,100));QVERIFY(reply.accepted);QVERIFY(reply.completed);QVERIFY(reply.success);QVERIFY(!reply.timedOut);QCOMPARE(reply.result,QStringLiteral("  中文+%\n结果  "));
        command.selector="slow";command.waitMilliseconds=25;QVERIFY(ap::sendLocalCommand(name,command,reply,error,100));QVERIFY(reply.accepted);QVERIFY(reply.timedOut);QVERIFY(!reply.completed);
        QTest::qWait(90); // Completion after timeout must be harmless.
        command.selector="rejected";QVERIFY(ap::sendLocalCommand(name,command,reply,error,100));QVERIFY(!reply.accepted);QCOMPARE(reply.error,QString("rejected"));
        command.selector="large";command.waitMilliseconds=200;QVERIFY(ap::sendLocalCommand(name,command,reply,error,100));QVERIFY(reply.completed);QVERIFY(!reply.success);QVERIFY(reply.result.isEmpty());QVERIFY(!reply.error.isEmpty());
        QLocalSocket abandoned;abandoned.connectToServer(name);QTRY_COMPARE(abandoned.state(),QLocalSocket::ConnectedState);
        command.selector="slow";abandoned.write(ap::encodeCommand(command));abandoned.flush();QTRY_COMPARE(handled,5);abandoned.abort();QTest::qWait(110);
        command.selector="ok";QVERIFY(ap::sendLocalCommand(name,command,reply,error,100));QVERIFY(reply.success);QCOMPARE(handled,6);
        auto object=QJsonDocument::fromJson(ap::encodeCommand(command)).object();ap::ExternalCommand decoded;
        for(const auto& value:{QJsonValue(true),QJsonValue(0.5),QJsonValue(-1),QJsonValue(3600001)}){
            object["waitMilliseconds"]=value;QVERIFY(!ap::decodeCommand(QJsonDocument(object).toJson(),decoded,error));
        }
    }
    void localCommandsMissingServerDoesNotWaitForActionDeadline()
    {
        const auto name="ActionPanel-starting-"+ap::newId();
        ap::ExternalCommand command{"run","ready",{},0,5000};
        ap::CommandReply reply;QString error;bool submitted=false;QElapsedTimer elapsed;elapsed.start();
        QVERIFY(!ap::sendLocalCommand(name,command,reply,error,1000,&submitted));
        QVERIFY(!submitted);QVERIFY(!error.isEmpty());
        QVERIFY2(elapsed.elapsed()<1000,qPrintable(QString("Connection failure waited %1 ms").arg(elapsed.elapsed())));
        ap::LocalCommandServer server;int handled=0;
        QVERIFY(server.listenAsync(name,[&](const ap::ExternalCommand&,ap::LocalCommandServer::Completion completion){
            ++handled;completion({true,"ready",{},true,true,"done",false});return ap::CommandReply{true,"ready",{}};
        },error));
        QVERIFY(ap::sendLocalCommand(name,command,reply,error,1000,&submitted));
        QVERIFY(submitted);QVERIFY(reply.completed);QCOMPARE(reply.result,QString("done"));QCOMPARE(handled,1);
    }
    void actionMultipleHotkeysRoundtripAndValidation()
    {
        auto doc=ap::starterDocument();auto& action=doc.actions[0];action.hotkey="Ctrl+Alt+F19";
        action.additionalHotkeys={{"second",{"Ctrl+Alt+F20","notepad.exe","calc",true,QStringLiteral("  第二组+%  ")}},
            {"disabled",{{},"code",{},false,"saved-draft"}}};
        ap::Document loaded;QString error;QVERIFY2(ap::deserialize(ap::serialize(doc),loaded,error),qPrintable(error));QVERIFY(loaded==doc);
        const auto targets=ap::actionHotkeyTargets(doc);const auto key=ap::actionHotkeyKey(action.id,"second");
        QCOMPARE(targets.value(key).actionId,action.id);QCOMPARE(targets.value(key).binding.parameters,action.additionalHotkeys[0].binding.parameters);
        QVERIFY(ap::actionHotkeyKey("a/b","c")!=ap::actionHotkeyKey("a","b/c"));
        const auto original=ap::serialize(doc);const auto entries=original["actions"].toArray();const auto entry=entries[0].toObject();const auto extras=entry["additionalHotkeys"].toArray();
        const auto rejects=[&](const QJsonValue& value){auto json=original;auto actions=entries;auto object=entry;object["additionalHotkeys"]=value;actions[0]=object;json["actions"]=actions;return !ap::deserialize(json,loaded,error)&&loaded==doc;};
        QVERIFY(rejects(true));QVERIFY(rejects(QJsonArray{false}));QVERIFY(rejects(QJsonArray{extras[0],extras[0]}));
        for(const auto* field:{"id","combination","whitelist","blacklist","parameters","waitForRelease"}){
            auto invalid=extras;auto object=extras[0].toObject();object[field]=QString::fromLatin1(field)=="waitForRelease"?QJsonValue("true"):QJsonValue(false);invalid[0]=object;QVERIFY(rejects(invalid));
        }
        for(const auto& pair:QVector<QPair<QString,int>>{{"id",129},{"combination",129},{"whitelist",4097},{"blacklist",4097},{"parameters",65537}}){
            auto invalid=extras;auto object=extras[0].toObject();object[pair.first]=QString(pair.second,'x');invalid[0]=object;QVERIFY(rejects(invalid));
        }
        auto invalid=extras;auto badCombination=extras[0].toObject();badCombination["combination"]="bad";invalid[0]=badCombination;QVERIFY(rejects(invalid));
        QJsonArray tooMany;for(int i=0;i<64;++i){auto object=extras[0].toObject();object["id"]=QString::number(i);tooMany.append(object);}QVERIFY(rejects(tooMany));
        auto legacy=original;auto actions=entries;auto objectLegacy=entry;objectLegacy.remove("additionalHotkeys");actions[0]=objectLegacy;legacy["actions"]=actions;
        QVERIFY(ap::deserialize(legacy,loaded,error));QVERIFY(loaded.actions[0].additionalHotkeys.isEmpty());QCOMPARE(loaded.actions[0].hotkey,action.hotkey);
    }
    void actionHotkeyParametersPersistence()
    {
        auto doc=ap::starterDocument();doc.actions[0].hotkeyParameters=QStringLiteral("  参数+%\n  ");ap::Document loaded;QString error;
        QVERIFY(ap::deserialize(ap::serialize(doc),loaded,error));QVERIFY(loaded==doc);
        auto json=ap::serialize(doc);auto actions=json["actions"].toArray();auto action=actions[0].toObject();
        for(const auto& invalid:{QJsonValue(true),QJsonValue(QString(65537,'x'))}){
            action["hotkeyParameters"]=invalid;actions[0]=action;json["actions"]=actions;QVERIFY(!ap::deserialize(json,loaded,error));QVERIFY(loaded==doc);
        }
        action.remove("hotkeyParameters");actions[0]=action;json["actions"]=actions;QVERIFY(ap::deserialize(json,loaded,error));QVERIFY(loaded.actions[0].hotkeyParameters.isEmpty());
    }
    void hotkeyWaitsWithoutBlockingAndCancels()
    {
        bool released=false;ap::HotkeyReleaseWait wait([&]{return released;});QSignalSpy ready(&wait,&ap::HotkeyReleaseWait::ready);
        wait.request("a");QTest::qWait(45);QCOMPARE(ready.size(),0);
        wait.request("b");released=true;QTRY_COMPARE(ready.size(),1);QCOMPARE(ready[0][0].toString(),QString("b"));QTest::qWait(35);QCOMPARE(ready.size(),1);
        released=false;wait.request("c");wait.cancel();released=true;QTest::qWait(35);QCOMPARE(ready.size(),1);
        auto doc=ap::starterDocument();doc.actions[0].hotkeyWaitForRelease=true;ap::Document loaded;QString error;QVERIFY(ap::deserialize(ap::serialize(doc),loaded,error));QVERIFY(loaded==doc);
        auto json=ap::serialize(doc);auto actions=json["actions"].toArray();auto action=actions[0].toObject();action["hotkeyWaitForRelease"]="true";actions[0]=action;json["actions"]=actions;QVERIFY(!ap::deserialize(json,loaded,error));QVERIFY(loaded==doc);
        action.remove("hotkeyWaitForRelease");actions[0]=action;json["actions"]=actions;QVERIFY(ap::deserialize(json,loaded,error));QVERIFY(!loaded.actions[0].hotkeyWaitForRelease);
    }
    void hotkeyProcessScopeAndPersistence()
    {
        ap::HotkeyBinding binding{"Ctrl+Alt+F21",{}, {}};
        QVERIFY(ap::hotkeyAllowed(binding,{}));
        binding.blacklist="NOTEPAD.exe; Code\nexplorer";
        QVERIFY(!ap::hotkeyAllowed(binding,"notepad"));QVERIFY(!ap::hotkeyAllowed(binding,{}));QVERIFY(ap::hotkeyAllowed(binding,"calc.exe"));
        binding.whitelist=" NOTEPAD.EXE ; Calc\r\n";
        QVERIFY(ap::hotkeyAllowed(binding,"Notepad"));QVERIFY(ap::hotkeyAllowed(binding,"calc.EXE"));QVERIFY(!ap::hotkeyAllowed(binding,"code"));QVERIFY(!ap::hotkeyAllowed(binding,{}));
        auto doc=ap::starterDocument();doc.actions[0].hotkey=binding.combination;doc.actions[0].hotkeyWhitelist=binding.whitelist.trimmed();doc.actions[0].hotkeyBlacklist=binding.blacklist;
        ap::Document loaded;QString error;QVERIFY(ap::deserialize(ap::serialize(doc),loaded,error));QVERIFY(loaded==doc);
        const auto previous=loaded;auto json=ap::serialize(doc);auto actions=json["actions"].toArray();auto action=actions[0].toObject();
        for(const auto* key:{"hotkeyWhitelist","hotkeyBlacklist"})for(const auto& value:{QJsonValue(true),QJsonValue(QString(4097,'x'))}){
            auto invalid=action;invalid[key]=value;actions[0]=invalid;json["actions"]=actions;QVERIFY(!ap::deserialize(json,loaded,error));QVERIFY(loaded==previous);
        }
        action.remove("hotkeyWhitelist");action.remove("hotkeyBlacklist");actions[0]=action;json["actions"]=actions;
        QVERIFY(ap::deserialize(json,loaded,error));QVERIFY(loaded.actions[0].hotkeyWhitelist.isEmpty());QVERIFY(loaded.actions[0].hotkeyBlacklist.isEmpty());
    }
    void actionHotkeyRoundtripAndValidation()
    {
        auto doc=ap::starterDocument();doc.actions[0].hotkey="Ctrl+Alt+F22";
        ap::Document loaded;QString error;QVERIFY(ap::deserialize(ap::serialize(doc),loaded,error));QVERIFY(loaded==doc);
        auto json=ap::serialize(doc);auto actions=json["actions"].toArray();auto action=actions[0].toObject();action.remove("hotkey");actions[0]=action;json["actions"]=actions;
        QVERIFY(ap::deserialize(json,loaded,error));QVERIFY(loaded.actions[0].hotkey.isEmpty());const auto previous=loaded;
        for(const auto& invalid:{QJsonValue(true),QJsonValue("bad"),QJsonValue(QString(129,'a'))}){
            action["hotkey"]=invalid;actions[0]=action;json["actions"]=actions;QVERIFY(!ap::deserialize(json,loaded,error));QVERIFY(loaded==previous);
        }
    }
    void multipleHotkeysKeepIndependentRegistrations()
    {
        ap::Hotkey first,second;QString error;
        QVERIFY2(first.apply("Ctrl+Alt+Shift+F21",error),qPrintable(error));
        QVERIFY2(second.apply("Ctrl+Alt+Shift+F22",error),qPrintable(error));
        QVERIFY(first.registrationId()!=second.registrationId());
        QSignalSpy fired(&first,&ap::Hotkey::activated),other(&second,&ap::Hotkey::activated);
        MSG message{};message.message=WM_HOTKEY;message.wParam=first.registrationId();
        QVERIFY(!second.nativeEventFilter({},&message,nullptr));QVERIFY(first.nativeEventFilter({},&message,nullptr));QCOMPARE(fired.size(),1);QCOMPARE(other.size(),0);
        QVERIFY(first.apply("",error));QCOMPARE(first.registrationId(),0);QVERIFY(first.current().isEmpty());
        message.wParam=0;QVERIFY(!first.nativeEventFilter({},&message,nullptr));
        QVERIFY(first.apply("Ctrl+Alt+Shift+F21",error));
    }
    void bindingChangesAreTransactionalAndReuseCombinations()
    {
        ap::HotkeyBindings hotkeys;QString error;
        const QMap<QString,QString> initial{{"","Ctrl+Alt+Shift+F20"},{"a","Ctrl+Alt+Shift+F21"},{"b","Ctrl+Alt+Shift+F22"}};
        QVERIFY2(hotkeys.apply(initial,error),qPrintable(error));
        auto next=initial;next["a"]=initial["b"];next["b"]=initial["a"];QVERIFY(hotkeys.apply(next,error));QCOMPARE(hotkeys.bindings(),next);
        auto duplicate=next;duplicate["b"]="Shift+Control+Alt+F021";duplicate["a"]="Ctrl+Alt+Shift+F21";
        QVERIFY(!hotkeys.apply(duplicate,error));QCOMPARE(hotkeys.bindings(),next);
        ap::Hotkey blocker;QVERIFY(blocker.apply("Ctrl+Alt+Shift+F24",error));
        auto conflict=next;conflict["new1"]="Ctrl+Alt+Shift+F23";conflict["new2"]="Ctrl+Alt+Shift+F24";
        QVERIFY(!hotkeys.apply(conflict,error));QCOMPARE(hotkeys.bindings(),next);
        ap::Hotkey released;QVERIFY(released.apply("Ctrl+Alt+Shift+F23",error)); // Partial additions rolled back.
        next.remove("a");QVERIFY(hotkeys.apply(next,error));ap::Hotkey removed;QVERIFY(removed.apply("Ctrl+Alt+Shift+F22",error));
        QVERIFY(hotkeys.apply({},error));QVERIFY(hotkeys.bindings().isEmpty());
    }
    void actionIconFileRoundtripAndLegacyDefaults()
    {
        auto doc=ap::starterDocument();doc.actions[0].iconFile=QStringLiteral("C:/图标/一个很长的本地图标文件路径.png");QString error;ap::Document loaded;
        QVERIFY2(ap::deserialize(ap::serialize(doc),loaded,error),qPrintable(error));QVERIFY(loaded==doc);
        for(const auto& value:{QJsonValue(3),QJsonValue(true),QJsonValue(QString(32768,'x'))}){
            auto json=ap::serialize(doc);auto actions=json["actions"].toArray();auto action=actions[0].toObject();action["iconFile"]=value;actions[0]=action;json["actions"]=actions;
            QVERIFY(!ap::deserialize(json,loaded,error));QVERIFY(loaded==doc);
        }
        doc=ap::starterDocument();auto json=ap::serialize(doc);auto actions=json["actions"].toArray();for(int i=0;i<actions.size();++i){auto action=actions[i].toObject();action.remove("iconFile");actions[i]=action;}json["actions"]=actions;
        QVERIFY(ap::deserialize(json,loaded,error));QVERIFY(loaded==doc);
    }
    void panelAppearanceDefaultsRoundtripAndRejectInvalidSettings()
    {
        auto doc=ap::starterDocument();auto json=ap::serialize(doc);auto panel=json["panel"].toObject();
        for(const auto* key:{"tileWidth","tileHeight","fontSize","opacity","backgroundColor","textColor","shrinkText","hideNames","buttonColor","emptyButtonColor","toolbarColor",
                            "buttonSpacing","frameWidth","cornerRadius","fontFamily","fontWeight","iconColor","toolbarTextColor","hoverColor","emptyHoverColor",
                            "backgroundImage","backgroundImageOpacity","fontFamily2","iconShadow","hoverZoom","glass"})panel.remove(key);
        json["panel"]=panel;ap::Document legacy;QString error;QVERIFY(ap::deserialize(json,legacy,error));QVERIFY(legacy==doc);
        doc.panel.tileWidth=110;doc.panel.tileHeight=96;doc.panel.fontSize=18;doc.panel.opacity=75;doc.panel.backgroundColor="#223344";doc.panel.textColor="#ffffff";doc.panel.shrinkText=true;doc.panel.hideNames=true;
        doc.panel.buttonColor="#8000ff00";doc.panel.emptyButtonColor="#00ffffff";doc.panel.toolbarColor="#aaff0000";
        doc.panel.buttonSpacing=7;doc.panel.frameWidth=6;doc.panel.cornerRadius=18;doc.panel.fontFamily="Arial";doc.panel.fontWeight=700;
        doc.panel.iconColor="#aabbcc";doc.panel.toolbarTextColor="#445566";doc.panel.hoverColor="#ffff0000";doc.panel.emptyHoverColor="#800000ff";
        doc.panel.backgroundImage="C:/测试/background.png";doc.panel.backgroundImageOpacity=65;doc.panel.fontFamily2="Microsoft YaHei UI";doc.panel.iconShadow=true;
        doc.panel.hoverZoom=false;doc.panel.glass=true;
        ap::Document roundtrip;QVERIFY2(ap::deserialize(ap::serialize(doc),roundtrip,error),qPrintable(error));QVERIFY(roundtrip==doc);
        for(const auto& key:{QString("tileWidth"),QString("tileHeight"),QString("fontSize"),QString("opacity"),QString("buttonSpacing"),QString("frameWidth"),QString("cornerRadius"),QString("fontWeight"),QString("backgroundImageOpacity")}){
            auto bad=ap::serialize(doc);auto fields=bad["panel"].toObject();fields[key]=1000;bad["panel"]=fields;QVERIFY(!ap::deserialize(bad,roundtrip,error));QVERIFY(roundtrip==doc);
            fields[key]=65.5;bad["panel"]=fields;QVERIFY(!ap::deserialize(bad,roundtrip,error));
        }
        auto bad=ap::serialize(doc);panel=bad["panel"].toObject();panel["backgroundColor"]="bad color";bad["panel"]=panel;QVERIFY(!ap::deserialize(bad,roundtrip,error));
        panel["backgroundColor"]="#fff";panel["hideNames"]="true";bad["panel"]=panel;QVERIFY(!ap::deserialize(bad,roundtrip,error));
        for(const auto* key:{"buttonColor","emptyButtonColor","toolbarColor","iconColor","toolbarTextColor","hoverColor","emptyHoverColor"}){
            auto invalid=ap::serialize(doc);auto fields=invalid["panel"].toObject();fields[key]="bad color";invalid["panel"]=fields;
            QVERIFY(!ap::deserialize(invalid,roundtrip,error));QVERIFY(roundtrip==doc);
        }
        for(const auto& value:{QJsonValue(true),QJsonValue(QString(129,'x'))}){
            auto invalid=ap::serialize(doc);auto fields=invalid["panel"].toObject();fields["fontFamily"]=value;invalid["panel"]=fields;QVERIFY(!ap::deserialize(invalid,roundtrip,error));QVERIFY(roundtrip==doc);
        }
        for(const auto& key:{QString("backgroundImage"),QString("fontFamily2"),QString("iconShadow"),QString("hoverZoom"),QString("glass")}){
            auto invalid=ap::serialize(doc);auto fields=invalid["panel"].toObject();fields[key]=15;invalid["panel"]=fields;QVERIFY(!ap::deserialize(invalid,roundtrip,error));QVERIFY(roundtrip==doc);
        }
        doc.panel.fontFamily.clear();doc.panel.fontFamily2.clear();QVERIFY(ap::deserialize(ap::serialize(doc),roundtrip,error));QVERIFY(roundtrip==doc);
    }
    void parseKeySequencesAndRejectInvalidInput()
    {
        QVector<QVector<quint16>> chords;QString error;
        QVERIFY2(ap::platform::parseKeys("Ctrl+K, Ctrl+D",chords,error),qPrintable(error));QCOMPARE(chords.size(),2);
        QCOMPARE(chords[0],QVector<quint16>({VK_CONTROL,'K'}));QCOMPARE(chords[1],QVector<quint16>({VK_CONTROL,'D'}));
        QVERIFY(ap::platform::parseKeys("F5",chords,error));QCOMPARE(chords[0],QVector<quint16>({VK_F5}));
        QVERIFY(!ap::platform::parseKeys("not-a-key",chords,error));QVERIFY(!ap::platform::parseKeys("",chords,error));
        QVERIFY(!ap::platform::parseKeys("A,B,C,D,E",chords,error));
    }
    void scriptRunsInWorkingDirectoryAndWaits()
    {
        QTemporaryDir directory;ap::Action action{ap::newId(),"Script",{}, {},{
            {ap::StepType::RunScript,"@echo ActionPanel-script-result>result.txt","cmd",directory.path()},
            {ap::StepType::CopyText,"script-complete",{}, {}}}};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);bool eventLoop=false;
        QTimer::singleShot(0,[&eventLoop]{eventLoop=true;});QVERIFY(runner.start(action,0));QVERIFY(done.wait(5000));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));QVERIFY(eventLoop);
        QFile result(directory.filePath("result.txt"));QVERIFY(result.open(QIODevice::ReadOnly));QVERIFY(result.readAll().contains("ActionPanel-script-result"));
        QCOMPARE(QApplication::clipboard()->text(),QString("script-complete"));
    }
    void scriptInterpreters_data()
    {
        QTest::addColumn<QString>("language");QTest::addColumn<QString>("source");
        QTest::newRow("powershell")<<QString("powershell")<<QStringLiteral("[IO.File]::WriteAllText((Join-Path (Get-Location) 'result.txt'), '中文-script-result', [Text.UTF8Encoding]::new($false))");
        QTest::newRow("python")<<QString("python")<<QString("from pathlib import Path\nPath('result.txt').write_text('script-result', encoding='utf-8')\n");
        QTest::newRow("javascript")<<QString("javascript")<<QString("var f=new ActiveXObject('Scripting.FileSystemObject').CreateTextFile('result.txt',true);f.Write('script-result');f.Close();");
        QTest::newRow("vbscript")<<QString("vbscript")<<QString("Set f=CreateObject(\"Scripting.FileSystemObject\").CreateTextFile(\"result.txt\",True)\r\nf.Write \"script-result\"\r\nf.Close");
    }
    void scriptInterpreters()
    {
        QFETCH(QString,language);QFETCH(QString,source);QTemporaryDir directory;
        ap::Action action{ap::newId(),"Interpreter",{}, {},{{ap::StepType::RunScript,source,language,directory.path()}}};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);QVERIFY(runner.start(action,0));QVERIFY(done.wait(7000));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        QFile result(directory.filePath("result.txt"));QVERIFY(result.open(QIODevice::ReadOnly));const auto bytes=result.readAll();
        QVERIFY(bytes.contains("script-result"));if(language=="powershell")QVERIFY(bytes.contains(QStringLiteral("中文").toUtf8()));
    }
    void scriptFailureStopsAndCancellationAllowsNextRun()
    {
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        ap::Action action{ap::newId(),"Failure",{}, {},{{ap::StepType::RunScript,"exit /b 7","cmd",{}},{ap::StepType::CopyText,"must-not-run",{}, {}}}};
        QApplication::clipboard()->setText("before");QVERIFY(runner.start(action,0));QVERIFY(done.wait(5000));QVERIFY(!done[0][0].toBool());
        QCOMPARE(QApplication::clipboard()->text(),QString("before"));done.clear();
        action.steps[0].value=":again\r\ngoto again";QVERIFY(runner.start(action,0));QTimer::singleShot(80,&runner,&ap::ActionRunner::cancel);
        QVERIFY(done.wait(1500));QVERIFY(!done[0][0].toBool());QCOMPARE(QApplication::clipboard()->text(),QString("before"));
        QTest::qWait(120);done.clear();action.steps={{ap::StepType::CopyText,"next-run",{}, {}}};QVERIFY(runner.start(action,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());
    }
    void pageLoaderFailureAndSuccess()
    {
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        ap::Action action{ap::newId(),"Page",{}, {},{{ap::StepType::LoadPage,"target-page",{}, {}}}};
        QVERIFY(runner.start(action,0));QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());done.clear();
        QString loaded;runner.setPageLoader([&loaded](const QString& id,QString&){loaded=id;return true;});
        QVERIFY(runner.start(action,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(loaded,QString("target-page"));
    }
    void migrateVersionOnePreservesActionsAndPlacement()
    {
        const auto original=ap::starterDocument();auto json=ap::serialize(original);json["version"]=1;json.remove("pages");json.remove("profiles");json.remove("panel");
        ap::Document migrated;QString error;QVERIFY2(ap::deserialize(json,migrated,error),qPrintable(error));
        QCOMPARE(migrated.actions,original.actions);QCOMPARE(migrated.hotkey,original.hotkey);QCOMPARE(migrated.profiles.size(),4);
        const auto* profile=ap::findProfile(migrated,"global");QVERIFY(profile);const auto* page=ap::findPage(migrated,profile->pageIds.first());QVERIFY(page);
        for(qsizetype i=0;i<original.actions.size();++i)QCOMPARE(page->actionIds[i],original.actions[i].id);
        ap::Document reloaded;QVERIFY(ap::deserialize(ap::serialize(migrated),reloaded,error));QVERIFY(reloaded==migrated);
    }
    void profilesMatchAliasesFallbackAndSpecialSurfaces()
    {
        auto doc=ap::starterDocument();ap::Page page{ap::newId(),"Browser"};doc.pages.append(page);
        doc.profiles.append({"browsers","Browser","chrome; msedge.exe",{page.id},false});
        QCOMPARE(ap::profileForContext(doc,"CHROME.exe"),QString("browsers"));QCOMPARE(ap::profileForContext(doc,"msedge"),QString("browsers"));
        QCOMPARE(ap::profileForContext(doc,"unmapped"),QString("generic"));
        QCOMPARE(ap::profileForContext(doc,"chrome","desktop"),QString("generic"));
        ap::findProfile(doc,"desktop")->pageIds.append(page.id);QCOMPARE(ap::profileForContext(doc,"chrome","desktop"),QString("desktop"));
        ap::findProfile(doc,"browsers")->pageIds.clear();QCOMPARE(ap::profileForContext(doc,"chrome"),QString("generic"));
    }
    void pageHostBindingsFilterPagesAndContextProfiles()
    {
        auto doc=ap::starterDocument();
        ap::Page home{ap::newId(),QStringLiteral("Home only")};home.hostName=QStringLiteral("HOME-PC");
        ap::Page shared{ap::newId(),QStringLiteral("Every host")};doc.pages.append(home);doc.pages.append(shared);
        doc.profiles.append({QStringLiteral("notepad"),QStringLiteral("Notepad"),QStringLiteral("notepad"),{home.id,shared.id},false});
        QCOMPARE(ap::availablePageIds(doc,*ap::findProfile(doc,QStringLiteral("notepad")),QStringLiteral("home-pc")),QStringList({home.id,shared.id}));
        QCOMPARE(ap::availablePageIds(doc,*ap::findProfile(doc,QStringLiteral("notepad")),QStringLiteral("work-pc")),QStringList({shared.id}));
        QCOMPARE(ap::availablePageIds(doc,*ap::findProfile(doc,QStringLiteral("notepad")),QString()),QStringList({shared.id}));
        QCOMPARE(ap::profileForContext(doc,QStringLiteral("notepad.exe"),{}, {},QStringLiteral("work-pc")),QStringLiteral("notepad"));
        ap::findProfile(doc,QStringLiteral("notepad"))->pageIds.removeAll(shared.id);
        QCOMPARE(ap::profileForContext(doc,QStringLiteral("notepad.exe"),{}, {},QStringLiteral("work-pc")),QStringLiteral("generic"));
        QCOMPARE(ap::profileForContext(doc,QStringLiteral("notepad.exe")),QStringLiteral("generic"));
        ap::Page invalid=home;invalid.id=ap::newId();doc.pages.append(invalid);
        auto json=ap::serialize(doc);auto pages=json.value("pages").toArray();auto object=pages.last().toObject();object["hostName"]=42;pages[pages.size()-1]=object;json["pages"]=pages;
        ap::Document restored;QString error;QVERIFY(!ap::deserialize(json,restored,error));
        object["hostName"]=QString(256,QLatin1Char('x'));pages[pages.size()-1]=object;json["pages"]=pages;QVERIFY(!ap::deserialize(json,restored,error));
    }
    void globalSceneAlwaysKeepsAnUnboundFallbackPage()
    {
        auto doc=ap::starterDocument();auto* global=ap::findProfile(doc,QStringLiteral("global"));
        auto* onlyPage=ap::findPage(doc,global->pageIds.first());onlyPage->hostName=QStringLiteral("home-pc");
        auto json=ap::serialize(doc);ap::Document restored;QString error;
        QVERIFY2(ap::deserialize(json,restored,error),qPrintable(error));
        global=ap::findProfile(restored,QStringLiteral("global"));QVERIFY(global);QCOMPARE(global->pageIds.size(),1);
        QCOMPARE(ap::findPage(restored,global->pageIds.first())->hostName,QString());
        global->pageIds.clear();json=ap::serialize(restored);QVERIFY2(ap::deserialize(json,restored,error),qPrintable(error));
        global=ap::findProfile(restored,QStringLiteral("global"));QVERIFY(!global->pageIds.isEmpty());
        QVERIFY(ap::findPage(restored,global->pageIds.first())->hostName.isEmpty());
    }
    void migrationKeepsOriginalFileBackup_data()
    {
        QTest::addColumn<int>("version");QTest::newRow("v1")<<1;QTest::newRow("v2")<<2;QTest::newRow("v3")<<3;
    }
    void migrationKeepsOriginalFileBackup()
    {
        QFETCH(int,version);
        QTemporaryDir directory;ap::ActionStore store(directory.filePath("actions.json"));
        auto old=ap::serialize(ap::starterDocument());old["version"]=version;
        if(version==1){old.remove("pages");old.remove("profiles");old.remove("panel");}
        else {auto pages=old["pages"].toArray();for(int i=0;i<pages.size();++i){auto page=pages[i].toObject();auto cells=page["slots"].toArray();while(cells.size()>12)cells.removeLast();page["slots"]=cells;pages[i]=page;}old["pages"]=pages;}
        const auto bytes=QJsonDocument(old).toJson();QFile file(store.filePath());QVERIFY(file.open(QIODevice::WriteOnly));file.write(bytes);file.close();
        ap::Document loaded;QString error;QVERIFY(store.load(loaded,error));QVERIFY2(store.save(loaded,error),qPrintable(error));
        QFile backup(store.filePath()+QString(".v%1.bak").arg(version));QVERIFY(backup.open(QIODevice::ReadOnly));QCOMPARE(backup.readAll(),bytes);backup.close();
        loaded.actions[0].title="Updated";QVERIFY(store.save(loaded,error));QVERIFY(backup.open(QIODevice::ReadOnly));QCOMPARE(backup.readAll(),bytes);
    }
    void legacySlotsMigrateAndGlobalPlacementUsesTwelve()
    {
        auto doc=ap::starterDocument();auto legacy=ap::serialize(doc);legacy["version"]=3;auto pages=legacy["pages"].toArray();
        for(int i=0;i<pages.size();++i){auto page=pages[i].toObject();auto cells=page["slots"].toArray();while(cells.size()>12)cells.removeLast();if(i==0)cells[11]=doc.actions[0].id;page["slots"]=cells;pages[i]=page;}legacy["pages"]=pages;
        ap::Document migrated;QString error;QVERIFY(ap::deserialize(legacy,migrated,error));QCOMPARE(migrated.pages[0].actionIds[11],doc.actions[0].id);
        QCOMPARE(migrated.pages[0].actionIds.size(),16);for(int i=12;i<16;++i)QVERIFY(migrated.pages[0].actionIds[i].isEmpty());
        const auto contextPage=ap::findProfile(migrated,"generic")->pageIds.first();ap::findPage(migrated,contextPage)->actionIds[15]=doc.actions[1].id;
        ap::Document roundtrip;QVERIFY(ap::deserialize(ap::serialize(migrated),roundtrip,error));QVERIFY(roundtrip==migrated);QCOMPARE(ap::serialize(roundtrip)["version"].toInt(),4);
        const auto globalId=ap::findProfile(migrated,"global")->pageIds.first();for(int i=0;i<12;++i)ap::findPage(migrated,globalId)->actionIds[i]=doc.actions[0].id;
        ap::placeInGlobal(migrated,doc.actions[2].id);QCOMPARE(ap::findProfile(migrated,"global")->pageIds.size(),2);
        for(int i=12;i<16;++i)QVERIFY(ap::findPage(migrated,globalId)->actionIds[i].isEmpty());
    }
    void rejectDanglingPageAndActionReferences()
    {
        auto doc=ap::starterDocument();ap::Document restored;QString error;
        doc.pages[0].actionIds[0]="missing";QVERIFY(!ap::deserialize(ap::serialize(doc),restored,error));
        doc=ap::starterDocument();doc.profiles[0].pageIds.append("missing");QVERIFY(!ap::deserialize(ap::serialize(doc),restored,error));
        doc=ap::starterDocument();doc.pages[0].actionIds.removeLast();QVERIFY(!ap::deserialize(ap::serialize(doc),restored,error));
        doc=ap::starterDocument();doc.profiles.removeFirst();QVERIFY(!ap::deserialize(ap::serialize(doc),restored,error));
    }
    void roundTripUnicodeAndArguments()
    {
        auto doc = ap::starterDocument();
        doc.actions[0].steps.append({ap::StepType::OpenProgram, "notepad.exe", QStringLiteral("\"C:\\中文 文件\\a.txt\""), QStringLiteral("C:\\")});
        ap::Document restored; QString error;
        QVERIFY2(ap::deserialize(ap::serialize(doc), restored, error), qPrintable(error));
        QVERIFY(doc == restored);
    }
    void rejectUnknownVersionAndType()
    {
        auto object = ap::serialize(ap::starterDocument());
        object["version"] = 99;
        ap::Document doc; QString error;
        QVERIFY(!ap::deserialize(object, doc, error));
        object["version"] = 1;
        auto actions = object["actions"].toArray();
        auto action = actions[0].toObject(); auto steps = action["steps"].toArray();
        auto step = steps[0].toObject(); step["type"] = "unknown";
        steps[0] = step; action["steps"] = steps; actions[0] = action; object["actions"] = actions;
        QVERIFY(!ap::deserialize(object, doc, error));
    }
    void rejectDuplicateIdsAndPartialObjects()
    {
        auto doc = ap::starterDocument(); doc.actions[1].id = doc.actions[0].id;
        ap::Document restored; QString error;
        QVERIFY(!ap::deserialize(ap::serialize(doc), restored, error));
        QVERIFY(!ap::deserialize(QJsonObject{{"version", 1}}, restored, error));
    }
    void atomicSaveAndReload()
    {
        QTemporaryDir directory;
        ap::ActionStore store(directory.filePath(QStringLiteral("中文目录/actions.json")));
        QString error; auto doc = ap::starterDocument();
        QVERIFY2(store.save(doc, error), qPrintable(error));
        doc.actions[0].title = QStringLiteral("更新后的名称");
        QVERIFY(store.save(doc, error));
        ap::Document restored;
        QVERIFY(store.load(restored, error)); QVERIFY(restored == doc);
        QVERIFY(!QFile::exists(store.filePath() + ".tmp"));
    }
    void corruptFilePreserved()
    {
        QTemporaryDir directory; ap::ActionStore store(directory.filePath("actions.json"));
        QFile file(store.filePath()); QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{broken"); file.close();
        ap::Document doc = ap::starterDocument(); const auto before = doc; QString error;
        QVERIFY(!store.load(doc, error)); QVERIFY(doc == before);
        QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(), QByteArray("{broken"));
    }
    void rejectedSavePreservesPreviousDocument()
    {
        QTemporaryDir directory; ap::ActionStore store(directory.filePath("actions.json"));
        QString error; const auto original = ap::starterDocument();
        QVERIFY(store.save(original, error));
        auto invalid = original; invalid.actions[1].id = invalid.actions[0].id;
        QVERIFY(!store.save(invalid, error));
        invalid = original; invalid.actions[0].steps[0].value = QString(8 * 1024 * 1024, QChar('a'));
        QVERIFY(!store.save(invalid, error));
        ap::Document loaded; QVERIFY(store.load(loaded, error)); QVERIFY(loaded == original);
    }
    void validateUrlsAndWait()
    {
        QVERIFY(ap::validateStep({ap::StepType::OpenUrl, "https://doc.qt.io/qt-6/", {}, {}}).isEmpty());
        QVERIFY(!ap::validateStep({ap::StepType::OpenUrl, "file:///C:/Windows", {}, {}}).isEmpty());
        QVERIFY(!ap::validateStep({ap::StepType::OpenUrl, "https:///", {}, {}}).isEmpty());
        QVERIFY(!ap::validateStep({ap::StepType::Wait, "60001", {}, {}}).isEmpty());
        QVERIFY(!ap::validateStep({ap::StepType::Wait, "-1", {}, {}}).isEmpty());
        QVERIFY(!ap::validateStep({ap::StepType::Wait, "1.5", {}, {}}).isEmpty());
        QVERIFY(ap::validateStep({ap::StepType::Wait, "60000", {}, {}}).isEmpty());
    }
    void parseHotkeys()
    {
        ap::HotkeySpec spec; QString error;
        QVERIFY(ap::parseHotkey("shift + CTRL + space", spec, error));
        QCOMPARE(spec.text, QString("Ctrl+Shift+Space"));
        QVERIFY(ap::parseHotkey("Alt+F24", spec, error));
        QVERIFY(!ap::parseHotkey("Ctrl+Ctrl+A", spec, error));
        QVERIFY(!ap::parseHotkey("Ctrl++A", spec, error));
        QVERIFY(!ap::parseHotkey("Space", spec, error));
        QVERIFY(!ap::parseHotkey("Ctrl+F25", spec, error));
    }
    void failedHotkeyChangeKeepsPrevious()
    {
        ap::Hotkey hotkey; QString error;
        QVERIFY2(hotkey.apply("Ctrl+Alt+Shift+F23", error), qPrintable(error));
        QVERIFY(!hotkey.apply("bad", error));
        QCOMPARE(hotkey.current(), QString("Ctrl+Alt+Shift+F23"));
    }
    void windowsArgumentQuoting()
    {
        QCOMPARE(ap::platform::splitArguments(QStringLiteral("\"C:\\中文 文件\\note.txt\" --mode edit \"\"")),
            QStringList({QStringLiteral("C:\\中文 文件\\note.txt"), "--mode", "edit", ""}));
        QVERIFY(ap::platform::splitArguments("").isEmpty());
    }
    void registeredConflictKeepsPreviousHotkey()
    {
        ap::Hotkey hotkey; QString error;
        QVERIFY2(hotkey.apply("Ctrl+Alt+Shift+F23", error), qPrintable(error));
        QVERIFY(RegisterHotKey(nullptr, 0x4A03, MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_NOREPEAT, VK_F24));
        const bool changed = hotkey.apply("Ctrl+Alt+Shift+F24", error);
        UnregisterHotKey(nullptr, 0x4A03);
        QVERIFY(!changed); QCOMPARE(hotkey.current(), QString("Ctrl+Alt+Shift+F23"));
    }
    void threadHotkeyAcceptsNullResult()
    {
        ap::Hotkey hotkey; QString error;
        QVERIFY2(hotkey.apply("Ctrl+Alt+Shift+F23", error), qPrintable(error));
        QSignalSpy activated(&hotkey, &ap::Hotkey::activated);
        MSG message{}; message.message = WM_HOTKEY; message.wParam = hotkey.registrationId();
        QVERIFY(hotkey.nativeEventFilter("windows_generic_MSG", &message, nullptr));
        QCOMPARE(activated.size(), 1);
    }
    void sequentialExecutionDoesNotBlock()
    {
        ap::Action action{ap::newId(), "Sequence", {}, {}, {
            {ap::StepType::CopyText, "first", {}, {}}, {ap::StepType::Wait, "100", {}, {}},
            {ap::StepType::CopyText, "last", {}, {}}}};
        ap::ActionRunner runner; QSignalSpy done(&runner, &ap::ActionRunner::finished);
        QSignalSpy progress(&runner, &ap::ActionRunner::progress);
        bool eventLoopServed = false;
        QTimer::singleShot(20, [&eventLoopServed] { eventLoopServed = true; });
        QVERIFY(runner.start(action, 0));
        QVERIFY(done.wait(3000));
        QVERIFY(done[0][0].toBool()); QVERIFY(eventLoopServed); QCOMPARE(progress.size(), 3);
        QCOMPARE(QApplication::clipboard()->text(), QString("last")); QVERIFY(!runner.busy());
    }
    void failureStopsFollowingSteps()
    {
        ap::Action action{ap::newId(), "Failure", {}, {}, {
            {ap::StepType::CopyText, "before", {}, {}},
            {ap::StepType::OpenProgram, "__actionpanel_nonexistent_program_347927__.exe", {}, {}},
            {ap::StepType::CopyText, "after", {}, {}}}};
        ap::ActionRunner runner; QSignalSpy done(&runner, &ap::ActionRunner::finished);
        QVERIFY(runner.start(action, 0)); QVERIFY(done.wait(3000));
        QVERIFY(!done[0][0].toBool()); QCOMPARE(QApplication::clipboard()->text(), QString("before"));
    }
    void cancelStopsPendingWait()
    {
        ap::Action action{ap::newId(), "Cancel", {}, {}, {
            {ap::StepType::Wait, "30000", {}, {}}, {ap::StepType::CopyText, "should not run", {}, {}}}};
        QApplication::clipboard()->setText("unchanged");
        ap::ActionRunner runner; QSignalSpy done(&runner, &ap::ActionRunner::finished);
        QVERIFY(runner.start(action, 0));
        QTimer::singleShot(30, &runner, &ap::ActionRunner::cancel);
        QVERIFY(done.wait(1000)); QVERIFY(!done[0][0].toBool());
        QTest::qWait(120); QCOMPARE(done.size(), 1);
        QCOMPARE(QApplication::clipboard()->text(), QString("unchanged"));
    }
    void missingPasteTargetFails()
    {
        ap::Action action{ap::newId(), "Paste", {}, {}, {{ap::StepType::PasteText, "copied", {}, {}}}};
        ap::ActionRunner runner; QSignalSpy done(&runner, &ap::ActionRunner::finished);
        QVERIFY(runner.start(action, 0)); QVERIFY(done.wait(1000));
        QVERIFY(!done[0][0].toBool()); QCOMPARE(QApplication::clipboard()->text(), QString("copied"));
    }
    void quickCaptureAnnotationsModifyOnlyExpectedPixels()
    {
        QImage source(80, 60, QImage::Format_ARGB32);
        source.fill(QColor("#ffffff"));
        const auto rectangle=ap::annotateQuickCaptureRectangle(source,QRect(10,10,30,20),QColor("#ff0000"),4);
        QCOMPARE(rectangle.size(),source.size());
        QVERIFY(rectangle.pixelColor(10,10).red()>200);
        QVERIFY(rectangle.pixelColor(0,0)==source.pixelColor(0,0));
        const auto arrow=ap::annotateQuickCaptureArrow(source,QPoint(10,30),QPoint(60,30),QColor("#0000ff"),4);
        QVERIFY(arrow.pixelColor(35,30).blue()>150);
        QVERIFY(arrow.pixelColor(0,0)==source.pixelColor(0,0));
        QVERIFY(ap::annotateQuickCaptureArrow(source,QPoint(2,2),QPoint(2,2))==source);
        const auto ellipse=ap::annotateQuickCaptureEllipse(source,QRect(20,15,30,20),QColor("#00aa00"),4);
        QCOMPARE(ellipse.size(),source.size());
        QVERIFY(ellipse.pixelColor(35,15).green()>100);
        QVERIFY(ellipse.pixelColor(0,0)==source.pixelColor(0,0));
        QImage gradient(20,20,QImage::Format_ARGB32);
        for(int y=0;y<gradient.height();++y)for(int x=0;x<gradient.width();++x)gradient.setPixelColor(x,y,QColor(x*10,y*10,0));
        const auto mosaic=ap::annotateQuickCaptureMosaic(gradient,QRect(5,5,10,10),5);
        QCOMPARE(mosaic.size(),gradient.size());
        QVERIFY(mosaic.pixelColor(0,0)==gradient.pixelColor(0,0));
        QCOMPARE(mosaic.pixelColor(5,5),mosaic.pixelColor(9,9));
        QVERIFY(mosaic.pixelColor(5,5)!=gradient.pixelColor(5,5));
    }
    void hanPinyinAndWildcards()
    {
        const auto text=QStringLiteral("文档：搜索功能 · 重庆银行");
        for (const auto& query:QStringList{QStringLiteral("搜suog能"),QStringLiteral("搜索GN"),QStringLiteral("sou索功n")}) {
            const auto span=ap::matchPinyin(text,query);
            QCOMPARE(span.start,3);
            QCOMPARE(span.end,7);
        }
        QVERIFY(ap::matchSearchWords(text,QStringLiteral("搜s  重Q 银 hang")));
        QVERIFY(!ap::matchSearchWords(text,QStringLiteral("搜 sou")));
        QVERIFY(!ap::matchSearchWords(text,QStringLiteral("银行 搜s")));
        QVERIFY(!ap::matchPinyin(text,QStringLiteral("搜sug能")));
        QVERIFY(!ap::matchPinyin(text,QStringLiteral("搜sou索")));
        // A later literal must not hide an earlier phonetic match.
        QVERIFY(ap::matchSearchWords(QStringLiteral("音乐播放器 yinyue"),QStringLiteral("yinyue 播f")));
        ap::Action action{ap::newId(),QStringLiteral("截取屏幕图片"),QStringLiteral("生成测试报告"),{},{}};
        QVERIFY(ap::scoreActionSearch(action,QStringLiteral("截 图"))>0);
        QVERIFY(ap::scoreActionSearch(action,QStringLiteral("jie取 图p"))>0);
        QCOMPARE(ap::scoreActionSearch(action,QStringLiteral("生 报gao")),320);
        QCOMPARE(ap::scoreActionSearch(action,QStringLiteral("图 截")),0);
        QCOMPARE(ap::scoreActionSearch(action,QStringLiteral("截 报")),0);
    }

    void mixedPinyinPhrases()
    {
        const auto words=QStringLiteral("听音乐，去重庆银行，长按重新加载");
        for (const auto& key:QStringList{"yinyue","yy","yinle","chongqing","chongqYinh","yinhang","changan","chongxinjiazai"})
            QVERIFY2(ap::matchPinyin(words,key),qPrintable(key));
        const auto music=ap::matchPinyin(words,QStringLiteral("yue"),2);
        QCOMPARE(music.start,2);
        QCOMPARE(music.end,3);
        QVERIFY(!ap::matchPinyin(QStringLiteral("音-乐"),QStringLiteral("yinyue")));
        QVERIFY(!ap::matchPinyin(QStringLiteral("快乐"),QStringLiteral("kuaiyue")));
        QVERIFY(!ap::matchPinyin(QStringLiteral("运行"),QStringLiteral("yunhang")));
        QVERIFY(!ap::matchPinyin(QStringLiteral("重量"),QStringLiteral("chongliang")));
        QVERIFY(!ap::matchPinyin(words,QStringLiteral("yin"),-1));
        QVERIFY(!ap::matchPinyin(words,QStringLiteral("yin"),words.size()));
    }

    void mixedPinyinBoundariesAndRanking()
    {
        const auto label=QStringLiteral("目录：搜-索功能 A2绿色");
        for (const auto& term:QStringList{"sousuogongneng","SOUsGn","ssuoGongN"}) {
            const auto span=ap::matchPinyin(label,term);
            QCOMPARE(span.start,3);
            QCOMPARE(span.end,8);
        }
        QVERIFY(ap::matchPinyin(label,QStringLiteral("nengA2lvse")));
        QVERIFY(!ap::matchPinyin(label,QStringLiteral("ousuogong")));
        QVERIFY(!ap::matchPinyin(label,QStringLiteral("sougong")));
        QVERIFY(!ap::matchPinyin(label,QStringLiteral("sousugongneng")));
        QVERIFY(!ap::matchPinyin(label,QString()));
        QVERIFY(ap::matchPinyin(QStringLiteral("西安"),QStringLiteral("xan")));
        QVERIFY(ap::matchPinyin(QStringLiteral("西安"),QStringLiteral("xian")));
        QVERIFY(!ap::matchPinyin(QString(1024,QChar(u'搜')),QStringLiteral("sou").repeated(200)+"z"));
        ap::Action named{ap::newId(),QStringLiteral("搜索功能"),{}, {}, {}};
        ap::Action described{ap::newId(),QStringLiteral("设置"),named.title, {}, {}};
        ap::Action literal{ap::newId(),"sousgn",{}, {}, {}};
        const QVector<ap::Action> actions{described,named,literal};
        const auto hits=ap::searchActionsRanked(actions,"sousgn");
        QCOMPARE(hits.size(),3);
        QCOMPARE(hits[0]->id,literal.id);
        QCOMPARE(hits[1]->id,named.id);
        QCOMPARE(hits[2]->id,described.id);
    }

    void pinyinSearchScoresExactPrefixInitialsDescriptionAndStepTargets()
    {
        QCOMPARE(ap::pinyinInitials(QStringLiteral("日报模板")), QStringLiteral("rbmb"));
        QCOMPARE(ap::pinyinInitials(QStringLiteral("打开Chrome浏览器")), QStringLiteral("dkchromellq"));

        ap::Action exact{ap::newId(), QStringLiteral("日报模板"), QStringLiteral("每日汇总"), {}, {}};
        ap::Action prefix{ap::newId(), QStringLiteral("日报模板生成器"), QStringLiteral("工具"), {}, {}};
        ap::Action descMatch{ap::newId(), QStringLiteral("通用脚本"), QStringLiteral("用于输出日报模板"), {}, {}};
        ap::Step urlStep; urlStep.type = ap::StepType::OpenUrl; urlStep.value = QStringLiteral("https://docs.example.com/report-center");
        ap::Action urlMatch{ap::newId(), QStringLiteral("文档入口"), QStringLiteral("入口"), {}, {urlStep}};

        QVector<ap::Action> actions{descMatch, prefix, exact, urlMatch};
        const auto rankedExact = ap::searchActionsRanked(actions, QStringLiteral("日报模板"));
        QCOMPARE(rankedExact.size(), 3);
        QCOMPARE(rankedExact[0]->id, exact.id);
        QCOMPARE(rankedExact[1]->id, prefix.id);
        QCOMPARE(rankedExact[2]->id, descMatch.id);

        const auto rankedPinyin = ap::searchActionsRanked(actions, QStringLiteral("rbmb"));
        QVERIFY(rankedPinyin.size() >= 2);
        QCOMPARE(rankedPinyin[0]->id, exact.id);

        const auto rankedUrl = ap::searchActionsRanked(actions, QStringLiteral("report-center"));
        QCOMPARE(rankedUrl.size(), 1);
        QCOMPARE(rankedUrl[0]->id, urlMatch.id);

        const auto allOnEmpty = ap::searchActionsRanked(actions, QString());
        QCOMPARE(allOnEmpty.size(), actions.size());
    }
    void automationTriggerEngineHandlesTextCommandsExtendedHotkeysAndAutoTriggers()
    {
        ap::AutomationTriggerConfig cfg;
        ap::TextCommandRule tc;
        tc.id = QStringLiteral("tc1");
        tc.keyword = QStringLiteral(";mail");
        tc.actionId = QStringLiteral("act-mail");
        tc.replacementText = QStringLiteral("team@example.com");
        tc.processFilter = QStringLiteral("notepad.exe;code.exe");
        cfg.textCommands.append(tc);

        ap::ExtendedHotkeyRule dt;
        dt.id = QStringLiteral("hk-dt");
        dt.kind = ap::ExtendedHotkeyKind::DoubleTap;
        dt.key = QStringLiteral("Ctrl");
        dt.thresholdMs = 350;
        dt.actionId = QStringLiteral("act-double-ctrl");
        cfg.extendedHotkeys.append(dt);

        ap::ExtendedHotkeyRule hold;
        hold.id = QStringLiteral("hk-hold");
        hold.kind = ap::ExtendedHotkeyKind::HoldKey;
        hold.key = QStringLiteral("CapsLock");
        hold.thresholdMs = 400;
        hold.actionId = QStringLiteral("act-hold-caps");
        cfg.extendedHotkeys.append(hold);

        ap::ExtendedHotkeyRule seq;
        seq.id = QStringLiteral("hk-seq");
        seq.kind = ap::ExtendedHotkeyKind::KeySequence;
        seq.key = QStringLiteral("Alt");
        seq.secondaryKey = QStringLiteral("Space");
        seq.thresholdMs = 500;
        seq.actionId = QStringLiteral("act-chord");
        cfg.extendedHotkeys.append(seq);

        ap::AutoTriggerRule startup{QStringLiteral("at-start"), QStringLiteral("OnStart"), ap::AutoTriggerKind::Startup, 60, {}, {}, QStringLiteral("act-start"), {}, true};
        ap::AutoTriggerRule interval{QStringLiteral("at-int"), QStringLiteral("Every10s"), ap::AutoTriggerKind::Interval, 10, {}, {}, QStringLiteral("act-int"), {}, true};
        ap::AutoTriggerRule daily{QStringLiteral("at-daily"), QStringLiteral("Morning"), ap::AutoTriggerKind::DailyTime, 60, QStringLiteral("09:30"), {}, QStringLiteral("act-daily"), {}, true};
        ap::AutoTriggerRule win{QStringLiteral("at-win"), QStringLiteral("OnNotepad"), ap::AutoTriggerKind::WindowActivated, 60, {}, QStringLiteral("notepad.exe"), QStringLiteral("act-win"), {}, true};
        ap::AutoTriggerRule clip{QStringLiteral("at-clip"), QStringLiteral("OnHttp"), ap::AutoTriggerKind::ClipboardChanged, 60, {}, QStringLiteral("https://"), QStringLiteral("act-clip"), {}, true};
        ap::AutoTriggerRule file{QStringLiteral("at-file"), QStringLiteral("OnReport"), ap::AutoTriggerKind::FileModified, 60, {}, QStringLiteral("report.csv"), QStringLiteral("act-file"), {}, true};
        cfg.autoTriggers = {startup, interval, daily, win, clip, file};

        // Serialization round-trip
        ap::AutomationTriggerConfig restored;
        QString error;
        QVERIFY2(ap::deserializeAutomationConfig(ap::serializeAutomationConfig(cfg), restored, error), qPrintable(error));
        QCOMPARE(restored, cfg);

        ap::AutomationTriggerEngine engine;
        engine.setConfig(restored);
        QSignalSpy triggered(&engine, &ap::AutomationTriggerEngine::actionTriggered);

        // Process filter blocks unmatched process
        ap::TextCommandMatch match;
        for (const QChar ch : QStringLiteral(";mail"))
            QVERIFY(!engine.feedTypedChar(ch, QStringLiteral("calc.exe"), match));
        engine.resetTextBuffer();

        // Backspace edits buffer, then completes match
        QVERIFY(!engine.feedTypedChar(QLatin1Char(';'), QStringLiteral("notepad.exe"), match));
        QVERIFY(!engine.feedTypedChar(QLatin1Char('x'), QStringLiteral("notepad.exe"), match));
        QVERIFY(!engine.feedTypedChar(QLatin1Char('\b'), QStringLiteral("notepad.exe"), match));
        QVERIFY(!engine.feedTypedChar(QLatin1Char('m'), QStringLiteral("notepad.exe"), match));
        QVERIFY(!engine.feedTypedChar(QLatin1Char('a'), QStringLiteral("notepad.exe"), match));
        QVERIFY(!engine.feedTypedChar(QLatin1Char('i'), QStringLiteral("notepad.exe"), match));
        QVERIFY(engine.feedTypedChar(QLatin1Char('l'), QStringLiteral("notepad.exe"), match));
        QCOMPARE(match.rule.id, QStringLiteral("tc1"));
        QCOMPARE(match.eraseLength, 5);

        // Extended hotkeys: double-tap, hold, key sequence
        ap::ExtendedHotkeyRule hkRule;
        QVERIFY(!engine.feedKeyTap(QStringLiteral("Ctrl"), 1000, QStringLiteral("notepad.exe"), hkRule));
        QVERIFY(engine.feedKeyTap(QStringLiteral("Ctrl"), 1200, QStringLiteral("notepad.exe"), hkRule));
        QCOMPARE(hkRule.id, QStringLiteral("hk-dt"));

        QVERIFY(!engine.feedKeyHold(QStringLiteral("CapsLock"), 200, QStringLiteral("notepad.exe"), hkRule));
        QVERIFY(engine.feedKeyHold(QStringLiteral("CapsLock"), 450, QStringLiteral("notepad.exe"), hkRule));
        QCOMPARE(hkRule.id, QStringLiteral("hk-hold"));

        QVERIFY(!engine.feedKeyTap(QStringLiteral("Alt"), 2000, QStringLiteral("notepad.exe"), hkRule));
        QVERIFY(engine.feedKeyTap(QStringLiteral("Space"), 2250, QStringLiteral("notepad.exe"), hkRule));
        QCOMPARE(hkRule.id, QStringLiteral("hk-seq"));

        // Event & schedule auto triggers
        QCOMPARE(engine.fireStartupTriggers().size(), 1);
        QCOMPARE(engine.evaluateWindowActivated(QStringLiteral("notepad.exe"), QStringLiteral("Untitled")).size(), 1);
        QCOMPARE(engine.evaluateWindowActivated(QStringLiteral("calc.exe"), QStringLiteral("Calculator")).size(), 0);
        QCOMPARE(engine.evaluateClipboardChanged(QStringLiteral("https://example.com")).size(), 1);
        QCOMPARE(engine.evaluateFileModified(QStringLiteral("C:\\work\\report.csv")).size(), 1);

        const QDateTime t0(QDate(2026, 6, 1), QTime(9, 30, 0));
        const auto fired0 = engine.evaluateScheduledTick(t0);
        QCOMPARE(fired0.size(), 2); // interval + daily
        // Same minute: daily must not double-fire, interval < 10s must not fire
        QCOMPARE(engine.evaluateScheduledTick(t0.addSecs(5)).size(), 0);
        // After 10s: interval fires again, daily still only once today
        const auto fired10 = engine.evaluateScheduledTick(t0.addSecs(11));
        QCOMPARE(fired10.size(), 1);
        QCOMPARE(fired10[0].id, QStringLiteral("at-int"));
        QVERIFY(triggered.size() >= 10);
    }
    void automationTriggerEngineDetectsProcessStartAndExit()
    {
        ap::AutomationTriggerConfig config;
        ap::AutoTriggerRule started;
        started.id = QStringLiteral("process-started");
        started.name = QStringLiteral("Process started");
        started.kind = ap::AutoTriggerKind::ProcessStarted;
        started.matchTarget = QStringLiteral("DemoWorker.exe");
        started.actionId = QStringLiteral("start-action");
        started.parameters = QStringLiteral("event=start");
        ap::AutoTriggerRule exited;
        exited.id = QStringLiteral("process-exited");
        exited.name = QStringLiteral("Process exited");
        exited.kind = ap::AutoTriggerKind::ProcessExited;
        exited.matchTarget = QStringLiteral("DemoWorker");
        exited.actionId = QStringLiteral("exit-action");
        exited.parameters = QStringLiteral("event=exit");
        config.autoTriggers = {started, exited};

        ap::AutomationTriggerConfig restored;
        QString error;
        QVERIFY2(ap::deserializeAutomationConfig(ap::serializeAutomationConfig(config), restored, error), qPrintable(error));
        QCOMPARE(restored, config);

        ap::AutomationTriggerEngine engine;
        QSignalSpy triggered(&engine, &ap::AutomationTriggerEngine::actionTriggered);
        engine.setConfig(restored);
        QCOMPARE(engine.evaluateProcessSnapshot({QStringLiteral("explorer.exe"), QStringLiteral("ActionPanel.exe")}).size(), 0);
        QCOMPARE(engine.evaluateProcessSnapshot({QStringLiteral("explorer.exe"), QStringLiteral("ActionPanel.exe"), QStringLiteral("DemoWorker.exe")}).size(), 1);
        QCOMPARE(triggered.size(), 1);
        QCOMPARE(triggered.at(0).at(0).toString(), QStringLiteral("start-action"));
        QCOMPARE(triggered.at(0).at(2).toString(), QStringLiteral("processStarted:demoworker"));
        QCOMPARE(engine.evaluateProcessSnapshot({QStringLiteral("explorer.exe"), QStringLiteral("ActionPanel.exe")}).size(), 1);
        QCOMPARE(triggered.size(), 2);
        QCOMPARE(triggered.at(1).at(0).toString(), QStringLiteral("exit-action"));
        QCOMPARE(triggered.at(1).at(1).toString(), QStringLiteral("event=exit"));
        QCOMPARE(triggered.at(1).at(2).toString(), QStringLiteral("processExited:demoworker"));
        QCOMPARE(engine.evaluateProcessSnapshot({QStringLiteral("explorer.exe"), QStringLiteral("ActionPanel.exe")}).size(), 0);
    }
    void automationTriggerEngineDetectsNetworkConnectAndDisconnect()
    {
        ap::AutomationTriggerConfig config;
        ap::AutoTriggerRule connected;
        connected.id = QStringLiteral("network-connected");
        connected.kind = ap::AutoTriggerKind::NetworkConnected;
        connected.actionId = QStringLiteral("network-up");
        connected.parameters = QStringLiteral("state=up");
        ap::AutoTriggerRule disconnected;
        disconnected.id = QStringLiteral("network-disconnected");
        disconnected.kind = ap::AutoTriggerKind::NetworkDisconnected;
        disconnected.matchTarget = QStringLiteral("offline");
        disconnected.actionId = QStringLiteral("network-down");
        disconnected.parameters = QStringLiteral("state=down");
        config.autoTriggers = {connected, disconnected};

        ap::AutomationTriggerConfig restored;
        QString error;
        QVERIFY2(ap::deserializeAutomationConfig(ap::serializeAutomationConfig(config), restored, error), qPrintable(error));
        QCOMPARE(restored, config);

        ap::AutomationTriggerEngine engine;
        QSignalSpy triggered(&engine, &ap::AutomationTriggerEngine::actionTriggered);
        engine.setConfig(restored);
        QCOMPARE(engine.evaluateNetworkState(false).size(), 0);
        QCOMPARE(engine.evaluateNetworkState(false).size(), 0);
        QCOMPARE(engine.evaluateNetworkState(true).size(), 1);
        QCOMPARE(triggered.size(), 1);
        QCOMPARE(triggered.at(0).at(0).toString(), QStringLiteral("network-up"));
        QCOMPARE(triggered.at(0).at(2).toString(), QStringLiteral("networkConnected"));
        QCOMPARE(engine.evaluateNetworkState(true).size(), 0);
        QCOMPARE(engine.evaluateNetworkState(false).size(), 1);
        QCOMPARE(triggered.size(), 2);
        QCOMPARE(triggered.at(1).at(0).toString(), QStringLiteral("network-down"));
        QCOMPARE(triggered.at(1).at(1).toString(), QStringLiteral("state=down"));
        QCOMPARE(triggered.at(1).at(2).toString(), QStringLiteral("networkDisconnected"));
    }
    void automationTriggerEngineHandlesWindowsSystemEvents()
    {
        ap::AutomationTriggerConfig config;
        ap::AutoTriggerRule switchRule;
        switchRule.id = QStringLiteral("session-switch");
        switchRule.kind = ap::AutoTriggerKind::SessionSwitch;
        switchRule.matchTarget = QStringLiteral("sessionLock");
        switchRule.actionId = QStringLiteral("session-any");
        ap::AutoTriggerRule lockRule;
        lockRule.id = QStringLiteral("session-lock");
        lockRule.kind = ap::AutoTriggerKind::SessionLock;
        lockRule.actionId = QStringLiteral("lock-action");
        ap::AutoTriggerRule resumeRule;
        resumeRule.id = QStringLiteral("power-resume");
        resumeRule.kind = ap::AutoTriggerKind::PowerResume;
        resumeRule.actionId = QStringLiteral("resume-action");
        ap::AutoTriggerRule displayRule;
        displayRule.id = QStringLiteral("display-change");
        displayRule.kind = ap::AutoTriggerKind::DisplaySettingsChanged;
        displayRule.actionId = QStringLiteral("display-action");
        config.autoTriggers = {switchRule, lockRule, resumeRule, displayRule};

        ap::AutomationTriggerConfig restored;
        QString error;
        QVERIFY2(ap::deserializeAutomationConfig(ap::serializeAutomationConfig(config), restored, error), qPrintable(error));
        QCOMPARE(restored, config);

        ap::AutomationTriggerEngine engine;
        QSignalSpy triggered(&engine, &ap::AutomationTriggerEngine::actionTriggered);
        engine.setConfig(restored);
        QCOMPARE(engine.evaluateSystemEvent(QStringLiteral("sessionLock"), QStringLiteral("7")).size(), 2);
        QCOMPARE(triggered.size(), 2);
        QCOMPARE(triggered.at(0).at(0).toString(), QStringLiteral("session-any"));
        QCOMPARE(triggered.at(0).at(2).toString(), QStringLiteral("sessionLock:7"));
        QCOMPARE(triggered.at(1).at(0).toString(), QStringLiteral("lock-action"));
        QCOMPARE(engine.evaluateSystemEvent(QStringLiteral("powerResume")).size(), 1);
        QCOMPARE(engine.evaluateSystemEvent(QStringLiteral("displaySettingsChanged")).size(), 1);
        QCOMPARE(engine.evaluateSystemEvent(QStringLiteral("sessionUnlock"), QStringLiteral("8")).size(), 0);
    }
    void textCommandsMatchDelimitersCaptureParametersAndPreserveLegacyRules()
    {
        ap::AutomationTriggerConfig config;
        ap::TextCommandRule rule;
        rule.id = "capture";
        rule.keyword = QStringLiteral(R"(#([A-Z]+)([+&]\d+))");
        rule.regularExpression = true;
        rule.actionId = "action";
        rule.triggerKey = "Tab";
        rule.processFilter = "NOTEPAD.EXE";
        rule.replacementText = "[{$1}]";
        rule.parameters = "label={$1}&value={$2}&full={$0}";
        rule.description = QStringLiteral("测试指令");
        rule.group = QStringLiteral("编辑");
        QVERIFY(ap::validateTextCommand(rule).isEmpty());
        config.textCommands = {rule};

        ap::AutomationTriggerEngine engine;
        QSignalSpy fired(&engine, &ap::AutomationTriggerEngine::actionTriggered);
        ap::TextCommandMatch match;
        const auto type = [&](const QString& input, const QString& process = "notepad") {
            for (const auto ch : input) {
                if (engine.feedTypedChar(ch, process, match, false)) return true;
            }
            return false;
        };
        ap::AutomationTriggerConfig loaded;
        QString error;
        QVERIFY(ap::deserializeAutomationConfig(ap::serializeAutomationConfig(config), loaded, error));
        QCOMPARE(loaded, config);
        engine.setConfig(loaded);
        QVERIFY(!type("prefix #test+42"));
        QVERIFY(type("\t"));
        QCOMPARE(match.matchedText, QStringLiteral("#test+42"));
        QCOMPARE(match.eraseLength, 8);
        QCOMPARE(match.replacementText, QStringLiteral("[test]"));
        QCOMPARE(match.parameters, QStringLiteral("label=test&value=%2B42&full=%23test%2B42"));
        QCOMPARE(fired.size(), 0);
        engine.dispatchTextCommand(match);
        QCOMPARE(fired.size(), 1);
        QCOMPARE(fired.at(0).at(1).toString(), match.parameters);

        QVERIFY(!type("#test+42\t", "word"));
        QVERIFY(!type("#test+42"));
        QVERIFY(!type("\n"));
        QVERIFY(!type("\t"));
        QVERIFY(!type("#test+42"));
        QVERIFY(!type("\t", "word"));
        QVERIFY(!type("\t"));
        QVERIFY(!type("#test+42"));
        engine.setConfig(config);
        QVERIFY(!type("\t"));

        rule.triggerKey = "Enter";
        rule.passFirstCaptureAsParameter = true;
        rule.caseSensitive = true;
        config.textCommands = {rule};
        engine.setConfig(config);
        QVERIFY(!type("#test+42\n"));
        QVERIFY(type("#TEST&3\n"));
        QCOMPARE(match.parameters, QStringLiteral("TEST"));
        rule.parameters = "*NULL*";
        rule.triggerKey = "Space";
        config.textCommands = {rule};
        engine.setConfig(config);
        QVERIFY(type("#TEST&3 "));
        QVERIFY(match.parameters.isEmpty());

        rule.keyword = "(";
        QVERIFY(!ap::validateTextCommand(rule).isEmpty());
        rule.keyword = ".*?";
        rule.passFirstCaptureAsParameter = false;
        config.textCommands = {rule};
        engine.setConfig(config);
        QVERIFY(!type(" "));

        const QJsonObject legacy{{"textCommands", QJsonArray{QJsonObject{
            {"id", "old"}, {"keyword", " ;old"}, {"actionId", "action"}, {"replacementText", " expanded "}
        }}}};
        QVERIFY(ap::deserializeAutomationConfig(legacy, loaded, error));
        QVERIFY(loaded.textCommands.first().triggerKey.isEmpty());
        QVERIFY(loaded.textCommands.first().description.isEmpty());
        QVERIFY(loaded.textCommands.first().group.isEmpty());
        engine.setConfig(loaded);
        QVERIFY(type("prefix ;old"));
        QCOMPARE(match.parameters, QStringLiteral(" ;old"));
        QCOMPARE(match.replacementText, QStringLiteral(" expanded "));
    }
    void textCommandLiteralPriority()
    {
        ap::AutomationTriggerEngine engine;
        ap::AutomationTriggerConfig config;
        ap::TextCommandRule pattern;
        pattern.id="pattern";
        pattern.regularExpression=true;
        pattern.keyword=R"(id(\d{2}))";
        pattern.triggerKey="Tab";
        pattern.replacementText="number {$1}";
        pattern.passFirstCaptureAsParameter=true;
        auto fallback=pattern;
        fallback.id="fallback";
        fallback.keyword=R"((id42))";
        ap::TextCommandRule literal;
        literal.id="literal";
        literal.triggerKey="Default";
        literal.keyword="id42";
        literal.replacementText="literal text";
        auto suffix=literal;
        suffix.id="suffix";
        suffix.keyword="42";
        ap::TextCommandMatch match;
        const auto type=[&](const QString& input) {
            for (auto ch:input) if (engine.feedTypedChar(ch,"notepad",match,false)) return true;
            return false;
        };
        config.textCommands={pattern,literal,fallback,suffix};
        engine.setConfig(config);
        QCOMPARE(engine.config().textCommands.first().id,pattern.id);
        QVERIFY(type("prefix ID42\t"));
        QCOMPARE(match.rule.id,literal.id);
        QCOMPARE(match.eraseLength,4);
        QCOMPARE(match.matchedText,QString("ID42"));
        QVERIFY(match.consumesTriggerKey);
        QVERIFY(type("id13\t"));
        QCOMPARE(match.rule.id,pattern.id);
        QCOMPARE(match.parameters,QString("13"));
        QCOMPARE(match.replacementText,QString("number 13"));

        config.textCommands={pattern,suffix,literal};
        engine.setConfig(config);
        QVERIFY(type("id42\t"));
        QCOMPARE(match.rule.id,suffix.id);
        QCOMPARE(match.eraseLength,2);
        literal.caseSensitive=true;
        config.textCommands={pattern,fallback,literal};
        engine.setConfig(config);
        QVERIFY(type("ID42\t"));
        QCOMPARE(match.rule.id,pattern.id);
        QCOMPARE(match.parameters,QString("42"));
        literal.processFilter="code.exe";
        config.textCommands={fallback,pattern,literal};
        engine.setConfig(config);
        QVERIFY(type("id42\t"));
        QCOMPARE(match.rule.id,fallback.id);
        literal.processFilter.clear();
        literal.enabled=false;
        config.textCommands={pattern,literal};
        engine.setConfig(config);
        QVERIFY(type("id42\t"));
        QCOMPARE(match.rule.id,pattern.id);

        literal.enabled=true;
        literal.triggerKey="Enter";
        config.textCommands={pattern,literal};
        engine.setConfig(config);
        QVERIFY(type("id42\t"));
        QCOMPARE(match.rule.id,pattern.id);
        QVERIFY(type("id42\n"));
        QCOMPARE(match.rule.id,literal.id);
        literal.triggerKey.clear();
        pattern.triggerKey.clear();
        config.textCommands={pattern,literal};
        engine.setConfig(config);
        QVERIFY(type("id42"));
        QCOMPARE(match.rule.id,literal.id);
        QVERIFY(!match.consumesTriggerKey);
        engine.setConfig({});
        QVERIFY(!type("id42\t"));
    }
    void textCommandPackagesRoundTripAndRejectMalformedInput()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto path = directory.filePath(QStringLiteral("规则.aptext.json"));
        ap::TextCommandRule rule;
        rule.id = "first";
        rule.keyword = ";test";
        rule.triggerKey = "Default";
        rule.processFilter = "notepad.exe";
        rule.group = QStringLiteral("示例");
        rule.description = QStringLiteral("多行内容");
        rule.replacementText = QStringLiteral("  第一行\n第二行  ");
        auto variant = rule;
        variant.id = "second";
        variant.imeBackspace = false;
        variant.keyword = ";TEST";
        variant.triggerKey = "Enter";
        variant.processFilter = "Notepad";
        const QVector<ap::TextCommandRule> expected{rule, variant};
        QVector<ap::TextCommandRule> restored;
        QString error;
        QVERIFY2(ap::saveTextCommandPackage(path, expected, error), qPrintable(error));
        QVERIFY2(ap::loadTextCommandPackage(path, restored, error), qPrintable(error));
        QCOMPARE(restored, expected);
        QVERIFY(ap::textCommandConflicts(rule, variant, "Enter"));
        QVERIFY(!ap::textCommandConflicts(rule, variant, "Tab"));
        variant.processFilter = "word.exe";
        QVERIFY(!ap::textCommandConflicts(rule, variant, "Enter"));
        variant.processFilter.clear();
        QVERIFY(ap::textCommandConflicts(rule, variant, "Enter"));
        QVERIFY(!ap::saveTextCommandPackage(path, {}, error));
        QVERIFY(ap::loadTextCommandPackage(path, restored, error));
        QCOMPARE(restored, expected);
        const auto overwrite = [&](const QByteArray& data) {
            QFile file(path);
            return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(data) == data.size();
        };
        QVERIFY(overwrite(R"({"format":"actionpanel.text-commands","version":2,"textCommands":[{"keyword":"abc"}]})"));
        QVERIFY(!ap::loadTextCommandPackage(path, restored, error));
        QCOMPARE(restored, expected);
        QVERIFY(overwrite(R"({"format":"actionpanel.text-commands","version":1,"textCommands":[{"keyword":"abc","enabled":"false"}]})"));
        QVERIFY(!ap::loadTextCommandPackage(path, restored, error));
        QCOMPARE(restored, expected);
        QVERIFY(overwrite(R"({"format":"actionpanel.text-commands","version":1,"textCommands":[{"keyword":"abc","imeBackspace":"false"}]})"));
        QVERIFY(!ap::loadTextCommandPackage(path, restored, error));
        QCOMPARE(restored, expected);
        const QJsonObject invalidPattern{{"format", "actionpanel.text-commands"}, {"version", 1},
            {"textCommands", QJsonArray{QJsonObject{{"keyword", "("}, {"regularExpression", true}}}}};
        QVERIFY(overwrite(QJsonDocument(invalidPattern).toJson()));
        QVERIFY(!ap::loadTextCommandPackage(path, restored, error));
        QCOMPARE(restored, expected);
        QVERIFY(overwrite(QByteArray(2 * 1024 * 1024 + 1, ' ')));
        QVERIFY(!ap::loadTextCommandPackage(path, restored, error));
        QCOMPARE(restored, expected);
    }
    void textCommandShortcutValidatesAndMatchesWithoutAnAction()
    {
        ap::TextCommandRule rule;
        rule.id = "shortcut";
        rule.keyword = "bold";
        rule.triggerKey = "Tab";
        rule.shortcut = "Ctrl+B";
        QVERIFY(ap::validateTextCommand(rule).isEmpty());
        auto bad = rule;
        bad.shortcut = "not-a-key";
        QVERIFY(!ap::validateTextCommand(bad).isEmpty());
        bad = rule;
        bad.actionId = "some-action";
        QVERIFY(!ap::validateTextCommand(bad).isEmpty());
        bad = rule;
        bad.replacementText = "text";
        QVERIFY(!ap::validateTextCommand(bad).isEmpty());
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QString error;
        const auto file = directory.filePath("shortcut.aptext.json");
        QVERIFY2(ap::saveTextCommandPackage(file, {rule}, error), qPrintable(error));
        QVector<ap::TextCommandRule> rules;
        QVERIFY2(ap::loadTextCommandPackage(file, rules, error), qPrintable(error));
        QCOMPARE(rules, QVector<ap::TextCommandRule>{rule});
        ap::AutomationTriggerConfig config;
        config.textCommands = rules;
        ap::AutomationTriggerEngine engine;
        engine.setConfig(config);
        QSignalSpy actions(&engine, &ap::AutomationTriggerEngine::actionTriggered);
        ap::TextCommandMatch match;
        for (const auto ch : rule.keyword)
            QVERIFY(!engine.feedTypedChar(ch, "notepad.exe", match));
        QVERIFY(engine.feedTypedChar(QLatin1Char('\t'), "notepad.exe", match));
        QCOMPARE(match.rule.shortcut, rule.shortcut);
        QCOMPARE(match.eraseLength, 4);
        QVERIFY(match.consumesTriggerKey);
        QCOMPARE(actions.size(), 0);
    }
    void textCommandKeystrokeInputValidatesMatchesAndRoundTrips()
    {
        ap::TextCommandRule rule;
        rule.id = QStringLiteral("keystroke-input");
        rule.keyword = QStringLiteral("heading");
        rule.triggerKey = QStringLiteral("Tab");
        rule.inputScript = QStringLiteral("^b{ENTER}");
        QVERIFY(ap::validateTextCommand(rule).isEmpty());
        auto invalid = rule;
        invalid.inputScript = QStringLiteral("^{ENTER}");
        QVERIFY(ap::validateTextCommand(invalid).isEmpty());
        invalid.inputScript = QStringLiteral("{HOME}+{END}");
        QVERIFY(ap::validateTextCommand(invalid).isEmpty());
        invalid.inputScript = QStringLiteral("FILE:   ");
        QVERIFY(!ap::validateTextCommand(invalid).isEmpty());
        invalid.inputScript = QStringLiteral("file:later.txt");
        QVERIFY(ap::validateTextCommand(invalid).isEmpty());
        invalid.inputScript = QStringLiteral("{LEFT 0}");
        QVERIFY(!ap::validateTextCommand(invalid).isEmpty());
        invalid.inputScript = QStringLiteral("^{ENTER");
        QVERIFY(!ap::validateTextCommand(invalid).isEmpty());
        invalid = rule;
        invalid.shortcut = QStringLiteral("Ctrl+B");
        QVERIFY(!ap::validateTextCommand(invalid).isEmpty());
        invalid = rule;
        invalid.actionId = QStringLiteral("action");
        QVERIFY(!ap::validateTextCommand(invalid).isEmpty());

        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QString error;
        const auto path = directory.filePath(QStringLiteral("keystrokes.aptext.json"));
        QVERIFY2(ap::saveTextCommandPackage(path, {rule}, error), qPrintable(error));
        QVector<ap::TextCommandRule> restored;
        QVERIFY2(ap::loadTextCommandPackage(path, restored, error), qPrintable(error));
        QCOMPARE(restored, QVector<ap::TextCommandRule>{rule});

        ap::AutomationTriggerConfig config;
        config.textCommands = restored;
        auto badRule = ap::serializeAutomationConfig(config)["textCommands"].toArray().first().toObject();
        badRule["inputScript"] = false;
        QVERIFY(!ap::deserializeAutomationConfig({{"textCommands", QJsonArray{badRule}}}, config, error));
        QCOMPARE(config.textCommands, restored);
        ap::AutomationTriggerEngine engine;
        engine.setConfig(config);
        ap::TextCommandMatch match;
        for (const auto character : rule.keyword)
            QVERIFY(!engine.feedTypedChar(character, QStringLiteral("editor.exe"), match));
        QVERIFY(engine.feedTypedChar(QLatin1Char('\t'), QStringLiteral("editor.exe"), match));
        QCOMPARE(match.rule.inputScript, rule.inputScript);
        QCOMPARE(match.eraseLength, rule.keyword.size());
        QVERIFY(match.consumesTriggerKey);
    }
    void textCommandQuickOperationsMatchAndRoundTrip()
    {
        using Type = ap::QuickActionType;
        const QVector<ap::QuickAction> actions{
            {Type::InputText, "  {0:yyyy-MM-dd}  ", {}},
            {Type::PasteText, "line 1\n{cliptext}", {}},
            {Type::PasteHtml, "<b>example</b>", {}},
            {Type::InputScript, "input:ok\ndelay:5\nhotkey:End", {}},
            {Type::Operation, "quicker_show_search", "preset"},
            {Type::InputRecord, "0;KP;F1;\n10;MC;Left,,,1;", {}},
            {Type::RunOrOpen, "https://example.org", {}}
        };
        QCOMPARE(ap::textCommandOperationTypes().size(), actions.size());
        ap::AutomationTriggerConfig config;
        for (const auto& operation : actions) {
            ap::TextCommandRule rule;
            rule.id = rule.keyword = ap::quickActionTypeKey(operation.type);
            rule.triggerKey = "Default";
            rule.operation = operation;
            QVERIFY2(ap::validateTextCommand(rule).isEmpty(), qPrintable(ap::validateTextCommand(rule)));
            config.textCommands.append(rule);
            rule.shortcut = "Ctrl+B";
            QVERIFY(!ap::validateTextCommand(rule).isEmpty());
        }
        auto invalid = config.textCommands.first();
        invalid.operation = {Type::InputScript, "keydown:Shift", {}};
        QVERIFY(!ap::validateTextCommand(invalid).isEmpty());
        invalid.operation = {Type::Operation, "unknown", {}};
        QVERIFY(!ap::validateTextCommand(invalid).isEmpty());
        invalid.operation = {Type::InheritGlobal, {}, {}};
        QVERIFY(!ap::validateTextCommand(invalid).isEmpty());
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto file = directory.filePath("operations.aptext.json");
        QString error;
        QVERIFY2(ap::saveTextCommandPackage(file, config.textCommands, error), qPrintable(error));
        QVector<ap::TextCommandRule> rules;
        QVERIFY2(ap::loadTextCommandPackage(file, rules, error), qPrintable(error));
        QCOMPARE(rules, config.textCommands);
        auto malformed = ap::serializeAutomationConfig(config)["textCommands"].toArray().first().toObject();
        malformed["operation"] = "pasteText";
        QVERIFY(!ap::deserializeAutomationConfig({{"textCommands", QJsonArray{malformed}}}, config, error));
        QCOMPARE(config.textCommands, rules);
        ap::AutomationTriggerEngine engine;
        engine.setConfig(config);
        QSignalSpy triggered(&engine, &ap::AutomationTriggerEngine::actionTriggered);
        for (const auto& rule : rules) {
            ap::TextCommandMatch match;
            for (const auto ch : rule.keyword) QVERIFY(!engine.feedTypedChar(ch, "editor.exe", match));
            QVERIFY(engine.feedTypedChar('\t', "editor.exe", match));
            QCOMPARE(match.rule.operation, rule.operation);
            QCOMPARE(match.eraseLength, rule.keyword.size());
            QVERIFY(match.consumesTriggerKey);
        }
        QCOMPARE(triggered.size(), 0);
    }
    void textCommandImeOptionPreservesBackspaceAndSelectsEscape()
    {
        using ap::platform::TextErase;
        using ap::platform::textCommandEraseMode;
        QCOMPARE(textCommandEraseMode(true, true), TextErase::Backspace);
        QCOMPARE(textCommandEraseMode(true, std::nullopt), TextErase::Backspace);
        QCOMPARE(textCommandEraseMode(false, false), TextErase::Backspace);
        QCOMPARE(textCommandEraseMode(false, true), TextErase::Escape);
        QCOMPARE(textCommandEraseMode(false, std::nullopt), TextErase::Cancel);
        const QJsonObject old{{"textCommands", QJsonArray{QJsonObject{
            {"keyword", "abc"}, {"replacementText", "replaced"}}}}};
        ap::AutomationTriggerConfig config;
        QString error;
        QVERIFY(ap::deserializeAutomationConfig(old, config, error));
        QVERIFY(config.textCommands.first().imeBackspace);
        config.textCommands[0].imeBackspace = false;
        ap::AutomationTriggerConfig restored;
        QVERIFY(ap::deserializeAutomationConfig(ap::serializeAutomationConfig(config), restored, error));
        QCOMPARE(restored, config);
        ap::AutomationTriggerEngine engine;
        engine.setConfig(restored);
        ap::TextCommandMatch match;
        QVERIFY(!engine.feedTypedChar(QLatin1Char('a'), "notepad.exe", match, false));
        QVERIFY(!engine.feedTypedChar(QLatin1Char('b'), "notepad.exe", match, false));
        QVERIFY(engine.feedTypedChar(QLatin1Char('c'), "notepad.exe", match, false));
        QVERIFY(!match.rule.imeBackspace);
    }
    void textCommandSingleKeysMatchBeforeUpdatingBuffer()
    {
        ap::TextCommandRule rule;
        rule.id = "single-key";
        rule.keyword = "go";
        rule.replacementText = "done";
        rule.triggerKey = "Default";
        ap::AutomationTriggerConfig config;
        config.textCommandDefaultKey = "F8";
        config.textCommands = {rule};
        ap::AutomationTriggerConfig restored;
        QString error;
        QVERIFY(ap::deserializeAutomationConfig(ap::serializeAutomationConfig(config), restored, error));
        QCOMPARE(restored, config);
        QCOMPARE(ap::normalizeTextCommandTriggerKey(" oemsemicolon "), QStringLiteral("OemSemicolon"));
        QCOMPARE(ap::normalizeTextCommandTriggerKey("f8"), QStringLiteral("F8"));
        QVERIFY(ap::normalizeTextCommandTriggerKey("Ctrl+F8").isEmpty());
        QVERIFY(ap::normalizeTextCommandTriggerKey("Backspace").isEmpty());
        QVERIFY(ap::normalizeTextCommandTriggerKey("VK_10").isEmpty());
        ap::AutomationTriggerEngine engine;
        ap::TextCommandMatch match;
        const QString process = "notepad.exe";
        const auto type = [&] {
            for (const auto ch : QStringLiteral("go"))
                QVERIFY(!engine.feedTypedChar(ch, process, match, false));
        };
        engine.setConfig(restored);
        type();
        QVERIFY(engine.feedTextCommandKey({}, "F8", process, match, false));
        QVERIFY(match.consumesTriggerKey);
        QCOMPARE(match.eraseLength, 2);
        QVERIFY(!engine.feedTextCommandKey({}, "F8", process, match, false));
        type();
        QVERIFY(!engine.feedTextCommandKey({}, "F8", "other.exe", match, false));
        config.textCommands[0].triggerKey = "OemSemicolon";
        engine.setConfig(config);
        type();
        QVERIFY(engine.feedTextCommandKey(QLatin1Char(';'), "OemSemicolon", process, match, false));
        QCOMPARE(match.matchedText, QStringLiteral("go"));
        type();
        QVERIFY(!engine.feedTextCommandKey(QLatin1Char(';'), {}, process, match, false));
        QVERIFY(!engine.feedTextCommandKey(QLatin1Char(';'), "OemSemicolon", process, match, false));
    }
    void textCommandDefaultsExclusionsAndGlobalToggle()
    {
        ap::AutomationTriggerConfig config;
        config.textCommandDefaultKey = QStringLiteral("Enter");
        config.textCommandExcludedProcesses = QStringLiteral("  NOTEPAD.exe; WordPad ;");
        ap::TextCommandRule rule;
        rule.id = "default";
        rule.keyword = "aa";
        rule.replacementText = "expanded";
        rule.triggerKey = "Default";
        config.textCommands = {rule};
        rule.id = "explicit";
        rule.keyword = "bb";
        rule.triggerKey = "Space";
        config.textCommands.append(rule);
        rule.id = "immediate";
        rule.keyword = "cc";
        rule.triggerKey.clear();
        config.textCommands.append(rule);

        ap::AutomationTriggerConfig loaded;
        QString error;
        QVERIFY(ap::deserializeAutomationConfig(ap::serializeAutomationConfig(config), loaded, error));
        QCOMPARE(loaded, config);
        ap::AutomationTriggerEngine engine;
        engine.setConfig(loaded);
        ap::TextCommandMatch match;
        const auto type = [&](const QString& text, const QString& process = "editor.exe") {
            for (const auto ch : text)
                if (engine.feedTypedChar(ch, process, match)) return true;
            return false;
        };
        QVERIFY(!type("aa\n", "notepad"));
        QVERIFY(!type("aa\n", {}));
        QVERIFY(!type("aa\t"));
        QVERIFY(type("aa\n"));
        QCOMPARE(match.rule.id, QStringLiteral("default"));
        QVERIFY(match.consumesTriggerKey);
        QVERIFY(type("bb "));
        QCOMPARE(match.rule.id, QStringLiteral("explicit"));
        QVERIFY(match.consumesTriggerKey);
        QVERIFY(type("cc"));
        QVERIFY(!match.consumesTriggerKey);
        QVERIFY(!type("a"));
        config.textCommandsEnabled = false;
        QVERIFY(ap::deserializeAutomationConfig(ap::serializeAutomationConfig(config), loaded, error));
        QCOMPARE(loaded, config);
        engine.setConfig(loaded);
        QVERIFY(!type("aa\n"));
        QVERIFY(!type("cc"));
        config.textCommandsEnabled = true;
        config.textCommandDefaultKey = QStringLiteral("Tab");
        engine.setConfig(config);
        QVERIFY(!type("a\t"));
        QVERIFY(type("aa\t"));
        QVERIFY(type("bb "));
    }
    void automationTriggerEngineWatchesCreatedReplacedAndModifiedFiles()
    {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const QString targetPath = folder.filePath(QStringLiteral("nested/deeper/watch-target.txt"));
        const QString siblingPath = folder.filePath(QStringLiteral("nested/deeper/unrelated.txt"));

        ap::AutomationTriggerConfig config;
        ap::AutoTriggerRule rule;
        rule.id = QStringLiteral("file-watch");
        rule.name = QStringLiteral("Watch target");
        rule.kind = ap::AutoTriggerKind::FileModified;
        rule.matchTarget = targetPath;
        rule.actionId = QStringLiteral("watch-action");
        config.autoTriggers.append(rule);

        ap::AutomationTriggerEngine engine;
        engine.setConfig(config);
        QSignalSpy triggered(&engine, &ap::AutomationTriggerEngine::actionTriggered);

        // Missing parent folders are tracked from the nearest existing
        // ancestor until the target's actual directory becomes watchable.
        QVERIFY(QDir().mkpath(folder.filePath(QStringLiteral("nested/deeper"))));
        QTest::qWait(100);

        // A target that does not exist when the configuration is loaded must
        // still trigger when it is first created in its watched parent folder.
        QFile target(targetPath);
        QVERIFY(target.open(QIODevice::WriteOnly));
        QCOMPARE(target.write("one"), qint64(3));
        target.close();
        QTRY_COMPARE_WITH_TIMEOUT(triggered.size(), 1, 2000);
        QCOMPARE(triggered.takeFirst().at(0).toString(), QStringLiteral("watch-action"));

        // Sibling changes must not be reported as modifications of this file.
        QFile sibling(siblingPath);
        QVERIFY(sibling.open(QIODevice::WriteOnly));
        QCOMPARE(sibling.write("sibling"), qint64(7));
        sibling.close();
        QTest::qWait(100);
        QCOMPARE(triggered.size(), 0);

        // Existing-file writes and deletion/recreation both remain observable.
        QVERIFY(target.open(QIODevice::Append));
        QCOMPARE(target.write("-updated"), qint64(8));
        target.close();
        QTRY_COMPARE_WITH_TIMEOUT(triggered.size(), 1, 2000);
        triggered.clear();

        QVERIFY(QFile::remove(targetPath));
        QTRY_COMPARE_WITH_TIMEOUT(triggered.size(), 1, 2000);
        triggered.clear();
        QVERIFY(target.open(QIODevice::WriteOnly));
        QCOMPARE(target.write("recreated-with-new-size"), qint64(23));
        target.close();
        QTRY_COMPARE_WITH_TIMEOUT(triggered.size(), 1, 2000);
    }
    void automationTriggerEngineWatchesDirectoryTargets()
    {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const QString watchedDirectory = folder.filePath(QStringLiteral("watched-directory"));
        ap::AutomationTriggerConfig config;
        ap::AutoTriggerRule rule;
        rule.id = QStringLiteral("directory-watch");
        rule.name = QStringLiteral("Watch directory");
        rule.kind = ap::AutoTriggerKind::FileModified;
        rule.matchTarget = watchedDirectory;
        rule.actionId = QStringLiteral("directory-action");
        config.autoTriggers.append(rule);

        ap::AutomationTriggerEngine engine;
        engine.setConfig(config);
        QSignalSpy triggered(&engine, &ap::AutomationTriggerEngine::actionTriggered);

        QVERIFY(QDir().mkpath(watchedDirectory));
        QTRY_COMPARE_WITH_TIMEOUT(triggered.size(), 1, 2000);
        QCOMPARE(triggered.takeFirst().at(0).toString(), QStringLiteral("directory-action"));

        QFile child(QDir(watchedDirectory).filePath(QStringLiteral("new-file.txt")));
        QVERIFY(child.open(QIODevice::WriteOnly));
        QCOMPARE(child.write("created"), qint64(7));
        child.close();
        QTRY_COMPARE_WITH_TIMEOUT(triggered.size(), 1, 2000);
        QCOMPARE(triggered.takeFirst().at(0).toString(), QStringLiteral("directory-action"));
    }
    void maintenanceBackupRecycleBinPackagesAndStartupWorkEndToEnd()
    {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const QString configPath = folder.filePath(QStringLiteral("config.json"));
        const QString backupDir = folder.filePath(QStringLiteral("backups"));
        const QString recycleDir = folder.filePath(QStringLiteral("recycle"));

        auto doc = ap::starterDocument();
        doc.actions[0].title = QStringLiteral("初始动作V1");
        QString error;
        ap::ActionStore store(configPath);
        QVERIFY2(store.save(doc, error), qPrintable(error));

        // 1. BackupManager: create, prune maxKeep=2, modify config, restore + .pre-restore.bak
        QString b1, b2, b3;
        QVERIFY2(ap::BackupManager::createBackup(configPath, backupDir, QStringLiteral("v1"), b1, error, 2), qPrintable(error));
        QTest::qWait(15);
        doc.actions[0].title = QStringLiteral("修改动作V2");
        QVERIFY(store.save(doc, error));
        QVERIFY2(ap::BackupManager::createBackup(configPath, backupDir, QStringLiteral("v2"), b2, error, 2), qPrintable(error));
        QTest::qWait(15);
        QVERIFY2(ap::BackupManager::createBackup(configPath, backupDir, QStringLiteral("v3"), b3, error, 2), qPrintable(error));
        const auto backups = ap::BackupManager::listBackups(backupDir);
        QCOMPARE(backups.size(), 2);
        QVERIFY(!backups[0].sha256.isEmpty());

        doc.actions[0].title = QStringLiteral("待覆盖V4");
        QVERIFY(store.save(doc, error));
        QVERIFY2(ap::BackupManager::restoreBackup(b2, configPath, error), qPrintable(error));
        QVERIFY(QFileInfo::exists(configPath + QStringLiteral(".pre-restore.bak")));
        ap::Document restoredDoc;
        QVERIFY(store.load(restoredDoc, error));
        QCOMPARE(restoredDoc.actions[0].title, QStringLiteral("修改动作V2"));

        // 2. ActionRecycleBin: move, list, restore with ID collision rename, purgeAll
        const ap::Action victim = restoredDoc.actions[0];
        QString trashFile;
        QVERIFY2(ap::ActionRecycleBin::moveToRecycleBin(recycleDir, victim, QStringLiteral("page-1"), trashFile, error), qPrintable(error));
        const auto recycled = ap::ActionRecycleBin::listRecycled(recycleDir);
        QCOMPARE(recycled.size(), 1);
        QCOMPARE(recycled[0].action.title, victim.title);
        QString restoredId;
        QVERIFY2(ap::ActionRecycleBin::restoreRecycled(trashFile, restoredDoc, restoredId, error), qPrintable(error));
        QVERIFY(!restoredId.isEmpty());
        QVERIFY(restoredId != victim.id); // original ID still exists in restoredDoc
        QVERIFY(ap::findAction(restoredDoc, restoredId) != nullptr);
        QVERIFY2(ap::ActionRecycleBin::moveToRecycleBin(recycleDir, victim, QStringLiteral("page-1"), trashFile, error), qPrintable(error));
        QVERIFY2(ap::ActionRecycleBin::purgeAll(recycleDir, error), qPrintable(error));
        QCOMPARE(ap::ActionRecycleBin::listRecycled(recycleDir).size(), 0);

        // 3. ActionPackageManager: export, tamper rejection, Rename / Skip / Overwrite policies
        const QString pkgPath = folder.filePath(QStringLiteral("bundle.apkg.json"));
        ap::ActionPackageMeta meta{QStringLiteral("效率包"), QStringLiteral("ActionPanel"), QStringLiteral("1.2.0"), QStringLiteral("测试导出")};
        QVector<ap::Action> toExport{restoredDoc.actions[0]};
        toExport[0].title = QStringLiteral("包内动作");
        QVERIFY2(ap::ActionPackageManager::exportPackage(toExport, pkgPath, meta, error), qPrintable(error));

        // Tamper test
        const QString tamperedPath = folder.filePath(QStringLiteral("tampered.apkg.json"));
        {
            QFile src(pkgPath); QVERIFY(src.open(QIODevice::ReadOnly));
            QByteArray raw = src.readAll();
            raw.replace("包内动作", "篡改动作");
            QFile dst(tamperedPath); QVERIFY(dst.open(QIODevice::WriteOnly));
            dst.write(raw);
        }
        QStringList importedIds;
        QVERIFY(!ap::ActionPackageManager::importPackage(tamperedPath, restoredDoc, ap::PackageConflictPolicy::Rename, importedIds, nullptr, error));

        // Valid import: Skip
        ap::ActionPackageMeta parsedMeta;
        QVERIFY2(ap::ActionPackageManager::importPackage(pkgPath, restoredDoc, ap::PackageConflictPolicy::Skip, importedIds, &parsedMeta, error), qPrintable(error));
        QCOMPARE(parsedMeta.name, QStringLiteral("效率包"));
        QCOMPARE(importedIds.size(), 0);

        // Valid import: Rename
        QVERIFY2(ap::ActionPackageManager::importPackage(pkgPath, restoredDoc, ap::PackageConflictPolicy::Rename, importedIds, nullptr, error), qPrintable(error));
        QCOMPARE(importedIds.size(), 1);
        QVERIFY(importedIds[0] != toExport[0].id);
        QVERIFY(ap::findAction(restoredDoc, importedIds[0])->title.startsWith(QStringLiteral("包内动作")));

        // Valid import: Overwrite
        QVERIFY2(ap::ActionPackageManager::importPackage(pkgPath, restoredDoc, ap::PackageConflictPolicy::Overwrite, importedIds, nullptr, error), qPrintable(error));
        QCOMPARE(importedIds.size(), 1);
        QCOMPARE(importedIds[0], toExport[0].id);
        QCOMPARE(ap::findAction(restoredDoc, toExport[0].id)->title, QStringLiteral("包内动作"));

        // 4. StartupManager: isolated registry key round-trip + cleanup
        const QString testSubKey = QStringLiteral("Software\\ActionPanel\\UnitTestStartup");
        const QString testApp = QStringLiteral("ActionPanelUnitTest");
        QVERIFY2(ap::StartupManager::setAutoStartEnabled(testApp, QStringLiteral("C:\\ActionPanel\\ActionPanel.exe"), true, error, testSubKey), qPrintable(error));
        QVERIFY(ap::StartupManager::isAutoStartEnabled(testApp, testSubKey));
        QVERIFY2(ap::StartupManager::setAutoStartEnabled(testApp, QStringLiteral("C:\\ActionPanel\\ActionPanel.exe"), false, error, testSubKey), qPrintable(error));
        QVERIFY(!ap::StartupManager::isAutoStartEnabled(testApp, testSubKey));
        RegDeleteKeyW(HKEY_CURRENT_USER, reinterpret_cast<LPCWSTR>(testSubKey.utf16()));
    }

    void folderSyncProtectsPullAndDetectsConcurrentEdits()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = dir.filePath("local.json");
        const auto remote = dir.filePath("actions.sync.json");
        const auto backups = dir.filePath("backups");
        using Sync = ap::FolderSyncManager;
        QString error;
        auto doc = ap::starterDocument();
        doc.panel.syncFolder = dir.path();
        ap::ActionStore local(path);
        QVERIFY(local.save(doc, error));
        const auto writeRemote = [&](const QByteArray& bytes) {
            QFile file(remote);
            return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.flush()
                && file.setFileTime(QDateTime::currentDateTimeUtc().addSecs(60), QFileDevice::FileModificationTime);
        };
        const auto readLocal = [&] {
            QFile file(path);
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
        };
        const auto initial = readLocal();
        const auto sync = [&] { return Sync::syncBidirectional(path, dir.path(), error); };
        for (const auto& bad : {QByteArray("{"), QByteArray("{\"version\":1000}"),
                                QByteArray(ap::ActionStore::MaxBytes + 1, 'x')}) {
            QVERIFY(writeRemote(bad));
            QVERIFY(!sync().ok);
            QVERIFY(!error.isEmpty());
            QCOMPARE(readLocal(), initial);
            QVERIFY(!QFileInfo::exists(backups));
        }
        QVERIFY(!Sync::syncBidirectional(dir.filePath("new.json"), dir.path(), error).ok);
        QVERIFY(!QFileInfo::exists(dir.filePath("new.json")));
        auto newer = doc;
        newer.actions[0].title = QStringLiteral("远端修改");
        newer.panel.syncFolder = QStringLiteral("Z:/other");
        QVERIFY(writeRemote(QJsonDocument(ap::serialize(newer)).toJson()));
        QFile blocker(backups);
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        QVERIFY(!sync().ok);
        QVERIFY(error.contains(QStringLiteral("备份")));
        QCOMPARE(readLocal(), initial);
        QVERIFY(blocker.remove());
        const auto pending = Sync::prepare(path, dir.path());
        QCOMPARE(pending.result.direction, QString("pulled"));
        doc.actions[0].title = QStringLiteral("本机新修改");
        QVERIFY(local.save(doc, error));
        QVERIFY(!Sync::finish(path, pending, error).ok);
        ap::Document loaded;
        QVERIFY(local.load(loaded, error));
        QCOMPARE(loaded.actions[0].title, doc.actions[0].title);
        const auto result = sync();
        QVERIFY2(result.ok, qPrintable(error));
        QCOMPARE(result.direction, QString("pulled"));
        QVERIFY(local.load(loaded, error));
        QCOMPARE(loaded.actions[0].title, newer.actions[0].title);
        QCOMPARE(loaded.panel.syncFolder, dir.path());
        const auto entries = ap::BackupManager::listBackups(backups);
        QCOMPARE(entries.size(), 1);
        QVERIFY(ap::ActionStore(entries[0].filePath).load(loaded, error));
        QCOMPARE(loaded.actions[0].title, doc.actions[0].title);
        QCOMPARE(sync().direction, QString("upToDate"));
    }

    void syncHistoryIsBoundedAndPrivateToEachConfiguration()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = dir.filePath("one.json");
        using Sync = ap::FolderSyncManager;
        QString error;
        QVector<ap::SyncRecord> entries;
        for (int i = 0; i < 105; ++i)
            entries.prepend({QDateTime::currentDateTimeUtc(), "failed", QString::number(i)});
        QVERIFY(Sync::saveHistory(path, entries, error));
        const auto history = Sync::history(path, error);
        QCOMPARE(history.size(), Sync::HistoryLimit);
        QCOMPARE(history.first().message, QString("104"));
        QCOMPARE(history.last().message, QString("5"));
        QVERIFY(history.first().failed());
        QVERIFY(Sync::history(dir.filePath("two.json"), error).isEmpty());
        QVERIFY(error.isEmpty());
        QFile file(path + ".sync-history.json");
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("[");
        file.close();
        QVERIFY(Sync::history(path, error).isEmpty());
        QVERIFY(!error.isEmpty());
    }

    void phase1To5EcosystemDebuggerUiaClipboardGridUrlAndDpiWorkEndToEnd()
    {
        QString error;
        // 1. Share code round-trip
        ap::Action act;
        act.id = ap::newId();
        act.title = QStringLiteral("分享测试动作");
        act.icon = QStringLiteral("⚡");
        act.steps = {ap::Step{ap::StepType::Comment, QStringLiteral("hello"), {}, {}}};
        const QString code = ap::ActionShareCodec::encodeAction(act, error);
        QVERIFY2(code.startsWith(QStringLiteral("apshare://v1/")), qPrintable(error));
        ap::Action decoded;
        QVERIFY2(ap::ActionShareCodec::decodeAction(code, decoded, error), qPrintable(error));
        QCOMPARE(decoded.title, act.title);
        QCOMPARE(decoded.steps.size(), 1);
        QVERIFY(!ap::ActionShareCodec::decodeAction(QStringLiteral("apshare://v1/INVALID"), decoded, error));

        // 2. Folder bidirectional sync
        QTemporaryDir syncRoot;
        QVERIFY(syncRoot.isValid());
        const QString localCfg = syncRoot.filePath(QStringLiteral("local/actions.json"));
        const QString syncDir = syncRoot.filePath(QStringLiteral("cloud"));
        QDir().mkpath(QFileInfo(localCfg).absolutePath());
        {
            QFile f(localCfg); QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(R"({"version":4,"actions":[]})");
        }
        auto sr = ap::FolderSyncManager::syncBidirectional(localCfg, syncDir, error);
        QVERIFY2(sr.ok && sr.direction == QStringLiteral("pushed"), qPrintable(error));
        auto sr2 = ap::FolderSyncManager::syncBidirectional(localCfg, syncDir, error);
        QVERIFY2(sr2.ok && sr2.direction == QStringLiteral("upToDate"), qPrintable(error));

        // 3. GitHub UpdateChecker SemVer & JSON parsing
        QCOMPARE(ap::UpdateChecker::compareSemVer(QStringLiteral("0.51.0"), QStringLiteral("v0.60.0")), -1);
        QCOMPARE(ap::UpdateChecker::compareSemVer(QStringLiteral("0.60.0"), QStringLiteral("v0.60.0")), 0);
        ap::UpdateInfo uinfo;
        const QByteArray fakeRelease = R"({"tag_name":"v0.60.0","html_url":"https://github.com/jettcck/ActionPanel/releases/tag/v0.60.0","body":"notes","assets":[{"name":"ActionPanel-0.60.0-win-x64.zip","browser_download_url":"https://example.com/app.zip"}]})";
        QVERIFY2(ap::UpdateChecker::parseGitHubReleaseJson(fakeRelease, QStringLiteral("0.51.0"), uinfo, error), qPrintable(error));
        QVERIFY(uinfo.updateAvailable);
        QCOMPARE(uinfo.downloadUrl, QStringLiteral("https://example.com/app.zip"));

        // 4. RemoteDashboardServer HTTP API + token auth
        ap::RemoteDashboardServer dash;
        QString triggeredId;
        dash.setActionsProvider([&] { return QVector<ap::Action>{act}; });
        dash.setTriggerCallback([&](const QString& id, const QString&, QString&) { triggeredId = id; return true; });
        QVERIFY2(dash.start(0, QStringLiteral("sec123"), error, QHostAddress::LocalHost), qPrintable(error));
        {
            QTcpSocket client;
            client.connectToHost(QHostAddress::LocalHost, dash.port());
            QElapsedTimer ct; ct.start();
            while (client.state() != QAbstractSocket::ConnectedState && ct.elapsed() < 2000)
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            QCOMPARE(client.state(), QAbstractSocket::ConnectedState);
            client.write("GET /api/actions?token=sec123 HTTP/1.1\r\nHost: localhost\r\n\r\n");
            client.flush();
            QByteArray resp;
            QElapsedTimer t; t.start();
            while (t.elapsed() < 2000 && !resp.contains("分享测试动作")) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
                if (client.bytesAvailable() > 0) resp.append(client.readAll());
            }
            QVERIFY(resp.contains("200 OK"));
            QVERIFY(resp.contains("分享测试动作"));
        }
        {
            QTcpSocket client;
            client.connectToHost(QHostAddress::LocalHost, dash.port());
            QElapsedTimer ct; ct.start();
            while (client.state() != QAbstractSocket::ConnectedState && ct.elapsed() < 2000)
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            QCOMPARE(client.state(), QAbstractSocket::ConnectedState);
            const QByteArray body = QStringLiteral(R"({"actionId":"%1"})").arg(act.id).toUtf8();
            client.write("POST /api/trigger?token=sec123 HTTP/1.1\r\nHost: localhost\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
            client.flush();
            QByteArray resp;
            QElapsedTimer t; t.start();
            while (t.elapsed() < 2000 && !resp.contains("\"ok\":true")) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
                if (client.bytesAvailable() > 0) resp.append(client.readAll());
            }
            QCOMPARE(triggeredId, act.id);
        }
        dash.stop();

        // 5. CustomForm headless + Parallel Group execution + Breakpoints
        ap::ExecutionContext ctx;
        QVERIFY(ctx.initialize({{"formDict", ap::VariableType::Dictionary, {}, {}}, {"ok", ap::VariableType::Boolean, "false", {}}}, error));
        ap::Step formStep;
        formStep.type = ap::StepType::CustomForm;
        formStep.parameters = {
            {"title", "TestForm"},
            {"fieldsJson", R"([{"name":"user","type":"text","default":"alice"},{"name":"age","type":"number","default":28},{"name":"agree","type":"checkbox","default":true}])"},
            {"headlessDefaults", "true"},
            {"dictResult", "formDict"},
            {"isSuccess", "ok"}
        };
        QVERIFY2(ap::executeDataModule(formStep, ctx, error), qPrintable(error));
        QCOMPARE(ctx.values().value("ok").toBool(), true);
        QCOMPARE(ctx.values().value("formDict").toMap().value("user").toString(), QStringLiteral("alice"));
        QCOMPARE(ctx.values().value("formDict").toMap().value("age").toInt(), 28);

        // Parallel Group in ActionRunner
        ap::Action parAct;
        parAct.id = ap::newId();
        parAct.title = QStringLiteral("并行测试");
        parAct.variables = {{"a", ap::VariableType::Text, {}, {}}, {"b", ap::VariableType::Text, {}, {}}};
        ap::Step grp;
        grp.type = ap::StepType::Group;
        grp.parameters.insert(QStringLiteral("executionMode"), QStringLiteral("parallel"));
        grp.children = {
            ap::Step{ap::StepType::Assign, QStringLiteral("hello"), {}, {}, QStringLiteral("a")},
            ap::Step{ap::StepType::Assign, QStringLiteral("world"), {}, {}, QStringLiteral("b")}
        };
        parAct.steps = {grp};
        ap::ActionRunner runner;
        QSignalSpy doneSpy(&runner, &ap::ActionRunner::finished);
        QVERIFY(runner.start(parAct, 0));
        QVERIFY(doneSpy.wait(3000));
        QCOMPARE(doneSpy.first().at(0).toBool(), true);
        QCOMPARE(runner.variables().value("a").toString(), QStringLiteral("hello"));
        QCOMPARE(runner.variables().value("b").toString(), QStringLiteral("world"));

        // Debugger breakpoint hits exact step without pausing on step 1
        ap::Action bpAct;
        bpAct.id = ap::newId();
        bpAct.title = QStringLiteral("断点测试");
        bpAct.variables = {{"x", ap::VariableType::Integer, "0", {}}};
        bpAct.steps = {
            ap::Step{ap::StepType::Assign, QStringLiteral("1"), {}, {}, QStringLiteral("x")},
            ap::Step{ap::StepType::Assign, QStringLiteral("2"), {}, {}, QStringLiteral("x")}
        };
        runner.setDebugMode(true, false);
        runner.setBreakpoints({QStringLiteral("主程序/2")});
        QSignalSpy pauseSpy(&runner, &ap::ActionRunner::debugPaused);
        QSignalSpy bpDone(&runner, &ap::ActionRunner::finished);
        QVERIFY(runner.start(bpAct, 0));
        QVERIFY(pauseSpy.wait(2000));
        QCOMPARE(pauseSpy.first().at(0).toString(), QStringLiteral("主程序/2"));
        QCOMPARE(runner.callStack().first(), QStringLiteral("主程序"));
        runner.resume();
        QVERIFY(bpDone.wait(2000));
        QCOMPARE(runner.variables().value("x").toInt(), 2);

        // 6. ClipboardHistoryModel pin/search/clear/persistence
        ap::ClipboardHistoryModel clipHist;
        clipHist.record(QStringLiteral("first item"), QStringLiteral("notepad.exe"));
        clipHist.record(QStringLiteral("second secret"), QStringLiteral("code.exe"));
        const QString pinId = clipHist.items().first().id;
        clipHist.togglePin(pinId);
        clipHist.clearUnpinned();
        QCOMPARE(clipHist.items().size(), 1);
        QCOMPARE(clipHist.items().first().text, QStringLiteral("second secret"));
        const QString histFile = syncRoot.filePath(QStringLiteral("clip.json"));
        QVERIFY(clipHist.saveToFile(histFile));
        ap::ClipboardHistoryModel clipLoaded;
        QVERIFY(clipLoaded.loadFromFile(histFile));
        QCOMPARE(clipLoaded.items().size(), 1);
        QVERIFY(clipLoaded.items().first().pinned);

        // 7. FloatingKind::ActionGrid serialization round-trip
        ap::FloatingWidgetConfig gridCfg;
        gridCfg.id = QStringLiteral("grid-1");
        gridCfg.kind = ap::FloatingKind::ActionGrid;
        gridCfg.title = QStringLiteral("快捷悬浮页");
        gridCfg.actionIds = {QStringLiteral("a1"), QStringLiteral("a2"), QStringLiteral("a3")};
        gridCfg.columns = 2;
        ap::FloatingWidgetConfig gridOut;
        QVERIFY2(ap::deserializeFloatingConfig(ap::serializeFloatingConfig(gridCfg), gridOut, error), qPrintable(error));
        QCOMPARE(gridOut.kind, ap::FloatingKind::ActionGrid);
        QCOMPARE(gridOut.actionIds.size(), 3);
        QCOMPARE(gridOut.columns, 2);

        // 8. URL-aware browser profile matching + Multi-monitor negative-coordinate clamping
        ap::Document doc = ap::starterDocument();
        ap::Page ghPage{ap::newId(), QStringLiteral("GitHub")};
        doc.pages.append(ghPage);
        ap::Profile ghProfile{QStringLiteral("prof-gh"), QStringLiteral("GitHub 场景"), QStringLiteral("chrome;msedge"), {ghPage.id}, false};
        ghProfile.urlPattern = QStringLiteral("github.com");
        doc.profiles.append(ghProfile);
        QCOMPARE(ap::profileForContext(doc, QStringLiteral("chrome.exe"), {}, QStringLiteral("https://github.com/jettcck/ActionPanel")), QStringLiteral("prof-gh"));
        QCOMPARE(ap::profileForContext(doc, QStringLiteral("chrome.exe"), {}, QStringLiteral("https://example.com")), QStringLiteral("generic"));

        // Negative-coordinate left monitor clamping
        const QRect leftMonitor(-1920, 0, 1920, 1080);
        const QPoint clamped = ap::platform::clampWindowToScreen(QPoint(-2100, 1000), QSize(308, 620), leftMonitor);
        QCOMPARE(clamped.x(), -1920);
        QCOMPARE(clamped.y(), 460);
    }

    void panelPopupMouseSettingsMigrate()
    {
        auto json=ap::serialize(ap::starterDocument());
        auto panel=json["panel"].toObject();
        for(const auto* key:{"x1PanelTrigger","x2PanelTrigger","ctrlMiddlePanelTrigger","ctrlRightPanelTrigger","wheelLeftPanelTrigger"})
            panel.remove(key);
        panel["sideButtonTrigger"]=true;
        json["panel"]=panel;
        ap::Document doc;
        QString error;
        QVERIFY2(ap::deserialize(json,doc,error),qPrintable(error));
        QVERIFY(doc.panel.x1PanelTrigger && doc.panel.x2PanelTrigger);
        QVERIFY(!doc.panel.ctrlMiddlePanelTrigger && !doc.panel.ctrlRightPanelTrigger && !doc.panel.wheelLeftPanelTrigger);
        panel["x1PanelTrigger"]=false;
        json["panel"]=panel;
        QVERIFY(ap::deserialize(json,doc,error));
        QVERIFY(!doc.panel.x1PanelTrigger && doc.panel.x2PanelTrigger);
        doc.panel.ctrlMiddlePanelTrigger=doc.panel.ctrlRightPanelTrigger=doc.panel.wheelLeftPanelTrigger=true;
        const auto saved=ap::serialize(doc);
        QVERIFY(!saved["panel"].toObject()["sideButtonTrigger"].toBool());
        ap::Document copy;
        QVERIFY(ap::deserialize(saved,copy,error));
        QVERIFY(copy.panel==doc.panel);
        panel["wheelLeftPanelTrigger"]="yes";
        json["panel"]=panel;
        QVERIFY(!ap::deserialize(json,copy,error));
        QVERIFY(copy.panel==doc.panel);
        panel.remove("sideButtonTrigger");
        panel.remove("wheelLeftPanelTrigger");
        json["panel"]=panel;
        QVERIFY(ap::deserialize(json,copy,error));
        QVERIFY(!copy.panel.x1PanelTrigger && !copy.panel.x2PanelTrigger);
    }

    void v070FeaturesEndToEnd()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QString error;

        // 1. PanelSettings v0.70 persistence round-trip
        ap::Document doc = ap::starterDocument();
        doc.panel.selectionAssistEnabled = true;
        doc.panel.x1PanelTrigger = doc.panel.x2PanelTrigger = true;
        doc.panel.edgeHotCorner = true;
        doc.panel.syncFolder = dir.path();
        doc.panel.remoteDashboardEnabled = true;
        doc.panel.remoteDashboardPort = 19001;
        doc.panel.remoteDashboardToken = QStringLiteral("tok-070");
        doc.panel.clipboardExcludedProcesses = QStringLiteral("keepassxc;1password");
        doc.panel.superSearchHotkey = QStringLiteral("Ctrl+Alt+K");
        ap::Document reloaded;
        QVERIFY2(ap::deserialize(ap::serialize(doc), reloaded, error), qPrintable(error));
        QCOMPARE(reloaded.panel.selectionAssistEnabled, true);
        QVERIFY(reloaded.panel.x1PanelTrigger && reloaded.panel.x2PanelTrigger);
        QCOMPARE(reloaded.panel.edgeHotCorner, true);
        QCOMPARE(reloaded.panel.syncFolder, dir.path());
        QCOMPARE(reloaded.panel.remoteDashboardEnabled, true);
        QCOMPARE(reloaded.panel.remoteDashboardPort, 19001);
        QCOMPARE(reloaded.panel.remoteDashboardToken, QStringLiteral("tok-070"));
        QCOMPARE(reloaded.panel.clipboardExcludedProcesses, QStringLiteral("keepassxc;1password"));
        QCOMPARE(reloaded.panel.superSearchHotkey, QStringLiteral("Ctrl+Alt+K"));

        // 2. Visual UIA picker physical coordinate probe (must not crash even offscreen)
        const auto probed = ap::inspectUiElementAtPhysical(0, 0);
        Q_UNUSED(probed);

        // 3. Upgraded ClipboardHistoryModel: image, files, blacklist, privacy mime, persistence
        ap::ClipboardHistoryModel hist;
        hist.setExcludedProcesses(QStringLiteral("keepassxc;1password"));
        hist.record(QStringLiteral("should-be-blocked"), QStringLiteral("KeePassXC.exe"));
        QCOMPARE(hist.items().size(), 0);

        QMimeData sensitiveMime;
        sensitiveMime.setText(QStringLiteral("top-secret-pw"));
        sensitiveMime.setData(QStringLiteral("ExcludeClipboardContentFromMonitorProcessing"), QByteArray(4, '\x01'));
        QVERIFY(ap::ClipboardHistoryModel::isMimeDataSensitive(&sensitiveMime));
        QVERIFY(!hist.recordFromMime(&sensitiveMime, QStringLiteral("notepad.exe")));
        QCOMPARE(hist.items().size(), 0);

        QImage sampleImg(24, 24, QImage::Format_ARGB32);
        sampleImg.fill(Qt::blue);
        hist.recordImage(sampleImg, QStringLiteral("mspaint.exe"));
        hist.recordImage(sampleImg, QStringLiteral("mspaint.exe")); // dedup
        hist.recordFiles({dir.filePath(QStringLiteral("a.txt")), dir.filePath(QStringLiteral("b.txt"))}, QStringLiteral("explorer.exe"));
        hist.record(QStringLiteral("normal note"), QStringLiteral("notepad.exe"));
        QCOMPARE(hist.items().size(), 3);
        QCOMPARE(hist.search({}, static_cast<int>(ap::ClipboardItemKind::Image)).size(), 1);
        QCOMPARE(hist.search({}, static_cast<int>(ap::ClipboardItemKind::Files)).size(), 1);
        QCOMPARE(hist.search({}, static_cast<int>(ap::ClipboardItemKind::Text)).size(), 1);

        const QString clipJson = dir.filePath(QStringLiteral("clip-v070.json"));
        QVERIFY(hist.saveToFile(clipJson));
        ap::ClipboardHistoryModel histLoaded;
        QVERIFY(histLoaded.loadFromFile(clipJson));
        QCOMPARE(histLoaded.items().size(), 3);
        QCOMPARE(histLoaded.search({}, static_cast<int>(ap::ClipboardItemKind::Image)).first().imagePng.isEmpty(), false);

        // 4. DPAPI Encrypted CredentialVault + ExecutionContext {vault:key} resolution
        ap::CredentialVault vault;
        QVERIFY2(vault.setSecret(QStringLiteral("openai_key"), QStringLiteral("sk-live-secret-999"), QStringLiteral("OpenAI"), QStringLiteral("API"), error), qPrintable(error));
        QString plainOut;
        QVERIFY2(vault.getSecret(QStringLiteral("openai_key"), plainOut, error), qPrintable(error));
        QCOMPARE(plainOut, QStringLiteral("sk-live-secret-999"));
        const QString vaultFile = dir.filePath(QStringLiteral("vault.dpapi.json"));
        QVERIFY2(vault.saveToFile(vaultFile, error), qPrintable(error));
        QFile vf(vaultFile);
        QVERIFY(vf.open(QIODevice::ReadOnly));
        const QByteArray rawVault = vf.readAll();
        QVERIFY(!rawVault.contains("sk-live-secret-999")); // Never stored in plaintext!

        ap::CredentialVault loadedVault;
        QVERIFY2(loadedVault.loadFromFile(vaultFile, error), qPrintable(error));
        ap::CredentialVault::setActiveVault(&loadedVault);
        ap::ExecutionContext ctx;
        QVERIFY2(ctx.initialize({}, error), qPrintable(error));
        QVariant directSecret, interpSecret;
        QVERIFY2(ctx.resolve(QStringLiteral("{vault:openai_key}"), directSecret, error), qPrintable(error));
        QCOMPARE(directSecret.toString(), QStringLiteral("sk-live-secret-999"));
        QVERIFY2(ctx.resolve(QStringLiteral("$$Bearer {vault:openai_key}"), interpSecret, error), qPrintable(error));
        QCOMPARE(interpSecret.toString(), QStringLiteral("Bearer sk-live-secret-999"));
        ap::CredentialVault::setActiveVault(nullptr);

        // 5. SuperSearchEngine: calculator, units, bookmarks, local files, system commands & actions
        QString calcDisp, calcCopy;
        QVERIFY(ap::SuperSearchEngine::evaluateQuickCalc(QStringLiteral("=2+3*4"), calcDisp, calcCopy));
        QCOMPARE(calcCopy, QStringLiteral("14"));
        QVERIFY(ap::SuperSearchEngine::evaluateQuickCalc(QStringLiteral("sqrt(144)+2^3"), calcDisp, calcCopy));
        QCOMPARE(calcCopy, QStringLiteral("20"));
        QVERIFY(ap::SuperSearchEngine::evaluateQuickCalc(QStringLiteral("0xff"), calcDisp, calcCopy));
        QCOMPARE(calcCopy, QStringLiteral("255"));
        QVERIFY(ap::SuperSearchEngine::evaluateQuickCalc(QStringLiteral("100 c to f"), calcDisp, calcCopy));
        QCOMPARE(calcCopy, QStringLiteral("212"));
        QVERIFY(ap::SuperSearchEngine::evaluateQuickCalc(QStringLiteral("2048 mb to gb"), calcDisp, calcCopy));
        QCOMPARE(calcCopy, QStringLiteral("2"));

        const QString bmPath = dir.filePath(QStringLiteral("Bookmarks"));
        {
            QFile bm(bmPath);
            QVERIFY(bm.open(QIODevice::WriteOnly));
            bm.write("{\"roots\":{\"bookmark_bar\":{\"type\":\"folder\",\"children\":[{\"type\":\"url\",\"name\":\"Qt6 Documentation\",\"url\":\"https://doc.qt.io/qt-6/\"}]}}}");
        }
        const QString localSample = dir.filePath(QStringLiteral("QuarterlyReport2026.txt"));
        {
            QFile lf(localSample);
            QVERIFY(lf.open(QIODevice::WriteOnly));
            lf.write("report");
        }
        ap::SuperSearchEngine searchEng;
        searchEng.reloadBookmarks({bmPath});
        searchEng.reloadLocalFiles({dir.path()});
        QCOMPARE(searchEng.bookmarks().size(), 1);
        const auto bmHits = searchEng.search(doc, QStringLiteral("Qt6"));
        QVERIFY(std::any_of(bmHits.cbegin(), bmHits.cend(), [](const ap::SearchResultItem& it) {
            return it.kind == ap::SearchResultKind::Bookmark && it.payload == QStringLiteral("https://doc.qt.io/qt-6/");
        }));
        const auto fileHits = searchEng.search(doc, QStringLiteral("QuarterlyReport"));
        QVERIFY(std::any_of(fileHits.cbegin(), fileHits.cend(), [](const ap::SearchResultItem& it) {
            return it.kind == ap::SearchResultKind::LocalFile;
        }));
        const auto cmdHits = searchEng.search(doc, QStringLiteral(">vault"));
        QVERIFY(!cmdHits.isEmpty());
        QCOMPARE(cmdHits.first().kind, ap::SearchResultKind::SystemCommand);
        QCOMPARE(cmdHits.first().payload, QStringLiteral("vault"));
    }

    void mirrorAutoUpdaterEndToEnd()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QString error;

        // 1. PanelSettings mirror & autoCheckUpdates round-trip
        ap::Document doc = ap::starterDocument();
        doc.panel.autoCheckUpdates = false;
        doc.panel.updateMirrorMode = QStringLiteral("custom");
        doc.panel.updateCustomMirror = QStringLiteral("https://mirror.example.com");
        ap::Document loaded;
        QVERIFY2(ap::deserialize(ap::serialize(doc), loaded, error), qPrintable(error));
        QCOMPARE(loaded.panel.autoCheckUpdates, false);
        QCOMPARE(loaded.panel.updateMirrorMode, QStringLiteral("custom"));
        QCOMPARE(loaded.panel.updateCustomMirror, QStringLiteral("https://mirror.example.com"));

        // 2. Release JSON parsing with .zip + SHA256SUMS.txt
        const QByteArray releaseJson =
            "{\"tag_name\":\"v0.71.0\",\"html_url\":\"https://github.com/jettcck/ActionPanel/releases/tag/v0.71.0\","
            "\"body\":\"Mirror updater\","
            "\"assets\":["
            "{\"name\":\"ActionPanel-0.71.0-win-x64.zip\",\"size\":12345,\"browser_download_url\":\"https://github.com/jettcck/ActionPanel/releases/download/v0.71.0/ActionPanel-0.71.0-win-x64.zip\"},"
            "{\"name\":\"SHA256SUMS.txt\",\"size\":180,\"browser_download_url\":\"https://github.com/jettcck/ActionPanel/releases/download/v0.71.0/SHA256SUMS.txt\"}"
            "]}";
        ap::UpdateInfo info;
        QVERIFY2(ap::UpdateChecker::parseGitHubReleaseJson(releaseJson, QStringLiteral("0.70.0"), info, error), qPrintable(error));
        QVERIFY(info.updateAvailable);
        QCOMPARE(info.latestVersion, QStringLiteral("v0.71.0"));
        QCOMPARE(info.assetName, QStringLiteral("ActionPanel-0.71.0-win-x64.zip"));
        QCOMPARE(info.assetSize, 12345);
        QVERIFY(info.checksumUrl.endsWith(QStringLiteral("SHA256SUMS.txt")));

        // 3. Mirror candidate generation
        const auto autoMirrors = ap::UpdateChecker::buildMirrorCandidates(info.downloadUrl, QStringLiteral("auto"), {});
        QVERIFY(autoMirrors.size() >= 4);
        QVERIFY(autoMirrors.first().startsWith(QStringLiteral("https://ghfast.top/")));
        QCOMPARE(autoMirrors.last(), info.downloadUrl);

        const auto customMirrors = ap::UpdateChecker::buildMirrorCandidates(info.downloadUrl, QStringLiteral("custom"), QStringLiteral("https://my.mirror.cn"));
        QCOMPARE(customMirrors.size(), 2);
        QCOMPARE(customMirrors.first(), QStringLiteral("https://my.mirror.cn/") + info.downloadUrl);
        QCOMPARE(customMirrors.last(), info.downloadUrl);

        const auto directMirrors = ap::UpdateChecker::buildMirrorCandidates(info.downloadUrl, QStringLiteral("direct"), {});
        QCOMPARE(directMirrors, QStringList{info.downloadUrl});

        // 4. SHA-256 parsing & Updater script generation
        const QByteArray fakeZip = QByteArray("PK\x03\x04", 4) + QByteArray("ActionPanelMockZipPayload");
        const QString fakeZipPath = dir.filePath(QStringLiteral("sample.zip"));
        {
            QFile zf(fakeZipPath);
            QVERIFY(zf.open(QIODevice::WriteOnly));
            zf.write(fakeZip);
        }
        const QString computedHash = ap::UpdateChecker::computeFileSha256(fakeZipPath);
        QCOMPARE(computedHash.size(), 64);
        const QString sumsText = computedHash + QStringLiteral("  ActionPanel-0.71.0-win-x64.zip\n0000000000000000000000000000000000000000000000000000000000000000  ActionPanel.exe\n");
        QCOMPARE(ap::UpdateChecker::parseExpectedSha256(sumsText, QStringLiteral("ActionPanel-0.71.0-win-x64.zip")), computedHash);

        const QString script = ap::UpdateChecker::buildUpdaterScriptContent(fakeZipPath, dir.path(), dir.filePath(QStringLiteral("ActionPanel.exe")), 4242);
        QVERIFY(script.contains(QStringLiteral("$targetPid = 4242")));
        QVERIFY(script.contains(QStringLiteral("Expand-Archive")));
        QVERIFY(script.contains(QStringLiteral("Start-Process")));

        // 5. Loopback HTTP download + SHA-256 verification (pass & tampered fail-closed)
        QTcpServer srv;
        QVERIFY(srv.listen(QHostAddress::LocalHost, 0));
        bool serveTampered = false;
        QObject::connect(&srv, &QTcpServer::newConnection, &srv, [&] {
            while (auto* sock = srv.nextPendingConnection()) {
                QObject::connect(sock, &QTcpSocket::readyRead, sock, [&, sock] {
                    const QByteArray req = sock->readAll();
                    QByteArray body;
                    if (req.contains("SHA256SUMS.txt")) {
                        body = sumsText.toUtf8();
                    } else {
                        body = serveTampered ? (QByteArray("PK\x03\x04", 4) + QByteArray("TAMPERED")) : fakeZip;
                    }
                    const QByteArray resp = "HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
                    sock->write(resp);
                    sock->flush();
                    sock->disconnectFromHost();
                });
            }
        });

        ap::UpdateInfo localInfo;
        localInfo.assetName = QStringLiteral("ActionPanel-0.71.0-win-x64.zip");
        localInfo.downloadUrl = QStringLiteral("http://127.0.0.1:%1/ActionPanel-0.71.0-win-x64.zip").arg(srv.serverPort());
        localInfo.checksumUrl = QStringLiteral("http://127.0.0.1:%1/SHA256SUMS.txt").arg(srv.serverPort());

        ap::UpdateChecker checker;
        QSignalSpy doneSpy(&checker, &ap::UpdateChecker::downloadFinished);
        checker.downloadAndVerifyAsync(localInfo, QStringLiteral("direct"), {}, dir.filePath(QStringLiteral("stage_ok")));
        QVERIFY(doneSpy.wait(5000));
        QCOMPARE(doneSpy.first().at(0).toBool(), true);
        QVERIFY(QFileInfo::exists(doneSpy.first().at(1).toString()));

        // Tampered zip must fail closed and delete downloaded file
        serveTampered = true;
        doneSpy.clear();
        checker.downloadAndVerifyAsync(localInfo, QStringLiteral("direct"), {}, dir.filePath(QStringLiteral("stage_bad")));
        QVERIFY(doneSpy.wait(5000));
        QCOMPARE(doneSpy.first().at(0).toBool(), false);
        QVERIFY(doneSpy.first().at(3).toString().contains(QStringLiteral("SHA-256")));
    }
};

QTEST_MAIN(CoreTests)
#include "core_tests.moc"
