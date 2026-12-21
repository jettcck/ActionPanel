#include "gestureeditor.h"
#include "gesturemodel.h"
#include "gesturewindow.h"
#include "model.h"
#include "paneltrigger.h"

#include <QComboBox>
#include <QPushButton>
#include <QSignalSpy>
#include <QTableWidget>
#include <QTest>

class GestureTests : public QObject {
    Q_OBJECT
private slots:
    void directionsMatchAndNormalize()
    {
        const QVector<QPointF> input{{20, 140}, {20, 90}, {20, 40}};
        const auto normalized = ap::normalizeGesturePath(input);
        QCOMPARE(normalized.size(), 64);
        const auto matches = ap::matchGestures(input, ap::predefinedGestures());
        QVERIFY(!matches.isEmpty());
        QCOMPARE(matches.first().id, QStringLiteral("up"));
        QVERIFY(matches.first().score > 99.0);
    }

    void sceneInheritanceAndKeyRules()
    {
        auto document = ap::starterDocument();
        document.gestures = ap::predefinedGestures();
        auto* global = ap::findProfile(document, QStringLiteral("global"));
        auto* generic = ap::findProfile(document, QStringLiteral("generic"));
        QVERIFY(global);
        QVERIFY(generic);

        const auto directId = document.actions[0].id;
        const auto ruleId = document.actions[1].id;
        global->gestures.bindings.insert(QStringLiteral("up"),
            {QStringLiteral("关闭窗口"), {ap::QuickActionType::Action, directId, QStringLiteral("direct")}, {}});
        generic->gestures.bindings.insert(QStringLiteral("up"),
            {QString(), {ap::QuickActionType::InheritGlobal, {}, {}}, {}});

        auto inherited = ap::gestureOperation(document, QStringLiteral("generic"), QStringLiteral("up"));
        QCOMPARE(inherited.type, ap::QuickActionType::Action);
        QCOMPARE(inherited.content, directId);
        QCOMPARE(ap::gestureLabel(document, QStringLiteral("generic"), QStringLiteral("up")), QStringLiteral("关闭窗口"));

        ap::CircleKeyRule rule;
        rule.trigger = QStringLiteral("F2");
        rule.actionId = ruleId;
        rule.parameters = QStringLiteral("rule");
        generic->gestures.bindings[QStringLiteral("up")].rules.append(rule);
        const auto keyed = ap::gestureOperation(document, QStringLiteral("generic"), QStringLiteral("up"), QStringLiteral("F2"));
        QCOMPARE(keyed.type, ap::QuickActionType::Action);
        QCOMPARE(keyed.content, ruleId);
        QCOMPARE(keyed.parameters, QStringLiteral("rule"));

        ap::CircleKeyRule any;
        any.trigger = QStringLiteral("Any");
        any.actionId = ruleId;
        generic->gestures.bindings[QStringLiteral("up")].rules.append(any);
        const auto arbitrary = ap::gestureOperation(document, QStringLiteral("generic"), QStringLiteral("up"), QStringLiteral("F7"));
        QCOMPARE(arbitrary.parameters, QStringLiteral("F7"));
    }

    void gestureWindowRunsDirectActionAndKeyConfirmation()
    {
        auto document = ap::starterDocument();
        document.gestures = ap::predefinedGestures();
        document.gestureSettings.showTrace = false;
        document.gestureSettings.showText = false;
        document.gestureSettings.fadeTrace = false;
        auto* global = ap::findProfile(document, QStringLiteral("global"));
        QVERIFY(global);
        global->gestures.bindings.insert(QStringLiteral("up"),
            {QStringLiteral("上移动作"), {ap::QuickActionType::Action, document.actions[0].id, QStringLiteral("direct")}, {}});

        ap::GestureWindow window;
        window.setDocument(document);
        QSignalSpy runs(&window, &ap::GestureWindow::runRequested);
        QSignalSpy dismissed(&window, &ap::GestureWindow::dismissed);
        window.begin({100, 120}, QStringLiteral("global"));
        window.track({100, 40});
        window.release();
        QCOMPARE(runs.size(), 1);
        QCOMPARE(runs[0][0].toString(), document.actions[0].id);
        QCOMPARE(runs[0][1].toString(), QStringLiteral("direct"));
        QCOMPARE(dismissed.size(), 1);

        document.gestureSettings.keyConfirm = true;
        window.setDocument(document);
        runs.clear();
        dismissed.clear();
        window.begin({100, 120}, QStringLiteral("global"));
        window.track({100, 40});
        window.input(QStringLiteral("F3"));
        QCOMPARE(runs.size(), 1);
        QCOMPARE(runs[0][1].toString(), QStringLiteral("F3"));
        QCOMPARE(dismissed.size(), 1);
    }

    void managerAppliesDirectAndKeyBindings()
    {
        auto document = ap::starterDocument();
        document.gestures = ap::predefinedGestures();
        ap::GestureManager manager;
        manager.setDocument(document);
        QCoreApplication::processEvents();

        auto* type = manager.findChild<QComboBox*>(QStringLiteral("quickActionType"));
        auto* action = manager.findChild<QComboBox*>(QStringLiteral("circleDirectAction"));
        auto* apply = manager.findChild<QPushButton*>(QStringLiteral("gestureApplyBinding"));
        auto* addRule = manager.findChild<QPushButton*>(QStringLiteral("gestureAddRule"));
        auto* rules = manager.findChild<QTableWidget*>(QStringLiteral("gestureKeyRules"));
        QVERIFY(type);
        QVERIFY(action);
        QVERIFY(apply);
        QVERIFY(addRule);
        QVERIFY(rules);

        ap::Document emitted;
        int edits = 0;
        QObject::connect(&manager, &ap::GestureManager::documentEdited, [&](const ap::Document& next) {
            emitted = next;
            ++edits;
        });

        type->setCurrentIndex(type->findData(static_cast<int>(ap::QuickActionType::Action)));
        action->setCurrentIndex(action->findData(document.actions[0].id));
        apply->click();
        QVERIFY(edits > 0);
        const auto* global = ap::findProfile(emitted, QStringLiteral("global"));
        QVERIFY(global);
        QCOMPARE(global->gestures.bindings.value(QStringLiteral("up")).direct.content, document.actions[0].id);

        addRule->click();
        QCOMPARE(rules->rowCount(), 1);
        auto* trigger = qobject_cast<QComboBox*>(rules->cellWidget(0, 0));
        auto* target = qobject_cast<QComboBox*>(rules->cellWidget(0, 1));
        QVERIFY(trigger);
        QVERIFY(target);
        trigger->setCurrentText(QStringLiteral("F2"));
        target->setCurrentIndex(target->findData(document.actions[1].id));
        apply->click();
        const auto* updated = ap::findProfile(emitted, QStringLiteral("global"));
        QVERIFY(updated);
        const auto binding = updated->gestures.bindings.value(QStringLiteral("up"));
        QCOMPARE(binding.rules.size(), 1);
        QCOMPARE(binding.rules.first().trigger, QStringLiteral("F2"));
        QCOMPARE(binding.rules.first().actionId, document.actions[1].id);
    }

    void conflictingMouseTriggersAreRejected()
    {
        ap::PanelSettings panel;
        ap::CircleSettings circle;
        ap::GestureSettings gesture;
        circle.mouseButton = QStringLiteral("x1");
        gesture.mouseButton = QStringLiteral("x1");
        ap::PanelTrigger trigger;
        QString error;
        QVERIFY(!trigger.apply(panel, circle, gesture, error));
        QVERIFY(error.contains(QStringLiteral("同一个触发键")));
    }

    void advancedGestureSettingsRoundTrip()
    {
        ap::GestureSettings settings;
        settings.advancedRules.append({QStringLiteral("rule-1"), QStringLiteral("generic"), QStringLiteral("right"), QStringLiteral("Ctrl"), false, 500, true});
        settings.advancedRules.append({QStringLiteral("rule-2"), QStringLiteral("desktop"), QStringLiteral("x1"), QStringLiteral("Shift"), true, 900, false});
        QString error;
        ap::GestureSettings decoded;
        QVERIFY(ap::deserializeGestureSettings(ap::serializeGestureSettings(settings), decoded, error));
        QCOMPARE(decoded.advancedRules, settings.advancedRules);
    }

    void advancedGestureSettingsRejectInvalidRule()
    {
        auto value = ap::serializeGestureSettings({});
        value[QStringLiteral("advancedRules")] = QJsonArray{QJsonObject{
            {QStringLiteral("id"), QStringLiteral("rule")}, {QStringLiteral("profileId"), QStringLiteral("generic")},
            {QStringLiteral("mouseButton"), QStringLiteral("left")}, {QStringLiteral("guideKey"), QStringLiteral("Ctrl")},
            {QStringLiteral("longPress"), false}, {QStringLiteral("longPressMs"), 500}, {QStringLiteral("enabled"), true}}};
        ap::GestureSettings decoded; QString error;
        QVERIFY(!ap::deserializeGestureSettings(value, decoded, error));
        QVERIFY(!error.isEmpty());
    }
};

QTEST_MAIN(GestureTests)
#include "gesture_tests.moc"
