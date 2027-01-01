#include "actionclipboard.h"
#include <QApplication>
#include <QClipboard>
#include <QJsonDocument>
#include <QMimeData>
#include <QTest>

namespace {
constexpr auto Mime="application/x-actionpanel-action";
QString globalPage(const ap::Document& doc){return ap::findProfile(doc,"global")->pageIds[0];}
QString contextPage(const ap::Document& doc){return ap::findProfile(doc,"generic")->pageIds[0];}
QJsonObject envelope(){return QJsonDocument::fromJson(QApplication::clipboard()->mimeData()->data(Mime)).object();}
void setEnvelope(const QJsonObject& json){auto* mime=new QMimeData;mime->setData(Mime,QJsonDocument(json).toJson());QApplication::clipboard()->setMimeData(mime);}
}
class ActionClipboardTests : public QObject {
    Q_OBJECT
private slots:
    void publicProgramsRemainLinkedLocallyAndTravelAsIndependentCopies()
    {
        auto doc=ap::starterDocument();
        const auto target=ap::publicTarget("test");
        doc.actions[0].steps={{ap::StepType::CallSubprogram,target}};
        doc.actions[0].subprograms={{"test",{},{}}};
        doc.publicSubprograms={{"test",{{ap::StepType::CallSubprogram,ap::publicTarget("helper")} },{}},
                               {"helper",{{ap::StepType::Comment,"snapshot"}},{}},{"unused",{},{}}};
        QString error;
        QVERIFY(ap::ActionClipboard::copy(doc,doc.actions[0].id,"origin",globalPage(doc),0,false,error));
        QCOMPARE(envelope()["publicSubprograms"].toArray().size(),2);
        doc.publicSubprograms[1].steps[0].value="latest";
        QVERIFY(ap::ActionClipboard::paste(doc,"origin",contextPage(doc),15,error));
        QCOMPARE(doc.actions.last().steps[0].value,target);
        QCOMPARE(doc.actions.last().subprograms.size(),1);
        doc.publicSubprograms[0].steps[0].value=ap::publicTarget("unused");
        doc.publicSubprograms.removeAt(1);
        QVERIFY(ap::ActionClipboard::paste(doc,"origin",contextPage(doc),11,error));
        QCOMPARE(doc.actions.last().steps[0].value,target);
        QCOMPARE(doc.actions.last().subprograms.size(),1);
        auto other=ap::starterDocument();
        other.publicSubprograms={{"test",{{ap::StepType::Comment,"different"}},{}}};
        const auto original=other.publicSubprograms;
        QVERIFY2(ap::ActionClipboard::paste(other,"elsewhere",contextPage(other),14,error),qPrintable(error));
        const auto& clone=other.actions.last();
        QCOMPARE(clone.subprograms.size(),3);
        QCOMPARE(clone.steps[0].value,QStringLiteral("test_副本"));
        QCOMPARE(clone.subprograms[1].steps[0].value,QString("helper"));
        QCOMPARE(clone.subprograms[2].steps[0].value,QString("snapshot"));
        QCOMPARE(other.publicSubprograms,original);
        QVERIFY(ap::validateAction(clone).isEmpty());
        doc.publicSubprograms.clear();
        QVERIFY(ap::ActionClipboard::paste(doc,"origin",contextPage(doc),13,error));
        QCOMPARE(doc.actions.last().subprograms.size(),3);
        auto bad=envelope();bad["publicSubprograms"]="invalid";setEnvelope(bad);
        const auto before=doc;
        QVERIFY(!ap::ActionClipboard::paste(doc,"origin",contextPage(doc),12,error));
        QVERIFY(doc==before);
    }
    void copyUsesSnapshotAndCreatesIndependentDefinitionsFromMimeAndText()
    {
        auto doc=ap::starterDocument();auto& source=doc.actions[0];source.title=QStringLiteral("完整动作");source.description="snapshot";
        source.hotkey="Ctrl+Alt+F20";source.hotkeyWhitelist="notepad";source.hotkeyWaitForRelease=true;source.hotkeyParameters="n=1";
        source.additionalHotkeys={{"extra",{"Alt+F21","code","",true,"n=2"}}};source.iconFile="C:/icons/test.svg";
        source.variables={{"n",ap::VariableType::Integer,"0","counter",true,true,true}};
        ap::Step ret;ret.type=ap::StepType::Return;ret.value="{n}";source.steps={ret};source.subprograms={{"helper",{ret},source.variables}};
        const auto before=doc;const auto original=source;const auto global=globalPage(doc),context=contextPage(doc);QString error;
        QVERIFY2(ap::ActionClipboard::copy(doc,source.id,"scope",global,0,false,error),qPrintable(error));QVERIFY(doc==before);QVERIFY(ap::ActionClipboard::available());
        const auto text=QApplication::clipboard()->text();QVERIFY(!text.isEmpty());doc.actions[0].description="changed after copy";
        const auto displaced=doc.actions[1];ap::findPage(doc,context)->actionIds[15]=displaced.id;
        QVERIFY2(ap::ActionClipboard::paste(doc,"scope",context,15,error),qPrintable(error));
        const auto cloneId=ap::findPage(doc,context)->actionIds[15];QVERIFY(cloneId!=original.id);QCOMPARE(ap::findPage(doc,global)->actionIds[0],original.id);
        auto expected=original;expected.id=cloneId;expected.hotkey.clear();expected.additionalHotkeys.clear();QCOMPARE(*ap::findAction(doc,cloneId),expected);
        QCOMPARE(*ap::findAction(doc,displaced.id),displaced);QCOMPARE(doc.actions[0].description,QString("changed after copy"));
        QApplication::clipboard()->setText(text);QVERIFY(ap::ActionClipboard::available());
        QVERIFY2(ap::ActionClipboard::paste(doc,"different-scope",context,14,error),qPrintable(error));
        const auto secondId=ap::findPage(doc,context)->actionIds[14];QVERIFY(secondId!=cloneId&&secondId!=original.id);expected.id=secondId;QCOMPARE(*ap::findAction(doc,secondId),expected);
    }
    void cutMovesOnlyAfterPasteRetainsIdentityAndThenBecomesCopy()
    {
        auto doc=ap::starterDocument();doc.actions[0].hotkey="Alt+F20";const auto before=doc;const auto original=doc.actions[0];
        const auto global=globalPage(doc),context=contextPage(doc);QString error;
        QVERIFY(ap::ActionClipboard::copy(doc,original.id,"scope",global,0,true,error));QVERIFY(doc==before);QVERIFY(envelope()["cut"].toBool());
        QVERIFY2(ap::ActionClipboard::paste(doc,"scope",context,15,error),qPrintable(error));QCOMPARE(doc.actions.size(),before.actions.size());
        QVERIFY(ap::findPage(doc,global)->actionIds[0].isEmpty());QCOMPARE(ap::findPage(doc,context)->actionIds[15],original.id);QCOMPARE(*ap::findAction(doc,original.id),original);
        QVERIFY(!envelope()["cut"].toBool());QVERIFY(!envelope().contains("session"));
        QVERIFY(ap::ActionClipboard::paste(doc,"scope",context,14,error));QCOMPARE(doc.actions.size(),before.actions.size()+1);
        const auto clone=ap::findPage(doc,context)->actionIds[14];QVERIFY(clone!=original.id);QVERIFY(ap::findAction(doc,clone)->hotkey.isEmpty());QCOMPARE(ap::findPage(doc,context)->actionIds[15],original.id);
    }
    void cutFromAnotherConfigurationOrSessionCopiesAndPreservesSource()
    {
        const auto source=ap::starterDocument();const auto global=globalPage(source);QString error;
        QVERIFY(ap::ActionClipboard::copy(source,source.actions[0].id,"source",global,0,true,error));const auto cut=envelope();
        for(bool foreignSession:{false,true}){
            auto target=source;if(foreignSession){auto foreign=cut;foreign["session"]="previous-process";setEnvelope(foreign);}else setEnvelope(cut);
            QVERIFY(ap::ActionClipboard::paste(target,foreignSession?"source":"target",contextPage(target),15,error));
            QCOMPARE(ap::findPage(target,global)->actionIds[0],source.actions[0].id);QCOMPARE(target.actions.size(),source.actions.size()+1);
            QVERIFY(ap::findPage(target,contextPage(target))->actionIds[15]!=source.actions[0].id);QVERIFY(envelope()["cut"].toBool());
        }
    }
    void staleCutSelfPasteInvalidTargetAndClipboardReplacementLeaveDocumentUntouched()
    {
        const auto source=ap::starterDocument();const auto global=globalPage(source);QString error;
        QVERIFY(ap::ActionClipboard::copy(source,source.actions[0].id,"scope",global,0,true,error));const auto cut=envelope();
        for(int scenario=0;scenario<5;++scenario){
            auto doc=source;QString target=global;int slot=11;
            if(scenario==0)doc.actions[0].title+=" changed";
            if(scenario==1)ap::findPage(doc,global)->actionIds[0].clear();
            if(scenario==2)slot=0;if(scenario==3)target="missing";if(scenario==4)slot=16;
            const auto before=doc;QVERIFY(!ap::ActionClipboard::paste(doc,"scope",target,slot,error));QVERIFY(!error.isEmpty());QVERIFY(doc==before);QCOMPARE(envelope(),cut);
        }
        auto doc=source;QApplication::clipboard()->setText("other content");QVERIFY(!ap::ActionClipboard::available());
        QVERIFY(!ap::ActionClipboard::paste(doc,"scope",global,11,error));QVERIFY(doc==source);
        QVERIFY(!ap::ActionClipboard::copy(doc,"missing","scope",global,0,false,error));QCOMPARE(QApplication::clipboard()->text(),QString("other content"));
        QVERIFY(!ap::ActionClipboard::copy(doc,doc.actions[0].id,"scope",global,1,true,error));QCOMPARE(QApplication::clipboard()->text(),QString("other content"));
    }
    void malformedEnvelopesAndActionsAreRejectedTransactionally()
    {
        const auto source=ap::starterDocument();const auto global=globalPage(source);QString error;
        QVERIFY(ap::ActionClipboard::copy(source,source.actions[0].id,"scope",global,0,true,error));const auto good=envelope();
        QList<QJsonObject> invalid;
        for(const auto& key:QStringList{"format","version","action","cut","scope","session","page","slot"}){auto bad=good;bad.remove(key);invalid.append(bad);}
        for(const auto& pair:QList<QPair<QString,QJsonValue>>{{"version",2},{"cut","yes"},{"slot",0.5},{"slot",-1},{"slot",16},{"session",""},{"page",""}}){auto bad=good;bad[pair.first]=pair.second;invalid.append(bad);}
        auto bad=good;auto action=bad["action"].toObject();action["steps"]=QString("invalid");bad["action"]=action;invalid.append(bad);
        for(const auto& json:invalid){setEnvelope(json);auto doc=source;const auto bytes=QApplication::clipboard()->mimeData()->data(Mime);QVERIFY(!ap::ActionClipboard::available());QVERIFY(!ap::ActionClipboard::paste(doc,"scope",global,11,error));QVERIFY(doc==source);QCOMPARE(QApplication::clipboard()->mimeData()->data(Mime),bytes);}
        QApplication::clipboard()->setText("{broken");QVERIFY(!ap::ActionClipboard::available());
        auto* mime=new QMimeData;mime->setData(Mime,"broken");mime->setText(QJsonDocument(good).toJson());QApplication::clipboard()->setMimeData(mime);QVERIFY(!ap::ActionClipboard::available());
    }
    void actionAndSizeLimitsPreserveDocumentAndClipboardOnFailure()
    {
        auto doc=ap::starterDocument();const auto global=globalPage(doc);QString error;
        while(doc.actions.size()<1000){auto extra=doc.actions[0];extra.id=ap::newId();doc.actions.append(extra);}
        QVERIFY(ap::ActionClipboard::copy(doc,doc.actions[0].id,"scope",global,0,false,error));const auto copied=envelope();const auto full=doc;
        QVERIFY(!ap::ActionClipboard::paste(doc,"scope",global,11,error));QVERIFY(doc==full);QCOMPARE(envelope(),copied);
        QVERIFY(ap::ActionClipboard::copy(doc,doc.actions[0].id,"scope",global,0,true,error));QVERIFY(ap::ActionClipboard::paste(doc,"scope",global,11,error));QCOMPARE(doc.actions.size(),1000);
        doc=ap::starterDocument();QVERIFY(ap::ActionClipboard::copy(doc,doc.actions[0].id,"scope",{},-1,false,error));const auto small=envelope();
        doc.actions[1].description=QString(8*1024*1024,QChar('x'));const auto oversized=doc;
        QVERIFY(!ap::ActionClipboard::paste(doc,"scope",globalPage(doc),11,error));QVERIFY(doc==oversized);QCOMPARE(envelope(),small);
        QVERIFY(!ap::ActionClipboard::copy(doc,doc.actions[1].id,"scope",{},-1,false,error));QCOMPARE(envelope(),small);
        QApplication::clipboard()->setText(QString(8*1024*1024+1,QChar('x')));QVERIFY(!ap::ActionClipboard::available());
    }
    void unfinishedActionCanBeCopiedWithoutRuntimeValidation()
    {
        auto doc=ap::starterDocument();doc.actions[0].steps.clear();QString error;QVERIFY(!ap::validateAction(doc.actions[0]).isEmpty());
        QVERIFY(ap::ActionClipboard::copy(doc,doc.actions[0].id,"scope",{},-1,false,error));QVERIFY(ap::ActionClipboard::available());
        QVERIFY2(ap::ActionClipboard::paste(doc,"scope",globalPage(doc),11,error),qPrintable(error));QVERIFY(doc.actions.last().steps.isEmpty());
    }
};
QTEST_MAIN(ActionClipboardTests)
#include "actionclipboard_tests.moc"
