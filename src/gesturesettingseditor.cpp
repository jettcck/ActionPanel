#include "gesturesettingseditor.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QHeaderView>
#include <QComboBox>
#include <QToolButton>
#include <QHBoxLayout>

namespace ap {
GestureSettingsEditor::GestureSettingsEditor(QWidget* parent) : QWidget(parent)
{
    auto* form = new QFormLayout(this);
    button_ = new QComboBox;
    button_->setObjectName(QStringLiteral("settingsGestureButton"));
    for (const auto& item : QList<QPair<QString, QString>>{
        {"none", QStringLiteral("- 无 -")}, {"middle", QStringLiteral("鼠标中键")},
        {"right", QStringLiteral("鼠标右键")}, {"x1", QStringLiteral("鼠标侧键 X1")},
        {"x2", QStringLiteral("鼠标侧键 X2")}})
        button_->addItem(item.second, item.first);
    form->addRow(QStringLiteral("触发键"), button_);

    auto* hint = new QLabel(QStringLiteral("按住触发键并立即移动鼠标，绘制轨迹后松开执行。"));
    hint->setWordWrap(true);
    form->addRow(hint);

    repeat_ = new QLineEdit;
    repeat_->setObjectName(QStringLiteral("settingsGestureRepeat"));
    form->addRow(QStringLiteral("重复触发键"), repeat_);

    const auto flag = [&](const QString& key, const QString& text) {
        auto* field = new QCheckBox(text);
        field->setObjectName(QStringLiteral("gesture_") + key);
        flags_.insert(key, field);
        form->addRow(field);
    };
    flag(QStringLiteral("activateWindow"), QStringLiteral("激活轨迹开始位置的窗口"));
    flag(QStringLiteral("showTrace"), QStringLiteral("显示手势轨迹"));
    flag(QStringLiteral("showText"), QStringLiteral("显示文字提示"));
    flag(QStringLiteral("fixedText"), QStringLiteral("在固定位置显示提示文字"));
    flag(QStringLiteral("fadeTrace"), QStringLiteral("渐变消除轨迹"));
    flag(QStringLiteral("keyConfirm"), QStringLiteral("允许按键确认并将键值传递给动作"));
    flag(QStringLiteral("defaultDisabled"), QStringLiteral("默认禁用手势功能"));

    const auto number = [&](const QString& key, const QString& label, int low, int high) {
        auto* field = new QSpinBox;
        field->setObjectName(QStringLiteral("gesture_") + key);
        field->setRange(low, high);
        numbers_.insert(key, field);
        form->addRow(label, field);
    };
    number(QStringLiteral("minimumMatch"), QStringLiteral("最低匹配度"), 0, 100);
    number(QStringLiteral("lineWidth"), QStringLiteral("轨迹宽度"), 1, 30);
    number(QStringLiteral("hintDelayMs"), QStringLiteral("备选提示延迟（毫秒）"), 0, 60000);

    const auto color = [&](const QString& key, const QString& label) {
        auto* field = new QLineEdit;
        field->setObjectName(QStringLiteral("gesture_") + key);
        colors_.insert(key, field);
        form->addRow(label, field);
    };
    color(QStringLiteral("unmatchedColor"), QStringLiteral("未识别轨迹颜色"));
    color(QStringLiteral("matchedColor"), QStringLiteral("成功识别轨迹颜色"));

    auto* advancedLabel = new QLabel(QStringLiteral("高级鼠标触发"));
    advancedLabel->setObjectName(QStringLiteral("gestureAdvancedHeading"));
    form->addRow(advancedLabel);
    advanced_ = new QTableWidget(0, 6);
    advanced_->setObjectName(QStringLiteral("gestureAdvancedRules"));
    advanced_->setHorizontalHeaderLabels({QStringLiteral("启用"), QStringLiteral("场景"), QStringLiteral("鼠标键"), QStringLiteral("方式"), QStringLiteral("引导键"), QStringLiteral("长按毫秒")});
    advanced_->horizontalHeader()->setStretchLastSection(true);
    advanced_->setMinimumHeight(120);
    form->addRow(advanced_);
    auto* advancedButtons = new QHBoxLayout;
    auto* addAdvanced = new QPushButton(QStringLiteral("添加高级触发"));
    auto* removeAdvanced = new QPushButton(QStringLiteral("移除选中"));
    advancedButtons->addWidget(addAdvanced); advancedButtons->addWidget(removeAdvanced); advancedButtons->addStretch();
    form->addRow(advancedButtons);
    connect(addAdvanced, &QPushButton::clicked, this, [this] {
        const int row = advanced_->rowCount(); advanced_->insertRow(row);
        auto* enabled = new QCheckBox; enabled->setChecked(true); advanced_->setCellWidget(row, 0, enabled);
        auto* profile = new QLineEdit(QStringLiteral("global")); advanced_->setCellWidget(row, 1, profile);
        auto* button = new QComboBox; button->addItems({QStringLiteral("鼠标中键"), QStringLiteral("鼠标右键"), QStringLiteral("鼠标侧键 X1"), QStringLiteral("鼠标侧键 X2")}); button->setCurrentIndex(1); advanced_->setCellWidget(row, 2, button);
        auto* mode = new QComboBox; mode->addItems({QStringLiteral("引导键+移动"), QStringLiteral("长按后移动")}); advanced_->setCellWidget(row, 3, mode);
        auto* key = new QLineEdit(QStringLiteral("Ctrl")); advanced_->setCellWidget(row, 4, key);
        auto* ms = new QSpinBox; ms->setRange(100, 5000); ms->setValue(500); advanced_->setCellWidget(row, 5, ms);
        const auto id = newId();
        for (int column = 0; column < advanced_->columnCount(); ++column)
            if (auto* widget = advanced_->cellWidget(row, column)) widget->setProperty("advancedRuleId", id);
    });
    connect(removeAdvanced, &QPushButton::clicked, this, [this] { if (advanced_->currentRow() >= 0) advanced_->removeRow(advanced_->currentRow()); });

    auto* manage = new QPushButton(QStringLiteral("打开手势管理"));
    manage->setObjectName(QStringLiteral("settingsManageGestures"));
    form->addRow(manage);
    connect(manage, &QPushButton::clicked, this, &GestureSettingsEditor::manageRequested);
    setSettings({});
}

void GestureSettingsEditor::setSettings(const GestureSettings& settings)
{
    button_->setCurrentIndex(button_->findData(settings.mouseButton));
    repeat_->setText(settings.repeatKey);
    flags_.value(QStringLiteral("activateWindow"))->setChecked(settings.activateWindow);
    flags_.value(QStringLiteral("showTrace"))->setChecked(settings.showTrace);
    flags_.value(QStringLiteral("showText"))->setChecked(settings.showText);
    flags_.value(QStringLiteral("fixedText"))->setChecked(settings.fixedText);
    flags_.value(QStringLiteral("fadeTrace"))->setChecked(settings.fadeTrace);
    flags_.value(QStringLiteral("keyConfirm"))->setChecked(settings.keyConfirm);
    flags_.value(QStringLiteral("defaultDisabled"))->setChecked(settings.defaultDisabled);
    numbers_.value(QStringLiteral("minimumMatch"))->setValue(settings.minimumMatch);
    numbers_.value(QStringLiteral("lineWidth"))->setValue(settings.lineWidth);
    numbers_.value(QStringLiteral("hintDelayMs"))->setValue(settings.hintDelayMs);
    colors_.value(QStringLiteral("unmatchedColor"))->setText(settings.unmatchedColor);
    colors_.value(QStringLiteral("matchedColor"))->setText(settings.matchedColor);
    advanced_->setRowCount(0);
    for (const auto& rule : settings.advancedRules) {
        const int row = advanced_->rowCount(); advanced_->insertRow(row);
        auto* enabled = new QCheckBox; enabled->setChecked(rule.enabled); advanced_->setCellWidget(row, 0, enabled);
        auto* profile = new QLineEdit(rule.profileId); advanced_->setCellWidget(row, 1, profile);
        auto* button = new QComboBox; button->addItems({QStringLiteral("鼠标中键"), QStringLiteral("鼠标右键"), QStringLiteral("鼠标侧键 X1"), QStringLiteral("鼠标侧键 X2")});
        button->setCurrentIndex(QMap<QString, int>{{"middle", 0}, {"right", 1}, {"x1", 2}, {"x2", 3}}.value(rule.mouseButton, 1)); advanced_->setCellWidget(row, 2, button);
        auto* mode = new QComboBox; mode->addItems({QStringLiteral("引导键+移动"), QStringLiteral("长按后移动")}); mode->setCurrentIndex(rule.longPress ? 1 : 0); advanced_->setCellWidget(row, 3, mode);
        auto* key = new QLineEdit(rule.guideKey); advanced_->setCellWidget(row, 4, key);
        auto* ms = new QSpinBox; ms->setRange(100, 5000); ms->setValue(rule.longPressMs); advanced_->setCellWidget(row, 5, ms);
        for (int column = 0; column < advanced_->columnCount(); ++column)
            if (auto* widget = advanced_->cellWidget(row, column)) widget->setProperty("advancedRuleId", rule.id);
    }
}

GestureSettings GestureSettingsEditor::settings() const
{
    GestureSettings settings;
    settings.mouseButton = button_->currentData().toString();
    settings.repeatKey = repeat_->text().trimmed();
    settings.activateWindow = flags_.value(QStringLiteral("activateWindow"))->isChecked();
    settings.showTrace = flags_.value(QStringLiteral("showTrace"))->isChecked();
    settings.showText = flags_.value(QStringLiteral("showText"))->isChecked();
    settings.fixedText = flags_.value(QStringLiteral("fixedText"))->isChecked();
    settings.fadeTrace = flags_.value(QStringLiteral("fadeTrace"))->isChecked();
    settings.keyConfirm = flags_.value(QStringLiteral("keyConfirm"))->isChecked();
    settings.defaultDisabled = flags_.value(QStringLiteral("defaultDisabled"))->isChecked();
    settings.minimumMatch = numbers_.value(QStringLiteral("minimumMatch"))->value();
    settings.lineWidth = numbers_.value(QStringLiteral("lineWidth"))->value();
    settings.hintDelayMs = numbers_.value(QStringLiteral("hintDelayMs"))->value();
    settings.unmatchedColor = colors_.value(QStringLiteral("unmatchedColor"))->text().trimmed();
    settings.matchedColor = colors_.value(QStringLiteral("matchedColor"))->text().trimmed();
    const QMap<int, QString> buttons{{0, "middle"}, {1, "right"}, {2, "x1"}, {3, "x2"}};
    for (int row = 0; row < advanced_->rowCount(); ++row) {
        auto* enabled = qobject_cast<QCheckBox*>(advanced_->cellWidget(row, 0));
        auto* profile = qobject_cast<QLineEdit*>(advanced_->cellWidget(row, 1));
        auto* button = qobject_cast<QComboBox*>(advanced_->cellWidget(row, 2));
        auto* mode = qobject_cast<QComboBox*>(advanced_->cellWidget(row, 3));
        auto* key = qobject_cast<QLineEdit*>(advanced_->cellWidget(row, 4));
        auto* ms = qobject_cast<QSpinBox*>(advanced_->cellWidget(row, 5));
        if (!enabled || !profile || !button || !mode || !key || !ms) continue;
        GestureTriggerRule rule;
        const auto storedId = advanced_->cellWidget(row, 0)->property("advancedRuleId").toString();
        rule.id = storedId.isEmpty() ? newId() : storedId;
        rule.profileId = profile->text().trimmed();
        rule.mouseButton = buttons.value(button->currentIndex(), QStringLiteral("right"));
        rule.guideKey = key->text().trimmed();
        rule.longPress = mode->currentIndex() == 1;
        rule.longPressMs = ms->value();
        rule.enabled = enabled->isChecked();
        settings.advancedRules.append(rule);
    }
    return settings;
}
}
