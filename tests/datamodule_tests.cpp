#include "datamodules.h"
#include "utilitymodules.h"
#include "explorerselection.h"
#include "systemmodules.h"
#include "networkmodules.h"
#include "visionmodules.h"
#include "hostmodules.h"
#include "actionrunner.h"
#include "websocketservice.h"
#include <QSslConfiguration>
#include <QSslSocket>
#include "datetimevalue.h"
#include "workflowrefactor.h"
#include "variablestate.h"
#include "inputrecord.h"
#include <QTimeZone>
#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QDataStream>
#include <QFile>
#include <QJsonDocument>
#include <QGuiApplication>
#include <QMimeData>
#include <QSignalSpy>
#include <QScopeGuard>
#include <QScreen>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>
#include <QTimer>
#include <QPainter>
#include <QFont>
#include <QTcpServer>
#include <QWebSocketServer>
#include <QWebSocket>
#include "websocketpool.h"
#include <QTcpSocket>
#include <QThread>
#include <QElapsedTimer>
#include <QCryptographicHash>
#include <QFileInfo>
#include <QFileDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QDialogButtonBox>
#include <QtEndian>
#include <algorithm>
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>

namespace {
ap::Step module(ap::StepType type,QMap<QString,QString> parameters)
{ap::Step step;step.type=type;step.parameters=parameters;return step;}
}
class DataModuleTests:public QObject {
    Q_OBJECT
private slots:
    void extraMenuAndBadgesMergeIndependentlyAndRejectCorruption()
    {
        QTemporaryDir dir;QVERIFY(dir.isValid());ap::AdornmentStore store(dir.path());
        ap::ActionAdornment result;QString error;QMap<QString,ap::ActionAdornment> all;
        const auto raw=QStringLiteral("[fa:Light_Flag]切换|_toggle\n设置\n    颜色|_color");
        QVERIFY(store.setText("one","ON","","",result,error));
        QVERIFY(store.setExtraMenu("one",raw,result,error));QCOMPARE(result.text,QString("ON"));QCOMPARE(result.extraMenu,raw);
        QVERIFY(store.setIcon("one","fa:check:#00ff00",result,error));QCOMPARE(result.extraMenu,raw);
        QVERIFY(store.setExtraMenu("two","Other|_other",result,error));
        QVERIFY(ap::AdornmentStore(dir.path()).load(all,error));QCOMPARE(all.size(),2);
        QCOMPARE(all["one"].extraMenu,raw);QCOMPARE(all["one"].icon,QString("fa:check:#00ff00"));
        QCOMPARE(all["two"].extraMenu,QString("Other|_other"));QVERIFY(all["two"].text.isEmpty());
        const auto previous=result;QFile file(store.filePath());QVERIFY(file.open(QIODevice::ReadOnly));
        const auto bytes=file.readAll();file.close();
        QVERIFY(!store.setExtraMenu("one","A\n  B\n C",result,error));QVERIFY(error.contains("3"));QVERIFY(result==previous);
        QVERIFY(!store.setExtraMenu("one",QString(65537,'x'),result,error));QVERIFY(result==previous);
        QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),bytes);file.close();
        QVERIFY(store.setExtraMenu("one",{},result,error));QVERIFY(result.extraMenu.isEmpty());
        QCOMPARE(result.text,QString("ON"));QCOMPARE(result.icon,QString("fa:check:#00ff00"));
        QVERIFY(store.load(all,error));QCOMPARE(all["two"].extraMenu,QString("Other|_other"));
        QTemporaryDir other;QMap<QString,ap::ActionAdornment> fresh;
        QVERIFY(ap::AdornmentStore(other.path()).load(fresh,error));QVERIFY(fresh.isEmpty());
        const auto saved=all;QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));
        file.write("{\"one\":{\"extraMenu\":false}}");file.close();
        QVERIFY(!store.load(all,error));QVERIFY(all==saved);
        QVERIFY(!store.setText("one","overwrite","","",result,error));
        QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),QByteArray("{\"one\":{\"extraMenu\":false}}"));
    }
    void stateExtraMenuResolvesExpressionsAndCommitsAfterPersistence()
    {
        QTemporaryDir dir;ap::AdornmentStore store(dir.path());ap::ExecutionContext ctx;QString error;
        QVERIFY(ctx.initialize({{"option",ap::VariableType::Text,"ON",{}},{"ok",ap::VariableType::Boolean,"false",{}},
            {"list",ap::VariableType::List,"a",{}}},error));
        int events=0;ap::ActionAdornment seen;
        ap::ModuleServices services;services.adornmentStore=&store;services.actionId="test";
        services.adornmentChanged=[&](const ap::ActionAdornment& item){++events;seen=item;};
        auto set=module(ap::StepType::StateStorage,{{"operation","setExtraMenu"},{"extraMenu","$$Switch {option}|{option}"},{"success","ok"}});
        QVERIFY(ap::validateStep(set).isEmpty());QVERIFY(ap::stepUsesVariable(set,"option"));
        const auto run=[&]{return ap::executeDataModule(set,ctx,error,services);};
        QVERIFY2(run(),qPrintable(error));QVERIFY(ctx.values().value("ok").toBool());QCOMPARE(events,1);
        QCOMPARE(seen.extraMenu,QString("Switch ON|ON"));
        set.parameters["success"]="list";set.parameters["extraMenu"]="next|id";
        const auto old=ctx.values();QVERIFY(!run());QCOMPARE(events,1);QCOMPARE(ctx.values(),old);
        QMap<QString,ap::ActionAdornment> all;QVERIFY(store.load(all,error));QCOMPARE(all.value("test").extraMenu,QString("Switch ON|ON"));
        set.parameters["extraMenu"]="[-]orphan|bad";set.parameters["success"]="ok";
        QVERIFY(run());QVERIFY(!ctx.values().value("ok").toBool());QCOMPARE(events,1);
        set.parameters.remove("success");QVERIFY(!run());QVERIFY(error.contains("[+]"));QCOMPARE(events,1);
        set.parameters["extraMenu"]="";QVERIFY(run());QCOMPARE(events,2);QVERIFY(seen.extraMenu.isEmpty());
        set.parameters["extraMenu"]="{missing}";QVERIFY(!run());QCOMPARE(events,2);
    }
    void actionBadgesMergePersistClearAndRejectInvalidDataAtomically()
    {
        QTemporaryDir folder;ap::AdornmentStore store(folder.path());QString error;ap::ActionAdornment result;QMap<QString,ap::ActionAdornment> all;
        QVERIFY(ap::validBadgeIcon("fa:check:#00ff00"));QVERIFY(ap::validBadgeIcon("fa:warning:#ff0000"));QVERIFY(!ap::validBadgeIcon("fa:missing:#ff0000"));
        const auto icon=ap::badgeIcon("fa:check:#00ff00",32);QVERIFY(!icon.isNull());bool green=false;
        for(int y=0;y<icon.height();++y)for(int x=0;x<icon.width();++x){const auto c=icon.pixelColor(x,y);if(c.alpha()>100&&c.green()>200&&c.red()<30)green=true;}QVERIFY(green);
        QVERIFY(ap::badgeIcon("fa:missing:#ff0000",32).isNull());
        QVERIFY(store.setText("../action-A","12","","",result,error));QCOMPARE(result.background,QString("#ff0000"));QCOMPARE(result.foreground,QString("#ffffff"));
        QVERIFY(store.setIcon("../action-A","fa:check:#00ff00",result,error));QCOMPARE(result.text,QString("12"));
        QVERIFY(store.setText("B","B","#123456","#abcdef",result,error));QVERIFY(store.load(all,error));QCOMPARE(all.size(),2);QCOMPARE(all.value("../action-A").icon,QString("fa:check:#00ff00"));
        QFile file(store.filePath());QVERIFY(file.open(QIODevice::ReadOnly));auto json=QJsonDocument::fromJson(file.readAll()).object();file.close();
        auto a=json.value("../action-A").toObject();a.insert("future","keep");json.insert("../action-A",a);
        QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write(QJsonDocument(json).toJson());file.close();
        QVERIFY(store.setText("../action-A","13","#112233","#ffffff",result,error));QVERIFY(file.open(QIODevice::ReadOnly));const auto before=file.readAll();file.close();
        QCOMPARE(QJsonDocument::fromJson(before).object().value("../action-A").toObject().value("future").toString(),QString("keep"));
        QVERIFY(!store.setText("../action-A","bad","invalid","#ffffff",result,error));QVERIFY(!store.setIcon("../action-A","fa:bad:#ff0000",result,error));
        QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),before);file.close();
        QVERIFY(store.setText("../action-A","","","",result,error));QVERIFY(result.text.isEmpty());QVERIFY(!result.icon.isEmpty());
        QVERIFY(store.setIcon("../action-A","",result,error));QVERIFY(result.icon.isEmpty());QVERIFY(store.load(all,error));QCOMPARE(all.value("B").text,QString("B"));
        const auto unchanged=all;QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write("{broken");file.close();
        QVERIFY(!store.load(all,error));QVERIFY(all==unchanged);QVERIFY(!store.setText("B","bad","","",result,error));
        QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),QByteArray("{broken"));
    }
    void stateBadgeModuleChecksOutputsAndEmitsOnlyAfterSuccessfulPersistence()
    {
        QTemporaryDir folder;ap::AdornmentStore store(folder.path());ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"text",ap::VariableType::Text,"ON",{}},{"ok",ap::VariableType::Boolean,"false",{}},{"bad",ap::VariableType::List,"a",{}}},error));
        ap::ModuleServices services;services.actionId="badge";services.adornmentStore=&store;int events=0;ap::ActionAdornment observed;
        services.adornmentChanged=[&](const ap::ActionAdornment& value){++events;observed=value;};
        auto text=module(ap::StepType::StateStorage,{{"operation","setBadgeText"},{"badgeText","{text}"},{"success","ok"}});
        QVERIFY(ap::validateDataModule(text).isEmpty());QVERIFY(ap::executeDataModule(text,context,error,services));QCOMPARE(events,1);QCOMPARE(observed.text,QString("ON"));QVERIFY(context.values().value("ok").toBool());
        auto icon=module(ap::StepType::StateStorage,{{"operation","setBadgeIcon"},{"badgeIcon","fa:check:#00ff00"},{"success","bad"}});
        const auto before=context.values();QVERIFY(!ap::executeDataModule(icon,context,error,services));QCOMPARE(context.values(),before);QCOMPARE(events,1);
        icon.parameters["success"]="ok";QVERIFY(ap::executeDataModule(icon,context,error,services));QCOMPARE(events,2);QCOMPARE(observed.text,QString("ON"));QCOMPARE(observed.icon,QString("fa:check:#00ff00"));
        icon.parameters["badgeIcon"]="fa:missing:#ff0000";QVERIFY(ap::executeDataModule(icon,context,error,services));QVERIFY(!context.values().value("ok").toBool());QCOMPARE(events,2);
        icon.parameters.remove("success");QVERIFY(!ap::executeDataModule(icon,context,error,services));QCOMPARE(events,2);
        text.parameters["badgeText"]="";QVERIFY(ap::executeDataModule(text,context,error,services));QCOMPARE(events,3);QVERIFY(observed.text.isEmpty());QVERIFY(!observed.icon.isEmpty());
    }
    void stateStorageScopesDefaultsDeletionAndVariableKeysCoexist()
    {
        QTemporaryDir folder;ap::VariableStateStore store(folder.path());QString error,value;bool found=false;
        ap::ExecutionContext context;QVERIFY(context.initialize({{"key",ap::VariableType::Text,"setting",{}},
            {"text",ap::VariableType::Text,"seed",{}},{"n",ap::VariableType::Integer,"7",{}},
            {"ok",ap::VariableType::Boolean,"false",{}},{"empty",ap::VariableType::Boolean,"false",{}}},error));
        ap::ModuleServices services{&store,"action-A"};
        auto read=module(ap::StepType::StateStorage,{{"key","{key}"},{"default","{n}"},{"result","text"},{"success","ok"},{"empty","empty"}});
        QVERIFY2(ap::executeDataModule(read,context,error,services),qPrintable(error));QCOMPARE(context.values().value("text").toString(),QString("7"));
        QVERIFY(context.values().value("ok").toBool());QVERIFY(!context.values().value("empty").toBool());QVERIFY(!QFile::exists(store.filePath("action-A")));
        auto write=module(ap::StepType::StateStorage,{{"operation","writeAction"},{"key","{key}"},{"value","$$数值={n}"},{"success","ok"}});
        QVERIFY(ap::executeDataModule(write,context,error,services));QVERIFY(ap::executeDataModule(read,context,error,services));QCOMPARE(context.values().value("text").toString(),QStringLiteral("数值=7"));
        services.actionId="action-B";QVERIFY(ap::executeDataModule(read,context,error,services));QCOMPARE(context.values().value("text").toString(),QString("7"));
        write.parameters["operation"]="writeGlobal";write.parameters["value"]="shared";QVERIFY(ap::executeDataModule(write,context,error,services));
        services.actionId="action-A";read.parameters["operation"]="readGlobal";QVERIFY(ap::executeDataModule(read,context,error,services));QCOMPARE(context.values().value("text").toString(),QString("shared"));
        write.parameters["value"]="*NULL*";QVERIFY(ap::executeDataModule(write,context,error,services));QVERIFY(store.read("action-A",true,"setting",value,found,error));QVERIFY(!found);
        write.parameters["operation"]="writeAction";write.parameters["value"]="";QVERIFY(ap::executeDataModule(write,context,error,services));
        read.parameters["operation"]="readAction";QVERIFY(ap::executeDataModule(read,context,error,services));QVERIFY(context.values().value("text").toString().isEmpty());QVERIFY(context.values().value("empty").toBool());
        ap::Action action;action.id="action-A";action.variables={{"n",ap::VariableType::Integer,"7",{},false,false,true}};
        QVERIFY(store.save(action,context,error));QVERIFY(store.read("action-A",false,"setting",value,found,error));QVERIFY(found);QVERIFY(value.isEmpty());
        QVERIFY(store.write("action-A",false,"setting","kept",error));ap::ExecutionContext restored;QVERIFY(restored.initialize(action.variables,error));QVERIFY(store.load(action,restored,error));QCOMPARE(restored.values().value("n").toLongLong(),7LL);
        QVERIFY(store.read("action-A",false,"$var:n",value,found,error));QVERIFY(found);QCOMPARE(value,QString("7"));
        write.parameters["value"]="*NULL*";QVERIFY(ap::executeDataModule(write,context,error,services));QVERIFY(store.read("action-A",false,"setting",value,found,error));QVERIFY(!found);
        QVERIFY(store.read("action-A",false,"$var:n",value,found,error));QVERIFY(found);
    }
    void stateStorageRejectsPartialWritesAndHandlesIoFailureOutputs()
    {
        QTemporaryDir folder;ap::VariableStateStore store(folder.path());QString error;
        ap::ExecutionContext context;QVERIFY(context.initialize({{"text",ap::VariableType::Text,"keep",{}},{"ok",ap::VariableType::Boolean,"true",{}},
            {"empty",ap::VariableType::Boolean,"false",{}},{"bad",ap::VariableType::List,"a",{}}},error));
        ap::ModuleServices services{&store,"atomic"};QVERIFY(store.write("atomic",false,"key","original",error));
        QFile file(store.filePath("atomic"));QVERIFY(file.open(QIODevice::ReadOnly));const auto bytes=file.readAll();file.close();const auto before=context.values();
        auto write=module(ap::StepType::StateStorage,{{"operation","writeAction"},{"key","key"},{"value","changed"},{"success","bad"}});
        QVERIFY(!ap::executeDataModule(write,context,error,services));QCOMPARE(context.values(),before);QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),bytes);file.close();
        auto read=module(ap::StepType::StateStorage,{{"key","key"},{"result","text"},{"empty","bad"},{"success","ok"}});
        QVERIFY(!ap::executeDataModule(read,context,error,services));QCOMPARE(context.values(),before);
        QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write("{broken");file.close();
        read.parameters["empty"]="empty";QVERIFY(ap::executeDataModule(read,context,error,services));QVERIFY(error.isEmpty());
        QVERIFY(!context.values().value("ok").toBool());QVERIFY(context.values().value("text").toString().isEmpty());QVERIFY(context.values().value("empty").toBool());
        read.parameters.remove("success");const auto failed=context.values();QVERIFY(!ap::executeDataModule(read,context,error,services));QVERIFY(!error.isEmpty());QCOMPARE(context.values(),failed);
        write.parameters["success"]="ok";QVERIFY(ap::executeDataModule(write,context,error,services));QVERIFY(!context.values().value("ok").toBool());
        QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),QByteArray("{broken"));file.close();
        write.parameters["operation"]="bad";QVERIFY(!ap::validateDataModule(write).isEmpty());
        write.parameters["operation"]="writeAction";write.parameters["key"]="";QVERIFY(!ap::validateDataModule(write).isEmpty());
        QVERIFY(!ap::executeDataModule(read,context,error));
        QVERIFY(!ap::VariableStateStore().write("a",false,"key","value",error));
    }
    void stateStoragePromptPersistsOnceAndCancelsWithoutChangingContext()
    {
        QTemporaryDir folder;ap::VariableStateStore store(folder.path());QString error,value;bool found=false;int prompts=0;
        ap::ExecutionContext context;QVERIFY(context.initialize({{"text",ap::VariableType::Text,"keep",{}},{"bad",ap::VariableType::List,"a",{}}},error));
        QString promptTitle;ap::ModuleServices services{&store,"prompt",[&](const QString& title,QString& value){++prompts;promptTitle=title;value="C:/path";return true;}};
        auto read=module(ap::StepType::StateStorage,{{"key","path"},{"prompt","true"},{"title","Path"},{"result","text"}});
        QVERIFY(ap::executeDataModule(read,context,error,services));QCOMPARE(prompts,1);QCOMPARE(promptTitle,QString("Path"));QCOMPARE(context.values().value("text").toString(),QString("C:/path"));
        QVERIFY(ap::executeDataModule(read,context,error,services));QCOMPARE(prompts,1);
        read.parameters["key"]="default";read.parameters["default"]="fallback";QVERIFY(ap::executeDataModule(read,context,error,services));QCOMPARE(prompts,1);
        read.parameters["key"]="empty";read.parameters["default"]="";QVERIFY(store.write("prompt",false,"empty","",error));QVERIFY(ap::executeDataModule(read,context,error,services));QCOMPARE(prompts,1);
        read.parameters["key"]="bad-output";read.parameters["result"]="bad";const auto before=context.values();
        QVERIFY(!ap::executeDataModule(read,context,error,services));QCOMPARE(context.values(),before);QVERIFY(store.read("prompt",false,"bad-output",value,found,error));QVERIFY(!found);
        read.parameters["key"]="cancelled";read.parameters["result"]="text";services.promptState=[](const QString&,QString&){return false;};
        QVERIFY(!ap::executeDataModule(read,context,error,services));QCOMPARE(context.values(),before);QVERIFY(store.read("prompt",false,"cancelled",value,found,error));QVERIFY(!found);
        services.promptState=[](const QString&,QString& value){value="late";return true;};services.cancelled=[]{return true;};
        QVERIFY(!ap::executeDataModule(read,context,error,services));QCOMPARE(context.values(),before);QVERIFY(store.read("prompt",false,"cancelled",value,found,error));QVERIFY(!found);
    }
    void dateTimeModuleSourcesCalendarOutputsAndAtomicFailure()
    {
        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"date",ap::VariableType::DateTime,"2024-1-31 12:00:00",{}},
            {"formatted",ap::VariableType::Text,"",{}},{"stamp",ap::VariableType::Integer,"0",{}},
            {"year",ap::VariableType::Integer,"0",{}},{"day",ap::VariableType::Integer,"0",{}},
            {"weekday",ap::VariableType::Integer,"0",{}},{"yearday",ap::VariableType::Integer,"0",{}},
            {"bad",ap::VariableType::List,"a",{}}},error));
        auto step=module(ap::StepType::GetDateTime,{{"source","variable"},{"variable","date"},{"months","1"},{"days","1"},
            {"format","yyyy-MM-dd HH:mm:ss"},{"result","date"},{"textResult","formatted"},{"year","year"},{"day","day"},{"dayOfWeek","weekday"},{"dayOfYear","yearday"}});
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));QCOMPARE(context.values().value("formatted").toString(),QString("2024-03-01 12:00:00"));
        QCOMPARE(context.values().value("year").toInt(),2024);QCOMPARE(context.values().value("day").toInt(),1);QCOMPARE(context.values().value("weekday").toInt(),5);QCOMPARE(context.values().value("yearday").toInt(),61);
        step=module(ap::StepType::GetDateTime,{{"source","unixSeconds"},{"utc","true"},{"input","0"},{"result","date"},{"textResult","formatted"},{"timestamp","stamp"}});
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));QCOMPARE(context.values().value("date").toDateTime().toString(Qt::ISODate),QString("1970-01-01T00:00:00Z"));QCOMPARE(context.values().value("stamp").toLongLong(),0LL);
        step.parameters["source"]="unixMilliseconds";step.parameters["input"]="-1234";step.parameters["timestampUnit"]="milliseconds";
        QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("stamp").toLongLong(),-1234LL);
        step.parameters["utc"]="false";step.parameters["input"]="0";QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("formatted").toString(),QString("1970-01-01 00:00:00"));QCOMPARE(context.values().value("stamp").toLongLong(),0LL);
        const auto july=QDateTime(QDate(2024,7,1),QTime(12,0),QTimeZone::UTC).toMSecsSinceEpoch();step.parameters["input"]=QString::number(july);QVERIFY(ap::executeDataModule(step,context,error));
        QCOMPARE(context.values().value("formatted").toString(),QString("2024-07-01 12:00:00"));QCOMPARE(context.values().value("stamp").toLongLong(),july);
        step=module(ap::StepType::GetDateTime,{{"source","text"},{"input","29/02/2024 15:04:05"},{"parseFormat","dd/MM/yyyy HH:mm:ss"},{"parseCulture","en-GB"},
            {"result","date"},{"textResult","formatted"},{"format","MMMM dd, yyyy"},{"culture","en-US"}});
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));QCOMPARE(context.values().value("formatted").toString(),QString("February 29, 2024"));
        const auto saved=context.values();
        for(const auto& pair:QVector<QPair<QString,QString>>{{"input","bad"},{"parseFormat","dd/MM/yyyy fffff"},{"culture","bad-culture"},{"months","1.5"},{"textResult","bad"}}){
            auto invalid=step;invalid.parameters[pair.first]=pair.second;QVERIFY2(!ap::executeDataModule(invalid,context,error),qPrintable(pair.first));QVERIFY(!error.isEmpty());QCOMPARE(context.values(),saved);
        }
        auto invalid=step;invalid.parameters["textResult"]="";invalid.parameters["format"]="ffffffff";invalid.parameters["culture"]="not-a-culture";
        QVERIFY(ap::executeDataModule(invalid,context,error));
        auto now=module(ap::StepType::GetDateTime,{{"source","now"},{"result","date"}});const auto before=QDateTime::currentDateTime();QVERIFY(ap::executeDataModule(now,context,error));const auto after=QDateTime::currentDateTime();
        QVERIFY(context.values().value("date").toDateTime()>=before&&context.values().value("date").toDateTime()<=after);
        auto badStamp=module(ap::StepType::GetDateTime,{{"source","unixSeconds"},{"input","1e99"},{"result","date"}});const auto current=context.values();QVERIFY(!ap::executeDataModule(badStamp,context,error));QCOMPARE(context.values(),current);
    }
    void dateTimeModuleRunsInWorkflowAndTracksVariableReferences()
    {
        auto step=module(ap::StepType::GetDateTime,{{"source","text"},{"input","2024-02-29T12:00:00Z"},{"utc","true"},{"days","1"},
            {"result","date"},{"textResult","text"},{"timestamp","stamp"},{"format","yyyy-MM-dd HH:mm:ss"}});
        ap::Action action;action.id=ap::newId();action.title="Dates";
        action.variables={{"date",ap::VariableType::DateTime,"0",{}},{"text",ap::VariableType::Text,"",{}},{"stamp",ap::VariableType::Integer,"0",{}}};
        ap::Step returned;returned.type=ap::StepType::Return;returned.value="{text}";action.steps={step,returned};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);QVERIFY(runner.start(action,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.returnValue(),QString("2024-03-01 12:00:00"));
        auto doc=ap::starterDocument();action.id=doc.actions[0].id;doc.actions[0]=action;ap::Document restored;QString error;
        QVERIFY(ap::deserialize(ap::serialize(doc),restored,error));QVERIFY(restored==doc);
        QVERIFY(ap::stepUsesVariable(step,"date"));QVERIFY(ap::stepUsesVariable(step,"text"));
        QVERIFY(ap::renameWorkflowVariable(action,{},"date","moment",error));QCOMPARE(action.steps[0].parameters.value("result"),QString("moment"));
    }
    void textProcessing_data()
    {
        QTest::addColumn<QString>("operation");QTest::addColumn<QString>("input");QTest::addColumn<QString>("expected");
        QTest::newRow("upper")<<"upper"<<QStringLiteral("aBc中文")<<QStringLiteral("ABC中文");
        QTest::newRow("lower")<<"lower"<<"aBC"<<"abc";
        QTest::newRow("reverse")<<"reverse"<<QString::fromUtf8("A😀中")<<QString::fromUtf8("中😀A");
        QTest::newRow("trim")<<"trim"<<" \tHello\r\n"<<"Hello";
        QTest::newRow("trim-start")<<"trimStart"<<"  Hello "<<"Hello ";
        QTest::newRow("trim-end")<<"trimEnd"<<" Hello  "<<" Hello";
        QTest::newRow("url-encode")<<"urlEncode"<<"a b+c"<<"a%20b%2Bc";
        QTest::newRow("url-decode")<<"urlDecode"<<"a+b%2Bc"<<"a b+c";
        QTest::newRow("html-encode")<<"htmlEncode"<<"<x>&"<<"&lt;x&gt;&amp;";
        QTest::newRow("html-decode")<<"htmlDecode"<<"&lt;x&gt;&amp;"<<"<x>&";
        QTest::newRow("html-decode-preserves-tags")<<"htmlDecode"<<"<b>&copy;</b>"<<QStringLiteral("<b>©</b>");
        QTest::newRow("camel")<<"splitCamel"<<"thisIsXMLParser"<<"this Is XML Parser";
        QTest::newRow("base64-encode")<<"base64Encode"<<QStringLiteral("中文")<<"5Lit5paH";
        QTest::newRow("base64-decode")<<"base64Decode"<<"5Lit5paH"<<QStringLiteral("中文");
        QTest::newRow("remove-empty")<<"removeEmpty"<<"a\r\n \r\n\r\nb"<<"a\r\nb";
        QTest::newRow("collapse-empty")<<"collapseEmpty"<<"a\n\n\nb"<<"a\n\nb";
        QTest::newRow("sort")<<"sort"<<"b\na\nc"<<"a\nb\nc";
        QTest::newRow("descending")<<"sortDescending"<<"b\na\nc"<<"c\nb\na";
        QTest::newRow("reverse-lines")<<"reverseLines"<<"b\na\nc"<<"c\na\nb";
        QTest::newRow("title")<<"title"<<"hello WORLD"<<"Hello World";
        QTest::newRow("md5")<<"md5"<<"abc"<<"900150983cd24fb0d6963f7d28e17f72";
        QTest::newRow("sha1")<<"sha1"<<"abc"<<"a9993e364706816aba3e25717850c26c9cd0d89d";
        QTest::newRow("sha256")<<"sha256"<<"abc"<<"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
        QTest::newRow("json-escape")<<"jsonEscape"<<"a\n\"b"<<"\"a\\n\\\"b\"";
        QTest::newRow("unicode-decode")<<"unicodeDecode"<<"\\u4e2d\\u6587"<<QStringLiteral("中文");
    }
    void textProcessing()
    {
        QFETCH(QString,operation);QFETCH(QString,input);QFETCH(QString,expected);
        ap::ExecutionContext context;QString error;QVERIFY(context.initialize({{"result",ap::VariableType::Text,{},{}}},error));
        const auto step=module(ap::StepType::ProcessText,{{"operation",operation},{"input",input},{"result","result"}});
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));QCOMPARE(context.values().value("result").toString(),expected);
    }
    void textRangesEscapesAndMalformedInput()
    {
        ap::ExecutionContext context;QString error;QVERIFY(context.initialize({{"result",ap::VariableType::Text,{},{}}},error));
        auto step=module(ap::StepType::ProcessText,{{"operation","substring"},{"input","abcdef"},{"index","-3"},{"length","0"},{"result","result"}});
        QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("result").toString(),QString("def"));
        step.parameters["operation"]="insert";step.parameters["content"]="XX";QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("result").toString(),QString("abcXXdef"));
        step.parameters["operation"]="remove";step.parameters["length"]="2";QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("result").toString(),QString("abcf"));
        step.parameters["operation"]="padLeft";step.parameters["length"]="8";step.parameters["content"]="*";QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("result").toString(),QString("**abcdef"));
        step.parameters["operation"]="base64Decode";step.parameters["input"]="!invalid!";QVERIFY(!ap::executeDataModule(step,context,error));
        step.parameters["operation"]="formatJson";step.parameters["input"]="{invalid";QVERIFY(!ap::executeDataModule(step,context,error));
        step.parameters["operation"]="substring";step.parameters["index"]="1.5";QVERIFY(!ap::executeDataModule(step,context,error));
        step.parameters["index"]="-99";QVERIFY(!ap::executeDataModule(step,context,error));
    }
    void splitJoinAndReplacementModes()
    {
        ap::ExecutionContext context;QString error;QVERIFY(context.initialize({{"items",ap::VariableType::List,{},{}},{"result",ap::VariableType::Text,{},{}}},error));
        auto split=module(ap::StepType::SplitText,{{"input","a\r\n\r\nb"},{"separator","\\r\\n"},{"skipEmpty","true"},{"result","items"}});
        QVERIFY2(ap::executeDataModule(split,context,error),qPrintable(error));QCOMPARE(context.values().value("items").toList(),QVariantList({"a","b"}));
        auto join=module(ap::StepType::JoinList,{{"input","{items}"},{"separator","\\t"},{"result","result"}});
        QVERIFY(ap::executeDataModule(join,context,error));QCOMPARE(context.values().value("result").toString(),QString("a\tb"));
        auto replace=module(ap::StepType::ReplaceText,{{"input","a1 B22"},{"find","(?<letter>[a-z])([0-9]+)"},{"replacement","${letter}=$2$$"},{"regex","true"},{"ignoreCase","true"},{"result","result"}});
        QVERIFY2(ap::executeDataModule(replace,context,error),qPrintable(error));QCOMPARE(context.values().value("result").toString(),QString("a=1$ B=22$"));
        replace.parameters={{"operation","batch"},{"input","a b cc"},{"pairs","a|A\nb|B\ncc|||CC|CC"},{"result","result"}};
        QVERIFY(ap::executeDataModule(replace,context,error));QCOMPARE(context.values().value("result").toString(),QString("A B CC|CC"));
        replace.parameters["pairs"]="|==>\na=>A\nb=>B";QVERIFY(ap::executeDataModule(replace,context,error));QCOMPARE(context.values().value("result").toString(),QString("A B cc"));
        replace.parameters["pairs"]="missing separator";QVERIFY(!ap::executeDataModule(replace,context,error));
    }
    void listMutationAndDerivedCopies()
    {
        ap::ExecutionContext context;QString error;QVERIFY(context.initialize({{"items",ap::VariableType::List,"file11\nfile2\nfile2",{}},{"result",ap::VariableType::Object,{},{}},
            {"count",ap::VariableType::Integer,"0",{}},{"empty",ap::VariableType::Boolean,"false",{}}},error));
        auto step=module(ap::StepType::ListOperation,{{"list","items"},{"operation","naturalSort"},{"result","result"},{"count","count"},{"empty","empty"}});
        QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("result").toList().first().toString(),QString("file2"));
        QCOMPARE(context.values().value("items").toList().first().toString(),QString("file11"));
        step.parameters["operation"]="distinct";QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("count").toLongLong(),2LL);QCOMPARE(context.values().value("items").toList().size(),3);
        step.parameters["operation"]="set";step.parameters["index"]="-1";step.parameters["value"]="$= 2+3";
        QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("items").toList().last().toDouble(),5.0);
        step.parameters["operation"]="get";QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("result").toDouble(),5.0);
        step.parameters["index"]="99";QVERIFY(!ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("items").toList().size(),3);
        step.parameters["operation"]="removeRegex";step.parameters["pattern"]="^file";QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("items").toList(),QVariantList({QVariant(5.0)}));
        step.parameters["operation"]="clear";QVERIFY(ap::executeDataModule(step,context,error));QVERIFY(context.values().value("empty").toBool());QCOMPARE(context.values().value("count").toLongLong(),0LL);
    }
    void dictionaryTypesCaseAndMissingKeys()
    {
        ap::ExecutionContext context;QString error;QVERIFY(context.initialize({{"dict",ap::VariableType::Dictionary,"Name:Joe",{}},{"result",ap::VariableType::Object,{},{}},{"success",ap::VariableType::Boolean,"false",{}}},error));
        auto step=module(ap::StepType::DictionaryOperation,{{"dictionary","dict"},{"operation","get"},{"key","name"},{"ignoreCase","true"},{"result","result"},{"success","success"}});
        QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("result").toString(),QString("Joe"));QVERIFY(context.values().value("success").toBool());
        step.parameters["operation"]="set";step.parameters["key"]="COUNT";step.parameters["value"]="$= 3*4";QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("dict").toMap().value("COUNT").toDouble(),12.0);
        step.parameters["operation"]="get";step.parameters["key"]="missing";QVERIFY(ap::executeDataModule(step,context,error));QVERIFY(!context.values().value("success").toBool());
        step.parameters.remove("success");QVERIFY(!ap::executeDataModule(step,context,error));
        step.parameters={{"operation","fromQuery"},{"value","name=%E4%B8%AD%E6%96%87&symbol=a%26b"},{"result","result"}};
        QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("result").toMap().value("name").toString(),QStringLiteral("中文"));QCOMPARE(context.values().value("result").toMap().value("symbol").toString(),QString("a&b"));
    }
    void invalidInputPreservesOutputsAndFiles()
    {
        ap::ExecutionContext context;QString error;QVERIFY(context.initialize({{"result",ap::VariableType::Text,"keep",{}},{"items",ap::VariableType::List,"a\nb",{}}},error));
        auto step=module(ap::StepType::ReplaceText,{{"input","$= {missing}"},{"find","x"},{"replacement","y"},{"result","result"}});
        QVERIFY(!ap::executeDataModule(step,context,error));QVERIFY(!error.isEmpty());QCOMPARE(context.values().value("result").toString(),QString("keep"));
        step=module(ap::StepType::ListOperation,{{"list","items"},{"operation","add"},{"value","$= {missing}"}});
        QVERIFY(!ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("items").toList(),QVariantList({"a","b"}));
        QTemporaryDir directory;const auto path=directory.filePath("preserve.txt");QFile file(path);QVERIFY(file.open(QIODevice::WriteOnly));file.write("original");file.close();
        step=module(ap::StepType::WriteTextFile,{{"path",path},{"content","$= {missing}"}});QVERIFY(!ap::executeDataModule(step,context,error));
        QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),QByteArray("original"));file.close();
        QVERIFY(file.open(QIODevice::WriteOnly));file.write(QByteArray::fromHex("fffeff"));file.close();
        step=module(ap::StepType::ReadTextFile,{{"path",path},{"encoding","utf8"},{"result","result"}});QVERIFY(!ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("result").toString(),QString("keep"));
    }
    void listRemainingOperationsAndDictionaryRoundtrip()
    {
        ap::ExecutionContext context;QString error;QVERIFY(context.initialize({{"items",ap::VariableType::List,"a\nb",{}},{"result",ap::VariableType::Object,{},{}},{"dict",ap::VariableType::Dictionary,"one:1\ntwo:2",{}}},error));
        auto step=module(ap::StepType::ListOperation,{{"list","items"},{"operation","insert"},{"index","-1"},{"value","x"},{"result","result"}});
        QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("items").toList(),QVariantList({"a","x","b"}));
        step.parameters["operation"]="indexOf";QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("result").toInt(),1);
        step.parameters["operation"]="slice";step.parameters["length"]="1";QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("result").toList(),QVariantList({QVariant("b")}));
        step.parameters["operation"]="concat";step.parameters["list2"]="json:[1,true]";QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("result").toList().size(),5);QCOMPARE(context.values().value("items").toList().size(),3);
        step.parameters["operation"]="removeAt";QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("items").toList(),QVariantList({"a","x"}));
        step.parameters["operation"]="filter";step.parameters["value"]="X";QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("result").toList(),QVariantList({QVariant("x")}));QCOMPARE(context.values().value("items").toList().size(),2);
        step=module(ap::StepType::DictionaryOperation,{{"dictionary","dict"},{"operation","invert"},{"result","result"}});
        QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("result").toMap().value("1").toString(),QString("one"));
        step.parameters["operation"]="toQuery";QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("result").toString(),QString("one=1&two=2"));
        step.parameters["operation"]="keys";QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("result").toList(),QVariantList({"one","two"}));
        step.parameters["operation"]="values";QVERIFY(ap::executeDataModule(step,context,error));QCOMPARE(context.values().value("result").toList(),QVariantList({"1","2"}));
    }
    void textFileEncodingRoundtrip_data()
    {
        QTest::addColumn<QString>("encoding");for(const auto* encoding:{"utf8","utf8bom","utf16le","utf16be","gb18030"})QTest::newRow(encoding)<<QString(encoding);
    }
    void textFileEncodingRoundtrip()
    {
        QFETCH(QString,encoding);QTemporaryDir directory;const auto path=directory.filePath(QStringLiteral("中文 文件.txt"));
        ap::ExecutionContext context;QString error;QVERIFY(context.initialize({{"result",ap::VariableType::Text,{},{}}},error));const auto text=QString::fromUtf8("中文😀\r\nabc");
        auto write=module(ap::StepType::WriteTextFile,{{"path",path},{"encoding",encoding},{"content",text}});QVERIFY2(ap::executeDataModule(write,context,error),qPrintable(error));
        auto read=module(ap::StepType::ReadTextFile,{{"path",path},{"encoding",encoding},{"result","result"}});QVERIFY2(ap::executeDataModule(read,context,error),qPrintable(error));QCOMPARE(context.values().value("result").toString(),text);
        if(encoding!="gb18030"){read.parameters["encoding"]="auto";QVERIFY2(ap::executeDataModule(read,context,error),qPrintable(error));QCOMPARE(context.values().value("result").toString(),text);}
        write.parameters["content"]="$= {missing}";QVERIFY(!ap::executeDataModule(write,context,error));QFile preserved(path);QVERIFY(preserved.open(QIODevice::ReadOnly));QVERIFY(preserved.size()>0);
    }
    void nestedWorkflowRunsDataPipelineAndPersistsParameters()
    {
        QTemporaryDir directory;const auto path=directory.filePath("output.txt");
        const auto split=module(ap::StepType::SplitText,{{"input","B,A,B"},{"separator",","},{"result","items"}});
        const auto unique=module(ap::StepType::ListOperation,{{"list","items"},{"operation","distinct"},{"result","items"}});
        const auto join=module(ap::StepType::JoinList,{{"input","{items}"},{"separator","|"},{"result","text"}});
        ap::Step group;group.type=ap::StepType::Group;group.children={split,unique,join,module(ap::StepType::WriteTextFile,{{"path",path},{"content","$$结果:{text}"}}),
            module(ap::StepType::ReadTextFile,{{"path",path},{"result","text"}}),{ap::StepType::CopyText,"{text}",{},{}}};
        auto doc=ap::starterDocument();auto& action=doc.actions[0];action.variables={{"items",ap::VariableType::List,{},{}},{"text",ap::VariableType::Text,{},{}}};action.steps={group};
        ap::Document restored;QString error;QVERIFY2(ap::deserialize(ap::serialize(doc),restored,error),qPrintable(error));QVERIFY(restored==doc);
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);QVERIFY2(runner.start(restored.actions[0],0),qPrintable(ap::validateAction(action)));QVERIFY(done.wait(1000));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));QCOMPARE(QApplication::clipboard()->text(),QStringLiteral("结果:B|A"));
        action.steps[0].children[0].parameters["result"]="missing";QVERIFY(!ap::validateAction(action).isEmpty());
    }
    void screenCaptureModuleValidatesAndRoundTrips()
    {
        const auto fields=ap::dataModuleFields(ap::StepType::ScreenCapture);
        QVERIFY(std::any_of(fields.cbegin(),fields.cend(),[](const ap::ModuleField& field){return field.key=="source";}));
        auto step=module(ap::StepType::ScreenCapture,{{"source","region"},{"x","10"},{"y","20"},{"width","320"},{"height","240"},
            {"path","capture.png"},{"clipboard","false"},{"result","saved"}});
        QVERIFY(ap::validateDataModule(step).isEmpty());
        auto invalid=step;invalid.parameters["width"]="0";QVERIFY(!ap::validateDataModule(invalid).isEmpty());
        invalid=step;invalid.parameters["source"]="unknown";QVERIFY(!ap::validateDataModule(invalid).isEmpty());
        invalid=step;invalid.parameters["path"].clear();invalid.parameters["clipboard"]="false";QVERIFY(!ap::validateDataModule(invalid).isEmpty());
        auto document=ap::starterDocument();document.actions[0].steps={step};ap::Document restored;QString error;
        QVERIFY2(ap::deserialize(ap::serialize(document),restored,error),qPrintable(error));QCOMPARE(restored,document);
        QVERIFY(ap::stepTypeKey(ap::StepType::ScreenCapture)==QStringLiteral("screenCapture"));
        QVERIFY(ap::stepTypeLabel(ap::StepType::ScreenCapture)==QStringLiteral("屏幕截图"));
    }
    void systemModulesValidateAndCheckPathOutputs()
    {
        for(const auto type:{ap::StepType::CheckPathExists,ap::StepType::CheckProcessExists,ap::StepType::GetActiveProcessInfo,
                             ap::StepType::GetExplorerPath,ap::StepType::GetWindowTitle}){
            QVERIFY(ap::isDataModule(type));
            QVERIFY(!ap::dataModuleFields(type).isEmpty());
        }
        QTemporaryDir directory;const auto path=directory.filePath("hash.txt");QFile file(path);QVERIFY(file.open(QIODevice::WriteOnly));file.write("abc");file.close();
        ap::ExecutionContext context;QString error;QVERIFY(context.initialize({
            {"exists",ap::VariableType::Boolean,"false",{}},{"size",ap::VariableType::Integer,"0",{}},{"crc",ap::VariableType::Text,{},{}},
            {"md5",ap::VariableType::Text,{},{}},{"files",ap::VariableType::Integer,"0",{}},{"system",ap::VariableType::Boolean,"false",{}},
            {"result",ap::VariableType::Text,"keep",{}}},error));
        const auto step=module(ap::StepType::CheckPathExists,{{"path",path},{"isExists","exists"},{"fileLength","size"},{"crc32hash","crc"},
            {"md5hash","md5"},{"fileCount","files"},{"isSystem","system"},{"metaData","result"}});
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));QVERIFY(context.values().value("exists").toBool());QCOMPARE(context.values().value("size").toLongLong(),3LL);
        QCOMPARE(context.values().value("crc").toString(),QStringLiteral("352441c2"));QCOMPARE(context.values().value("md5").toString(),QStringLiteral("900150983cd24fb0d6963f7d28e17f72"));
        const auto invalid=module(ap::StepType::GetWindowTitle,{{"which","findWindow"},{"useRegex","true"},{"windowName","["}});
        QVERIFY(!ap::validateDataModule(invalid).isEmpty());
    }
    void clipboardModulesReadTextImageAndFiles()
    {
        QString error;
        ap::ExecutionContext context;
        QVERIFY2(context.initialize({
            {"text",ap::VariableType::Text,"keep",{}},
            {"image",ap::VariableType::Object,{},{}},
            {"files",ap::VariableType::List,{},{}},
            {"success",ap::VariableType::Boolean,"false",{}},
            {"elapsed",ap::VariableType::Integer,"0",{}}
        },error),qPrintable(error));

        QApplication::clipboard()->setText(QStringLiteral("clipboard text"));
        auto text=module(ap::StepType::GetClipboardText,{{"output","text"},{"isSuccess","success"},{"elapsedMs","elapsed"},{"stopIfFail","true"}});
        QVERIFY2(ap::validateDataModule(text).isEmpty(),qPrintable(ap::validateDataModule(text)));
        QVERIFY2(ap::executeDataModule(text,context,error),qPrintable(error));
        QCOMPARE(context.values().value("text").toString(),QStringLiteral("clipboard text"));
        QVERIFY(context.values().value("success").toBool());
        QVERIFY(context.values().value("elapsed").toLongLong()>=0);

        QImage image(13,9,QImage::Format_ARGB32);image.fill(QColor("#316fa8"));
        QApplication::clipboard()->setImage(image);
        auto imageStep=module(ap::StepType::GetClipboardImage,{{"output","image"},{"isSuccess","success"},{"elapsedMs","elapsed"},{"stopIfFail","true"}});
        QVERIFY2(ap::executeDataModule(imageStep,context,error),qPrintable(error));
        const auto copied=context.values().value("image").value<QImage>();
        QVERIFY(!copied.isNull());QCOMPARE(copied.size(),image.size());QCOMPARE(copied.pixelColor(0,0),image.pixelColor(0,0));

        QTemporaryDir directory;const auto first=directory.filePath(QStringLiteral("one.txt"));
        const auto second=directory.filePath(QStringLiteral("two.txt"));
        {QFile file(first);QVERIFY(file.open(QIODevice::WriteOnly));file.write("one");}
        {QFile file(second);QVERIFY(file.open(QIODevice::WriteOnly));file.write("two");}
        auto* mime=new QMimeData;mime->setUrls({QUrl::fromLocalFile(first),QUrl::fromLocalFile(second)});QApplication::clipboard()->setMimeData(mime);
        auto files=module(ap::StepType::GetClipboardFiles,{{"output","files"},{"isSuccess","success"},{"elapsedMs","elapsed"},{"stopIfFail","true"}});
        QVERIFY2(ap::executeDataModule(files,context,error),qPrintable(error));
        const auto paths=context.values().value("files").toList();QCOMPARE(paths.size(),2);QCOMPARE(paths[0].toString(),first);QCOMPARE(paths[1].toString(),second);
        auto selected=module(ap::StepType::GetSelectedFiles,{{"output","files"},{"isSuccess","success"},{"elapsedMs","elapsed"},{"stopIfFail","true"}});
        ap::ModuleServices selectionServices;
        selectionServices.selectedFiles=[&](ap::platform::Window,QStringList& paths,QString&){paths={first,second};return true;};
        QVERIFY2(ap::executeDataModule(selected,context,error,selectionServices),qPrintable(error));
        QCOMPARE(context.values().value("files").toList().size(),2);

        QApplication::clipboard()->clear();files.parameters["stopIfFail"]="false";
        QVERIFY2(ap::executeDataModule(files,context,error),qPrintable(error));
        QVERIFY(!context.values().value("success").toBool());
    }
    void selectionRulesMatchNamesPathsRegexAndPinyin_data()
    {
        QTest::addColumn<QString>("rules");QTest::addColumn<QStringList>("expected");QTest::addColumn<bool>("valid");
        const QString chinese=QStringLiteral("C:/fixture/文件10.txt"),second=QStringLiteral("C:/fixture/文件2.txt"),other="C:/fixture/Report.TXT";
        QTest::newRow("name")<<QStringLiteral("文件10.txt")<<QStringList{chinese}<<true;
        QTest::newRow("case-insensitive")<<QString("report.txt")<<QStringList{other}<<true;
        QTest::newRow("full-path")<<QStringLiteral("c:\\fixture\\文件2.txt")<<QStringList{second}<<true;
        QTest::newRow("wrong-parent")<<QStringLiteral("C:/different/文件2.txt")<<QStringList{}<<true;
        QTest::newRow("regex")<<QStringLiteral("regex:^文件[0-9]+\\.txt$")<<QStringList{chinese,second}<<true;
        QTest::newRow("regex-case-sensitive")<<QString("regex:^report")<<QStringList{}<<true;
        QTest::newRow("regex-option")<<QString("regex:(?i)^report")<<QStringList{other}<<true;
        QTest::newRow("pinyin-full")<<QString("pinyin:wenjian")<<QStringList{chinese,second}<<true;
        QTest::newRow("pinyin-initials")<<QString("pinyin:WJ")<<QStringList{chinese,second}<<true;
        QTest::newRow("pinyin-mixed")<<QString("pinyin:wj10")<<QStringList{chinese}<<true;
        QTest::newRow("pinyin-spaces")<<QString("pinyin:Wen Jian")<<QStringList{chinese,second}<<true;
        QTest::newRow("pinyin-latin")<<QString("pinyin:report")<<QStringList{other}<<true;
        QTest::newRow("union-and-dedup")<<QStringLiteral("文件2.txt\r\nregex:^文件\r\n文件2.txt")<<QStringList{chinese,second}<<true;
        QTest::newRow("empty-clears")<<QString(" \r\n")<<QStringList{}<<true;
        QTest::newRow("no-wildcard-expansion")<<QString("*.txt")<<QStringList{}<<true;
        QTest::newRow("bad-regex")<<QString("regex:[")<<QStringList{}<<false;
        QTest::newRow("empty-pinyin")<<QString("pinyin: ")<<QStringList{}<<false;
    }
    void selectionRulesMatchNamesPathsRegexAndPinyin()
    {
        QFETCH(QString,rules);QFETCH(QStringList,expected);QFETCH(bool,valid);
        const QStringList paths{QStringLiteral("C:/fixture/文件10.txt"),QStringLiteral("C:/fixture/文件2.txt"),"C:/fixture/Report.TXT",QStringLiteral("C:/fixture/文件2.txt")};
        QStringList matched;QString error;
        QCOMPARE(ap::matchExplorerSelectionRules(rules,paths,matched,error),valid);
        QCOMPARE(matched,expected);QCOMPARE(error.isEmpty(),valid);
    }
    void setSelectedFilesValidatesBeforeNativeChange_data()
    {
        QTest::addColumn<QString>("mode");
        for(const auto* mode:{"current","explicit","hex","expression","empty","noOutput","badOutput","badHandle","badRegex","cancelled","nativeFailure","actualInvalidWindow"})
            QTest::newRow(mode)<<QString(mode);
    }
    void setSelectedFilesValidatesBeforeNativeChange()
    {
        QFETCH(QString,mode);QString error;ap::ExecutionContext context;
        QVERIFY(context.initialize({{"count",ap::VariableType::Integer,"42",{}},{"rules",ap::VariableType::Text,"file.txt",{}},
            {"window",ap::VariableType::Text,"456",{}},{"bad",ap::VariableType::List,"keep",{}}},error));
        const auto before=context.values();auto step=module(ap::StepType::GetSelectedFiles,{{"operation","set"},{"paths","file.txt"},{"count","count"}});
        ap::ModuleServices services;services.targetWindow=123;int calls=0;ap::platform::Window seen=0;QString seenRules;
        services.setSelectedFiles=[&](ap::platform::Window target,const QString& rules,int& count,QString& message,const std::function<bool()>&){
            ++calls;seen=target;seenRules=rules;if(mode=="nativeFailure"){message="native error";return false;}count=rules.isEmpty()?0:2;return true;
        };
        if(mode=="explicit")step.parameters["hWnd"]="456";
        if(mode=="hex")step.parameters["hWnd"]="0x1c8";
        if(mode=="expression"){step.parameters["hWnd"]="{window}";step.parameters["paths"]="{rules}";}
        if(mode=="empty")step.parameters["paths"]="";
        if(mode=="noOutput")step.parameters.remove("count");
        if(mode=="badOutput")step.parameters["count"]="bad";
        if(mode=="badHandle")step.parameters["hWnd"]="-2";
        if(mode=="badRegex")step.parameters["paths"]="regex:[";
        if(mode=="cancelled")services.cancelled=[]{return true;};
        if(mode=="actualInvalidWindow"){services.targetWindow=1;services.setSelectedFiles={};}
        const bool failing=QStringList{"badOutput","badHandle","badRegex","cancelled","nativeFailure","actualInvalidWindow"}.contains(mode);
        QCOMPARE(ap::executeDataModule(step,context,error,services),!failing);
        if(failing){QCOMPARE(context.values(),before);QVERIFY(!error.isEmpty());QCOMPARE(calls,mode=="nativeFailure"?1:0);}
        else {
            QCOMPARE(calls,1);QCOMPARE(seen,ap::platform::Window(QStringList{"explicit","hex","expression"}.contains(mode)?456:123));
            QCOMPARE(seenRules,mode=="empty"?QString():QString("file.txt"));
            QCOMPARE(context.values().value("count").toInt(),mode=="noOutput"?42:mode=="empty"?0:2);
        }
        ap::Document doc=ap::starterDocument();doc.actions[0].steps={step};ap::Document loaded;
        QVERIFY(ap::deserialize(ap::serialize(doc),loaded,error));QCOMPARE(loaded.actions[0].steps[0].parameters,step.parameters);
    }
    void selectionRulesCancellationDoesNotReturnPartialMatches()
    {
        QStringList matched;QString error;int checks=0;
        QVERIFY(!ap::matchExplorerSelectionRules("regex:.*",{"C:/a","C:/b","C:/c"},matched,error,[&]{return ++checks==3;}));
        QVERIFY(matched.isEmpty());QVERIFY(error.contains(QStringLiteral("取消")));
    }
    void setSelectedFilesChangesIsolatedLiveExplorer()
    {
        const auto root=qEnvironmentVariable("ACTIONPANEL_TEST_SET_SELECTION_ROOT");
        if(root.isEmpty())QSKIP("Isolated live Explorer fixture not configured");
        bool valid=false;const auto hwnd=qEnvironmentVariable("ACTIONPANEL_TEST_SET_SELECTION_HWND").toULongLong(&valid);QVERIFY(valid);
        QString error;ap::ExecutionContext context;QVERIFY(context.initialize({{"count",ap::VariableType::Integer,"0",{}},{"paths",ap::VariableType::List,{},{}},
            {"rules",ap::VariableType::Text,{},{}},{"ok",ap::VariableType::Boolean,"false",{}}},error));
        ap::ModuleServices services;services.targetWindow=hwnd;int fallbacks=0;
        services.copySelectedFiles=[&](ap::platform::Window,int,const std::function<bool()>&){++fallbacks;return ap::platform::SelectionCaptureResult{};};
        const QVector<QPair<QString,QStringList>> cases{
            {"alpha.txt",{"alpha.txt"}},{"regex:^.*\\.txt$",{"alpha.txt",QStringLiteral("文件2.txt")}},
            {QStringLiteral("资料"),{QStringLiteral("资料")}},{"pinyin:zl",{QStringLiteral("资料")}},
            {"pinyin:wenjian",{QStringLiteral("文件2.txt")}},{"pinyin:wj2",{QStringLiteral("文件2.txt")}},
            {QDir(root).filePath("beta.log"),{"beta.log"}},{"alpha.txt\nbeta.log",{"alpha.txt","beta.log"}},
            {"missing.txt",{}},{"alpha.txt",{"alpha.txt"}},{"",{}}};
        for(const auto& test:cases){
            auto setting=module(ap::StepType::GetSelectedFiles,{{"operation","set"},{"paths","{rules}"},{"count","count"}});
            QVERIFY(context.assign("rules",test.first,error));QVERIFY2(ap::executeDataModule(setting,context,error,services),qPrintable(error));
            qInfo()<<"Selection rule"<<test.first<<"selected"<<context.values().value("count").toInt();
            QCOMPARE(context.values().value("count").toInt(),test.second.size());
            QVERIFY(context.assign("paths",QVariantList{},error));
            const auto read=module(ap::StepType::GetSelectedFiles,{{"output","paths"},{"stopIfFail","false"}});
            QVERIFY2(ap::executeDataModule(read,context,error,services),qPrintable(error));QStringList actual;
            for(const auto& path:context.values().value("paths").toList())actual.append(QFileInfo(path.toString()).fileName());
            auto expected=test.second;actual.sort();expected.sort();QCOMPARE(actual,expected);
        }
        QCOMPARE(fallbacks,0);
    }
    void selectedFilesUsesShellBeforeCopyAndCommitsAllOutputs_data()
    {
        QTest::addColumn<QString>("mode");
        for(const auto* mode:{"native","empty","copy","copyEmpty","nameAsc","nameDesc","pathAsc","pathDesc","badOutput","badStatus","badCount","preCancel","nativeCancel","copyCancel","badWait","badSort"})
            QTest::newRow(mode)<<QString(mode);
    }
    void selectedFilesUsesShellBeforeCopyAndCommitsAllOutputs()
    {
        QFETCH(QString,mode);
        QTemporaryDir directory;QVERIFY(directory.isValid());
        const auto first=directory.filePath(QStringLiteral("文件10.txt")),second=directory.filePath(QStringLiteral("文件2.txt"));
        QString error;ap::ExecutionContext context;
        QVERIFY(context.initialize({{"paths",ap::VariableType::List,"keep",{}},{"path",ap::VariableType::Text,"keep",{}},
            {"names",ap::VariableType::List,"keep",{}},{"name",ap::VariableType::Text,"keep",{}},
            {"ok",ap::VariableType::Boolean,"true",{}},{"count",ap::VariableType::Integer,"42",{}},
            {"elapsed",ap::VariableType::Integer,"0",{}},{"bad",ap::VariableType::List,"keep",{}}},error));
        const auto before=context.values();
        auto step=module(ap::StepType::GetSelectedFiles,{{"output","paths"},{"firstPath","path"},{"names","names"},{"firstName","name"},
            {"count","count"},{"isSuccess","ok"},{"elapsedMs","elapsed"},{"waitClipboardMs","$=125 + 125"},{"stopIfFail","false"}});
        if(mode=="nameAsc"||mode=="nameDesc"||mode=="pathAsc"||mode=="pathDesc")step.parameters["sortBy"]=mode;
        if(mode=="badOutput")step.parameters["firstName"]="missing";
        if(mode=="badStatus")step.parameters["isSuccess"]="bad";
        if(mode=="badCount")step.parameters["count"]="bad";
        if(mode=="badWait")step.parameters["waitClipboardMs"]="60001";
        if(mode=="badSort")step.parameters["sortBy"]="invalid";
        const bool copy=mode=="copy"||mode=="copyEmpty"||mode=="copyCancel";
        bool cancelled=mode=="preCancel";int reads=0,copies=0;
        ap::ModuleServices services;services.targetWindow=12345;
        services.cancelled=[&]{return cancelled;};
        services.selectedFiles=[&](ap::platform::Window target,QStringList& paths,QString&){
            ++reads;if(target!=12345)return false;
            paths={first,second};
            if(mode=="nativeCancel")cancelled=true;
            if(mode=="empty")paths.clear();
            return !copy;
        };
        services.copySelectedFiles=[&](ap::platform::Window target,int wait,const std::function<bool()>& cancel){
            ++copies;ap::platform::SelectionCaptureResult result;
            if(target!=12345||wait!=250||!cancel||cancel())return result;
            if(mode=="copyCancel")cancelled=true;
            if(mode!="copyEmpty")result.urls={QUrl::fromLocalFile(first),QUrl("https://example.invalid/stale"),QUrl::fromLocalFile(second)};
            return result;
        };
        // Other desktop processes can briefly hold the system clipboard.
        // Establish the fixture before testing the module, without skipping assertions.
        for(int attempt=0;attempt<30;++attempt){
            auto* stale=new QMimeData;stale->setText("stale clipboard");stale->setUrls({QUrl::fromLocalFile(directory.filePath("stale.txt"))});
            QApplication::clipboard()->setMimeData(stale);
            if(QApplication::clipboard()->text()==QString("stale clipboard"))break;
            QTest::qWait(50);
        }
        QTRY_COMPARE_WITH_TIMEOUT(QApplication::clipboard()->text(),QString("stale clipboard"),2000);
        const bool failed=mode.startsWith("bad")||mode.endsWith("Cancel");
        const bool result=ap::executeDataModule(step,context,error,services);
        QCOMPARE(result,!failed);
        const bool early=mode=="preCancel"||mode=="badWait"||mode=="badSort";
        QCOMPARE(reads,early?0:1);QCOMPARE(copies,copy?1:0);
        QTRY_COMPARE_WITH_TIMEOUT(QApplication::clipboard()->text(),QString("stale clipboard"),2000);
        QTRY_COMPARE_WITH_TIMEOUT(QApplication::clipboard()->mimeData()->urls().size(),1,2000);
        QCOMPARE(QApplication::clipboard()->mimeData()->urls().first().toLocalFile(),directory.filePath("stale.txt"));
        if(failed){QVERIFY(!error.isEmpty());QCOMPARE(context.values(),before);}
        else if(mode=="empty"||mode=="copyEmpty"){
            QCOMPARE(context.values().value("paths"),before.value("paths"));QCOMPARE(context.values().value("path"),before.value("path"));
            QCOMPARE(context.values().value("names"),before.value("names"));QCOMPARE(context.values().value("name"),before.value("name"));
            QVERIFY(!context.values().value("ok").toBool());QCOMPARE(context.values().value("count").toInt(),0);
            step.parameters["stopIfFail"]="true";const auto saved=context.values();
            QVERIFY(!ap::executeDataModule(step,context,error,services));QCOMPARE(context.values(),saved);
        }else{
            const bool ascending=mode=="nameAsc"||mode=="pathAsc";
            const auto expected=ascending?QVariantList{second,first}:QVariantList{first,second};
            QCOMPARE(context.values().value("paths").toList(),expected);
            QCOMPARE(context.values().value("path").toString(),expected.first().toString());
            QCOMPARE(context.values().value("names").toList(),QVariantList({QFileInfo(expected[0].toString()).fileName(),QFileInfo(expected[1].toString()).fileName()}));
            QCOMPARE(context.values().value("name").toString(),QFileInfo(expected[0].toString()).fileName());
            QCOMPARE(context.values().value("count").toInt(),2);QVERIFY(context.values().value("ok").toBool());
        }
        auto doc=ap::starterDocument();doc.actions[0].steps={step};ap::Document loaded;
        QVERIFY(ap::deserialize(ap::serialize(doc),loaded,error));QCOMPARE(loaded.actions[0].steps[0].parameters,step.parameters);
    }
    void selectedFilesReadsLiveExplorerWithoutClipboardFallback()
    {
        if(qEnvironmentVariableIsEmpty("ACTIONPANEL_TEST_SELECTION_HWND"))QSKIP("Live Explorer selection handle not configured");
        bool valid=false;const auto target=qEnvironmentVariable("ACTIONPANEL_TEST_SELECTION_HWND").toULongLong(&valid);
        QVERIFY(valid);QFile expectedFile(qEnvironmentVariable("ACTIONPANEL_TEST_SELECTION_JSON"));QVERIFY(expectedFile.open(QIODevice::ReadOnly));
        const auto expected=QJsonDocument::fromJson(expectedFile.readAll()).array();QVariantList paths;
        for(const auto& value:expected)paths.append(QDir::fromNativeSeparators(value.toString()));
        QString error;ap::ExecutionContext context;
        QVERIFY(context.initialize({{"paths",ap::VariableType::List,{},{}},{"count",ap::VariableType::Integer,"0",{}},{"ok",ap::VariableType::Boolean,"false",{}}},error));
        auto step=module(ap::StepType::GetSelectedFiles,{{"output","paths"},{"count","count"},{"isSuccess","ok"},{"stopIfFail","false"}});
        ap::ModuleServices services;services.targetWindow=target;int fallbacks=0;
        services.copySelectedFiles=[&](ap::platform::Window,int,const std::function<bool()>&){++fallbacks;return ap::platform::SelectionCaptureResult{};};
        QVERIFY2(ap::executeDataModule(step,context,error,services),qPrintable(error));QCOMPARE(fallbacks,0);
        QCOMPARE(context.values().value("paths").toList(),paths);QCOMPARE(context.values().value("count").toInt(),paths.size());
        QCOMPARE(context.values().value("ok").toBool(),!paths.isEmpty());
    }
    void copiedSelectionsResolveOnlyVerifiedPaths_data()
    {
        QTest::addColumn<QString>("mode");
        for(const auto* mode:{"absolute","quoted","localUrl","names","directory","duplicate","mixed","noBase","badBase","relativeParent","relativeChild","driveRelative","missing","plainText","remoteUrl","urlPriority","remoteUrlsOnly","paddedText","embeddedNull","nullOnly","empty"})QTest::newRow(mode)<<QString(mode);
    }
    void copiedSelectionsResolveOnlyVerifiedPaths()
    {
        QFETCH(QString,mode);QTemporaryDir folder;QVERIFY(folder.isValid());
        const auto first=folder.filePath(QStringLiteral("文件 alpha.txt")),second=folder.filePath("beta.txt"),directory=folder.filePath("subfolder");
        for(const auto& path:{first,second}){QFile file(path);QVERIFY(file.open(QIODevice::WriteOnly));file.write("fixture");}
        QVERIFY(QDir().mkpath(directory));ap::platform::SelectionCaptureResult capture;QString base;QStringList expected;
        if(mode=="absolute"){capture.text=QDir::toNativeSeparators(first)+"\r\n"+second;expected={first,second};}
        if(mode=="quoted"){capture.text='"'+first+'"';expected={first};}
        if(mode=="localUrl"){capture.text=QUrl::fromLocalFile(first).toString(QUrl::FullyEncoded);expected={first};}
        if(mode=="names"){base=folder.path();capture.text=QStringLiteral("文件 alpha.txt\nbeta.txt");expected={first,second};}
        if(mode=="directory"){base=folder.path();capture.text="subfolder";expected={directory};}
        if(mode=="duplicate"){capture.text=first+'\n'+first;expected={first};}
        if(mode=="mixed"){capture.text=first+"\nnot a file";}
        if(mode=="noBase"){capture.text="beta.txt";}
        if(mode=="badBase"){base=second;capture.text="beta.txt";}
        if(mode=="relativeParent"){base=folder.path();capture.text="../beta.txt";}
        if(mode=="relativeChild"){base=folder.path();capture.text="subfolder/../beta.txt";}
        if(mode=="driveRelative"){base=folder.path();capture.text="C:beta.txt";}
        if(mode=="missing"){capture.text=folder.filePath("missing.txt");}
        if(mode=="plainText"){capture.text="just some text";}
        if(mode=="remoteUrl"){capture.text="https://example.invalid/beta.txt";}
        if(mode=="urlPriority"){capture.urls={QUrl::fromLocalFile(second)};capture.text=first;expected={second};}
        if(mode=="remoteUrlsOnly"){capture.urls={QUrl("https://example.invalid/file")};capture.text=first;}
        if(mode=="paddedText"){capture.text=first+QChar(0)+QChar(0);expected={first};}
        if(mode=="embeddedNull"){capture.text=first+QChar(0)+second;}
        if(mode=="nullOnly"){capture.text=QString(2,QChar(0));}
        QCOMPARE(ap::copiedSelectionPaths(capture,base),expected);
        QString error;ap::ExecutionContext context;QVERIFY(context.initialize({{"paths",ap::VariableType::List,{},{}},{"count",ap::VariableType::Integer,"99",{}},{"ok",ap::VariableType::Boolean,"true",{}}},error));
        ap::ModuleServices services;services.targetWindow=1;services.selectedFiles=[](ap::platform::Window,QStringList&,QString&){return false;};
        services.copySelectedFiles=[&](ap::platform::Window,int,const std::function<bool()>&){return capture;};
        const auto step=module(ap::StepType::GetSelectedFiles,{{"output","paths"},{"count","count"},{"isSuccess","ok"},{"stopIfFail","false"}});
        QVERIFY2(ap::executeDataModule(step,context,error,services),qPrintable(error));
        const auto moduleExpected=ap::copiedSelectionPaths(capture);QVariantList actualExpected;
        for(const auto& path:moduleExpected)actualExpected.append(path);
        QCOMPARE(context.values().value("paths").toList(),actualExpected);
        QCOMPARE(context.values().value("count").toInt(),moduleExpected.size());QCOMPARE(context.values().value("ok").toBool(),!moduleExpected.isEmpty());
    }
    void selectedFilesCopiesFromLiveThirdPartyManager()
    {
        if(qEnvironmentVariableIsEmpty("ACTIONPANEL_TEST_COPY_SELECTION_HWND"))QSKIP("Live third-party file manager not configured");
        bool valid=false;const auto target=qEnvironmentVariable("ACTIONPANEL_TEST_COPY_SELECTION_HWND").toULongLong(&valid);QVERIFY(valid);
        QFile expectedFile(qEnvironmentVariable("ACTIONPANEL_TEST_COPY_SELECTION_JSON"));QVERIFY(expectedFile.open(QIODevice::ReadOnly));
        const auto expected=QJsonDocument::fromJson(expectedFile.readAll()).array();QStringList wanted;
        for(const auto& value:expected)wanted.append(QDir::fromNativeSeparators(value.toString()));wanted.sort();
        QMap<QString,QByteArray> previous;
        auto* clipboard=QApplication::clipboard();QVERIFY(clipboard);
        if(const auto* content=clipboard->mimeData())for(const auto& format:content->formats())previous.insert(format,content->data(format));
        const auto restore=qScopeGuard([&]{
            auto* content=new QMimeData;
            for(auto it=previous.cbegin();it!=previous.cend();++it)content->setData(it.key(),it.value());
            clipboard->setMimeData(content);
        });
        const QMap<QString,QByteArray> sentinel{{"text/plain","ActionPanel clipboard preservation fixture"},
            {"application/x-actionpanel-test-preserve",QByteArray::fromHex("0001ff020061")}};
        const auto prepared=[&]{
            const auto* content=clipboard->mimeData();if(!content)return false;
            for(auto it=sentinel.cbegin();it!=sentinel.cend();++it)if(content->data(it.key())!=it.value())return false;
            return true;
        };
        for(int attempt=0;attempt<10&&!prepared();++attempt){
            auto* content=new QMimeData;
            for(auto it=sentinel.cbegin();it!=sentinel.cend();++it)content->setData(it.key(),it.value());
            clipboard->setMimeData(content);QTest::qWait(20);
        }
        QVERIFY(prepared());
        QString error;ap::ExecutionContext context;
        QVERIFY(context.initialize({{"paths",ap::VariableType::List,{},{}},{"count",ap::VariableType::Integer,"0",{}},{"ok",ap::VariableType::Boolean,"false",{}}},error));
        const auto step=module(ap::StepType::GetSelectedFiles,{{"output","paths"},{"count","count"},{"isSuccess","ok"},{"waitClipboardMs","1500"}});
        ap::ModuleServices services;services.targetWindow=target;int fallbacks=0;
        services.copySelectedFiles=[&](ap::platform::Window window,int wait,const std::function<bool()>& cancel){
            ++fallbacks;
            const bool restored=ap::platform::restoreWindow(window);
            qInfo()<<"Target activation"<<restored<<"foreground"<<ap::platform::foregroundWindow()<<"target"<<window;
            if(!restored)return ap::platform::SelectionCaptureResult{};
            const auto copied=ap::platform::captureSelectedContent(window,{},wait,cancel);
            qInfo()<<"Copy manager"<<ap::platform::processName(window)<<"returned"<<copied.urls.size()<<"URLs and text"<<copied.text;return copied;
        };
        for(int run=1;run<=4;++run){
            QTRY_COMPARE(ap::platform::foregroundWindow(),static_cast<ap::platform::Window>(target));
            QTRY_VERIFY(ap::platform::modifiersReleased());
            if(run==4)services.copySelectedFiles={};
            QVERIFY2(ap::executeDataModule(step,context,error,services),qPrintable(error));QCOMPARE(fallbacks,std::min(run,3));
            QStringList actual;for(const auto& path:context.values().value("paths").toList())actual.append(path.toString());actual.sort();
            QCOMPARE(actual,wanted);QCOMPARE(context.values().value("count").toInt(),wanted.size());QVERIFY(context.values().value("ok").toBool());
            const auto* restored=clipboard->mimeData();QVERIFY(restored);
            for(auto it=sentinel.cbegin();it!=sentinel.cend();++it)QCOMPARE(restored->data(it.key()),it.value());
            qInfo()<<"Live third-party run"<<run<<"returned"<<actual.size()<<"paths and restored"<<sentinel.size()<<"clipboard formats";
        }
    }
    void filePickerModulesExposeParametersAndValidateOutput()
    {
        auto file=module(ap::StepType::SelectFile,{{"title","选择测试文件"},{"initialPath","C:/"},{"output","picked"},{"isSuccess","ok"}});
        QVERIFY2(ap::validateDataModule(file).isEmpty(),qPrintable(ap::validateDataModule(file)));
        QCOMPARE(ap::stepTypeKey(ap::StepType::SelectFile),QStringLiteral("selectFile"));
        QCOMPARE(ap::stepTypeLabel(ap::StepType::SelectFolder),QStringLiteral("选择文件夹"));
        const auto fields=ap::dataModuleFields(ap::StepType::SelectFile);
        QVERIFY(std::any_of(fields.cbegin(),fields.cend(),[](const ap::ModuleField& f){ return f.key==QStringLiteral("filter"); }));
        QVERIFY(std::any_of(fields.cbegin(),fields.cend(),[](const ap::ModuleField& f){ return f.key==QStringLiteral("operation"); }));
        file.parameters["multiple"]="yes";QVERIFY(!ap::validateDataModule(file).isEmpty());
        file.parameters["multiple"]="true";QVERIFY(ap::validateDataModule(file).isEmpty());
        file.type=ap::StepType::SelectFolder;QVERIFY(!ap::validateDataModule(file).isEmpty());
        const auto folderFields=ap::dataModuleFields(file.type);
        QVERIFY(std::none_of(folderFields.cbegin(),folderFields.cend(),[](const ap::ModuleField& f){return f.key=="multiple"||f.key=="filter";}));
        file.parameters["multiple"]="false";
        file.parameters.remove("output");
        QVERIFY(ap::validateDataModule(file).isEmpty());
        file.parameters["cancelStops"]="yes";QVERIFY(!ap::validateDataModule(file).isEmpty());
        file.type=ap::StepType::SelectFile;file.parameters["operation"]="invalid";
        QVERIFY(!ap::validateDataModule(file).isEmpty());
        file.parameters["operation"]="save";file.parameters["filter"]="Text|*.txt|Unpaired";
        QVERIFY(!ap::validateDataModule(file).isEmpty());
        file.parameters["filter"]="Text|";QVERIFY(!ap::validateDataModule(file).isEmpty());
        file.parameters["filter"]="Text|*.txt";QVERIFY(ap::validateDataModule(file).isEmpty());
    }
    void filePickerSelectionAndOutputsAreAtomic_data()
    {
        QTest::addColumn<bool>("folder");QTest::addColumn<bool>("multiple");QTest::addColumn<bool>("accept");
        QTest::addColumn<QString>("output");QTest::addColumn<QString>("status");QTest::addColumn<bool>("expected");
        QTest::newRow("single")<<false<<false<<true<<QString("picked")<<QString("ok")<<true;
        QTest::newRow("multiple-list")<<false<<true<<true<<QString("files")<<QString("ok")<<true;
        QTest::newRow("folder")<<true<<false<<true<<QString("picked")<<QString("ok")<<true;
        QTest::newRow("cancel-keeps-result")<<false<<true<<false<<QString("files")<<QString("ok")<<true;
        QTest::newRow("cancel-without-status")<<true<<false<<false<<QString("picked")<<QString()<<true;
        QTest::newRow("file-cancel-without-status-stops")<<false<<false<<false<<QString("picked")<<QString()<<false;
        QTest::newRow("cancel-invalid-status")<<false<<false<<false<<QString("picked")<<QString("bad")<<false;
        QTest::newRow("invalid-status-keeps-result")<<false<<true<<true<<QString("files")<<QString("bad")<<false;
        QTest::newRow("undefined-output")<<false<<false<<true<<QString("missing")<<QString("ok")<<false;
        QTest::newRow("wrong-output-type")<<false<<true<<true<<QString("number")<<QString("ok")<<false;
    }
    void filePickerSelectionAndOutputsAreAtomic()
    {
        QFETCH(bool,folder);QFETCH(bool,multiple);QFETCH(bool,accept);
        QFETCH(QString,output);QFETCH(QString,status);QFETCH(bool,expected);
        struct DialogModeGuard {
            bool previous=QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
            DialogModeGuard(){QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,true);}
            ~DialogModeGuard(){QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,previous);}
        } dialogMode;
        QTemporaryDir directory;QVERIFY(directory.isValid());
        const auto first=directory.filePath(QStringLiteral("文件 one.txt")),second=directory.filePath("two.txt");
        for(const auto& path:{first,second}){QFile file(path);QVERIFY(file.open(QIODevice::WriteOnly));file.write("test");}
        QString error;ap::ExecutionContext context;
        QVERIFY(context.initialize({{"picked",ap::VariableType::Text,"keep",{}},{"files",ap::VariableType::List,"keep",{}},
            {"ok",ap::VariableType::Boolean,"true",{}},{"bad",ap::VariableType::List,{},{}},
            {"number",ap::VariableType::Integer,"42",{}},{"caption",ap::VariableType::Text,"Picker test",{}}},error));
        const auto before=context.values();
        auto step=module(folder?ap::StepType::SelectFolder:ap::StepType::SelectFile,
            {{"title","{caption}"},{"initialPath",directory.path()},{"multiple",multiple?"true":"false"},
             {"filter","Text files (*.txt)"},{"output",output},{"isSuccess",status}});
        bool seen=false,configured=false,timedOut=false;
        QTimer fallback;fallback.setSingleShot(true);
        connect(&fallback,&QTimer::timeout,[&]{timedOut=true;if(auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget()))dialog->reject();});
        fallback.start(3000);
        QTimer::singleShot(0,[&]{
            auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());if(!dialog)return;
            seen=true;configured=dialog->windowTitle()=="Picker test"&&dialog->fileMode()==(folder?QFileDialog::Directory:multiple?QFileDialog::ExistingFiles:QFileDialog::ExistingFile);
            if(!folder)configured=configured&&dialog->nameFilters().contains("Text files (*.txt)");
            if(!accept){dialog->reject();return;}
            if(multiple){
                auto* edit=dialog->findChild<QLineEdit*>("fileNameEdit");
                if(!edit){configured=false;dialog->reject();return;}
                edit->setText(QStringLiteral("\"%1\" \"%2\"").arg(QFileInfo(first).fileName(),QFileInfo(second).fileName()));
            }else dialog->selectFile(folder?directory.path():first);
            QMetaObject::invokeMethod(dialog,"accept",Qt::DirectConnection);
        });
        const bool executed=ap::executeDataModule(step,context,error);fallback.stop();
        QVERIFY(seen);QVERIFY(configured);QVERIFY(!timedOut);QCOMPARE(executed,expected);
        if(!expected){QVERIFY(!error.isEmpty());QCOMPARE(context.values(),before);return;}
        QVERIFY(error.isEmpty());
        if(!accept){
            auto preserved=before;if(!status.isEmpty())preserved[status]=false;
            QCOMPARE(context.values(),preserved);return;
        }
        QVERIFY(context.values().value("ok").toBool());
        if(multiple){
            const auto actual=context.values().value(output);QCOMPARE(actual.metaType().id(),QMetaType::QVariantList);
            const auto paths=actual.toList();QCOMPARE(paths.size(),2);
            QVERIFY(paths.contains(first));QVERIFY(paths.contains(second));
        }else QCOMPARE(QDir::cleanPath(context.values().value(output).toString()),QDir::cleanPath(folder?directory.path():first));
    }
    void filePickerRejectsInvalidInputsAndRespondsToCancellation()
    {
        QString error;ap::ExecutionContext context;
        QVERIFY(context.initialize({{"picked",ap::VariableType::Text,"keep",{}},{"ok",ap::VariableType::Boolean,"true",{}}},error));
        const auto before=context.values();
        auto step=module(ap::StepType::SelectFile,{{"output","picked"},{"isSuccess","ok"},{"title","{missing}"}});
        QVERIFY(!ap::executeDataModule(step,context,error));QVERIFY(!error.isEmpty());QCOMPARE(context.values(),before);
        step.parameters["title"]="Cancel test";step.parameters["multiple"]="invalid";
        QVERIFY(!ap::executeDataModule(step,context,error));QCOMPARE(context.values(),before);
        step.parameters["multiple"]="false";
        ap::ModuleServices services;services.cancelled=[]{return true;};
        QVERIFY(!ap::executeDataModule(step,context,error,services));QCOMPARE(context.values(),before);
        struct DialogModeGuard {
            bool previous=QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
            DialogModeGuard(){QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,true);}
            ~DialogModeGuard(){QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,previous);}
        } dialogMode;
        bool cancel=false,seen=false;
        services.cancelled=[&]{return cancel;};
        QTimer::singleShot(0,[&]{seen=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())!=nullptr;cancel=true;});
        QVERIFY(!ap::executeDataModule(step,context,error,services));QVERIFY(seen);
        QVERIFY(error.contains(QStringLiteral("取消")));QCOMPARE(context.values(),before);
        step.parameters["filter"]="$$Text|";
        QVERIFY(!ap::executeDataModule(step,context,error));QCOMPARE(context.values(),before);
        step.parameters["filter"]="Text|*.txt";step.parameters["defaultExtension"]="bad/path";
        QVERIFY(!ap::executeDataModule(step,context,error));QCOMPARE(context.values(),before);
    }
    void filePickerSaveModesFiltersAndCancelPolicies_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::newRow("save-default-extension")<<QString("save");
        QTest::newRow("save-existing-extension")<<QString("saveExistingSuffix");
        QTest::newRow("open-with-default-name")<<QString("open");
        QTest::newRow("multiple-dual-outputs")<<QString("openMultiple");
        QTest::newRow("multiple-list-only")<<QString("listOnly");
        QTest::newRow("multiple-output-failure-rollback")<<QString("badOutput");
        QTest::newRow("cancel-file-handled")<<QString("cancelFile");
        QTest::newRow("cancel-file-stops")<<QString("cancelFileStops");
        QTest::newRow("cancel-folder-stops")<<QString("cancelFolderStops");
        QTest::newRow("cancel-folder-continues")<<QString("cancelFolderContinues");
    }
    void filePickerSaveModesFiltersAndCancelPolicies()
    {
        QFETCH(QString,mode);
        struct DialogModeGuard {
            bool previous=QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
            DialogModeGuard(){QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,true);}
            ~DialogModeGuard(){QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,previous);}
        } dialogMode;
        QTemporaryDir directory;QVERIFY(directory.isValid());
        const auto first=directory.filePath(QStringLiteral("文件 one.txt")),second=directory.filePath("two.txt");
        for(const auto& path:{first,second}){QFile file(path);QVERIFY(file.open(QIODevice::WriteOnly));file.write("unchanged");}
        QString error;ap::ExecutionContext context;
        QVERIFY(context.initialize({{"picked",ap::VariableType::Text,"keep",{}},{"files",ap::VariableType::List,"keep",{}},
            {"ok",ap::VariableType::Boolean,"true",{}},{"bad",ap::VariableType::Integer,"42",{}},
            {"filters",ap::VariableType::Text,QStringLiteral("文本文件(*.txt)|*.txt|图片|*.png;*.jpg|所有文件|*.*"),{}},
            {"suffix",ap::VariableType::Text,".txt",{}},{"name",ap::VariableType::Text,"new 中文 name",{}}},error));
        const auto before=context.values();
        const bool save=mode.startsWith("save"),multiple=mode=="openMultiple"||mode=="listOnly"||mode=="badOutput";
        const bool cancel=mode.startsWith("cancel"),folder=mode.startsWith("cancelFolder");
        auto step=module(folder?ap::StepType::SelectFolder:ap::StepType::SelectFile,
            {{"operation",save?"save":multiple?"openMultiple":"open"},{"output","picked"},{"outputList","files"},{"isSuccess","ok"},
             {"initialPath",directory.path()},{"initialFileName",save?"{name}":QFileInfo(first).fileName()},
             {"filter","{filters}"},{"defaultExtension","{suffix}"},{"cancelStops",mode=="cancelFolderStops"?"true":"false"}});
        if(mode=="saveExistingSuffix")step.parameters["initialFileName"]="new.json";
        if(mode=="cancelFileStops")step.parameters.remove("isSuccess");
        if(mode=="badOutput")step.parameters["outputList"]="bad";
        if(mode=="listOnly")step.parameters.remove("output");
        bool seen=false,configured=false,timedOut=false;
        QTimer fallback;fallback.setSingleShot(true);fallback.start(3000);
        connect(&fallback,&QTimer::timeout,[&]{timedOut=true;if(auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget()))dialog->reject();});
        QTimer::singleShot(0,[&]{
            auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());if(!dialog)return;
            seen=true;
            configured=dialog->acceptMode()==(save?QFileDialog::AcceptSave:QFileDialog::AcceptOpen)
                &&dialog->fileMode()==(folder?QFileDialog::Directory:save?QFileDialog::AnyFile:multiple?QFileDialog::ExistingFiles:QFileDialog::ExistingFile);
            if(!folder){
                configured=configured&&dialog->defaultSuffix()=="txt"
                    &&dialog->nameFilters()==QStringList{QStringLiteral("文本文件 (*.txt)"),QStringLiteral("图片 (*.png *.jpg)"),QStringLiteral("所有文件 (*.*)")};
                if(!multiple)configured=configured&&QFileInfo(dialog->selectedFiles().value(0)).fileName()==(save?(mode=="saveExistingSuffix"?QString("new.json"):QStringLiteral("new 中文 name.txt")):QFileInfo(first).fileName());
            }
            if(cancel){dialog->reject();return;}
            if(multiple){
                auto* edit=dialog->findChild<QLineEdit*>("fileNameEdit");
                if(!edit){configured=false;dialog->reject();return;}
                edit->setText(QStringLiteral("\"%1\" \"%2\"").arg(QFileInfo(first).fileName(),QFileInfo(second).fileName()));
            }
            QMetaObject::invokeMethod(dialog,"accept",Qt::DirectConnection);
        });
        const bool executed=ap::executeDataModule(step,context,error);fallback.stop();
        QVERIFY(seen);QVERIFY(configured);QVERIFY(!timedOut);
        const bool failed=mode=="badOutput"||mode=="cancelFileStops"||mode=="cancelFolderStops";
        QCOMPARE(executed,!failed);
        if(failed){QVERIFY(!error.isEmpty());QCOMPARE(context.values(),before);return;}
        if(cancel){auto preserved=before;preserved["ok"]=false;QCOMPARE(context.values(),preserved);return;}
        QVERIFY(error.isEmpty());QVERIFY(context.values().value("ok").toBool());
        if(save){
            const auto expected=directory.filePath(mode=="saveExistingSuffix"?QString("new.json"):QStringLiteral("new 中文 name.txt"));
            QCOMPARE(context.values().value("picked").toString(),expected);QVERIFY(!QFileInfo::exists(expected));
        }else if(multiple){
            const auto paths=context.values().value("files").toList();QCOMPARE(paths.size(),2);QVERIFY(paths.contains(first));QVERIFY(paths.contains(second));
            if(mode=="listOnly")QCOMPARE(context.values().value("picked"),before.value("picked"));
            else QVERIFY(paths.contains(context.values().value("picked")));
        }else QCOMPARE(context.values().value("picked").toString(),first);
        QFile original(first);QVERIFY(original.open(QIODevice::ReadOnly));QCOMPARE(original.readAll(),QByteArray("unchanged"));
    }
    void filePickerCancelPolicyControlsFollowingWorkflowSteps()
    {
        struct DialogModeGuard {
            bool previous=QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
            DialogModeGuard(){QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,true);}
            ~DialogModeGuard(){QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,previous);}
        } dialogMode;
        QTemporaryDir directory;QVERIFY(directory.isValid());
        for(int scenario=0;scenario<4;++scenario){
            ap::Action action;action.id="picker-cancel-"+QString::number(scenario);action.title="Picker cancellation";
            action.variables={{"picked",ap::VariableType::Text,"keep",{}},{"ok",ap::VariableType::Boolean,"true",{}},
                {"after",ap::VariableType::Boolean,"false",{}}};
            auto step=module(scenario==2?ap::StepType::SelectFolder:ap::StepType::SelectFile,
                {{"output","picked"},{"initialPath",directory.path()},{"cancelStops","true"}});
            if(scenario!=1)step.parameters["isSuccess"]="ok";
            ap::Step after;after.type=ap::StepType::Assign;after.value="true";after.output="after";action.steps={step,after};
            ap::ActionRunner runner;QVERIFY(runner.setStateDirectory(directory.path()));QSignalSpy done(&runner,&ap::ActionRunner::finished);
            bool seen=false;QTimer closer;
            connect(&closer,&QTimer::timeout,[&]{
                auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());if(!dialog)return;
                seen=true;closer.stop();if(scenario==3)runner.cancel();else dialog->reject();
            });
            closer.start(10);QVERIFY(runner.start(action,0));QTRY_COMPARE_WITH_TIMEOUT(done.size(),1,4000);closer.stop();
            QVERIFY(seen);QVERIFY(!runner.busy());QCOMPARE(done.first().at(0).toBool(),scenario==0);
            QCOMPARE(runner.variables().value("after").toBool(),scenario==0);
            QCOMPARE(runner.variables().value("picked").toString(),QString("keep"));
            QCOMPARE(runner.variables().value("ok").toBool(),scenario!=0);
        }
    }
    void folderPickerOffersOpenedFoldersAndKeepsOutputTransactions_data()
    {
        QTest::addColumn<QString>("mode");
        for(const auto* mode:{"choose","doubleClick","browse","empty","disabled","cancel","cancelStops","externalCancel","preCancelled","badOutput","badStatus","deleted"})
            QTest::newRow(mode)<<QString(mode);
        if(!qEnvironmentVariableIsEmpty("ACTIONPANEL_TEST_EXPLORER_FOLDER"))QTest::newRow("liveShell")<<QString("liveShell");
    }
    void folderPickerOffersOpenedFoldersAndKeepsOutputTransactions()
    {
        QFETCH(QString,mode);
        if(mode=="liveShell"){
            const auto expected=QDir::cleanPath(qEnvironmentVariable("ACTIONPANEL_TEST_EXPLORER_FOLDER"));
            QVERIFY(QFileInfo(expected).isDir());
            QString error;ap::ExecutionContext context;
            QVERIFY(context.initialize({{"picked",ap::VariableType::Text,"keep",{}},{"ok",ap::VariableType::Boolean,"false",{}}},error));
            auto step=module(ap::StepType::SelectFolder,{{"showOpenFolders","true"},{"output","picked"},{"isSuccess","ok"}});
            bool found=false,timedOut=false;
            QTimer actor,timeout;timeout.setSingleShot(true);
            connect(&timeout,&QTimer::timeout,[&]{
                timedOut=true;actor.stop();
                if(auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget()))dialog->reject();
            });
            connect(&actor,&QTimer::timeout,[&]{
                auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dialog)return;
                if(dialog->objectName()!="openedFolderPicker"){dialog->reject();actor.stop();return;}
                auto* list=dialog->findChild<QListWidget*>("openedFolderList");
                if(!list){dialog->reject();return;}
                for(int row=0;row<list->count();++row){
                    if(list->item(row)->data(Qt::UserRole).toString().compare(expected,Qt::CaseInsensitive)!=0)continue;
                    found=true;list->setCurrentRow(row);
                    dialog->grab().save(qEnvironmentVariable("ACTIONPANEL_TEST_FOLDER_SCREENSHOT"));
                    dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
                    return;
                }
                dialog->reject();
            });
            actor.start(10);timeout.start(5000);
            const bool result=ap::executeDataModule(step,context,error);
            actor.stop();timeout.stop();
            QVERIFY(!timedOut);QVERIFY(found);QVERIFY2(result,qPrintable(error));
            QCOMPARE(context.values().value("picked").toString().compare(expected,Qt::CaseInsensitive),0);
            QVERIFY(context.values().value("ok").toBool());
            return;
        }
        struct DialogModeGuard {
            bool previous=QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
            DialogModeGuard(){QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,true);}
            ~DialogModeGuard(){QApplication::setAttribute(Qt::AA_DontUseNativeDialogs,previous);}
        } dialogMode;
        QTemporaryDir directory;QVERIFY(directory.isValid());
        const auto first=directory.filePath(QStringLiteral("中文 folder")),second=directory.filePath("second");
        QVERIFY(QDir().mkpath(first));QVERIFY(QDir().mkpath(second));
        QFile file(directory.filePath("file.txt"));QVERIFY(file.open(QIODevice::WriteOnly));file.close();
        QString error;ap::ExecutionContext context;
        QVERIFY(context.initialize({{"picked",ap::VariableType::Text,"keep",{}},{"ok",ap::VariableType::Boolean,"true",{}},
            {"bad",ap::VariableType::Integer,"42",{}},{"badStatus",ap::VariableType::List,"keep",{}}},error));
        const auto before=context.values();
        auto step=module(ap::StepType::SelectFolder,{{"showOpenFolders",mode=="disabled"?"false":"true"},
            {"title",QStringLiteral("选择测试目录")},{"initialPath",second},{"output",mode=="badOutput"?"bad":"picked"},
            {"isSuccess",mode=="badStatus"?"badStatus":"ok"},{"cancelStops",mode=="cancelStops"?"true":"false"}});
        ap::ModuleServices services;int enumerations=0;bool cancel=mode=="preCancelled";
        services.cancelled=[&]{return cancel;};
        services.openedFolders=[&]{
            ++enumerations;
            return mode=="empty"?QStringList{}:QStringList{first,QDir::toNativeSeparators(first),first.toUpper(),second,
                directory.filePath("missing"),file.fileName(),"shell:Downloads","relative/path"};
        };
        int listDialogs=0,fileDialogs=0;bool configured=true,timedOut=false,acted=false;
        QTimer actor,timeout;
        timeout.setSingleShot(true);
        connect(&timeout,&QTimer::timeout,[&]{
            timedOut=true;actor.stop();
            if(auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget()))dialog->reject();
        });
        connect(&actor,&QTimer::timeout,[&]{
            auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dialog)return;
            if(dialog->objectName()=="openedFolderPicker"){
                if(acted)return;acted=true;++listDialogs;
                auto* list=dialog->findChild<QListWidget*>("openedFolderList");
                auto* buttons=dialog->findChild<QDialogButtonBox*>();
                configured=configured&&list&&buttons&&dialog->windowTitle()==QStringLiteral("选择测试目录");
                if(!list||!buttons){dialog->reject();return;}
                configured=configured&&list->count()==2&&list->currentItem()
                    &&list->currentItem()->data(Qt::UserRole).toString()==second;
                if(mode=="externalCancel"){cancel=true;actor.stop();return;}
                if(mode=="cancel"||mode=="cancelStops"){dialog->reject();return;}
                if(mode=="browse"){dialog->findChild<QPushButton*>("browseOtherFolder")->click();return;}
                list->setCurrentRow(0);
                if(mode=="deleted"){
                    configured=configured&&QDir(first).rmdir(".");
                    buttons->button(QDialogButtonBox::Ok)->click();
                    configured=configured&&dialog->isVisible();
                    list->setCurrentRow(1);
                }
                if(mode=="doubleClick")QMetaObject::invokeMethod(list,"itemDoubleClicked",Qt::DirectConnection,Q_ARG(QListWidgetItem*,list->currentItem()));
                else buttons->button(QDialogButtonBox::Ok)->click();
            }else if(auto* picker=qobject_cast<QFileDialog*>(dialog)){
                ++fileDialogs;configured=configured&&picker->fileMode()==QFileDialog::Directory;
                picker->setDirectory(second);QMetaObject::invokeMethod(picker,"accept",Qt::DirectConnection);
            }
        });
        actor.start(10);timeout.start(3000);
        const bool result=ap::executeDataModule(step,context,error,services);
        actor.stop();timeout.stop();QVERIFY(!timedOut);QVERIFY(configured);
        const bool failed=mode=="cancelStops"||mode=="externalCancel"||mode=="preCancelled"||mode=="badOutput"||mode=="badStatus";
        QCOMPARE(result,!failed);
        QCOMPARE(enumerations,mode=="disabled"||mode=="preCancelled"?0:1);
        QCOMPARE(listDialogs,mode=="disabled"||mode=="empty"||mode=="preCancelled"?0:1);
        QCOMPARE(fileDialogs,mode=="disabled"||mode=="empty"||mode=="browse"?1:0);
        if(failed){QVERIFY(!error.isEmpty());QCOMPARE(context.values(),before);}
        else if(mode=="cancel"){auto expected=before;expected["ok"]=false;QCOMPARE(context.values(),expected);}
        else{
            QCOMPARE(context.values().value("picked").toString(),mode=="choose"||mode=="doubleClick"?first:second);
            QVERIFY(context.values().value("ok").toBool());QVERIFY(error.isEmpty());
        }
        auto doc=ap::starterDocument();doc.actions[0].steps={step};ap::Document restored;
        QVERIFY(ap::deserialize(ap::serialize(doc),restored,error));QCOMPARE(restored.actions[0].steps[0].parameters,step.parameters);
        step.parameters["showOpenFolders"]="invalid";QVERIFY(!ap::validateDataModule(step).isEmpty());
    }
    void clipboardWriteAndFileReadModules()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());
        const auto textPath=directory.filePath(QStringLiteral("内容.txt"));
        {QFile file(textPath);QVERIFY(file.open(QIODevice::WriteOnly));QCOMPARE(file.write(QStringLiteral("文件内容").toUtf8()),QStringLiteral("文件内容").toUtf8().size());}
        const auto imagePath=directory.filePath(QStringLiteral("图像.png"));
        QImage image(11,7,QImage::Format_ARGB32);image.fill(QColor("#4279ad"));QVERIFY(image.save(imagePath));
        QString error;ap::ExecutionContext context;
        QVERIFY2(context.initialize({{"data",ap::VariableType::Object,{},{}},{"text",ap::VariableType::Text,"keep",{}},
            {"image",ap::VariableType::Object,{},{}},{"success",ap::VariableType::Boolean,"false",{}},{"files",ap::VariableType::List,{},{}}},error),qPrintable(error));

        auto write=module(ap::StepType::WriteClipboard,{{"type","html"},{"html","<b>剪贴板</b>"},{"isSuccess","success"}});
        QVERIFY2(ap::validateDataModule(write).isEmpty(),qPrintable(ap::validateDataModule(write)));
        QVERIFY2(ap::executeDataModule(write,context,error),qPrintable(error));QVERIFY(context.values().value("success").toBool());
        QVERIFY(QApplication::clipboard()->mimeData()->hasHtml());QCOMPARE(QApplication::clipboard()->mimeData()->html(),QString("<b>剪贴板</b>"));
        write=module(ap::StepType::WriteClipboard,{{"type","text"},{"text","plain clipboard"}});
        QVERIFY2(ap::executeDataModule(write,context,error),qPrintable(error));QCOMPARE(QApplication::clipboard()->text(),QString("plain clipboard"));
        write=module(ap::StepType::WriteClipboard,{{"type","clearHistory"},{"stopIfFail","false"},{"isSuccess","success"}});
        QVERIFY2(ap::executeDataModule(write,context,error),qPrintable(error));
        QVERIFY(context.values().value("success").metaType().id()==QMetaType::Bool);

        auto read=module(ap::StepType::ReadFile,{{"type","text"},{"path",textPath},{"output","text"},{"isSuccess","success"}});
        QVERIFY2(ap::executeDataModule(read,context,error),qPrintable(error));QCOMPARE(context.values().value("text").toString(),QStringLiteral("文件内容"));
        read.parameters={{"type","image"},{"path",imagePath},{"output","image"}};
        QVERIFY2(ap::executeDataModule(read,context,error),qPrintable(error));QCOMPARE(context.values().value("image").value<QImage>().size(),image.size());
        read.parameters={{"type","auto"},{"path",textPath},{"output","data"}};
        QVERIFY2(ap::executeDataModule(read,context,error),qPrintable(error));QCOMPARE(context.values().value("data").toByteArray(),QStringLiteral("文件内容").toUtf8());

        auto toClipboard=module(ap::StepType::FileToClipboard,{{"fileList",QStringLiteral("json:[\"%1\",\"%2\"]").arg(textPath,imagePath)}});
        QVERIFY2(ap::executeDataModule(toClipboard,context,error),qPrintable(error));
        const auto urls=QApplication::clipboard()->mimeData()->urls();QCOMPARE(urls.size(),2);QCOMPARE(urls[0].toLocalFile(),textPath);QCOMPARE(urls[1].toLocalFile(),imagePath);
        toClipboard.parameters={{"file",directory.filePath("missing.txt")}};QVERIFY(!ap::executeDataModule(toClipboard,context,error));
        QCOMPARE(ap::stepTypeKey(ap::StepType::ReadFile),QStringLiteral("readFile"));
        QCOMPARE(ap::stepTypeLabel(ap::StepType::WriteClipboard),QStringLiteral("写入剪贴板"));
    }
    void imageInfoReadsFilesAndImageVariables()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());
        const auto imagePath=directory.filePath(QStringLiteral("sample.png"));
        QImage image(19,13,QImage::Format_ARGB32);image.fill(QColor("#4a83bc"));QVERIFY(image.save(imagePath));
        QFile imageFile(imagePath);QVERIFY(imageFile.open(QIODevice::ReadOnly));const auto imageBytes=imageFile.readAll();imageFile.close();

        QString error;ap::ExecutionContext context;
        QVERIFY2(context.initialize({{"image",ap::VariableType::Object,{},{}},{"width",ap::VariableType::Integer,"0",{}},
            {"height",ap::VariableType::Integer,"0",{}},{"success",ap::VariableType::Boolean,"false",{}},
            {"format",ap::VariableType::Text,{},{}},{"rotation",ap::VariableType::Integer,"-1",{}},
            {"metadata",ap::VariableType::Dictionary,{},{}}},error),qPrintable(error));
        auto step=module(ap::StepType::GetImageInfo,{{"sourceType","file"},{"bmpFile",imagePath},{"autoRotate","true"},
            {"isSuccess","success"},{"width","width"},{"height","height"},{"fileTypeFromData","format"},
            {"rotateDegree","rotation"},{"rawExifData","metadata"}});
        QVERIFY2(ap::validateDataModule(step).isEmpty(),qPrintable(ap::validateDataModule(step)));
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        QVERIFY(context.values().value("success").toBool());QCOMPARE(context.values().value("width").toInt(),19);
        QCOMPARE(context.values().value("height").toInt(),13);QCOMPARE(context.values().value("format").toString(),QStringLiteral("png"));
        QCOMPARE(context.values().value("rotation").toInt(),0);QCOMPARE(context.values().value("metadata").toMap().size(),0);

        QVERIFY(context.assign(QStringLiteral("image"),QVariant::fromValue(image),error));
        step.parameters={{"sourceType","var"},{"bmpVar","image"},{"isSuccess","success"},{"width","width"},{"height","height"}};
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        QCOMPARE(context.values().value("width").toInt(),19);QCOMPARE(context.values().value("height").toInt(),13);
        QVERIFY(context.assign(QStringLiteral("image"),imageBytes,error));
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        QCOMPARE(context.values().value("width").toInt(),19);
        QVERIFY(context.assign(QStringLiteral("image"),QByteArray("not an image"),error));
        const auto before=context.values();QVERIFY(!ap::executeDataModule(step,context,error));QCOMPARE(context.values(),before);

        QCOMPARE(ap::stepTypeKey(ap::StepType::GetImageInfo),QStringLiteral("getImageInfo"));
        QCOMPARE(ap::stepTypeLabel(ap::StepType::GetImageInfo),QStringLiteral("获取图片信息"));
        auto invalid=module(ap::StepType::GetImageInfo,{{"sourceType","other"}});QVERIFY(!ap::validateDataModule(invalid).isEmpty());
    }
    void writeImageFileExportsImageVariables()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());
        QString error;ap::ExecutionContext context;
        QVERIFY2(context.initialize({{"image",ap::VariableType::Object,{},{ }},
            {"success",ap::VariableType::Boolean,"false",{}}},error),qPrintable(error));
        QImage image(23,17,QImage::Format_ARGB32);image.fill(QColor("#4a83bc"));
        QVERIFY(context.assign(QStringLiteral("image"),QVariant::fromValue(image),error));
        auto step=module(ap::StepType::WriteImageFile,{{"content","image"},{"filePath",directory.filePath("sample.png")},
            {"quality","95"},{"isSuccess","success"}});
        QVERIFY2(ap::validateDataModule(step).isEmpty(),qPrintable(ap::validateDataModule(step)));
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        QVERIFY(context.values().value("success").toBool());
        const QImage png(step.parameters.value("filePath"));QVERIFY(!png.isNull());QCOMPARE(png.size(),image.size());

        step.parameters["filePath"]=directory.filePath("sample.jpg");step.parameters["quality"]="80";
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        const QImage jpg(step.parameters.value("filePath"));QVERIFY(!jpg.isNull());QCOMPARE(jpg.size(),image.size());

        step.parameters["filePath"]=directory.filePath("missing-folder/sample.png");step.parameters["stopIfFail"]="false";
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));QVERIFY(!context.values().value("success").toBool());
        step.parameters["stopIfFail"]="true";const auto before=context.values();
        QVERIFY(!ap::executeDataModule(step,context,error));QVERIFY(!error.isEmpty());QCOMPARE(context.values(),before);
        step.parameters["quality"]="101";QVERIFY(!ap::validateDataModule(step).isEmpty());
        QCOMPARE(ap::stepTypeKey(ap::StepType::WriteImageFile),QStringLiteral("writeImageFile"));
        QCOMPARE(ap::stepTypeLabel(ap::StepType::WriteImageFile),QStringLiteral("写入图片文件"));
    }
    void imageBase64ConversionRoundTrips()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());QString error;ap::ExecutionContext context;
        QVERIFY2(context.initialize({{"image",ap::VariableType::Object,{},{ }},
            {"decoded",ap::VariableType::Object,{},{ }},{"encoded",ap::VariableType::Text,{},{}}},error),qPrintable(error));
        QImage image(21,15,QImage::Format_ARGB32);image.fill(QColor("#3479b5"));
        QVERIFY(context.assign(QStringLiteral("image"),QVariant::fromValue(image),error));
        auto encode=module(ap::StepType::ImageBase64,{{"operation","imgToBase64"},{"img","image"},{"addHeader","true"},{"code","encoded"}});
        QVERIFY2(ap::validateDataModule(encode).isEmpty(),qPrintable(ap::validateDataModule(encode)));
        QVERIFY2(ap::executeDataModule(encode,context,error),qPrintable(error));
        const auto dataUri=context.values().value("encoded").toString();QVERIFY(dataUri.startsWith(QStringLiteral("data:image/png;base64,")));

        auto decode=module(ap::StepType::ImageBase64,{{"operation","base64ToImg"},{"base64","encoded"},{"imgOutput","decoded"}});
        QVERIFY2(ap::executeDataModule(decode,context,error),qPrintable(error));
        const auto decoded=context.values().value("decoded").value<QImage>();QVERIFY(!decoded.isNull());QCOMPARE(decoded.size(),image.size());
        QCOMPARE(decoded.pixelColor(4,4),image.pixelColor(4,4));

        encode.parameters["img"]=directory.filePath("input.jpg");QVERIFY(image.save(encode.parameters.value("img"),"JPG"));
        encode.parameters["addHeader"]="true";QVERIFY2(ap::executeDataModule(encode,context,error),qPrintable(error));
        QVERIFY(context.values().value("encoded").toString().startsWith(QStringLiteral("data:image/jpeg;base64,")));
        encode.parameters["addHeader"]="false";QVERIFY2(ap::executeDataModule(encode,context,error),qPrintable(error));
        QVERIFY(!context.values().value("encoded").toString().startsWith(QStringLiteral("data:")));
        decode.parameters["base64"]=context.values().value("encoded").toString();
        QVERIFY2(ap::executeDataModule(decode,context,error),qPrintable(error));

        decode.parameters["base64"]="not valid base64!";const auto before=context.values();
        QVERIFY(!ap::executeDataModule(decode,context,error));QVERIFY(!error.isEmpty());QCOMPARE(context.values(),before);
        QCOMPARE(ap::stepTypeKey(ap::StepType::ImageBase64),QStringLiteral("imageBase64"));
        ap::Step restored;QVector<ap::Step> restoredSteps;
        QVERIFY2(ap::deserializeSteps(ap::serializeSteps({encode,decode}),restoredSteps,error),qPrintable(error));
        QCOMPARE(restoredSteps,QVector<ap::Step>({encode,decode}));
        ap::StepType restoredType=ap::StepType::OpenProgram;
        QVERIFY(ap::stepTypeFromKey(QStringLiteral("imgToBase64"),restoredType));
        QCOMPARE(restoredType,ap::StepType::ImageBase64);
    }
    void imageProcessModulesTransformAndResize()
    {
        QString error;ap::ExecutionContext context;
        QVERIFY2(context.initialize({{"image",ap::VariableType::Object,{},{ }},
            {"result",ap::VariableType::Object,{},{ }},{"success",ap::VariableType::Boolean,"false",{}}},error),qPrintable(error));
        QImage source(20,10,QImage::Format_ARGB32);source.fill(QColor(20,80,160,255));
        QVERIFY(context.assign(QStringLiteral("image"),QVariant::fromValue(source),error));
        auto step=module(ap::StepType::ImageProcess,{{"type","Invert"},{"img","image"},{"result","result"},{"isSuccess","success"}});
        QVERIFY2(ap::validateDataModule(step).isEmpty(),qPrintable(ap::validateDataModule(step)));
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        auto result=context.values().value("result").value<QImage>();
        QCOMPARE(result.size(),source.size());QCOMPARE(result.pixelColor(0,0),QColor(235,175,95,255));QVERIFY(context.values().value("success").toBool());

        step.parameters["type"]="GrayScale";QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        result=context.values().value("result").value<QImage>();const auto gray=result.pixelColor(0,0);QCOMPARE(gray.red(),gray.green());QCOMPARE(gray.green(),gray.blue());
        step.parameters={{"type","Rotate"},{"img","image"},{"rotation","1"},{"result","result"}};
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));QCOMPARE(context.values().value("result").value<QImage>().size(),QSize(10,20));
        step.parameters={{"type","resize_percent"},{"img","image"},{"resizePercent","50"},{"result","result"}};
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));QCOMPARE(context.values().value("result").value<QImage>().size(),QSize(10,5));
        step.parameters={{"type","resize_pixel"},{"img","image"},{"maxWidth","8"},{"maxHeight","8"},{"result","result"}};
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));QCOMPARE(context.values().value("result").value<QImage>().size(),QSize(8,4));
        step.parameters={{"type","Clone"},{"img","image"},{"result","result"}};
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));QCOMPARE(context.values().value("result").value<QImage>().size(),source.size());
        step.parameters["type"]="Rotate";step.parameters["rotation"]="44";QVERIFY(!ap::validateDataModule(step).isEmpty());
        QCOMPARE(ap::stepTypeKey(ap::StepType::ImageProcess),QStringLiteral("imageProcess"));
    }
    void imageProcessCorrectionsAndFilterTransactions()
    {
        QString error;ap::ExecutionContext context;
        QVERIFY(context.initialize({{"image",ap::VariableType::Object,{},{}},
            {"result",ap::VariableType::Object,{},{}},{"success",ap::VariableType::Boolean,"true",{}}},error));
        QImage source(7,5,QImage::Format_ARGB32);source.fill(QColor(20,80,160));
        QVERIFY(context.assign("image",source,error));
        auto step=module(ap::StepType::ImageProcess,{{"img","image"},{"result","result"},{"type","resize_percent"}});
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        QCOMPARE(context.values().value("result").value<QImage>().size(),QSize(3,2));
        step.parameters["type"]="resize_pixel";step.parameters["maxWidth"]="14";
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        QCOMPARE(context.values().value("result").value<QImage>().size(),QSize(14,10));
        step.parameters["type"]="Brightness";step.parameters["adjustment"]="20";
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        QCOMPARE(context.values().value("result").value<QImage>().pixelColor(0,0),QColor(71,131,211));
        step.parameters["type"]="Saturation";step.parameters["adjustment"]="-100";
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        QCOMPARE(context.values().value("result").value<QImage>().pixelColor(0,0),QColor(68,68,68));
        step.parameters["type"]="Filters";step.parameters["filterParams"]="// comment\r\n brightness:20\nCONTRAST:0\r\nSaturation:-100";
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        QCOMPARE(context.values().value("result").value<QImage>().pixelColor(0,0),QColor(119,119,119));
        QCOMPARE(context.values().value("image").value<QImage>(),source);
        step.parameters["filterParams"]="Brightness:20\nLoad:C:/ActionPanel-missing-filter-image.png";
        step.parameters["stopIfFail"]="false";step.parameters["isSuccess"]="success";
        const auto before=context.values().value("result");
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        QVERIFY(!context.values().value("success").toBool());QCOMPARE(context.values().value("result"),before);
        QCOMPARE(context.values().value("image").value<QImage>(),source);
        source.setPixelColor(0,0,Qt::red);source.setPixelColor(6,4,Qt::blue);QVERIFY(context.assign("image",source,error));
        step.parameters["filterParams"]="Flip:true";
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        QCOMPARE(context.values().value("result").value<QImage>(),source.mirrored(false,true));
        step.parameters["type"]="Rotate";step.parameters["rotation"]="90";
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        QCOMPARE(context.values().value("result").value<QImage>().size(),QSize(5,7));
        step.parameters["type"]="Filter";step.parameters["filterIndex"]="4";
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        QCOMPARE(context.values().value("result").value<QImage>().pixelColor(1,1),QColor(0,60,255));
        step.parameters["filterIndex"]="7";
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        QCOMPARE(context.values().value("result").value<QImage>().pixelColor(1,1),QColor(46,106,186));
        source.fill(QColor(20,80,160));QVERIFY(context.assign("image",source,error));
        const QList<QPair<QString,QColor>> matrixFilters{
            {"0",QColor(135,135,135)},{"1",QColor(20,80,160)},{"2",QColor(5,129,154)},
            {"3",QColor(70,70,70)},{"4",QColor(0,60,255)},{"5",QColor(235,175,95)},
            {"6",QColor(5,129,154)},{"7",QColor(47,106,186)},
            {"8",QColor(203,95,208)},{"9",QColor(105,93,73)}};
        for(const auto& [index,expected]:matrixFilters){
            step.parameters["filterIndex"]=index;
            QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
            QCOMPARE(context.values().value("result").value<QImage>().pixelColor(0,0),
                index=="3"?QColor(71,71,71):index=="7"?QColor(46,106,186):
                index=="8"?QColor(201,94,194):index=="9"?QColor(100,89,69):expected);
        }
    }
    void imageFilterCommandsLoadResetResizeConstrainAndSave()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());QString error;ap::ExecutionContext context;
        QVERIFY(context.initialize({{"image",ap::VariableType::Object,{},{}},
            {"result",ap::VariableType::Object,{},{}},{"success",ap::VariableType::Boolean,"false",{}}},error));
        QImage initial(20,10,QImage::Format_ARGB32);initial.fill(QColor(12,34,56,255));
        const auto inputPath=directory.filePath("input.png");QVERIFY(initial.save(inputPath));
        QImage source(3,2,QImage::Format_ARGB32);source.fill(Qt::red);QVERIFY(context.assign("image",source,error));
        const auto savedPath=directory.filePath("filtered.png");
        auto step=module(ap::StepType::ImageProcess,{{"type","Filters"},{"img","image"},
            {"result","result"},{"isSuccess","success"},{"filterParams",
                QStringLiteral("Load:%1\nBrightness:20\nReset:\nConstrain:8,8\nResize:4\nSave:%2")
                    .arg(inputPath,savedPath)}});
        QVERIFY2(ap::validateDataModule(step).isEmpty(),qPrintable(ap::validateDataModule(step)));
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        QVERIFY(context.values().value("success").toBool());
        QCOMPARE(context.values().value("image").value<QImage>(),source);
        const auto result=context.values().value("result").value<QImage>();
        QCOMPARE(result.size(),QSize(4,4));
        QCOMPARE(result.pixelColor(0,0),QColor(12,34,56,255));
        QImage saved(savedPath);QVERIFY(!saved.isNull());QCOMPARE(saved,result);

        step.parameters["filterParams"]="Gamma:1.2";
        QVERIFY(ap::validateDataModule(step).isEmpty());
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        QVERIFY(context.values().value("result").value<QImage>().pixelColor(0,0)!=QColor(12,34,56,255));
        step.parameters["filterParams"]="Gamma:0.01";
        QVERIFY(!ap::validateDataModule(step).isEmpty());
        step.parameters["filterParams"]="Deskew:";
        QVERIFY(ap::validateDataModule(step).isEmpty());
        QVERIFY(!ap::executeDataModule(step,context,error));
    }
    void imageFilterBlurSharpenAndVignetteExecute()
    {
        QString error;ap::ExecutionContext context;
        QVERIFY(context.initialize({{"image",ap::VariableType::Object,{},{}},{"result",ap::VariableType::Object,{},{} }},error));
        QImage source(9,9,QImage::Format_ARGB32);source.fill(Qt::black);source.setPixelColor(4,4,Qt::white);
        QVERIFY(context.assign("image",source,error));
        auto step=module(ap::StepType::ImageProcess,{{"type","Filters"},{"img","image"},{"result","result"},{"filterParams","GaussianBlur:2"}});
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        const auto blurred=context.values().value("result").value<QImage>();
        QVERIFY(blurred.pixelColor(4,4).red()<255);QVERIFY(blurred.pixelColor(4,4).red()>blurred.pixelColor(0,0).red());
        step.parameters["filterParams"]="GaussianSharpen:2";
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        const auto sharpened=context.values().value("result").value<QImage>();
        QVERIFY(sharpened.pixelColor(4,4).red()>=blurred.pixelColor(4,4).red());
        step.parameters["filterParams"]="Vignette:#dc000a00";
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        const auto vignette=context.values().value("result").value<QImage>();
        QVERIFY(vignette.pixelColor(0,0).green()<vignette.pixelColor(4,4).green());
    }
    void imageFilterRemainingCommandsExecute()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());QString error;ap::ExecutionContext context;
        QVERIFY(context.initialize({{"image",ap::VariableType::Object,{},{}},{"result",ap::VariableType::Object,{},{} }},error));
        QImage source(12,10,QImage::Format_ARGB32);source.fill(Qt::white);source.setPixelColor(0,0,Qt::black);source.setPixelColor(11,9,Qt::red);
        QVERIFY(context.assign("image",source,error));
        auto step=module(ap::StepType::ImageProcess,{{"type","Filters"},{"img","image"},{"result","result"},
            {"filterParams","ReplaceColor:#ffffff;#00ff00;0\nRoundedCorners:3,true,true,true,true\nResolution:144,72"}});
        QVERIFY2(ap::validateDataModule(step).isEmpty(),qPrintable(ap::validateDataModule(step)));
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        const auto replaced=context.values().value("result").value<QImage>();QCOMPARE(replaced.pixelColor(5,5).green(),255);QCOMPARE(replaced.dotsPerMeterX(),qRound(144*39.3700787));
        step.parameters["filterParams"]="DetectEdges:8,true";QVERIFY(ap::executeDataModule(step,context,error));
        const auto edges=context.values().value("result").value<QImage>();QVERIFY(edges.pixelColor(0,0).red()!=edges.pixelColor(5,5).red());
        step.parameters["filterParams"]="EntropyCrop:10";QVERIFY(ap::executeDataModule(step,context,error));QVERIFY(context.values().value("result").value<QImage>().width()<=source.width());
        const auto overlayPath=directory.filePath("overlay.png");QImage overlay(3,3,QImage::Format_ARGB32);overlay.fill(QColor(0,0,255,128));QVERIFY(overlay.save(overlayPath));
        step.parameters["filterParams"]=QStringLiteral("Overlay:%1;2,2;3,3;100").arg(overlayPath);QVERIFY(ap::executeDataModule(step,context,error));
        const auto overlaid=context.values().value("result").value<QImage>();QVERIFY(overlaid.pixelColor(3,3).blue()>overlaid.pixelColor(3,3).red());
        step.parameters["filterParams"]=QStringLiteral("Mask:%1;0,0;3,3;100").arg(overlayPath);QVERIFY(ap::executeDataModule(step,context,error));
        QVERIFY(context.values().value("result").value<QImage>().pixelColor(0,0).alpha()<255);
        step.parameters["filterParams"]="Tint:#ff0000";QVERIFY(ap::executeDataModule(step,context,error));
        const auto tinted=context.values().value("result").value<QImage>();QCOMPARE(tinted.pixelColor(5,5).green(),0);
        step.parameters["filterParams"]="Watermark:Arial;12;#000000;;100;1,1;;;;hello";QVERIFY2(ap::validateDataModule(step).isEmpty(),qPrintable(ap::validateDataModule(step)));QVERIFY(ap::executeDataModule(step,context,error));
        step.parameters["filterParams"]="ClearMetaData:";QVERIFY(ap::validateDataModule(step).isEmpty());QVERIFY(ap::executeDataModule(step,context,error));
        step.parameters["filterParams"]="Deskew:";QVERIFY(!ap::executeDataModule(step,context,error));
    }
    void imageProcessWritesMultiSizeIcoAndPreservesExistingFileOnFailure()
    {
        QTemporaryDir folder;QString error;ap::ExecutionContext context;
        QVERIFY(context.initialize({{"image",ap::VariableType::Object,{},{}},
            {"success",ap::VariableType::Boolean,"false",{}}},error));
        QImage source(80,40,QImage::Format_ARGB32);source.fill(QColor(25,85,170,128));
        QVERIFY(context.assign("image",source,error));
        const auto path=folder.filePath("test.ico");
        auto step=module(ap::StepType::ImageProcess,{{"type","GenerateIco"},{"img","image"},
            {"iconFilePath",path},{"isSuccess","success"}});
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        QVERIFY(context.values().value("success").toBool());
        QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));const auto bytes=file.readAll();file.close();
        QDataStream stream(bytes);stream.setByteOrder(QDataStream::LittleEndian);
        quint16 reserved=0,type=0,count=0;stream>>reserved>>type>>count;
        QCOMPARE(reserved,quint16(0));QCOMPARE(type,quint16(1));QCOMPARE(count,quint16(4));
        const QList<int> expectedSizes{256,48,32,16};quint32 expectedOffset=6+16*count;
        for(int index=0;index<count;++index){
            quint8 width=0,height=0,colors=0,padding=0;quint16 planes=0,bits=0;quint32 length=0,offset=0;
            stream>>width>>height>>colors>>padding>>planes>>bits>>length>>offset;
            QCOMPARE(width,quint8(expectedSizes[index]==256?0:expectedSizes[index]));QCOMPARE(height,width);
            QCOMPARE(planes,quint16(1));QCOMPARE(bits,quint16(32));QCOMPARE(offset,expectedOffset);
            const auto frame=bytes.mid(static_cast<qsizetype>(offset),static_cast<qsizetype>(length));
            QCOMPARE(frame.left(8),QByteArray::fromHex("89504e470d0a1a0a"));
            QCOMPARE(static_cast<int>(qFromBigEndian<quint32>(frame.constData()+16)),expectedSizes[index]);
            QCOMPARE(static_cast<int>(qFromBigEndian<quint32>(frame.constData()+20)),expectedSizes[index]);
            QVERIFY(frame.size()>=33);
            QVERIFY(frame.endsWith(QByteArray::fromHex("0000000049454e44ae426082")));
            expectedOffset+=length;
        }
        QCOMPARE(expectedOffset,quint32(bytes.size()));
        step.parameters["iconSize"]="32,257";step.parameters["stopIfFail"]="false";
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        QVERIFY(!context.values().value("success").toBool());
        QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),bytes);file.close();
        step.parameters["iconSize"]="32，16";
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));QVERIFY(context.values().value("success").toBool());
    }
    void inputRecordDataRoundTripsAndModulesValidate()
    {
        QVector<ap::InputRecordEvent> events{
            {QStringLiteral("keyDown"), 12, 0, 0, VK_CONTROL, 0, 0},
            {QStringLiteral("keyUp"), 8, 0, 0, VK_CONTROL, 0, 0},
            {QStringLiteral("mouseDown"), 3, 320, 240, VK_LBUTTON, 0, 0},
            {QStringLiteral("mouseUp"), 4, 320, 240, VK_LBUTTON, 0, 0}};
        QString encoded;QString error;QVERIFY2(ap::encodeInputRecord(events,encoded,error),qPrintable(error));
        QVector<ap::InputRecordEvent> decoded;QVERIFY2(ap::decodeInputRecord(encoded,decoded,error),qPrintable(error));
        QCOMPARE(decoded.size(),events.size());
        QCOMPARE(decoded[0].type,QStringLiteral("keyDown"));QCOMPARE(decoded[0].delayMs,12);QCOMPARE(decoded[2].x,320);
        auto record=module(ap::StepType::RecordInput,{{"recordMouseMove","false"},{"prepareSeconds","2.5"},{"autoStart","true"},{"stopIfFail","true"}});
        QVERIFY(ap::validateDataModule(record).isEmpty());
        auto invalid=record;invalid.parameters["prepareSeconds"]="61";QVERIFY(!ap::validateDataModule(invalid).isEmpty());
        auto play=module(ap::StepType::PlayInput,{{"data",encoded},{"speed","2"},{"stopIfFail","true"}});
        QVERIFY(ap::validateDataModule(play).isEmpty());
        invalid=play;invalid.parameters["speed"]="0";QVERIFY(!ap::validateDataModule(invalid).isEmpty());
        invalid=play;invalid.parameters["data"]="{}";QVERIFY(!ap::validateDataModule(invalid).isEmpty());
        QCOMPARE(ap::stepTypeKey(ap::StepType::RecordInput),QStringLiteral("recordInput"));
        QCOMPARE(ap::stepTypeLabel(ap::StepType::PlayInput),QStringLiteral("重放键鼠操作"));
    }
    void inputReplayHonorsCancellationBeforeSending()
    {
        const auto data=QStringLiteral(R"({"version":1,"events":[{"type":"keyDown","delay":100,"code":65}]})");
        QString error;bool cancelled=true;
        QVERIFY(!ap::replayInputSequence(data,1.0,[&cancelled]{return cancelled;},error));
        QVERIFY(error.contains(QStringLiteral("取消")));
        error.clear();QVERIFY(!ap::replayInputSequence(data,0.0,[]{return false;},error));
        QVERIFY(error.contains(QStringLiteral("速度")));
    }
    void quickerRecordSingleLineDecodes()
    {
        QVector<ap::InputRecordEvent> events;QString error;
        const auto text=QStringLiteral("12;\tKD;\tControl;\n8;\tKU;\tControl;\n3;\tMD;\tLeft,320,240,0;\n4;\tMW;\tNone,640,480,120;\n5;\tMH;\tNone,640,480,-120;\n6;\tMV;\tNone,640,480,0;\n7;\tMVD;\tNone,5,-4,0;\n8;\tTI;\tHello;\n9;\tDL;\t;\n");
        QVERIFY2(ap::decodeInputRecord(text,events,error),qPrintable(error));
        QCOMPARE(events.size(),9);
        QCOMPARE(events[0].type,QStringLiteral("keyDown"));
        QCOMPARE(events[2].x,320);
        QCOMPARE(events[3].type,QStringLiteral("wheel"));
        QCOMPARE(static_cast<qint32>(events[3].data),120);
        QCOMPARE(events[4].type,QStringLiteral("hWheel"));
        QCOMPARE(static_cast<qint32>(events[4].data),-120);
        QCOMPARE(events[5].type,QStringLiteral("move"));
        QCOMPARE(events[6].type,QStringLiteral("moveDelta"));
        QCOMPARE(events[7].type,QStringLiteral("textInput"));
        QCOMPARE(events[7].text,QStringLiteral("Hello"));
        QCOMPARE(events[8].type,QStringLiteral("delay"));
    }
    void screenCaptureSavesOnRealWindowsDesktop()
    {
        if(QGuiApplication::platformName()==QStringLiteral("offscreen"))QSKIP("离屏平台没有真实桌面图像。");
        auto* screen=QGuiApplication::primaryScreen();QVERIFY(screen);
        const auto geometry=screen->geometry();QTemporaryDir directory;const auto path=directory.filePath("screen-capture.png");
        ap::ExecutionContext context;QString error;QVERIFY(context.initialize({{"saved",ap::VariableType::Text,{},{}}},error));
        const auto step=module(ap::StepType::ScreenCapture,{{"source","region"},{"x",QString::number(geometry.left())},{"y",QString::number(geometry.top())},
            {"width","64"},{"height","64"},{"path",path},{"clipboard","false"},{"result","saved"}});
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));QVERIFY(QFileInfo::exists(path));
        QImage image(path);QVERIFY(!image.isNull());QCOMPARE(image.width(),64);QCOMPARE(image.height(),64);QCOMPARE(context.values().value("saved").toString(),path);
    }
    void quickScreenshotContextCanBeConsumedByScreenCaptureModule()
    {
        QTemporaryDir directory;
        const auto path=directory.filePath("quick-context.png");
        ap::ExecutionContext context;
        QString error;
        QVERIFY(context.initialize({{"saved",ap::VariableType::Text,{},{}}},error));
        ap::ActionExtraContextData extra;
        extra.captureImage=QImage(23,17,QImage::Format_ARGB32);
        extra.captureImage.fill(QColor("#245a9b"));
        extra.captureArea=QRect(101,202,23,17);
        extra.trigger=ap::ActionTrigger::QuickScreenShot;
        ap::ModuleServices services;
        services.extraContext=&extra;
        const auto step=module(ap::StepType::ScreenCapture,{{"source","captureContext"},{"path",path},{"clipboard","false"},{"result","saved"}});
        QVERIFY2(ap::executeDataModule(step,context,error,services),qPrintable(error));
        QImage saved(path);
        QVERIFY(!saved.isNull());
        QCOMPARE(saved.size(),QSize(23,17));
        QCOMPARE(saved.pixelColor(0,0),QColor("#245a9b"));
        QCOMPARE(context.values().value("saved").toString(),path);
        QCOMPARE(extra.captureArea,QRect(101,202,23,17));
        QCOMPARE(extra.trigger,ap::ActionTrigger::QuickScreenShot);
    }
    void quickScreenshotContextFlowsThroughActionRunner()
    {
        QTemporaryDir directory;
        const auto path=directory.filePath("runner-context.png");
        auto document=ap::starterDocument();
        auto& action=document.actions[0];
        action.variables={{"saved",ap::VariableType::Text,{},{}}};
        action.steps={module(ap::StepType::ScreenCapture,{{"source","captureContext"},{"path",path},{"clipboard","false"},{"result","saved"}})};
        ap::ActionExtraContextData extra;
        extra.captureImage=QImage(19,13,QImage::Format_ARGB32);
        extra.captureImage.fill(QColor("#9b4a24"));
        extra.captureArea=QRect(7,11,19,13);
        extra.trigger=ap::ActionTrigger::QuickScreenShot;
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(action,0,{},extra));
        QVERIFY(done.wait(1000));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        QImage saved(path);
        QVERIFY(!saved.isNull());
        QCOMPARE(saved.size(),QSize(19,13));
        QCOMPARE(saved.pixelColor(0,0),QColor("#9b4a24"));
        QCOMPARE(runner.variables().value("saved").toString(),path);
        QCOMPARE(runner.extraContext().captureArea,QRect(7,11,19,13));
        QCOMPARE(runner.extraContext().trigger,ap::ActionTrigger::QuickScreenShot);
    }
    void tempPathModuleCreatesFilesDirsValidatesFragmentsAndHonorsCancellation()
    {
        QTemporaryDir dir;QVERIFY(dir.isValid());
        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"out",ap::VariableType::Text,{},{}},{"ok",ap::VariableType::Boolean,"false",{}}},error));
        const auto fileStep=module(ap::StepType::TempPath,{{"kind","file"},{"prefix","doc_"},{"extension","txt"},
            {"create","true"},{"baseDir",dir.path()},{"result","out"},{"isSuccess","ok"}});
        QVERIFY2(ap::validateDataModule(fileStep).isEmpty(),qPrintable(ap::validateDataModule(fileStep)));
        QVERIFY2(ap::executeDataModule(fileStep,context,error),qPrintable(error));
        const auto firstPath=context.values().value("out").toString();
        QVERIFY(context.values().value("ok").toBool());
        QVERIFY(QFileInfo::exists(firstPath));
        QVERIFY(QFileInfo(firstPath).isFile());
        QVERIFY(QFileInfo(firstPath).fileName().startsWith("doc_"));
        QVERIFY(firstPath.endsWith(".txt"));

        // Repeated execution yields distinct path.
        QVERIFY2(ap::executeDataModule(fileStep,context,error),qPrintable(error));
        QVERIFY(context.values().value("out").toString()!=firstPath);

        // Temp directory creation.
        const auto dirStep=module(ap::StepType::TempPath,{{"kind","dir"},{"prefix","sub_"},{"create","true"},
            {"baseDir",dir.path()},{"result","out"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(dirStep,context,error),qPrintable(error));
        const auto createdDir=context.values().value("out").toString();
        QVERIFY(QFileInfo(createdDir).isDir());

        // Invalid prefix fails or recovers when stopIfFail=false.
        auto badStep=fileStep;badStep.parameters["prefix"]="../escape";
        QVERIFY(!ap::executeDataModule(badStep,context,error));
        badStep.parameters["stopIfFail"]="false";
        QVERIFY2(ap::executeDataModule(badStep,context,error),qPrintable(error));
        QVERIFY(!context.values().value("ok").toBool());

        // Cancellation prevents creation.
        ap::ModuleServices cancelledServices;cancelledServices.cancelled=[]{return true;};
        const int beforeCount=QDir(dir.path()).entryList(QDir::NoDotAndDotDot|QDir::AllEntries).size();
        QVERIFY(!ap::executeDataModule(fileStep,context,error,cancelledServices));
        QCOMPARE(QDir(dir.path()).entryList(QDir::NoDotAndDotDot|QDir::AllEntries).size(),beforeCount);
    }
    void pathInfoModuleExtractsAllComponentsAndHandlesRootsAndErrors()
    {
        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"dir",ap::VariableType::Text,{},{}},{"name",ap::VariableType::Text,{},{}},
            {"base",ap::VariableType::Text,{},{}},{"ext",ap::VariableType::Text,{},{}},
            {"drive",ap::VariableType::Text,{},{}},{"parent",ap::VariableType::Text,{},{}},
            {"rel",ap::VariableType::Text,{},{}},{"abs",ap::VariableType::Text,{},{}},
            {"norm",ap::VariableType::Text,{},{}},{"uri",ap::VariableType::Text,{},{}},
            {"ok",ap::VariableType::Boolean,"false",{}},{"bad",ap::VariableType::List,"x",{}}},error));
        const auto step=module(ap::StepType::PathInfo,{
            {"path","C:\\Work\\Sub\\..\\Docs\\archive.tar.gz"},{"basePath","C:\\Work"},
            {"dirName","dir"},{"fileName","name"},{"baseName","base"},{"extension","ext"},
            {"drive","drive"},{"parentDir","parent"},{"relativePath","rel"},
            {"absolutePath","abs"},{"normalizedPath","norm"},{"uri","uri"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(step,context,error),qPrintable(error));
        QCOMPARE(context.values().value("dir").toString(),QStringLiteral("C:\\Work\\Docs"));
        QCOMPARE(context.values().value("name").toString(),QStringLiteral("archive.tar.gz"));
        QCOMPARE(context.values().value("base").toString(),QStringLiteral("archive.tar"));
        QCOMPARE(context.values().value("ext").toString(),QStringLiteral(".gz"));
        QCOMPARE(context.values().value("drive").toString(),QStringLiteral("C:\\"));
        QCOMPARE(context.values().value("parent").toString(),QStringLiteral("C:\\Work\\Docs"));
        QCOMPARE(context.values().value("rel").toString(),QStringLiteral("Docs\\archive.tar.gz"));
        QCOMPARE(context.values().value("norm").toString(),QStringLiteral("C:\\Work\\Docs\\archive.tar.gz"));
        QVERIFY(context.values().value("uri").toString().startsWith("file:///C:/Work/Docs/archive.tar.gz"));
        QVERIFY(context.values().value("ok").toBool());

        // Drive root edge case.
        auto rootStep=step;rootStep.parameters["path"]="C:\\";
        QVERIFY2(ap::executeDataModule(rootStep,context,error),qPrintable(error));
        QCOMPARE(context.values().value("drive").toString(),QStringLiteral("C:\\"));
        QVERIFY(context.values().value("name").toString().isEmpty());
        QVERIFY(context.values().value("parent").toString().isEmpty());

        // Output type mismatch keeps context atomic.
        auto atomicStep=step;atomicStep.parameters["dirName"]="bad";
        const auto before=context.values();
        QVERIFY(!ap::executeDataModule(atomicStep,context,error));
        QCOMPARE(context.values(),before);

        // Empty resolved path recovers when stopIfFail=false.
        auto emptyStep=step;emptyStep.parameters["path"]="   ";emptyStep.parameters["stopIfFail"]="false";
        QVERIFY2(ap::executeDataModule(emptyStep,context,error),qPrintable(error));
        QVERIFY(!context.values().value("ok").toBool());
    }
    void buildPathAndSystemPathModulesResolveFoldersEnvVarsAndCreateDirs()
    {
        QTemporaryDir dir;QVERIFY(dir.isValid());
        qputenv("AP_UNIT_TEST_SEG","nested_env");
        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"out",ap::VariableType::Text,{},{}},{"ok",ap::VariableType::Boolean,"false",{}}},error));

        const auto sysDesktop=module(ap::StepType::SystemPath,{{"folder","desktop"},{"result","out"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(sysDesktop,context,error),qPrintable(error));
        QVERIFY(!context.values().value("out").toString().isEmpty());
        QVERIFY(context.values().value("ok").toBool());

        const auto sysEnv=module(ap::StepType::SystemPath,{{"folder","envVar"},{"envName","AP_UNIT_TEST_SEG"},{"result","out"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(sysEnv,context,error),qPrintable(error));
        QCOMPARE(context.values().value("out").toString(),QStringLiteral("nested_env"));

        const auto missingEnv=module(ap::StepType::SystemPath,{{"folder","envVar"},{"envName","AP_DEFINITELY_MISSING_VAR_XYZ"},{"stopIfFail","false"},{"result","out"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(missingEnv,context,error),qPrintable(error));
        QVERIFY(!context.values().value("ok").toBool());

        const auto build=module(ap::StepType::BuildPath,{{"base","custom"},{"basePath",dir.path()},
            {"parts","%AP_UNIT_TEST_SEG%\nsubfolder"},{"expandEnv","true"},{"ensureExists","true"},{"result","out"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(build,context,error),qPrintable(error));
        const auto built=context.values().value("out").toString();
        QVERIFY(built.endsWith(QStringLiteral("nested_env\\subfolder")));
        QVERIFY(QFileInfo(built).isDir());

        // Known folder base (temp) + segment.
        const auto buildTemp=module(ap::StepType::BuildPath,{{"base","temp"},{"parts","ap_probe_dir"},{"ensureExists","false"},{"result","out"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(buildTemp,context,error),qPrintable(error));
        QVERIFY(context.values().value("out").toString().endsWith(QStringLiteral("ap_probe_dir")));
        qunsetenv("AP_UNIT_TEST_SEG");
    }
    void guidAndRandomModulesSupportFormatsSeedsUniquenessAndErrors()
    {
        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"text",ap::VariableType::Text,{},{}},{"items",ap::VariableType::List,"alpha\nbeta\ngamma",{}},
            {"listOut",ap::VariableType::List,{},{}},{"num",ap::VariableType::Number,"0",{}},{"ok",ap::VariableType::Boolean,"false",{}}},error));

        // GUID formats
        for(const auto& pair:QVector<QPair<QString,int>>{{"N",32},{"D",36},{"B",38},{"P",38}}){
            const auto guid=module(ap::StepType::GenerateGuid,{{"format",pair.first},{"uppercase","true"},{"count","1"},{"result","text"},{"listResult","listOut"},{"isSuccess","ok"}});
            QVERIFY2(ap::executeDataModule(guid,context,error),qPrintable(error));
            const auto val=context.values().value("text").toString();
            QCOMPARE(val.size(),pair.second);QCOMPARE(val,val.toUpper());
            QCOMPARE(context.values().value("listOut").toList().size(),1);
        }
        const auto guidX=module(ap::StepType::GenerateGuid,{{"format","X"},{"uppercase","false"},{"count","3"},{"result","text"},{"listResult","listOut"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(guidX,context,error),qPrintable(error));
        const auto guids=context.values().value("listOut").toList();
        QCOMPARE(guids.size(),3);QVERIFY(guids[0].toString().startsWith("{0x"));
        QVERIFY(guids[0]!=guids[1]&&guids[1]!=guids[2]);

        // Seeded reproducible random integer + uniqueness
        const auto randInt=module(ap::StepType::RandomValue,{{"mode","integer"},{"min","10"},{"max","14"},{"count","5"},{"unique","true"},{"seed","42"},{"result","num"},{"listResult","listOut"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(randInt,context,error),qPrintable(error));
        const auto firstDraw=context.values().value("listOut").toList();
        QCOMPARE(firstDraw.size(),5);
        QSet<qint64> seen;for(const auto& v:firstDraw)seen.insert(v.toLongLong());
        QCOMPARE(seen.size(),5);
        QVERIFY2(ap::executeDataModule(randInt,context,error),qPrintable(error));
        QCOMPARE(context.values().value("listOut").toList(),firstDraw);

        // Unique draw exceeding range fails or recovers
        auto tooMany=randInt;tooMany.parameters["count"]="6";
        QVERIFY(!ap::executeDataModule(tooMany,context,error));
        tooMany.parameters["stopIfFail"]="false";
        QVERIFY2(ap::executeDataModule(tooMany,context,error),qPrintable(error));
        QVERIFY(!context.values().value("ok").toBool());

        // Decimal, text, listItem
        const auto randDec=module(ap::StepType::RandomValue,{{"mode","decimal"},{"min","1.5"},{"max","2.5"},{"decimals","3"},{"seed","7"},{"result","num"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(randDec,context,error),qPrintable(error));
        const double decVal=context.values().value("num").toDouble();
        QVERIFY(decVal>=1.5&&decVal<=2.5);

        const auto randText=module(ap::StepType::RandomValue,{{"mode","text"},{"length","12"},{"charset","custom"},{"customChars","AB"},{"seed","9"},{"result","text"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(randText,context,error),qPrintable(error));
        const auto generatedText=context.values().value("text").toString();
        QCOMPARE(generatedText.size(),12);
        for(const QChar c:generatedText)QVERIFY(c=='A'||c=='B');

        const auto randItem=module(ap::StepType::RandomValue,{{"mode","listItem"},{"list","items"},{"count","3"},{"unique","true"},{"seed","5"},{"result","text"},{"listResult","listOut"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(randItem,context,error),qPrintable(error));
        QCOMPARE(context.values().value("listOut").toList().size(),3);
    }
    void numberCompareAndConvertModulesCoverPrecisionChineseCurrencyBasesAndErrors()
    {
        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"flag",ap::VariableType::Boolean,"false",{}},{"valid",ap::VariableType::Boolean,"false",{}},
            {"ok",ap::VariableType::Boolean,"false",{}},{"text",ap::VariableType::Text,{},{}},{"num",ap::VariableType::Number,"0",{}}},error));

        // NumberCompare with tolerance & ranges
        const auto eqTol=module(ap::StepType::NumberCompare,{{"operation","eq"},{"left","0.3000001"},{"right","0.3"},{"tolerance","0.001"},{"result","flag"},{"isValid","valid"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(eqTol,context,error),qPrintable(error));
        QVERIFY(context.values().value("flag").toBool());QVERIFY(context.values().value("valid").toBool());

        const auto inRange=module(ap::StepType::NumberCompare,{{"operation","betweenExclusive"},{"left","5"},{"min","5"},{"max","10"},{"result","flag"},{"isValid","valid"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(inRange,context,error),qPrintable(error));
        QVERIFY(!context.values().value("flag").toBool());

        const auto invalidAsFalse=module(ap::StepType::NumberCompare,{{"operation","gt"},{"left","not-a-num"},{"right","1"},{"treatInvalidAsFalse","true"},{"result","flag"},{"isValid","valid"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(invalidAsFalse,context,error),qPrintable(error));
        QVERIFY(!context.values().value("flag").toBool());QVERIFY(!context.values().value("valid").toBool());QVERIFY(context.values().value("ok").toBool());

        auto invalidFail=invalidAsFalse;invalidFail.parameters["treatInvalidAsFalse"]="false";
        QVERIFY(!ap::executeDataModule(invalidFail,context,error));

        // NumberConvert: format, rounding, percent, currency, baseConvert, chineseAmount
        const auto fmt=module(ap::StepType::NumberConvert,{{"operation","format"},{"input","12345.675"},{"decimals","2"},{"roundingMode","halfUp"},{"thousands","true"},{"result","text"},{"numericResult","num"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(fmt,context,error),qPrintable(error));
        QCOMPARE(context.values().value("text").toString(),QStringLiteral("12,345.68"));

        const auto bankEven=module(ap::StepType::NumberConvert,{{"operation","integer"},{"input","2.5"},{"roundingMode","halfEven"},{"result","text"},{"numericResult","num"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(bankEven,context,error),qPrintable(error));
        QCOMPARE(context.values().value("text").toString(),QStringLiteral("2"));

        const auto pct=module(ap::StepType::NumberConvert,{{"operation","percent"},{"input","0.1256"},{"decimals","1"},{"result","text"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(pct,context,error),qPrintable(error));
        QCOMPARE(context.values().value("text").toString(),QStringLiteral("12.6%"));

        const auto cur=module(ap::StepType::NumberConvert,{{"operation","currency"},{"input","-1234.5"},{"decimals","2"},{"thousands","true"},{"currencySymbol","$"},{"result","text"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(cur,context,error),qPrintable(error));
        QCOMPARE(context.values().value("text").toString(),QStringLiteral("-$1,234.50"));

        const auto baseConv=module(ap::StepType::NumberConvert,{{"operation","baseConvert"},{"input","0xFF"},{"fromBase","16"},{"toBase","2"},{"result","text"},{"numericResult","num"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(baseConv,context,error),qPrintable(error));
        QCOMPARE(context.values().value("text").toString(),QStringLiteral("11111111"));
        QCOMPARE(context.values().value("num").toDouble(),255.0);

        QString cErr;
        QCOMPARE(ap::formatChineseCurrency(0.0,cErr),QStringLiteral("零元整"));
        QCOMPARE(ap::formatChineseCurrency(12.34,cErr),QStringLiteral("壹拾贰元叁角肆分"));
        QCOMPARE(ap::formatChineseCurrency(10005.06,cErr),QStringLiteral("壹万零伍元零陆分"));
        QCOMPARE(ap::formatChineseCurrency(-100.5,cErr),QStringLiteral("负壹佰元伍角整"));
        const auto cn=module(ap::StepType::NumberConvert,{{"operation","chineseAmount"},{"input","10005.06"},{"result","text"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(cn,context,error),qPrintable(error));
        QCOMPARE(context.values().value("text").toString(),QStringLiteral("壹万零伍元零陆分"));
    }
    void colorOperationModuleParsesConvertsMixesAdjustsAndValidates()
    {
        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"res",ap::VariableType::Text,{},{}},{"hex",ap::VariableType::Text,{},{}},
            {"rgb",ap::VariableType::Text,{},{}},{"hsl",ap::VariableType::Text,{},{}},
            {"r",ap::VariableType::Integer,"0",{}},{"g",ap::VariableType::Integer,"0",{}},
            {"b",ap::VariableType::Integer,"0",{}},{"a",ap::VariableType::Integer,"0",{}},
            {"ok",ap::VariableType::Boolean,"false",{}}},error));

        const auto conv=module(ap::StepType::ColorOperation,{{"operation","convert"},{"color","rgba(255, 128, 0, 0.5)"},{"outputFormat","hexAlpha"},
            {"result","res"},{"hex","hex"},{"rgb","rgb"},{"hsl","hsl"},{"red","r"},{"green","g"},{"blue","b"},{"alphaOut","a"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(conv,context,error),qPrintable(error));
        QCOMPARE(context.values().value("hex").toString(),QStringLiteral("#FF8000"));
        QCOMPARE(context.values().value("res").toString(),QStringLiteral("#80FF8000"));
        QCOMPARE(context.values().value("r").toLongLong(),255LL);
        QCOMPARE(context.values().value("g").toLongLong(),128LL);
        QCOMPARE(context.values().value("b").toLongLong(),0LL);
        QCOMPARE(context.values().value("a").toLongLong(),128LL);

        const auto mix=module(ap::StepType::ColorOperation,{{"operation","mix"},{"color","#FF0000"},{"color2","#0000FF"},{"ratio","0.5"},{"outputFormat","hex"},{"result","res"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(mix,context,error),qPrintable(error));
        QCOMPARE(context.values().value("res").toString(),QStringLiteral("#800080"));

        const auto inv=module(ap::StepType::ColorOperation,{{"operation","invert"},{"color","rgb(10, 20, 30)"},{"outputFormat","rgb"},{"result","res"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(inv,context,error),qPrintable(error));
        QCOMPARE(context.values().value("res").toString(),QStringLiteral("rgb(245, 235, 225)"));

        const auto hslIn=module(ap::StepType::ColorOperation,{{"operation","convert"},{"color","hsl(120, 100%, 50%)"},{"outputFormat","hex"},{"result","res"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(hslIn,context,error),qPrintable(error));
        QCOMPARE(context.values().value("res").toString(),QStringLiteral("#00FF00"));

        auto badColor=conv;badColor.parameters["color"]="not_a_color";
        QVERIFY(!ap::executeDataModule(badColor,context,error));
        badColor.parameters["stopIfFail"]="false";
        QVERIFY2(ap::executeDataModule(badColor,context,error),qPrintable(error));
        QVERIFY(!context.values().value("ok").toBool());
    }
    void utilityModulesSerializeRoundTripRenameVariablesAndRunInActionRunner()
    {
        QTemporaryDir dir;QVERIFY(dir.isValid());
        auto document=ap::starterDocument();
        auto& action=document.actions[0];
        action.variables={{"tmpPath",ap::VariableType::Text,{},{}},{"fname",ap::VariableType::Text,{},{}},
            {"guid",ap::VariableType::Text,{},{}},{"cn",ap::VariableType::Text,{},{}},{"col",ap::VariableType::Text,{},{}}};
        action.steps={
            module(ap::StepType::TempPath,{{"kind","file"},{"prefix","wf_"},{"extension",".log"},{"create","false"},{"baseDir",dir.path()},{"result","tmpPath"}}),
            module(ap::StepType::PathInfo,{{"path","{tmpPath}"},{"fileName","fname"}}),
            module(ap::StepType::GenerateGuid,{{"format","N"},{"uppercase","true"},{"count","1"},{"result","guid"}}),
            module(ap::StepType::NumberConvert,{{"operation","chineseAmount"},{"input","88.5"},{"result","cn"}}),
            module(ap::StepType::ColorOperation,{{"operation","setAlpha"},{"color","#112233"},{"alpha","128"},{"outputFormat","hexAlpha"},{"result","col"}})
        };
        // JSON roundtrip
        const auto json=ap::serializeSteps(action.steps);
        QVector<ap::Step> restored;QString error;
        QVERIFY2(ap::deserializeSteps(json,restored,error),qPrintable(error));
        QCOMPARE(restored,action.steps);

        // Variable rename updates utility module parameters
        QVERIFY2(ap::renameWorkflowVariable(action,{},"tmpPath","generatedPath",error),qPrintable(error));
        QCOMPARE(action.steps[0].parameters.value("result"),QStringLiteral("generatedPath"));
        QCOMPARE(action.steps[1].parameters.value("path"),QStringLiteral("{generatedPath}"));

        // Execute end-to-end via ActionRunner
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(action,0));
        QVERIFY(done.wait(2000));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        QVERIFY(runner.variables().value("fname").toString().startsWith("wf_"));
        QCOMPARE(runner.variables().value("guid").toString().size(),32);
        QCOMPARE(runner.variables().value("cn").toString(),QStringLiteral("捌拾捌元伍角整"));
        QCOMPARE(runner.variables().value("col").toString(),QStringLiteral("#80112233"));
    }
    void fileOperationModuleHandlesLifecycleListingAttributesShortcutAndErrors()
    {
        QTemporaryDir root;QVERIFY(root.isValid());
        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"res",ap::VariableType::Text,{},{}},{"list",ap::VariableType::List,{},{}},
            {"cnt",ap::VariableType::Integer,"0",{}},{"args",ap::VariableType::Text,{},{}},
            {"wdir",ap::VariableType::Text,{},{}},{"ok",ap::VariableType::Boolean,"false",{}},
            {"lnkT",ap::VariableType::Text,{},{}},{"lnkA",ap::VariableType::Text,{},{}}},error));

        const QString subDir=root.filePath("alpha/nested");
        QVERIFY2(ap::executeDataModule(module(ap::StepType::FileOperation,{{"operation","createDir"},{"source",subDir},{"result","res"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(QFileInfo(subDir).isDir());

        const QString fileA=QDir(subDir).filePath("a.txt");
        const QString fileB=QDir(subDir).filePath("b.md");
        QVERIFY2(ap::executeDataModule(module(ap::StepType::FileOperation,{{"operation","createFile"},{"source",fileA},{"result","res"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(QFileInfo(fileA).isFile());
        // Overwrite=false should fail
        QVERIFY(!ap::executeDataModule(module(ap::StepType::FileOperation,{{"operation","createFile"},{"source",fileA},{"overwrite","false"}}),context,error));
        // Write some bytes to b.md for size sorting
        {QFile f(fileB);QVERIFY(f.open(QIODevice::WriteOnly));f.write("0123456789");}

        // Copy directory recursively
        const QString copyDir=root.filePath("beta");
        QVERIFY2(ap::executeDataModule(module(ap::StepType::FileOperation,{{"operation","copy"},{"source",root.filePath("alpha")},{"destination",copyDir},{"recursive","true"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(QFileInfo::exists(QDir(copyDir).filePath("nested/a.txt")));
        // Self-copy rejected
        QVERIFY(!ap::executeDataModule(module(ap::StepType::FileOperation,{{"operation","copy"},{"source",copyDir},{"destination",QDir(copyDir).filePath("child")}}),context,error));

        // List with wildcard filter and sort by size descending
        QVERIFY2(ap::executeDataModule(module(ap::StepType::FileOperation,{{"operation","list"},{"source",copyDir},{"recursive","true"},
            {"entryFilter","files"},{"filter","*.txt;*.md"},{"sortBy","size"},{"descending","true"},{"listResult","list"},{"count","cnt"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("cnt").toLongLong(),2LL);
        const auto listed=context.values().value("list").toList();
        QVERIFY(listed[0].toString().endsWith("b.md"));
        QVERIFY(listed[1].toString().endsWith("a.txt"));

        // Rename & Move
        const QString copiedA=QDir(copyDir).filePath("nested/a.txt");
        QVERIFY2(ap::executeDataModule(module(ap::StepType::FileOperation,{{"operation","rename"},{"source",copiedA},{"destination","renamed.txt"},{"result","res"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        const QString renamedA=context.values().value("res").toString();
        QVERIFY(QFileInfo::exists(renamedA));
        const QString movedA=root.filePath("moved.txt");
        QVERIFY2(ap::executeDataModule(module(ap::StepType::FileOperation,{{"operation","move"},{"source",renamedA},{"destination",movedA},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(QFileInfo::exists(movedA));QVERIFY(!QFileInfo::exists(renamedA));

        // Set and clear file attributes
        QVERIFY2(ap::executeDataModule(module(ap::StepType::FileOperation,{{"operation","setAttributes"},{"source",movedA},{"attrHidden","set"},{"attrReadonly","set"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        const DWORD attrs=GetFileAttributesW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(movedA).utf16()));
        QVERIFY((attrs&FILE_ATTRIBUTE_HIDDEN)!=0);QVERIFY((attrs&FILE_ATTRIBUTE_READONLY)!=0);
        QVERIFY2(ap::executeDataModule(module(ap::StepType::FileOperation,{{"operation","setAttributes"},{"source",movedA},{"attrHidden","clear"},{"attrReadonly","clear"},{"isSuccess","ok"}}),context,error),qPrintable(error));

        // Create real .lnk shortcut and verify resolveShortcut + CheckPathExists
        const QString lnkPath=root.filePath("demo.lnk");
        const HRESULT hrInit=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        IShellLinkW* link=nullptr;IPersistFile* pf=nullptr;
        if(SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_IShellLinkW,reinterpret_cast<void**>(&link)))&&link){
            link->SetPath(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(movedA).utf16()));
            link->SetArguments(L"--flag=1");
            link->SetWorkingDirectory(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(root.path()).utf16()));
            if(SUCCEEDED(link->QueryInterface(IID_IPersistFile,reinterpret_cast<void**>(&pf)))&&pf){
                pf->Save(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(lnkPath).utf16()),TRUE);
                pf->Release();
            }
            link->Release();
        }
        if(SUCCEEDED(hrInit))CoUninitialize();
        QVERIFY(QFileInfo::exists(lnkPath));

        QVERIFY2(ap::executeDataModule(module(ap::StepType::FileOperation,{{"operation","resolveShortcut"},{"source",lnkPath},{"result","res"},{"lnkArguments","args"},{"lnkWorkDir","wdir"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(QFileInfo(context.values().value("res").toString()).fileName(),QStringLiteral("moved.txt"));
        QCOMPARE(context.values().value("args").toString(),QStringLiteral("--flag=1"));

        QVERIFY2(ap::executeDataModule(module(ap::StepType::CheckPathExists,{{"path",lnkPath},{"lnkTarget","lnkT"},{"lnkArguments","lnkA"}}),context,error),qPrintable(error));
        QCOMPARE(QFileInfo(context.values().value("lnkT").toString()).fileName(),QStringLiteral("moved.txt"));
        QCOMPARE(context.values().value("lnkA").toString(),QStringLiteral("--flag=1"));

        // Delete & error recovery
        QVERIFY2(ap::executeDataModule(module(ap::StepType::FileOperation,{{"operation","delete"},{"source",copyDir},{"recursive","true"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(!QFileInfo::exists(copyDir));
        QVERIFY2(ap::executeDataModule(module(ap::StepType::FileOperation,{{"operation","delete"},{"source",copyDir},{"stopIfFail","false"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(!context.values().value("ok").toBool());
    }
    void windowOperationModuleControlsRealWin32WindowAndSendsMessages()
    {
        HWND hwnd=CreateWindowExW(0,L"STATIC",L"ActionPanelWinOpTest",WS_OVERLAPPEDWINDOW,100,120,320,240,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        QVERIFY(hwnd!=nullptr);
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        UpdateWindow(hwnd);
        QCoreApplication::processEvents();
        HWND child=CreateWindowExW(0,L"STATIC",L"ChildLabel",WS_CHILD|WS_VISIBLE,10,10,100,24,hwnd,nullptr,GetModuleHandleW(nullptr),nullptr);
        QVERIFY(child!=nullptr);
        const QString hStr=QString::number(static_cast<qulonglong>(reinterpret_cast<quintptr>(hwnd)));

        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"h",ap::VariableType::Integer,"0",{}},{"mret",ap::VariableType::Integer,"0",{}},
            {"children",ap::VariableType::List,{},{}},{"top",ap::VariableType::Boolean,"false",{}},{"ok",ap::VariableType::Boolean,"false",{}}},error));

        // setTitle + sendMessage(WM_GETTEXTLENGTH)
        QVERIFY2(ap::executeDataModule(module(ap::StepType::WindowOperation,{{"targetMode","handle"},{"hWnd",hStr},{"operation","setTitle"},{"newTitle","HelloWin123"},{"handle","h"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY2(ap::executeDataModule(module(ap::StepType::WindowOperation,{{"targetMode","handle"},{"hWnd",hStr},{"operation","sendMessage"},{"message","0x000E"},{"messageResult","mret"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("mret").toLongLong(),11LL);

        // moveResize
        QVERIFY2(ap::executeDataModule(module(ap::StepType::WindowOperation,{{"targetMode","handle"},{"hWnd",hStr},{"operation","moveResize"},{"x","140"},{"y","160"},{"width","400"},{"height","300"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        RECT rc{};QVERIFY(GetWindowRect(hwnd,&rc));
        QCOMPARE(static_cast<int>(rc.left),140);QCOMPARE(static_cast<int>(rc.right-rc.left),400);

        // setTopmost / toggleTopmost / setAlpha / postMessage / getChildWindows
        QVERIFY2(ap::executeDataModule(module(ap::StepType::WindowOperation,{{"targetMode","handle"},{"hWnd",hStr},{"operation","setTopmost"},{"isTopmost","top"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        const bool actualTopmost=(GetWindowLongPtrW(hwnd,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0;
        QCOMPARE(context.values().value("top").toBool(),actualTopmost);
        QVERIFY2(ap::executeDataModule(module(ap::StepType::WindowOperation,{{"targetMode","handle"},{"hWnd",hStr},{"operation","toggleTopmost"},{"isTopmost","top"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        const bool actualTopmostAfterToggle=(GetWindowLongPtrW(hwnd,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0;
        QCOMPARE(context.values().value("top").toBool(),actualTopmostAfterToggle);
        QVERIFY2(ap::executeDataModule(module(ap::StepType::WindowOperation,{{"targetMode","handle"},{"hWnd",hStr},{"operation","setAlpha"},{"alpha","200"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY2(ap::executeDataModule(module(ap::StepType::WindowOperation,{{"targetMode","handle"},{"hWnd",hStr},{"operation","postMessage"},{"message","0"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY2(ap::executeDataModule(module(ap::StepType::WindowOperation,{{"targetMode","handle"},{"hWnd",hStr},{"operation","getChildWindows"},{"listResult","children"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("children").toList().size(),1);

        // Find window by title (onlyVisible=false since test window isn't shown)
        QVERIFY2(ap::executeDataModule(module(ap::StepType::WindowOperation,{{"targetMode","find"},{"windowName","HelloWin123"},{"onlyVisible","false"},{"operation","setTitle"},{"newTitle","FoundWin"},{"handle","h"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("h").toULongLong(),static_cast<qulonglong>(reinterpret_cast<quintptr>(hwnd)));

        // Invalid handle recovery
        QVERIFY2(ap::executeDataModule(module(ap::StepType::WindowOperation,{{"targetMode","handle"},{"hWnd","999999991"},{"operation","activate"},{"stopIfFail","false"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(!context.values().value("ok").toBool());

        DestroyWindow(hwnd);
    }
    void systemInfoModuleReadsOverviewDisplaysPowerNetworkEnvAndRegistry()
    {
        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"res",ap::VariableType::Text,{},{}},{"num",ap::VariableType::Number,"0",{}},
            {"flag",ap::VariableType::Boolean,"false",{}},{"dict",ap::VariableType::Dictionary,{},{}},
            {"list",ap::VariableType::List,{},{}},{"ok",ap::VariableType::Boolean,"false",{}}},error));

        QVERIFY2(ap::executeDataModule(module(ap::StepType::SystemInfo,{{"operation","overview"},{"result","res"},{"numericResult","num"},{"dictResult","dict"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(context.values().value("dict").toMap().value("cpuCount").toLongLong()>=1);
        QVERIFY(context.values().value("dict").toMap().value("totalMemoryMB").toLongLong()>0);

        QVERIFY2(ap::executeDataModule(module(ap::StepType::SystemInfo,{{"operation","displays"},{"numericResult","num"},{"listResult","list"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(context.values().value("num").toLongLong()>=1);

        QVERIFY2(ap::executeDataModule(module(ap::StepType::SystemInfo,{{"operation","power"},{"dictResult","dict"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(context.values().value("dict").toMap().contains("acOnline"));

        QVERIFY2(ap::executeDataModule(module(ap::StepType::SystemInfo,{{"operation","network"},{"listResult","list"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(!context.values().value("list").toList().isEmpty());

        qputenv("AP_SYSINFO_ENV","hello_env");
        QVERIFY2(ap::executeDataModule(module(ap::StepType::SystemInfo,{{"operation","envGet"},{"envName","AP_SYSINFO_ENV"},{"result","res"},{"boolResult","flag"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("res").toString(),QStringLiteral("hello_env"));
        QVERIFY2(ap::executeDataModule(module(ap::StepType::SystemInfo,{{"operation","envList"},{"dictResult","dict"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("dict").toMap().value("AP_SYSINFO_ENV").toString(),QStringLiteral("hello_env"));
        qunsetenv("AP_SYSINFO_ENV");

        // Registry round-trip under HKCU\Software\ActionPanel\UnitTestTemp
        const QString regPath=QStringLiteral("Software\\ActionPanel\\UnitTestTemp");
        QVERIFY2(ap::executeDataModule(module(ap::StepType::SystemInfo,{{"operation","regWrite"},{"regRoot","HKCU"},{"regPath",regPath},{"regName","StrVal"},{"regType","REG_SZ"},{"regValue","TestData"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY2(ap::executeDataModule(module(ap::StepType::SystemInfo,{{"operation","regRead"},{"regRoot","HKCU"},{"regPath",regPath},{"regName","StrVal"},{"result","res"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("res").toString(),QStringLiteral("TestData"));
        QVERIFY2(ap::executeDataModule(module(ap::StepType::SystemInfo,{{"operation","regWrite"},{"regRoot","HKCU"},{"regPath",regPath},{"regName","DwordVal"},{"regType","REG_DWORD"},{"regValue","42"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY2(ap::executeDataModule(module(ap::StepType::SystemInfo,{{"operation","regRead"},{"regRoot","HKCU"},{"regPath",regPath},{"regName","DwordVal"},{"numericResult","num"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("num").toDouble(),42.0);
        QVERIFY2(ap::executeDataModule(module(ap::StepType::SystemInfo,{{"operation","regDelete"},{"regRoot","HKCU"},{"regPath",regPath},{"regName","StrVal"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY2(ap::executeDataModule(module(ap::StepType::SystemInfo,{{"operation","regDelete"},{"regRoot","HKCU"},{"regPath",regPath},{"regName","DwordVal"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        RegDeleteKeyW(HKEY_CURRENT_USER,L"Software\\ActionPanel\\UnitTestTemp");
    }
    void clipboardWaitModuleInspectsFormatsHtmlAndDetectsChanges()
    {
        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"changed",ap::VariableType::Boolean,"false",{}},{"ctype",ap::VariableType::Text,{},{}},
            {"text",ap::VariableType::Text,{},{}},{"formats",ap::VariableType::List,{},{}},
            {"ms",ap::VariableType::Integer,"0",{}},{"ok",ap::VariableType::Boolean,"false",{}}},error));

        auto* htmlMime=new QMimeData;
        htmlMime->setHtml(QStringLiteral("<b>Bold</b>"));
        htmlMime->setText(QStringLiteral("Bold"));
        htmlMime->setData(QStringLiteral("application/x-ap-custom"),QByteArray("payload-42"));
        QApplication::clipboard()->setMimeData(htmlMime);

        QVERIFY2(ap::executeDataModule(module(ap::StepType::ClipboardWait,{{"operation","inspect"},{"contentType","ctype"},{"formats","formats"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("ctype").toString(),QStringLiteral("html"));
        QVERIFY(!context.values().value("formats").toList().isEmpty());

        QVERIFY2(ap::executeDataModule(module(ap::StepType::ClipboardWait,{{"operation","getHtml"},{"text","text"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(context.values().value("text").toString().contains("Bold"));

        QVERIFY2(ap::executeDataModule(module(ap::StepType::ClipboardWait,{{"operation","getFormat"},{"customFormat","application/x-ap-custom"},{"text","text"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("text").toString(),QStringLiteral("payload-42"));

        // Timeout with stopIfFail=false
        QVERIFY2(ap::executeDataModule(module(ap::StepType::ClipboardWait,{{"operation","waitChange"},{"timeoutMs","120"},{"pollIntervalMs","25"},{"stopIfFail","false"},{"changed","changed"},{"elapsedMs","ms"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(!context.values().value("changed").toBool());
        QVERIFY(!context.values().value("ok").toBool());

        // Write through the active platform. The windows plugin updates the Win32
        // sequence, while the offscreen plugin must leave the desktop untouched.
        const bool native=QGuiApplication::platformName()==QStringLiteral("windows");
        const DWORD initialSeq=GetClipboardSequenceNumber();
        QTimer writer;
        writer.setSingleShot(true);
        connect(&writer,&QTimer::timeout,[]{
            QApplication::clipboard()->setText(QStringLiteral("UpdatedClipboardText"));
        });
        writer.start(40);
        QVERIFY2(ap::executeDataModule(module(ap::StepType::ClipboardWait,{{"operation","waitChange"},{"timeoutMs","1500"},{"pollIntervalMs","25"},{"changed","changed"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(context.values().value("changed").toBool());
        QVERIFY(context.values().value("ok").toBool());
        QCOMPARE(QApplication::clipboard()->text(),QStringLiteral("UpdatedClipboardText"));
        if(native)QVERIFY(GetClipboardSequenceNumber()!=initialSeq);

        // Cancellation
        ap::ModuleServices cancelledServices;cancelledServices.cancelled=[]{return true;};
        QVERIFY(!ap::executeDataModule(module(ap::StepType::ClipboardWait,{{"operation","waitChange"},{"timeoutMs","1000"}}),context,error,cancelledServices));
    }
    void httpSseDeliversBeforeCloseAndDoesNotReplay()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const auto url=QString("http://127.0.0.1:%1/").arg(server.serverPort());
        const QByteArray payload=QByteArray::fromHex("efbbbf")+QStringLiteral(": hello\r\ndata: 中文\r\n\nid: 2\rtail").toUtf8();
        const auto split=payload.indexOf(QStringLiteral("中").toUtf8())+1;
        QTcpSocket* waiting=nullptr;
        int requests=0;
        bool eventHeader=false,early=false;
        connect(&server,&QTcpServer::newConnection,&server,[&]{
            auto* socket=server.nextPendingConnection();
            connect(socket,&QTcpSocket::readyRead,socket,[&,socket]{
                if(!socket->peek(8192).contains("\r\n\r\n"))return;
                const auto head=socket->readAll();
                eventHeader=head.toLower().contains("accept: text/event-stream");
                ++requests;
                if(requests==1){
                    socket->write("HTTP/1.1 503 Retry\r\nContent-Length: 5\r\nConnection: close\r\n\r\nskip\n");
                    socket->disconnectFromHost();
                    return;
                }
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nConnection: close\r\n");
                if(head.startsWith("GET /lines ")){
                    waiting=socket;
                    socket->write("Content-Length: "+QByteArray::number(payload.size())+"\r\n\r\n"+payload.left(2));
                    QTimer::singleShot(15,socket,[&,socket]{socket->write(payload.mid(2,payload.indexOf('\r')-1));});
                }else{
                    socket->write(head.startsWith("GET /short ")?"Content-Length: 120\r\n\r\none\npartial":"\r\none\ntwo\n");
                    socket->disconnectFromHost();
                }
            });
        });
        QStringList lines;
        QString error;
        ap::ExecutionContext ctx;
        QVERIFY(ctx.initialize({{"body",ap::VariableType::Text,{},{}},{"ok",ap::VariableType::Boolean,"true",{}}},error));
        auto http=module(ap::StepType::HttpRequest,{{"url",url+"lines"},{"useSse","true"},{"sseHandler","receive"},
            {"bodyOut","body"},{"timeoutMs","3000"},{"retries","2"},{"isSuccess","ok"}});
        ap::ModuleServices services;
        bool cancel=false,reject=false;
        services.cancelled=[&]{return cancel;};
        services.sseLine=[&](const QString& name,const QString& line,const std::function<bool()>&,QString& message){
            if(name!="receive")return false;
            lines.append(line);
            if(waiting){
                auto* socket=waiting;
                waiting=nullptr;
                early=socket->state()==QAbstractSocket::ConnectedState;
                const auto start=payload.indexOf('\r')+1;
                socket->write(payload.mid(start,split-start));
                QTimer::singleShot(20,socket,[&,socket]{
                    socket->write(payload.mid(split));
                    socket->disconnectFromHost();
                });
                QTest::qWait(45); // More readyRead and finished signals during a callback.
            }
            if(reject){message="stop here";return false;}
            if(http.parameters.value("url").endsWith("/cancel"))cancel=true;
            return true;
        };
        QVERIFY2(ap::executeDataModule(http,ctx,error,services),qPrintable(error));
        QVERIFY(eventHeader && early);
        QCOMPARE(requests,2);
        QCOMPARE(lines,QStringList({": hello","data: 中文","","id: 2","tail"}));
        QCOMPARE(ctx.values().value("body").toString(),QString::fromUtf8(payload));
        const auto previous=ctx.values();
        lines.clear();
        http.parameters["url"]=url+"short";
        QVERIFY(!ap::executeDataModule(http,ctx,error,services));
        QCOMPARE(requests,3);
        QCOMPARE(lines,QStringList({"one"}));
        QCOMPARE(ctx.values(),previous);
        lines.clear();
        reject=true;
        http.parameters["url"]=url+"reject";
        QVERIFY(!ap::executeDataModule(http,ctx,error,services));
        QVERIFY(error.contains("stop here"));
        QCOMPARE(lines,QStringList({"one"}));
        QCOMPARE(requests,4);
        http.parameters["stopIfFail"]="false";
        QVERIFY(ap::executeDataModule(http,ctx,error,services));
        QVERIFY(!ctx.values().value("ok").toBool());
        QCOMPARE(requests,5);
        reject=false;
        lines.clear();
        http.parameters["url"]=url+"cancel";
        QVERIFY(!ap::executeDataModule(http,ctx,error,services));
        QVERIFY(error.contains(QStringLiteral("取消")));
        QCOMPARE(lines,QStringList({"one"}));
        QCOMPARE(requests,6);
        http.parameters["resultType"]="image";
        QVERIFY(!ap::validateDataModule(http).isEmpty());
    }

    void httpSseRunsSelectionParallelAndCancellation()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        connect(&server,&QTcpServer::newConnection,&server,[&]{
            auto* socket=server.nextPendingConnection();
            connect(socket,&QTcpSocket::readyRead,socket,[socket]{
                if(!socket->peek(8192).contains("\r\n\r\n"))return;
                socket->readAll();
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nConnection: close\r\n\r\n$= 2+3\n{data}\nlast");
                socket->disconnectFromHost();
            });
        });
        const auto http=module(ap::StepType::HttpRequest,{{"url",QString("http://127.0.0.1:%1/").arg(server.serverPort())},
            {"useSse","true"},{"sseHandler","receive"},{"timeoutMs","4000"}});
        ap::Step record{ap::StepType::LoadPage,"{data}"};
        ap::Step stop{ap::StepType::Return,"child"};
        ap::Action action;
        action.id=ap::newId();
        action.title="Stream";
        action.variables={{"data",ap::VariableType::Text,"parent",{}}};
        action.steps={http};
        action.subprograms={{"receive",{record,stop,record},{{"data",ap::VariableType::Text,{},{},true}}}};
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QStringList received;
        bool cancelOnLine=false;
        runner.setPageLoader([&](const QString& line,QString&){
            received.append(line);
            if(cancelOnLine)QTimer::singleShot(20,&runner,&ap::ActionRunner::cancel);
            return true;
        });
        const QStringList expected={"$= 2+3","{data}","last"};
        QVERIFY2(runner.startSelection(action,{http},{},{},0),qPrintable(ap::validateAction(action)));
        QVERIFY(done.wait(5000));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        QCOMPARE(received,expected);
        QCOMPARE(runner.variables().value("data").toString(),QString("parent"));
        QVERIFY(runner.returnValue().isEmpty());
        auto group=module(ap::StepType::Group,{{"executionMode","parallel"}});
        group.children={http,ap::Step{ap::StepType::Wait,"25"}};
        action.steps={group};
        action.subprograms[0].variables[0].type=ap::VariableType::Object;
        received.clear();
        done.clear();
        QVERIFY(runner.start(action,0));
        QVERIFY(done.wait(5000));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        QCOMPARE(received,expected);
        action.subprograms[0].steps={record,ap::Step{ap::StepType::Wait,"2500"},record};
        group.parameters["executionMode"]="waitAny";
        group.children[1].value="350";
        action.steps={group};
        done.clear();
        received.clear();
        QElapsedTimer elapsed;
        elapsed.start();
        QVERIFY(runner.start(action,0));
        QVERIFY(done.wait(5000));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        QVERIFY2(elapsed.elapsed()<1800,qPrintable(QString::number(elapsed.elapsed())));
        QVERIFY(received.size()<=1);
        action.steps={http};
        cancelOnLine=true;
        received.clear();
        done.clear();
        QVERIFY(runner.start(action,0));
        QVERIFY(done.wait(3000));
        QVERIFY(!done[0][0].toBool());
        QCOMPARE(received,QStringList({"$= 2+3"}));
        cancelOnLine=false;
        action.steps[0].parameters["timeoutMs"]="250";
        received.clear();
        done.clear();
        QVERIFY(runner.start(action,0));
        QVERIFY(done.wait(3000));
        QVERIFY(!done[0][0].toBool());
        QVERIFY2(done[0][1].toString().contains(QStringLiteral("超时")),qPrintable(done[0][1].toString()));
        QCOMPARE(received,QStringList({"$= 2+3"}));
        action.steps={http};
        stop.parameters["markError"]="true";
        action.subprograms[0].steps={stop};
        done.clear();
        QVERIFY(runner.start(action,0));
        QVERIFY(done.wait(3000));
        QVERIFY(!done[0][0].toBool());
        QVERIFY(done[0][1].toString().contains("child"));
    }
    void httpResponseTypesReturnImagesAndStreamTemporaryFiles()
    {
        QImage source(23,17,QImage::Format_ARGB32);
        source.fill(QColor(39,107,176,129));
        QBuffer png;
        QVERIFY(png.open(QIODevice::WriteOnly));
        QVERIFY(source.save(&png,"PNG"));
        QByteArray binary(1024*1024+13,Qt::Uninitialized);
        for(qsizetype i=0;i<binary.size();++i)binary[i]=char(i%256);
        int retries=0;
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost,0));
        connect(&server,&QTcpServer::newConnection,&server,[&]{
            while(auto* socket=server.nextPendingConnection()){
                connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
                connect(socket,&QTcpSocket::readyRead,socket,[&,socket,request=QByteArray()]() mutable {
                    request+=socket->readAll();
                    if(!request.contains("\r\n\r\n"))return;
                    const auto route=request.split(' ').value(1);
                    QByteArray status="200 OK";
                    QByteArray data=binary;
                    if(route=="/image")data=png.data();
                    if(route=="/invalid")data="not an image";
                    if(route=="/empty")data.clear();
                    if(route=="/missing"){status="404 Not Found";data="oops";}
                    if(route=="/retry" && ++retries==1){status="503 Busy";data="discard";}
                    const auto length=data.size()+(route=="/short"?15:0);
                    socket->write("HTTP/1.1 "+status+"\r\nConnection: close\r\nContent-Length: "
                                  +QByteArray::number(length)+"\r\n\r\n");
                    socket->write(data);
                    socket->disconnectFromHost();
                });
            }
        });
        const auto base=QStringLiteral("http://127.0.0.1:%1/").arg(server.serverPort());
        const auto tempFiles=[]{
            return QDir::temp().entryList({"ActionPanel-http-*.tmp"},QDir::Files,QDir::Name);
        };
        const auto previousFiles=tempFiles();
        const int before=ap::autoCleanTempPathCount();
        ap::ExecutionContext ctx;
        QString error;
        QVERIFY(ctx.initialize({{"img",ap::VariableType::Object,{},{}},{"path",ap::VariableType::Text,"old",{}},
            {"width",ap::VariableType::Integer,"0",{}},{"code",ap::VariableType::Integer,"0",{}},
            {"ok",ap::VariableType::Boolean,"false",{}}},error));
        auto step=module(ap::StepType::HttpRequest,{{"url",base+"image"},{"resultType","image"},
            {"bodyOut","path"},{"imageOutput","img"},{"jsonResult","unused"},{"statusCode","code"},
            {"timeoutMs","4000"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(step,ctx,error),qPrintable(error));
        QCOMPARE(ctx.values().value("img").value<QImage>().pixelColor(2,1),source.pixelColor(2,1));
        QCOMPARE(ctx.values().value("path").toString(),QString("old"));
        QVERIFY2(ap::executeDataModule(module(ap::StepType::GetImageInfo,{{"sourceType","var"},
            {"bmpVar","img"},{"width","width"}}),ctx,error),qPrintable(error));
        QCOMPARE(ctx.values().value("width").toInt(),23);
        const auto imageValues=ctx.values();
        step.parameters["imageOutput"]="path";
        QVERIFY(!ap::executeDataModule(step,ctx,error));
        QCOMPARE(ctx.values(),imageValues);
        step.parameters["imageOutput"]="img";
        step.parameters["url"]=base+"invalid";
        QVERIFY(!ap::executeDataModule(step,ctx,error));
        QVERIFY(error.contains(QStringLiteral("图片")));
        QCOMPARE(ctx.values(),imageValues);
        step.parameters["stopIfFail"]="false";
        QVERIFY(ap::executeDataModule(step,ctx,error));
        QVERIFY(!ctx.values().value("ok").toBool());
        QCOMPARE(ctx.values().value("img"),imageValues.value("img"));
        step.parameters["resultType"]="file";
        step.parameters["url"]=base+"missing";
        QVERIFY(ap::executeDataModule(step,ctx,error));
        QCOMPARE(ctx.values().value("code").toInt(),404);
        QCOMPARE(ctx.values().value("path").toString(),QString("old"));
        step.parameters["stopIfFail"]="true";
        step.parameters["url"]=base+"short";
        QVERIFY(!ap::executeDataModule(step,ctx,error));
        step.parameters["url"]=base+"binary";
        step.parameters["bodyOut"]="missingOutput";
        QVERIFY(!ap::executeDataModule(step,ctx,error));
        step.parameters["bodyOut"]="path";
        step.parameters["finalUrl"]="path";
        const auto beforeConflict=ctx.values();
        QVERIFY(!ap::executeDataModule(step,ctx,error));
        QCOMPARE(ctx.values(),beforeConflict);
        step.parameters.remove("finalUrl");
        step.parameters["bodyOut"]="";
        QVERIFY2(ap::executeDataModule(step,ctx,error),qPrintable(error));
        step.parameters["bodyOut"]="path";
        step.parameters["showProgress"]="true";
        bool cancelled=false;
        ap::ModuleServices services;
        services.cancelled=[&]{return cancelled;};
        services.networkProgress=[&](const QString&,qint64 bytes,qint64){if(bytes>0)cancelled=true;};
        QVERIFY(!ap::executeDataModule(step,ctx,error,services));
        QVERIFY(cancelled && error.contains(QStringLiteral("取消")));
        QCOMPARE(tempFiles(),previousFiles);
        QCOMPARE(ap::autoCleanTempPathCount(),before);
        step.parameters["retries"]="1";
        step.parameters["url"]=base+"retry";
        QVERIFY2(ap::executeDataModule(step,ctx,error),qPrintable(error));
        QCOMPARE(retries,2);
        const auto filePath=ctx.values().value("path").toString();
        QFile file(filePath);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(),binary);
        file.close();
        QCOMPARE(ctx.values().value("img"),imageValues.value("img"));
        QCOMPARE(tempFiles().size(),previousFiles.size()+1);
        step.parameters["url"]=base+"empty";
        QVERIFY2(ap::executeDataModule(step,ctx,error),qPrintable(error));
        const auto empty=ctx.values().value("path").toString();
        QVERIFY(empty!=filePath && QFileInfo::exists(empty));
        QCOMPARE(QFileInfo(empty).size(),0);
        QCOMPARE(ap::autoCleanTempPathCount(),before+2);
        QVERIFY(ap::cleanupAutoTempPaths()>=2);
        QCOMPARE(tempFiles(),previousFiles);
        step.parameters["resultType"]="invalid";
        QVERIFY(!ap::validateDataModule(step).isEmpty());
    }

    void httpRequestModuleSupportsMethodsQueryHeadersCookiesJsonRetryAndCancel()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost,0));
        int flakyHits=0;
        QObject::connect(&server,&QTcpServer::newConnection,&server,[&]{
            while(auto* client=server.nextPendingConnection()){
                auto buf=std::make_shared<QByteArray>();
                QObject::connect(client,&QTcpSocket::readyRead,client,[client,buf,&flakyHits]{
                    buf->append(client->readAll());
                    const qsizetype hdrEnd=buf->indexOf("\r\n\r\n");
                    if(hdrEnd<0)return;
                    const QString headerPart=QString::fromLatin1(buf->left(hdrEnd));
                    const auto lines=headerPart.split("\r\n");
                    int contentLen=0;QMap<QString,QString> hdrs;
                    for(int i=1;i<lines.size();++i){
                        const auto c=lines[i].indexOf(':');
                        if(c>0){
                            const auto k=lines[i].left(c).trimmed().toLower();
                            const auto v=lines[i].mid(c+1).trimmed();
                            hdrs.insert(k,v);
                            if(k=="content-length")contentLen=v.toInt();
                        }
                    }
                    if(buf->size()<hdrEnd+4+contentLen)return;
                    const QByteArray body=buf->mid(hdrEnd+4,contentLen);
                    const auto reqLine=lines.value(0).split(' ');
                    const QString method=reqLine.value(0);
                    const QString target=reqLine.value(1);

                    QByteArray resp;
                    if(target.startsWith("/echo")){
                        const QJsonObject obj{{"method",method},{"target",target},{"xTest",hdrs.value("x-test")},{"cookie",hdrs.value("cookie")}};
                        const QByteArray payload=QJsonDocument(obj).toJson(QJsonDocument::Compact);
                        resp="HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nSet-Cookie: sid=abc123; Path=/\r\nContent-Length: "
                            +QByteArray::number(payload.size())+"\r\nConnection: close\r\n\r\n"+payload;
                    }else if(target=="/json"){
                        const QJsonObject obj{{"method",method},{"ctype",hdrs.value("content-type")},{"echo",QString::fromUtf8(body)}};
                        const QByteArray payload=QJsonDocument(obj).toJson(QJsonDocument::Compact);
                        resp="HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "
                            +QByteArray::number(payload.size())+"\r\nConnection: close\r\n\r\n"+payload;
                    }else if(target=="/flaky"){
                        ++flakyHits;
                        if(flakyHits==1){
                            const QByteArray payload="busy";
                            resp="HTTP/1.1 503 Service Unavailable\r\nContent-Length: "+QByteArray::number(payload.size())+"\r\nConnection: close\r\n\r\n"+payload;
                        }else{
                            const QByteArray payload="{\"ok\":true,\"attempt\":2}";
                            resp="HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "+QByteArray::number(payload.size())+"\r\nConnection: close\r\n\r\n"+payload;
                        }
                    }else{
                        const QByteArray payload="not found";
                        resp="HTTP/1.1 404 Not Found\r\nContent-Length: "+QByteArray::number(payload.size())+"\r\nConnection: close\r\n\r\n"+payload;
                    }
                    client->write(resp);
                    client->disconnectFromHost();
                });
                QObject::connect(client,&QTcpSocket::disconnected,client,&QObject::deleteLater);
            }
        });

        const QString base=QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"code",ap::VariableType::Integer,"0",{}},{"body",ap::VariableType::Text,{},{}},
            {"json",ap::VariableType::Dictionary,{},{}},{"hdrs",ap::VariableType::Dictionary,{},{}},
            {"cookies",ap::VariableType::List,{},{}},{"finalUrl",ap::VariableType::Text,{},{}},
            {"ms",ap::VariableType::Integer,"0",{}},{"ok",ap::VariableType::Boolean,"false",{}}},error));

        // 1. GET with queryParams, headers, cookies
        QVERIFY2(ap::executeDataModule(module(ap::StepType::HttpRequest,{
            {"method","GET"},{"url",base+"/echo"},{"queryParams","lang=zh\npage=2"},
            {"headers","X-Test: hello-world"},{"cookies","token=xyz"},
            {"statusCode","code"},{"bodyOut","body"},{"jsonResult","json"},{"responseHeaders","hdrs"},
            {"responseCookies","cookies"},{"finalUrl","finalUrl"},{"elapsedMs","ms"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("code").toInt(),200);
        QVERIFY(context.values().value("ok").toBool());
        const auto jsonMap=context.values().value("json").toMap();
        QCOMPARE(jsonMap.value("method").toString(),QStringLiteral("GET"));
        QVERIFY(jsonMap.value("target").toString().contains("lang=zh"));
        QVERIFY(jsonMap.value("target").toString().contains("page=2"));
        QCOMPARE(jsonMap.value("xTest").toString(),QStringLiteral("hello-world"));
        QCOMPARE(jsonMap.value("cookie").toString(),QStringLiteral("token=xyz"));
        QVERIFY(!context.values().value("cookies").toList().isEmpty());
        QVERIFY(context.values().value("cookies").toList().first().toString().contains("sid=abc123"));

        // 2. POST JSON
        QVERIFY2(ap::executeDataModule(module(ap::StepType::HttpRequest,{
            {"method","POST"},{"url",base+"/json"},{"contentType","json"},{"body","{\"k\":\"v\"}"},
            {"statusCode","code"},{"jsonResult","json"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("code").toInt(),200);
        QCOMPARE(context.values().value("json").toMap().value("echo").toString(),QStringLiteral("{\"k\":\"v\"}"));
        QVERIFY(context.values().value("json").toMap().value("ctype").toString().contains("application/json"));

        QStringList progressLabels;
        ap::ModuleServices httpProgress;
        httpProgress.networkProgress=[&](const QString& label,qint64 transferred,qint64 total){
            if(transferred>0 && total>=transferred)progressLabels.append(label);
        };
        QVERIFY2(ap::executeDataModule(module(ap::StepType::HttpRequest,{
            {"method","POST"},{"url",base+"/json"},{"contentType","json"},{"body","{\"progress\":true}"},{"showProgress","true"}}),context,error,httpProgress),qPrintable(error));
        QVERIFY(progressLabels.contains(QStringLiteral("HTTP 发送")));
        QVERIFY(progressLabels.contains(QStringLiteral("HTTP 接收")));

        progressLabels.clear();
        QVERIFY2(ap::executeDataModule(module(ap::StepType::HttpRequest,{{"url",base+"/echo"}}),
            context,error,httpProgress),qPrintable(error));
        QVERIFY(progressLabels.isEmpty());

        // 3. 503 -> retry -> 200
        int attempts=0;
        httpProgress.networkProgress=[&](const QString& phase,qint64 bytes,qint64 total){
            if(phase==QStringLiteral("HTTP 请求") && bytes==0 && total<0)++attempts;
        };
        QVERIFY2(ap::executeDataModule(module(ap::StepType::HttpRequest,{
            {"method","GET"},{"url",base+"/flaky"},{"retries","2"},{"showProgress","true"},
            {"statusCode","code"},{"jsonResult","json"},{"isSuccess","ok"}}),context,error,httpProgress),qPrintable(error));
        QCOMPARE(flakyHits,2);
        QCOMPARE(attempts,2);
        QCOMPARE(context.values().value("code").toInt(),200);
        QCOMPARE(context.values().value("json").toMap().value("attempt").toInt(),2);

        // 4. 404 with stopIfFail=false and stopIfFail=true
        QVERIFY2(ap::executeDataModule(module(ap::StepType::HttpRequest,{
            {"method","GET"},{"url",base+"/missing"},{"stopIfFail","false"},
            {"statusCode","code"},{"bodyOut","body"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("code").toInt(),404);
        QVERIFY(!context.values().value("ok").toBool());
        QCOMPARE(context.values().value("body").toString(),QStringLiteral("not found"));

        QVERIFY(!ap::executeDataModule(module(ap::StepType::HttpRequest,{
            {"method","GET"},{"url",base+"/missing"},{"stopIfFail","true"}}),context,error));
        QVERIFY(!error.isEmpty());

        // 5. Cancellation
        ap::ModuleServices cancelled;cancelled.cancelled=[]{return true;};
        QVERIFY(!ap::executeDataModule(module(ap::StepType::HttpRequest,{{"method","GET"},{"url",base+"/echo"}}),context,error,cancelled));
    }
    void fileTransferModuleDownloadsResumesVerifiesSha256AndUploads()
    {
        QByteArray filePayload(4096,Qt::Uninitialized);
        for(int i=0;i<filePayload.size();++i)filePayload[i]=static_cast<char>((i*31+7)&0xFF);
        const QString expectedSha=QString::fromLatin1(QCryptographicHash::hash(filePayload,QCryptographicHash::Sha256).toHex());

        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost,0));
        int downloadHits=0;
        bool sawRange=false;
        QByteArray lastUploadBody;
        QString lastUploadMethod;
        QString lastUploadContentType;

        QObject::connect(&server,&QTcpServer::newConnection,&server,[&]{
            while(auto* client=server.nextPendingConnection()){
                auto buf=std::make_shared<QByteArray>();
                QObject::connect(client,&QTcpSocket::readyRead,client,[client,buf,&filePayload,&downloadHits,&sawRange,&lastUploadBody,&lastUploadMethod,&lastUploadContentType]{
                    buf->append(client->readAll());
                    const qsizetype hdrEnd=buf->indexOf("\r\n\r\n");
                    if(hdrEnd<0)return;
                    const QString headerPart=QString::fromLatin1(buf->left(hdrEnd));
                    const auto lines=headerPart.split("\r\n");
                    int contentLen=0;QMap<QString,QString> hdrs;
                    for(int i=1;i<lines.size();++i){
                        const auto c=lines[i].indexOf(':');
                        if(c>0){
                            const auto k=lines[i].left(c).trimmed().toLower();
                            const auto v=lines[i].mid(c+1).trimmed();
                            hdrs.insert(k,v);
                            if(k=="content-length")contentLen=v.toInt();
                        }
                    }
                    if(buf->size()<hdrEnd+4+contentLen)return;
                    const QByteArray body=buf->mid(hdrEnd+4,contentLen);
                    const auto reqLine=lines.value(0).split(' ');
                    const QString method=reqLine.value(0);
                    const QString target=reqLine.value(1);

                    QByteArray resp;
                    if(target=="/file.bin"){
                        ++downloadHits;
                        const QString range=hdrs.value("range");
                        if(range.startsWith("bytes=")){
                            sawRange=true;
                            const qsizetype dash=range.indexOf('-',6);
                            const int offset=range.mid(6,dash-6).toInt();
                            const QByteArray slice=filePayload.mid(offset);
                            resp="HTTP/1.1 206 Partial Content\r\nContent-Range: bytes "+QByteArray::number(offset)+"-"
                                +QByteArray::number(filePayload.size()-1)+"/"+QByteArray::number(filePayload.size())
                                +"\r\nContent-Length: "+QByteArray::number(slice.size())+"\r\nConnection: close\r\n\r\n"+slice;
                        }else{
                            resp="HTTP/1.1 200 OK\r\nContent-Length: "+QByteArray::number(filePayload.size())+"\r\nConnection: close\r\n\r\n"+filePayload;
                        }
                    }else{
                        lastUploadMethod=method;
                        lastUploadContentType=hdrs.value("content-type");
                        lastUploadBody=body;
                        const QByteArray ack="uploaded:"+QByteArray::number(body.size());
                        resp="HTTP/1.1 200 OK\r\nContent-Length: "+QByteArray::number(ack.size())+"\r\nConnection: close\r\n\r\n"+ack;
                    }
                    client->write(resp);
                    client->disconnectFromHost();
                });
                QObject::connect(client,&QTcpSocket::disconnected,client,&QObject::deleteLater);
            }
        });

        QTemporaryDir temp;QVERIFY(temp.isValid());
        const QString base=QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
        ap::ExecutionContext context;QString error;
        QStringList progressLabels;
        QVector<QPair<qint64,qint64>> progressValues;
        ap::ModuleServices transferProgress;
        transferProgress.networkProgress=[&](const QString& label,qint64 transferred,qint64 total){
            progressLabels.append(label);progressValues.append({transferred,total});
        };
        QVERIFY(context.initialize({{"res",ap::VariableType::Text,{},{}},{"code",ap::VariableType::Integer,"0",{}},
            {"bytes",ap::VariableType::Integer,"0",{}},{"sha",ap::VariableType::Text,{},{}},
            {"ok",ap::VariableType::Boolean,"false",{}}},error));

        const auto hasProgress=[&](const QString& phase,qint64 bytes){
            for(qsizetype i=0;i<progressLabels.size();++i)
                if(progressLabels[i]==phase && progressValues[i]==qMakePair(bytes,bytes))return true;
            return false;
        };
        const auto clearProgress=[&]{progressLabels.clear();progressValues.clear();};
        // 1. Full download + SHA256 verify
        const QString fullPath=temp.filePath("full.bin");
        QVERIFY2(ap::executeDataModule(module(ap::StepType::FileTransfer,{
            {"operation","download"},{"url",base+"/file.bin"},{"filePath",fullPath},
            {"expectedSha256",expectedSha},{"result","res"},{"statusCode","code"},
            {"bytesTransferred","bytes"},{"sha256","sha"},{"isSuccess","ok"},{"showProgress","true"}}),context,error,transferProgress),qPrintable(error));
        QCOMPARE(context.values().value("code").toInt(),200);
        QCOMPARE(context.values().value("bytes").toLongLong(),4096LL);
        QCOMPARE(context.values().value("sha").toString(),expectedSha);
        QVERIFY(QFileInfo::exists(fullPath));
        QVERIFY(hasProgress(QStringLiteral("文件下载"),filePayload.size()));
        clearProgress();

        // 2. Skip existing file without network hit
        const int hitsBeforeSkip=downloadHits;
        QVERIFY2(ap::executeDataModule(module(ap::StepType::FileTransfer,{
            {"operation","download"},{"url",base+"/file.bin"},{"filePath",fullPath},
            {"overwrite","skip"},{"statusCode","code"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(downloadHits,hitsBeforeSkip);
        QCOMPARE(context.values().value("code").toInt(),0);
        QVERIFY(context.values().value("ok").toBool());

        // 3. Fail on existing file with stopIfFail=false
        QVERIFY2(ap::executeDataModule(module(ap::StepType::FileTransfer,{
            {"operation","download"},{"url",base+"/file.bin"},{"filePath",fullPath},
            {"overwrite","fail"},{"stopIfFail","false"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(!context.values().value("ok").toBool());

        // 4. SHA256 mismatch rejects and removes temp part
        const QString badPath=temp.filePath("bad.bin");
        QVERIFY(!ap::executeDataModule(module(ap::StepType::FileTransfer,{
            {"operation","download"},{"url",base+"/file.bin"},{"filePath",badPath},
            {"expectedSha256","0000000000000000000000000000000000000000000000000000000000000000"}}),context,error));
        QVERIFY(!QFileInfo::exists(badPath));
        QVERIFY(!QFileInfo::exists(badPath+".part"));

        // 5. Range resume from .part
        const QString resumePath=temp.filePath("resumed.bin");
        {QFile part(resumePath+".part");QVERIFY(part.open(QIODevice::WriteOnly));part.write(filePayload.left(1000));}
        QVERIFY2(ap::executeDataModule(module(ap::StepType::FileTransfer,{
            {"operation","download"},{"url",base+"/file.bin"},{"filePath",resumePath},
            {"overwrite","resume"},{"expectedSha256",expectedSha},{"statusCode","code"},
            {"bytesTransferred","bytes"},{"sha256","sha"},{"isSuccess","ok"},{"showProgress","true"}}),
            context,error,transferProgress),qPrintable(error));
        QVERIFY(hasProgress(QStringLiteral("文件下载"),filePayload.size()));
        clearProgress();
        QVERIFY(sawRange);
        QCOMPARE(context.values().value("code").toInt(),206);
        QCOMPARE(context.values().value("bytes").toLongLong(),4096LL);
        QCOMPARE(context.values().value("sha").toString(),expectedSha);

        // 6. Upload raw (PUT)
        QVERIFY2(ap::executeDataModule(module(ap::StepType::FileTransfer,{
            {"operation","uploadRaw"},{"uploadMethod","PUT"},{"url",base+"/upload-raw"},{"filePath",fullPath},
            {"result","res"},{"statusCode","code"},{"bytesTransferred","bytes"},{"isSuccess","ok"},{"showProgress","true"}}),context,error,transferProgress),qPrintable(error));
        QCOMPARE(lastUploadMethod,QStringLiteral("PUT"));
        QCOMPARE(lastUploadBody,filePayload);
        QCOMPARE(context.values().value("res").toString(),QStringLiteral("uploaded:4096"));
        QVERIFY(hasProgress(QStringLiteral("文件上传"),filePayload.size()));
        QVERIFY(hasProgress(QStringLiteral("上传响应"),QByteArray("uploaded:4096").size()));
        clearProgress();

        // 7. Upload multipart (POST)
        QVERIFY2(ap::executeDataModule(module(ap::StepType::FileTransfer,{
            {"operation","uploadMultipart"},{"uploadMethod","POST"},{"url",base+"/upload-mp"},{"filePath",fullPath},
            {"fieldName","doc"},{"extraFields","tag=v1"},
            {"result","res"},{"statusCode","code"},{"isSuccess","ok"},{"showProgress","true"}}),context,error,transferProgress),qPrintable(error));
        QCOMPARE(lastUploadMethod,QStringLiteral("POST"));
        QVERIFY(lastUploadContentType.contains("multipart/form-data"));
        QVERIFY(lastUploadBody.contains("name=\"tag\""));
        QVERIFY(lastUploadBody.contains("v1"));
        QVERIFY(lastUploadBody.contains("name=\"doc\""));
        QVERIFY(lastUploadBody.contains("filename=\"full.bin\""));
        QVERIFY(lastUploadBody.contains(filePayload.left(64)));
        QVERIFY(hasProgress(QStringLiteral("文件上传"),lastUploadBody.size()));

        const auto before=context.values();
        bool cancelUpload=false;
        transferProgress.cancelled=[&]{return cancelUpload;};
        transferProgress.networkProgress=[&](const QString& phase,qint64 sent,qint64){
            if(phase==QStringLiteral("文件上传") && sent>0)cancelUpload=true;
        };
        QVERIFY(!ap::executeDataModule(module(ap::StepType::FileTransfer,{
            {"operation","uploadRaw"},{"url",base+"/upload-raw"},{"filePath",fullPath},
            {"showProgress","true"},{"stopIfFail","false"},{"isSuccess","ok"},{"result","res"}}),
            context,error,transferProgress));
        QVERIFY(cancelUpload && error.contains(QStringLiteral("取消")));
        QCOMPARE(context.values(),before);
    }

    void networkProgressHandlesStreamingCancellationAndRangeFallback()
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
                    if(request.startsWith("GET /bad ")){
                        socket->write("HTTP/1.1 206 Partial Content\r\nContent-Range: bytes 0-3/4\r\nContent-Length: 4\r\nConnection: close\r\n\r\ntest");
                    }else if(request.startsWith("GET /error ")){
                        socket->write("HTTP/1.1 404 Not Found\r\nContent-Length: 4\r\nConnection: close\r\n\r\noops");
                    }else if(request.startsWith("GET /short ")){
                        socket->write("HTTP/1.1 200 OK\r\nContent-Length: 16\r\nConnection: close\r\n\r\nhalf");
                    }else if(request.startsWith("GET /stream ")){
                        socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\n\r\nabcd");
                        QTimer::singleShot(160,socket,[socket]{socket->write("efgh");});
                        QTimer::singleShot(550,socket,[socket]{socket->disconnectFromHost();});
                        return;
                    }else{
                        socket->write("HTTP/1.1 200 OK\r\nContent-Length: 4\r\nConnection: close\r\n\r\ntest");
                    }
                    socket->disconnectFromHost();
                });
            }
        });
        ap::ExecutionContext ctx;
        QString error;
        QVERIFY(ctx.initialize({{"enabled",ap::VariableType::Boolean,"true",{}},
                                {"ok",ap::VariableType::Boolean,"false",{}}},error));
        const auto base=QStringLiteral("http://127.0.0.1:%1/").arg(server.serverPort());
        const auto dest=dir.filePath("target.bin");
        const auto part=dest+".part";
        const auto read=[](const QString& path){QFile f(path);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();};
        {QFile f(dest);QVERIFY(f.open(QIODevice::WriteOnly));f.write("original");}
        {QFile f(part);QVERIFY(f.open(QIODevice::WriteOnly));f.write("prefix");}
        ap::ModuleServices services;
        bool cancel=false, unknown=false;
        services.cancelled=[&]{return cancel;};
        QVector<QPair<qint64,qint64>> updates;
        services.networkProgress=[&](const QString&,qint64 bytes,qint64 total){
            updates.append({bytes,total});
            if(bytes>0 && total<0){unknown=true;cancel=true;}
        };
        const auto get=[&](const QString& route,const QString& mode){
            return ap::executeDataModule(module(ap::StepType::FileTransfer,{
                {"url",base+route},{"filePath",dest},{"showProgress","{enabled}"},{"isSuccess","ok"},
                {"overwrite",mode},{"timeoutMs","1800"}}),ctx,error,services);
        };
        for(const auto& route:{QString("bad"),QString("error")}){
            QVERIFY(!get(route,"resume"));
            QCOMPARE(read(part),QByteArray("prefix"));
            QCOMPARE(read(dest),QByteArray("original"));
        }
        updates.clear();
        QVERIFY2(get("full","resume"),qPrintable(error));
        QCOMPARE(read(dest),QByteArray("test"));
        QVERIFY(updates.contains(qMakePair(4LL,4LL)));
        for(const auto& sample:updates)QVERIFY(sample.first<=4);
        QVERIFY(!get("short","overwrite"));
        QCOMPARE(read(dest),QByteArray("test"));
        for(const auto& mode:{QString("overwrite"),QString("resume")}){
            cancel=unknown=false;
            QVERIFY(!get("stream",mode));
            QVERIFY(unknown);
            QVERIFY(error.contains(QStringLiteral("取消")));
            QCOMPARE(read(dest),QByteArray("test"));
            QCOMPARE(QFileInfo::exists(part),mode=="resume");
            if(mode=="resume")QVERIFY(read(part).startsWith("abcd"));
        }
        cancel=false;
        services.networkProgress=[&](const QString&,qint64 bytes,qint64 total){
            if(bytes==4 && total==4)cancel=true;
        };
        {QFile f(dest);QVERIFY(f.open(QIODevice::WriteOnly));f.write("preserve");}
        QVERIFY(!get("full","overwrite"));
        QVERIFY(cancel);
        QCOMPARE(read(dest),QByteArray("preserve"));
        QVERIFY(!QFileInfo::exists(part));
    }
    void webSocketClipboardRequiresCodePermissionAndFreshConnection()
    {
        using Mode = ap::WebSocketService::ClipboardMode;
        QString error, text;
        int count = 0;
        ap::WebSocketService service([&](const QString& value,const QImage&,bool paste,QString& failed) {
            ++count;
            text = value;
            if (paste) failed = QStringLiteral("无可用目标");
            return !paste;
        });
        QVERIFY(!service.start(0,false,"  ",error,{},{},Mode::Copy));
        QVERIFY(!service.port());
        QVERIFY(service.start(0,false,"demo",error));
        const auto port = service.port();
        const QUrl url(QString("ws://127.0.0.1:%1/ws").arg(port));
        QWebSocket peer;
        QSignalSpy messages(&peer,&QWebSocket::textMessageReceived);
        const auto last = [&] { return QJsonDocument::fromJson(messages.last()[0].toByteArray()).object(); };
        const auto copy = QStringLiteral(R"({"messageType":2,"operation":"copy","serial":91,"data":"你好\n😄"})");
        const auto paste = QStringLiteral(R"({"MessageType":2,"Operation":"paste","Serial":92,"Data":"文本"})");
        const auto connectPeer = [&] {
            peer.open(url);
            QTRY_VERIFY(peer.isValid());
            peer.sendTextMessage(QStringLiteral(R"({"messageType":5,"data":"demo"})"));
            QTRY_COMPARE(service.clientCount(),1);
            QTRY_COMPARE(messages.size(),1);
            QVERIFY(last()["isSuccess"].toBool());
            messages.clear();
        };
        connectPeer();
        peer.sendTextMessage(copy);
        QTRY_COMPARE(messages.size(),1);
        QCOMPARE(last()["IsSuccess"],QJsonValue(false));
        QCOMPARE(last()["ReplyTo"].toInt(),91);
        QCOMPARE(count,0);
        QVERIFY(service.start(port,false,"demo",error,{},{},Mode::Copy));
        QTRY_COMPARE(peer.state(),QAbstractSocket::UnconnectedState);
        messages.clear();
        peer.open(url);
        QTRY_VERIFY(peer.isValid());
        peer.sendTextMessage(copy);
        QTRY_COMPARE(peer.state(),QAbstractSocket::UnconnectedState);
        QCOMPARE(count,0);
        messages.clear();
        connectPeer();
        peer.sendTextMessage(copy);
        QTRY_COMPARE(messages.size(),1);
        QCOMPARE(last()["MessageType"].toInt(),4);
        QCOMPARE(last()["ReplyTo"].toInt(),91);
        QVERIFY(last()["IsSuccess"].toBool());
        QVERIFY(last()["Data"].toString().isEmpty());
        QCOMPARE(text,QStringLiteral("你好\n😄"));
        peer.sendTextMessage(paste);
        QTRY_COMPARE(messages.size(),2);
        QCOMPARE(last()["IsSuccess"],QJsonValue(false));
        QCOMPARE(last()["ReplyTo"].toInt(),92);
        peer.sendTextMessage(QStringLiteral(R"({"messageType":2,"operation":"pasteimage"})"));
        QTRY_COMPARE(messages.size(),3);
        QCOMPARE(last()["IsSuccess"],QJsonValue(false));
        QCOMPARE(count,1);
        peer.sendTextMessage(QStringLiteral(R"({"messageType":2,"data":"默认复制"})"));
        QTRY_COMPARE(messages.size(),4);
        QCOMPARE(text,QStringLiteral("默认复制"));
        QCOMPARE(last()["ReplyTo"].toInt(),0);
        QCOMPARE(count,2);
        QVERIFY(service.start(port,false,"demo",error,{},{},Mode::CopyAndPaste));
        QTRY_COMPARE(peer.state(),QAbstractSocket::UnconnectedState);
        messages.clear();
        connectPeer();
        peer.sendTextMessage(paste);
        QTRY_COMPARE(messages.size(),1);
        QCOMPARE(last()["IsSuccess"],QJsonValue(false));
        QCOMPARE(last()["Message"].toString(),QStringLiteral("无可用目标"));
        QCOMPARE(text,QStringLiteral("文本"));
        QCOMPARE(count,3);
    }

    void webSocketClipboardAcceptsImagesAndTextWithSeparateFileTransfers()
    {
        using Mode = ap::WebSocketService::ClipboardMode;
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        QImage actual;
        QString text,error;
        int writes = 0;
        ap::WebSocketService service([&](const QString& value,const QImage& image,bool paste,QString&) {
            ++writes;
            actual = image;
            text = value;
            return paste;
        });
        QVERIFY(service.start(0,false,"demo",error,{},folder.path(),Mode::CopyAndPaste));
        const QUrl url(QString("ws://127.0.0.1:%1/ws").arg(service.port()));
        QWebSocket peer,other;
        QSignalSpy messages(&peer,&QWebSocket::textMessageReceived);
        QSignalSpy otherMessages(&other,&QWebSocket::textMessageReceived);
        QSignalSpy saved(&service,&ap::WebSocketService::fileReceived);
        peer.open(url);
        other.open(url);
        QTRY_VERIFY(peer.isValid() && other.isValid());
        const auto auth = QStringLiteral(R"({"messageType":5,"data":"demo"})");
        peer.sendTextMessage(auth);
        other.sendTextMessage(auth);
        QTRY_COMPARE(messages.size(),1);
        QTRY_COMPARE(otherMessages.size(),1);
        const auto last = [&] { return QJsonDocument::fromJson(messages.last()[0].toByteArray()).object(); };
        QImage source(50,30,QImage::Format_ARGB32);
        source.fill(QColor(12,34,56,180));
        QByteArray png;
        QBuffer buffer(&png);
        QVERIFY(buffer.open(QIODevice::WriteOnly));
        QVERIFY(source.save(&buffer,"PNG"));
        buffer.close();
        const auto image = QStringLiteral(R"({"messageType":2,"operation":"pasteimage","serial":21})");
        peer.sendTextMessage(image);
        other.sendTextMessage(QStringLiteral(R"({"messageType":2,"operation":"sendfile","serial":22,"data":"test.bin"})"));
        other.sendBinaryMessage("not an image");
        peer.sendBinaryMessage(png);
        QTRY_COMPARE(messages.size(),2);
        QTRY_COMPARE(otherMessages.size(),2);
        QTRY_COMPARE(saved.size(),1);
        QCOMPARE(last()["ReplyTo"].toInt(),21);
        QVERIFY(last()["IsSuccess"].toBool());
        QCOMPARE(actual.size(),source.size());
        QCOMPARE(actual.pixelColor(0,0),source.pixelColor(0,0));
        QFile file(saved.first()[0].toString());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(),QByteArray("not an image"));
        const auto request = [&](const QString& op, const QJsonValue& value, bool success, bool extra=false) {
            QJsonObject obj{{"messageType",2},{"operation",op},{"serial",23}};
            obj.insert(extra ? "extData" : "data",value);
            messages.clear();
            peer.sendTextMessage(QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact)));
            QTRY_COMPARE(messages.size(),1);
            QCOMPARE(last()["ReplyTo"].toInt(),23);
            QCOMPARE(last()["IsSuccess"],QJsonValue(success));
            QVERIFY(!last()["Message"].toString().isEmpty());
        };
        request("pasteimage",QString::fromLatin1(png.toBase64()),true,true);
        request("pasteimage","data:image/png;base64,"+QString::fromLatin1(png.toBase64()),true);
        QByteArray jpeg;
        QBuffer jpegOutput(&jpeg);
        QVERIFY(jpegOutput.open(QIODevice::WriteOnly));
        QVERIFY(source.save(&jpegOutput,"JPEG"));
        request("pasteimage",QString::fromLatin1(jpeg.toBase64()),true);
        QCOMPARE(actual.size(),source.size());
        QImage wide(8193,1,QImage::Format_RGB32);
        wide.fill(Qt::red);
        QByteArray oversized;
        QBuffer wideOutput(&oversized);
        QVERIFY(wideOutput.open(QIODevice::WriteOnly));
        QVERIFY(wide.save(&wideOutput,"PNG"));
        request("pasteimage",QString::fromLatin1(oversized.toBase64()),false);
        request("pasteimage","QQ==",false);
        request("pasteimage","%%%%",false);
        request("pasteimage",QJsonObject(),false);
        request("paste",QString(1024*1024+1,'a'),false);
        request("paste",QStringLiteral("a\0b"),false);
        request("paste",123,false);
        request("paste",QString(),false);
        QCOMPARE(writes,4);
        const auto large = QString(20000,QChar(0x4e2d));
        request("paste",large,true);
        QCOMPARE(text,large);
        QVERIFY(actual.isNull());
        QCOMPARE(writes,5);
        messages.clear();
        peer.sendTextMessage(image);
        peer.sendBinaryMessage("bad");
        QTRY_COMPARE(messages.size(),1);
        QCOMPARE(last()["IsSuccess"],QJsonValue(false));
        QCOMPARE(writes,5);
        QCOMPARE(saved.size(),1);
    }

    void webSocketClipboardWritesToQtClipboard()
    {
        const bool isolated = QGuiApplication::platformName() == "offscreen";
        auto* clipboard = QApplication::clipboard();
        if (isolated) clipboard->setText("before");
        ap::WebSocketService service;
        QString error;
        QVERIFY(service.start(0,false,"demo",error,{},{},ap::WebSocketService::ClipboardMode::Copy));
        QWebSocket peer;
        QSignalSpy messages(&peer,&QWebSocket::textMessageReceived);
        peer.open(QUrl(QString("ws://127.0.0.1:%1/ws").arg(service.port())));
        QTRY_VERIFY(peer.isValid());
        peer.sendTextMessage(QStringLiteral(R"({"messageType":5,"data":"demo"})"));
        QTRY_COMPARE(messages.size(),1);
        const auto sequence = GetClipboardSequenceNumber();
        peer.sendTextMessage(isolated
            ? QStringLiteral(R"({"messageType":2,"operation":"copy","serial":99,"data":"本地剪贴板"})")
            : QStringLiteral(R"({"messageType":2,"operation":"paste","serial":99,"data":"权限不足"})"));
        QTRY_COMPARE(messages.size(),2);
        const auto reply = QJsonDocument::fromJson(messages.last()[0].toByteArray()).object();
        QCOMPARE(reply["ReplyTo"].toInt(),99);
        QCOMPARE(reply["IsSuccess"],QJsonValue(isolated));
        if (isolated) {
            QCOMPARE(clipboard->text(),QStringLiteral("本地剪贴板"));
            clipboard->clear();
        } else {
            QCOMPARE(GetClipboardSequenceNumber(),sequence);
        }
    }

    void webSocketUploadSeparatesPeersAndKeepsBothFiles()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        ap::WebSocketService service;
        QString error;
        const auto folder=dir.filePath("接收 文件");
        QVERIFY2(service.start(0,false,"demo",error,{},folder),qPrintable(error));
        const QUrl url(QString("ws://127.0.0.1:%1/ws").arg(service.port()));
        QWebSocket a,b;
        QSignalSpy first(&a,&QWebSocket::textMessageReceived);
        QSignalSpy second(&b,&QWebSocket::textMessageReceived);
        QSignalSpy saved(&service,&ap::WebSocketService::fileReceived);
        a.open(url);
        b.open(url);
        QTRY_VERIFY(a.isValid() && b.isValid());
        const auto auth=QStringLiteral(R"({"messageType":5,"serial":1,"data":"demo"})");
        a.sendTextMessage(auth);
        b.sendTextMessage(auth);
        QTRY_COMPARE(first.size(),1);
        QTRY_COMPARE(second.size(),1);
        a.sendTextMessage(QStringLiteral(R"({"messageType":2,"operation":"sendfile","serial":41,"data":"文件 A.bin"})"));
        b.sendTextMessage(QStringLiteral(R"({"MessageType":2,"Operation":"sendfile","Serial":42,"Data":"文件 A.bin"})"));
        const QByteArray data(150000,'x');
        b.sendBinaryMessage(QByteArray::fromHex("00ff0092"));
        a.sendBinaryMessage(data);
        QTRY_COMPARE(saved.size(),2);
        QTRY_COMPARE(first.size(),2);
        QTRY_COMPARE(second.size(),2);
        const auto readReply=[](const QSignalSpy& messages) {
            return QJsonDocument::fromJson(messages.last()[0].toByteArray()).object();
        };
        const auto left=readReply(first),right=readReply(second);
        QCOMPARE(left["MessageType"].toInt(),4);
        QCOMPARE(left["ReplyTo"].toInt(),41);
        QCOMPARE(right["ReplyTo"].toInt(),42);
        QVERIFY(left["IsSuccess"].toBool() && right["IsSuccess"].toBool());
        QCOMPARE(left["Message"].toString(),QString("ok"));
        QFile one(left["Data"].toString()),two(right["Data"].toString());
        QVERIFY(one.fileName()!=two.fileName());
        QCOMPARE(QFileInfo(one).absolutePath(),folder);
        QCOMPARE(QFileInfo(two).absolutePath(),folder);
        QVERIFY(one.fileName().endsWith(QStringLiteral("_文件 A.bin")));
        QVERIFY(one.open(QIODevice::ReadOnly) && two.open(QIODevice::ReadOnly));
        QCOMPARE(one.readAll(),data);
        QCOMPARE(two.readAll(),QByteArray::fromHex("00ff0092"));
        a.sendTextMessage(R"({"messageType":2,"operation":"sendfile","data":"empty.txt"})");
        a.sendBinaryMessage({});
        QTRY_COMPARE(first.size(),3);
        const auto blank=readReply(first);
        QCOMPARE(blank["ReplyTo"].toInt(-1),0);
        QVERIFY(blank["IsSuccess"].toBool());
        const QFileInfo empty(blank["Data"].toString());
        QVERIFY(empty.exists() && empty.size()==0);
        QCOMPARE(QDir(folder).entryList(QDir::Files|QDir::Hidden).size(),3);
        QCOMPARE(saved.size(),3);
    }

    void webSocketUploadRejectsInvalidNamesAndIncompleteTransfers()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        ap::WebSocketService service;
        QString error;
        const auto folder=dir.filePath("receive");
        QVERIFY(service.start(0,false,{},error,{},folder));
        const auto port=service.port();
        const QUrl url(QString("ws://127.0.0.1:%1/ws").arg(port));
        QWebSocket client;
        QSignalSpy messages(&client,&QWebSocket::textMessageReceived);
        QSignalSpy saved(&service,&ap::WebSocketService::fileReceived);
        client.open(url);
        QTRY_COMPARE(messages.size(),1);
        int serial=0;
        const auto header=[&](const QString& name) {
            const QJsonObject request{{"messageType",2},{"operation","sendfile"},{"serial",++serial},{"data",name}};
            client.sendTextMessage(QString::fromUtf8(QJsonDocument(request).toJson(QJsonDocument::Compact)));
        };
        const auto last=[&] { return QJsonDocument::fromJson(messages.last()[0].toByteArray()).object(); };
        for (const auto& name:QStringList{"","..","../escape","C:\\bad","a/b","a:b","NUL.txt","A.","a?","COM1","LPT2.txt",QString(221,'x')}) {
            messages.clear();
            header(name);
            client.sendBinaryMessage("no");
            QTRY_COMPARE(messages.size(),1);
            QCOMPARE(last()["ReplyTo"].toInt(),serial);
            QCOMPARE(last()["IsSuccess"],QJsonValue(false));
            QVERIFY(!last()["Message"].toString().isEmpty());
        }
        QVERIFY(!QFileInfo::exists(folder));
        messages.clear();
        header("unfinished.bin");
        header("unexpected.bin");
        QTRY_COMPARE(messages.size(),1);
        QCOMPARE(last()["ReplyTo"].toInt(),serial-1);
        QCOMPARE(last()["IsSuccess"],QJsonValue(false));
        QTRY_COMPARE(client.state(),QAbstractSocket::UnconnectedState);
        QVERIFY(!QFileInfo::exists(folder));
        messages.clear();
        client.open(url);
        QTRY_COMPARE(messages.size(),1);
        header("lost.txt");
        client.close();
        QTRY_COMPARE(service.clientCount(),0);
        QVERIFY(!QFileInfo::exists(folder));
        QVERIFY(service.start(port,false,{},error));
        messages.clear();
        client.open(url);
        QTRY_COMPARE(messages.size(),1);
        header("disabled.txt");
        client.sendBinaryMessage("disabled");
        QTRY_COMPARE(messages.size(),2);
        QCOMPARE(last()["IsSuccess"],QJsonValue(false));
        QVERIFY(!QFileInfo::exists(folder));
        client.close();
        QTRY_COMPARE(client.state(),QAbstractSocket::UnconnectedState);
        QFile occupied(folder);
        QVERIFY(occupied.open(QIODevice::WriteOnly));
        occupied.write("preserved");
        occupied.close();
        QVERIFY(service.start(port,false,{},error,{},folder));
        messages.clear();
        client.open(url);
        QTRY_COMPARE(messages.size(),1);
        header("test");
        client.sendBinaryMessage("no");
        QTRY_COMPARE(messages.size(),2);
        QCOMPARE(last()["IsSuccess"],QJsonValue(false));
        QVERIFY(occupied.open(QIODevice::ReadOnly));
        QCOMPARE(occupied.readAll(),QByteArray("preserved"));
        QCOMPARE(saved.size(),0);
    }

    void webSocketUploadRequiresAuthenticationAndResetsOnReconfigure()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        ap::WebSocketService service;
        QString error;
        const auto folder=dir.filePath("inbox");
        QVERIFY(service.start(0,false,"demo",error,{},folder));
        const auto port=service.port();
        const QUrl url(QString("ws://127.0.0.1:%1/ws").arg(port));
        const QString upload=R"({"messageType":2,"operation":"sendfile","serial":7,"data":"a.txt"})";
        QWebSocket client;
        QSignalSpy messages(&client,&QWebSocket::textMessageReceived);
        client.open(url);
        QTRY_VERIFY(client.isValid());
        client.sendTextMessage(upload);
        client.sendBinaryMessage("denied");
        QTRY_COMPARE(client.state(),QAbstractSocket::UnconnectedState);
        QCOMPARE(service.clientCount(),0);
        QVERIFY(!QFileInfo::exists(folder));
        messages.clear();
        client.open(url);
        QTRY_VERIFY(client.isValid());
        client.sendTextMessage(R"({"messageType":5,"data":"demo"})");
        QTRY_COMPARE(messages.size(),1);
        client.sendTextMessage(upload);
        QSignalSpy pong(&client,&QWebSocket::pong);
        client.ping("sync");
        QTRY_COMPARE(pong.size(),1);
        QVERIFY(service.start(port,false,"demo",error,{},dir.filePath("new")));
        QTRY_COMPARE(client.state(),QAbstractSocket::UnconnectedState);
        QCOMPARE(service.clientCount(),0);
        QVERIFY(!QFileInfo::exists(folder));
        QVERIFY(!QFileInfo::exists(dir.filePath("new")));
    }

    void webSocketSecureServiceVerifiesCertificateAndBroadcasts()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = dir.filePath("本地身份.dpapi");
        QString error;
        ap::WebSocketService service;
        QVERIFY2(service.start(0,false,"demo",error,path),qPrintable(error));
        QVERIFY(service.secure());
        const auto pem = service.publicCertificate();
        QVERIFY(pem.startsWith("-----BEGIN CERTIFICATE-----"));
        QVERIFY(!pem.contains("PRIVATE KEY"));
        const QSslCertificate cert(pem);
        QVERIFY(!cert.isNull());
        QVERIFY(cert.subjectAlternativeNames().values(QSsl::IpAddressEntry).contains("127.0.0.1"));
        QVERIFY(cert.subjectAlternativeNames().values(QSsl::DnsEntry).contains("localhost"));
        qInfo() << "WSS backend" << QSslSocket::activeBackend() << QSslSocket::sslLibraryVersionString();
        const auto port = service.port();
        const auto url = QUrl(QString("wss://127.0.0.1:%1/ws").arg(port));
        QWebSocket client("https://example.test");
        auto tls = QSslConfiguration::defaultConfiguration();
        tls.setCaCertificates({cert});
        tls.setPeerVerifyMode(QSslSocket::VerifyPeer);
        client.setSslConfiguration(tls);
        // Schannel reports self-signed leaves even when included in the in-memory CA list.
        // Trust this exact generated certificate only. Other certificate errors remain fatal.
        const QSslError pinned(QSslError::SelfSignedCertificate,cert);
        client.ignoreSslErrors({pinned});
        QSignalSpy messages(&client,&QWebSocket::textMessageReceived);
        QList<QSslError> unexpected;
        connect(&client,&QWebSocket::sslErrors,&client,[&](const QList<QSslError>& errors) {
            for (const auto& error : errors)
                if (error != pinned) unexpected.append(error);
        });
        QSignalSpy connected(&client,&QWebSocket::connected);
        client.open(url);
        QTRY_VERIFY_WITH_TIMEOUT(connected.size() || !unexpected.isEmpty() || client.state()==QAbstractSocket::UnconnectedState,4000);
        QVERIFY2(client.isValid(),qPrintable(client.errorString()));
        QVERIFY(unexpected.isEmpty());
        QCOMPARE(client.sslConfiguration().peerCertificate(),cert);
        QCOMPARE(service.clientCount(),0);
        client.sendTextMessage(R"({"messageType":5,"serial":32,"data":"demo"})");
        QTRY_COMPARE(messages.size(),1);
        const auto reply = QJsonDocument::fromJson(messages[0][0].toByteArray()).object();
        QCOMPARE(reply.value("replyTo").toInt(),32);
        QVERIFY(reply.value("isSuccess").toBool());
        QVERIFY(service.broadcast(ap::WebSocketService::Format::Text,"加密消息",error));
        QTRY_COMPARE(messages.size(),2);
        QCOMPARE(messages.last()[0].toString(),QStringLiteral("加密消息"));
        QVERIFY(service.start(port,false,"demo",error,path));
        QCOMPARE(service.clientCount(),1);
        QVERIFY(service.start(port,false,"demo",error));
        QTRY_COMPARE(client.state(),QAbstractSocket::UnconnectedState);
        QVERIFY(!service.secure());
        QVERIFY(service.publicCertificate().isEmpty());
        QVERIFY2(service.start(port,false,"demo",error,path),qPrintable(error));
        QCOMPARE(service.publicCertificate(),pem);
        QWebSocket untrusted;
        QSignalSpy sslErrors(&untrusted,&QWebSocket::sslErrors);
        untrusted.open(url);
        QTRY_VERIFY_WITH_TIMEOUT(sslErrors.size()>0,4000);
        QTRY_COMPARE(untrusted.state(),QAbstractSocket::UnconnectedState);
        QCOMPARE(service.clientCount(),0);
    }

    void webSocketSecureServiceFailsClosedOnInvalidIdentity()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path=dir.filePath("tls.dpapi");
        QFile file(path);
        QVERIFY(file.open(QFile::WriteOnly));
        file.write("corrupt");
        file.close();
        QString error;
        ap::WebSocketService service;
        QVERIFY(service.start(0,false,{},error));
        const auto port=service.port();
        QVERIFY(!service.start(port,false,{},error,path));
        QVERIFY(!error.isEmpty());
        QVERIFY(!service.secure());
        QCOMPARE(service.port(),0);
        QVERIFY(file.open(QFile::ReadOnly));
        QCOMPARE(file.readAll(),QByteArray("corrupt"));
        file.close();
        QVERIFY(file.remove());
        QVERIFY2(service.start(port,false,{},error,path),qPrintable(error));
        QVERIFY(file.open(QFile::ReadOnly));
        const auto sealed=file.readAll();
        QVERIFY(!sealed.isEmpty());
        QVERIFY(!sealed.contains("PRIVATE KEY") && !sealed.contains("certificate"));
        file.close();
        QWebSocket plain;
        QSignalSpy connected(&plain,&QWebSocket::connected);
        plain.open(QUrl(QString("ws://127.0.0.1:%1/ws").arg(port)));
        QTRY_COMPARE_WITH_TIMEOUT(plain.state(),QAbstractSocket::UnconnectedState,4500);
        QCOMPARE(connected.size(),0);
        QCOMPARE(service.clientCount(),0);
        service.stop();
        QVERIFY(!service.start(port,false,{},error,dir.filePath("missing/file.dpapi")));
        QCOMPARE(service.port(),0);
    }

    void webSocketServiceAuthenticatesAndIsolatesClients()
    {
        using Format = ap::WebSocketService::Format;
        ap::WebSocketService service;
        QString error;
        QVERIFY(!service.start(0,true,{},error));
        QVERIFY(service.start(0,false,"测试",error));
        const auto port = service.port();
        const auto url = QUrl(QString("ws://127.0.0.1:%1/ws").arg(port));
        QWebSocket authorized, pending, rejected, wrongPath;
        QSignalSpy first(&authorized,&QWebSocket::textMessageReceived);
        QSignalSpy second(&pending,&QWebSocket::textMessageReceived);
        QSignalSpy failed(&rejected,&QWebSocket::textMessageReceived);
        QSignalSpy closed(&wrongPath,&QWebSocket::disconnected);
        wrongPath.open(url.resolved(QUrl("/bad")));
        authorized.open(url);
        pending.open(url);
        rejected.open(url);
        QTRY_COMPARE(closed.size(),1);
        QTRY_VERIFY(authorized.isValid() && pending.isValid() && rejected.isValid());
        QVERIFY(!service.broadcast(Format::Text,"hidden",error));
        rejected.sendTextMessage(R"({"messageType":5,"serial":7,"data":"wrong"})");
        QTRY_COMPARE(failed.size(),1);
        const auto reply = [](const QSignalSpy& spy){
            return QJsonDocument::fromJson(spy.first().first().toString().toUtf8()).object();
        };
        QCOMPARE(reply(failed).value("messageType").toInt(),6);
        QCOMPARE(reply(failed).value("replyTo").toInt(),7);
        QCOMPARE(reply(failed).value("isSuccess"),QJsonValue(false));
        QTRY_COMPARE(rejected.state(),QAbstractSocket::UnconnectedState);
        const auto auth = QStringLiteral(R"({"messageType":5,"serial":23,"data":"测试"})");
        authorized.sendTextMessage(auth);
        QTRY_COMPARE(first.size(),1);
        QCOMPARE(reply(first).value("isSuccess"),QJsonValue(true));
        QCOMPARE(reply(first).value("replyTo").toInt(),23);
        QCOMPARE(service.clientCount(),1);
        QVERIFY(service.start(port,false,"测试",error));
        QVERIFY(service.broadcast(Format::Text,"first",error));
        QTRY_COMPARE(first.size(),2);
        pending.sendTextMessage(auth);
        QTRY_COMPARE(service.clientCount(),2);
        QVERIFY(service.broadcast(Format::Text,"both",error));
        QTRY_COMPARE(second.size(),2);
        QTRY_COMPARE(first.size(),3);
        QCOMPARE(reply(second).value("replyTo").toInt(),23);
        QCOMPARE(second.last()[0].toString(),QString("both"));
        QCOMPARE(first.last()[0].toString(),QString("both"));
        QVERIFY(service.start(port,false,"new",error));
        QTRY_COMPARE(pending.state(),QAbstractSocket::UnconnectedState);
        QTRY_COMPARE(authorized.state(),QAbstractSocket::UnconnectedState);
        QCOMPARE(service.clientCount(),0);
        QVERIFY(!service.broadcast(Format::Text,"none",error));
        service.stop();
        QCOMPARE(service.port(),0);
        QTcpServer occupied;
        QVERIFY(occupied.listen(QHostAddress::LocalHost));
        QVERIFY(!service.start(occupied.serverPort(),false,{},error));
        QCOMPARE(service.port(),0);
    }

    void webSocketServiceBroadcastsFilesAndRunsActions()
    {
        ap::WebSocketService service;
        QString error;
        QVERIFY(service.start(0,false,{},error));
        const auto url = QUrl(QString("ws://127.0.0.1:%1/ws").arg(service.port()));
        QWebSocket browser("https://example.test");
        QSignalSpy denied(&browser,&QWebSocket::disconnected);
        browser.open(url);
        QTRY_COMPARE(denied.size(),1);
        QList<QVariant> frames;
        QWebSocket client;
        connect(&client,&QWebSocket::textMessageReceived,&client,[&](const QString& text){frames.append(text);});
        connect(&client,&QWebSocket::binaryMessageReceived,&client,[&](const QByteArray& bytes){frames.append(bytes);});
        client.open(url);
        QTRY_COMPARE(frames.size(),1);
        const auto json = [&](int index){return QJsonDocument::fromJson(frames.at(index).toString().toUtf8()).object();};
        QCOMPARE(json(0).value("replyTo").toInt(-1),0);
        QCOMPARE(json(0).value("isSuccess"),QJsonValue(true));
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = dir.filePath("中文 数据.bin");
        QFile file(path);
        const QByteArray data = QByteArray::fromHex("0001ff8000");
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(data),data.size());
        file.close();
        ap::ActionRunner runner;
        runner.setWebSocketService(&service);
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        ap::Action action;
        action.id=ap::newId();
        action.title="Broadcast";
        action.variables={{"ok",ap::VariableType::Boolean,"false",{}}};
        const auto send = [](const QString& op,const QString& msg){
            return module(ap::StepType::WebSocketClient,{{"operation",op},{"message",msg}});
        };
        auto group=module(ap::StepType::Group,{{"executionMode","parallel"}});
        group.children={send("broadcast",R"({"data":"hello"})"),send("broadcast","hello")};
        auto base64=send("broadcastBase64",path);
        base64.parameters["isSuccess"]="ok";
        action.steps={send("broadcastFile",path),base64,group};
        const auto run = [&] {
            done.clear();
            return runner.start(action,0) && done.wait(3500) && done.first()[0].toBool();
        };
        QVERIFY2(run(),qPrintable(done.isEmpty()?QString("no result"):done.first()[1].toString()));
        QVERIFY(runner.variables().value("ok").toBool());
        QTRY_COMPARE(frames.size(),6);
        QCOMPARE(json(1).value("messageType").toInt(),2);
        QCOMPARE(json(1).value("operation").toString(),QString("sendfile"));
        QCOMPARE(json(1).value("data").toString(),QStringLiteral("中文 数据.bin"));
        QVERIFY(!json(1).contains("extData"));
        QCOMPARE(frames[2].toByteArray(),data);
        QCOMPARE(json(3).value("extData").toString().toLatin1(),data.toBase64());
        QCOMPARE(json(3).value("serial").toInteger(),json(1).value("serial").toInteger()+1);
        QVERIFY(frames.mid(4).contains(QString("hello")));
        QVERIFY(frames.mid(4).contains(QString(R"({"data":"hello"})")));
        QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));
        file.close();
        action.steps={send("broadcastFile",path),base64};
        QVERIFY(run());
        QTRY_COMPARE(frames.size(),9);
        QCOMPARE(frames[7].metaType().id(),int(QMetaType::QByteArray));
        QVERIFY(frames[7].toByteArray().isEmpty());
        QCOMPARE(json(8).value("extData"),QJsonValue(""));
        QVERIFY(file.remove());
        action.steps={base64};
        QVERIFY(!run());
        action.steps[0].parameters["stopIfFail"]="false";
        QVERIFY(run());
        QVERIFY(!runner.variables().value("ok").toBool());
        QCOMPARE(frames.size(),9);
        service.stop();
        QTRY_COMPARE(client.state(),QAbstractSocket::UnconnectedState);
        QVERIFY(run());
        QVERIFY(!runner.variables().value("ok").toBool());
    }

    void webSocketPersistentActionsRouteTextAndResponsesById()
    {
        QWebSocketServer server("test",QWebSocketServer::NonSecureMode);
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QList<QPointer<QWebSocket>> peers;
        QStringList messages,handled;
        connect(&server,&QWebSocketServer::newConnection,&server,[&]{
            auto* peer=server.nextPendingConnection();
            peer->setParent(&server);
            peers.append(peer);
            connect(peer,&QWebSocket::textMessageReceived,&server,[&](const QString& text){messages.append(text);});
        });
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QSignalSpy errors(&runner,&ap::ActionRunner::webSocketHandlerFailed);
        runner.setPageLoader([&](const QString& value,QString&){handled.append(value);return true;});
        ap::Action action;
        action.id=ap::newId();
        action.title="Connect";
        action.variables={{"active",ap::VariableType::Boolean,"false",{}},{"ok",ap::VariableType::Boolean,"false",{}}};
        auto open=module(ap::StepType::WebSocketClient,{{"operation","connect"},{"connectionId","room"},
            {"url",server.serverUrl().toString()},{"message","ready"},{"messageHandler","reply"},
            {"origin","https://example.test"},{"cookies","lang:zh"},{"headers","X-Client: test"},
            {"timeoutMs","2000"},{"connected","active"},{"isSuccess","ok"}});
        ap::Step reply{ap::StepType::Assign,"$$ack:{Data}"};
        reply.output="Response";
        action.subprograms={{"reply",{{ap::StepType::Wait,"30"},{ap::StepType::LoadPage,"{Data}"},reply},
            {{"Data",ap::VariableType::Text,{},{},true},{"Response",ap::VariableType::Text,{},{},false,true}}}};
        action.steps={open};
        const auto run=[&](const ap::Action& input){
            done.clear();
            return runner.start(input,0) && done.wait(3500) && done[0][0].toBool();
        };
        const auto info=[&](){return done.isEmpty()?QString("no result"):done[0][1].toString();};
        QVERIFY2(run(action),qPrintable(info()));
        QVERIFY(runner.variables().value("active").toBool());
        QTRY_COMPARE(messages,QStringList({"ready"}));
        QCOMPARE(peers.size(),1);
        QCOMPARE(peers[0]->origin(),QString("https://example.test"));
        QCOMPARE(peers[0]->request().rawHeader("X-Client"),QByteArray("test"));
        QCOMPARE(peers[0]->request().rawHeader("Cookie"),QByteArray("lang=zh"));
        // Reconnecting to the same ID must retire the previous client without a server-close event.
        QSignalSpy closed(&runner,&ap::ActionRunner::webSocketServerClosed);
        action.steps[0].parameters["notifyClosed"]="true";
        action.steps[0].parameters.remove("message");
        QVERIFY2(run(action),qPrintable(info()));
        QTRY_COMPARE(peers.size(),2);
        QTRY_COMPARE(peers[0]->state(),QAbstractSocket::UnconnectedState);
        peers.removeFirst();
        QVERIFY(closed.isEmpty());
        ap::Action other=action;
        other.id=ap::newId();
        other.title="Use connection";
        other.subprograms.clear();
        auto byId=module(ap::StepType::WebSocketClient,{{"operation","status"},{"connectionId","room"},
            {"connected","active"},{"isSuccess","ok"}});
        other.steps={byId};
        QVERIFY2(run(other),qPrintable(info()));
        QVERIFY(runner.variables().value("active").toBool());
        peers[0]->sendBinaryMessage("skip");
        peers[0]->sendTextMessage("$= 2+3");
        peers[0]->sendTextMessage("中文");
        QTRY_COMPARE(messages,QStringList({"ready","ack:$= 2+3","ack:中文"}));
        QCOMPARE(handled,QStringList({"$= 2+3","中文"}));
        QVERIFY(errors.isEmpty());
        other.steps[0].parameters["operation"]="send";
        other.steps[0].parameters["message"]="next";
        QVERIFY2(run(other),qPrintable(info()));
        QTRY_COMPARE(messages.last(),QString("next"));
        other.steps[0].parameters["connectionId"]="missing";
        other.steps[0].parameters["stopIfFail"]="false";
        QVERIFY2(run(other),qPrintable(info()));
        QVERIFY(!runner.variables().value("ok").toBool());
        other.steps={byId};
        other.steps[0].parameters["operation"]="close";
        QVERIFY(run(other));
        QVERIFY(!runner.variables().value("active").toBool());
        QTRY_COMPARE(peers[0]->state(),QAbstractSocket::UnconnectedState);
        QVERIFY(closed.isEmpty());
        other.steps={byId};
        QVERIFY(run(other));
        QVERIFY(!runner.variables().value("active").toBool());
        QVERIFY(runner.variables().value("ok").toBool());
        action.subprograms[0].steps={{ap::StepType::LoadPage,"{Data}"}};
        action.steps[0].parameters.remove("message");
        QVERIFY2(run(action),qPrintable(info()));
        QTRY_COMPARE(peers.size(),2);
        peers[1]->sendTextMessage("silent");
        QTRY_COMPARE(handled.last(),QString("silent"));
        QCOMPARE(messages.size(),4);
        peers[1]->close();
        QTRY_COMPARE(closed.size(),1);
        QCOMPARE(closed.first().first().toString(),action.id);
        QVERIFY(run(other));
        QVERIFY(!runner.variables().value("active").toBool());
        ap::Step fail{ap::StepType::Return,"handler failed"};
        fail.parameters["markError"]="true";
        action.subprograms[0].steps={fail};
        QVERIFY(run(action));
        QTRY_COMPARE(peers.size(),3);
        peers[2]->sendTextMessage("fail");
        QTRY_COMPARE(errors.size(),1);
        QCOMPARE(errors[0][0].toString(),QString("room"));
        QVERIFY(errors[0][1].toString().contains("handler failed"));
        QCOMPARE(closed.size(),1);
        QVERIFY(run(other));
        QVERIFY(!runner.variables().value("active").toBool());
    }

    void webSocketParallelBranchesKeepIndependentConnectionsAndCancelLosers()
    {
        QWebSocketServer server("parallel",QWebSocketServer::NonSecureMode);
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QMap<QString,QWebSocket*> peers;
        QStringList sent;
        connect(&server,&QWebSocketServer::newConnection,&server,[&]{
            auto* peer=server.nextPendingConnection();
            peer->setParent(&server);
            const auto path=peer->requestUrl().path();
            peers.insert(path,peer);
            connect(peer,&QWebSocket::textMessageReceived,&server,[&,path](const QString& text){sent.append(path+text);});
        });
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QSignalSpy closed(&runner,&ap::ActionRunner::webSocketServerClosed);
        ap::Action action;
        action.id=ap::newId();
        action.title="Parallel sockets";
        action.variables={{"a",ap::VariableType::Boolean,"false",{}},{"b",ap::VariableType::Boolean,"false",{}}};
        auto step=[&](const QString& name,const QString& op){
            auto url=server.serverUrl();
            url.setPath("/"+name);
            return module(ap::StepType::WebSocketClient,{{"operation",op},{"url",url.toString()},
                {"connectionId","room-"+name},{"connected",name},{"timeoutMs","3000"}});
        };
        auto group=module(ap::StepType::Group,{{"executionMode","parallel"}});
        const auto run=[&]{
            action.steps={group};
            done.clear();
            return runner.start(action,0) && done.wait(4500) && done[0][0].toBool();
        };
        const auto info=[&](){return done.isEmpty()?QString("no result"):done[0][1].toString();};
        group.children={step("a","connect"),step("b","connect")};
        QVERIFY2(run(),qPrintable(info()));
        QTRY_COMPARE(peers.size(),2);
        QVERIFY(runner.variables()["a"].toBool() && runner.variables()["b"].toBool());
        group.children={step("a","send"),step("b","send")};
        group.children[0].parameters["message"]="1";
        group.children[1].parameters["message"]="2";
        QVERIFY2(run(),qPrintable(info()));
        QTRY_COMPARE(sent.size(),2);
        sent.sort();
        QCOMPARE(sent,QStringList({"/a1","/b2"}));
        group.children={step("a","close"),step("b","status")};
        QVERIFY2(run(),qPrintable(info()));
        QVERIFY(!runner.variables()["a"].toBool() && runner.variables()["b"].toBool());
        peers["/b"]->close();
        QTest::qWait(80);
        QVERIFY(closed.isEmpty());
        QTcpServer silent;
        QVERIFY(silent.listen(QHostAddress::LocalHost));
        auto slow=step("a","connect");
        slow.parameters["url"]=QString("ws://127.0.0.1:%1").arg(silent.serverPort());
        group.children={slow,ap::Step{ap::StepType::Wait,"160"}};
        group.parameters["executionMode"]="waitAny";
        QElapsedTimer timer;
        timer.start();
        QVERIFY2(run(),qPrintable(info()));
        QVERIFY(timer.elapsed()<1700);
        QVERIFY(silent.hasPendingConnections());
        QScopedPointer<QTcpSocket> pending(silent.nextPendingConnection());
        QTRY_COMPARE(pending->state(),QAbstractSocket::UnconnectedState);
        group.parameters["executionMode"]="parallel";
        group.children={slow};
        QTimer::singleShot(100,&runner,&ap::ActionRunner::cancel);
        QVERIFY(!run());
        QVERIFY(!runner.busy());
        group.children={step("a","status")};
        QVERIFY(run());
        QVERIFY(!runner.variables()["a"].toBool());
    }

    void webSocketServerChallengesUseQtAuthenticationAndHideRequestFields()
    {
        for(const auto& scheme:QStringList({"Basic","Digest"})){
            QTcpServer server;
            QVERIFY(server.listen(QHostAddress::LocalHost));
            int challenges=0,authenticated=0;
            bool premature=false;
            connect(&server,&QTcpServer::newConnection,&server,[&]{
                auto* client=server.nextPendingConnection();
                connect(client,&QTcpSocket::readyRead,client,[&,client]{
                    if(!client->peek(8192).contains("\r\n\r\n"))return;
                    const auto request=client->readAll();
                    QByteArray authorization,key;
                    for(const auto& line:request.split('\n')){
                        if(line.toLower().startsWith("authorization:"))authorization=line.mid(14).trimmed();
                        if(line.toLower().startsWith("sec-websocket-key:"))key=line.mid(18).trimmed();
                    }
                    if(authorization.isEmpty()){
                        ++challenges;
                        const QByteArray challenge=scheme=="Basic"?QByteArray("Basic realm=\"local\""):
                            QByteArray("Digest realm=\"local\", nonce=\"test-nonce\", qop=\"auth\", algorithm=MD5");
                        client->write("HTTP/1.1 401 Unauthorized\r\nWWW-Authenticate: "+challenge+
                                      "\r\nContent-Length: 0\r\nConnection: keep-alive\r\n\r\n");
                        return;
                    }
                    premature=challenges==0;
                    const bool valid=scheme=="Basic"
                        ?authorization=="Basic "+QByteArray("local-user:demo-value").toBase64()
                        :authorization.startsWith("Digest ") && authorization.contains("username=\"local-user\"")
                         && authorization.contains("response=") && authorization.contains("test-nonce");
                    if(!valid){client->disconnectFromHost();return;}
                    ++authenticated;
                    const auto accept=QCryptographicHash::hash(key+"258EAFA5-E914-47DA-95CA-C5AB0DC85B11",
                                                              QCryptographicHash::Sha1).toBase64();
                    client->write("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: "+accept+"\r\n\r\n");
                });
            });
            ap::WebSocketPool pool;
            ap::ModuleServices services;
            services.webSockets=&pool;
            ap::ExecutionContext context;
            QString error;
            QVERIFY(context.initialize({},error));
            auto request=module(ap::StepType::WebSocketClient,{{"operation","connect"},{"connectionId","test"},
                {"url",QString("ws://127.0.0.1:%1").arg(server.serverPort())},{"timeoutMs","2400"},
                {"credentials","local-user\r\ndemo-value"},{"cookies","lang:example-cookie"},{"headers","X-Example: private-field"}});
            ap::DebugLog log;
            log.beginRun({},true);
            log.beginStep(request,context,"1","main",0);
            const auto html=log.html();
            QVERIFY(!html.contains("demo-value") && !html.contains("example-cookie") && !html.contains("private-field"));
            QVERIFY2(ap::executeDataModule(request,context,error,services),qPrintable(scheme+" "+error));
            QVERIFY(pool.connected("test"));
            QCOMPARE(challenges,1);
            QCOMPARE(authenticated,1);
            QVERIFY(!premature);
            request.parameters["credentials"]="one line";
            QVERIFY(!ap::validateDataModule(request).isEmpty());
            request.parameters["credentials"]="local-user\ndemo-value";
            request.parameters["headers"]="Authorization: conflict";
            QVERIFY(!ap::executeDataModule(request,context,error,services));
            QVERIFY(pool.connected("test"));
            pool.close("test");
        }
    }

    void webSocketPersistentHandshakeCancelTimeoutAndValidation()
    {
        QTcpServer silent;
        QVERIFY(silent.listen(QHostAddress::LocalHost));
        ap::WebSocketPool pool;
        ap::ModuleServices services;
        services.webSockets=&pool;
        ap::ExecutionContext context;
        QString error;
        QVERIFY(context.initialize({},error));
        auto request=module(ap::StepType::WebSocketClient,{{"operation","connect"},{"connectionId","test"},
            {"url",QString("ws://127.0.0.1:%1").arg(silent.serverPort())},{"timeoutMs","180"}});
        QVERIFY(!ap::executeDataModule(request,context,error,services));
        QVERIFY2(error.contains(QStringLiteral("超时")),qPrintable(error));
        QVERIFY(!pool.connected("test"));
        bool cancelled=false;
        services.cancelled=[&]{return cancelled;};
        QTimer::singleShot(30,&pool,[&]{cancelled=true;});
        request.parameters["timeoutMs"]="2000";
        request.parameters["stopIfFail"]="false";
        QVERIFY(!ap::executeDataModule(request,context,error,services));
        QVERIFY2(error.contains(QStringLiteral("取消")),qPrintable(error));
        QVERIFY(!pool.connected("test"));
        request.parameters.remove("connectionId");
        QVERIFY(!ap::validateDataModule(request).isEmpty());
        request.parameters["connectionId"]="test";
        request.parameters.remove("url");
        QVERIFY(!ap::validateDataModule(request).isEmpty());
        request.parameters["operation"]="status";
        QVERIFY(ap::validateDataModule(request).isEmpty());
    }
    void webSocketClientModulePerformsRfc6455HandshakePingPongAndMessaging()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost,0));
        bool sawCustomHeader=false;
        bool sawPong=false;
        QString serverReceivedText;

        const auto makeServerFrame=[](quint8 opcode,const QByteArray& payload){
            QByteArray f;
            f.append(static_cast<char>(0x80|(opcode&0x0F)));
            f.append(static_cast<char>(payload.size()&0x7F));
            f.append(payload);
            return f;
        };

        QObject::connect(&server,&QTcpServer::newConnection,&server,[&]{
            while(auto* client=server.nextPendingConnection()){
                auto buf=std::make_shared<QByteArray>();
                auto upgraded=std::make_shared<bool>(false);
                auto responded=std::make_shared<bool>(false);
                QObject::connect(client,&QTcpSocket::readyRead,client,[client,buf,upgraded,responded,&sawCustomHeader,&sawPong,&serverReceivedText,&makeServerFrame]{
                    buf->append(client->readAll());
                    if(!*upgraded){
                        const qsizetype hdrEnd=buf->indexOf("\r\n\r\n");
                        if(hdrEnd<0)return;
                        const QString hdr=QString::fromLatin1(buf->left(hdrEnd));
                        buf->remove(0,hdrEnd+4);
                        QByteArray key;
                        for(const auto& line:hdr.split("\r\n")){
                            if(line.startsWith("Sec-WebSocket-Key:",Qt::CaseInsensitive))key=line.mid(18).trimmed().toLatin1();
                            if(line.startsWith("X-Client:",Qt::CaseInsensitive)&&line.contains("ap-test"))sawCustomHeader=true;
                        }
                        const QByteArray accept=QCryptographicHash::hash(key+"258EAFA5-E914-47DA-95CA-C5AB0DC85B11",QCryptographicHash::Sha1).toBase64();
                        client->write("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: "+accept+"\r\n\r\n");
                        *upgraded=true;
                    }
                    // Parse masked client frames
                    while(buf->size()>=6){
                        const uchar b0=static_cast<uchar>((*buf)[0]);
                        const uchar b1=static_cast<uchar>((*buf)[1]);
                        const quint8 opcode=b0&0x0F;
                        const bool masked=(b1&0x80)!=0;
                        const qsizetype len=b1&0x7F;
                        const qsizetype needed=2+(masked?4:0)+len;
                        if(buf->size()<needed)break;
                        QByteArray payload=buf->mid(2+(masked?4:0),len);
                        if(masked){
                            const char* m=buf->constData()+2;
                            for(qsizetype i=0;i<len;++i)payload[i]=static_cast<char>(payload[i]^m[i&3]);
                        }
                        buf->remove(0,needed);
                        if(opcode==0x1){
                            serverReceivedText=QString::fromUtf8(payload);
                            if(!*responded){
                                *responded=true;
                                client->write(makeServerFrame(0x9,"ping1"));
                                client->write(makeServerFrame(0x1,("echo:"+serverReceivedText).toUtf8()));
                                client->write(makeServerFrame(0x1,"second"));
                            }
                        }else if(opcode==0xA){
                            if(payload=="ping1")sawPong=true;
                        }else if(opcode==0x8){
                            client->disconnectFromHost();
                        }
                    }
                });
                QObject::connect(client,&QTcpSocket::disconnected,client,&QObject::deleteLater);
            }
        });

        const QString wsUrl=QStringLiteral("ws://127.0.0.1:%1/chat").arg(server.serverPort());
        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"res",ap::VariableType::Text,{},{}},{"msgs",ap::VariableType::List,{},{}},
            {"closeCode",ap::VariableType::Integer,"0",{}},{"ok",ap::VariableType::Boolean,"false",{}}},error));

        QVERIFY2(ap::executeDataModule(module(ap::StepType::WebSocketClient,{
            {"operation","sendAndReceive"},{"url",wsUrl},{"headers","X-Client: ap-test"},
            {"message","hello ws"},{"maxMessages","2"},{"timeoutMs","5000"},
            {"result","res"},{"messages","msgs"},{"closeCode","closeCode"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(sawCustomHeader);
        QCOMPARE(serverReceivedText,QStringLiteral("hello ws"));
        QVERIFY(context.values().value("ok").toBool());
        QCOMPARE(context.values().value("closeCode").toInt(),1000);
        const auto msgs=context.values().value("msgs").toList();
        QCOMPARE(msgs.size(),2);
        QCOMPARE(msgs[0].toString(),QStringLiteral("echo:hello ws"));
        QCOMPARE(msgs[1].toString(),QStringLiteral("second"));
        QCOMPARE(context.values().value("res").toString(),QStringLiteral("echo:hello ws\nsecond"));
        QTRY_VERIFY(sawPong);

        // Invalid URL with stopIfFail=false
        QVERIFY2(ap::executeDataModule(module(ap::StepType::WebSocketClient,{
            {"operation","sendOnly"},{"url","http://127.0.0.1"},{"stopIfFail","false"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(!context.values().value("ok").toBool());

        // Cancellation
        ap::ModuleServices cancelled;cancelled.cancelled=[]{return true;};
        QVERIFY(!ap::executeDataModule(module(ap::StepType::WebSocketClient,{{"operation","sendOnly"},{"url",wsUrl}}),context,error,cancelled));
    }
    void sendEmailModuleCompletesSmtpAuthAndMimeAttachments()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost,0));
        bool sawAuth=false;
        QStringList recordedRcpts;
        QByteArray recordedMime;

        QObject::connect(&server,&QTcpServer::newConnection,&server,[&]{
            while(auto* client=server.nextPendingConnection()){
                auto buf=std::make_shared<QByteArray>();
                auto inData=std::make_shared<bool>(false);
                client->write("220 mock.smtp ESMTP Ready\r\n");
                QObject::connect(client,&QTcpSocket::readyRead,client,[client,buf,inData,&sawAuth,&recordedRcpts,&recordedMime]{
                    buf->append(client->readAll());
                    while(true){
                        if(*inData){
                            const qsizetype endIdx=buf->indexOf("\r\n.\r\n");
                            if(endIdx<0)break;
                            recordedMime=buf->left(endIdx);
                            buf->remove(0,endIdx+5);
                            *inData=false;
                            client->write("250 2.0.0 Queued OK\r\n");
                            continue;
                        }
                        const qsizetype nl=buf->indexOf("\r\n");
                        if(nl<0)break;
                        const QString line=QString::fromUtf8(buf->left(nl));
                        buf->remove(0,nl+2);
                        if(line.startsWith("EHLO",Qt::CaseInsensitive)){
                            client->write("250-mock.smtp\r\n250 AUTH PLAIN LOGIN\r\n");
                        }else if(line.startsWith("AUTH PLAIN ",Qt::CaseInsensitive)){
                            const QByteArray decoded=QByteArray::fromBase64(line.mid(11).trimmed().toLatin1());
                            if(decoded==QByteArray("\0user@example.com\0secret123",27)){
                                sawAuth=true;
                                client->write("235 2.7.0 Auth OK\r\n");
                            }else{
                                client->write("535 Auth failed\r\n");
                            }
                        }else if(line.startsWith("MAIL FROM:",Qt::CaseInsensitive)){
                            client->write("250 OK\r\n");
                        }else if(line.startsWith("RCPT TO:",Qt::CaseInsensitive)){
                            if(line.contains("reject@example.com")){
                                client->write("550 5.1.1 No such user\r\n");
                            }else{
                                recordedRcpts.append(line.mid(8).trimmed());
                                client->write("250 OK\r\n");
                            }
                        }else if(line.compare("DATA",Qt::CaseInsensitive)==0){
                            *inData=true;
                            client->write("354 End data with <CR><LF>.<CR><LF>\r\n");
                        }else if(line.compare("QUIT",Qt::CaseInsensitive)==0){
                            client->write("221 Bye\r\n");
                            client->disconnectFromHost();
                        }else{
                            client->write("500 Unknown command\r\n");
                        }
                    }
                });
                QObject::connect(client,&QTcpSocket::disconnected,client,&QObject::deleteLater);
            }
        });

        QTemporaryDir temp;QVERIFY(temp.isValid());
        const QString attachPath=temp.filePath("report.txt");
        {QFile f(attachPath);QVERIFY(f.open(QIODevice::WriteOnly));f.write("AttachmentPayload");}

        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"resp",ap::VariableType::Text,{},{}},{"ok",ap::VariableType::Boolean,"false",{}}},error));

        QVERIFY2(ap::executeDataModule(module(ap::StepType::SendEmail,{
            {"host","127.0.0.1"},{"port",QString::number(server.serverPort())},{"security","none"},
            {"username","user@example.com"},{"password","secret123"},
            {"from","ActionPanel <sender@example.com>"},
            {"to","alice@example.com"},{"cc","bob@example.com"},{"bcc","hidden@example.com"},
            {"subject",QStringLiteral("测试邮件标题")},{"isHtml","true"},{"body",QStringLiteral("<b>你好</b>")},
            {"attachments",attachPath},{"timeoutMs","5000"},
            {"serverResponse","resp"},{"isSuccess","ok"}}),context,error),qPrintable(error));

        QVERIFY(sawAuth);
        QVERIFY(context.values().value("ok").toBool());
        QVERIFY(context.values().value("resp").toString().contains("250"));
        QCOMPARE(recordedRcpts.size(),3);
        QVERIFY(recordedRcpts.contains("<alice@example.com>"));
        QVERIFY(recordedRcpts.contains("<bob@example.com>"));
        QVERIFY(recordedRcpts.contains("<hidden@example.com>"));
        QVERIFY(recordedMime.contains("multipart/mixed"));
        QVERIFY(recordedMime.contains("text/html; charset=UTF-8"));
        QVERIFY(recordedMime.contains("=?UTF-8?B?"));
        QVERIFY(recordedMime.contains(QByteArray("AttachmentPayload").toBase64()));

        // SMTP 550 rejection with stopIfFail=false
        QVERIFY2(ap::executeDataModule(module(ap::StepType::SendEmail,{
            {"host","127.0.0.1"},{"port",QString::number(server.serverPort())},{"security","none"},
            {"from","sender@example.com"},{"to","reject@example.com"},
            {"subject","FailTest"},{"body","x"},{"stopIfFail","false"},
            {"serverResponse","resp"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(!context.values().value("ok").toBool());
        QVERIFY(context.values().value("resp").toString().contains("550"));
    }
    void qrCodeModuleGeneratesDecodesUtf8MultiblockAndSurvivesCorruption()
    {
        QTemporaryDir temp;QVERIFY(temp.isValid());
        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"res",ap::VariableType::Text,{},{}},{"img",ap::VariableType::Object,{},{}},
            {"ver",ap::VariableType::Integer,"0",{}},{"ok",ap::VariableType::Boolean,"false",{}}},error));

        // 1. Generate ASCII URL to file + variable, then decode from both
        const QString pngPath=temp.filePath("qr_ascii.png");
        QVERIFY2(ap::executeDataModule(module(ap::StepType::QrCode,{
            {"operation","generate"},{"text","https://actionpanel.local/v1?ok=1"},{"ecLevel","M"},
            {"size","260"},{"margin","4"},{"savePath",pngPath},
            {"result","res"},{"imageOutput","img"},{"version","ver"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(context.values().value("ok").toBool());
        QVERIFY(context.values().value("ver").toInt()>=2);
        QVERIFY(QFileInfo::exists(pngPath));
        QVERIFY(!context.values().value("img").value<QImage>().isNull());

        QVERIFY2(ap::executeDataModule(module(ap::StepType::QrCode,{
            {"operation","decode"},{"sourceType","variable"},{"imageSource","img"},
            {"result","res"},{"version","ver"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("res").toString(),QStringLiteral("https://actionpanel.local/v1?ok=1"));

        QVERIFY2(ap::executeDataModule(module(ap::StepType::QrCode,{
            {"operation","decode"},{"sourceType","file"},{"imageSource",pngPath},
            {"result","res"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("res").toString(),QStringLiteral("https://actionpanel.local/v1?ok=1"));

        // 2. Multi-block UTF-8 Chinese payload with ECL=H + damage recovery via Reed-Solomon
        const QString utf8Payload=QStringLiteral("ActionPanel 二维码测试：支持中文 UTF-8 与多块纠错验证 1234567890!");
        QVERIFY2(ap::executeDataModule(module(ap::StepType::QrCode,{
            {"operation","generate"},{"text",utf8Payload},{"ecLevel","H"},
            {"size","320"},{"margin","4"},{"imageOutput","img"},{"version","ver"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(context.values().value("ver").toInt()>=4);

        QImage damaged=context.values().value("img").value<QImage>();
        QPainter p(&damaged);
        p.fillRect(damaged.width()/2-8,damaged.height()/2-8,16,16,Qt::white);
        p.end();
        QVERIFY(context.assign("img",QVariant::fromValue(damaged),error));

        QVERIFY2(ap::executeDataModule(module(ap::StepType::QrCode,{
            {"operation","decode"},{"sourceType","variable"},{"imageSource","img"},
            {"result","res"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("res").toString(),utf8Payload);

        // 3. Blank image fails gracefully with stopIfFail=false
        QImage blank(100,100,QImage::Format_ARGB32);blank.fill(Qt::white);
        QVERIFY(context.assign("img",QVariant::fromValue(blank),error));
        QVERIFY2(ap::executeDataModule(module(ap::StepType::QrCode,{
            {"operation","decode"},{"sourceType","variable"},{"imageSource","img"},
            {"stopIfFail","false"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(!context.values().value("ok").toBool());
    }
    void ocrRecognizeModuleReadsRenderedTextWithWinRtEngine()
    {
        auto renderGdiText=[](int w,int h,const wchar_t* text,int fontHeight){
            QImage img(w,h,QImage::Format_ARGB32);img.fill(Qt::white);
            HDC memDc=CreateCompatibleDC(nullptr);
            BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=w;bi.bmiHeader.biHeight=-h;
            bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
            void* bits=nullptr;HBITMAP bmp=CreateDIBSection(memDc,&bi,DIB_RGB_COLORS,&bits,nullptr,0);
            HGDIOBJ oldBmp=SelectObject(memDc,bmp);
            RECT rc{0,0,w,h};FillRect(memDc,&rc,static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
            HFONT font=CreateFontW(fontHeight,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH|FF_SWISS,L"Segoe UI");
            HGDIOBJ oldFont=SelectObject(memDc,font);
            SetTextColor(memDc,RGB(0,0,0));SetBkColor(memDc,RGB(255,255,255));
            RECT tr{20,10,w-20,h-10};
            DrawTextW(memDc,text,-1,&tr,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
            memcpy(img.bits(),bits,static_cast<size_t>(w)*h*4);
            for(int y=0;y<h;++y){auto* row=reinterpret_cast<QRgb*>(img.scanLine(y));for(int x=0;x<w;++x)row[x]|=0xff000000u;}
            SelectObject(memDc,oldFont);DeleteObject(font);SelectObject(memDc,oldBmp);DeleteObject(bmp);DeleteDC(memDc);
            return img;
        };
        const QImage canvas=renderGdiText(520,140,L"ACTIONPANEL 2026",52);

        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"img",ap::VariableType::Object,{},{}},{"text",ap::VariableType::Text,{},{}},
            {"lines",ap::VariableType::List,{},{}},{"lang",ap::VariableType::Text,{},{}},
            {"ms",ap::VariableType::Integer,"0",{}},{"ok",ap::VariableType::Boolean,"false",{}}},error));
        QVERIFY(context.assign("img",QVariant::fromValue(canvas),error));

        QVERIFY2(ap::executeDataModule(module(ap::StepType::OcrRecognize,{
            {"sourceType","variable"},{"imageSource","img"},{"language","auto"},
            {"result","text"},{"lines","lines"},{"languageUsed","lang"},{"elapsedMs","ms"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(context.values().value("ok").toBool());
        const QString recognized=context.values().value("text").toString().toUpper();
        QVERIFY2(recognized.contains("ACTIONPANEL")||recognized.contains("2026"),qPrintable("OCR got: "+recognized));
        const auto lines=context.values().value("lines").toList();
        QVERIFY(!lines.isEmpty());
        QVERIFY(lines.first().toMap().value("width").toInt()>20);

        // Cancellation
        ap::ModuleServices cancelled;cancelled.cancelled=[]{return true;};
        QVERIFY(!ap::executeDataModule(module(ap::StepType::OcrRecognize,{{"sourceType","variable"},{"imageSource","img"}}),context,error,cancelled));
    }
    void screenFindModuleLocatesColorsMultiColorsTemplatesAndOcrText()
    {
        QImage scene(360,220,QImage::Format_ARGB32);
        scene.fill(Qt::white);
        // Decoy red pixel at (20,20)
        scene.setPixelColor(20,20,QColor("#E02020"));
        // True multi-color anchor at (80,60) with offsets (5,0)->#00AA44 and (0,5)->#1144CC
        scene.setPixelColor(80,60,QColor("#E02020"));
        scene.setPixelColor(85,60,QColor("#00AA44"));
        scene.setPixelColor(80,65,QColor("#1144CC"));

        // Embed a distinct 20x20 template at (150,90)
        QImage tpl(20,20,QImage::Format_ARGB32);
        tpl.fill(QColor("#2255AA"));
        {QPainter tp(&tpl);tp.setPen(Qt::NoPen);tp.setBrush(QColor("#FFCC00"));tp.drawEllipse(4,4,12,12);}
        // Render crisp text band via Win32 GDI so both offscreen and native Qt platforms work identically
        QImage textBand(320,70,QImage::Format_ARGB32);textBand.fill(Qt::white);
        {
            HDC memDc=CreateCompatibleDC(nullptr);
            BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=320;bi.bmiHeader.biHeight=-70;
            bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
            void* bits=nullptr;HBITMAP bmp=CreateDIBSection(memDc,&bi,DIB_RGB_COLORS,&bits,nullptr,0);
            HGDIOBJ oldBmp=SelectObject(memDc,bmp);
            RECT rc{0,0,320,70};FillRect(memDc,&rc,static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
            HFONT font=CreateFontW(42,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH|FF_SWISS,L"Segoe UI");
            HGDIOBJ oldFont=SelectObject(memDc,font);
            SetTextColor(memDc,RGB(0,0,0));SetBkColor(memDc,RGB(255,255,255));
            RECT tr{10,5,310,65};DrawTextW(memDc,L"TARGET 909",-1,&tr,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
            memcpy(textBand.bits(),bits,320*70*4);
            for(int y=0;y<70;++y){auto* row=reinterpret_cast<QRgb*>(textBand.scanLine(y));for(int x=0;x<320;++x)row[x]|=0xff000000u;}
            SelectObject(memDc,oldFont);DeleteObject(font);SelectObject(memDc,oldBmp);DeleteObject(bmp);DeleteDC(memDc);
        }
        {QPainter sp(&scene);sp.drawImage(150,90,tpl);sp.drawImage(20,145,textBand);}

        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"scene",ap::VariableType::Object,{},{}},{"tpl",ap::VariableType::Object,{},{}},
            {"found",ap::VariableType::Boolean,"false",{}},{"x",ap::VariableType::Integer,"0",{}},
            {"y",ap::VariableType::Integer,"0",{}},{"cx",ap::VariableType::Integer,"0",{}},
            {"cy",ap::VariableType::Integer,"0",{}},{"score",ap::VariableType::Number,"0",{}},
            {"matches",ap::VariableType::List,{},{}},{"cnt",ap::VariableType::Integer,"0",{}},
            {"ok",ap::VariableType::Boolean,"false",{}}},error));
        QVERIFY(context.assign("scene",QVariant::fromValue(scene),error));
        QVERIFY(context.assign("tpl",QVariant::fromValue(tpl),error));

        // 1. findColor finds both red pixels
        QVERIFY2(ap::executeDataModule(module(ap::StepType::ScreenFind,{
            {"operation","findColor"},{"sourceType","variable"},{"imageSource","scene"},
            {"color","#E22222"},{"tolerance","8"},{"found","found"},{"x","x"},{"y","y"},{"count","cnt"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(context.values().value("found").toBool());
        QCOMPARE(context.values().value("x").toInt(),20);
        QCOMPARE(context.values().value("y").toInt(),20);
        QCOMPARE(context.values().value("cnt").toInt(),2);

        // 2. findMultiColor skips decoy and hits exact anchor (80,60)
        QVERIFY2(ap::executeDataModule(module(ap::StepType::ScreenFind,{
            {"operation","findMultiColor"},{"sourceType","variable"},{"imageSource","scene"},
            {"color","#E02020"},{"colorOffsets","5,0,#00AA44\n0,5,#1144CC"},{"tolerance","5"},
            {"found","found"},{"x","x"},{"y","y"},{"count","cnt"}}),context,error),qPrintable(error));
        QVERIFY(context.values().value("found").toBool());
        QCOMPARE(context.values().value("x").toInt(),80);
        QCOMPARE(context.values().value("y").toInt(),60);
        QCOMPARE(context.values().value("cnt").toInt(),1);

        // 3. findImage locates template at (150,90) with center (160,100)
        QVERIFY2(ap::executeDataModule(module(ap::StepType::ScreenFind,{
            {"operation","findImage"},{"sourceType","variable"},{"imageSource","scene"},
            {"templateSource","tpl"},{"similarity","0.95"},
            {"found","found"},{"x","x"},{"y","y"},{"centerX","cx"},{"centerY","cy"},{"score","score"}}),context,error),qPrintable(error));
        QVERIFY(context.values().value("found").toBool());
        QCOMPARE(context.values().value("x").toInt(),150);
        QCOMPARE(context.values().value("y").toInt(),90);
        QCOMPARE(context.values().value("cx").toInt(),160);
        QCOMPARE(context.values().value("cy").toInt(),100);
        QVERIFY(context.values().value("score").toDouble()>0.99);

        // 4. findText locates rendered OCR text
        QVERIFY2(ap::executeDataModule(module(ap::StepType::ScreenFind,{
            {"operation","findText"},{"sourceType","variable"},{"imageSource","scene"},
            {"searchText","909"},{"found","found"},{"y","y"},{"count","cnt"}}),context,error),qPrintable(error));
        QVERIFY(context.values().value("found").toBool());
        QVERIFY(context.values().value("y").toInt()>=130);

        // 5. Not found with stopIfFail=true errors; false returns found=false
        QVERIFY2(ap::executeDataModule(module(ap::StepType::ScreenFind,{
            {"operation","findColor"},{"sourceType","variable"},{"imageSource","scene"},
            {"color","#123456"},{"tolerance","0"},{"stopIfFail","false"},{"found","found"}}),context,error),qPrintable(error));
        QVERIFY(!context.values().value("found").toBool());
        QVERIFY(!ap::executeDataModule(module(ap::StepType::ScreenFind,{
            {"operation","findColor"},{"sourceType","variable"},{"imageSource","scene"},
            {"color","#123456"},{"tolerance","0"},{"stopIfFail","true"}}),context,error));
    }
    void scriptExecuteModuleRunsPowerShellPythonNodeAndCachedCSharpWithVarMapping()
    {
        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"num",ap::VariableType::Integer,"21",{}},{"doubled",ap::VariableType::Integer,"0",{}},
            {"outText",ap::VariableType::Text,{},{}},{"errText",ap::VariableType::Text,{},{}},
            {"code",ap::VariableType::Integer,"-1",{}},{"ok",ap::VariableType::Boolean,"false",{}}},error));

        // 1. PowerShell input/output variable mapping
        QVERIFY2(ap::executeDataModule(module(ap::StepType::ScriptExecute,{
            {"engine","powershell"},{"code","$apOutputs['doubled'] = [int]$num * 2; Write-Output 'ps-ok'"},
            {"inputVars","num"},{"outputVars","doubled"},{"stdout","outText"},{"exitCode","code"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("doubled").toInt(),42);
        QVERIFY(context.values().value("outText").toString().contains("ps-ok"));
        QCOMPARE(context.values().value("code").toInt(),0);
        QVERIFY(context.values().value("ok").toBool());

        // 2. Python input/output variable mapping
        QVERIFY2(ap::executeDataModule(module(ap::StepType::ScriptExecute,{
            {"engine","python"},{"code","ap_outputs['doubled'] = int(num) * 3\nprint('py-ok')"},
            {"inputVars","num"},{"outputVars","doubled"},{"stdout","outText"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("doubled").toInt(),63);
        QVERIFY(context.values().value("outText").toString().contains("py-ok"));

        // 3. Node.js input/output variable mapping
        QVERIFY2(ap::executeDataModule(module(ap::StepType::ScriptExecute,{
            {"engine","node"},{"code","apOutputs.doubled = Number(num) + 100; console.log('node-ok');"},
            {"inputVars","num"},{"outputVars","doubled"},{"stdout","outText"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("doubled").toInt(),121);
        QVERIFY(context.values().value("outText").toString().contains("node-ok"));

        // 4. C# compile + cache hit + variable mapping
        const QString csCode=QStringLiteral("int v = Convert.ToInt32(apInputs[\"num\"]); apOutputs[\"doubled\"] = v * 4; Console.WriteLine(\"cs-ok\");");
        QVERIFY2(ap::executeDataModule(module(ap::StepType::ScriptExecute,{
            {"engine","csharp"},{"code",csCode},
            {"inputVars","num"},{"outputVars","doubled"},{"stdout","outText"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("doubled").toInt(),84);
        QVERIFY(context.values().value("outText").toString().contains("cs-ok"));
        // Run second time -> hits compiled cache
        QVERIFY2(ap::executeDataModule(module(ap::StepType::ScriptExecute,{
            {"engine","csharp"},{"code",csCode},
            {"inputVars","num"},{"outputVars","doubled"},{"stdout","outText"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("doubled").toInt(),84);

        // 5. Non-zero exit with stopIfFail=false
        QVERIFY2(ap::executeDataModule(module(ap::StepType::ScriptExecute,{
            {"engine","cmd"},{"code","exit /b 7"},{"stopIfFail","false"},{"exitCode","code"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("code").toInt(),7);
        QVERIFY(!context.values().value("ok").toBool());
    }
    void browserControlModuleInteractsWithMockCdpServer()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost,0));
        const quint16 port=server.serverPort();
        const QString wsUrl=QStringLiteral("ws://127.0.0.1:%1/devtools/page/T1").arg(port);

        QImage samplePng(16,16,QImage::Format_ARGB32);samplePng.fill(Qt::blue);
        QByteArray pngBytes;
        {QBuffer b(&pngBytes);b.open(QIODevice::WriteOnly);samplePng.save(&b,"PNG");}
        const QString pngB64=QString::fromLatin1(pngBytes.toBase64());

        QObject::connect(&server,&QTcpServer::newConnection,&server,[&]{
            while(auto* client=server.nextPendingConnection()){
                auto buf=std::make_shared<QByteArray>();
                auto isWs=std::make_shared<bool>(false);
                QObject::connect(client,&QTcpSocket::readyRead,client,[client,buf,isWs,wsUrl,pngB64]{
                    buf->append(client->readAll());
                    if(!*isWs){
                        const qsizetype hEnd=buf->indexOf("\r\n\r\n");
                        if(hEnd<0)return;
                        const QString hdr=QString::fromLatin1(buf->left(hEnd));
                        buf->remove(0,hEnd+4);
                        const QString reqLine=hdr.section("\r\n",0,0);
                        const QString target=reqLine.section(' ',1,1);
                        if(hdr.contains("Upgrade: websocket",Qt::CaseInsensitive)){
                            QByteArray key;
                            for(const auto& l:hdr.split("\r\n"))if(l.startsWith("Sec-WebSocket-Key:",Qt::CaseInsensitive))key=l.mid(18).trimmed().toLatin1();
                            const QByteArray acc=QCryptographicHash::hash(key+"258EAFA5-E914-47DA-95CA-C5AB0DC85B11",QCryptographicHash::Sha1).toBase64();
                            client->write("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: "+acc+"\r\n\r\n");
                            *isWs=true;
                        }else if(target=="/json/list"){
                            const QJsonArray arr{QJsonObject{{"id","T1"},{"type","page"},{"title","Demo Tab"},{"url","https://demo.local"},{"webSocketDebuggerUrl",wsUrl}}};
                            const QByteArray body=QJsonDocument(arr).toJson(QJsonDocument::Compact);
                            client->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "+QByteArray::number(body.size())+"\r\nConnection: close\r\n\r\n"+body);
                            client->disconnectFromHost();
                            return;
                        }else{
                            const QByteArray body="OK";
                            client->write("HTTP/1.1 200 OK\r\nContent-Length: "+QByteArray::number(body.size())+"\r\nConnection: close\r\n\r\n"+body);
                            client->disconnectFromHost();
                            return;
                        }
                    }
                    if(*isWs && buf->size()>=6){
                        const uchar b1=static_cast<uchar>((*buf)[1]);
                        const bool masked=(b1&0x80)!=0;
                        const qsizetype len=b1&0x7F;
                        if(len<126 && buf->size()>=2+(masked?4:0)+len){
                            QByteArray payload=buf->mid(2+(masked?4:0),len);
                            if(masked){const char* m=buf->constData()+2;for(qsizetype i=0;i<len;++i)payload[i]=static_cast<char>(payload[i]^m[i&3]);}
                            buf->remove(0,2+(masked?4:0)+len);
                            const auto req=QJsonDocument::fromJson(payload).object();
                            const int id=req.value("id").toInt();
                            const QString mth=req.value("method").toString();
                            QJsonObject resObj;
                            if(mth=="Runtime.evaluate")resObj=QJsonObject{{"result",QJsonObject{{"type","string"},{"value","hello-cdp"}}}};
                            else if(mth=="Network.getCookies")resObj=QJsonObject{{"cookies",QJsonArray{QJsonObject{{"name","session"},{"value","s1"}}}}};
                            else if(mth=="Page.captureScreenshot")resObj=QJsonObject{{"data",pngB64}};
                            else resObj=QJsonObject{{"frameId","F1"}};
                            const QByteArray respPayload=QJsonDocument(QJsonObject{{"id",id},{"result",resObj}}).toJson(QJsonDocument::Compact);
                            QByteArray frame;frame.append(static_cast<char>(0x81));
                            if(respPayload.size()<126)frame.append(static_cast<char>(respPayload.size()));
                            else{frame.append(static_cast<char>(126));quint16 be=qToBigEndian(static_cast<quint16>(respPayload.size()));frame.append(reinterpret_cast<const char*>(&be),2);}
                            frame.append(respPayload);
                            client->write(frame);
                        }
                    }
                });
                QObject::connect(client,&QTcpSocket::disconnected,client,&QObject::deleteLater);
            }
        });

        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"res",ap::VariableType::Text,{},{}},{"tabs",ap::VariableType::List,{},{}},
            {"data",ap::VariableType::Object,{},{}},{"img",ap::VariableType::Object,{},{}},{"ok",ap::VariableType::Boolean,"false",{}}},error));
        const QString portStr=QString::number(port);

        QVERIFY2(ap::executeDataModule(module(ap::StepType::BrowserControl,{
            {"operation","listTabs"},{"debugPort",portStr},{"result","res"},{"tabs","tabs"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("tabs").toList().size(),1);

        QVERIFY2(ap::executeDataModule(module(ap::StepType::BrowserControl,{
            {"operation","evalJs"},{"debugPort",portStr},{"tabMatch","Demo"},{"script","document.title"},
            {"result","res"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("res").toString(),QStringLiteral("hello-cdp"));

        QVERIFY2(ap::executeDataModule(module(ap::StepType::BrowserControl,{
            {"operation","getCookies"},{"debugPort",portStr},{"result","res"},{"data","data"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("res").toString(),QStringLiteral("1"));

        QVERIFY2(ap::executeDataModule(module(ap::StepType::BrowserControl,{
            {"operation","screenshot"},{"debugPort",portStr},{"imageOutput","img"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("img").value<QImage>().size(),QSize(16,16));
    }
    void officeAutomationModuleHandlesCsvRoundTripAndWin32ComInvoke()
    {
        QTemporaryDir temp;QVERIFY(temp.isValid());
        const QString csvPath=temp.filePath("sheet.csv");
        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"res",ap::VariableType::Text,{},{}},{"tbl",ap::VariableType::List,{},{}},
            {"rows",ap::VariableType::Integer,"0",{}},{"cols",ap::VariableType::Integer,"0",{}},
            {"ok",ap::VariableType::Boolean,"false",{}}},error));

        QVERIFY2(ap::executeDataModule(module(ap::StepType::OfficeAutomation,{
            {"operation","csvWrite"},{"filePath",csvPath},
            {"cellValue","[[\"Name\",\"Note\"],[\"Alice\",\"Hello, \\\"World\\\"\"]]"},
            {"rowCount","rows"},{"colCount","cols"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("rows").toInt(),2);
        QCOMPARE(context.values().value("cols").toInt(),2);

        QVERIFY2(ap::executeDataModule(module(ap::StepType::OfficeAutomation,{
            {"operation","csvGetCell"},{"filePath",csvPath},{"cellRef","B2"},
            {"result","res"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("res").toString(),QStringLiteral("Hello, \"World\""));

        QVERIFY2(ap::executeDataModule(module(ap::StepType::OfficeAutomation,{
            {"operation","csvSetCell"},{"filePath",csvPath},{"cellRef","C3"},{"cellValue","99"},
            {"rowCount","rows"},{"colCount","cols"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("rows").toInt(),3);
        QCOMPARE(context.values().value("cols").toInt(),3);

        QVERIFY2(ap::executeDataModule(module(ap::StepType::OfficeAutomation,{
            {"operation","csvGetCell"},{"filePath",csvPath},{"cellRef","C3"},
            {"result","res"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("res").toString(),QStringLiteral("99"));

        // Real Win32 COM Automation via always-available Scripting.FileSystemObject
        QVERIFY2(ap::executeDataModule(module(ap::StepType::OfficeAutomation,{
            {"operation","comInvoke"},{"progId","Scripting.FileSystemObject"},{"comAction","method"},
            {"memberName","FileExists"},{"comArgs",csvPath},{"result","res"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("res").toString().toLower(),QStringLiteral("true"));
    }
    void tempPathAutoCleanTracksAndRemovesCreatedFilesAndDirs()
    {
        ap::cleanupAutoTempPaths();
        QCOMPARE(ap::autoCleanTempPathCount(), 0);

        ap::ExecutionContext context; QString error;
        QVERIFY(context.initialize({{"fileOut",ap::VariableType::Text,{},{}},{"dirOut",ap::VariableType::Text,{},{}},
            {"ok",ap::VariableType::Boolean,"false",{}}},error));

        QVERIFY2(ap::executeDataModule(module(ap::StepType::TempPath,{
            {"kind","file"},{"prefix","ap_autoclean_"},{"extension",".tmp"},{"create","true"},
            {"autoClean","true"},{"result","fileOut"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        const QString createdFile = context.values().value("fileOut").toString();
        QVERIFY(QFileInfo::exists(createdFile));

        QVERIFY2(ap::executeDataModule(module(ap::StepType::TempPath,{
            {"kind","dir"},{"prefix","ap_autodir_"},{"create","true"},
            {"autoClean","true"},{"result","dirOut"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        const QString createdDir = context.values().value("dirOut").toString();
        QVERIFY(QFileInfo(createdDir).isDir());
        QVERIFY(ap::autoCleanTempPathCount() >= 2);

        const int removed = ap::cleanupAutoTempPaths();
        QVERIFY(removed >= 2);
        QVERIFY(!QFileInfo::exists(createdFile));
        QVERIFY(!QFileInfo::exists(createdDir));
        QCOMPARE(ap::autoCleanTempPathCount(), 0);
    }
    void fileOperationWatchDetectsDirectoryChangesAndRespectsTimeout()
    {
        QTemporaryDir temp; QVERIFY(temp.isValid());
        ap::ExecutionContext context; QString error;
        QVERIFY(context.initialize({{"res",ap::VariableType::Text,{},{}},{"ok",ap::VariableType::Boolean,"false",{}}},error));

        // Spawn a worker thread that writes a file into temp dir after 80ms
        const QString triggerFile = temp.filePath("watch_trigger.txt");
        QThread* writer = QThread::create([triggerFile]() {
            QThread::msleep(80);
            QFile f(triggerFile);
            if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                f.write("changed");
                f.close();
            }
        });
        writer->start();

        QVERIFY2(ap::executeDataModule(module(ap::StepType::FileOperation,{
            {"operation","watch"},{"source",temp.path()},{"watchTimeoutMs","3000"},
            {"result","res"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QVERIFY(writer->wait(3000));
        delete writer;

        QCOMPARE(context.values().value("ok").toBool(), true);
        QCOMPARE(QDir::fromNativeSeparators(context.values().value("res").toString()), QDir::fromNativeSeparators(temp.path()));

        // Timeout case when no changes occur
        QVERIFY2(ap::executeDataModule(module(ap::StepType::FileOperation,{
            {"operation","watch"},{"source",temp.path()},{"watchTimeoutMs","120"},
            {"stopIfFail","false"},{"result","res"},{"isSuccess","ok"}}),context,error),qPrintable(error));
        QCOMPARE(context.values().value("ok").toBool(), false);
    }
    void screenFindImageMatchesScaledTemplatesAcrossScaleRange()
    {
        // Build a distinctive 20x20 four-quadrant template
        QImage tpl(20, 20, QImage::Format_ARGB32);
        tpl.fill(Qt::black);
        {
            QPainter p(&tpl);
            p.fillRect(0, 0, 10, 10, QColor(220, 40, 40));
            p.fillRect(10, 0, 10, 10, QColor(40, 200, 60));
            p.fillRect(0, 10, 10, 10, QColor(40, 80, 220));
            p.fillRect(10, 10, 10, 10, QColor(235, 210, 40));
            p.setPen(QColor(255, 255, 255));
            p.drawRect(3, 3, 13, 13);
        }

        // Draw template scaled 1.25x (25x25) at (24, 30) onto an 80x80 dark canvas
        QImage canvas(80, 80, QImage::Format_ARGB32);
        canvas.fill(QColor(30, 34, 42));
        {
            QPainter p(&canvas);
            const QImage scaled = tpl.scaled(25, 25, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            p.drawImage(24, 30, scaled);
        }

        ap::ExecutionContext context; QString error;
        QVERIFY(context.initialize({{"canvas",ap::VariableType::Object,{},{}},{"tpl",ap::VariableType::Object,{},{}},
            {"found",ap::VariableType::Boolean,"false",{}},{"x",ap::VariableType::Integer,"0",{}},
            {"y",ap::VariableType::Integer,"0",{}},{"matches",ap::VariableType::List,{},{}},
            {"ok",ap::VariableType::Boolean,"false",{}}},error));
        QVERIFY2(context.assign("canvas", QVariant::fromValue(canvas), error), qPrintable(error));
        QVERIFY2(context.assign("tpl", QVariant::fromValue(tpl), error), qPrintable(error));

        QVERIFY2(ap::executeDataModule(module(ap::StepType::ScreenFind,{
            {"operation","findImage"},{"sourceType","variable"},{"imageSource","canvas"},{"templateSource","tpl"},
            {"similarity","0.80"},{"scaleMin","1.0"},{"scaleMax","1.5"},{"scaleStep","0.25"},
            {"found","found"},{"x","x"},{"y","y"},{"matches","matches"},{"isSuccess","ok"}}),context,error),qPrintable(error));

        QCOMPARE(context.values().value("found").toBool(), true);
        const QVariantList matches = context.values().value("matches").toList();
        QVERIFY(!matches.isEmpty());
        const QVariantMap best = matches.first().toMap();
        QVERIFY(qAbs(best.value("scale").toDouble() - 1.25) < 0.05);
        QCOMPARE(best.value("width").toInt(), 25);
        QCOMPARE(best.value("height").toInt(), 25);
        QVERIFY(qAbs(best.value("x").toInt() - 24) <= 2);
        QVERIFY(qAbs(best.value("y").toInt() - 30) <= 2);
    }
    void webSocketClientRetriesTransientConnectFailureAndRecovers()
    {
        // Reserve an ephemeral port, then close it so the first connect attempt fails transiently
        quint16 port = 0;
        {
            QTcpServer probe;
            QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
            port = probe.serverPort();
        }

        // Start a delayed WebSocket echo server on a worker thread after 60ms
        QThread* serverThread = QThread::create([port]() {
            QThread::msleep(60);
            QTcpServer server;
            QElapsedTimer bindTimer; bindTimer.start();
            while (!server.listen(QHostAddress::LocalHost, port) && bindTimer.elapsed() < 2000)
                QThread::msleep(20);
            if (!server.isListening()) return;
            if (!server.waitForNewConnection(10000)) return;
            QTcpSocket* client = server.nextPendingConnection();
            if (!client) return;
            QByteArray req;
            QElapsedTimer t; t.start();
            while (!req.contains("\r\n\r\n") && t.elapsed() < 3000) {
                if (client->bytesAvailable() > 0 || client->waitForReadyRead(200))
                    req.append(client->readAll());
                else if (client->state() == QAbstractSocket::UnconnectedState)
                    break;
            }
            if (!req.contains("\r\n\r\n")) {
                client->close();
                return;
            }
            const QString header = QString::fromUtf8(req);
            QString wsKey;
            for (const QString& line : header.split("\r\n")) {
                if (line.startsWith("Sec-WebSocket-Key:", Qt::CaseInsensitive))
                    wsKey = line.mid(18).trimmed();
            }
            const QByteArray accept = QCryptographicHash::hash(
                (wsKey + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").toUtf8(),
                QCryptographicHash::Sha1).toBase64();
            client->write("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: "
                          + accept + "\r\n\r\n");
            client->flush();
            if (client->bytesToWrite() > 0)
                client->waitForBytesWritten(1000);
            // Wait for client's text frame
            QByteArray incoming;
            QElapsedTimer frameTimer; frameTimer.start();
            while (incoming.isEmpty() && frameTimer.elapsed() < 3000) {
                if (client->bytesAvailable() > 0 || client->waitForReadyRead(200))
                    incoming.append(client->readAll());
                else if (client->state() == QAbstractSocket::UnconnectedState)
                    break;
            }
            const QByteArray replyPayload = "retried-ok";
            QByteArray frame;
            frame.append(static_cast<char>(0x81));
            frame.append(static_cast<char>(replyPayload.size()));
            frame.append(replyPayload);
            client->write(frame);
            client->flush();
            if (client->bytesToWrite() > 0)
                client->waitForBytesWritten(1000);
            // Keep connection alive briefly so client reads the WebSocket frame before FIN arrives
            QThread::msleep(80);
            if (client->state() != QAbstractSocket::UnconnectedState)
                client->waitForDisconnected(1500);
            client->close();
        });
        serverThread->start();

        ap::ExecutionContext context; QString error;
        QVERIFY(context.initialize({{"res",ap::VariableType::Text,{},{}},{"ok",ap::VariableType::Boolean,"false",{}}},error));

        QVERIFY2(ap::executeDataModule(module(ap::StepType::WebSocketClient,{
            {"operation","sendAndReceive"},{"url",QString("ws://127.0.0.1:%1/ws").arg(port)},
            {"message","ping-retry"},{"timeoutMs","10000"},{"maxRetries","5"},{"retryDelayMs","120"},
            {"result","res"},{"isSuccess","ok"}}),context,error),qPrintable(error));

        QVERIFY(serverThread->wait(10000));
        delete serverThread;

        QCOMPARE(context.values().value("ok").toBool(), true);
        QCOMPARE(context.values().value("res").toString(), QStringLiteral("retried-ok"));
    }
    void zipArchiveCreatesExtractsAndReportsFailures()
    {
        const QString sevenZip = QStringLiteral("C:/Program Files/7-Zip/7z.exe");
        if(!QFileInfo::exists(sevenZip))QSKIP("7-Zip is required for the Zip archive module test.");
        QTemporaryDir temp;QVERIFY(temp.isValid());
        const QString sourceDir=QDir(temp.path()).filePath(QStringLiteral("source"));
        const QString nestedDir=QDir(sourceDir).filePath(QStringLiteral("nested"));
        QVERIFY(QDir().mkpath(nestedDir));
        const QString sourceFile=QDir(sourceDir).filePath(QStringLiteral("hello.txt"));
        QFile source(sourceFile);QVERIFY(source.open(QIODevice::WriteOnly));source.write("hello zip\n");source.close();
        const QString nestedFile=QDir(nestedDir).filePath(QStringLiteral("world.txt"));
        QFile nested(nestedFile);QVERIFY(nested.open(QIODevice::WriteOnly));nested.write("nested zip\n");nested.close();
        const QString archive=QDir(temp.path()).filePath(QStringLiteral("sample.zip"));
        const QString extracted=QDir(temp.path()).filePath(QStringLiteral("extracted"));

        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"archive",ap::VariableType::Text,{},{}},{"output",ap::VariableType::Text,{},{}} ,
            {"ok",ap::VariableType::Boolean,"false",{} }},error));
        auto create=module(ap::StepType::ZipArchive,{{"operation","create"},{"source",sourceDir},{"zipPath",archive},
            {"includeFolder","false"},{"comment","ActionPanel Zip test"},{"result","archive"},{"isSuccess","ok"}});
        QVERIFY2(ap::validateDataModule(create).isEmpty(),qPrintable(ap::validateDataModule(create)));
        QVERIFY2(ap::executeDataModule(create,context,error),qPrintable(error));
        QVERIFY(QFileInfo(archive).isFile());QVERIFY(context.values().value("ok").toBool());
        QCOMPARE(QDir::fromNativeSeparators(context.values().value("archive").toString()),QDir::fromNativeSeparators(archive));

        auto extract=module(ap::StepType::ZipArchive,{{"operation","extract"},{"zipPath",archive},{"targetPath",extracted},
            {"overwrite","true"},{"result","output"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(extract,context,error),qPrintable(error));
        QCOMPARE(context.values().value("output").toString(),extracted);
        QFile extractedFile(QDir(extracted).filePath(QStringLiteral("hello.txt")));
        QVERIFY(extractedFile.open(QIODevice::ReadOnly));QCOMPARE(extractedFile.readAll(),QByteArray("hello zip\n"));
        extractedFile.close();
        QVERIFY(QFileInfo(QDir(extracted).filePath(QStringLiteral("nested/world.txt"))).isFile());

        // Existing files are preserved when overwrite is disabled.
        QVERIFY(extractedFile.open(QIODevice::WriteOnly|QIODevice::Truncate));extractedFile.write("preserved\n");extractedFile.close();
        extract.parameters["overwrite"]="false";
        QVERIFY2(ap::executeDataModule(extract,context,error),qPrintable(error));
        QVERIFY(extractedFile.open(QIODevice::ReadOnly));QCOMPARE(extractedFile.readAll(),QByteArray("preserved\n"));

        // A wrong password is reported through outputs when the step is configured to continue.
        const QString protectedArchive=QDir(temp.path()).filePath(QStringLiteral("protected.zip"));
        create.parameters["zipPath"]=protectedArchive;create.parameters["password"]="secret";
        QVERIFY2(ap::executeDataModule(create,context,error),qPrintable(error));
        auto wrong=module(ap::StepType::ZipArchive,{{"operation","extract"},{"zipPath",protectedArchive},
            {"targetPath",QDir(temp.path()).filePath(QStringLiteral("wrong"))},{"password","bad"},{"stopIfFail","false"},
            {"result","output"},{"isSuccess","ok"}});
        QVERIFY2(ap::executeDataModule(wrong,context,error),qPrintable(error));
        QCOMPARE(context.values().value("ok").toBool(),false);

        auto cancelled=create;ap::ModuleServices services;services.cancelled=[](){return true;};
        cancelled.parameters["zipPath"]=QDir(temp.path()).filePath(QStringLiteral("cancelled.zip"));
        QVERIFY(!ap::executeDataModule(cancelled,context,error,services));
        QVERIFY(!error.isEmpty());
    }
    void selectFileInExplorerValidatesPathsAndArguments()
    {
        QTemporaryDir temp;QVERIFY(temp.isValid());
        const QString file=temp.filePath(QStringLiteral("选中 & 1.txt"));
        QFile output(file);QVERIFY(output.open(QIODevice::WriteOnly));output.write("select");output.close();
        ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({{"ok",ap::VariableType::Boolean,"false",{}}},error));
        auto step=module(ap::StepType::SelectFileInExplorer,{{"path",file},{"selectFile","true"},{"isSuccess","ok"}});
        QVERIFY(ap::validateDataModule(step).isEmpty());
        ap::ModuleServices services;
        QList<QStringList> requests;
        services.launchExplorer=[&](const QStringList& args,QString& failure){
            requests.append(args);
            if(requests.size()==4){failure="simulated launch error";return false;}
            return true;
        };
        QVERIFY2(ap::executeDataModule(step,context,error,services),qPrintable(error));
        QVERIFY(context.values().value("ok").toBool());
        QCOMPARE(requests.size(),1);
        QCOMPARE(requests.last(),QStringList{"/select,"+QDir::toNativeSeparators(file)});
        auto parent=step;
        parent.parameters["selectFile"]="false";
        QVERIFY2(ap::executeDataModule(parent,context,error,services),qPrintable(error));
        QCOMPARE(requests.last(),QStringList{QDir::toNativeSeparators(temp.path())});
        auto folder=step;
        folder.parameters["path"]=temp.path();
        QVERIFY2(ap::executeDataModule(folder,context,error,services),qPrintable(error));
        QCOMPARE(requests.last(),QStringList{QDir::toNativeSeparators(temp.path())});
        QVERIFY(!ap::executeDataModule(step,context,error,services));
        QCOMPARE(error,QString("simulated launch error"));
        QVERIFY(!context.values().value("ok").toBool());
        QVERIFY(QFile::remove(file));
        QVERIFY(!ap::validateDataModule(step).isEmpty());
        QVERIFY(!ap::executeDataModule(step,context,error,services));
        QVERIFY(error.contains(QStringLiteral("不存在")));
        QCOMPARE(requests.size(),4);
    }
};
QTEST_MAIN(DataModuleTests)
#include "datamodule_tests.moc"
