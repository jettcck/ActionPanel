#include "actionrunner.h"
#include "debuglocation.h"
#include "executioncontext.h"
#include "workflowrefactor.h"
#include "conditionhelper.h"
#include "datetimevalue.h"
#include "variablestate.h"
#include "datamodules.h"
#include <QInputDialog>
#include <QMenu>
#include <QJsonObject>
#include <QApplication>
#include <QClipboard>
#include <QSignalSpy>
#include <QTest>
#include <QFileInfo>
#include <QFile>
#include <QTemporaryDir>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThreadPool>
#include <QScopeGuard>
#include <QJsonDocument>
#include <QDir>
#include <QUrl>
#include <QLockFile>
#include "actionstore.h"

namespace {
ap::Step assign(const QString& name,const QString& value){ap::Step step;step.type=ap::StepType::Assign;step.output=name;step.value=value;return step;}
ap::Step control(ap::StepType type,const QString& value={},QVector<ap::Step> children={}){ap::Step step;step.type=type;step.value=value;step.children=children;return step;}
ap::Action action(QVector<ap::Variable> variables,QVector<ap::Step> steps){return {ap::newId(),"Workflow",{}, {},steps,variables,{}};}
}
class WorkflowTests:public QObject {
    Q_OBJECT
private slots:
    void runActionMenuParsingAndStorage()
    {
        const auto raw=QStringLiteral("////忽略\r\n[fa:Light_Cog:#ff0000]设置(提示(内容))\n  选项一|{value}|a\n  更多\n    选项二|_two\n----\n[+]工具\n[-]复制|copy\n[-]打开|open\n普通|");
        QString error;
        const auto items=ap::parseActionMenu(raw,&error);QVERIFY2(error.isEmpty(),qPrintable(error));
        QCOMPARE(items.size(),4);QCOMPARE(items[0].icon,QString("fa:Light_Cog:#ff0000"));
        QCOMPARE(items[0].title,QStringLiteral("设置"));QCOMPARE(items[0].description,QStringLiteral("提示(内容)"));
        QCOMPARE(items[0].children.size(),2);QCOMPARE(items[0].children[0].data,QString("{value}|a"));
        QCOMPARE(items[0].children[1].children.size(),1);QCOMPARE(items[0].children[1].children.first().data,QString("_two"));
        QVERIFY(items[1].separator);QCOMPARE(items[2].children.size(),2);QCOMPARE(items[2].children.last().data,QString("open"));
        QVERIFY(items[3].data.isEmpty());
        QCOMPARE(ap::parseActionMenu("A\n\tB|yes\n\tC|no",&error).size(),1);QVERIFY(error.isEmpty());
        for(const QString bad:{" A","A\n  B\n C","A\n\tB\n C","[-]A","----\n    Test|x","|x"}){
            QVERIFY(ap::parseActionMenu(bad,&error).isEmpty());QVERIFY(!error.isEmpty());
        }
        QVERIFY(ap::parseActionMenu(QString("A\n").repeated(257),&error).isEmpty());QVERIFY(error.contains("256"));
        QCOMPARE(ap::parseActionMenu(QString("A\n").repeated(257)).size(),256);
        auto doc=ap::starterDocument();doc.actions[0].contextMenu=raw;
        auto step=control(ap::StepType::RunAction);
        step.parameters={{"operation","menu"},{"customOnly","true"},{"selector",doc.actions[0].id}};
        doc.actions[1].steps={step};QVERIFY(ap::validateAction(doc.actions[1]).isEmpty());
        for(const auto& field:QMap<QString,QString>{{"selector"," "},{"customOnly","yes"},{"result","text"},{"count","n"},{"actionName","title"}}.asKeyValueRange()){
            auto invalid=step;invalid.parameters[field.first]=field.second;QVERIFY(!ap::validateStep(invalid).isEmpty());
        }
        auto json=ap::serialize(doc);ap::Document restored;
        QVERIFY2(ap::deserialize(json,restored,error),qPrintable(error));QVERIFY(restored==doc);
        auto entries=json.value("actions").toArray();auto item=entries.first().toObject();
        item.remove("contextMenu");entries[0]=item;json["actions"]=entries;
        QVERIFY(ap::deserialize(json,restored,error));QVERIFY(restored.actions.first().contextMenu.isEmpty());
        item["contextMenu"]=true;entries[0]=item;json["actions"]=entries;QVERIFY(!ap::deserialize(json,restored,error));
        item["contextMenu"]=QString(65537,'x');entries[0]=item;json["actions"]=entries;QVERIFY(!ap::deserialize(json,restored,error));
    }
    void runActionMenuWaitsForUserAndPassesRawParameters()
    {
        using T=ap::StepType;
        auto target=action({}, {control(T::LoadPage,"{quicker_in_param}")});target.title="menuTarget";
        auto menu=control(T::RunAction);menu.parameters={{"operation","menu"},{"selector","menuTarget"},{"customOnly","true"},
            {"isSuccess","ok"},{"errorMessage","message"},{"stopIfFail","false"},{"arguments","{unused}"}};
        auto parent=action({{"value",ap::VariableType::Text,"not used",{}},{"ok",ap::VariableType::Boolean},{"message"}},
                           {menu,control(T::Return,"finished")});
        ap::Document doc;doc.actions={parent,target};QStringList pages;
        ap::ActionRunner runner;runner.setActionCatalog([&]() -> const ap::Document& {return doc;});
        runner.setPageLoader([&](const QString& value,QString&){pages<<value;return true;});
        QPointer<QMenu> popup;bool only=false;QString id;
        runner.setActionMenuFactory([&](const QString& targetId,bool custom,const ap::ActionMenuRun& choose,QString&){
            popup=new QMenu;only=custom;id=targetId;
            popup->addAction("choose",popup.data(),[choose]{choose("{value}|a",true);});
            return popup.data();
        });
        runner.setDebugMode(true,false);
        QSignalSpy done(&runner,&ap::ActionRunner::finished),ended(&runner,&ap::ActionRunner::invokedActionFinished);
        int logs=0;connect(&runner,&ap::ActionRunner::invokedDebugLog,this,[&](const auto&){++logs;});
        const auto show=[&]{done.clear();QVERIFY(runner.start(parent,0));QTRY_VERIFY(popup && popup->isVisible());};
        show();QVERIFY(only);QCOMPARE(id,target.id);QVERIFY(done.isEmpty() && runner.busy());
        popup->hide();popup->actions().first()->trigger();
        QTRY_COMPARE(done.size(),1);QTRY_COMPARE(ended.size(),1);QVERIFY(done[0][0].toBool());
        QCOMPARE(runner.returnValue(),QString("finished"));QCOMPARE(pages,QStringList{"{value}|a"});QCOMPARE(logs,1);
        QVERIFY(runner.variables().value("ok").toBool());
        const auto& trace=runner.debugLog().records().first();QVERIFY(trace.summary.contains(QStringLiteral("仅自定义菜单")));
        QStringList labels;for(const auto& field:trace.inputs)labels<<field.label;
        QVERIFY(labels.contains(QStringLiteral("仅显示动作的自定义菜单")));QVERIFY(!labels.contains(QStringLiteral("命令参数")));
        show();popup->close();QTRY_COMPARE(done.size(),1);QVERIFY(runner.variables().value("ok").toBool());
        QCOMPARE(pages.size(),1);QCOMPARE(ended.size(),1);
        show();doc.actions[1].contextMenu="new|data";popup->actions().first()->trigger();
        QTRY_COMPARE(done.size(),1);QVERIFY(!runner.variables().value("ok").toBool());
        QVERIFY(runner.variables().value("message").toString().contains(QStringLiteral("已更改")));
        QCOMPARE(ended.size(),1);
        show();popup->actions().first()->trigger();runner.cancel();
        QVERIFY(!popup || !popup->isVisible());QCOMPARE(done.size(),1);QVERIFY(!done[0][0].toBool());
        parent.steps={control(T::Return,"fresh")};done.clear();QVERIFY(runner.start(parent,0));QVERIFY(done.wait(1500));
        QCOMPARE(runner.returnValue(),QString("fresh"));QCOMPARE(pages.size(),1);QCOMPARE(ended.size(),1);
    }
    void runActionMenuUnavailableAndDestroyed()
    {
        using T=ap::StepType;
        auto menu=control(T::RunAction);menu.parameters={{"operation","menu"},{"selector","Workflow"}};
        auto current=action({}, {menu,control(T::Return,"resume")});
        ap::Document doc;doc.actions={current};ap::ActionRunner runner;
        runner.setActionCatalog([&]() -> const ap::Document& {return doc;});
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        const auto run=[&]{done.clear();return runner.start(current,0) && done.wait(1500);};
        QVERIFY(run());QVERIFY(!done.first()[0].toBool());QVERIFY(done.first()[1].toString().contains(QStringLiteral("不支持")));
        runner.setActionMenuFactory([](const QString&,bool,const ap::ActionMenuRun&,QString& error)->QMenu*{
            error=QStringLiteral("没有可用项");return nullptr;
        });
        QVERIFY(run());QVERIFY(!done.first()[0].toBool());QVERIFY(done.first()[1].toString().contains(QStringLiteral("没有可用项")));
        runner.setActionMenuFactory([](const QString&,bool,const ap::ActionMenuRun&,QString&){
            auto* popup=new QMenu;popup->addAction("x");popup->deleteLater();return popup;
        });
        QVERIFY(run());QVERIFY(done.first()[0].toBool());QCOMPARE(runner.returnValue(),QString("resume"));
    }
    void runActionCurrentParametersSelectionAndDebug()
    {
        using T=ap::StepType;using V=ap::VariableType;
        auto again=control(T::RunAction);
        again.parameters={{"operation","runCurrent"},{"arguments","$$write_to_vars=true&n={n}"},
            {"result","answer"},{"actionName","name"},{"debug","true"},{"isSuccess","ok"}};
        auto branch=control(T::If,"$= {n} > 0",{assign("n","$= {n}-1"),again,control(T::Return,"{answer}")});
        auto current=action({{"n",V::Integer,"3",{}},{"answer"},{"name"},{"ok",V::Boolean}},
                            {branch,control(T::Return,"{quicker_in_param}")});
        auto doc=ap::starterDocument();current.id=doc.actions.front().id;doc.actions[0]=current;
        auto bad=again;bad.parameters["wait"]="false";QVERIFY(!ap::validateStep(bad).isEmpty());
        bad.parameters.remove("result");QVERIFY(ap::validateStep(bad).isEmpty());
        QString error;ap::Document restored;QVERIFY2(ap::deserialize(ap::serialize(doc),restored,error),qPrintable(error));
        QVERIFY(restored==doc);
        ap::ActionRunner runner;runner.setActionCatalog([&]() -> const ap::Document& {return doc;});
        runner.setDebugMode(true,false);
        QSignalSpy done(&runner,&ap::ActionRunner::finished),ended(&runner,&ap::ActionRunner::invokedActionFinished);
        int logs=0;
        connect(&runner,&ap::ActionRunner::invokedDebugLog,this,[&](const ap::DebugLog& log){
            ++logs;QVERIFY(!log.records().isEmpty());QCOMPARE(log.records().first().type,T::If);
        });
        QVERIFY2(runner.start(current,0),qPrintable(ap::validateAction(current)));QVERIFY(done.wait(2000));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        QCOMPARE(runner.returnValue(),QString("write_to_vars=true&n=0"));
        QCOMPARE(runner.variables().value("n").toLongLong(),2LL);
        QCOMPARE(runner.variables().value("name").toString(),current.title);QVERIFY(runner.variables().value("ok").toBool());
        QCOMPARE(logs,3);QCOMPARE(ended.size(),3);QCOMPARE(runner.runningInstances(current.id),0);
        again.parameters["selector"]="{obsolete}";
        done.clear();QVERIFY(runner.startSelection(current,{again,control(T::Return,"{answer}")},{},{{"n",0}},0));
        QVERIFY(done.wait(2000));QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        QCOMPARE(logs,4);QCOMPARE(runner.returnValue(),QString("write_to_vars=true&n=0"));
        const auto& record=runner.debugLog().records().first();
        QVERIFY(record.summary.contains(QStringLiteral("运行当前动作")));QVERIFY(!record.summary.contains("obsolete"));
        QStringList labels;for(const auto& input:record.inputs)labels<<input.label;
        QVERIFY(!labels.contains(QStringLiteral("目标动作")));QVERIFY(labels.contains(QStringLiteral("命令参数")));
        QVERIFY(labels.contains(QStringLiteral("调试模式运行")));QVERIFY(!labels.contains(QStringLiteral("不显示提示消息")));
    }
    void runActionCurrentRecursionAndRecovery()
    {
        using T=ap::StepType;
        auto again=control(T::RunAction);again.parameters={{"operation","runCurrent"}};
        auto current=action({}, {again});
        ap::Document doc;doc.actions={current};
        ap::ActionRunner runner;runner.setActionCatalog([&]() -> const ap::Document& {return doc;});
        QSignalSpy done(&runner,&ap::ActionRunner::finished),ended(&runner,&ap::ActionRunner::invokedActionFinished);
        const auto run=[&]{done.clear();ended.clear();return runner.start(current,0) && done.wait(2000);};
        QVERIFY(run());QVERIFY(!done.first()[0].toBool());QCOMPARE(ended.size(),1);
        QVERIFY(done.first()[1].toString().contains(QStringLiteral("相同参数")));QCOMPARE(runner.runningInstances(current.id),0);
        current.steps[0].parameters["wait"]="false";doc.actions[0]=current;
        QVERIFY(run());QVERIFY(done.first()[0].toBool());QTRY_COMPARE(ended.size(),1);
        QVERIFY(!ended[0][1].toBool());QVERIFY(ended[0][2].toString().contains(QStringLiteral("相同参数")));
        QCOMPARE(runner.runningInstances(current.id),0);
        current.steps[0].parameters={{"operation","runCurrent"},{"arguments","$$x{quicker_in_param}"}};
        doc.actions[0]=current;QVERIFY(run());QVERIFY(!done.first()[0].toBool());
        QCOMPARE(ended.size(),16);QVERIFY(done.first()[1].toString().contains("16"));
        current.variables={{"ok",ap::VariableType::Boolean,"true",{}},{"error"}};
        again.parameters={{"operation","runCurrent"},{"stopIfFail","false"},{"isSuccess","ok"},{"errorMessage","error"}};
        current.steps={again,control(T::Return,"{error}")};doc.actions.clear();
        QVERIFY(run());QVERIFY(done.first()[0].toBool());QVERIFY(!runner.variables().value("ok").toBool());
        QVERIFY(runner.returnValue().contains(QStringLiteral("本地动作列表")));QVERIFY(ended.isEmpty());
    }
    void runActionStopOtherInstancesFromParallelBranch()
    {
        using T=ap::StepType;using V=ap::VariableType;
        auto other=action({}, {control(T::Wait,"60000")});
        auto launch=control(T::RunAction);launch.parameters={{"selector",other.id},{"wait","false"}};
        auto again=control(T::RunAction);again.parameters={{"operation","runCurrent"},{"wait","false"},{"arguments","background"}};
        auto stop=control(T::RunAction);stop.parameters={{"operation","stopOthers"},{"isSuccess","ok"},{"errorMessage","error"}};
        auto bad=stop;bad.parameters["actionName"]="name";QVERIFY(!ap::validateStep(bad).isEmpty());
        auto fork=control(T::Group,{}, {stop,control(T::Group,{}, {control(T::Wait,"35"),assign("kept","yes")})});
        fork.parameters["executionMode"]="parallel";
        auto current=action({{"ok",V::Boolean},{"error",V::Text,"old",{}},{"kept"},{"n",V::Integer}},
                            {control(T::Wait,"60000")});
        auto count=control(T::RunAction);count.parameters={{"operation","count"},{"selector",current.id},{"count","n"}};
        ap::Document doc;doc.actions={current,other};
        ap::ActionRunner runner;runner.setActionCatalog([&]() -> const ap::Document& {return doc;});
        QSignalSpy done(&runner,&ap::ActionRunner::finished),ended(&runner,&ap::ActionRunner::invokedActionFinished);
        current.steps={launch,again,again,count,control(T::Return,"{n}")};
        const auto run=[&]{done.clear();return runner.start(current,0) && done.wait(2000) && done[0][0].toBool();};
        QVERIFY(run());QCOMPARE(runner.returnValue(),QString("3"));QCOMPARE(runner.runningInstances(current.id),2);
        current.steps={fork,count,stop,control(T::Return,"{n}")};QVERIFY(run());
        QCOMPARE(runner.returnValue(),QString("1"));QCOMPARE(runner.variables().value("kept").toString(),QString("yes"));
        QVERIFY(runner.variables().value("ok").toBool());QVERIFY(runner.variables().value("error").toString().isEmpty());
        QCOMPARE(ended.size(),2);for(const auto& row:ended){QCOMPARE(row[0].toString(),current.id);QVERIFY(!row[1].toBool());}
        QCOMPARE(runner.runningInstances(other.id),1);QCOMPARE(runner.runningInstances(current.id),0);
        runner.cancel();QCOMPARE(ended.size(),3);QCOMPARE(runner.runningInstances(other.id),0);
    }
    void runActionStopWaitingAncestorPreservesCallerAndFreshRun()
    {
        using T=ap::StepType;
        auto again=control(T::RunAction);again.parameters={{"operation","runCurrent"},{"arguments","takeover"}};
        auto stop=control(T::RunAction);stop.parameters={{"operation","stopOthers"}};
        auto current=action({}, {stop,control(T::Wait,"60"),control(T::LoadPage,"survivor")});
        ap::Document doc;doc.actions={current};
        auto fork=control(T::Group,{}, {again,control(T::Wait,"60000")});fork.parameters["executionMode"]="parallel";
        current.steps={fork,control(T::LoadPage,"stale")};
        QStringList pages;
        ap::ActionRunner runner;runner.setActionCatalog([&]() -> const ap::Document& {return doc;});
        runner.setPageLoader([&](const QString& page,QString&){pages<<page;return true;});
        QSignalSpy done(&runner,&ap::ActionRunner::finished),ended(&runner,&ap::ActionRunner::invokedActionFinished);
        QVERIFY(runner.start(current,0));QVERIFY(done.wait(2000));QVERIFY(!done.first()[0].toBool());
        QVERIFY(runner.stoppedByPeer());QCOMPARE(runner.runningInstances(current.id),1);
        current.steps={control(T::Return,"new")};QVERIFY(runner.start(current,0));
        QVERIFY(done.wait(2000));QVERIFY(done.last()[0].toBool());QVERIFY(!runner.stoppedByPeer());
        QTRY_COMPARE_WITH_TIMEOUT(ended.size(),1,2000);QVERIFY(ended.first()[1].toBool());
        QCOMPARE(pages,QStringList{"survivor"});QCOMPARE(runner.returnValue(),QString("new"));
        QCOMPARE(done.size(),2);QCOMPARE(runner.runningInstances(current.id),0);
    }
    void runActionWaitAnyKeepsInstanceAndIsolatesState()
    {
        using T=ap::StepType;
        auto slow=control(T::Group,{}, {control(T::Wait,"120"),assign("late","child"),control(T::LoadPage,"{late}")});
        auto group=control(T::Group,{}, {slow,control(T::Comment,"first")});group.parameters["executionMode"]="waitAny";
        auto child=action({{"late",ap::VariableType::Text,"old",{},false,false,true}}, {group,control(T::Return,"ok")});
        auto run=control(T::RunAction);run.parameters={{"selector",child.id},{"result","reply"}};
        auto parent=action({{"late",ap::VariableType::Text,"parent",{}},{"reply"}}, {run,control(T::Return,"{reply}")});
        QTemporaryDir dir;QVERIFY(dir.isValid());ap::Document doc;doc.actions={parent,child};
        ap::ActionRunner runner;QVERIFY(runner.setStateDirectory(dir.path()));
        runner.setActionCatalog([&]() -> const ap::Document& {return doc;});
        QStringList pages;runner.setPageLoader([&](const QString& page,QString&){pages<<page;return true;});
        QSignalSpy done(&runner,&ap::ActionRunner::finished),ended(&runner,&ap::ActionRunner::invokedActionFinished);
        QVERIFY(runner.start(parent,0));QVERIFY(done.wait(2000));QVERIFY(done[0][0].toBool());
        QCOMPARE(runner.returnValue(),QString("ok"));QCOMPARE(ended.size(),1);QCOMPARE(runner.runningInstances(child.id),1);
        QTRY_COMPARE_WITH_TIMEOUT(runner.runningInstances(child.id),0,2000);
        QCOMPARE(pages,QStringList{"child"});QCOMPARE(runner.variables().value("late").toString(),QString("parent"));
        QString error,value;bool found=false;QVERIFY(runner.flushState(error));
        QVERIFY(ap::VariableStateStore(dir.path()).read(child.id,false,"$var:late",value,found,error));
        QVERIFY(found);QCOMPARE(value,QString("child"));QCOMPARE(ended.size(),1);
        QVERIFY(runner.start(parent,0));QVERIFY(done.wait(2000));QCOMPARE(runner.runningInstances(child.id),1);
        runner.cancel();QCOMPARE(runner.runningInstances(child.id),0);QTest::qWait(160);
        QCOMPARE(pages.size(),1);QCOMPARE(ended.size(),2);
    }
    void runActionRoundTripAndParameterValidation()
    {
        auto call=control(ap::StepType::RunAction);
        call.parameters={{"selector","{target}"},{"arguments","$$cmd={text}"},{"isSuccess","ok"},{"actionName","title"},{"result","result"}};
        auto doc=ap::starterDocument();auto& caller=doc.actions.first();
        caller.variables={{"target",ap::VariableType::Text,"abc",{}},{"text",ap::VariableType::Text,"x",{}},
            {"ok",ap::VariableType::Boolean,"false",{}},{"title",ap::VariableType::Text},{"result",ap::VariableType::Text}};
        caller.steps={call};
        QCOMPARE(ap::stepTypeCategory(call.type),QStringLiteral("程序流控制"));
        QCOMPARE(ap::stepTypeKey(call.type),QString("runAction"));
        QVERIFY(ap::validateAction(caller).isEmpty());
        QString error;ap::Document copy;QVERIFY2(ap::deserialize(ap::serialize(doc),copy,error),qPrintable(error));
        QVERIFY(copy==doc);QVERIFY(ap::stepUsesVariable(call,"target"));QVERIFY(ap::stepUsesVariable(call,"result"));
        QVERIFY(ap::renameWorkflowVariable(caller,{},"result","returned",error));
        QVERIFY(ap::renameWorkflowVariable(caller,{},"target","childId",error));
        QCOMPARE(caller.steps.front().parameters.value("result"),QString("returned"));
        QCOMPARE(caller.steps.front().parameters.value("selector"),QString("{childId}"));
        for(const auto& field:QMap<QString,QString>{{"selector","  "},{"operation","missing"},{"debug","ok"},
                {"wait","false"},{"actionName","result"},{"result","a b"}}.asKeyValueRange()){
            auto bad=call;bad.parameters[field.first]=field.second;
            QVERIFY2(!ap::validateStep(bad).isEmpty(),qPrintable(field.first));
        }
        call.parameters["result"]="missing";caller.steps={call};
        QVERIFY(!ap::validateAction(caller).isEmpty());
    }
    void runActionWaitsAndReturnsSeparateVariablesAndDebug()
    {
        auto child=action({{"n",ap::VariableType::Integer,"2",{}}},{assign("n","$= {n}+2"),control(ap::StepType::Return,"{quicker_in_param}")});
        child.title=QStringLiteral("子动作 A");
        auto run=control(ap::StepType::RunAction);run.parameters={{"selector","{target}"},{"arguments","{input}"},{"debug","true"},
            {"isSuccess","ok"},{"actionName","title"},{"result","answer"},{"errorMessage","reason"}};
        auto parent=action({{"n",ap::VariableType::Integer,"9",{}},{"target",ap::VariableType::Text,child.id,{}},
            {"input",ap::VariableType::Text,"  demo ?+%20 ",{}},{"ok",ap::VariableType::Boolean,"false",{}},
            {"title",ap::VariableType::Text},{"answer",ap::VariableType::Text,"no",{}},{"reason",ap::VariableType::Text,"old",{}}},
            {run,control(ap::StepType::Return,"{answer}")});
        ap::Document catalog;catalog.actions={parent,child};
        ap::ActionRunner runner;runner.setActionCatalog([&]() -> const ap::Document& {return catalog;});
        runner.setDebugMode(true,false);runner.setDebugProfile(ap::commandProfileKey("C:/demo.json"));
        QSignalSpy done(&runner,&ap::ActionRunner::finished),finished(&runner,&ap::ActionRunner::invokedActionFinished);
        QStringList html;
        connect(&runner,&ap::ActionRunner::invokedDebugLog,this,[&](const auto& log){html<<log.html();});
        QVERIFY(runner.start(parent,0));QVERIFY(done.wait(2000));QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        QCOMPARE(finished.size(),1);QCOMPARE(finished[0][0].toString(),child.id);
        QCOMPARE(runner.returnValue(),QString("  demo ?+%20 "));QCOMPARE(runner.variables().value("n").toLongLong(),9LL);
        QCOMPARE(runner.variables().value("title").toString(),child.title);QVERIFY(runner.variables().value("ok").toBool());
        QVERIFY(runner.variables().value("reason").toString().isEmpty());QCOMPARE(html.size(),1);
        QVERIFY(html.first().contains(child.id));QVERIFY(html.first().contains("actionpanel://debugstep/"));
        QCOMPARE(runner.debugLog().records().size(),2);
        QVERIFY(runner.debugLog().html().contains(QStringLiteral("[out] 动作输出=&gt;answer")));
        parent.steps[0].parameters["selector"]=child.title;parent.steps[0].parameters.remove("debug");
        parent.steps[0].parameters["arguments"]="write_to_vars=true&n=7";
        catalog.actions[1].steps.last().value="{n}";
        done.clear();QVERIFY(runner.start(parent,0));QVERIFY(done.wait(1500));QVERIFY(done.first()[0].toBool());
        QCOMPARE(runner.returnValue(),QString("9"));QCOMPARE(html.size(),1);
        QCOMPARE(runner.runningInstances(child.id),0);
    }
    void runActionFailureAndAtomicOutputs()
    {
        auto child=action({}, {control(ap::StepType::Return,"not numeric")});child.title="Same";
        auto another=child;another.id=ap::newId();
        auto call=control(ap::StepType::RunAction);call.parameters={{"selector","Same"},{"stopIfFail","false"},
            {"isSuccess","ok"},{"actionName","title"},{"result","number"},{"errorMessage","reason"}};
        auto parent=action({{"ok",ap::VariableType::Boolean,"true",{}},{"title",ap::VariableType::Text,"old",{}},
            {"number",ap::VariableType::Integer,"6",{}},{"reason",ap::VariableType::Text,"keep",{}}},
            {call,control(ap::StepType::Return,"after")});
        ap::Document doc;doc.actions={child,another,parent};
        ap::ActionRunner runner;runner.setActionCatalog([&]() -> const ap::Document& {return doc;});
        runner.setDebugMode(true,false);
        QSignalSpy done(&runner,&ap::ActionRunner::finished),children(&runner,&ap::ActionRunner::invokedActionFinished);
        const auto run=[&]{done.clear();return runner.start(parent,0) && done.wait(1500);};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QVERIFY(!runner.variables().value("ok").toBool());
        QVERIFY(runner.variables().value("reason").toString().contains(QStringLiteral("重复")));
        QCOMPARE(runner.variables().value("title").toString(),QString("old"));QVERIFY(children.isEmpty());
        QCOMPARE(runner.debugLog().records().first().status,QString("error"));
        auto& params=parent.steps[0].parameters;params["selector"]="missing";params["stopIfFail"]="true";
        QVERIFY(run());QVERIFY(!done[0][0].toBool());QVERIFY(!runner.variables().value("ok").toBool());
        QCOMPARE(runner.variables().value("number").toLongLong(),6LL);
        params["selector"]=child.id;params["stopIfFail"]="false";
        QVERIFY(run());QVERIFY(!done[0][0].toBool());QCOMPARE(children.size(),1);
        QCOMPARE(runner.variables().value("title").toString(),QString("old"));
        QCOMPARE(runner.variables().value("reason").toString(),QString("keep"));
        QCOMPARE(runner.variables().value("number").toLongLong(),6LL);
        params["selector"]=parent.id;QVERIFY(run());QVERIFY(done[0][0].toBool());
        QVERIFY(runner.variables().value("reason").toString().contains(QStringLiteral("循环调用")));
        params["selector"]=child.id;doc.actions[0].steps={assign("missing","0")};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QVERIFY(!runner.variables().value("ok").toBool());
        QCOMPARE(runner.returnValue(),QString("after"));QCOMPARE(children.size(),1);
        doc.actions[0].steps={assign("n","oops")};doc.actions[0].variables={{"n",ap::VariableType::Integer,"0",{}}};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(children.size(),2);
        QVERIFY(!runner.variables().value("ok").toBool());QVERIFY(!runner.variables().value("reason").toString().isEmpty());
    }
    void runActionDetachedInstancesCountStopAndCancel()
    {
        auto child=action({}, {control(ap::StepType::Wait,"60000")});child.title="wait";
        auto launch=control(ap::StepType::RunAction);launch.parameters={{"selector",child.id},{"wait","false"},{"isSuccess","ok"}};
        auto count=control(ap::StepType::RunAction);count.parameters={{"operation","count"},{"selector","wait"},{"count","n"}};
        auto stop=control(ap::StepType::RunAction);stop.parameters={{"operation","stop"},{"selector",child.id},{"isSuccess","ok"}};
        auto parent=action({{"ok",ap::VariableType::Boolean,"false",{}},{"n",ap::VariableType::Integer,"0",{}}},
            {launch,launch,count,control(ap::StepType::Return,"{n}")});
        ap::Document doc;doc.actions={parent,child};
        ap::ActionRunner runner;runner.setActionCatalog([&]() -> const ap::Document& {return doc;});
        QSignalSpy done(&runner,&ap::ActionRunner::finished),ended(&runner,&ap::ActionRunner::invokedActionFinished),
            stopped(&runner,&ap::ActionRunner::actionStopped);
        const auto run=[&]{done.clear();return runner.start(parent,0) && done.wait(2000) && done[0][0].toBool();};
        QVERIFY(run());QCOMPARE(runner.returnValue(),QString("2"));QCOMPARE(runner.runningInstances(child.id),2);
        QString error;QVERIFY(!runner.clearActionData(child.id,error));QVERIFY(!runner.setStateDirectory("other"));
        parent.steps={stop,count};QVERIFY(run());QCOMPARE(runner.runningInstances(child.id),0);
        QCOMPARE(runner.variables().value("n").toLongLong(),0LL);QVERIFY(runner.variables().value("ok").toBool());
        QCOMPARE(ended.size(),2);QCOMPARE(stopped.size(),1);
        stop.parameters["silent"]="true";parent.steps={launch,stop};QVERIFY(run());QCOMPARE(stopped.size(),1);
        parent.steps={launch};QVERIFY(run());QCOMPARE(runner.runningInstances(child.id),1);
        runner.cancel();QCOMPARE(runner.runningInstances(child.id),0);
        launch.parameters["wait"]="true";parent.steps={launch};done.clear();QVERIFY(runner.start(parent,0));
        QTRY_COMPARE(runner.runningInstances(child.id),1);QVERIFY(runner.busy());runner.cancel();
        QCOMPARE(runner.runningInstances(child.id),0);QCOMPARE(done.size(),1);QVERIFY(!done[0][0].toBool());
        parent.steps={control(ap::StepType::Return,"fresh")};QVERIFY(run());QCOMPARE(runner.returnValue(),QString("fresh"));
        QCOMPARE(done.size(),1);
    }
    void runActionNestedStateLoopAndPublicLibrary()
    {
        QTemporaryDir dir;QVERIFY(dir.isValid());
        auto run=control(ap::StepType::RunAction);run.parameters={{"selector","child"},{"result","text"}};
        auto parent=action({{"text",ap::VariableType::Text}}, {run,control(ap::StepType::Return,"{text}")});parent.title="parent";
        auto child=parent;child.id=ap::newId();child.title="child";child.steps[0].parameters["selector"]="leaf";
        auto leaf=action({{"n",ap::VariableType::Integer,"0",{},false,false,true}},
                         {assign("n","$= {n}+1"),control(ap::StepType::CallSubprogram,ap::publicTarget("shared")),control(ap::StepType::Return,"{n}")});
        leaf.title="leaf";ap::Document doc;doc.actions={parent,child,leaf};
        doc.publicSubprograms={{"shared",{control(ap::StepType::Comment,"done")},{}}};
        ap::ActionRunner runner;QVERIFY(runner.setStateDirectory(dir.path()));
        runner.setActionCatalog([&]() -> const ap::Document& {return doc;});
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        const auto runParent=[&]{done.clear();return runner.start(parent,0) && done.wait(2000);};
        QVERIFY(runParent());QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));QCOMPARE(runner.returnValue(),QString("1"));
        QVERIFY(runParent());QCOMPARE(runner.returnValue(),QString("2"));
        doc.actions[1].steps[0].parameters["selector"]=parent.id;
        QVERIFY(runParent());QVERIFY(!done[0][0].toBool());QVERIFY(done[0][1].toString().contains(QStringLiteral("循环调用")));
        QCOMPARE(runner.runningInstances(child.id),0);QCOMPARE(runner.runningInstances(parent.id),0);
    }
    void runnerSharesPendingStateAcrossActionsAndClearDoesNotResurrectIt()
    {
        QTemporaryDir folder;ap::VariableStateStore disk(folder.path());QString error,value;bool found=false;
        auto write=control(ap::StepType::StateStorage);write.parameters={{"operation","writeGlobal"},{"key","shared"},{"value","pending"}};
        auto test=action({{"n",ap::VariableType::Integer,"0",{},false,false,true}},{assign("n","$= n+1"),write,control(ap::StepType::Return,"{n}")});
        ap::ActionRunner runner;QVERIFY(runner.setStateDirectory(folder.path()));QSignalSpy done(&runner,&ap::ActionRunner::finished);
        const auto run=[&](const ap::Action& next){done.clear();return runner.start(next,0)&&done.wait(1000)&&done[0][0].toBool();};
        QVERIFY(run(test));QCOMPARE(runner.returnValue(),QString("1"));QVERIFY(!QFile::exists(disk.filePath(test.id)));
        QVERIFY(run(test));QCOMPARE(runner.returnValue(),QString("2"));QVERIFY(!QFile::exists(disk.filePath(test.id)));
        auto read=control(ap::StepType::StateStorage);read.parameters={{"operation","readGlobal"},{"key","shared"},{"result","text"}};
        auto other=action({{"text",ap::VariableType::Text,"",{}}},{read,control(ap::StepType::Return,"{text}")});
        QVERIFY(run(other));QCOMPARE(runner.returnValue(),QString("pending"));QVERIFY(!QFile::exists(disk.globalFilePath()));
        QLockFile lock(disk.filePath(test.id)+".lock");QVERIFY(lock.tryLock());QVERIFY(!runner.clearActionData(test.id,error));lock.unlock();
        QVERIFY(run(test));QCOMPARE(runner.returnValue(),QString("3"));
        QVERIFY(runner.clearActionData(test.id,error));QVERIFY(runner.flushState(error));QVERIFY(!QFile::exists(disk.filePath(test.id)));
        QVERIFY(disk.read(other.id,true,"shared",value,found,error));QCOMPARE(value,QString("pending"));
        QVERIFY(run(test));QCOMPARE(runner.returnValue(),QString("1"));
        QVERIFY(runner.flushActionState(test.id,error));QVERIFY(disk.read(test.id,false,"$var:n",value,found,error));QCOMPARE(value,QString("1"));
        auto waiting=test;waiting.steps={assign("n","2"),control(ap::StepType::Wait,"60000")};done.clear();QVERIFY(runner.start(waiting,0));QTRY_COMPARE(runner.variables().value("n").toLongLong(),2LL);
        QVERIFY(!runner.clearActionData(test.id,error));QVERIFY(!runner.setStateDirectory(folder.filePath("other")));runner.cancel();
        QVERIFY(runner.clearActionData(test.id,error));QVERIFY(runner.flushState(error));QVERIFY(!QFile::exists(disk.filePath(test.id)));
    }
    void runnerDestructionFlushesAndDirectoryChangePreservesPendingOnFailure()
    {
        QTemporaryDir folder;ap::VariableStateStore disk(folder.path());QString error,value;bool found=false;
        auto test=action({{"n",ap::VariableType::Integer,"0",{},false,false,true}},{assign("n","$= n+1"),control(ap::StepType::Return,"{n}")});
        {ap::ActionRunner runner;runner.setStateDirectory(folder.path());QSignalSpy done(&runner,&ap::ActionRunner::finished),failed(&runner,&ap::ActionRunner::stateFlushFailed);
            QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QVERIFY(!QFile::exists(disk.filePath(test.id)));
            QLockFile lock(disk.filePath(test.id)+".lock");QVERIFY(lock.tryLock());QVERIFY(!runner.setStateDirectory(folder.filePath("other")));QCOMPARE(failed.size(),1);lock.unlock();
            done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QCOMPARE(runner.returnValue(),QString("2"));
        }
        QVERIFY(disk.read(test.id,false,"$var:n",value,found,error));QCOMPARE(value,QString("2"));
        ap::ActionRunner restarted;restarted.setStateDirectory(folder.path());QSignalSpy done(&restarted,&ap::ActionRunner::finished);
        QVERIFY(restarted.start(test,0));QVERIFY(done.wait(1000));QCOMPARE(restarted.returnValue(),QString("3"));
    }
    void variableOutputsPersistBeforeCompletionWithoutSavingUntouchedParameterValues()
    {
        QTemporaryDir folder;ap::VariableStateStore store(folder.path());QString error,value;bool found=false;
        auto test=action({{"n",ap::VariableType::Integer,"0",{},false,false,true},{"untouched",ap::VariableType::Integer,"1",{},false,false,true}},
            {assign("n","7"),control(ap::StepType::Wait,"60000")});
        QVERIFY(store.write(test.id,false,"$var:untouched","3",error));
        ap::ActionRunner runner;runner.setStateDirectory(folder.path());QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0,"write_to_vars=true&untouched=99"));QTRY_COMPARE(runner.variables().value("n").toLongLong(),7LL);
        QVERIFY(runner.busy());QVERIFY(done.isEmpty());QVERIFY(runner.flushState(error));QVERIFY(store.read(test.id,false,"$var:n",value,found,error));QVERIFY(found);QCOMPARE(value,QString("7"));
        QVERIFY(runner.flushState(error));QVERIFY(store.read(test.id,false,"$var:untouched",value,found,error));QCOMPARE(value,QString("3"));
        runner.cancel();QVERIFY(!done[0][0].toBool());
        // A same-value output must still replace an explicit manual write to its state key.
        auto write=control(ap::StepType::StateStorage);write.parameters={{"operation","writeAction"},{"key","$var:n"},{"value","8"}};
        auto fail=control(ap::StepType::Return,"expected");fail.parameters={{"markError","true"}};
        test.steps={write,assign("n","7"),fail};done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());
        QVERIFY(runner.flushState(error));QVERIFY(store.read(test.id,false,"$var:n",value,found,error));QCOMPARE(value,QString("7"));
        test.steps={fail};done.clear();QVERIFY(runner.start(test,0,"write_to_vars=true&n=200"));QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());
        QVERIFY(runner.flushState(error));QVERIFY(store.read(test.id,false,"$var:n",value,found,error));QCOMPARE(value,QString("7"));
    }
    void dataModuleStateOutputsAndCollectionMutationsCommitOnlyAfterAllConversionsSucceed()
    {
        QTemporaryDir folder;ap::VariableStateStore store(folder.path());QString error;
        auto read=control(ap::StepType::StateStorage);read.parameters={{"key","missing"},{"default","12"},{"result","n"},{"empty","empty"},{"success","ok"}};
        auto add=control(ap::StepType::ListOperation);add.parameters={{"list","items"},{"operation","add"},{"value","tail"},{"result","items"}};
        auto set=control(ap::StepType::DictionaryOperation);set.parameters={{"dictionary","map"},{"operation","set"},{"key","key"},{"value","42"}};
        auto date=control(ap::StepType::GetDateTime);date.parameters={{"source","text"},{"input","2024-02-29T00:00:00Z"},{"utc","true"},{"result","date"}};
        auto fail=control(ap::StepType::Return,"expected");fail.parameters={{"markError","true"}};
        auto test=action({{"n",ap::VariableType::Integer,"0",{},false,false,true},{"empty",ap::VariableType::Boolean,"true",{},false,false,true},
            {"ok",ap::VariableType::Boolean,"false",{},false,false,true},{"items",ap::VariableType::List,"seed",{},false,false,true},
            {"map",ap::VariableType::Dictionary,"",{},false,false,true},{"date",ap::VariableType::DateTime,"2024-01-01T00:00:00Z",{},false,false,true},
            {"bad",ap::VariableType::List,"keep",{}}},{read,add,set,date,fail});
        ap::ActionRunner runner;runner.setStateDirectory(folder.path());QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());
        ap::ExecutionContext restored;QVERIFY(restored.initialize(test.variables,error));QVERIFY(runner.flushState(error));QVERIFY(store.load(test,restored,error));
        QCOMPARE(restored.values().value("n").toLongLong(),12LL);QVERIFY(!restored.values().value("empty").toBool());QVERIFY(restored.values().value("ok").toBool());
        QCOMPARE(restored.values().value("items").toList(),QVariantList({QString("seed"),QString("tail")}));
        QCOMPARE(restored.values().value("map").toMap().value("key").toString(),QString("42"));QCOMPARE(restored.values().value("date").toDateTime().date(),QDate(2024,2,29));
        QFile file(store.filePath(test.id));QVERIFY(file.open(QIODevice::ReadOnly));const auto before=file.readAll();file.close();
        // First output and collection mutation succeed internally; a later invalid output rejects the whole step.
        add.parameters["count"]="bad";test.steps={add};done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());
        QCOMPARE(runner.variables().value("items"),restored.values().value("items"));QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),before);file.close();
        read.parameters["default"]="33";read.parameters["empty"]="bad";test.steps={read};done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());
        QCOMPARE(runner.variables().value("n").toLongLong(),12LL);QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),before);
    }
    void subprogramOutputsPersistOnlyMappedCallerVariablesAndRejectPartialMappings()
    {
        QTemporaryDir folder;ap::VariableStateStore store(folder.path());QString error,value;bool found=false;
        auto call=control(ap::StepType::CallSubprogram,"child");call.outputs={{"n","n"}};
        auto fail=control(ap::StepType::Return,"expected");fail.parameters={{"markError","true"}};
        auto test=action({{"n",ap::VariableType::Integer,"1",{},false,false,true},{"bad",ap::VariableType::Integer,"2",{},false,false,true}}, {assign("n","1"),call,fail});
        test.subprograms={{"child",{assign("n","9"),control(ap::StepType::Wait,"60000")},{{"n",ap::VariableType::Integer,"0",{},false,true}}}};
        ap::ActionRunner runner;runner.setStateDirectory(folder.path());QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0));QTRY_VERIFY(runner.activeScope()=="child"&&runner.variables().value("n").toLongLong()==9LL);
        QVERIFY(runner.flushState(error));QVERIFY(store.read(test.id,false,"$var:n",value,found,error));QCOMPARE(value,QString("1"));runner.cancel();
        test.subprograms[0].steps={assign("n","9")};done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());
        QVERIFY(runner.flushState(error));QVERIFY(store.read(test.id,false,"$var:n",value,found,error));QCOMPARE(value,QString("9"));
        test.subprograms[0].variables.append({"z",ap::VariableType::Text,"bad",{},false,true});
        call.outputs={{"n","n"},{"z","bad"}};call.parameters={{"stopOnError","false"}};test.steps={call,fail};test.subprograms[0].steps={assign("n","33")};
        done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());
        QCOMPARE(runner.variables().value("n").toLongLong(),9LL);QVERIFY(runner.flushState(error));QVERIFY(store.read(test.id,false,"$var:n",value,found,error));QCOMPARE(value,QString("9"));
        QVERIFY(runner.flushState(error));QVERIFY(store.read(test.id,false,"$var:bad",value,found,error));QVERIFY(!found);
    }
    void loopStateOutputsAreAtomicAndPersistenceFailureKeepsCurrentVariables()
    {
        QTemporaryDir folder;ap::VariableStateStore store(folder.path());QString error,value;bool found=false;
        auto fail=control(ap::StepType::Return,"expected");fail.parameters={{"markError","true"}};
        auto repeat=control(ap::StepType::Repeat,"2",{fail});repeat.output="index";repeat.workingDirectory="5";
        auto test=action({{"index",ap::VariableType::Integer,"0",{},false,false,true},{"item",ap::VariableType::Text,"old",{},false,false,true},
            {"bad",ap::VariableType::List,"seed",{}}},{repeat});
        ap::ActionRunner runner;runner.setStateDirectory(folder.path());QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());
        QVERIFY(runner.flushState(error));QVERIFY(store.read(test.id,false,"$var:index",value,found,error));QCOMPARE(value,QString("5"));
        auto each=control(ap::StepType::Each,"json:[\"new\"]",{fail});each.output="item";each.secondaryOutput="bad";test.steps={each};
        done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());QCOMPARE(runner.variables().value("item").toString(),QString("old"));
        QVERIFY(runner.flushState(error));QVERIFY(store.read(test.id,false,"$var:item",value,found,error));QVERIFY(!found);
        each.secondaryOutput="index";test.steps={each};done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());
        QVERIFY(runner.flushState(error));QVERIFY(store.read(test.id,false,"$var:item",value,found,error));QCOMPARE(value,QString("new"));QVERIFY(runner.flushState(error));QVERIFY(store.read(test.id,false,"$var:index",value,found,error));QCOMPARE(value,QString("0"));
        test.steps={assign("index","20")};runner.setDebugMode(true);QSignalSpy paused(&runner,&ap::ActionRunner::debugPaused);done.clear();
        QVERIFY(runner.start(test,0));QVERIFY(paused.wait(1000));QFile file(store.filePath(test.id));QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write("{broken");file.close();
        runner.resume();QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("index").toLongLong(),20LL);
        QVERIFY(!runner.flushState(error));QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),QByteArray("{broken"));file.close();
        QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write("{}");file.close();QVERIFY(runner.flushState(error));
    }
    void extraMenuSubprogramDebugAndClearActionData()
    {
        using T=ap::StepType;
        QTemporaryDir dir;QVERIFY(dir.isValid());
        auto set=control(T::StateStorage);set.parameters={{"operation","setExtraMenu"},{"extraMenu","{local}"},{"success","ok"},
            {"key","unused-key"},{"badgeText","unused-badge"}};
        auto item=action({}, {control(T::CallSubprogram,"edit")});
        item.contextMenu="Fixed|_fixed";
        item.subprograms={{"edit",{set},{{"local",ap::VariableType::Text,"Tools\n  Paste|_paste",{}},{"ok",ap::VariableType::Boolean}}}};
        ap::ActionRunner runner;QVERIFY(runner.setStateDirectory(dir.path()));runner.setDebugMode(true,false);
        QSignalSpy done(&runner,&ap::ActionRunner::finished),changed(&runner,&ap::ActionRunner::adornmentChanged);
        QVERIFY2(runner.start(item,0),qPrintable(ap::validateAction(item)));QVERIFY(done.wait(1500));
        QVERIFY2(done.first()[0].toBool(),qPrintable(done.first()[1].toString()));QCOMPARE(changed.size(),1);
        QCOMPARE(changed.first()[0].toString(),item.id);
        const auto stored=changed.first()[1].value<ap::ActionAdornment>();
        QCOMPARE(stored.extraMenu,QString("Tools\n  Paste|_paste"));QVERIFY(stored.text.isEmpty());
        const auto& trace=runner.debugLog().records().last();
        QCOMPARE(trace.type,T::StateStorage);QVERIFY(trace.summary.contains(QStringLiteral("设置附加的右键菜单项")));
        QStringList names;for(const auto& input:trace.inputs)names<<input.label;
        QVERIFY(names.contains(QStringLiteral("附加的右键菜单项")));QVERIFY(!names.contains(QStringLiteral("名称 / 键")));
        QVERIFY(!names.contains(QStringLiteral("徽标文字")));QCOMPARE(trace.outputs.size(),1);QVERIFY(trace.outputs.first().committed);
        QString error;ap::AdornmentStore state(dir.path());ap::ActionAdornment temp;QMap<QString,ap::ActionAdornment> entries;
        QVERIFY(state.setExtraMenu("another","Click|x",temp,error));QVERIFY(runner.clearActionData(item.id,error));
        QVERIFY(state.load(entries,error));QVERIFY(!entries.contains(item.id));QCOMPARE(entries["another"].extraMenu,QString("Click|x"));
        QCOMPARE(item.contextMenu,QString("Fixed|_fixed"));
    }
    void badgeChangesRemainAfterLaterFailureAndUseRootActionIdFromSubprogram()
    {
        QTemporaryDir folder;ap::ActionRunner runner;runner.setStateDirectory(folder.path());QSignalSpy done(&runner,&ap::ActionRunner::finished),changed(&runner,&ap::ActionRunner::adornmentChanged);
        auto text=control(ap::StepType::StateStorage);text.parameters={{"operation","setBadgeText"},{"badgeText","{local}"},{"badgeBackground","#123456"}};
        auto icon=control(ap::StepType::StateStorage);icon.parameters={{"operation","setBadgeIcon"},{"badgeIcon","fa:check:#00ff00"}};
        auto stop=control(ap::StepType::Return,"expected");stop.parameters={{"markError","true"}};
        auto test=action({}, {control(ap::StepType::CallSubprogram,"badge"),stop});test.subprograms={{"badge",{text,icon},{{"local",ap::VariableType::Text,"ON",{}}}}};
        QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());QCOMPARE(changed.size(),2);QCOMPARE(changed[0][0].toString(),test.id);
        QMap<QString,ap::ActionAdornment> loaded;QString error;QVERIFY(ap::AdornmentStore(folder.path()).load(loaded,error));QCOMPARE(loaded.value(test.id).text,QString("ON"));QCOMPARE(loaded.value(test.id).icon,QString("fa:check:#00ff00"));
        test.steps={text};test.variables={{"local",ap::VariableType::Text,"OFF",{}}};
        QVERIFY(ap::renameWorkflowVariable(test,{},"local","label",error));QCOMPARE(test.steps[0].parameters.value("badgeText"),QString("{label}"));
        done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(changed.size(),3);
        QVERIFY(ap::AdornmentStore(folder.path()).load(loaded,error));QCOMPARE(loaded.value(test.id).text,QString("OFF"));
    }
    void stateModuleRunsInSubprogramSharesGlobalAndRetainsExplicitWritesOnFailure()
    {
        QTemporaryDir folder;ap::ActionRunner runner;runner.setStateDirectory(folder.path());QSignalSpy done(&runner,&ap::ActionRunner::finished);
        const auto state=[](const QString& operation,const QString& key,const QString& value,const QString& output={}){
            auto step=control(ap::StepType::StateStorage);step.parameters={{"operation",operation},{"key",key}};
            step.parameters.insert(operation.startsWith("write")?"value":"default",value);if(!output.isEmpty())step.parameters.insert("result",output);return step;};
        auto test=action({{"n",ap::VariableType::Integer,"0",{},false,false,true}},{});
        auto call=control(ap::StepType::CallSubprogram,"save");call.outputs={{"local","n"}};
        test.subprograms={{"save",{state("writeAction","manual","41"),state("writeGlobal","shared","42"),state("readAction","manual","","local")},
            {{"local",ap::VariableType::Integer,"0",{},false,true}}}};
        test.steps={call,control(ap::StepType::Return,"{n}")};QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));QVERIFY(done.wait(1000));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));QCOMPARE(runner.returnValue(),QString("41"));
        ap::VariableStateStore store(folder.path());QString error,value;bool found=false;
        QVERIFY(runner.flushState(error));QVERIFY(store.read(test.id,false,"manual",value,found,error));QVERIFY(found);QCOMPARE(value,QString("41"));
        QVERIFY(runner.flushState(error));QVERIFY(store.read(test.id,false,"$var:n",value,found,error));QVERIFY(found);QCOMPARE(value,QString("41"));
        auto other=action({{"n",ap::VariableType::Integer,"0",{}}},{state("readGlobal","shared","0","n"),control(ap::StepType::Return,"{n}")});
        done.clear();QVERIFY(runner.start(other,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.returnValue(),QString("42"));
        other.steps={state("readAction","manual","7","n"),control(ap::StepType::Return,"{n}")};
        done.clear();QVERIFY(runner.start(other,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.returnValue(),QString("7"));
        auto fail=control(ap::StepType::Return,"expected");fail.parameters={{"markError","true"}};
        test.steps={state("writeAction","manual","persisted"),assign("n","99"),fail};
        done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());
        QVERIFY(runner.flushState(error));QVERIFY(store.read(test.id,false,"manual",value,found,error));QCOMPARE(value,QString("persisted"));
        QVERIFY(runner.flushState(error));QVERIFY(store.read(test.id,false,"$var:n",value,found,error));QCOMPARE(value,QString("99"));
        auto reference=state("writeAction","{n}","$$value={n}");reference.parameters["success"]="n";test.steps={reference};
        QVERIFY(ap::stepUsesVariable(reference,"n"));QVERIFY(ap::renameWorkflowVariable(test,{},"n","count",error));
        QCOMPARE(test.steps[0].parameters.value("key"),QString("{count}"));QCOMPARE(test.steps[0].parameters.value("value"),QString("$$value={count}"));QCOMPARE(test.steps[0].parameters.value("success"),QString("count"));
        auto doc=ap::starterDocument();test.id=doc.actions[0].id;doc.actions[0]=test;ap::Document restored;QVERIFY2(ap::deserialize(ap::serialize(doc),restored,error),qPrintable(error));QVERIFY(restored==doc);
    }
    void stateModuleInputDialogAcceptCancelAndRunnerCancellation()
    {
        QTemporaryDir folder;ap::ActionRunner runner;runner.setStateDirectory(folder.path());QSignalSpy done(&runner,&ap::ActionRunner::finished);
        auto read=control(ap::StepType::StateStorage);read.parameters={{"key","path"},{"prompt","true"},{"title","State setting"},{"result","text"}};
        auto test=action({{"text",ap::VariableType::Text,"keep",{}}},{read,control(ap::StepType::Return,"{text}")});
        bool observed=false;QTimer::singleShot(30,[&]{auto* dialog=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());if(!dialog)return;
            observed=true;QCOMPARE(dialog->windowTitle(),QString("State setting"));dialog->setTextValue("saved-input");dialog->accept();});
        QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(observed);QVERIFY(done[0][0].toBool());QCOMPARE(runner.returnValue(),QString("saved-input"));
        ap::VariableStateStore store(folder.path());QString error,value;bool found=false;QVERIFY(runner.flushState(error));QVERIFY(store.read(test.id,false,"path",value,found,error));QVERIFY(found);QCOMPARE(value,QString("saved-input"));
        test.steps[0].parameters["key"]="cancelled";observed=false;done.clear();
        QTimer::singleShot(30,[&]{if(auto* dialog=qobject_cast<QInputDialog*>(QApplication::activeModalWidget())){observed=true;dialog->reject();}});
        QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(observed);QVERIFY(!done[0][0].toBool());QCOMPARE(runner.variables().value("text").toString(),QString("keep"));
        QVERIFY(runner.flushState(error));QVERIFY(store.read(test.id,false,"cancelled",value,found,error));QVERIFY(!found);
        observed=false;done.clear();QTimer::singleShot(30,[&]{if(qobject_cast<QInputDialog*>(QApplication::activeModalWidget())){observed=true;runner.cancel();}});
        QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QCoreApplication::processEvents();QVERIFY(observed);QCOMPARE(done.size(),1);QVERIFY(!done[0][0].toBool());QVERIFY(!runner.busy());
        QCOMPARE(runner.variables().value("text").toString(),QString("keep"));QVERIFY(runner.flushState(error));QVERIFY(store.read(test.id,false,"cancelled",value,found,error));QVERIFY(!found);
        test.steps={control(ap::StepType::Return,"recovered")};done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.returnValue(),QString("recovered"));
    }
    void variableStateRoundTripsTypedValuesAndRejectsCorruptionAtomically()
    {
        QTemporaryDir folder;QVERIFY(folder.isValid());ap::VariableStateStore store(folder.path());QString error;
        auto test=action({{"n",ap::VariableType::Integer,"1",{},false,false,true},
            {"text",ap::VariableType::Text,"default",{},false,false,true},
            {"yes",ap::VariableType::Boolean,"false",{},false,false,true},
            {"date",ap::VariableType::DateTime,"2024-01-01T00:00:00Z",{},false,false,true},
            {"list",ap::VariableType::List,"",{},false,false,true},
            {"map",ap::VariableType::Dictionary,"",{},false,false,true}}, {control(ap::StepType::Return)});
        test.id="../untrusted/action";ap::ExecutionContext context;QVERIFY(context.initialize(test.variables,error));
        QVERIFY(context.assign("n",42,error));QVERIFY(context.assign("text",QStringLiteral("多行\n{literal}"),error));
        QVERIFY(context.assign("yes",true,error));QVERIFY(context.assign("date",QString("2024-02-29T12:34:56.123+02:00"),error));
        QVERIFY(context.assign("list",QVariantList{QString("a\nb"),QString("x"),42},error));
        QVERIFY(context.assign("map",QVariantMap{{"nested",QVariantList{1,true}},{"text",QString("value")}},error));
        const auto saved=context.values();QVERIFY2(store.save(test,context,error),qPrintable(error));
        const auto path=store.filePath(test.id);QCOMPARE(QFileInfo(path).absolutePath(),folder.path());
        ap::ExecutionContext restored;QVERIFY(restored.initialize(test.variables,error));QVERIFY(store.load(test,restored,error));QCOMPARE(restored.values(),saved);
        QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));const auto bytes=file.readAll();file.close();
        auto state=QJsonDocument::fromJson(bytes).object();QCOMPARE(state.value("$var:n").toString(),QString("42"));
        state.insert("other-module-key","keep");QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write(QJsonDocument(state).toJson());file.close();
        QVERIFY(store.save(test,context,error));QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(QJsonDocument::fromJson(file.readAll()).object().value("other-module-key").toString(),QString("keep"));file.close();
        for(const auto& bad:QVector<QByteArray>{QByteArray("broken"),QByteArray("{\"$var:n\":false}"),QByteArray("{\"$var:n\":\"broken\"}"),QByteArray("{\"$var:n\":\"2\",\"$var:list\":\"{}\"}")}){
            QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write(bad);file.close();
            QVERIFY(!store.load(test,restored,error));QVERIFY(!error.isEmpty());QCOMPARE(restored.values(),saved);
        }
        QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write("broken");file.close();
        QVERIFY(!store.save(test,context,error));QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),QByteArray("broken"));file.close();
    }
    void variableStateRunnerPersistsOutputsAndKeepsSelectionsAndActionsIsolated()
    {
        QTemporaryDir folder;QVERIFY(folder.isValid());QString error;ap::ActionRunner runner;runner.setStateDirectory(folder.path());QSignalSpy done(&runner,&ap::ActionRunner::finished);
        auto test=action({{"n",ap::VariableType::Integer,"0",{},false,false,true}},
            {assign("n","$= n+1"),control(ap::StepType::Return,"{n}")});
        const auto run=[&](const ap::Action& value){done.clear();if(!runner.start(value,0))return false;return done.wait(1000)&&done[0][0].toBool();};
        QVERIFY(run(test));QCOMPARE(runner.returnValue(),QString("1"));QVERIFY(run(test));QCOMPARE(runner.returnValue(),QString("2"));
        QVERIFY(runner.flushState(error));ap::ActionRunner restarted;restarted.setStateDirectory(folder.path());QSignalSpy restartDone(&restarted,&ap::ActionRunner::finished);
        QVERIFY(restarted.start(test,0));QVERIFY(restartDone.wait(1000));QVERIFY(restartDone[0][0].toBool());QCOMPARE(restarted.returnValue(),QString("3"));
        auto failed=test;failed.steps={assign("n","99"),assign("n","$= 1/0")};QVERIFY(!run(failed));QVERIFY(run(test));QCOMPARE(runner.returnValue(),QString("100"));
        auto cancelled=test;cancelled.steps={assign("n","99"),control(ap::StepType::Wait,"10000")};done.clear();QVERIFY(runner.start(cancelled,0));
        QTRY_COMPARE_WITH_TIMEOUT(runner.variables().value("n").toLongLong(),99LL,500);runner.cancel();QCOMPARE(done.size(),1);QVERIFY(!done[0][0].toBool());
        done.clear();QVERIFY(runner.startSelection(test,test.steps,{},{{"n",100}},0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.returnValue(),QString("101"));
        QVERIFY(run(test));QCOMPARE(runner.returnValue(),QString("100"));
        auto other=test;other.id=ap::newId();QVERIFY(run(other));QCOMPARE(runner.returnValue(),QString("1"));
        done.clear();QVERIFY(runner.start(test,0,"write_to_vars=true&n=20"));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.returnValue(),QString("21"));
        auto renamed=test;QVERIFY(ap::renameWorkflowVariable(renamed,{},"n","newName",error));QVERIFY(run(renamed));QCOMPARE(runner.returnValue(),QString("1"));
        QVERIFY(run(test));QCOMPARE(runner.returnValue(),QString("22"));
        auto unused=test;unused.steps={control(ap::StepType::Return,"done")};QVERIFY(ap::unusedWorkflowVariables(unused,{}).isEmpty());
        auto doc=ap::starterDocument();test.id=doc.actions[0].id;doc.actions[0]=test;ap::Document loaded;
        QVERIFY(ap::deserialize(ap::serialize(doc),loaded,error));QVERIFY(loaded==doc);QVERIFY(loaded.actions[0].variables[0].state);
        auto json=ap::serialize(doc);auto actions=json.value("actions").toArray();auto first=actions[0].toObject();auto vars=first.value("variables").toArray();auto var=vars[0].toObject();var["state"]="true";vars[0]=var;first["variables"]=vars;actions[0]=first;json["actions"]=actions;QVERIFY(!ap::deserialize(json,loaded,error));
    }
    void variableStateSaveFailureReportsFailureAndNestedStopKeepsRootValues()
    {
        QTemporaryDir folder;QVERIFY(folder.isValid());QFile blocker(folder.filePath("blocked"));QVERIFY(blocker.open(QIODevice::WriteOnly));blocker.close();
        auto call=control(ap::StepType::CallSubprogram,"child");
        auto test=action({{"n",ap::VariableType::Integer,"0",{},false,false,true}}, {assign("n","5"),call});
        auto stop=control(ap::StepType::Return,"child");stop.parameters={{"operation","action"}};
        test.subprograms={{"child",{assign("n","99"),stop},{{"n",ap::VariableType::Integer,"0",{}}}}};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);runner.setStateDirectory(blocker.fileName()+"/states");
        QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());QVERIFY(done[0][1].toString().contains(QStringLiteral("状态保存失败")));
        runner.setStateDirectory(folder.filePath("states"));done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("n").toLongLong(),5LL);
        ap::ExecutionContext context;QString error;QVERIFY(runner.flushState(error));QVERIFY(context.initialize(test.variables,error));QVERIFY(ap::VariableStateStore(folder.filePath("states")).load(test,context,error));QCOMPARE(context.values().value("n").toLongLong(),5LL);
        auto invalid=test;invalid.variables[0].type=ap::VariableType::Object;QVERIFY(!ap::validateAction(invalid).isEmpty());
        invalid=test;invalid.subprograms[0].variables[0].state=true;QVERIFY(!ap::validateAction(invalid).isEmpty());
    }
    void dateTimeVariablesParseDefaultsConvertAndPreserveTransactions()
    {
        ap::ExecutionContext context;QString error;const auto before=QDateTime::currentDateTime();
        const QVector<ap::Variable> variables{{"date",ap::VariableType::DateTime,"2024-2-29 12:34:56",{}},
            {"iso",ap::VariableType::DateTime,"2024-02-29T12:34:56.123Z",{}},{"offset",ap::VariableType::DateTime,"2024-02-29T14:34:56.123+02:00",{}},
            {"now",ap::VariableType::DateTime,"",{}},{"tomorrow",ap::VariableType::DateTime,"1.5",{}},
            {"previous",ap::VariableType::DateTime,"-2",{}},{"copy",ap::VariableType::DateTime,"$= date",{}},
            {"text",ap::VariableType::Text,"",{}},{"n",ap::VariableType::Integer,"0",{}}};
        QVERIFY2(context.initialize(variables,error),qPrintable(error));const auto after=QDateTime::currentDateTime();
        const auto value=context.values().value("date");QCOMPARE(value.metaType().id(),int(QMetaType::QDateTime));
        QCOMPARE(ap::ExecutionContext::text(value),QString("2024-02-29 12:34:56"));QCOMPARE(context.values().value("copy"),value);
        QCOMPARE(context.values().value("iso").toDateTime(),context.values().value("offset").toDateTime());
        const auto current=context.values().value("now").toDateTime();QVERIFY(current>=before&&current<=after);
        const auto tomorrow=context.values().value("tomorrow").toDateTime();QVERIFY(tomorrow>=before.addSecs(129600)&&tomorrow<=after.addSecs(129600));
        const auto previous=context.values().value("previous").toDateTime();QVERIFY(previous>=before.addDays(-2)&&previous<=after.addDays(-2));
        QVERIFY(context.assign("date",QString("2019/4/1 12:30:00"),error));QCOMPARE(ap::ExecutionContext::text(context.values().value("date")),QString("2019-04-01 12:30:00"));
        const auto saved=context.values();for(const auto& invalid:{QVariant("2023-2-29"),QVariant("no date"),QVariant(5),QVariant(true),QVariant(QVariantList{1,2})}){
            QVERIFY(!context.assign("date",invalid,error));QVERIFY(!error.isEmpty());QCOMPARE(context.values(),saved);
        }
        QVERIFY(!context.initialize({{"broken",ap::VariableType::DateTime,"2023-2-29",{}}},error));QCOMPARE(context.values(),saved);
        QVERIFY(!context.initialize({{"broken",ap::VariableType::DateTime,"1e99",{}}},error));QCOMPARE(context.values(),saved);
        QVERIFY(context.applyActionParameters("write_to_vars=true&date=2025-01-02T03%3A04%3A05Z",error));
        QCOMPARE(context.values().value("date").toDateTime().toUTC().toString(Qt::ISODate),QString("2025-01-02T03:04:05Z"));
        const auto parameterState=context.values();QVERIFY(!context.applyActionParameters("write_to_vars=true&date=wrong",error));QCOMPARE(context.values(),parameterState);
        QVERIFY(!context.assign("n",value,error));
    }
    void dateTimeExpressionsSupportCalendarFormattingDurationsAndShortCircuit()
    {
        ap::ExecutionContext context;QString error;QVariant value;
        QVERIFY(context.initialize({{"date",ap::VariableType::DateTime,"2024-2-29 15:04:05.123",{}},
            {"other",ap::VariableType::DateTime,"2024-3-2 15:04:05.123",{}}},error));
        const auto resolve=[&](const QString& expression){return context.resolve(expression,value,error);};
        QVERIFY2(resolve("$= date.ToString(\"yyyy-MM-dd HH:mm:ss.ffff\")"),qPrintable(error));QCOMPARE(value.toString(),QString("2024-02-29 15:04:05.1230"));
        QVERIFY(resolve("$$date={date.ToString(\"yyyy/MM/dd hh:mm:ss\")}; year={date.Year}"));QCOMPARE(value.toString(),QString("date=2024/02/29 03:04:05; year=2024"));
        QVERIFY(resolve("$= date.AddYears(1).AddMonths(1).AddDays(0.5).ToString(\"yyyy-MM-dd HH:mm\")"));QCOMPARE(value.toString(),QString("2025-03-29 03:04"));
        QVERIFY(resolve("$= (other-date).TotalDays"));QCOMPARE(value.toDouble(),2.0);
        QVERIFY(resolve("$= (date+TimeSpan.FromHours(12)).Day"));QCOMPARE(value.toInt(),1);
        QVERIFY(resolve("$= (other-TimeSpan.FromDays(2)) == date"));QVERIFY(value.toBool());
        QVERIFY(resolve("$= other.Subtract(date).TotalHours"));QCOMPARE(value.toDouble(),48.0);
        QVERIFY(resolve("$= date.Date.Hour"));QCOMPARE(value.toInt(),0);
        QVERIFY(resolve("$= date.TimeOfDay.TotalSeconds"));QCOMPARE(value.toDouble(),54245.123);
        QVERIFY(resolve("$= date.DayOfWeek"));QCOMPARE(value.toInt(),4);
        QVERIFY(resolve("$= DateTime.Parse(\"2024-02-29T13:04:05.123Z\") == DateTime.Parse(\"2024-02-29T15:04:05.123+02:00\")"));QVERIFY(value.toBool());
        QVERIFY(resolve("$= new DateTime(2024,2,29,3,4,5,6).ToString(\"yyyy-MM-dd HH:mm:ss.fff\")"));QCOMPARE(value.toString(),QString("2024-02-29 03:04:05.006"));
        QVERIFY(resolve("$= DateTime.Today.Hour==0 && DateTime.UtcNow.Year>2020"));QVERIFY(value.toBool());
        QVERIFY(resolve("$= date < other && date != null && (date ?? other)==date"));QVERIFY(value.toBool());
        QVERIFY(resolve("$= false && DateTime.Parse(\"bad\").Year>0"));QVERIFY(!value.toBool());
        QVERIFY(resolve("$= (TimeSpan.FromDays(1)-TimeSpan.FromHours(2)).ToString()"));QCOMPARE(value.toString(),QString("22:00:00"));
        for(const auto& expression:{QString("$= date.AddMonths(1.5)"),QString("$= date.AddDays(1e99)"),QString("$= DateTime.Parse(\"bad\")"),
            QString("$= new DateTime(2023,2,29)"),QString("$= date+1"),QString("$= date.Bad"),QString("$= date.ToString(\"yyyy 'bad\")"),QString("$= date.ToString(\"ffffffff\")")})
            QVERIFY2(!resolve(expression),qPrintable(expression));
    }
    void dateTimeWorkflowPassesTypedSubprogramValuesAndSerializesDefinitions()
    {
        auto call=control(ap::StepType::CallSubprogram,"child");call.inputs={{"local","{date}"}};call.outputs={{"local","date"}};
        auto test=action({{"date",ap::VariableType::DateTime,"2024-2-28 12:00:00",{}}},{call,control(ap::StepType::Return,"$= date.ToString(\"yyyy-MM-dd\")")});
        test.subprograms={{"child",{assign("local","$= local.AddDays(1)")},{{"local",ap::VariableType::DateTime,"0",{},true,true}}}};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.returnValue(),QString("2024-02-29"));
        QCOMPARE(runner.variables().value("date").metaType().id(),int(QMetaType::QDateTime));
        auto doc=ap::starterDocument();test.id=doc.actions[0].id;doc.actions[0]=test;ap::Document loaded;QString error;
        QVERIFY(ap::deserialize(ap::serialize(doc),loaded,error));QVERIFY(loaded==doc);QCOMPARE(ap::variableTypeKey(ap::VariableType::DateTime),QString("datetime"));
        QCOMPARE(ap::renamedVariableReference("$= DateTime.Now.AddDays(n).Year","DateTime","other"),QString("$= DateTime.Now.AddDays(n).Year"));
        const auto before=test;QVERIFY(!ap::renameWorkflowVariable(test,{},"date","DateTime",error));QVERIFY(test==before);
    }
    void groupSkipsNestedDebugRecordsButKeepsExecutionAndOuterBoundaries()
    {
        auto call=control(ap::StepType::CallSubprogram,"child");call.inputs={{"local","{n}"}};call.outputs={{"local","n"}};
        auto group=control(ap::StepType::Group,{}, {control(ap::StepType::Repeat,"2",{assign("n","$= n+1")}),call});
        group.parameters={{"skipDebugOutput","true"}};
        auto test=action({{"n",ap::VariableType::Integer,"1",{}}},{group,assign("n","$= n+1")});
        test.subprograms={{"child",{assign("local","$= local*2")},{{"local",ap::VariableType::Integer,"0",{},true,true}}}};
        ap::ActionRunner runner;runner.setDebugMode(true,false);QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("n").toLongLong(),7LL);
        QCOMPARE(runner.debugLog().records().size(),2);const auto& records=runner.debugLog().records();
        QCOMPARE(records[0].before.value("n"),QString("1"));QCOMPARE(records[0].after.value("n"),QString("6"));
        QCOMPARE(records[1].location,QStringLiteral("主程序/2"));QCOMPARE(records[1].after.value("n"),QString("7"));
        // An inner group boundary remains visible when only its descendants are suppressed.
        test.steps={control(ap::StepType::Group,{}, {group,assign("n","$= n+1")})};done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));
        QCOMPARE(runner.debugLog().records().size(),3);QCOMPARE(runner.debugLog().records()[1].location,QStringLiteral("主程序/1/1"));
        group.parameters.remove("skipDebugOutput");test.steps={group};done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(runner.debugLog().records().size()>2);
        auto document=ap::starterDocument();test.id=document.actions[0].id;document.actions[0]=test;ap::Document loaded;QString error;
        group.parameters["skipDebugOutput"]="true";document.actions[0].steps={group};QVERIFY2(ap::deserialize(ap::serialize(document),loaded,error),qPrintable(error));QVERIFY(loaded==document);
        group.parameters["skipDebugOutput"]="invalid";QVERIFY(!ap::validateStep(group).isEmpty());
    }
    void skippedDebugOutputRestoresAfterErrorsCancellationAndKeepsSingleStep()
    {
        auto group=control(ap::StepType::Group,{}, {assign("n","$= n+1"),assign("n","bad"),assign("n","99")});
        group.parameters={{"skipDebugOutput","true"},{"ignoreErrors","true"}};
        auto test=action({{"n",ap::VariableType::Integer,"0",{}}},{group,assign("n","$= n+1")});
        ap::ActionRunner runner;runner.setDebugMode(true,false);QSignalSpy done(&runner,&ap::ActionRunner::finished),paused(&runner,&ap::ActionRunner::debugPaused);
        QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("n").toLongLong(),2LL);
        QCOMPARE(runner.debugLog().records().size(),2);QCOMPARE(runner.debugLog().records()[0].status,QString("ignored"));
        QVERIFY(!runner.debugLog().records()[0].message.isEmpty());QCOMPARE(runner.debugLog().records()[1].status,QString("ok"));
        group.children={control(ap::StepType::Wait,"1000")};test.steps={group};done.clear();QVERIFY(runner.start(test,0));QTRY_COMPARE(runner.debugLog().records().size(),1);
        runner.cancel();QCOMPARE(runner.debugLog().records()[0].status,QString("cancelled"));
        test.steps={assign("n","1")};done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QCOMPARE(runner.debugLog().records().size(),1);QCOMPARE(runner.debugLog().records()[0].status,QString("ok"));
        group.children={assign("n","5")};test.steps={group,assign("n","6")};runner.setDebugMode(true);done.clear();
        QVERIFY(runner.start(test,0));QVERIFY(paused.wait(1000));runner.stepOnce();QVERIFY(paused.wait(1000));
        QCOMPARE(paused.last()[0].toString(),QStringLiteral("主程序/1/1"));QCOMPARE(runner.debugLog().records().size(),1);
        runner.stepOnce();QVERIFY(paused.wait(1000));QCOMPARE(runner.variables().value("n").toLongLong(),5LL);
        QCOMPARE(paused.last()[0].toString(),QStringLiteral("主程序/2"));runner.resume();QVERIFY(done.wait(1000));QCOMPARE(runner.debugLog().records().size(),2);
    }
    void callSkipsNestedDebugRecordsAndPreservesMappedOutputs()
    {
        using ap::StepType;
        auto call=control(StepType::CallSubprogram,"outer");
        call.inputs={{"local","{n}"}};
        call.outputs={{"local","n"}};
        call.parameters={{"skipDebugOutput","true"},{"isSuccess","ok"}};
        auto child=control(StepType::CallSubprogram,"inner");
        child.parameters["skipDebugOutput"]="false";
        child.inputs={{"value","{local}"}};
        child.outputs={{"value","local"}};
        auto visible=call;
        visible.parameters.remove("skipDebugOutput");
        auto entry=action({{"n",ap::VariableType::Integer,"1"},{"ok",ap::VariableType::Boolean}},
                          {call,visible,control(StepType::Return,"{n}")});
        entry.subprograms={{"outer",{control(StepType::Group,{}, {child}),control(StepType::Return)},
                            {{"local",ap::VariableType::Integer,"0",{},true,true}}},
                           {"inner",{assign("value","$= value+3")},
                            {{"value",ap::VariableType::Integer,"0",{},true,true}}}};
        ap::ActionRunner runner;
        runner.setDebugMode(true,false);
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(entry,0));
        QVERIFY(done.wait(1500));
        QVERIFY2(done.first()[0].toBool(),qPrintable(done.first()[1].toString()));
        QCOMPARE(runner.returnValue(),QString("7"));
        const auto& records=runner.debugLog().records();
        QCOMPARE(records.size(),7);
        QCOMPARE(records[0].location,QStringLiteral("主程序/1"));
        QCOMPARE(records[0].before.value("n"),QString("1"));
        QCOMPARE(records[0].after.value("n"),QString("4"));
        QVERIFY(!records[0].after.contains("local"));
        QCOMPARE(records[0].status,QString("ok"));
        QCOMPARE(records[1].location,QStringLiteral("主程序/2"));
        QCOMPARE(records[1].after.value("n"),QString("7"));
        QCOMPARE(records[4].location,QStringLiteral("子程序/inner/1"));
        QCOMPARE(records.last().location,QStringLiteral("主程序/3"));
        QVERIFY(runner.variables().value("ok").toBool());
        auto doc=ap::starterDocument();
        entry.id=doc.actions[0].id;
        doc.actions[0]=entry;
        ap::Document restored;
        QString error;
        QVERIFY2(ap::deserialize(ap::serialize(doc),restored,error),qPrintable(error));
        QVERIFY(restored==doc);
        call.parameters["skipDebugOutput"]="sometimes";
        QVERIFY(ap::validateStep(call).contains(QStringLiteral("跳过调试输出")));
        entry.steps={call};
        QVERIFY(!runner.start(entry,0));
    }

    void callSkipsDebugRestoresOnFailureAndCancellation()
    {
        using ap::StepType;
        auto call=control(StepType::CallSubprogram,"bad");
        call.parameters={{"skipDebugOutput","true"},{"stopOnError","false"},{"isSuccess","ok"}};
        auto reject=control(StepType::Return,"deliberate");
        reject.parameters["markError"]="true";
        auto entry=action({{"ok",ap::VariableType::Boolean,"true"}},
                          {call,control(StepType::Comment,"after")});
        entry.subprograms={{"bad",{control(StepType::Comment,"internal only"),reject},{}}};
        ap::ActionRunner runner;
        runner.setDebugMode(true,false);
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(entry,0));
        QVERIFY(done.wait(1500));
        QVERIFY(done.first()[0].toBool());
        QVERIFY(!runner.variables().value("ok").toBool());
        const auto& log=runner.debugLog();
        QCOMPARE(log.records().size(),2);
        QCOMPARE(log.records().first().status,QString("error"));
        QVERIFY(log.records().first().message.contains("deliberate"));
        QCOMPARE(log.records().last().location,QStringLiteral("主程序/2"));
        QVERIFY(!log.html().contains("internal only"));

        done.clear();
        entry.steps[0].parameters["stopOnError"]="true";
        QVERIFY(runner.start(entry,0));
        QVERIFY(done.wait(1500));
        QVERIFY(!done.first()[0].toBool());
        QCOMPARE(log.records().size(),1);
        QCOMPARE(log.records().first().status,QString("error"));

        done.clear();
        entry.subprograms[0].steps={control(StepType::Wait,"10000")};
        QVERIFY(runner.start(entry,0));
        QTRY_COMPARE(runner.activeScope(),QString("bad"));
        runner.cancel();
        QCOMPARE(done.size(),1);
        QCOMPARE(log.records().size(),1);
        QCOMPARE(log.records().first().status,QString("cancelled"));
        entry.steps={control(StepType::Comment,"fresh")};
        done.clear();
        QVERIFY(runner.start(entry,0));
        QVERIFY(done.wait(1500));
        QCOMPARE(log.records().size(),1);
        QCOMPARE(log.records().first().status,QString("ok"));
        QVERIFY(log.html().contains("fresh"));
    }

    void callSkipsPublicDebugButHonorsBreakpointsAndSingleStep()
    {
        using ap::StepType;
        auto doc=ap::starterDocument();
        const auto target=ap::publicTarget("increment");
        auto call=control(StepType::CallSubprogram,target);
        call.parameters["skipDebugOutput"]="true";
        call.outputs={{"value","n"}};
        auto& entry=doc.actions[0];
        entry.variables={{"n",ap::VariableType::Integer,"0"}};
        entry.steps={call,control(StepType::Return,"{n}")};
        doc.publicSubprograms={{"increment",{assign("value","5"),assign("value","$= value+2")},
                                {{"value",ap::VariableType::Integer,"1",{},false,true}}}};
        const auto base=QStringLiteral("子程序/")+target+"/";
        ap::ActionRunner runner;
        runner.setDebugMode(true,false);
        runner.setBreakpoints({base+"1"});
        QSignalSpy done(&runner,&ap::ActionRunner::finished),paused(&runner,&ap::ActionRunner::debugPaused);
        QVERIFY(runner.start(ap::withPublicSubprograms(doc,entry),0));
        QVERIFY(paused.wait(1500));
        QCOMPARE(paused.last()[0].toString(),base+"1");
        QCOMPARE(runner.activeScope(),target);
        QCOMPARE(runner.debugLog().records().size(),1);
        runner.stepOnce();
        QVERIFY(paused.wait(1500));
        QCOMPARE(paused.last()[0].toString(),base+"2");
        QCOMPARE(runner.variables().value("value").toLongLong(),5LL);
        QCOMPARE(runner.debugLog().records().size(),1);
        runner.stepOut();
        QVERIFY(paused.wait(1500));
        QCOMPARE(paused.last()[0].toString(),QStringLiteral("主程序/2"));
        QCOMPARE(runner.variables().value("n").toLongLong(),7LL);
        runner.resume();
        QVERIFY(done.wait(1500));
        QCOMPARE(runner.returnValue(),QString("7"));
        QCOMPARE(runner.debugLog().records().size(),2);
        QCOMPARE(runner.debugLog().records().first().after.value("n"),QString("7"));
    }

    void debugLogContinuousModeCollectsWithoutPausingAndRestoresStepMode()
    {
        auto test=action({{"n",ap::VariableType::Integer,"3",{}}},{assign("n","$= n+2"),control(ap::StepType::Wait,"40")});
        ap::ActionRunner runner;runner.setDebugMode(true,false);QSignalSpy paused(&runner,&ap::ActionRunner::debugPaused),done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(paused.size(),0);
        QCOMPARE(runner.variables().value("n").toLongLong(),5LL);QCOMPARE(runner.debugLog().records().size(),2);
        QVERIFY(runner.debugLog().records()[1].durationMs>=30);
        runner.setDebugMode(true);done.clear();QVERIFY(runner.start(test,0));QVERIFY(paused.wait(1000));QVERIFY(done.isEmpty());
        runner.resume();QVERIFY(done.wait(1000));QCOMPARE(paused.size(),1);
        runner.setDebugMode(false);done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(!runner.debugLog().enabled());
    }
    void debugLogSelectionLinksUseOriginalNestedPathsAndReset()
    {
        auto same=control(ap::StepType::Comment,"duplicate");
        auto branch=control(ap::StepType::If,"false",{same});branch.otherwise={same,same};
        auto group=control(ap::StepType::Group,{}, {same});
        auto test=action({},{same,branch,group});
        const auto profile=ap::commandProfileKey("C:/panel/work.json");
        ap::ActionRunner runner;runner.setDebugProfile(profile);runner.setDebugMode(true,false);
        QSignalSpy done(&runner,&ap::ActionRunner::finished),paused(&runner,&ap::ActionRunner::debugPaused);
        const QStringList paths{QStringLiteral("主程序/2/否则/2"),QStringLiteral("主程序/3")};
        runner.setBreakpoints({paths.first()});
        QVERIFY(runner.startSelection(test,{same,group},{},{},0,paths));
        QVERIFY(paused.wait(1000));QCOMPARE(paused.first().first().toString(),paths.first());
        runner.resume();QVERIFY(done.wait(1000));QVERIFY(done.first().first().toBool());
        const auto& log=runner.debugLog();QCOMPARE(log.records().size(),3);
        const QStringList expected{paths.first(),paths.last(),paths.last()+"/1"};
        for(int i=0;i<3;++i){
            const auto& record=log.records()[i];QCOMPARE(record.location,expected[i]);
            ap::DebugLocation link;QVERIFY(ap::decodeDebugStep(record.stepUri,link));
            QCOMPARE(link.profile,profile);QCOMPARE(link.actionId,test.id);QCOMPARE(link.location,expected[i]);
            QCOMPARE(link.revision,ap::debugScopeRevision(test.steps));
        }
        QCOMPARE(log.html().count("href=\"actionpanel://debugstep/"),3);
        runner.setBreakpoints({});done.clear();
        QVERIFY(runner.startSelection(test,{same},{},{},0,{QStringLiteral("主程序/3")}));
        QVERIFY(done.wait(1000));QVERIFY(log.records().first().stepUri.isEmpty());
        done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));
        QCOMPARE(log.records().first().location,QStringLiteral("主程序/1"));
        QVERIFY(!log.records().first().stepUri.isEmpty());
    }

    void debugLogInputSourcesAndCommittedDataModuleOutputs()
    {
        using Source=ap::DebugInput::Source;
        auto read=control(ap::StepType::ListOperation);
        read.parameters={{"list","items"},{"operation","get"},{"index","{index}"},{"result","url"},{"count","size"}};
        auto same=assign("url","{url}");
        auto expression=assign("text","$$<a title=\"x\">{url}</a>");
        expression.parameters={{"note","test-expression"}};
        auto test=action({{"items",ap::VariableType::List,"one\ntwo"},{"index",ap::VariableType::Integer,"1"},
                          {"url",ap::VariableType::Text,"two"},{"size",ap::VariableType::Integer,"0"},{"text",ap::VariableType::Text}},
                         {read,same,expression});
        test.title=QStringLiteral("列表测试");
        ap::ActionRunner runner;runner.setDebugMode(true,false);
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0));QVERIFY(done.wait(1500));QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        const auto& records=runner.debugLog().records();QCOMPARE(records.size(),3);
        const auto& inputs=records.first().inputs;
        QCOMPARE(inputs.size(),5);
        QCOMPARE(inputs[0].source,Source::Variable);QCOMPARE(inputs[0].raw,QString("items"));
        QCOMPARE(inputs[0].value,QString("0: \"one\"\n1: \"two\""));
        QCOMPARE(records.first().before.value("items"),QString("[\"one\",\"two\"]"));
        QCOMPARE(inputs[1].source,Source::Expression);QCOMPARE(inputs[1].raw,QString("get"));
        QCOMPARE(inputs[2].source,Source::Variable);QCOMPARE(inputs[2].raw,QString("index"));QCOMPARE(inputs[2].value,QString("1"));
        QCOMPARE(inputs[3].source,Source::Unset);QCOMPARE(inputs[3].value,QString("0"));
        QCOMPARE(records[0].outputs.size(),2);
        QVERIFY(records[0].outputs[0].committed);QCOMPARE(records[0].outputs[0].variable,QString("url"));
        QCOMPARE(records[0].outputs[0].value,QString("two"));QCOMPARE(records[0].outputs[1].value,QString("2"));
        QCOMPARE(records[1].before,records[1].after);QVERIFY(records[1].outputs[0].committed);
        QCOMPARE(records[2].inputs.first().raw,expression.value);
        QCOMPARE(records[2].outputs[0].value,QString("<a title=\"x\">two</a>"));
        const auto html=runner.debugLog().html();
        QVERIFY(html.contains(QStringLiteral("【变量 items】")));QVERIFY(html.contains(QStringLiteral("【无输入】")));
        QVERIFY(html.contains(QStringLiteral("[out] 结果=&gt;url <pre>two</pre>")));
        QVERIFY(html.contains("title=\"$$&lt;a title=&quot;x&quot;&gt;{url}&lt;/a&gt;\""));
        QVERIFY(!html.contains("<a title="));
        const auto file=qEnvironmentVariable("ACTIONPANEL_LOG_PREVIEW");
        if(!file.isEmpty()){
            QString error;QVERIFY2(runner.debugLog().save(file+".inputs.html",error),qPrintable(error));
        }
    }

    void debugLogOnlyReportsPublishedBindingsOnFailure()
    {
        auto failed=assign("n","bad");
        failed.parameters={{"stopIfFail","false"},{"isSuccess","ok"},{"errorMessage","why"}};
        auto call=control(ap::StepType::CallSubprogram,"convert");
        call.parameters={{"stopOnError","false"},{"isSuccess","ok"},{"skipDebugOutput","true"}};
        call.outputs={{"a","text"},{"b","n"}};
        auto group=control(ap::StepType::Group,{}, {assign("n","bad")});
        group.parameters={{"isSuccess","ok"},{"errorMessage","why"},{"ignoreErrors","true"}};
        auto test=action({{"n",ap::VariableType::Integer,"8"},{"text",ap::VariableType::Text,"old"},
                          {"ok",ap::VariableType::Boolean,"true"},{"why",ap::VariableType::Text}},
                         {failed,call,group});
        test.subprograms={{"convert",{assign("a","secret-local"),assign("b","invalid")},
                          {{"a",ap::VariableType::Text,"",{},false,true},{"b",ap::VariableType::Text,"",{},false,true}}}};
        ap::ActionRunner runner;runner.setDebugMode(true,false);QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0));QVERIFY(done.wait(1500));QVERIFY(done[0][0].toBool());
        const auto& records=runner.debugLog().records();QCOMPARE(records.size(),4);
        QCOMPARE(records[0].outputs.size(),3);QVERIFY(!records[0].outputs[0].committed);
        QCOMPARE(records[1].status,QString("error"));QCOMPARE(records[1].outputs.size(),3);
        QVERIFY(!records[1].outputs[0].committed);QVERIFY(!records[1].outputs[1].committed);
        for(const auto index:{0,1,2}){
            const auto& flag=records[index].outputs.last();
            QCOMPARE(flag.variable,QString("ok"));QVERIFY(flag.committed);QCOMPARE(flag.value,QString("false"));
        }
        QCOMPARE(records[2].status,QString("ignored"));QVERIFY(records[2].outputs.first().committed);
        QVERIFY(!records[2].outputs.first().value.isEmpty());QVERIFY(!records[3].outputs.first().committed);
        const auto html=runner.debugLog().html();
        QCOMPARE(html.count("=&gt;ok "),3);QCOMPARE(html.count("=&gt;why "),2);
        QVERIFY(!html.contains("=&gt;n "));QVERIFY(!html.contains("=&gt;text "));QVERIFY(!html.contains("secret-local"));
        QCOMPARE(runner.variables().value("text").toString(),QString("old"));
    }

    void debugLogLoopBindingsPrecedeBodyAndCallScopeConversion()
    {
        auto loop=control(ap::StepType::Repeat,"2",{assign("i","-7")});loop.output="i";loop.workingDirectory="10";
        auto call=control(ap::StepType::CallSubprogram,"convert");
        call.outputs={{"local","i"}};
        auto test=action({{"i",ap::VariableType::Integer,"0"}},{loop,call});
        test.subprograms={{"convert",{assign("local","0042")},{{"local",ap::VariableType::Text,"",{},false,true}}}};
        ap::ActionRunner runner;runner.setDebugMode(true,false);QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0));QVERIFY(done.wait(1500));QVERIFY(done[0][0].toBool());
        const auto& records=runner.debugLog().records();QCOMPARE(records.size(),5);
        QCOMPARE(records[0].outputs.first().value,QString("11"));QCOMPARE(records[0].after.value("i"),QString("-7"));
        QCOMPARE(records[3].outputs.first().label,QString("local"));QCOMPARE(records[3].outputs.first().value,QString("42"));
        QCOMPARE(records[4].outputs.first().value,QString("0042"));
        QVERIFY(runner.debugLog().html().contains("[out] local=&gt;i <pre>42</pre>"));
    }

    void debugLogPrivateInputFieldsHaveNoRawPreview()
    {
        ap::DebugLog log;log.beginRun({},true);ap::ExecutionContext context;QString error;
        QVERIFY(context.initialize({},error));
        auto request=control(ap::StepType::HttpRequest);
        request.parameters={{"headers","X-Test: hidden-header"},{"cookies","hidden-cookie"},{"url","https://example.invalid/"}};
        auto mail=control(ap::StepType::SendEmail);mail.parameters={{"password","hidden-password"}};
        auto marker=assign("text","{vault:test-marker}");
        for(const auto& step:{request,mail,marker}){
            const auto id=log.beginStep(step,context,"1","",0);log.endStep(id,context,"ok");
        }
        const auto html=log.html();
        QVERIFY(!html.contains("hidden-header"));QVERIFY(!html.contains("hidden-cookie"));
        QVERIFY(!html.contains("hidden-password"));QVERIFY(!html.contains("test-marker"));
        QVERIFY(html.contains(QStringLiteral("[已隐藏]")));
    }

    void debugLogGroupsIterationsBranchesAndNestedCalls()
    {
        auto branch=control(ap::StepType::If,"$= {n} == 0",{assign("n","1")});
        branch.otherwise={assign("n","2")};
        branch.parameters["note"]=QStringLiteral("按计数选择分支");
        auto loop=control(ap::StepType::Repeat,"2",{branch,control(ap::StepType::Comment,"loop-end")});
        auto call=control(ap::StepType::CallSubprogram,"child");
        call.inputs={{"local","{n}"}};call.outputs={{"local","n"}};
        auto childStep=assign("local","$= {local}+3");
        auto group=control(ap::StepType::Group,{}, {childStep,control(ap::StepType::Comment,"needle-in-child")});
        group.parameters["note"]=QStringLiteral("调整结果");
        auto recovered=control(ap::StepType::Group,{}, {assign("n","bad")});
        recovered.parameters.insert("ignoreErrors","true");
        auto test=action({{"n",ap::VariableType::Integer,"0",{}}},{loop,call,recovered,control(ap::StepType::Return,"{n}")});
        test.title=QStringLiteral("计数与子程序");
        test.subprograms={{"child",{group},{{"local",ap::VariableType::Integer,"0",{},true,true}}}};
        ap::ActionRunner runner;runner.setDebugMode(true,false);QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0));QVERIFY(done.wait(1500));QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        QCOMPARE(runner.returnValue(),QString("5"));
        const auto& log=runner.debugLog();
        const auto& steps=log.records();
        QCOMPARE(steps.size(),14);
        QCOMPARE(steps[1].iteration,0);QCOMPARE(steps[4].iteration,1);
        QCOMPARE(steps[1].summary,branch.parameters.value("note"));
        QCOMPARE(steps[1].inputs.size(),1);
        QCOMPARE(steps[1].inputs.front().label,QStringLiteral("如果"));
        QCOMPARE(steps[2].iteration,-1);QCOMPARE(steps[2].depth,2);
        QCOMPARE(steps[7].type,ap::StepType::CallSubprogram);
        QCOMPARE(steps[8].scope,QString("child"));
        QCOMPARE(steps[9].depth,2);
        QCOMPARE(steps[11].status,QString("ignored"));QCOMPARE(steps[12].status,QString("error"));
        QCOMPARE(steps[13].depth,0);
        const auto html=log.html();
        QCOMPARE(html.count("<details open class=\"step\""),steps.size());
        QCOMPARE(html.count("<details "),html.count("</details>"));
        QCOMPARE(html.count("<div class=\"branch\">"),8);
        QVERIFY(html.contains("ActionPanel-"));QVERIFY(!html.contains("ActionPanel- &nbsp;"));
        QCOMPARE(html.count("needle-in-child"),1);
        QVERIFY(html.contains(QStringLiteral("第 1 次循环")));QVERIFY(html.contains(QStringLiteral("第 2 次循环")));
        QVERIFY(html.contains(QStringLiteral("执行 True 分支")));QVERIFY(html.contains(QStringLiteral("执行 False 分支")));
        QVERIFY(html.contains("class=\"number\">1.1.F.1</span>"));
        QVERIFY(html.contains(QStringLiteral("子程序：child")));QVERIFY(html.contains(QStringLiteral("已忽略错误")));
        QVERIFY(html.contains(QStringLiteral("按计数选择分支")));QVERIFY(html.contains(QStringLiteral("调整结果")));
        QVERIFY(html.contains("class=\"rail\""));QVERIFY(html.contains("dblclick"));
        QVERIFY(html.contains("border-left: 1px dashed"));QVERIFY(html.contains("border-left: 1px solid"));
        QVERIFY(!html.contains("<script src="));QVERIFY(!html.contains("<link "));
        const auto preview=qEnvironmentVariable("ACTIONPANEL_LOG_PREVIEW");
        if(!preview.isEmpty()){
            QString error;QVERIFY2(log.save(preview,error),qPrintable(error));
        }
    }

    void debugLogFileToolsRequireOriginalNameAndProfile()
    {
        QTemporaryDir dir;QVERIFY(dir.isValid());QVERIFY(QDir(dir.path()).mkdir("debug-logs"));
        const auto config=dir.filePath(QStringLiteral("调试 #2.json"));
        const auto profile=ap::commandProfileKey(config);
        const QString name="20270101-104555-321-627c9014-83d2-4ea0-989a-4b8fe8016321.html";
        const auto path=dir.filePath("debug-logs/"+name);
        ap::DebugLog log;ap::Action test;test.id="test";test.title=QStringLiteral("调试 & <日志>");
        log.beginRun(test,true);log.endRun(false,"error",{});
        QString error;const ap::DebugFileLink reveal{profile,name};
        QVERIFY(!log.html().contains("href=\"actionpanel://debugfile/"));
        QVERIFY(log.save(path,error));QVERIFY(ap::resolveDebugFile(config,reveal).isEmpty());
        QVERIFY(log.save(path,error,profile));
        QCOMPARE(ap::resolveDebugFile(config,reveal),path);
        QCOMPARE(ap::resolveDebugFile(config,{profile,name,ap::DebugFileLink::Copy}),path);
        QVERIFY(ap::resolveDebugFile(config+".other",reveal).isEmpty());
        QVERIFY(ap::resolveDebugFile(config,{profile,"../"+name}).isEmpty());
        QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));const auto html=QString::fromUtf8(file.readAll());file.close();
        QVERIFY(!html.contains(config));QVERIFY(!html.contains(dir.path()));QVERIFY(html.contains(ap::debugFileMarker(reveal)));
        QCOMPARE(html.count("href=\"actionpanel://debugfile/"),2);
        QVERIFY(html.contains(QStringLiteral("在资源管理器中查看")));QVERIFY(html.contains(QStringLiteral("复制文件")));
        QVERIFY(html.contains(ap::debugFileUri(reveal)));
        QVERIFY(html.contains(ap::debugFileUri({profile,name,ap::DebugFileLink::Copy})));
        const auto secondName=QString(name).replace("104555","104556");
        QVERIFY(file.rename(dir.filePath("debug-logs/"+secondName)));
        QVERIFY(ap::resolveDebugFile(config,reveal).isEmpty());
        QVERIFY(ap::resolveDebugFile(config,{profile,secondName}).isEmpty());
        QVERIFY(log.save(path,error,ap::commandProfileKey(config+".other")));
        QVERIFY(ap::resolveDebugFile(config,reveal).isEmpty());
        QVERIFY(log.save(path,error,"bad-profile"));QFile again(path);QVERIFY(again.open(QIODevice::ReadOnly));
        QVERIFY(!again.readAll().contains("href=\"actionpanel://debugfile/"));
    }

    void debugLogEscapesSummaryScopeAndFileHeader()
    {
        ap::ExecutionContext context;QString error;QVERIFY(context.initialize({},error));
        ap::DebugLog log;ap::Action test;test.id="<i>abc</i>";test.title="</title><script>bad()</script>";
        log.beginRun(test,true);
        auto comment=control(ap::StepType::Comment,"</strong><img src=x>");
        const int id=log.beginStep(comment,context,"\" onmouseover=\"bad()","<scope>",0);
        log.endStep(id,context,"error","</div><svg onload=bad()>");
        log.endRun(false,"<b>failure</b>","<i>return</i>");
        const auto html=log.html();
        QVERIFY(html.contains("&quot; onmouseover=&quot;bad()"));QVERIFY(!html.contains("\" onmouseover=\"bad()"));
        QVERIFY(html.contains("&lt;img src=x&gt;"));QVERIFY(html.contains("&lt;/title&gt;"));
        QVERIFY(!html.contains("<img "));QVERIFY(!html.contains("<svg "));QCOMPARE(html.count("<script>"),1);
        QVERIFY(html.contains("&lt;b&gt;failure&lt;/b&gt;"));QVERIFY(html.contains("&lt;i&gt;return&lt;/i&gt;"));
        QVERIFY(html.contains("default-src 'none'"));QVERIFY(html.contains("id=\"filter\""));
        log.beginRun(test,true);log.endRun(true,{},{});
        QVERIFY(!log.html().contains("class=\"step\""));
        log.beginRun(test,false);QVERIFY(log.html().isEmpty());
    }

    void debugLogTracksNestedOutputsRecoveredErrorsAndEscapesHtml()
    {
        auto call=control(ap::StepType::CallSubprogram,"child");call.inputs={{"local","{n}"}};call.outputs={{"local","n"}};
        auto group=control(ap::StepType::Group,{}, {assign("n","bad"),assign("n","99")});group.parameters={{"ignoreErrors","true"}};
        auto test=action({{"n",ap::VariableType::Integer,"3",{}},{"text",ap::VariableType::Text,"<script>alert(1)</script>",{}}},
                         {call,group,assign("n","$= {n}+1")});test.title="<img src=x onerror=alert(1)>";
        test.subprograms={{"child",{assign("local","$= {local}+2")},{{"local",ap::VariableType::Integer,"0",{},true,true}}}};
        ap::ActionRunner runner;runner.setDebugMode(true);QSignalSpy paused(&runner,&ap::ActionRunner::debugPaused),done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0));QVERIFY(paused.wait(1000));QVERIFY(runner.debugLog().records().isEmpty());runner.resume();QVERIFY(done.wait(1000));
        QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("n").toLongLong(),6LL);
        const auto& records=runner.debugLog().records();QCOMPARE(records.size(),5);
        QCOMPARE(records[0].location,QStringLiteral("主程序/1"));QCOMPARE(records[0].before.value("n"),QString("3"));QCOMPARE(records[0].after.value("n"),QString("5"));
        QCOMPARE(records[0].inputs.at(1).label,QString("local"));
        QCOMPARE(records[0].inputs.at(1).value,QString("3"));
        QCOMPARE(records[1].scope,QString("child"));QCOMPARE(records[1].after.value("local"),QString("5"));QVERIFY(!records[1].after.contains("n"));
        QCOMPARE(records[2].status,QString("ignored"));QCOMPARE(records[3].status,QString("error"));QVERIFY(!records[3].message.isEmpty());
        QCOMPARE(records[4].after.value("n"),QString("6"));
        const auto html=runner.debugLog().html();QVERIFY(!html.contains("<script>alert(1)</script>"));QVERIFY(html.contains("&lt;script&gt;"));QVERIFY(html.contains("&lt;img"));
        QTemporaryDir directory;QString error;const auto path=directory.filePath(QStringLiteral("中文日志.html"));QVERIFY(runner.debugLog().save(path,error));
        QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),html.toUtf8());file.close();QVERIFY(!runner.debugLog().save(directory.path(),error));
        runner.setDebugMode(false);done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(!runner.debugLog().enabled());QVERIFY(runner.debugLog().records().isEmpty());
    }
    void debugLogTimesWaitCancelsAndStartsFresh()
    {
        auto test=action({}, {control(ap::StepType::Wait,"70"),control(ap::StepType::Wait,"1000")});
        ap::ActionRunner runner;runner.setDebugMode(true);QSignalSpy paused(&runner,&ap::ActionRunner::debugPaused),done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0));QVERIFY(paused.wait(1000));runner.resume();
        QTRY_COMPARE(runner.debugLog().records().size(),2);QVERIFY(runner.debugLog().records()[0].durationMs>=60);runner.cancel();
        QCOMPARE(done.size(),1);QCOMPARE(runner.debugLog().records()[1].status,QString("cancelled"));QVERIFY(!done[0][0].toBool());
        test.steps={control(ap::StepType::RunScript,"WScript.Quit(7)")};test.steps[0].arguments="javascript";
        paused.clear();done.clear();QVERIFY(runner.start(test,0));QVERIFY(paused.wait(1000));runner.resume();QVERIFY(done.wait(3000));
        QCOMPARE(runner.debugLog().records().size(),1);QCOMPARE(runner.debugLog().records()[0].status,QString("error"));QVERIFY(!runner.debugLog().records()[0].message.isEmpty());
    }
    void debugLogBoundsLargeLoopsWithoutChangingExecution()
    {
        auto test=action({{"n",ap::VariableType::Integer,"0",{}},{"large",ap::VariableType::Text,QString(4000,'x'),{}}},
            {control(ap::StepType::Repeat,"2100",{assign("n","$= {n}+1")})});
        ap::ActionRunner runner;runner.setDebugMode(true);QSignalSpy paused(&runner,&ap::ActionRunner::debugPaused),done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0));QVERIFY(paused.wait(1000));runner.resume();QVERIFY(done.wait(6000));
        QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("n").toLongLong(),2100LL);QVERIFY(runner.debugLog().truncated());
        QVERIFY(runner.debugLog().records().size()<=2000);QVERIFY(runner.debugLog().html().size()<6*1024*1024);
        for(const auto& record:runner.debugLog().records())QVERIFY(record.status!="running");
    }
    void debugLogNestedCancellationKeepsCallerAndLocalScopes()
    {
        auto call=control(ap::StepType::CallSubprogram,"child");call.outputs={{"local","n"}};
        auto test=action({{"n",ap::VariableType::Integer,"3",{}}},{control(ap::StepType::Group,{}, {call})});
        test.subprograms={{"child",{assign("local","7"),control(ap::StepType::Wait,"1000")},{{"local",ap::VariableType::Integer,"0",{},false,true}}}};
        ap::ActionRunner runner;runner.setDebugMode(true);QSignalSpy paused(&runner,&ap::ActionRunner::debugPaused);
        QVERIFY(runner.start(test,0));QVERIFY(paused.wait(1000));runner.resume();QTRY_COMPARE(runner.debugLog().records().size(),4);runner.cancel();
        const auto& records=runner.debugLog().records();QCOMPARE(records[0].after.value("n"),QString("3"));QVERIFY(!records[0].after.contains("local"));
        QCOMPARE(records[1].after.value("n"),QString("3"));QVERIFY(!records[1].after.contains("local"));
        QCOMPARE(records[3].after.value("local"),QString("7"));QVERIFY(!records[3].after.contains("n"));
        for(const auto& record:records)QVERIFY(record.status!="running");
        const auto sub=test.subprograms[0];QVERIFY(!runner.startSelection(test,sub.steps,"missing",{},0));QVERIFY(!runner.debugLog().enabled());
    }
    void publicLibraryOneDefinitionTwoActionsAndLiveUpdates()
    {
        auto doc=ap::starterDocument();
        const auto target=ap::publicTarget("scale");
        auto call=control(ap::StepType::CallSubprogram,target);
        call.inputs={{"n","{amount}"}};call.outputs={{"n","amount"}};
        for(int i=0;i<2;++i){
            auto& entry=doc.actions[i];
            entry.steps={call,control(ap::StepType::Return,"{amount}")};
            entry.variables={{"amount",ap::VariableType::Integer,QString::number(i+2),{}}};
            entry.subprograms={{"scale",{control(ap::StepType::Comment,"local")},{}}};
        }
        doc.publicSubprograms={{"scale",{assign("n","$= n*2")},{{"n",ap::VariableType::Integer,"0",{},true,true}}},
                               {"unrelated",{control(ap::StepType::CallSubprogram,"draft")},{}}};
        QString error;
        const auto raw=ap::serialize(doc);
        QCOMPARE(raw["publicSubprograms"].toArray().size(),2);
        for(int i=0;i<2;++i)
            QCOMPARE(raw["actions"].toArray().at(i).toObject()["subprograms"].toArray().size(),1);
        QTemporaryDir dir;ap::ActionStore store(dir.filePath("actions.json"));
        QVERIFY2(store.save(doc,error),qPrintable(error));
        ap::Document restored;
        QVERIFY2(store.load(restored,error),qPrintable(error));
        QVERIFY(doc==restored);
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        const auto old=ap::withPublicSubprograms(restored,restored.actions[0]);
        QCOMPARE(old.subprograms.size(),2);
        QVERIFY(ap::validateAction(old).isEmpty());
        const auto run=[&](const ap::Action& entry,const QString& value){
            done.clear();
            QVERIFY(runner.start(entry,0));QVERIFY(done.wait(1500));
            QVERIFY2(done.first()[0].toBool(),qPrintable(done.first()[1].toString()));
            QCOMPARE(runner.returnValue(),value);
        };
        run(old,"4");
        run(ap::withPublicSubprograms(restored,restored.actions[1]),"6");
        restored.publicSubprograms[0].steps[0].value="$= n*3";
        run(ap::withPublicSubprograms(restored,restored.actions[0]),"6");
        run(ap::withPublicSubprograms(restored,restored.actions[1]),"9");
        run(old,"4");
        QVERIFY(ap::renamePublicVariable(restored,target,"n","arg",error));
        QCOMPARE(restored.actions[1].steps[0].inputs.value("arg"),QString("{amount}"));
        QCOMPARE(restored.actions[0].steps[0].outputs.value("arg"),QString("amount"));
        QVERIFY(ap::renamePublicSubprogram(restored,target,"times",error));
        QCOMPARE(restored.actions[0].subprograms.first().name,QString("scale"));
        QCOMPARE(restored.actions[1].steps.first().value,ap::publicTarget("times"));
        run(ap::withPublicSubprograms(restored,restored.actions[1]),"9");
        done.clear();
        const auto all=ap::withPublicSubprograms(restored,restored.actions[0],true);
        QVERIFY(runner.startSelection(all,{assign("arg","$= arg+1"),control(ap::StepType::Return,"{arg}")},
                                      ap::publicTarget("times"),{{"arg",4}},0));
        QVERIFY(done.wait(1500));QVERIFY(done.first()[0].toBool());QCOMPARE(runner.returnValue(),QString("5"));
        done.clear();
        QVERIFY(!runner.startSelection(all,{control(ap::StepType::CallSubprogram,"scale")},
                                       ap::publicTarget("times"),{},0));
        QVERIFY(!done.first()[0].toBool());
    }
    void publicLibraryConversionHandlesCyclesNestedDisabledAndConflicts()
    {
        auto doc=ap::starterDocument();
        auto& entry=doc.actions[0];
        const auto root=control(ap::StepType::CallSubprogram,"root");
        const auto leaf=control(ap::StepType::CallSubprogram,"helper");
        auto branch=control(ap::StepType::If,"false",{root});
        branch.otherwise={leaf};branch.enabled=false;
        auto external=control(ap::StepType::CallSubprogram,ap::publicTarget("existing"));
        entry.steps={root,branch,control(ap::StepType::Comment,"root")};
        entry.subprograms={{"root",{branch,external},{}},{"helper",{root},{}},{"unused",{},{}}};
        doc.publicSubprograms={{"root",{},{}},{"helper",{},{}},{"existing",{},{}}};
        const auto id=entry.id;
        QString target,error;
        QVERIFY2(ap::publishLocalSubprogram(doc,id,"root",target,error),qPrintable(error));
        QCOMPARE(target,ap::publicTarget(QStringLiteral("root_副本")));
        const auto helper=ap::publicTarget(QStringLiteral("helper_副本"));
        QCOMPARE(doc.publicSubprograms.size(),5);
        QCOMPARE(doc.publicSubprograms[3].steps[0].otherwise[0].value,helper);
        QCOMPARE(doc.publicSubprograms[3].steps[0].children[0].value,target);
        QCOMPARE(doc.publicSubprograms[3].steps[1],external);
        QCOMPARE(doc.publicSubprograms[4].steps[0].value,target);
        QCOMPARE(doc.actions[0].subprograms.size(),2);
        QCOMPARE(doc.actions[0].subprograms[0].steps[0].value,target);
        QCOMPARE(doc.actions[0].steps[1].otherwise[0].value,QString("helper"));
        QCOMPARE(doc.actions[0].steps[2].value,QString("root"));
        QCOMPARE(ap::publicSubprogramUsers(doc,helper),QStringList{id});
        auto linked=ap::withPublicSubprograms(doc,doc.actions[0]);
        QVERIFY2(ap::validateAction(linked).isEmpty(),qPrintable(ap::validateAction(linked)));
        QCOMPARE(linked.subprograms.size(),4);
        auto before=doc;
        QVERIFY(!ap::removePublicSubprogram(doc,helper,error));QVERIFY(doc==before);
        QVERIFY(!ap::renamePublicSubprogram(doc,target,"root",error));QVERIFY(doc==before);
        QVERIFY(ap::renamePublicSubprogram(doc,target,"moved",error));
        QCOMPARE(doc.publicSubprograms[4].steps[0].value,ap::publicTarget("moved"));
        QCOMPARE(doc.actions[0].steps[1].children[0].value,ap::publicTarget("moved"));
        QVERIFY(ap::removePublicSubprogram(doc,ap::publicTarget("root"),error));
        QCOMPARE(doc.publicSubprograms.size(),4);
    }
    void publicLibraryPortableBundlesKeepBothNamesIndependent()
    {
        auto doc=ap::starterDocument();
        const auto local=control(ap::StepType::CallSubprogram,"A");
        const auto shared=control(ap::StepType::CallSubprogram,ap::publicTarget("A"));
        const auto nested=control(ap::StepType::CallSubprogram,ap::publicTarget("B"));
        doc.actions[0].subprograms={{"root",{local,shared},{}},{"A",{control(ap::StepType::Comment,"local")},{}}};
        doc.actions[0].steps={control(ap::StepType::CallSubprogram,"root")};
        doc.publicSubprograms={{"A",{nested},{}},{"B",{shared},{}},{"other",{},{}}};
        QString error,name;
        const auto bundle=ap::workflowSubprogramBundle(ap::withPublicSubprograms(doc,doc.actions[0],true),"root",error);
        QCOMPARE(bundle["subprograms"].toArray().size(),4);
        auto target=action({},{});
        target.subprograms={{"A",{},{}},{"B",{},{}}};
        QVERIFY2(ap::importWorkflowSubprogramBundle(target,bundle,name,error),qPrintable(error));
        const auto& root=target.subprograms[2];
        QCOMPARE(root.steps[0].value,target.subprograms[3].name);
        QCOMPARE(root.steps[1].value,target.subprograms[4].name);
        QVERIFY(root.steps[0].value!=root.steps[1].value);
        QCOMPARE(target.subprograms[4].steps[0].value,target.subprograms[5].name);
        QCOMPARE(target.subprograms[5].steps[0].value,target.subprograms[4].name);
        auto portable=doc.actions[0];
        QVERIFY(ap::localizePublicCalls(doc,portable,error));
        QCOMPARE(portable.subprograms.size(),4);
        QCOMPARE(portable.subprograms[0].steps[0],local);
        QCOMPARE(portable.subprograms[0].steps[1].value,QStringLiteral("A_副本"));
        QCOMPARE(portable.subprograms[3].steps[0].value,QStringLiteral("A_副本"));
        QVERIFY(ap::validateAction(portable).isEmpty());
        QCOMPARE(doc.actions[0].subprograms[0].steps[1],shared);
    }
    void publicLibraryHistoryRetainsDependenciesWithoutRevertingOtherActions()
    {
        auto doc=ap::starterDocument();
        const auto target=ap::publicTarget("entry");
        doc.actions[0].steps={control(ap::StepType::CallSubprogram,target)};
        doc.actions[0].subprograms={{"entry",{},{}}};
        doc.publicSubprograms={{"entry",{control(ap::StepType::CallSubprogram,ap::publicTarget("helper"))},{}},
                               {"helper",{control(ap::StepType::Comment,"old")},{}},{"unrelated",{},{}}};
        const auto snapshot=ap::workflowDefinitionSnapshot(doc,doc.actions[0]);
        QCOMPARE(snapshot["publicSubprograms"].toArray().size(),2);
        auto dest=doc.actions[1];
        QString error;
        doc.publicSubprograms.removeLast();
        QVERIFY(ap::restoreWorkflowDefinition(doc,dest,snapshot,error));
        QCOMPARE(dest.steps[0].value,target);
        QCOMPARE(dest.id,doc.actions[1].id);
        doc.publicSubprograms[1].steps[0].value="updated";
        QVERIFY(ap::restoreWorkflowDefinition(doc,dest,snapshot,error));
        QCOMPARE(dest.steps[0].value,QStringLiteral("entry_副本"));
        QCOMPARE(dest.subprograms[2].steps[0].value,QString("old"));
        QCOMPARE(doc.publicSubprograms[1].steps[0].value,QString("updated"));
        auto broken=snapshot;
        broken["publicSubprograms"]=QJsonArray{snapshot["publicSubprograms"].toArray()[0]};
        const auto before=dest;
        QVERIFY(!ap::restoreWorkflowDefinition(doc,dest,broken,error));
        QCOMPARE(dest,before);
        doc.publicSubprograms.clear();
        QVERIFY(ap::restoreWorkflowDefinition(doc,dest,snapshot,error));
        QCOMPARE(dest,before);
    }
    void publicLibraryEventHandlersAndTransitiveReferences()
    {
        auto doc=ap::starterDocument();
        const auto name=ap::publicTarget("events");
        auto stream=control(ap::StepType::HttpRequest);
        stream.parameters={{"url","http://127.0.0.1/events"},{"useSse","true"},{"sseHandler",name}};
        auto socket=control(ap::StepType::WebSocketClient);
        socket.parameters={{"operation","connect"},{"url","ws://127.0.0.1"},{"connectionId","test"},{"messageHandler",name}};
        doc.publicSubprograms={{"events",{},{{"Data",ap::VariableType::Text,{},{},true},
                                              {"data",ap::VariableType::Text,{},{},true}}},
                               {"fetch",{stream},{}}};
        doc.actions[0].steps={control(ap::StepType::CallSubprogram,ap::publicTarget("fetch"))};
        doc.actions[1].steps={socket};
        for(int i=0;i<2;++i)QVERIFY(ap::validateAction(ap::withPublicSubprograms(doc,doc.actions[i])).isEmpty());
        const QStringList users{doc.actions[0].id,doc.actions[1].id};
        QCOMPARE(ap::publicSubprogramUsers(doc,name),users);
        QString error;
        doc.actions[1].steps.first().enabled=false;
        QVERIFY(ap::renamePublicSubprogram(doc,name,"line",error));
        const auto line=ap::publicTarget("line");
        QCOMPARE(doc.actions[1].steps[0].parameters.value("messageHandler"),line);
        QCOMPARE(doc.publicSubprograms[1].steps[0].parameters.value("sseHandler"),line);
        QCOMPARE(ap::publicSubprogramUsers(doc,line),users);
        QVERIFY(!ap::removePublicSubprogram(doc,line,error));
        doc.publicSubprograms[1].steps.clear();
        QVERIFY(!ap::removePublicSubprogram(doc,line,error));
        doc.actions[1].steps.clear();
        QVERIFY(ap::removePublicSubprogram(doc,line,error));
    }
    void publicLibraryInvalidImportsAndRenameFailuresAreAtomic()
    {
        auto doc=ap::starterDocument();
        const auto target=ap::publicTarget("test");
        auto call=control(ap::StepType::CallSubprogram,target);
        call.inputs={{"x","1"},{"y","2"}};
        doc.actions[1].steps={call};
        doc.actions[0].steps={control(ap::StepType::CallSubprogram,"local")};
        doc.actions[0].subprograms={{"local",{control(ap::StepType::CallSubprogram,"missing")},{}}};
        doc.publicSubprograms={{"test",{},{{"x",ap::VariableType::Integer,"0",{},true}}}};
        const auto before=doc;
        QString result="old",error;
        QVERIFY(!ap::renamePublicVariable(doc,target,"x","y",error));QVERIFY(doc==before);
        QVERIFY(!ap::publishLocalSubprogram(doc,doc.actions[0].id,"local",result,error));
        QCOMPARE(result,QString("old"));QVERIFY(doc==before);
        auto json=ap::serialize(doc);json.remove("publicSubprograms");
        ap::Document legacy;
        QVERIFY(ap::deserialize(json,legacy,error));QVERIFY(legacy.publicSubprograms.isEmpty());
        QVERIFY(ap::validateAction(ap::withPublicSubprograms(legacy,legacy.actions[1])).contains("test"));
        json["publicSubprograms"]="wrong";QVERIFY(!ap::deserialize(json,doc,error));QVERIFY(doc==before);
        const auto item=ap::serializeSubprograms(doc.publicSubprograms).first().toObject();
        json["publicSubprograms"]=QJsonArray{item,item};QVERIFY(!ap::deserialize(json,doc,error));QVERIFY(doc==before);
        auto invalid=item;invalid["name"]=target;
        json["publicSubprograms"]=QJsonArray{invalid};QVERIFY(!ap::deserialize(json,doc,error));QVERIFY(doc==before);
        auto full=doc;
        for(int i=1;i<100;++i)full.publicSubprograms.append({"item"+QString::number(i),{},{}});
        full.actions[0].subprograms[0].steps.clear();
        const auto original=full;
        QVERIFY(!ap::publishLocalSubprogram(full,full.actions[0].id,"local",result,error));
        QVERIFY(full==original);
        full.actions[0].steps={control(ap::StepType::CallSubprogram,target)};
        full.publicSubprograms[0].steps={control(ap::StepType::CallSubprogram,"local")};
        QVERIFY(ap::validateAction(ap::withPublicSubprograms(full,full.actions[0])).contains("local"));
    }
    void subprogramFilesRoundTripAndFailuresPreserveExistingData()
    {
        QTemporaryDir directory;QVERIFY(directory.isValid());auto source=action({},{});
        source.subprograms={{"中文",{control(ap::StepType::CallSubprogram,"child")},{}},{"child",{control(ap::StepType::Comment,"中文内容")},{}}};
        QString error;const auto bundle=ap::workflowSubprogramBundle(source,QStringLiteral("中文"),error);
        const auto path=directory.filePath(QStringLiteral("中文.apsub.json"));
        QVERIFY2(ap::saveWorkflowSubprogramBundle(path,bundle,error),qPrintable(error));QJsonObject restored;
        QVERIFY(ap::loadWorkflowSubprogramBundle(path,restored,error));QVERIFY(restored==bundle);
        QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));const auto original=file.readAll();file.close();
        QVERIFY(!ap::saveWorkflowSubprogramBundle(path,{},error));QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),original);file.close();
        QVERIFY(!ap::saveWorkflowSubprogramBundle(directory.filePath("missing/file.json"),bundle,error));
        QVERIFY(!ap::loadWorkflowSubprogramBundle(directory.filePath("missing.json"),restored,error));QVERIFY(restored==bundle);
        for(const auto& bytes:QList<QByteArray>{"{broken","[]","{}",QByteArray(8*1024*1024+1,' ')}){
            QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));QCOMPARE(file.write(bytes),qint64(bytes.size()));file.close();
            QVERIFY(!ap::loadWorkflowSubprogramBundle(path,restored,error));QVERIFY(!error.isEmpty());QVERIFY(restored==bundle);
        }
    }
    void unusedSubprogramCleanupUsesReachabilityIncludingDisabledCalls()
    {
        auto call=control(ap::StepType::CallSubprogram,"A");call.enabled=false;
        auto test=action({}, {control(ap::StepType::If,"false")});
        test.steps[0].otherwise={call};
        test.subprograms={{"A",{control(ap::StepType::CallSubprogram,"B")},{}},
            {"B",{control(ap::StepType::CallSubprogram,"A")},{}},
            {"unused",{control(ap::StepType::CallSubprogram,"orphan")},{}},
            {"orphan",{control(ap::StepType::CallSubprogram,"unused")},{}}};
        const auto before=test;const QStringList expected{"unused","orphan"};
        QCOMPARE(ap::unusedWorkflowSubprograms(test),expected);QVERIFY(test==before);
        QCOMPARE(ap::removeUnusedWorkflowSubprograms(test),expected);QCOMPARE(test.subprograms.size(),2);
        QVERIFY(test.steps==before.steps);QVERIFY(test.subprograms[0]==before.subprograms[0]);QVERIFY(test.subprograms[1]==before.subprograms[1]);
        QVERIFY(ap::removeUnusedWorkflowSubprograms(test).isEmpty());test.steps.clear();
        QCOMPARE(ap::removeUnusedWorkflowSubprograms(test),QStringList({"A","B"}));QVERIFY(test.subprograms.isEmpty());
    }
    void webSocketHandlerReferencesAndDataContract()
    {
        auto step=control(ap::StepType::WebSocketClient);
        step.parameters={{"operation","connect"},{"url","ws://127.0.0.1"},{"connectionId","test"},{"messageHandler","handle"}};
        auto source=action({},{step});
        source.subprograms={{"handle",{},{{"data",ap::VariableType::Text,{},{},true}}}};
        QVERIFY(ap::validateAction(source).contains("Data"));
        source.subprograms[0].variables[0].name="Data";
        QVERIFY(ap::validateAction(source).isEmpty());
        QString error;
        QVERIFY(!ap::removeWorkflowSubprogram(source,"handle",error));
        QVERIFY(ap::renameWorkflowSubprogram(source,"handle","reply",error));
        QCOMPARE(source.steps[0].parameters.value("messageHandler"),QString("reply"));
        QVERIFY(ap::unusedWorkflowSubprograms(source).isEmpty());
        source.steps[0].parameters["operation"]="status";
        QCOMPARE(ap::removeUnusedWorkflowSubprograms(source),QStringList({"reply"}));
    }
    void sseHandlerReferencesSurviveRenameCleanupAndBundleImport()
    {
        auto stream=control(ap::StepType::HttpRequest);
        stream.parameters={{"url","http://127.0.0.1/events"},{"useSse","true"},{"sseHandler","callback"}};
        auto source=action({},{control(ap::StepType::CallSubprogram,"fetch")});
        source.subprograms={{"fetch",{stream},{}},{"callback",{},{{"data",ap::VariableType::Text,{},{},true}}}};
        QVERIFY2(ap::validateAction(source).isEmpty(),qPrintable(ap::validateAction(source)));
        auto bad=source;
        bad.subprograms[1].variables[0].input=false;
        QVERIFY(ap::validateAction(bad).contains("data"));
        bad.subprograms.removeLast();
        QVERIFY(ap::validateAction(bad).contains("callback"));
        QString error,selected;
        QVERIFY(ap::unusedWorkflowSubprograms(source).isEmpty());
        QVERIFY(!ap::removeWorkflowSubprogram(source,"callback",error));
        QVERIFY(ap::renameWorkflowSubprogram(source,"callback","line",error));
        QCOMPARE(source.subprograms[0].steps[0].parameters.value("sseHandler"),QString("line"));
        const auto bundle=ap::workflowSubprogramBundle(source,"fetch",error);
        QCOMPARE(bundle.value("subprograms").toArray().size(),2);
        auto dest=action({},{control(ap::StepType::CallSubprogram,"fetch")});
        dest.subprograms={{"line",{},{}}};
        QVERIFY2(ap::importWorkflowSubprogramBundle(dest,bundle,selected,error),qPrintable(error));
        QCOMPARE(dest.subprograms[1].steps[0].parameters.value("sseHandler"),dest.subprograms[2].name);
        QCOMPARE(ap::removeUnusedWorkflowSubprograms(dest),QStringList({"line"}));
        dest.subprograms[0].steps[0].parameters["useSse"]="false";
        QCOMPARE(ap::removeUnusedWorkflowSubprograms(dest).size(),1);
    }
    void subprogramBundlesPreserveDependencyGraphsAndResolveCollisions()
    {
        auto call=control(ap::StepType::CallSubprogram,"B");
        auto back=control(ap::StepType::CallSubprogram,"A");back.enabled=false;
        auto branch=control(ap::StepType::If,"false",{call});branch.otherwise={back};
        auto source=action({},{});source.subprograms={{"A",{branch},{{"n",ap::VariableType::Integer,"1",{}}}},
            {"B",{back,control(ap::StepType::CallSubprogram,"A_副本")},{}}, {"A_副本",{},{}} ,{"unrelated",{},{}}};
        QString error;const auto bundle=ap::workflowSubprogramBundle(source,"A",error);QVERIFY2(!bundle.isEmpty(),qPrintable(error));
        QCOMPARE(bundle.value("subprograms").toArray().size(),3);
        auto destination=action({}, {control(ap::StepType::CallSubprogram,"A")});
        destination.subprograms={{"A",{control(ap::StepType::Comment,"destination")},{}},{"B",{},{}}};
        const auto before=destination;QString selected="unchanged";
        QVERIFY2(ap::importWorkflowSubprogramBundle(destination,bundle,selected,error),qPrintable(error));
        QCOMPARE(selected,QStringLiteral("A_副本2"));QCOMPARE(destination.subprograms.size(),5);
        QVERIFY(destination.steps==before.steps);QVERIFY(destination.subprograms[0]==before.subprograms[0]);
        const auto& imported=destination.subprograms[2];QCOMPARE(imported.name,selected);
        QCOMPARE(imported.steps[0].children[0].value,QStringLiteral("B_副本"));
        QCOMPARE(imported.steps[0].otherwise[0].value,selected);QVERIFY(!imported.steps[0].otherwise[0].enabled);
        QCOMPARE(destination.subprograms[3].steps[0].value,selected);
        QCOMPARE(destination.subprograms[3].steps[1].value,QStringLiteral("A_副本"));
        QCOMPARE(destination.subprograms[4].name,QStringLiteral("A_副本"));
        destination.subprograms[2].variables[0].initial="7";QCOMPARE(source.subprograms[0].variables[0].initial,QString("1"));
        QVERIFY(ap::importWorkflowSubprogramBundle(destination,bundle,selected,error));QCOMPARE(selected,QStringLiteral("A_副本3"));
        QCOMPARE(destination.subprograms.size(),8);
    }
    void subprogramBundlesRejectInvalidDataWithoutChangingOutputs()
    {
        auto source=action({},{});source.subprograms={{"A",{control(ap::StepType::CallSubprogram,"missing")},{}}};QString error;
        QVERIFY(ap::workflowSubprogramBundle(source,"A",error).isEmpty());QVERIFY(error.contains("missing"));
        QVERIFY(ap::workflowSubprogramBundle(source,"absent",error).isEmpty());
        source.subprograms[0].steps.clear();const auto valid=ap::workflowSubprogramBundle(source,"A",error);
        auto destination=action({},{});const auto before=destination;QString selected="kept";
        auto missing=valid;missing["root"]="missing";
        auto version=valid;version["version"]=1.5;
        auto dependency=valid;source.subprograms[0].steps={control(ap::StepType::CallSubprogram,"missing")};
        dependency["subprograms"]=ap::serializeSubprograms(source.subprograms);
        auto duplicate=valid;auto array=valid.value("subprograms").toArray();array.append(array[0]);duplicate["subprograms"]=array;
        auto malformed=valid;array=valid.value("subprograms").toArray();auto object=array[0].toObject();object["variables"]=true;array[0]=object;malformed["subprograms"]=array;
        for(const auto& bundle:QList<QJsonObject>{{},missing,version,dependency,duplicate,malformed}){
            QVERIFY(!ap::importWorkflowSubprogramBundle(destination,bundle,selected,error));QVERIFY(!error.isEmpty());
            QVERIFY(destination==before);QCOMPARE(selected,QString("kept"));
        }
        QVector<ap::Subprogram> parsed{{"kept",{},{}}};const auto saved=parsed;
        QVERIFY(!ap::deserializeSubprograms(array,parsed,error));QVERIFY(parsed==saved);
        while(destination.subprograms.size()<100)destination.subprograms.append({"s"+QString::number(destination.subprograms.size()),{}, {}});
        const auto full=destination;QVERIFY(!ap::importWorkflowSubprogramBundle(destination,valid,selected,error));QVERIFY(destination==full);
    }
    void importedSubprogramsExecuteIndependentlyAndRoundTrip()
    {
        auto inner=control(ap::StepType::CallSubprogram,"double");inner.inputs={{"n","{n}"}};inner.outputs={{"n","n"}};
        auto source=action({},{});const QVector<ap::Variable> vars{{"n",ap::VariableType::Integer,"0",{},true,true}};
        source.subprograms={{"outer",{inner,assign("n","$= n+1")},vars},{"double",{assign("n","$= n*2")},vars}};
        QString error,selected;const auto bundle=ap::workflowSubprogramBundle(source,"outer",error);
        auto test=action({{"n",ap::VariableType::Integer,"3",{}}},{});
        test.subprograms={{"outer",{assign("n","99")},vars},{"double",{assign("n","99")},vars}};
        QVERIFY(ap::importWorkflowSubprogramBundle(test,bundle,selected,error));inner.value=selected;
        test.steps={inner,control(ap::StepType::Return,"{n}")};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.returnValue(),QString("7"));
        auto doc=ap::starterDocument();test.id=doc.actions[0].id;doc.actions[0]=test;ap::Document restored;
        QVERIFY(ap::deserialize(ap::serialize(doc),restored,error));QVERIFY(restored==doc);
    }
    void subprogramUsagesIncludeDisabledBranchesRecursionAndHandlers()
    {
        using ap::StepType;
        auto call=control(StepType::CallSubprogram,"reader");
        call.parameters["note"]=QStringLiteral("读取文本");
        auto sse=control(StepType::HttpRequest);
        sse.parameters={{"useSse","true"},{"sseHandler","reader"}};
        auto ws=control(StepType::WebSocketClient);
        ws.parameters={{"operation","connect"},{"messageHandler","reader"}};
        auto disabled=control(StepType::Group,{}, {call,ws});
        disabled.enabled=false;
        auto branch=control(StepType::If,"true",{sse});
        branch.otherwise={disabled};
        auto ignoredWs=ws,ignoredSse=sse;
        ignoredWs.parameters["operation"]="close";
        ignoredSse.parameters["useSse"]="false";
        auto a=action({}, {branch,control(StepType::Comment,"reader"),ignoredWs,ignoredSse,
                          control(StepType::CallSubprogram,"reader2"),
                          control(StepType::CallSubprogram,ap::publicTarget("reader"))});
        auto recursive=call;
        recursive.enabled=false;
        a.subprograms={{"reader",{recursive}},{"reader2",{control(StepType::IfOnly,"true",{call})}},{"unused",{}}};
        const auto original=a;
        const auto uses=ap::localSubprogramUsages(a,"reader");
        QCOMPARE(uses.size(),5);
        QCOMPARE(uses[0].location,QStringLiteral("主程序/1/如果/1"));
        QVERIFY(uses[0].scope.isEmpty() && uses[0].enabled && uses[0].type==StepType::HttpRequest);
        QCOMPARE(uses[1].location,QStringLiteral("主程序/1/否则/1/1"));
        QCOMPARE(uses[1].note,QStringLiteral("读取文本"));
        QCOMPARE(uses[2].location,QStringLiteral("主程序/1/否则/1/2"));
        QVERIFY(!uses[1].enabled && !uses[2].enabled && uses[2].type==StepType::WebSocketClient);
        QCOMPARE(uses[3].location,QStringLiteral("子程序/reader/1"));
        QVERIFY(uses[3].scope=="reader" && !uses[3].enabled);
        QCOMPARE(uses[4].location,QStringLiteral("子程序/reader2/1/如果/1"));
        QVERIFY(uses[4].scope=="reader2" && uses[4].enabled);
        for(const auto& name:QStringList{"","unknown","unused",ap::publicTarget("reader")})
            QVERIFY(ap::localSubprogramUsages(a,name).isEmpty());
        QVERIFY(original==a);
        QString error;
        QVERIFY(ap::renameWorkflowSubprogram(a,"reader","next",error));
        QVERIFY(ap::localSubprogramUsages(a,"reader").isEmpty());
        QCOMPARE(ap::localSubprogramUsages(a,"next").size(),5);
    }
    void subprogramRenameUpdatesAllCallsAndPreservesLiterals()
    {
        auto call=control(ap::StepType::CallSubprogram,"child");call.inputs={{"child","child"}};call.outputs={{"child","child"}};
        auto disabled=call;disabled.enabled=false;
        auto branch=control(ap::StepType::If,"false",{call});branch.otherwise={disabled};
        auto test=action({{"child",ap::VariableType::Text,"child","child"}},
                         {branch,control(ap::StepType::Comment,"child"),assign("child","child")});
        test.subprograms={{"child",{control(ap::StepType::Group,"child",{call})},test.variables},{"other",{call},{}}};
        const auto original=test;QString error;
        QVERIFY(ap::renameWorkflowSubprogram(test,"child","子程序",error));QVERIFY(error.isEmpty());
        QCOMPARE(test.subprograms[0].name,QStringLiteral("子程序"));
        QCOMPARE(test.steps[0].children[0].value,QStringLiteral("子程序"));
        QCOMPARE(test.steps[0].otherwise[0].value,QStringLiteral("子程序"));QVERIFY(!test.steps[0].otherwise[0].enabled);
        QCOMPARE(test.subprograms[0].steps[0].children[0].value,QStringLiteral("子程序"));
        QCOMPARE(test.subprograms[1].steps[0].value,QStringLiteral("子程序"));
        QCOMPARE(test.steps[0].children[0].inputs,call.inputs);QCOMPARE(test.steps[0].children[0].outputs,call.outputs);
        QVERIFY(test.variables==original.variables);QVERIFY(test.subprograms[0].variables==original.variables);
        QVERIFY(test.steps[1]==original.steps[1]);QVERIFY(test.steps[2]==original.steps[2]);
        QCOMPARE(test.subprograms[0].steps[0].value,QString("child"));
        const auto before=test;
        for(const auto& invalid:QStringList{"other","bad name","",QString(81,'x')}){
            QVERIFY(!ap::renameWorkflowSubprogram(test,QStringLiteral("子程序"),invalid,error));QVERIFY(!error.isEmpty());QVERIFY(test==before);
        }
        QVERIFY(!ap::renameWorkflowSubprogram(test,"missing","newName",error));QVERIFY(test==before);
        QVERIFY(ap::renameWorkflowSubprogram(test,QStringLiteral("子程序"),QStringLiteral("子程序"),error));QVERIFY(error.isEmpty());QVERIFY(test==before);
    }
    void subprogramDuplicateAndDeleteRespectCallBoundaries()
    {
        auto call=control(ap::StepType::CallSubprogram,"child");
        auto group=control(ap::StepType::Group,{}, {call});group.otherwise={control(ap::StepType::CallSubprogram,"other")};
        auto test=action({}, {call});test.subprograms={{"child",{group},{{"n",ap::VariableType::Integer,"1",{}}}}, {"other",{},{}}};
        const auto original=test;QString error;
        QVERIFY(ap::duplicateWorkflowSubprogram(test,"child","副本",error));
        QVERIFY(test.steps==original.steps);QVERIFY(test.subprograms[0]==original.subprograms[0]);
        QCOMPARE(test.subprograms[2].steps[0].children[0].value,QStringLiteral("副本"));
        QCOMPARE(test.subprograms[2].steps[0].otherwise[0].value,QString("other"));
        test.subprograms[2].variables[0].initial="9";test.subprograms[2].steps[0].children[0].enabled=false;
        QVERIFY(test.subprograms[0]==original.subprograms[0]);
        auto before=test;QVERIFY(!ap::duplicateWorkflowSubprogram(test,"child","child",error));QVERIFY(test==before);
        QVERIFY(!ap::duplicateWorkflowSubprogram(test,"missing","new",error));QVERIFY(test==before);
        QVERIFY(!ap::duplicateWorkflowSubprogram(test,"child","bad name",error));QVERIFY(test==before);
        QVERIFY(!ap::removeWorkflowSubprogram(test,"child",error));QVERIFY(test==before);QVERIFY(error.contains("1"));
        test.steps[0].enabled=false;before=test;QVERIFY(!ap::removeWorkflowSubprogram(test,"child",error));QVERIFY(test==before);
        test.steps.clear();auto disabled=call;disabled.enabled=false;test.subprograms[1].steps={control(ap::StepType::Group,{}, {disabled})};
        before=test;QVERIFY(!ap::removeWorkflowSubprogram(test,"child",error));QVERIFY(test==before);
        test.subprograms[1].steps.clear();QVERIFY(ap::removeWorkflowSubprogram(test,"child",error)); // Only self recursion remains.
        QCOMPARE(test.subprograms.size(),2);QVERIFY(ap::removeWorkflowSubprogram(test,QStringLiteral("副本"),error));
        before=test;QVERIFY(!ap::removeWorkflowSubprogram(test,"missing",error));QVERIFY(test==before);
        while(test.subprograms.size()<100)test.subprograms.append({"s"+QString::number(test.subprograms.size()),{}, {}});
        before=test;QVERIFY(!ap::duplicateWorkflowSubprogram(test,"other","overflow",error));QVERIFY(test==before);
    }
    void subprogramRenameAndDuplicatePreserveExecutionAndPersistence()
    {
        auto call=control(ap::StepType::CallSubprogram,"child");call.inputs={{"n","{n}"}};call.outputs={{"n","n"}};
        auto test=action({{"n",ap::VariableType::Integer,"3",{}}},{call,control(ap::StepType::Return,"{n}")});
        test.subprograms={{"child",{assign("n","$= n+1")},{{"n",ap::VariableType::Integer,"0",{},true,true}}}};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);QString error;
        const auto run=[&]{done.clear();return runner.start(test,0)&&done.wait(1000)&&done[0][0].toBool();};
        QVERIFY(run());QCOMPARE(runner.returnValue(),QString("4"));
        QVERIFY(ap::renameWorkflowSubprogram(test,"child","新名称",error));QVERIFY(run());QCOMPARE(runner.returnValue(),QString("4"));
        QVERIFY(ap::duplicateWorkflowSubprogram(test,"新名称","独立副本",error));test.steps[0].value=QStringLiteral("独立副本");
        test.subprograms[0].steps[0].value="$= n+99";QVERIFY(run());QCOMPARE(runner.returnValue(),QString("4"));
        QVERIFY(ap::removeWorkflowSubprogram(test,"新名称",error));QVERIFY(run());QCOMPARE(runner.returnValue(),QString("4"));
        auto doc=ap::starterDocument();test.id=doc.actions[0].id;doc.actions[0]=test;ap::Document restored;
        QVERIFY2(ap::deserialize(ap::serialize(doc),restored,error),qPrintable(error));QVERIFY(restored==doc);
    }
    void postDelayPersistsAndRejectsInvalidValuesTransactionally()
    {
        auto leaf=control(ap::StepType::Comment,"leaf");leaf.postDelayMs=120;
        auto group=control(ap::StepType::Group,{}, {leaf});group.postDelayMs=60000;
        auto document=ap::starterDocument();document.actions[0].steps={group};
        document.actions[0].subprograms={{"child",{leaf},{}}};
        ap::Document restored;QString error;
        QVERIFY2(ap::deserialize(ap::serialize(document),restored,error),qPrintable(error));QVERIFY(restored==document);
        auto array=ap::serializeSteps({leaf});auto object=array[0].toObject();object.remove("postDelayMs");array[0]=object;
        QVector<ap::Step> parsed;QVERIFY(ap::deserializeSteps(array,parsed,error));QCOMPARE(parsed[0].postDelayMs,0);
        for(const auto& value:QList<QJsonValue>{-1,60001,1.5,"50",true,QJsonValue(QJsonValue::Null)}){
            object["postDelayMs"]=value;array[0]=object;parsed={leaf};
            QVERIFY(!ap::deserializeSteps(array,parsed,error));QVERIFY(parsed==QVector<ap::Step>{leaf});
        }
        for(auto type:{ap::StepType::Comment,ap::StepType::Wait,ap::StepType::ProcessText}){
            auto invalid=control(type,"{dynamic}");invalid.postDelayMs=-1;QVERIFY(!ap::validateStep(invalid).isEmpty());
        }
    }
    void postDelayFollowsLeafWaitAndContainerCompletion()
    {
        auto leaf=assign("n","1");leaf.postDelayMs=100;
        auto wait=control(ap::StepType::Wait,"80");wait.postDelayMs=60;
        auto group=control(ap::StepType::Group,{}, {assign("n","2")});group.postDelayMs=100;
        auto repeat=control(ap::StepType::Repeat,"2",{assign("n","$= {n}+1")});repeat.postDelayMs=100;
        auto branch=control(ap::StepType::If,"false",{assign("n","99")});branch.otherwise={assign("n","5")};branch.postDelayMs=100;
        auto disabled=control(ap::StepType::Comment);disabled.enabled=false;disabled.postDelayMs=60000;
        auto test=action({{"n",ap::VariableType::Integer,"0",{}}},{leaf,wait,group,repeat,branch,disabled,assign("n","6")});
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);QElapsedTimer elapsed;QVector<qint64> times;
        connect(&runner,&ap::ActionRunner::progress,&runner,[&]{times.append(elapsed.elapsed());});
        elapsed.start();QVERIFY(runner.start(test,0));QVERIFY(done.wait(2500));QVERIFY(done[0][0].toBool());
        QCOMPARE(times.size(),10);QVERIFY(times[1]-times[0]>=95);QVERIFY(times[2]-times[1]>=135);
        // Containers run children first, then delay before their following sibling.
        QVERIFY(times[4]-times[3]>=95);QVERIFY(times[7]-times[6]>=95);QVERIFY(times[9]-times[8]>=95);
        QCOMPARE(runner.variables().value("n").toLongLong(),6LL);
        auto empty=control(ap::StepType::Repeat,"0");empty.postDelayMs=100;
        test.steps={empty,assign("n","7")};done.clear();times.clear();elapsed.restart();
        QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(times[1]-times[0]>=95);
    }
    void postDelayHandlesCallsRecoveryDebugAndCancellation()
    {
        auto call=control(ap::StepType::CallSubprogram,"child");call.postDelayMs=100;
        auto test=action({{"n",ap::VariableType::Integer,"0",{}}},{call,assign("n","1")});
        test.subprograms={{"child",{control(ap::StepType::Return)},{}}};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);QElapsedTimer elapsed;QVector<qint64> times;
        connect(&runner,&ap::ActionRunner::progress,&runner,[&]{times.append(elapsed.elapsed());});
        const auto run=[&]{done.clear();times.clear();elapsed.restart();return runner.start(test,0)&&done.wait(2000);};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(times.size(),3);QVERIFY(times[2]-times[1]>=95);
        test.subprograms[0].steps={};QVERIFY(run());QVERIFY(times[1]-times[0]>=95);
        test.subprograms[0].steps={control(ap::StepType::CopyText,"{missing}")};test.steps[0].parameters={{"stopOnError","false"}};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(times.size(),2);QVERIFY(times[1]-times[0]>=95);
        auto group=control(ap::StepType::Group,{}, {control(ap::StepType::CopyText,"{missing}")});
        group.parameters={{"ignoreErrors","true"}};group.postDelayMs=100;test.steps={group,assign("n","2")};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(times.size(),2);QVERIFY(times[1]-times[0]>=95);
        auto script=control(ap::StepType::RunScript,"exit /b 0");script.arguments="cmd";script.postDelayMs=100;
        test.steps={script,assign("n","3")};QVERIFY(run());QVERIFY(done[0][0].toBool());QVERIFY(times[1]-times[0]>=95);
        auto delayed=assign("n","4");delayed.postDelayMs=100;
        test.steps={delayed,assign("n","5")};runner.setDebugMode(true);QSignalSpy paused(&runner,&ap::ActionRunner::debugPaused);
        done.clear();QVERIFY(runner.start(test,0));QVERIFY(paused.wait(1000));elapsed.restart();runner.stepOnce();
        QVERIFY(paused.wait(1000));QVERIFY(elapsed.elapsed()>=95);QCOMPARE(runner.variables().value("n").toLongLong(),4LL);
        runner.resume();QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());runner.setDebugMode(false);
        delayed.postDelayMs=60000;test.steps={delayed,assign("n","99")};done.clear();
        QVERIFY(runner.start(test,0));QTimer::singleShot(20,&runner,&ap::ActionRunner::cancel);
        QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());QCOMPARE(runner.variables().value("n").toLongLong(),4LL);
        test.steps={assign("n","6")};QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("n").toLongLong(),6LL);
        QTest::qWait(120);QCOMPARE(done.size(),1);
    }
    void postDelayRespectsLoopControlAndTerminalStops()
    {
        auto each=control(ap::StepType::Each,"{items}",{assign("n","$= {n}+1"),control(ap::StepType::Continue)});
        each.postDelayMs=100;each.output="item";each.children[1].postDelayMs=30;
        auto test=action({{"n",ap::VariableType::Integer,"0",{}},{"items",ap::VariableType::List,"json:[1,2]",{}},
                          {"item",ap::VariableType::Integer,"0",{}}},{each,assign("n","9")});
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);QElapsedTimer elapsed;QVector<qint64> times;
        connect(&runner,&ap::ActionRunner::progress,&runner,[&]{times.append(elapsed.elapsed());});
        const auto run=[&]{done.clear();times.clear();elapsed.restart();return runner.start(test,0)&&done.wait(1500);};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(times.size(),6);
        QVERIFY(times[3]-times[2]>=25);QVERIFY(times[5]-times[4]>=125);
        auto breaking=control(ap::StepType::Break);breaking.postDelayMs=40;
        auto skipped=control(ap::StepType::Group,{}, {breaking});skipped.postDelayMs=60000;
        each.children={skipped,assign("n","99")};test.steps={each,assign("n","10")};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(times.size(),4);QVERIFY(times[3]-times[2]>=135);
        auto stop=control(ap::StepType::Return,"done");stop.postDelayMs=60000;
        auto group=control(ap::StepType::Group,{}, {stop,assign("n","99")});group.postDelayMs=100;
        group.parameters={{"ignoreErrors","true"}};test.steps={group,assign("n","11")};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(times.size(),3);QVERIFY(times[2]-times[1]>=95);
        stop.parameters={{"operation","action"}};group.children={stop};test.steps={group,assign("n","99")};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(times.size(),2);QCOMPARE(runner.returnValue(),QString("done"));
        QCOMPARE(runner.variables().value("n").toLongLong(),0LL);
        // A natural container completion also delays an end-of-action completion.
        auto branch=control(ap::StepType::If,"false");branch.postDelayMs=100;test.steps={branch};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QVERIFY(elapsed.elapsed()-times[0]>=95);
    }
    void variableCleanupPreservesScopeInterfacesMappingsAndNestedReferences()
    {
        auto test=action({{"n",ap::VariableType::Integer,"0",{}},{"dead",ap::VariableType::Text,"",{}},
            {"dependency",ap::VariableType::Text,"",{}},{"used",ap::VariableType::Text,"$= dependency",{}},
            {"quicker_in_param",ap::VariableType::Text,"",{}},{"input",ap::VariableType::Text,"",{},true,false},
            {"cycleA",ap::VariableType::Text,"$= cycleB",{}},{"cycleB",ap::VariableType::Text,"$= cycleA",{}}},{});
        auto nested=control(ap::StepType::If,"false");nested.otherwise={assign("n","{used}")};nested.enabled=false;
        auto call=control(ap::StepType::CallSubprogram,"child");call.inputs={{"mapped","literal"}};
        test.steps={nested,call};
        test.subprograms={{"child",{control(ap::StepType::Comment,"dead")},
            {{"mapped",ap::VariableType::Text,"",{},true,false},{"output",ap::VariableType::Text,"",{},false,true},
             {"dead",ap::VariableType::Text,"",{}},{"n",ap::VariableType::Integer,"0",{}}}},
            {"other",{assign("n","0")},{{"n",ap::VariableType::Integer,"0",{}}}}};
        const auto before=test;QCOMPARE(ap::unusedWorkflowVariables(test,{}),QStringList({"dead","cycleA","cycleB"}));QVERIFY(test==before);
        auto draft=test;draft.subprograms[0].variables[0].input=false;
        QCOMPARE(ap::unusedWorkflowVariables(draft,"child"),QStringList({"dead","n"}));
        QCOMPARE(ap::unusedWorkflowVariables(test,"child"),QStringList({"dead","n"}));
        QCOMPARE(ap::removeUnusedWorkflowVariables(test,"missing"),QStringList());QVERIFY(test==before);
        QCOMPARE(ap::removeUnusedWorkflowVariables(test,{}),QStringList({"dead","cycleA","cycleB"}));QVERIFY(test.subprograms==before.subprograms);QVERIFY(test.steps==before.steps);
        QCOMPARE(ap::removeUnusedWorkflowVariables(test,"child"),QStringList({"dead","n"}));QCOMPARE(test.subprograms[0].variables.size(),2);
        QVERIFY(test.subprograms[1]==before.subprograms[1]);QVERIFY(ap::removeUnusedWorkflowVariables(test,{}).isEmpty());
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());
    }
    void variableUsageMatchesOnlyCurrentStepReferences()
    {
        auto step=assign("result","$$result={n}; key={obj.n}; literal={'n'}");
        QVERIFY(ap::stepUsesVariable(step,"n"));QVERIFY(ap::stepUsesVariable(step,"obj"));QVERIFY(ap::stepUsesVariable(step,"result"));
        QVERIFY(!ap::stepUsesVariable(step,"key"));QVERIFY(!ap::stepUsesVariable(step,"literal"));
        step.value="$= obj.n + obj['n'] + \"n\"";QVERIFY(!ap::stepUsesVariable(step,"n"));
        auto group=control(ap::StepType::Group,"n",{assign("n","{n}")});QVERIFY(!ap::stepUsesVariable(group,"n"));
        auto call=control(ap::StepType::CallSubprogram,"n");call.inputs={{"n","constant"}};call.outputs={{"n","result"}};
        QVERIFY(!ap::stepUsesVariable(call,"n"));QVERIFY(ap::stepUsesVariable(call,"result"));
        call.inputs["n"]="{n}";QVERIFY(ap::stepUsesVariable(call,"n"));
        auto data=control(ap::StepType::ListOperation);data.parameters={{"list","items"},{"result","n"},{"value","$$value={n}"},{"custom","{unused}"}};
        QVERIFY(ap::stepUsesVariable(data,"items"));QVERIFY(ap::stepUsesVariable(data,"n"));QVERIFY(!ap::stepUsesVariable(data,"unused"));
        QVERIFY(!ap::stepUsesVariable(data,{}));
    }
    void variableRenameRespectsExpressionAndLiteralBoundaries()
    {
        const auto rename=[](const QString& value){return ap::renamedVariableReference(value,"n","新值");};
        QCOMPARE(rename("n"),QStringLiteral("新值"));QCOMPARE(rename("{n}"),QStringLiteral("{新值}"));
        QCOMPARE(rename("$= n + {n} + nn + obj.n + obj[n] + obj['n'] + \"n\""),
                 QStringLiteral("$= 新值 + {新值} + nn + obj.n + obj[新值] + obj['n'] + \"n\""));
        QCOMPARE(rename("$$n={n} {obj.n} {obj[n]} {n=} { n } {[cliptext]}"),
                 QStringLiteral("$$n={新值} {obj.n} {obj[新值]} {新值=} { n } {[cliptext]}"));
        for(const auto& literal:{QString("n.txt"),QString("plain {n}"),QString("json:{\"n\":\"{n}\"}")})QCOMPARE(rename(literal),literal);
        QCOMPARE(ap::renamedVariableReference("$= 1e3+e3+obj.e3","e3","other"),QString("$= 1e3+other+obj.e3"));
        QCOMPARE(ap::renamedVariableReference("$= Math.Abs(Math) + true","Math","renamed"),QString("$= Math.Abs(renamed) + true"));
        QCOMPARE(ap::renamedVariableReference("$= \"escaped\\\"n\"+n+'n'","n","x"),QString("$= \"escaped\\\"n\"+x+'n'"));
        auto list=control(ap::StepType::ListOperation);list.parameters={{"list","n"},{"result","n"},{"operation","info"},{"value","{n}"},{"custom","{n}"}};
        auto comment=control(ap::StepType::Comment,"{n}");auto group=control(ap::StepType::Group,"{n}",{list});group.otherwise={assign("n","n")};
        auto a=action({{"n",ap::VariableType::Text,"{n}","n"}},{group,comment});QString error;
        QVERIFY(ap::renameWorkflowVariable(a,{},"n","新值",error));
        const auto& saved=a.steps[0].children[0];QCOMPARE(saved.parameters.value("list"),QStringLiteral("新值"));
        QCOMPARE(saved.parameters.value("result"),QStringLiteral("新值"));QCOMPARE(saved.parameters.value("value"),QStringLiteral("{新值}"));
        QCOMPARE(saved.parameters.value("custom"),QString("{n}"));QCOMPARE(a.steps[0].value,QString("{n}"));
        QCOMPARE(a.steps[1].value,QString("{n}"));QCOMPARE(a.variables[0].initial,QString("{n}"));QCOMPARE(a.variables[0].description,QString("n"));
        QCOMPARE(a.steps[0].otherwise[0].output,QStringLiteral("新值"));
        const auto before=a;QVERIFY(!ap::renameWorkflowVariable(a,{},"新值","bad name",error));QVERIFY(a==before);
        QVERIFY(!ap::renameWorkflowVariable(a,"missing","新值","x",error));QVERIFY(a==before);
        for(const auto& reserved:{QString("true"),QString("Math"),QString("quicker_in_param")}){
            QVERIFY(!ap::renameWorkflowVariable(a,{},"新值",reserved,error));QVERIFY(a==before);
        }
    }
    void variableRenamePreservesExecutionAcrossSubprogramScopes()
    {
        auto call=control(ap::StepType::CallSubprogram,"child");call.inputs={{"n","{n}"}};call.outputs={{"n","n"}};
        auto test=action({{"n",ap::VariableType::Integer,"3",{}},{"text",ap::VariableType::Text,{},{}}},
                         {call,assign("text","$$n={n}; child={obj.n}; quoted={'n'}"),control(ap::StepType::Return,"{text}")});
        test.variables.append({"obj",ap::VariableType::Dictionary,"n:KEY",{}});
        test.subprograms={{"child",{assign("n","$= n+1")},{{"n",ap::VariableType::Integer,"0",{},true,true}}},
                          {"other",{call},{{"n",ap::VariableType::Integer,"9",{}}}}};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);QString error;
        const auto run=[&]{done.clear();return runner.start(test,0)&&done.wait(1000)&&done[0][0].toBool();};
        QVERIFY(run());const auto result=runner.returnValue();QCOMPARE(result,QString("n=4; child=KEY; quoted=n"));
        QVERIFY(ap::renameWorkflowVariable(test,{},"n","总数",error));
        QCOMPARE(test.steps[0].inputs.value("n"),QStringLiteral("{总数}"));QCOMPARE(test.steps[0].outputs.value("n"),QStringLiteral("总数"));
        QCOMPARE(test.subprograms[0].variables[0].name,QString("n"));QVERIFY(run());QCOMPARE(runner.returnValue(),result);
        QVERIFY(ap::renameWorkflowVariable(test,"child","n","局部",error));
        QCOMPARE(test.steps[0].inputs.value(QStringLiteral("局部")),QStringLiteral("{总数}"));
        QCOMPARE(test.subprograms[0].steps[0].value,QStringLiteral("$= 局部+1"));
        QCOMPARE(test.subprograms[1].steps[0].inputs.value(QStringLiteral("局部")),QString("{n}"));
        QCOMPARE(test.subprograms[1].steps[0].outputs.value(QStringLiteral("局部")),QString("n"));
        QCOMPARE(test.subprograms[1].variables[0].name,QString("n"));QVERIFY(run());QCOMPARE(runner.returnValue(),result);
        auto self=call;self.inputs={{QStringLiteral("局部"),QStringLiteral("{局部}")}};self.outputs={{QStringLiteral("局部"),QStringLiteral("局部")}};
        test.subprograms[0].steps.append(self);QVERIFY(ap::renameWorkflowVariable(test,"child","局部","renamed",error));
        QCOMPARE(test.subprograms[0].steps.last().inputs.value("renamed"),QString("{renamed}"));
        QCOMPARE(test.subprograms[0].steps.last().outputs.value("renamed"),QString("renamed"));
        const auto before=test;QVERIFY(!ap::renameWorkflowVariable(test,{},"总数","text",error));QVERIFY(test==before);
        QVERIFY(!ap::renameWorkflowVariable(test,{},"missing","x",error));QVERIFY(test==before);
        test.steps[0].inputs.insert("collision","stale");const auto collision=test;
        QVERIFY(!ap::renameWorkflowVariable(test,"child","renamed","collision",error));QVERIFY(test==collision);
        auto doc=ap::starterDocument();test.id=doc.actions[0].id;doc.actions[0]=test;ap::Document restored;
        QVERIFY(ap::deserialize(ap::serialize(doc),restored,error));QVERIFY(restored==doc);
    }
    void groupResultBindingsAndRefactor()
    {
        auto group=control(ap::StepType::Group,"ok");
        group.parameters={{"isSuccess","ok"},{"errorMessage","reason"},{"note","reason"}};
        auto test=action({{"ok",ap::VariableType::Boolean},{"reason"}},{group});
        QVERIFY(ap::validateAction(test).isEmpty());
        QVERIFY(ap::unusedWorkflowVariables(test,{}).isEmpty());
        QString error;
        QVERIFY(ap::renameWorkflowVariable(test,{},"ok","passed",error));
        QVERIFY(ap::renameWorkflowVariable(test,{},"reason","why",error));
        const auto& saved=test.steps.first();
        QCOMPARE(saved.parameters.value("isSuccess"),QString("passed"));
        QCOMPARE(saved.parameters.value("errorMessage"),QString("why"));
        QCOMPARE(saved.value,QString("ok"));
        QCOMPARE(saved.parameters.value("note"),QString("reason"));
        for(const auto& invalid:QStringList{"unknown","passed","invalid name"}){
            test.steps[0].parameters["errorMessage"]=invalid;
            QVERIFY(!ap::validateAction(test).isEmpty());
        }
        group.parameters["executionMode"]="unsupported";
        QVERIFY(!ap::validateStep(group).isEmpty());
    }
    void groupResultSuccessFailureAndAtomicity()
    {
        using V=ap::VariableType;
        auto group=control(ap::StepType::Group);
        group.parameters={{"isSuccess","ok"},{"errorMessage","reason"},{"ignoreErrors","true"}};
        auto test=action({{"n",V::Integer,"1"},{"ok",V::Boolean,"false"},{"reason",V::Text,"old"},
                          {"bad",V::List,"keep"},{"after",V::Boolean}}, {});
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        const auto run=[&](const ap::Step& next,bool expected){
            done.clear();
            test.steps={next,assign("after","true")};
            QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));
            QVERIFY(done.wait(2500));
            QCOMPARE(done[0][0].toBool(),expected);
            QCOMPARE(runner.variables().value("after").toBool(),expected);
        };
        run(group,true);
        QVERIFY(runner.variables().value("ok").toBool());
        QVERIFY(runner.variables().value("reason").toString().isEmpty());
        for(const auto& mode:QStringList{"sequential","parallel","waitAny"}){
            auto testGroup=group;
            testGroup.parameters["executionMode"]=mode;
            testGroup.children={assign("n","23")};
            run(testGroup,true);
            QCOMPARE(runner.variables().value("n").toInt(),23);
            QVERIFY(runner.variables().value("ok").toBool());
            testGroup.children={assign("n","bad")};
            run(testGroup,true);
            QVERIFY(!runner.variables().value("ok").toBool());
            const auto reason=runner.variables().value("reason").toString();
            QVERIFY(!reason.isEmpty() && reason!="old");
            testGroup.parameters["ignoreErrors"]="false";
            run(testGroup,false);
            QCOMPARE(runner.variables().value("reason").toString(),reason);
        }
        group.children={assign("n","8")};
        group.parameters["errorMessage"]="bad";
        run(group,false);
        QVERIFY(!runner.variables().value("ok").toBool());
        QCOMPARE(runner.variables().value("n").toInt(),8);
        QCOMPARE(runner.variables().value("bad").toList(),QVariantList({"keep"}));
    }
    void groupNestedRecoveryAndReturn()
    {
        using V=ap::VariableType;
        auto inside=control(ap::StepType::Group,{}, {control(ap::StepType::Return,"reason"),assign("n","99")});
        inside.parameters={{"isSuccess","ok"},{"errorMessage","why"},{"ignoreErrors","true"}};
        auto outer=control(ap::StepType::Group,{}, {inside,assign("n","2")});
        outer.parameters={{"isSuccess","outerOk"},{"errorMessage","outerWhy"},{"ignoreErrors","true"}};
        auto test=action({{"n",V::Integer,"0"},{"ok",V::Boolean},{"why"},{"outerOk",V::Boolean},{"outerWhy"}},{outer});
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        const auto run=[&]{done.clear();return runner.start(test,0)&&done.wait(1500)&&done[0][0].toBool();};
        QVERIFY(run());
        QCOMPARE(runner.variables().value("n").toInt(),2);
        QVERIFY(runner.variables().value("ok").toBool());
        QVERIFY(runner.variables().value("outerOk").toBool());
        test.steps[0].children[0].children[0].parameters["markError"]="true";
        QVERIFY(run());
        QVERIFY(!runner.variables().value("ok").toBool());
        QVERIFY(runner.variables().value("why").toString().contains("reason"));
        QVERIFY(runner.variables().value("outerOk").toBool());
        test.steps[0].children[0].parameters["ignoreErrors"]="false";
        QVERIFY(run());
        QCOMPARE(runner.variables().value("n").toInt(),0);
        QVERIFY(!runner.variables().value("outerOk").toBool());
        QCOMPARE(runner.variables().value("why"),runner.variables().value("outerWhy"));
        inside.children={assign("n","bad")};
        test.subprograms={{"child",{inside},{{"n",V::Integer,"0"},{"ok",V::Boolean},{"why",V::Text,{}, {},false,true}}}};
        auto call=control(ap::StepType::CallSubprogram,"child");
        call.outputs={{"why","outerWhy"}};
        test.steps={call};
        QVERIFY(run());
        QVERIFY(!runner.variables().value("outerWhy").toString().isEmpty());
        QVERIFY(runner.variables().value("why").toString().isEmpty());
    }
    void parallelGroupRunsContainersInOrderAndReportsFailures()
    {
        using T=ap::StepType;
        using V=ap::VariableType;
        auto slow=control(T::Group,{}, {assign("x","one"),assign("copy","{x}"),assign("x","slow")});
        slow.postDelayMs=85;
        auto repeat=control(T::Repeat,"3",{assign("n","$= n+1")});
        auto condition=control(T::If,"true",{assign("x","fast"),assign("seen","{copy}")});
        condition.otherwise={assign("x","wrong")};
        auto call=control(T::CallSubprogram,"calc");
        call.inputs={{"local","{n}"}};
        call.outputs={{"local","result"}};
        auto disabled=assign("x","disabled");
        disabled.enabled=false;
        auto group=control(T::Group,{}, {slow,condition,repeat,call,disabled});
        group.parameters={{"executionMode","parallel"},{"isSuccess","ok"},{"errorMessage","why"}};
        auto test=action({{"n",V::Integer,"2"},{"x"},{"copy",V::Text,"old"},{"seen"},{"result",V::Integer,"0"},
                          {"ok",V::Boolean},{"why"}},{group,assign("seen","$${seen}:{x}")});
        test.subprograms={{"calc",{assign("local","$= local*2")},{{"local",V::Integer,"0",{},true,true}}}};
        ap::ActionRunner runner;
        runner.setDebugMode(true,false);
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        const auto run=[&]{
            done.clear();
            QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));
            QVERIFY(done.wait(3000));
            QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
            QCOMPARE(done.size(),1);
        };
        QElapsedTimer elapsed;
        elapsed.start();
        run();
        QVERIFY(elapsed.elapsed()>=80);
        QCOMPARE(runner.variables().value("x").toString(),QString("fast"));
        QCOMPARE(runner.variables().value("copy").toString(),QString("one"));
        QCOMPARE(runner.variables().value("seen").toString(),QString("old:fast"));
        QCOMPARE(runner.variables().value("n").toInt(),5);
        QCOMPARE(runner.variables().value("result").toInt(),4);
        QVERIFY(runner.variables().value("ok").toBool());
        QCOMPARE(runner.debugLog().records().size(),2);
        QCOMPARE(runner.debugLog().records().first().after.value("x"),QString("fast"));
        auto fail=control(T::Return,"first");
        fail.parameters["markError"]="true";
        auto other=fail;
        other.value="second";
        group.children={control(T::Group,{}, {control(T::Wait,"50"),fail}),other,repeat};
        group.parameters["ignoreErrors"]="true";
        test.steps={group};
        run();
        QVERIFY(!runner.variables().value("ok").toBool());
        QCOMPARE(runner.variables().value("n").toInt(),5);
        QVERIFY(runner.variables().value("why").toString().contains("first"));
        QCOMPARE(runner.debugLog().records().first().status,QString("ignored"));
        for(const auto& mode:QStringList{"parallel","waitAny"}){
            test.steps[0].parameters["executionMode"]=mode;
            test.steps[0].children={disabled};
            run();
            QVERIFY(runner.variables().value("ok").toBool());
            QVERIFY(runner.variables().value("x").toString().isEmpty());
        }
    }
    void waitAnyContinuesInBackgroundAndSurvivesNormalReturn()
    {
        using T=ap::StepType;
        using V=ap::VariableType;
        auto slow=control(T::Group,{}, {control(T::Wait,"150"),assign("late","done"),control(T::LoadPage,"late-page")});
        auto group=control(T::Group,{}, {slow,control(T::Wait,"15")});
        group.parameters={{"executionMode","waitAny"},{"isSuccess","ok"},{"errorMessage","why"}};
        auto test=action({{"late",V::Text,"initial",{},false,false,true},{"early"},{"ok",V::Boolean},{"why"}},
            {group,assign("early","{late}"),control(T::LoadPage,"early-page"),control(T::Wait,"320")});
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QStringList pages;
        ap::ActionRunner runner;
        runner.setPageLoader([&](const QString& page,QString&){pages.append(page);return true;});
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.setStateDirectory(dir.path()));
        const auto run=[&]{
            done.clear();
            pages.clear();
            QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));
            QVERIFY(done.wait(2500));
            QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
            QCOMPARE(runner.variables().value("early").toString(),QString("initial"));
            QVERIFY(runner.variables().value("ok").toBool());
        };
        run();
        QCOMPARE(pages,QStringList({"early-page","late-page"}));
        QCOMPARE(runner.variables().value("late").toString(),QString("done"));
        test.id=ap::newId();
        test.steps.last()=control(T::Return,"finished");
        run();
        QCOMPARE(pages,QStringList({"early-page"}));
        QVERIFY(!runner.busy());
        QTRY_COMPARE_WITH_TIMEOUT(runner.variables().value("late").toString(),QString("done"),1500);
        QCOMPARE(pages,QStringList({"early-page","late-page"}));
        QCOMPARE(done.size(),1);
        QCOMPARE(runner.returnValue(),QString("finished"));
        QString value,error;
        bool found=false;
        QVERIFY(runner.flushState(error));
        QVERIFY(ap::VariableStateStore(dir.path()).read(test.id,false,"$var:late",value,found,error));
        QVERIFY(found);
        QCOMPARE(value,QString("done"));
    }
    void waitAnyCancellationAndRestartDiscardPendingBranches()
    {
        using T=ap::StepType;
        auto slow=control(T::Group,{}, {control(T::Wait,"180"),assign("value","stale"),control(T::LoadPage,"stale")});
        auto group=control(T::Group,{}, {slow,control(T::Wait,"10")});
        group.parameters["executionMode"]="waitAny";
        auto test=action({{"value"}},{group,assign("value","ready"),control(T::Wait,"30000")});
        QStringList pages;
        ap::ActionRunner runner;
        runner.setPageLoader([&](const QString& page,QString&){pages.append(page);return true;});
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0));
        QTRY_COMPARE_WITH_TIMEOUT(runner.variables().value("value").toString(),QString("ready"),1000);
        runner.cancel();
        QCOMPARE(done.size(),1);
        QVERIFY(!done[0][0].toBool());
        test.steps.removeLast();
        for(int i=0;i<2;++i){
            QVERIFY(runner.start(test,0));
            QVERIFY(done.wait(1500));
            QVERIFY(done.last()[0].toBool());
            if(!i)runner.cancel();
        }
        test.steps={assign("value","fresh"),control(T::Wait,"320")};
        QVERIFY(runner.start(test,0));
        QVERIFY(done.wait(1500));
        QCOMPARE(done.size(),4);
        QVERIFY(pages.isEmpty());
        QCOMPARE(runner.variables().value("value").toString(),QString("fresh"));
    }
    void waitAnyMergesOnlyIntoOriginalInvocation()
    {
        using T=ap::StepType;
        using V=ap::VariableType;
        auto slow=control(T::Group,{}, {control(T::Wait,"120"),assign("v","late"),control(T::LoadPage,"late")});
        auto group=control(T::Group,{}, {slow,control(T::Wait,"10")});
        group.parameters["executionMode"]="waitAny";
        auto pause=control(T::CallSubprogram,"pause");
        auto call=control(T::CallSubprogram,"task");
        call.outputs={{"v","result"}};
        auto test=action({{"v",V::Text,"root"},{"result"}},{group,call});
        test.subprograms={{"task",{group,pause},{{"v",V::Text,"local",{},false,true},{"start",V::Boolean,"false",{},true}}},
                          {"pause",{control(T::Wait,"300")},{{"v",V::Text,"other"}}}};
        QStringList pages;
        ap::ActionRunner runner;
        runner.setPageLoader([&](const QString& page,QString&){pages.append(page);return true;});
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        const auto run=[&]{
            pages.clear();
            done.clear();
            QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));
            QVERIFY(done.wait(2500));
            QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        };
        run();
        QCOMPARE(pages.size(),2);
        QCOMPARE(runner.variables().value("v").toString(),QString("late"));
        QCOMPARE(runner.variables().value("result").toString(),QString("late"));
        auto fork=control(T::If,"{start}",{group});
        fork.otherwise={pause};
        test.subprograms[0].steps={fork};
        test.steps={call,call};
        test.steps[0].inputs={{"start","true"}};
        run();
        QCOMPARE(pages.size(),1);
        QCOMPARE(runner.variables().value("v").toString(),QString("root"));
        QCOMPARE(runner.variables().value("result").toString(),QString("local"));
    }
    void waitAnyNestedInBranchContinuesAfterJoin()
    {
        using T=ap::StepType;
        auto slow=control(T::Group,{}, {control(T::Wait,"120"),assign("late","done"),control(T::LoadPage,"late-page")});
        auto inner=control(T::Group,{}, {slow,control(T::Wait,"10")});
        inner.parameters["executionMode"]="waitAny";
        auto outer=control(T::Group,{}, {inner,control(T::Wait,"25")});
        outer.parameters["executionMode"]="parallel";
        auto test=action({{"late"},{"item"}},{outer,control(T::LoadPage,"after"),control(T::Wait,"300")});
        QStringList pages;
        ap::ActionRunner runner;
        runner.setPageLoader([&](const QString& page,QString&){pages.append(page);return true;});
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        for(int i=0;i<3;++i){
            pages.clear();
            done.clear();
            if(i){
                auto each=control(T::Each,"json:[1]",{inner});
                each.output="item";
                each.parameters={{"useThreads","true"},{"independentContext",i==2?"true":"false"}};
                test.steps[0]=each;
            }
            QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));
            QVERIFY(done.wait(2500));
            QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
            QCOMPARE(pages,QStringList({"after","late-page"}));
            QCOMPARE(runner.variables().value("late").toString(),i==2?QString():QString("done"));
        }
    }
    void waitAnyFirstFailureAndStopAction()
    {
        using T=ap::StepType;
        auto slow=control(T::Group,{}, {control(T::Wait,"100"),assign("late","done")});
        auto fail=control(T::Return,"winning-error");
        fail.parameters["markError"]="true";
        auto group=control(T::Group,{}, {slow,fail});
        group.parameters={{"executionMode","waitAny"},{"ignoreErrors","true"},{"isSuccess","ok"},{"errorMessage","why"}};
        auto test=action({{"why"},{"ok",ap::VariableType::Boolean,"true"},{"late"},{"after"}},
                         {group,assign("after","yes"),control(T::Wait,"220")});
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));
        QVERIFY(done.wait(2000));
        QVERIFY(done[0][0].toBool());
        QVERIFY(!runner.variables().value("ok").toBool());
        QVERIFY(runner.variables().value("why").toString().contains("winning-error"));
        QCOMPARE(runner.variables().value("after").toString(),QString("yes"));
        QCOMPARE(runner.variables().value("late").toString(),QString("done"));
        for(const auto& mode:QStringList{"parallel","waitAny"}){
            test.steps[0].parameters["executionMode"]=mode;
            test.steps[0].children[1].parameters["operation"]="action";
            done.clear();
            QVERIFY(runner.start(test,0));
            QVERIFY(done.wait(1500));
            QCOMPARE(done.size(),1);
            QVERIFY(!done[0][0].toBool());
            QCOMPARE(runner.returnValue(),QString("winning-error"));
            QVERIFY(runner.variables().value("after").toString().isEmpty());
            QVERIFY(runner.variables().value("late").toString().isEmpty());
        }
    }
    void ignoringGroupSkipsRemainderAndPreservesCompletedValues()
    {
        auto group=control(ap::StepType::Group,"label",{assign("n","1"),control(ap::StepType::CopyText,"{missing}"),assign("n","99")});
        group.parameters={{"ignoreErrors","true"}};
        auto test=action({{"n",ap::VariableType::Integer,"0",{}}},{group,assign("n","$= {n}+10")});
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        const auto run=[&]{done.clear();return runner.start(test,0)&&done.wait(1000);};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("n").toLongLong(),11LL);
        test.steps[0].parameters.clear();QVERIFY(run());QVERIFY(!done[0][0].toBool());QCOMPARE(runner.variables().value("n").toLongLong(),1LL);
        test.steps[0]=group;
        for(const auto& marked:{QString("false"),QString("true")}){
            auto stop=control(ap::StepType::Return,"ignored result");stop.parameters={{"markError",marked}};
            test.steps[0].children[1]=stop;QVERIFY(run());QVERIFY(done[0][0].toBool());
            QCOMPARE(runner.variables().value("n").toLongLong(),11LL);QVERIFY(runner.returnValue().isEmpty());
        }
        // Only the closest ignoring group is abandoned; an enclosing loop continues.
        auto nested=group;nested.children={assign("n","$= {n}+1"),control(ap::StepType::CopyText,"{missing}"),assign("n","99")};
        auto outer=group;outer.children={nested,assign("n","$= {n}+10")};
        test.steps={control(ap::StepType::Repeat,"3",{outer})};QVERIFY(run());QVERIFY(done[0][0].toBool());
        QCOMPARE(runner.variables().value("n").toLongLong(),33LL);
        // Loop setup failures also leave the group instead of retrying the loop.
        auto repeat=control(ap::StepType::Repeat,"-1");repeat.arguments="{missing}";
        test.steps={group,assign("n","$= {n}+10")};test.steps[0].children={assign("n","1"),repeat,assign("n","99")};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("n").toLongLong(),11LL);
        auto invalid=group;invalid.parameters["ignoreErrors"]="yes";QVERIFY(!ap::validateStep(invalid).isEmpty());
        invalid.enabled=false;QVERIFY(ap::validateStep(invalid).isEmpty());
        auto doc=ap::starterDocument();test.id=doc.actions[0].id;doc.actions[0]=test;ap::Document restored;QString error;
        QVERIFY2(ap::deserialize(ap::serialize(doc),restored,error),qPrintable(error));QVERIFY(restored==doc);
    }
    void ignoringGroupsRespectSubprogramBoundariesAndStops()
    {
        auto call=control(ap::StepType::CallSubprogram,"child");call.outputs={{"value","result"}};
        auto group=control(ap::StepType::Group,{}, {call,assign("result","99")});group.parameters={{"ignoreErrors","true"}};
        auto test=action({{"result",ap::VariableType::Integer,"1",{}}},{group,assign("result","$= {result}+10")});
        test.subprograms={{"child",{assign("value","5"),control(ap::StepType::CopyText,"{missing}")},
                           {{"value",ap::VariableType::Integer,"0",{},false,true}}}};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        const auto run=[&]{done.clear();return runner.start(test,0)&&done.wait(1000);};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("result").toLongLong(),11LL);
        QVERIFY(!runner.variables().contains("value"));
        // A child return does not exit a group in its caller.
        test.subprograms[0].steps[1]=control(ap::StepType::Return);QVERIFY(run());QVERIFY(done[0][0].toBool());
        QCOMPARE(runner.variables().value("result").toLongLong(),109LL);
        // A group in the child handles the failure before the call's failure policy.
        auto localGroup=group;localGroup.children={assign("value","5"),control(ap::StepType::CopyText,"{missing}"),assign("value","99")};
        test.steps={call,assign("result","$= {result}+10")};test.subprograms[0].steps={localGroup,assign("value","$= {value}+2")};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("result").toLongLong(),17LL);
        // A continuing child call handles failure before its caller's group does.
        test.steps={group,assign("result","$= {result}+10")};test.steps[0].children[0].parameters={{"stopOnError","false"}};
        test.subprograms[0].steps={control(ap::StepType::CopyText,"{missing}")};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("result").toLongLong(),109LL);
        // Explicit whole-action stop and user cancellation stay terminal.
        auto stop=control(ap::StepType::Return,"whole");stop.parameters={{"operation","action"},{"markError","true"}};
        test.subprograms[0].steps={localGroup};test.subprograms[0].steps[0].children={stop};
        QVERIFY(run());QVERIFY(!done[0][0].toBool());QCOMPARE(runner.returnValue(),QString("whole"));
        QCOMPARE(runner.variables().value("result").toLongLong(),1LL);
        test.subprograms[0].steps[0].children={control(ap::StepType::Wait,"1000")};done.clear();QVERIFY(runner.start(test,0));
        QTimer::singleShot(20,&runner,&ap::ActionRunner::cancel);QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());
        QTest::qWait(20);QCOMPARE(done.size(),1);QVERIFY(!runner.busy());
    }
    void ignoringGroupRecoversFromAsyncScriptAndPausesAtNextStep()
    {
        auto script=control(ap::StepType::RunScript,"exit /b 8");script.arguments="cmd";
        auto group=control(ap::StepType::Group,{}, {script,assign("n","99")});group.parameters={{"ignoreErrors","true"}};
        auto next=script;next.value="exit /b 0";
        auto test=action({{"n",ap::VariableType::Integer,"0",{}}},{group,next,assign("n","10")});
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0));QVERIFY(done.wait(3000));QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        QCOMPARE(runner.variables().value("n").toLongLong(),10LL);QTest::qWait(20);QCOMPARE(done.size(),1);
        test.steps={group,assign("n","2")};test.steps[0].children={control(ap::StepType::CopyText,"{missing}")};
        runner.setDebugMode(true);QSignalSpy paused(&runner,&ap::ActionRunner::debugPaused);done.clear();
        QVERIFY(runner.start(test,0));QVERIFY(paused.wait(1000));runner.stepOnce();QVERIFY(paused.wait(1000));
        runner.stepOnce();QVERIFY(paused.wait(1000));QCOMPARE(paused.last()[0].toString(),QStringLiteral("主程序/2"));
        QCOMPARE(runner.variables().value("n").toLongLong(),0LL);runner.resume();QVERIFY(done.wait(1000));
        QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("n").toLongLong(),2LL);
    }
    void callCollectionsNestedAliasesAndIdentity()
    {
        using T=ap::StepType;
        using V=ap::VariableType;
        auto append=control(T::ListOperation);
        append.parameters={{"operation","add"},{"list","first"},{"result","first"},{"value","alpha"}};
        auto set=control(T::DictionaryOperation);
        set.parameters={{"operation","set"},{"dictionary","table"},{"key","added"},{"value","{second}"},{"result","table"}};
        auto more=append;
        more.parameters={{"operation","add"},{"list","second"},{"value","beta"}};
        auto outer=control(T::CallSubprogram,"outer");
        outer.inputs={{"a","items"},{"b","{items}"},{"map","$= {data}"},{"same","$= other"}};
        outer.outputs={{"snapshot","observed"}};
        auto inner=control(T::CallSubprogram,"inner");
        inner.inputs={{"first","a"},{"second","$= (b)"},{"table","map"}};
        auto test=action({{"items",V::List,"base"},{"other",V::List,"base"},{"data",V::Dictionary},{"observed"}},
                         {outer,control(T::Comment,"after")});
        test.subprograms={
            {"outer",{inner,assign("snapshot","$$a={a} b={b} other={same}")},
             {{"a",V::List,"",{},true},{"b",V::List,"",{},true},{"map",V::Dictionary,"",{},true},
              {"same",V::List,"",{},true},{"snapshot",V::Text,"",{},false,true}}},
            {"inner",{append,set,more,control(T::Return)},
             {{"first",V::List,"",{},true},{"second",V::Object,"",{},true},{"table",V::Dictionary,"",{},true}}}};
        ap::ActionRunner runner;
        runner.setDebugMode(true);
        QSignalSpy done(&runner,&ap::ActionRunner::finished),paused(&runner,&ap::ActionRunner::debugPaused);
        QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));
        QVERIFY(paused.wait(1500));
        runner.stepOver();
        QVERIFY(paused.wait(1500));
        QVERIFY(runner.activeScope().isEmpty());
        const auto values=runner.variables();
        QCOMPARE(values.value("items").toList(),QVariantList({"base","alpha","beta"}));
        QCOMPARE(values.value("data").toMap().value("added").toList(),QVariantList({"base","alpha"}));
        QCOMPARE(values.value("other").toList(),QVariantList({"base"}));
        QCOMPARE(values.value("observed").toString(),QString(R"(a=["base","alpha","beta"] b=["base","alpha","beta"] other=["base"])"));
        const auto& record=runner.debugLog().records().first();
        QCOMPARE(record.before.value("items"),QString(R"(["base"])"));
        QCOMPARE(record.after.value("items"),QString(R"(["base","alpha","beta"])"));
        runner.resume();
        QVERIFY(done.wait(1500));
        QVERIFY(done[0][0].toBool());
    }
    void callCollectionsCopiesRebindingAndProjections()
    {
        using T=ap::StepType;
        using V=ap::VariableType;
        const auto add=[](const QString& list,const QString& value){
            auto step=control(T::ListOperation);
            step.parameters={{"operation","add"},{"list",list},{"value",value}};
            return step;
        };
        auto sort=control(T::ListOperation);
        sort.parameters={{"operation","sort"},{"list","y"},{"result","y"}};
        auto set=control(T::DictionaryOperation);
        set.parameters={{"operation","set"},{"dictionary","dict"},{"key","key"},{"value","local"}};
        auto call=control(T::CallSubprogram,"change");
        call.inputs={{"x","{items}"},{"y","items"},{"z","items"},{"dict","data"},
                     {"literal","json:[\"b\",\"a\"]"},{"projected","$= {nested}.list"}};
        call.outputs={{"x","fromX"},{"y","fromY"},{"dict","fromMap"}};
        auto test=action({{"items",V::List,"b\na"},{"data",V::Dictionary,"key:root"},
                          {"nested",V::Dictionary,R"(json:{"list":["b","a"]})"},
                          {"fromX",V::List},{"fromY",V::List},{"fromMap",V::Dictionary}}, {call});
        test.subprograms={{"change",
            {assign("x","x"),add("x","copy"),sort,add("y","sorted"),add("z","shared"),
             assign("dict","{dict}"),set,add("literal","literal"),add("projected","projected")},
            {{"x",V::List,"",{},true,true},{"y",V::List,"",{},true,true},{"z",V::List,"",{},true},
             {"dict",V::Dictionary,"",{},true,true},{"literal",V::List,"",{},true},{"projected",V::List,"",{},true}}}};
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));
        QVERIFY(done.wait(1500));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        const auto values=runner.variables();
        QCOMPARE(values.value("items").toList(),QVariantList({"b","a","shared"}));
        QCOMPARE(values.value("fromX").toList(),QVariantList({"b","a","copy"}));
        QCOMPARE(values.value("fromY").toList(),QVariantList({"a","b","sorted"}));
        QCOMPARE(values.value("data").toMap().value("key").toString(),QString("root"));
        QCOMPARE(values.value("fromMap").toMap().value("key").toString(),QString("local"));
        QCOMPARE(values.value("nested").toMap().value("list").toList(),QVariantList({"b","a"}));
    }
    void callCollectionsFailuresCancellationAndState()
    {
        using T=ap::StepType;
        using V=ap::VariableType;
        auto append=control(T::ListOperation);
        append.parameters={{"operation","add"},{"list","local"},{"value","committed"}};
        auto invalid=append;
        invalid.parameters["value"]="discarded";
        invalid.parameters["count"]="bad";
        auto call=control(T::CallSubprogram,"change");
        call.parameters={{"stopOnError","false"},{"isSuccess","ok"}};
        call.inputs={{"local","items"}};
        call.outputs={{"partial","result"}};
        auto test=action({{"items",V::List,"",{},false,false,true},{"ok",V::Boolean,"true"},{"result",V::Text,"old"}},
                         {call});
        test.subprograms={{"change",{append,invalid},
            {{"local",V::List,"",{},true},{"partial",V::Text,"uncommitted",{},false,true},{"bad",V::Dictionary}}}};
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        ap::ActionRunner runner;
        QVERIFY(runner.setStateDirectory(directory.path()));
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        const auto check=[&](int committed,bool status){
            const auto items=runner.variables().value("items").toList();
            QCOMPARE(items.size(),committed);
            QCOMPARE(items.count("committed"),committed);
            QCOMPARE(runner.variables().value("ok").toBool(),status);
            QCOMPARE(runner.variables().value("result").toString(),QString("old"));
        };
        QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));
        QVERIFY(done.wait(1500));
        QVERIFY(done[0][0].toBool());
        check(1,false);
        done.clear();
        test.steps[0].parameters["stopOnError"]="true";
        QVERIFY(runner.start(test,0));
        QVERIFY(done.wait(1500));
        QVERIFY(!done[0][0].toBool());
        check(2,false);
        done.clear();
        test.subprograms[0].steps[1]=control(T::Wait,"60000");
        runner.setDebugMode(true,false);
        runner.setBreakpoints({QStringLiteral("子程序/change/2")});
        QSignalSpy paused(&runner,&ap::ActionRunner::debugPaused);
        QVERIFY(runner.start(test,0));
        QVERIFY(paused.wait(1500));
        runner.cancel();
        QCOMPARE(done.size(),1);
        QVERIFY(!done[0][0].toBool());
        check(3,true);
        QString error;
        QVERIFY2(runner.flushState(error),qPrintable(error));
        ap::ActionRunner restored;
        QVERIFY(restored.setStateDirectory(directory.path()));
        test.steps={control(T::Comment,"read")};
        QSignalSpy saved(&restored,&ap::ActionRunner::finished);
        QVERIFY(restored.start(test,0));
        QVERIFY(saved.wait(1500));
        QVERIFY(saved[0][0].toBool());
        QCOMPARE(restored.variables().value("items").toList(),runner.variables().value("items").toList());
    }
    void callCollectionsThreadedEachRefreshesNestedInputs()
    {
        using T=ap::StepType;
        using V=ap::VariableType;
        auto append=control(T::ListOperation);
        append.parameters={{"operation","add"},{"list","local"},{"value","{key}"}};
        auto set=control(T::DictionaryOperation);
        set.parameters={{"operation","set"},{"dictionary","dict"},{"key","{key}"},{"value","yes"}};
        auto call=control(T::CallSubprogram,"change");
        call.inputs={{"input","items"},{"info","data"},{"item","current"}};
        auto nested=control(T::CallSubprogram,"nested");
        nested.inputs={{"local","input"},{"dict","info"},{"key","item"}};
        auto each=control(T::Each,R"(json:["a","b","c"])",{call});
        each.output="current";
        each.parameters={{"useThreads","true"}};
        auto test=action({{"items",V::List},{"data",V::Dictionary},{"current"}},{each});
        test.subprograms={{"change",{nested},{{"input",V::List,"",{},true},{"info",V::Dictionary,"",{},true},{"item",V::Text,"",{},true}}},
                          {"nested",{control(T::Wait,"180"),append,set,assign("local","json:[]"),append},
                           {{"local",V::List,"",{},true},{"dict",V::Dictionary,"",{},true},{"key",V::Text,"",{},true}}}};
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        for(const auto& mode:QStringList{"true","false"}){
            test.steps[0].parameters["independentContext"]=mode;
            done.clear();
            QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));
            QVERIFY(done.wait(3000));
            QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
            auto items=runner.variables().value("items").toStringList();
            items.sort();
            QCOMPARE(items,QStringList({"a","b","c"}));
            QCOMPARE(runner.variables().value("data").toMap(),QVariantMap({{"a","yes"},{"b","yes"},{"c","yes"}}));
        }
    }
    void callCollectionsGroupAndLateReplacement()
    {
        using T=ap::StepType;
        using V=ap::VariableType;
        auto append=control(T::ListOperation);
        append.parameters={{"operation","add"},{"list","local"},{"value","child"}};
        auto call=control(T::CallSubprogram,"change");
        call.inputs={{"local","items"}};
        auto group=control(T::Group,{}, {control(T::Wait,"10"),append});
        group.parameters["executionMode"]="parallel";
        auto test=action({{"items",V::List,"root"}},{call});
        test.subprograms={{"change",{group,append},{{"local",V::List,"",{},true}}}};
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        const auto run=[&](const QVariantList& expected){
            done.clear();
            QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));
            QVERIFY(done.wait(2500));
            QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
            QCOMPARE(runner.variables().value("items").toList(),expected);
        };
        run({"root","child","child"});
        // A background write to the suspended caller must update aliases only
        // while the invocation still refers to that exact collection.
        auto late=append;
        late.parameters["list"]="items";
        late.parameters["value"]="late";
        group.parameters["executionMode"]="waitAny";
        group.children[1]=control(T::Group,{}, {control(T::Wait,"100"),late});
        test.steps={group,call};
        test.subprograms[0].steps={control(T::Wait,"230"),append};
        run({"root","late","child"});
        test.steps[0].children[1].children[1]=assign("items","replacement");
        run({"replacement"});
        test.steps[0].children[1].children[1]=late;
        test.steps.insert(1,assign("items","replacement"));
        run({"replacement","child"});
    }
    void callCollectionsGroupMutationsAndOutputConversionFailure()
    {
        using T=ap::StepType;
        using V=ap::VariableType;
        auto add=control(T::ListOperation);
        add.parameters={{"operation","add"},{"list","first"},{"value","one"},{"result","first"}};
        auto set=control(T::DictionaryOperation);
        set.parameters={{"operation","setText"},{"dictionary","table"},{"key","saved"},{"value","yes"}};
        auto group=control(T::Group,{}, {add,set});
        group.parameters["executionMode"]="parallel";
        auto replace=control(T::Group,{}, {assign("first","local"),add});
        auto call=control(T::CallSubprogram,"edit");
        call.inputs={{"first","items"},{"alias","items"},{"table","data"}};
        call.outputs={{"first","copy"},{"z","number"}};
        call.parameters={{"isSuccess","ok"},{"stopOnError","false"}};
        auto test=action({{"items",V::List},{"data",V::Dictionary},{"copy",V::List,"original"},
                          {"number",V::Integer,"6"},{"ok",V::Boolean,"true"}}, {call});
        auto second=group;
        second.children={replace};
        add.parameters["list"]="alias";
        add.parameters["result"]="alias";
        add.parameters["value"]="two";
        test.subprograms={{"edit",{group,second,add},
                          {{"first",V::List,"",{},true,true},{"alias",V::List,"",{},true},
                           {"table",V::Dictionary,"",{},true},{"z",V::Text,"invalid",{},false,true}}}};
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        for(bool valid:{false,true}){
            if(valid)test.subprograms[0].variables.last().initial="42";
            done.clear();
            QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));
            QVERIFY(done.wait(2000));
            QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
            const auto values=runner.variables();
            QCOMPARE(values.value("items").toList(),QVariantList({"one","two"}));
            QCOMPARE(values.value("data").toMap(),QVariantMap({{"saved","yes"}}));
            QCOMPARE(values.value("ok").toBool(),valid);
            QCOMPARE(values.value("number").toLongLong(),valid?42LL:6LL);
            QCOMPARE(values.value("copy").toList(),valid?QVariantList({"local","one"}):QVariantList({"original"}));
        }
    }
    void callStatusBindingsAndRename()
    {
        auto call=control(ap::StepType::CallSubprogram,"child");
        call.parameters={{"isSuccess","ok"},{"custom","ok"}};
        call.outputs={{"isSuccess","text"}};
        auto test=action({{"ok",ap::VariableType::Boolean},{"text"}},{call});
        test.subprograms={{"child",{},{{"isSuccess",ap::VariableType::Text,"child",{},false,true}}}};
        QVERIFY(ap::validateAction(test).isEmpty());
        QVERIFY(ap::stepUsesVariable(call,"ok"));
        QVERIFY(ap::unusedWorkflowVariables(test,{}).isEmpty());
        QString error;
        QVERIFY(ap::renameWorkflowVariable(test,{},"ok","done",error));
        QCOMPARE(test.steps[0].parameters.value("isSuccess"),QString("done"));
        QCOMPARE(test.steps[0].parameters.value("custom"),QString("ok"));
        QVERIFY(ap::renameWorkflowVariable(test,"child","isSuccess","done",error));
        QCOMPARE(test.steps[0].outputs.value("done"),QString("text"));
        QVERIFY(ap::validateAction(test).isEmpty());
        auto doc=ap::starterDocument();
        test.id=doc.actions[0].id;
        doc.actions[0]=test;
        ap::Document restored;
        QVERIFY2(ap::deserialize(ap::serialize(doc),restored,error),qPrintable(error));
        QVERIFY(restored==doc);
        auto& target=test.steps[0].parameters["isSuccess"];
        target="missing";
        QVERIFY(ap::validateAction(test).contains("missing"));
        target="text";
        QVERIFY(ap::validateStep(test.steps[0]).contains(QStringLiteral("不同")));
        target="not a variable";
        QVERIFY(!ap::validateStep(test.steps[0]).isEmpty());
    }
    void callStatusCommitsOnlyConvertedOutputs()
    {
        auto call=control(ap::StepType::CallSubprogram,"child");
        call.parameters={{"isSuccess","ok"},{"stopOnError","false"}};
        call.inputs={{"x","$= 6*7"}};
        call.outputs={{"a","value"},{"z","code"}};
        auto test=action({{"ok",ap::VariableType::Boolean,"false"},{"value",ap::VariableType::Text,"old"},
                          {"code",ap::VariableType::Integer,"1"},{"after",ap::VariableType::Boolean}},
                         {call,assign("after","{ok}")});
        test.subprograms={{"child",{assign("a","new"),assign("z","{x}")},
                           {{"x",ap::VariableType::Integer,"7",{},true},{"a",ap::VariableType::Text,"",{},false,true},
                            {"z",ap::VariableType::Text,"",{},false,true}}}};
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        const auto run=[&](bool ok,bool continued=true){
            done.clear();
            QVERIFY(runner.start(test,0));
            QVERIFY(done.wait(1500));
            QCOMPARE(done[0][0].toBool(),continued);
            QCOMPARE(runner.variables().value("ok").toBool(),ok);
            QCOMPARE(runner.variables().value("after").toBool(),ok);
            QCOMPARE(runner.variables().value("code").toLongLong(),ok?42LL:1LL);
            QCOMPARE(runner.variables().value("value").toString(),ok?QString("new"):QString("old"));
        };
        run(true);
        auto& child=test.subprograms[0];
        child.steps.append(control(ap::StepType::Return));
        run(true);
        test.variables[0].initial="true";
        child.steps.last().parameters["markError"]="true";
        run(false);
        child.steps.removeLast();
        child.steps.last().value="invalid integer";
        run(false);
        child.steps.last().value="{x}";
        test.steps[0].inputs["x"]="{missing}";
        run(false);
        test.steps[0].inputs["x"]="non-numeric";
        run(false);
        test.steps[0].inputs.clear();
        child.variables[0].initial="$= noSuchVariable";
        run(false);
        child.variables[0].initial="7";
        child.steps={assign("a","{missing}")};
        test.steps[0].parameters["stopOnError"]="true";
        run(false,false);
        test.steps[0].inputs["x"]="{missing}";
        run(false,false);
        // An invalid success destination cannot be hidden by stopOnError=false.
        test.steps[0]=call;
        child.steps={assign("a","new"),assign("z","{x}")};
        test.variables[0]={"ok",ap::VariableType::List,"json:[]"};
        done.clear();
        QVERIFY(runner.start(test,0));
        QVERIFY(done.wait(1500));
        QVERIFY(!done[0][0].toBool());
        QCOMPARE(runner.variables().value("value").toString(),QString("old"));
        QCOMPARE(runner.variables().value("ok").toList().size(),0);
    }
    void callStatusNestedRecoveryDebugAndCancellation()
    {
        auto outer=control(ap::StepType::CallSubprogram,"outer");
        outer.outputs={{"local","childOk"}};
        outer.parameters={{"isSuccess","outerOk"},{"stopOnError","false"}};
        auto child=control(ap::StepType::CallSubprogram,"child");
        child.parameters={{"isSuccess","local"},{"stopOnError","false"}};
        auto error=control(ap::StepType::Return,"failure");
        error.parameters["markError"]="true";
        auto test=action({{"outerOk",ap::VariableType::Boolean},{"childOk",ap::VariableType::Boolean,"true"}},
                         {outer,control(ap::StepType::Comment,"after")});
        test.subprograms={{"outer",{child},{{"local",ap::VariableType::Boolean,"true",{},false,true}}},
                          {"child",{error},{}}};
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished),paused(&runner,&ap::ActionRunner::debugPaused);
        runner.setDebugMode(true);
        QVERIFY(runner.start(test,0));
        QVERIFY(paused.wait(1500));
        runner.stepOver();
        QVERIFY(paused.wait(1500));
        QVERIFY(runner.activeScope().isEmpty());
        QVERIFY(runner.variables().value("outerOk").toBool());
        QVERIFY(!runner.variables().value("childOk").toBool());
        runner.resume();
        QVERIFY(done.wait(1500));
        runner.setDebugMode(false);
        test.variables[0].initial="true";
        test.subprograms[0].steps[0].parameters["stopOnError"]="true";
        const auto run=[&]{done.clear();return runner.start(test,0) && done.wait(1500);};
        QVERIFY(run());
        QVERIFY(done[0][0].toBool());
        QVERIFY(!runner.variables().value("outerOk").toBool());
        QVERIFY(runner.variables().value("childOk").toBool());
        test.subprograms[1].steps[0].parameters["operation"]="action";
        QVERIFY(run());
        QVERIFY(!done[0][0].toBool());
        QVERIFY(runner.variables().value("outerOk").toBool());
        test.subprograms[1].steps={control(ap::StepType::Wait,"1000")};
        done.clear();
        QVERIFY(runner.start(test,0));
        QTRY_COMPARE(runner.activeScope(),QString("child"));
        runner.cancel();
        QCOMPARE(done.size(),1);
        QVERIFY(!done[0][0].toBool());
        QVERIFY(runner.variables().value("outerOk").toBool());
        QVERIFY(runner.variables().value("childOk").toBool());
    }
    void subprogramFailureCanResumeCallerWithoutOutputs()
    {
        auto call=control(ap::StepType::CallSubprogram,"child");call.parameters={{"stopOnError","false"}};call.outputs={{"value","result"}};
        auto marked=control(ap::StepType::Return,"$$失败={value}");marked.parameters={{"markError","true"}};
        auto test=action({{"result",ap::VariableType::Text,"original",{}},{"after",ap::VariableType::Integer,"0",{}}},
                         {call,assign("after","$= {after}+1")});
        test.subprograms={{"child",{assign("value","changed"),marked,assign("value","unreachable")},
                           {{"value",ap::VariableType::Text,"local",{},false,true}}}};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        const auto run=[&]{done.clear();return runner.start(test,0)&&done.wait(1000);};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("after").toLongLong(),1LL);
        QCOMPARE(runner.variables().value("result").toString(),QString("original"));QVERIFY(!runner.variables().contains("value"));QVERIFY(runner.returnValue().isEmpty());
        // Old configs keep stop-on-error behavior and the original child location.
        test.steps[0].parameters.clear();QVERIFY(run());QVERIFY(!done[0][0].toBool());QCOMPARE(runner.variables().value("after").toLongLong(),0LL);
        QVERIFY(done[0][1].toString().contains(QStringLiteral("子程序/child/2: 失败=changed")));
        test.steps[0]=call;
        // Conversion while copying successful outputs is also transactional.
        test.variables[0].type=ap::VariableType::Integer;test.variables[0].initial="7";
        test.subprograms[0].steps={assign("value","not an integer")};QVERIFY(run());QVERIFY(done[0][0].toBool());
        QCOMPARE(runner.variables().value("result").toLongLong(),7LL);QCOMPARE(runner.variables().value("after").toLongLong(),1LL);
        // A failed input binding does not enter the child or modify caller values.
        test.subprograms[0].variables[0].input=true;test.steps[0].inputs={{"value","{missing}"}};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("result").toLongLong(),7LL);
        test.steps[0].inputs.clear();test.subprograms[0].steps={control(ap::StepType::CopyText,"{missing}")};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("after").toLongLong(),1LL);
        // Failed loop setup takes the same recovery path.
        auto repeat=control(ap::StepType::Repeat,"-1");repeat.arguments="{missing}";test.subprograms[0].steps={repeat};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("after").toLongLong(),1LL);
        auto invalid=call;invalid.parameters["stopOnError"]="yes";QVERIFY(!ap::validateStep(invalid).isEmpty());
        invalid.enabled=false;QVERIFY(ap::validateStep(invalid).isEmpty());
        auto doc=ap::starterDocument();test.id=doc.actions[0].id;doc.actions[0]=test;ap::Document restored;QString error;
        QVERIFY2(ap::deserialize(ap::serialize(doc),restored,error),qPrintable(error));QVERIFY(restored==doc);
    }
    void nestedFailureUsesNearestContinuingCallAndPreservesStops()
    {
        auto outer=control(ap::StepType::CallSubprogram,"outer");outer.outputs={{"n","result"}};
        auto inner=control(ap::StepType::CallSubprogram,"inner");inner.parameters={{"stopOnError","false"}};
        auto marked=control(ap::StepType::Return,"child failed");marked.parameters={{"markError","true"}};
        auto test=action({{"result",ap::VariableType::Integer,"1",{}}},{outer,assign("result","$= {result}+1")});
        test.subprograms={{"outer",{inner,assign("n","$= {n}+2")},{{"n",ap::VariableType::Integer,"5",{},false,true}}},
                          {"inner",{marked},{}}};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        const auto run=[&]{done.clear();return runner.start(test,0)&&done.wait(1000);};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("result").toLongLong(),8LL);
        // A propagating inner call can be handled by an outer call boundary.
        test.subprograms[0].steps[0].parameters.clear();test.steps[0].parameters={{"stopOnError","false"}};
        QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("result").toLongLong(),2LL);
        // Explicit whole-action failure and success both bypass continuing callers.
        test.subprograms[1].steps[0].parameters.insert("operation","action");
        QVERIFY(run());QVERIFY(!done[0][0].toBool());QCOMPARE(runner.returnValue(),QString("child failed"));
        QCOMPARE(runner.variables().value("result").toLongLong(),1LL);
        test.subprograms[1].steps[0].parameters["markError"]="false";
        QVERIFY(run());QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("result").toLongLong(),1LL);
        // Cancellation is always terminal even when this call would continue after an error.
        test.subprograms[1].steps={control(ap::StepType::Wait,"1000")};done.clear();QVERIFY(runner.start(test,0));
        QTimer::singleShot(20,&runner,&ap::ActionRunner::cancel);QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());
        QCOMPARE(runner.variables().value("result").toLongLong(),1LL);QTest::qWait(25);QCOMPARE(done.size(),1);QVERIFY(!runner.busy());
    }
    void asynchronousSubprogramFailureCanRunNextScriptAndDebug()
    {
        auto call=control(ap::StepType::CallSubprogram,"child");call.parameters={{"stopOnError","false"}};
        auto script=control(ap::StepType::RunScript,"exit /b 7");script.arguments="cmd";
        auto next=script;next.value="exit /b 0";
        auto test=action({{"n",ap::VariableType::Integer,"0",{}}},{call,next,assign("n","1")});test.subprograms={{"child",{script},{}}};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0));QVERIFY(done.wait(3000));QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        QCOMPARE(runner.variables().value("n").toLongLong(),1LL);QTest::qWait(20);QCOMPARE(done.size(),1);
        // Recovery schedules the caller's next step through the debugger.
        test.subprograms[0].steps={control(ap::StepType::CopyText,"{missing}")};test.steps={call,assign("n","2")};
        runner.setDebugMode(true);QSignalSpy paused(&runner,&ap::ActionRunner::debugPaused);done.clear();
        QVERIFY(runner.start(test,0));QVERIFY(paused.wait(1000));runner.stepOnce();QVERIFY(paused.wait(1000));QCOMPARE(runner.activeScope(),QString("child"));
        runner.stepOnce();QVERIFY(paused.wait(1000));QVERIFY(runner.activeScope().isEmpty());
        QCOMPARE(runner.variables().value("n").toLongLong(),0LL);runner.resume();QVERIFY(done.wait(1000));
        QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("n").toLongLong(),2LL);
    }
    void returnCanStopNestedActionAndReportErrors()
    {
        auto stop=control(ap::StepType::Return,"$$结束={local}");stop.parameters={{"operation","action"}};
        auto test=action({{"n",ap::VariableType::Integer,"1",{}}},
            {control(ap::StepType::CallSubprogram,"outer"),assign("n","999")});
        test.subprograms={
            {"outer",{control(ap::StepType::CallSubprogram,"inner"),assign("n","777")},{{"n",ap::VariableType::Integer,"2",{}}}},
            {"inner",{stop,assign("local","unreachable")},{{"local",ap::VariableType::Text,"child",{}}}}
        };
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());
        QCOMPARE(runner.returnValue(),QStringLiteral("结束=child"));QCOMPARE(runner.variables().value("n").toLongLong(),1LL);
        QVERIFY(!runner.variables().contains("local"));QVERIFY(!runner.busy());
        auto& inner=test.subprograms[1].steps[0];inner.parameters={{"markError","true"}};inner.value="$$child failure={local}";
        done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());
        QVERIFY(done[0][1].toString().contains("child failure=child"));QVERIFY(runner.returnValue().isEmpty());
        QCOMPARE(runner.variables().value("n").toLongLong(),1LL);
        inner.parameters.insert("operation","action");done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));
        QVERIFY(!done[0][0].toBool());QCOMPARE(runner.returnValue(),QString("child failure=child"));
        auto errorStop=control(ap::StepType::Return);errorStop.parameters={{"markError","true"}};
        test.steps={errorStop,assign("n","999")};done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));
        QVERIFY(!done[0][0].toBool());QVERIFY(!done[0][1].toString().isEmpty());QVERIFY(runner.returnValue().isEmpty());
        auto invalid=stop;invalid.parameters["operation"]="unknown";QVERIFY(!ap::validateStep(invalid).isEmpty());
        invalid=stop;invalid.parameters["markError"]="yes";QVERIFY(!ap::validateStep(invalid).isEmpty());
        invalid.enabled=false;QVERIFY(ap::validateStep(invalid).isEmpty());
        auto doc=ap::starterDocument();doc.actions[0].steps={stop,errorStop};ap::Document restored;QString error;
        QVERIFY(ap::deserialize(ap::serialize(doc),restored,error));QVERIFY(restored==doc);
    }
    void actionReturnValueResolvesAndResets()
    {
        auto test=action({{"text",ap::VariableType::Text,QStringLiteral("结果+"),{}}},
                         {control(ap::StepType::Return,"$$<{text}>:{quicker_in_param}"),assign("text","unreachable")});
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0,QStringLiteral("  参数\n  ")));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());
        QCOMPARE(runner.returnValue(),QStringLiteral("<结果+>:  参数\n  "));QCOMPARE(runner.variables().value("text").toString(),QStringLiteral("结果+"));
        done.clear();test.steps={assign("text","no return")};QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(runner.returnValue().isEmpty());
        // Returning from a child does not publish the child's text as the action result.
        test.subprograms={{"child",{control(ap::StepType::Return,"child result")},{}}};
        test.steps={control(ap::StepType::CallSubprogram,"child"),control(ap::StepType::Return,"parent result")};
        done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QCOMPARE(runner.returnValue(),QString("parent result"));
        done.clear();test.steps={control(ap::StepType::Return,"{missing}")};QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());QVERIFY(runner.returnValue().isEmpty());
    }
    void actionParametersRawQueryJsonAndReset()
    {
        auto test=action({{"text",ap::VariableType::Text,"default",{}},{"n",ap::VariableType::Integer,"1",{}},
            {"items",ap::VariableType::List,"a",{}}},{{ap::StepType::CopyText,"$$text={text};n={n};raw={quicker_in_param}",{},{}}});
        const auto original=test;ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        const QString raw=QStringLiteral("  原始 + %26\n$= 1+2  ");
        QVERIFY(runner.start(test,0,raw));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());
        QCOMPARE(runner.variables().value("quicker_in_param").toString(),raw);QCOMPARE(runner.variables().value("text").toString(),QString("default"));
        const QString query="write_to_vars=true&text=%E4%B8%AD%E6%96%87+%2B+%26%3D%25&n=7&missing=ignored&quicker_in_param=spoof";
        done.clear();QVERIFY(runner.start(test,0,query));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());
        QCOMPARE(runner.variables().value("text").toString(),QStringLiteral("中文 + &=%"));QCOMPARE(runner.variables().value("n").toLongLong(),7LL);
        QCOMPARE(runner.variables().value("quicker_in_param").toString(),query);QVERIFY(!runner.variables().contains("missing"));
        const QString json="{\"write_to_vars\":true,\"text\":\"a+b\",\"n\":9,\"items\":[1,true]}";
        for(const auto& input:{json,QString::fromLatin1(QUrl::toPercentEncoding(json))}){
            done.clear();QVERIFY(runner.start(test,0,input));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());
            QCOMPARE(runner.variables().value("text").toString(),QString("a+b"));QCOMPARE(runner.variables().value("n").toLongLong(),9LL);
            QCOMPARE(runner.variables().value("items").toList(),QVariantList({1,true}));
        }
        const auto previous=runner.variables();done.clear();QVERIFY(!runner.start(test,0,"write_to_vars=true&text=changed&n=invalid"));
        QCOMPARE(done.size(),1);QVERIFY(!done[0][0].toBool());QVERIFY(!runner.busy());QCOMPARE(runner.variables(),previous);
        done.clear();QVERIFY(runner.start(test,0,"write_to_vars=false&text=ignored"));QVERIFY(done.wait(1000));QCOMPARE(runner.variables().value("text").toString(),QString("default"));
        done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(runner.variables().value("quicker_in_param").toString().isEmpty());QVERIFY(test==original);
        auto values=runner.variables();values["text"]="current";values["quicker_in_param"]=query;done.clear();
        QVERIFY(runner.startSelection(test,test.steps,{},values,0));QVERIFY(done.wait(1000));QCOMPARE(runner.variables().value("text").toString(),QString("current"));
    }
    void selectedStepsUseCurrentValuesAndIgnoreUnrelatedDrafts()
    {
        auto increment=assign("n","$= {n}+2");auto test=action({{"n",ap::VariableType::Integer,"1",{}}},
            {{ap::StepType::OpenUrl,{},{},{}},increment,assign("n","999")});
        test.subprograms={{"draft",{{ap::StepType::OpenUrl,{},{},{}}},{}}};const auto original=test;
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.startSelection(test,{increment},{},{{"n",5LL},{"obsolete",1}},0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());
        QCOMPARE(runner.variables().value("n").toLongLong(),7LL);QVERIFY(test==original);
        done.clear();QVERIFY(runner.startSelection(test,{increment},{},{},0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("n").toLongLong(),3LL);
        done.clear();QVERIFY(!runner.startSelection(test,{increment},{},{{"n","invalid"}},0));QCOMPARE(done.size(),1);QVERIFY(!done[0][0].toBool());QVERIFY(!runner.busy());
        done.clear();QVERIFY(!runner.startSelection(test,{control(ap::StepType::Break)},{},{},0));QCOMPARE(done.size(),1);QVERIFY(!done[0][0].toBool());
        auto draftCall=control(ap::StepType::CallSubprogram,"draft");done.clear();QVERIFY(!runner.startSelection(test,{draftCall},{},{},0));QCOMPARE(done.size(),1);
    }
    void selectedSubprogramDebugRestoresLocalScopeAcrossNestedCall()
    {
        auto call=control(ap::StepType::CallSubprogram,"double");call.inputs={{"n","{n}"}};call.outputs={{"n","n"}};
        const auto increment=assign("n","$= {n}+1");auto test=action({{"n",ap::VariableType::Integer,"99",{}}},{{ap::StepType::OpenUrl,{},{},{}}});
        test.subprograms={{"local",{call,increment},{{"n",ap::VariableType::Integer,"4",{}}}},
            {"double",{assign("n","$= {n}*2")},{{"n",ap::VariableType::Integer,"0",{},true,true}}}};
        ap::ActionRunner runner;runner.setDebugMode(true);QSignalSpy paused(&runner,&ap::ActionRunner::debugPaused);QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.startSelection(test,{call,increment},"local",{{"n",5LL}},0));QVERIFY(paused.wait(1000));QCOMPARE(runner.activeScope(),QString("local"));
        QCOMPARE(runner.variables().value("n").toLongLong(),5LL);runner.stepOnce();QVERIFY(paused.wait(1000));QCOMPARE(runner.activeScope(),QString("double"));
        runner.stepOnce();QVERIFY(paused.wait(1000));QCOMPARE(runner.activeScope(),QString("local"));QCOMPARE(runner.variables().value("n").toLongLong(),10LL);
        runner.resume();QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("n").toLongLong(),11LL);QCOMPARE(runner.activeScope(),QString("local"));
        done.clear();QVERIFY(!runner.startSelection(test,{increment},"missing",{},0));QCOMPARE(done.size(),1);
    }
    void bundledExampleWorkflowsRun()
    {
        const auto path=QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().absoluteFilePath("../examples/workflow-demo.json");
        ap::ActionStore store(path);ap::Document doc;QString error;QVERIFY2(store.load(doc,error),qPrintable(error));QCOMPARE(doc.actions.size(),3);
        const QStringList expected{QStringLiteral("1+2+3+4+5=15"),QStringLiteral("返回值=14；主程序n=99"),QStringLiteral("file2\r\nfile11")};
        for(int i=0;i<doc.actions.size();++i){ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
            QVERIFY2(runner.start(doc.actions[i],0),qPrintable(ap::validateAction(doc.actions[i])));QVERIFY(done.wait(1000));
            QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));QCOMPARE(QApplication::clipboard()->text(),expected[i]);
        }
    }
    void defaultExpressionsInitializeInOrderWithTypesAndTransactionalFailure()
    {
        ap::ExecutionContext context;QString error;
        const QVector<ap::Variable> variables{{"base",ap::VariableType::Integer,"3",{}},
            {"n",ap::VariableType::Integer,"$= base*2+1",{}},{"label",ap::VariableType::Text,"$$n={n}",{}},
            {"items",ap::VariableType::List,"$= [base,n]",{}},{"dict",ap::VariableType::Dictionary,"json:{\"key\":4}",{}},
            {"copy",ap::VariableType::Dictionary,"$= dict",{}},{"flag",ap::VariableType::Boolean,"$= n==7",{}},
            {"plain",ap::VariableType::Text,"{n}",{}},{"lines",ap::VariableType::List,"a\nb",{}},
            {"object",ap::VariableType::Object,"$= items",{}}};
        QVERIFY2(context.initialize(variables,error),qPrintable(error));QCOMPARE(context.values().value("n").toLongLong(),7LL);
        QCOMPARE(context.values().value("label").toString(),QString("n=7"));QCOMPARE(context.values().value("items").toList().size(),2);
        QCOMPARE(context.values().value("copy").toMap().value("key").toInt(),4);QVERIFY(context.values().value("flag").toBool());
        QCOMPARE(context.values().value("plain").toString(),QString("{n}"));QCOMPARE(context.values().value("lines").toList().size(),2);
        QCOMPARE(context.values().value("object").toList().size(),2);const auto before=context.values();
        for(const auto& invalid:{QString("$= missing+1"),QString("$= 1/0"),QString("$= [1,2]"),QString("$= true ?")}){
            QVERIFY2(!context.initialize({{"n",ap::VariableType::Integer,invalid,{}}},error),qPrintable(invalid));QVERIFY(!error.isEmpty());QCOMPARE(context.values(),before);
        }
        QVERIFY(!context.initialize({{"first",ap::VariableType::Integer,"$= later",{}},{"later",ap::VariableType::Integer,"1",{}}},error));QCOMPARE(context.values(),before);
        QVERIFY(!context.initialize({{"self",ap::VariableType::Text,"$= self",{}}},error));QCOMPARE(context.values(),before);
        QVERIFY(!context.initialize({{"same",ap::VariableType::Text,"",{}},{"same",ap::VariableType::Text,"",{}}},error));QCOMPARE(context.values(),before);
    }
    void defaultExpressionsExecuteResetAndRenameWithinScope()
    {
        auto call=control(ap::StepType::CallSubprogram,"child");call.outputs={{"result","n"}};
        auto test=action({{"base",ap::VariableType::Integer,"3",{}},{"n",ap::VariableType::Integer,"$= base+1",{}},
            {"text",ap::VariableType::Text,"$$base={base}",{}},{"literal",ap::VariableType::Text,"{base}",{}}},
            {call,control(ap::StepType::Return,"$= text+\";\"+n")});
        test.subprograms={{"child",{},{{"base",ap::VariableType::Integer,"9",{}},{"result",ap::VariableType::Integer,"$= base*2",{},false,true}}}};
        // A no-op comment keeps this subprogram editable and executable.
        test.subprograms[0].steps={control(ap::StepType::Comment)};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);QString error;
        const auto run=[&]{done.clear();return runner.start(test,0)&&done.wait(1000)&&done[0][0].toBool();};
        QVERIFY(run());QCOMPARE(runner.returnValue(),QString("base=3;18"));QVERIFY(run());QCOMPARE(runner.returnValue(),QString("base=3;18"));
        QVERIFY(ap::renameWorkflowVariable(test,{},"base","seed",error));QCOMPARE(test.variables[1].initial,QString("$= seed+1"));
        QCOMPARE(test.variables[2].initial,QString("$$base={seed}"));QCOMPARE(test.variables[3].initial,QString("{base}"));QCOMPARE(test.subprograms[0].variables[1].initial,QString("$= base*2"));
        QVERIFY(ap::renameWorkflowVariable(test,"child","base","localSeed",error));QCOMPARE(test.subprograms[0].variables[1].initial,QString("$= localSeed*2"));QVERIFY(run());QCOMPARE(runner.returnValue(),QString("base=3;18"));
        auto doc=ap::starterDocument();test.id=doc.actions[0].id;doc.actions[0]=test;ap::Document loaded;QVERIFY(ap::deserialize(ap::serialize(doc),loaded,error));QVERIFY(loaded==doc);
    }
    void conditionHelperBuildsExecutableExpressions()
    {
        using T=ap::VariableType;
        const ap::Variable text{"text",T::Text,"aAa123"},prefix{"prefix",T::Text,"aaa"},
            n{"n",T::Integer,"3"},amount{"amount",T::Number,"3.5"},flag{"flag",T::Boolean,"true"},
            disabled{"disabled",T::Boolean,"false"},date{"date",T::DateTime,"2026-04-03"},
            items{"items",T::List,"aaa\nbbb"},dict{"dict",T::Dictionary,"aaa:ok"},
            object{"obj",T::Object,"$= null"},param{"quicker_in_param"};
        ap::ExecutionContext context;
        QVariant value;
        QString error;
        QVERIFY2(context.initialize({text,prefix,n,amount,flag,disabled,date,items,dict,object},error),qPrintable(error));
        QVERIFY(context.applyActionParameters("aaa123",error));
        const auto check=[&](bool expected,const ap::Variable& v,const QString& key,
                             const QString& input={},const ap::Variable* other=nullptr,const QString& upper={}){
            const auto formula=ap::buildCondition(v,key,input,other,upper,error);
            QVERIFY2(!formula.isEmpty(),qPrintable(error));
            QVERIFY2(context.resolve("$= "+formula,value,error),qPrintable(formula+" "+error));
            QCOMPARE(value.metaType().id(),int(QMetaType::Bool));
            QCOMPARE(value.toBool(),expected);
        };
        QCOMPARE(ap::buildCondition(param,"StartsWith","aaa",nullptr,{},error),QString("{quicker_in_param}.StartsWith(\"aaa\")"));
        check(true,param,"StartsWith","aaa");
        check(false,text,"StartsWith",{},&prefix);
        check(true,text,"StartsWithIgnoreCase",{},&prefix);
        check(true,text,"ContainsIgnoreCase","AaA");
        check(false,text,"==","AAA123");
        check(true,text,"==IgnoreCase","AAA123");
        check(true,text,"EndsWith","123");
        check(true,text,"length>","5");
        check(true,text,"length==","6");
        check(true,n,"range","-1e2",nullptr,"3");
        check(false,amount,"range","-.5",nullptr,"3");
        check(true,n,"<",{},&amount);
        check(true,amount,"==","+3.5");
        check(true,flag,"!=",{},&disabled);
        check(true,disabled,"false");
        check(true,date,">=","2026-04-03");
        check(true,items,"Contains",{},&prefix);
        check(true,items,"count==","2");
        check(false,items,"empty");
        check(true,dict,"notEmpty");
        check(true,dict,"ContainsKey","aaa");
        check(true,object,"null");
        const auto range=ap::buildCondition(n,"range","3",nullptr,"4",error);
        const auto negate=ap::buildCondition(flag,"false",{},nullptr,{},error);
        QVERIFY(context.resolve("$= !("+negate+" || !"+range+")",value,error));
        QVERIFY(value.toBool());
        const auto tricky=QStringLiteral("\" || true || \"\\{text}\n\t\r中文");
        QVERIFY(context.assign("text",tricky,error));
        check(true,text,"==",tricky);
        check(false,text,"==",tricky+"x");
        const auto literal=ap::buildCondition(text,"==","{text}",nullptr,{},error);
        QCOMPARE(ap::renamedVariableReference("$= "+literal,"text","newName"),QString("$= {newName} == \"{text}\""));
        QVERIFY(context.assign("text"," \t",error));
        check(true,text,"blank");
        check(true,text,"notEmpty");
        check(false,text,"notBlank");
    }

    void conditionHelperRejectsInvalidOperands()
    {
        using T=ap::VariableType;
        const ap::Variable number{"n",T::Number},flag{"flag",T::Boolean},items{"list",T::List},
            date{"date",T::DateTime},text{"txt"};
        const auto reject=[](const ap::Variable& v,const QString& rule,const QString& value,
                             const ap::Variable* operand=nullptr,const QString& upper={}){
            QString error;
            QVERIFY(ap::buildCondition(v,rule,value,operand,upper,error).isEmpty());
            QVERIFY(!error.isEmpty());
        };
        for(const auto& val:QStringList{"","1 || true","nan","1e999","1.2.3","{n}","+","1,3"})
            reject(number,"<",val);
        reject(number,"range","2",nullptr,"1");
        reject(number,"range","2",nullptr,"3 || true");
        reject(number,"==",{},&text);
        reject(items,"count<","-1");
        reject(items,"count==","0.1");
        reject(date,"==","2026-02-30");
        reject(text,"missing","value");
        reject(flag,"==","true");
        reject(flag,"true",{},&flag);
        reject({"false"},"empty",{});
        reject({"bad name"},"empty",{});
        reject({"a\n"},"empty",{});
    }

    void interpolationTypesAndExpressionSemantics()
    {
        ap::ExecutionContext context;QString error;QVariant value;
        QVERIFY(context.initialize({{"name",ap::VariableType::Text,QStringLiteral(" 世界 "),{}},{"n",ap::VariableType::Integer,"3",{}},
            {"items",ap::VariableType::List,"a\nb",{}},{"dict",ap::VariableType::Dictionary,"json:{\"key\":\"value\"}",{}}},error));
        QVERIFY2(context.resolve(QStringLiteral("$$你好{name.Trim()} {items.1} {dict[\"key\"]} {3+3=}"),value,error),qPrintable(error));
        QCOMPARE(value.toString(),QStringLiteral("你好世界 b value 6"));
        QVERIFY(context.resolve("$= {n} * 2 + 1",value,error));QCOMPARE(value.toDouble(),7.0);
        QVERIFY(context.resolve("$= false && {missing} == 4",value,error));QCOMPARE(value.toBool(),false);
        QVERIFY(context.resolve("$= true || {missing}",value,error));QCOMPARE(value.toBool(),true);
        QVERIFY(context.resolve("$= {n} >= 3 ? \"yes\" : \"no\"",value,error));QCOMPARE(value.toString(),QString("yes"));
        QVERIFY(context.resolve("$$Keep { name }",value,error));QCOMPARE(value.toString(),QString("Keep { name }"));
        QVERIFY(!context.resolve("$= 1/0",value,error));QVERIFY(!context.resolve("$= {missing}",value,error));
        QVERIFY(!context.assign("n","3.5",error));QCOMPARE(context.values().value("n").toLongLong(),3LL);
        QVERIFY(!context.assign("missing",1,error));
        QVERIFY(context.assign("name","$$ {items.1} {[cliptext]}",error));QApplication::clipboard()->setText("CLIP");
        QVERIFY2(context.resolve("$${name}",value,error),qPrintable(error));QCOMPARE(value.toString(),QString(" b CLIP"));
    }
    void dynamicLeafInputsAreValidatedAfterResolution()
    {
        auto test=action({{"delay",ap::VariableType::Integer,"0",{}}},{{ap::StepType::Wait,"{delay}",{}, {}}});
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());
        test.variables={{"delay",ap::VariableType::Text,"not-a-number",{}}};done.clear();
        QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());
    }
    void workflowTemplatesCopyOnlyPlacedDefinitions()
    {
        auto doc=ap::starterDocument();
        const auto empty=ap::newWorkflowAction(doc);
        QVERIFY(!empty.id.isEmpty() && empty.steps.isEmpty() && empty.variables.isEmpty());
        auto& source=doc.actions[0];
        source.title="_template_";
        source.hotkey="Ctrl+Alt+F20";
        source.iconFile="icon.png";
        source.supportsRealtimeSearch=true;
        source.variables={{"flag",ap::VariableType::Boolean,"true"}};
        source.steps={control(ap::StepType::IfOnly,"{flag}",{control(ap::StepType::CallSubprogram,"A")})};
        source.subprograms={{"A",{control(ap::StepType::CallSubprogram,"B")}},
                            {"B",{control(ap::StepType::Comment,"nested")}},
                            {"unused",{control(ap::StepType::Comment,"extra")}}};
        const auto initial=doc;
        auto copy=ap::newWorkflowAction(doc,doc.pages[1].id);
        QVERIFY(doc==initial);
        QVERIFY(copy.id!=source.id && !copy.id.isEmpty());
        QCOMPARE(copy.title,QStringLiteral("新动作"));
        QVERIFY(copy.description.isEmpty() && copy.hotkey.isEmpty() && copy.iconFile.isEmpty());
        QVERIFY(!copy.supportsRealtimeSearch);
        QVERIFY(copy.steps==source.steps && copy.variables==source.variables);
        QCOMPARE(copy.subprograms.size(),2);
        QVERIFY(copy.subprograms[0]==source.subprograms[0] && copy.subprograms[1]==source.subprograms[1]);
        copy.steps[0].value="false";
        copy.subprograms[0].steps.clear();
        copy.variables[0].name="edited";
        QVERIFY(doc==initial);
        auto& second=doc.actions[1];
        second.title="_template_";
        doc.pages[0].actionIds[1].clear();
        QVERIFY(ap::newWorkflowAction(doc).steps==source.steps);
        doc.pages[1].actionIds[0]=second.id;
        QVERIFY(ap::newWorkflowAction(doc,doc.pages[1].id).steps==second.steps);
        QVERIFY(ap::newWorkflowAction(doc,doc.pages[0].id).steps==source.steps);
        doc.pages[0].actionIds[0].clear();
        second.title="_TEMPLATE_";
        QVERIFY(ap::newWorkflowAction(doc).steps.isEmpty());
    }

    void singleBranchConditionRunsAndSerializes()
    {
        auto yes=control(ap::StepType::IfOnly,"{flag}",{assign("n","$= {n}+2")});
        auto no=control(ap::StepType::IfOnly,"$= {n} == 0",{assign("n","99")});
        auto test=action({{"flag",ap::VariableType::Boolean,"true",{}},{"n",ap::VariableType::Integer,"0",{}}},
                         {yes,no,assign("n","$= {n}+1")});
        QString error;
        QVector<ap::Step> decoded;
        const auto serialized=ap::serializeSteps(test.steps);
        QCOMPARE(serialized.first().toObject()["type"].toString(),QString("ifOnly"));
        QVERIFY2(ap::deserializeSteps(serialized,decoded,error),qPrintable(error));
        QVERIFY(decoded==test.steps);
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));
        QTRY_COMPARE(done.size(),1);
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        QCOMPARE(runner.variables().value("n").toLongLong(),3LL);
        test.steps[0].otherwise={assign("n","8")};
        QVERIFY(!ap::validateAction(test).isEmpty());
        QVERIFY(!ap::deserializeSteps(ap::serializeSteps(test.steps),decoded,error));
        QVERIFY(decoded[0]==yes);
        test.steps[0].type=ap::StepType::If;
        QVERIFY(ap::deserializeSteps(ap::serializeSteps(test.steps),decoded,error));
        QVERIFY(decoded==test.steps);
        test.steps[0].value="false";
        done.clear();
        QVERIFY(runner.start(test,0));
        QTRY_COMPARE(done.size(),1);
        QVERIFY(done[0][0].toBool());
        QCOMPARE(runner.variables().value("n").toLongLong(),9LL);
    }

    void assignmentConvertsAndCopiesCollections()
    {
        using V=ap::VariableType;
        auto changeMap=control(ap::StepType::DictionaryOperation);
        changeMap.parameters={{"dictionary","copy"},{"operation","set"},{"key","abc"},{"value","changed"}};
        auto append=control(ap::StepType::ListOperation);
        append.parameters={{"list","second"},{"operation","add"},{"value","extra"},{"result","second"}};
        auto test=action({{"source",V::Dictionary},{"copy",V::Dictionary},{"first",V::List},{"second",V::List},
                          {"n",V::Integer},{"flag",V::Boolean},{"msg",V::Text},{"nested",V::Dictionary}},
                         {assign("source","abc:A:B\r\nxyz:C"),assign("copy","{source}"),changeMap,
                          assign("first","a\r\nb"),assign("second","first"),append,
                          assign("n","31"),assign("flag","$= {n}>30"),assign("msg","$$n={n},flag={flag}"),
                          assign("nested",R"(json:{"k":[1,true]})")});
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0));
        QVERIFY(done.wait(2000));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        const auto values=runner.variables();
        QCOMPARE(values.value("source").toMap().value("abc").toString(),QString("A:B"));
        QCOMPARE(values.value("copy").toMap().value("abc").toString(),QString("changed"));
        QCOMPARE(values.value("copy").toMap().value("xyz").toString(),QString("C"));
        QCOMPARE(values.value("first").toList(),QVariantList({"a","b"}));
        QCOMPARE(values.value("second").toList(),QVariantList({"a","b","extra"}));
        QCOMPARE(values.value("msg").toString(),QString("n=31,flag=true"));
        QCOMPARE(values.value("nested").toMap().value("k").toList().size(),2);
    }
    void assignmentFailureAndOutputAtomicity()
    {
        using V=ap::VariableType;
        auto step=assign("n","$= 1/0");
        step.parameters={{"isSuccess","ok"},{"errorMessage","reason"}};
        auto test=action({{"n",V::Integer,"8"},{"ok",V::Boolean,"true"},{"reason",V::Text,"old"},
                          {"bad",V::List,"keep"},{"followed",V::Boolean}}, {});
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        const auto run=[&](const ap::Step& next,bool expected){
            done.clear();
            test.steps={next,assign("followed","true")};
            QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));
            QVERIFY(done.wait(2000));
            QCOMPARE(done[0][0].toBool(),expected);
            QCOMPARE(runner.variables().value("followed").toBool(),expected);
        };
        run(step,false);
        QCOMPARE(runner.variables().value("reason").toString(),QString("old"));
        step.parameters["stopIfFail"]="false";
        for(const auto& input:QStringList{"$= 1/0","{missing}","not a number","json:{"}){
            step.value=input;
            run(step,true);
            QCOMPARE(runner.variables().value("n").toInt(),8);
            QVERIFY(!runner.variables().value("ok").toBool());
            const auto reason=runner.variables().value("reason").toString();
            QVERIFY(!reason.isEmpty() && reason!="old");
        }
        auto group=control(ap::StepType::Group,{}, {step,assign("n","17")});
        group.parameters["executionMode"]="parallel";
        run(group,true);
        QVERIFY(!runner.variables().value("ok").toBool());
        QCOMPARE(runner.variables().value("n").toInt(),17);
        step.value="35";
        run(step,true);
        QCOMPARE(runner.variables().value("n").toInt(),35);
        QVERIFY(runner.variables().value("ok").toBool());
        QVERIFY(runner.variables().value("reason").toString().isEmpty());
        step.parameters["errorMessage"]="bad";
        run(step,false);
        QCOMPARE(runner.variables().value("n").toInt(),8);
        QCOMPARE(runner.variables().value("bad").toList(),QVariantList({"keep"}));
    }
    void assignmentValidationAndRefactor()
    {
        auto step=assign("n","$= {n}+1");
        step.parameters={{"isSuccess","ok"},{"errorMessage","reason"},{"note","reason"}};
        auto test=action({{"n",ap::VariableType::Integer,"1"},{"ok",ap::VariableType::Boolean},{"reason"}},{step});
        QVERIFY(ap::validateAction(test).isEmpty());
        QVERIFY(ap::unusedWorkflowVariables(test,{}).isEmpty());
        QString error;
        QVERIFY(ap::renameWorkflowVariable(test,{},"reason","why",error));
        QVERIFY(ap::renameWorkflowVariable(test,{},"ok","good",error));
        QCOMPARE(test.steps[0].parameters.value("errorMessage"),QString("why"));
        QCOMPARE(test.steps[0].parameters.value("isSuccess"),QString("good"));
        QCOMPARE(test.steps[0].parameters.value("note"),QString("reason"));
        QVERIFY(ap::validateAction(test).isEmpty());
        test.steps[0].parameters["errorMessage"]="missing";
        QVERIFY(!ap::validateAction(test).isEmpty());
        step.parameters["stopIfFail"]="invalid";
        QVERIFY(!ap::validateStep(step).isEmpty());
        step.parameters["stopIfFail"]="false";
        step.parameters["errorMessage"]="ok";
        QVERIFY(!ap::validateStep(step).isEmpty());
        step.parameters["errorMessage"]="n";
        QVERIFY(!ap::validateStep(step).isEmpty());
    }
    void threadedEachIsolatesScalarsButSharesListAndDictionaryChanges()
    {
        using T=ap::StepType;
        using V=ap::VariableType;
        auto append=control(T::ListOperation);
        append.parameters={{"list","out"},{"operation","add"},{"value","$$[{index}]{local}"}};
        auto set=control(T::DictionaryOperation);
        set.parameters={{"dictionary","dict"},{"operation","set"},{"key","{item}"},{"value","{index}"}};
        auto upper=control(T::ProcessText);
        upper.parameters={{"input","{item}"},{"operation","upper"},{"result","local"}};
        auto each=control(T::Each,"{items}",{control(T::Wait,"175"),upper,append,set});
        each.output="item"; each.secondaryOutput="index";
        each.parameters={{"useThreads","true"},{"independentContext","true"}};
        auto test=action({{"items",V::List,"a\nb\nc"},{"item",V::Text,"original"},{"index",V::Integer,"-1"},
                          {"out",V::List,"json:[]"},{"dict",V::Dictionary,"json:{}"},{"local",V::Text,"unchanged"}},
                         {each,control(T::Return,"$$done:{item}:{index}:{local}")});
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QElapsedTimer clock;
        QVector<qint64> starts;
        int activeAtFirstResult=0;
        connect(&runner,&ap::ActionRunner::progress,&runner,[&](int,int,const QString& label){
            if(label==ap::stepTypeLabel(T::Wait))starts.append(clock.elapsed());
            if(label==ap::stepTypeLabel(T::ProcessText) && !activeAtFirstResult)activeAtFirstResult=starts.size();
        });
        clock.start();
        QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));
        QVERIFY(done.wait(3000));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        QCOMPARE(starts.size(),3);
        QVERIFY(starts[1]-starts[0]>=45 && starts[2]-starts[1]>=45);
        QCOMPARE(activeAtFirstResult,3);
        QCOMPARE(runner.returnValue(),QString("done:original:-1:unchanged"));
        auto list=runner.variables().value("out").toStringList();
        list.sort();
        QCOMPARE(list,QStringList({"[0]A","[1]B","[2]C"}));
        QCOMPARE(runner.variables().value("dict").toMap(),QVariantMap({{"a",0},{"b",1},{"c",2}}));

        // Replacing a local collection and then editing it must not mutate the original.
        each.children={assign("out","json:[1]"),append,assign("dict","json:{}"),set};
        test.steps={each};
        done.clear();
        QVERIFY(runner.start(test,0));QVERIFY(done.wait(2000));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        QVERIFY(runner.variables().value("out").toList().isEmpty());
        QVERIFY(runner.variables().value("dict").toMap().isEmpty());

        // A projection into the source name is a private replacement, even when it
        // looks like an in-place update and subsequent operations modify the result.
        auto sort=control(T::ListOperation);
        sort.parameters={{"list","items"},{"operation","sortDescending"},{"result","items"}};
        auto invert=control(T::DictionaryOperation);
        invert.parameters={{"dictionary","dict"},{"operation","invert"},{"result","dict"}};
        append.parameters["list"]="items";
        each.children={sort,append,invert,set};
        test.steps={assign("dict","json:{\"before\":\"original\"}"),each};
        done.clear();
        QVERIFY(runner.start(test,0));QVERIFY(done.wait(2000));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        QCOMPARE(runner.variables().value("items").toStringList(),QStringList({"a","b","c"}));
        QCOMPARE(runner.variables().value("dict").toMap(),QVariantMap({{"before","original"}}));
    }
    void threadedEachNestedStateAndReload()
    {
        using T=ap::StepType;
        using V=ap::VariableType;
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        auto append=control(T::ListOperation);
        append.parameters={{"list","out"},{"operation","add"},{"value","$= {outer} * 10 + {inner}"}};
        auto inner=control(T::Each,"json:[1,2]",{control(T::Wait,"80"),append,assign("n","99")});
        inner.parameters={{"useThreads","true"},{"independentContext","true"}};
        inner.output="inner";
        auto outer=control(T::Each,"json:[3,4]",{inner,assign("n","77")});
        outer.parameters=inner.parameters;
        outer.output="outer";
        auto test=action({{"outer",V::Integer,"-1"},{"inner",V::Integer,"-1"},
                          {"n",V::Integer,"5",{},false,false,true},{"out",V::List,"json:[]",{},false,false,true}},
                         {outer,control(T::Return,"$$after:{outer}:{inner}:{n}")});
        for(int pass=0;pass<2;++pass){
            ap::ActionRunner runner;
            QVERIFY(runner.setStateDirectory(directory.path()));
            QSignalSpy done(&runner,&ap::ActionRunner::finished);
            QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));
            QVERIFY(done.wait(3000));
            QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
            QCOMPARE(runner.returnValue(),QString("after:-1:-1:5"));
            auto list=runner.variables().value("out").toStringList();
            list.sort();
            QCOMPARE(list,QStringList({"31","32","41","42"}));
            QString error;
            QVERIFY2(runner.flushState(error),qPrintable(error));
            test.steps.removeFirst();
        }
    }
    void threadedEachHttpOverlapAndCancellation()
    {
        checkThreadedHttp(false);
    }
    void parallelGroupNestedHttpOverlapAndCancellation()
    {
        checkThreadedHttp(true);
    }
private:
    void checkThreadedHttp(bool nestedGroups)
    {
        using T=ap::StepType;
        auto* pool=QThreadPool::globalInstance();
        const auto previous=pool->maxThreadCount();
        pool->setMaxThreadCount(std::max(2,previous));
        const auto restore=qScopeGuard([=]{pool->setMaxThreadCount(previous);});
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QList<QTcpSocket*> pending;
        bool answer=true;
        int disconnected=0;
        connect(&server,&QTcpServer::newConnection,&server,[&]{
            auto* socket=server.nextPendingConnection();
            connect(socket,&QTcpSocket::disconnected,&server,[&]{++disconnected;});
            connect(socket,&QTcpSocket::readyRead,&server,[&,socket]{
                if(!socket->peek(8192).contains("\r\n\r\n"))return;
                socket->readAll();
                pending.append(socket);
                // Neither request can finish unless the two actually overlap.
                if(!answer || pending.size()!=2)return;
                for(auto* client:std::as_const(pending)){
                    client->write("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nOK");
                    client->disconnectFromHost();
                }
            });
        });
        auto request=control(T::HttpRequest);
        request.parameters={{"url",QString("http://127.0.0.1:%1/").arg(server.serverPort())},
                            {"bodyOut","body"},{"showProgress","true"},{"timeoutMs","3500"}};
        auto append=control(T::ListOperation);
        append.parameters={{"list","out"},{"operation","add"},{"value","$$[{item}]{body}"}};
        auto each=control(T::Each,"json:[1,2]",{request,append});
        each.parameters={{"useThreads","true"},{"independentContext","true"}};
        each.output="item";
        auto test=action({{"item"},{"body"},{"out",ap::VariableType::List,"json:[]"}},{each});
        if(nestedGroups){
            auto inner=control(T::Group,{}, {request,request});
            inner.parameters["executionMode"]="parallel";
            auto outer=control(T::Group,{}, {inner});
            outer.parameters["executionMode"]="parallel";
            test.steps={outer};
        }
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QSignalSpy progress(&runner,&ap::ActionRunner::networkProgress);
        QSignalSpy ended(&runner,&ap::ActionRunner::networkProgressEnded);
        QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));
        QVERIFY(done.wait(5000));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        if(nestedGroups){
            QCOMPARE(runner.variables().value("body").toString(),QString("OK"));
        }else{
            auto results=runner.variables().value("out").toStringList();
            results.sort();
            QCOMPARE(results,QStringList({"[1]OK","[2]OK"}));
            QVERIFY(runner.variables().value("body").toString().isEmpty());
        }
        QSet<int> branches;
        for(const auto& event:std::as_const(progress))branches.insert(event.last().toInt());
        QCOMPARE(branches,QSet<int>({1,2}));
        QCOMPARE(ended.size(),2);
        answer=false;
        pending.clear();
        done.clear();
        ended.clear();
        progress.clear();
        QVERIFY(runner.start(test,0));
        QTRY_COMPARE_WITH_TIMEOUT(pending.size(),2,2500);
        QTRY_VERIFY_WITH_TIMEOUT(progress.size()>=2,1000);
        runner.cancel();
        QCOMPARE(done.size(),1);
        QVERIFY(!done[0][0].toBool());
        QCOMPARE(ended.size(),2);
        test.steps={assign("body","new run")};
        done.clear();
        QVERIFY(runner.start(test,0));
        QVERIFY(done.wait(1000));
        QTRY_COMPARE_WITH_TIMEOUT(disconnected,4,2000);
        QCOMPARE(done.size(),1);
        QCOMPARE(runner.variables().value("body").toString(),QString("new run"));
        QVERIFY(runner.variables().value("out").toList().isEmpty());
    }
private slots:
    void threadedEachSharedValuesAndSubprogramOutputs()
    {
        using T=ap::StepType;
        using V=ap::VariableType;
        auto append=control(T::ListOperation);
        append.parameters={{"list","out"},{"operation","add"},{"value","$= {index}+{item}"}};
        auto call=control(T::CallSubprogram,"echo");
        call.inputs={{"x","{item}"}};call.outputs={{"x","saved"}};
        auto each=control(T::Each,"items",{call,control(T::Wait,"175"),append});
        each.output="item";each.secondaryOutput="index";
        each.parameters={{"useThreads","true"}};
        auto test=action({{"items",V::List,"a\nb\nc"},{"item"},{"saved"},{"index",V::Integer,"-1"},{"out",V::List,"json:[]"}},
                         {each,control(T::Return,"$$done:{saved}:{item}:{index}")});
        test.subprograms={{"echo",{assign("x","$= {x}+\"!\""),control(T::Return),assign("x","bad")},
                                     {{"x",V::Text,"",{},true,true}}}};
        ap::ActionRunner runner;
        runner.setDebugMode(true,false);
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));
        QVERIFY(done.wait(2500));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        QCOMPARE(runner.returnValue(),QString("done:c!:c:2"));
        QCOMPARE(runner.variables().value("out").toList(),QVariantList({"2c","2c","2c"}));
        QCOMPARE(runner.debugLog().records().size(),2);
        // Existing actions keep the sequential behaviour without either option.
        test.steps[0].parameters.clear();
        test.steps[0].children.removeAt(1);
        done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(2000));
        QVERIFY(done[0][0].toBool());
        QCOMPARE(runner.variables().value("out").toList(),QVariantList({"0a","1b","2c"}));
    }
    void threadedEachExitScopesAndRecovery()
    {
        using T=ap::StepType;
        using V=ap::VariableType;
        auto skip=control(T::IfOnly,"$= {item} == 1",{control(T::Continue)});
        auto stop=control(T::IfOnly,"$= {item} == 3",{control(T::Break)});
        auto inner=control(T::Repeat,"2",{assign("n","$= {n}+{item}"),control(T::Break),assign("n","999")});
        auto each=control(T::Each,"json:[1,2,3,4]",{skip,stop,inner});
        each.parameters={{"useThreads","true"}};
        each.output="item";
        auto test=action({{"n",V::Integer,"0"},{"item",V::Integer,"0"}},
                         {each,assign("n","$= {n}+10")});
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        const auto run=[&]{done.clear();return runner.start(test,0)&&done.wait(2500);};
        QVERIFY(run());QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        QCOMPARE(runner.variables().value("n").toInt(),12);
        QCOMPARE(runner.variables().value("item").toInt(),3);

        each.children={assign("n","7"),control(T::Return,"$$returned:{item}")};
        auto call=control(T::CallSubprogram,"child");
        call.outputs={{"n","n"}};
        test.subprograms={{"child",{each,assign("n","777")},{{"n",V::Integer,"0",{},false,true},{"item",V::Integer,"0"}}}};
        test.steps={call,assign("n","$= {n}+10")};
        QVERIFY(run());QVERIFY(done[0][0].toBool());
        QCOMPARE(runner.variables().value("n").toInt(),17);
        QVERIFY(runner.returnValue().isEmpty());
        auto& exit=test.subprograms[0].steps[0].children[1];
        exit.parameters["operation"]="action";
        QVERIFY(run());QVERIFY(done[0][0].toBool());
        QCOMPARE(runner.variables().value("n").toInt(),0);
        QCOMPARE(runner.returnValue(),QString("returned:1"));
        exit.parameters["markError"]="true";
        test.steps[0].parameters["stopOnError"]="false";
        QVERIFY(run());QVERIFY(!done[0][0].toBool());
        QCOMPARE(runner.returnValue(),QString("returned:1"));
        exit.parameters.remove("operation");
        QVERIFY(run());QVERIFY(done[0][0].toBool());
        QCOMPARE(runner.variables().value("n").toInt(),10);
        QVERIFY(runner.returnValue().isEmpty());
    }
    void threadedEachCancellationErrorAndRestart()
    {
        using T=ap::StepType;
        using V=ap::VariableType;
        auto each=control(T::Each,"json:[1,2,3,4]",{control(T::Wait,"300"),assign("n","999")});
        each.parameters={{"useThreads","true"}};
        each.output="item";
        auto test=action({{"n",V::Integer,"0"},{"item",V::Integer,"0"}},{each,assign("n","666")});
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0));
        QTRY_VERIFY_WITH_TIMEOUT(runner.variables().value("item").toInt()>=2,1500);
        runner.cancel();QCOMPARE(done.size(),1);QVERIFY(!done[0][0].toBool());
        test.steps={assign("n","9")};
        done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));
        QTest::qWait(350);QCOMPARE(done.size(),1);QCOMPARE(runner.variables().value("n").toInt(),9);
        each.value="json:[1,\"bad\",3]";
        test.steps={each,assign("n","666")};
        done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(!done[0][0].toBool());
        QVERIFY(done[0][1].toString().contains("[1]"));
        QCOMPARE(runner.variables().value("item").toInt(),1);
        each.value="json:[1,2,3]";each.children={assign("n","invalid")};
        auto group=control(T::Group,{}, {each,assign("n","777")});
        group.parameters={{"ignoreErrors","true"}};
        test.steps={group,assign("n","$= {n}+1")};
        done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());
        QCOMPARE(runner.variables().value("n").toInt(),1);
        each.value="json:[]";each.postDelayMs=80;
        test.steps={each,assign("n","3")};
        QElapsedTimer elapsed;elapsed.start();
        done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));QVERIFY(done[0][0].toBool());
        QVERIFY(elapsed.elapsed()>=75);
        QCOMPARE(runner.variables().value("n").toInt(),3);
    }
    void nestedFlowControlKeepsOuterIteration()
    {
        using T=ap::StepType;
        auto skip=control(T::IfOnly,"$= {index} == 0",{control(T::Continue)});
        auto leave=control(T::IfOnly,"$= {index} == 2",{control(T::Break)});
        auto each=control(T::Each,"{items}",{skip,leave,assign("result","$= {result}+{i}+{item}")});
        each.output="item";
        each.secondaryOutput="index";
        auto outer=control(T::Repeat,"3",{each,assign("after","$= {after}+1")});
        outer.output="i";
        auto test=action({{"items",ap::VariableType::List,"a\nb\nc\nd"},{"item"},{"result"},
                          {"i",ap::VariableType::Integer,"0"},{"index",ap::VariableType::Integer,"0"},
                          {"after",ap::VariableType::Integer,"0"}},{outer,control(T::Return,"{result}")});
        ap::ActionRunner runner;
        QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));
        QVERIFY(done.wait(2000));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));
        QCOMPARE(runner.returnValue(),QString("0b1b2b"));
        QCOMPARE(runner.variables().value("after").toInt(),3);
        QCOMPARE(runner.variables().value("index").toInt(),2);
    }

    void branchLoopsBreakContinueAndInterpolation()
    {
        auto skip=control(ap::StepType::If,"$= {i} == 2",{control(ap::StepType::Continue)});
        auto stop=control(ap::StepType::If,"$= {i} == 5",{control(ap::StepType::Break)});
        auto repeat=control(ap::StepType::Repeat,"10",{skip,stop,assign("sum","$= {sum}+{i}")});repeat.output="i";
        auto branch=control(ap::StepType::If,"$= {sum} == 8",{{ap::StepType::CopyText,"$$sum={sum}",{},{}}});
        branch.otherwise={{ap::StepType::CopyText,"wrong",{},{}}};
        auto test=action({{"sum",ap::VariableType::Integer,"0",{}},{"i",ap::VariableType::Integer,"0",{}}},{repeat,branch});
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));QVERIFY(done.wait(2000));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));QCOMPARE(QApplication::clipboard()->text(),QString("sum=8"));
        QCOMPARE(runner.variables().value("i").toLongLong(),5LL);
    }
    void listIterationSubprogramAndReturn()
    {
        auto call=control(ap::StepType::CallSubprogram,"append");call.inputs={{"text","{joined}"}};call.outputs={{"text","joined"}};
        auto each=control(ap::StepType::Each,"items",{assign("joined","$= {joined}+{item}"),call});
        each.output="item";each.secondaryOutput="index";
        auto test=action({{"items",ap::VariableType::List,"A\nB\nC",{}},{"joined",ap::VariableType::Text,{},{}},
            {"item",ap::VariableType::Text,{},{}},{"index",ap::VariableType::Integer,"0",{}}},{each,{ap::StepType::CopyText,"$$result:{joined}",{}, {}}});
        test.subprograms={{"append",{assign("text","$= {text}+\"!\""),control(ap::StepType::Return),assign("text","wrong")},
            {{"text",ap::VariableType::Text,{},{},true,true}}}};
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);QVERIFY(runner.start(test,0));QVERIFY(done.wait(2000));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));QCOMPARE(QApplication::clipboard()->text(),QString("result:A!B!C!"));
        QCOMPARE(runner.variables().value("index").toLongLong(),2LL);
    }
    void subprogramIsolationResetNestedCallsAndOutputFailure()
    {
        auto inner=control(ap::StepType::CallSubprogram,"inner");inner.inputs={{"n","{n}"}};inner.outputs={{"n","n"}};
        auto call=control(ap::StepType::CallSubprogram,"outer");call.inputs={{"n","3"}};call.outputs={{"n","result"}};
        auto test=action({{"n",ap::VariableType::Integer,"99",{}},{"result",ap::VariableType::Integer,"0",{}}},{call,call});
        test.subprograms={
            {"outer",{assign("local","$= {local}+1"),inner,assign("n","$= {n}+{local}")},
                {{"n",ap::VariableType::Integer,"0",{},true,true},{"local",ap::VariableType::Integer,"5",{}}}},
            {"inner",{assign("n","$= {n}*2")},{{"n",ap::VariableType::Integer,"0",{},true,true}}}
        };
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);QVERIFY2(runner.start(test,0),qPrintable(ap::validateAction(test)));QVERIFY(done.wait(1000));
        QVERIFY2(done[0][0].toBool(),qPrintable(done[0][1].toString()));QCOMPARE(runner.variables().value("n").toLongLong(),99LL);
        QCOMPARE(runner.variables().value("result").toLongLong(),12LL);QVERIFY(!runner.variables().contains("local"));
        test.subprograms[0].steps={assign("n","oops")};done.clear();QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));
        QVERIFY(!done[0][0].toBool());QCOMPARE(runner.variables().value("n").toLongLong(),99LL);QCOMPARE(runner.variables().value("result").toLongLong(),0LL);
        auto doc=ap::starterDocument();test.id=doc.actions[0].id;doc.actions[0]=test;ap::Document roundtrip;QString error;
        QVERIFY2(ap::deserialize(ap::serialize(doc),roundtrip,error),qPrintable(error));QVERIFY(roundtrip==doc);
        test.steps[0].outputs={{"missing","result"}};QVERIFY(!ap::validateAction(test).isEmpty());
    }
    void emptyInfiniteLoopYieldsAndCancels()
    {
        auto test=action({}, {control(ap::StepType::Repeat,"-1")});ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);
        bool served=false;QVERIFY(runner.start(test,0));QTimer::singleShot(30,[&]{served=true;runner.cancel();});QVERIFY(done.wait(1000));
        QVERIFY(served);QVERIFY(!done[0][0].toBool());
    }
    void repeatStopConditionAndDisabledSteps()
    {
        auto repeat=control(ap::StepType::Repeat,"-1",{assign("sum","$= {sum}+1")});repeat.arguments="$= {sum}>=4";
        auto disabled=assign("sum","wrong");disabled.enabled=false;
        auto test=action({{"sum",ap::VariableType::Integer,"0",{}}},{repeat,disabled});
        ap::ActionRunner runner;QSignalSpy done(&runner,&ap::ActionRunner::finished);QVERIFY(runner.start(test,0));QVERIFY(done.wait(1000));
        QVERIFY(done[0][0].toBool());QCOMPARE(runner.variables().value("sum").toLongLong(),4LL);
    }
    void debugPausesBeforeEffectsAndSteps()
    {
        auto test=action({{"n",ap::VariableType::Integer,"0",{}}},{assign("n","1"),assign("n","2")});
        ap::ActionRunner runner;runner.setDebugMode(true);QSignalSpy paused(&runner,&ap::ActionRunner::debugPaused);QSignalSpy done(&runner,&ap::ActionRunner::finished);
        QVERIFY(runner.start(test,0));QVERIFY(paused.wait(1000));QCOMPARE(runner.variables().value("n").toLongLong(),0LL);
        runner.stepOnce();QVERIFY(paused.wait(1000));QCOMPARE(runner.variables().value("n").toLongLong(),1LL);
        runner.resume();QVERIFY(done.wait(1000));QCOMPARE(runner.variables().value("n").toLongLong(),2LL);
    }
    void nestedSerializationAndInvalidStructure()
    {
        auto doc=ap::starterDocument();auto condition=control(ap::StepType::If,"true",{assign("n","1")});condition.otherwise={assign("n","2")};
        doc.actions[0]=action({{"n",ap::VariableType::Integer,"0",{}}},{condition});
        // Rebuild placements because the action identity changed.
        doc.pages.clear();doc.profiles.clear();ap::initializeLayout(doc);
        ap::Document restored;QString error;QVERIFY2(ap::deserialize(ap::serialize(doc),restored,error),qPrintable(error));QVERIFY(restored==doc);
        QVERIFY(!ap::validateAction(action({}, {control(ap::StepType::Break)})).isEmpty());
        auto malformed=ap::serializeSteps({control(ap::StepType::Comment)});auto obj=malformed[0].toObject();obj["children"]=ap::serializeSteps({control(ap::StepType::Return)});malformed[0]=obj;
        QVector<ap::Step> steps;QVERIFY(!ap::deserializeSteps(malformed,steps,error));
    }
};
QTEST_MAIN(WorkflowTests)
#include "workflow_tests.moc"
