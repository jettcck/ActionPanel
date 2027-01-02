#include "gestureeditor.h"
#include "gesturemodel.h"
#include "circlemodel.h"
#include "quickactioneditor.h"
#include "actionicon.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QTableWidget>
#include <QHeaderView>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPen>

namespace ap {
namespace {
class TraceCanvas : public QWidget {
public:
    explicit TraceCanvas(QWidget* parent = nullptr) : QWidget(parent) { setMinimumSize(300, 220); setMouseTracking(true); }
    void setPoints(const QVector<QPointF>& points) { points_ = points; drawing_ = false; update(); }
    void setDrawing(bool drawing) { drawing_ = drawing; points_.clear(); update(); }
    const QVector<QPointF>& points() const { return points_; }
protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this); painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(rect(), QColor("#fbfcfe"));
        painter.setPen(QPen(QColor("#dce3f0"), 1));
        painter.drawRect(rect().adjusted(0, 0, -1, -1));
        if (points_.isEmpty()) return;
        QRectF bounds(points_.first(), QSizeF(0, 0));
        for (const auto& point : points_) bounds = bounds.united(QRectF(point, QSizeF(0, 0)));
        const qreal scale = qMin((width() - 36.0) / qMax(bounds.width(), 1.0), (height() - 36.0) / qMax(bounds.height(), 1.0));
        const QPointF center = bounds.center();
        QPainterPath path;
        for (int index = 0; index < points_.size(); ++index) {
            const QPointF at = QPointF(width() / 2.0, height() / 2.0) + (points_[index] - center) * scale;
            if (index == 0) path.moveTo(at); else path.lineTo(at);
        }
        painter.setPen(QPen(QColor("#526df1"), 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPath(path);
        painter.setPen(Qt::NoPen); painter.setBrush(QColor("#526df1"));
        painter.drawEllipse(path.pointAtPercent(0), 5, 5);
        painter.setBrush(QColor("#f15b6c")); painter.drawEllipse(path.pointAtPercent(1), 5, 5);
    }
    void mousePressEvent(QMouseEvent* event) override
    {
        if (!drawing_ || event->button() != Qt::LeftButton) return;
        points_.clear(); points_.append(event->position()); update();
    }
    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (!drawing_ || !(event->buttons() & Qt::LeftButton)) return;
        if (points_.isEmpty() || QLineF(points_.last(), event->position()).length() >= 2) points_.append(event->position());
        update();
    }
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (drawing_ && event->button() == Qt::LeftButton && points_.size() > 1) update();
    }
private:
    QVector<QPointF> points_;
    bool drawing_ = false;
};

QComboBox* actionChoices(const Document& document)
{
    auto* combo = new QComboBox;
    combo->addItem(QStringLiteral("- 无 -"), QString());
    for (const auto& action : document.actions) combo->addItem(actionIcon(action.iconFile,action.icon,document.panel.iconColor), action.title, action.id);
    return combo;
}
}

GestureManager::GestureManager(QWidget* parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("gestureManager"));
    setWindowTitle(QStringLiteral("ActionPanel · 手势管理"));
    resize(1120, 760);
    auto* root = new QHBoxLayout(this);
    auto* left = new QVBoxLayout;
    profiles_ = new QListWidget; profiles_->setObjectName(QStringLiteral("gestureProfiles")); profiles_->setMinimumWidth(170); left->addWidget(profiles_, 1);
    defaultDisabled_ = new QCheckBox(QStringLiteral("默认禁用手势")); defaultDisabled_->setObjectName(QStringLiteral("gestureDefaultDisabled")); left->addWidget(defaultDisabled_);
    root->addLayout(left, 1);

    auto* middle = new QVBoxLayout;
    traces_ = new QListWidget; traces_->setObjectName(QStringLiteral("gestureTraces")); middle->addWidget(traces_, 1);
    auto* traceButtons = new QHBoxLayout;
    const auto button = [&](const QString& text, const char* name, auto slot) {
        auto* item = new QPushButton(text); item->setObjectName(name); traceButtons->addWidget(item); connect(item, &QPushButton::clicked, this, slot); return item;
    };
    button(QStringLiteral("预置"), "gestureAddPredefined", [this] { addPredefined(); });
    button(QStringLiteral("自绘"), "gestureAddCustom", [this] { addCustom(); });
    button(QStringLiteral("重绘"), "gestureRedraw", [this] { redraw(); });
    button(QStringLiteral("删除"), "gestureDelete", [this] { removeTrace(); });
    middle->addLayout(traceButtons); root->addLayout(middle, 1);

    auto* right = new QVBoxLayout;
    availability_ = new QComboBox; availability_->setObjectName(QStringLiteral("gestureAvailability"));
    availability_->addItem(QStringLiteral("跟随全局设置"), -1); availability_->addItem(QStringLiteral("在此软件下禁用手势"), 0); availability_->addItem(QStringLiteral("在此软件下启用手势"), 1);
    right->addWidget(availability_);
    name_ = new QLineEdit; name_->setObjectName(QStringLiteral("gestureOperationName")); name_->setPlaceholderText(QStringLiteral("操作名称（用于提示）")); right->addWidget(name_);
    canvas_ = new TraceCanvas; canvas_->setObjectName(QStringLiteral("gestureCanvas")); right->addWidget(canvas_, 1);
    direct_ = new QuickActionEditor(document_); direct_->setObjectName(QStringLiteral("gestureDirectOperation")); right->addWidget(direct_);
    rules_ = new QTableWidget(0, 4); rules_->setObjectName(QStringLiteral("gestureKeyRules")); rules_->setHorizontalHeaderLabels({QStringLiteral("按键"), QStringLiteral("动作"), QStringLiteral("参数"), QStringLiteral("操作设置")}); rules_->horizontalHeader()->setStretchLastSection(true); right->addWidget(rules_, 1);
    auto* ruleButtons = new QHBoxLayout;
    auto* add = new QPushButton(QStringLiteral("添加按键触发")); add->setObjectName(QStringLiteral("gestureAddRule")); ruleButtons->addWidget(add);
    auto* remove = new QPushButton(QStringLiteral("移除规则")); remove->setObjectName(QStringLiteral("gestureRemoveRule")); ruleButtons->addWidget(remove); right->addLayout(ruleButtons);
    auto* apply = new QPushButton(QStringLiteral("应用动作")); apply->setObjectName(QStringLiteral("gestureApplyBinding")); right->addWidget(apply);
    auto* close = new QPushButton(QStringLiteral("关闭")); right->addWidget(close); connect(close, &QPushButton::clicked, this, &QDialog::close); root->addLayout(right, 3);

    connect(profiles_, &QListWidget::currentRowChanged, this, [this] { if (!loading_) { refreshEditor(); refreshBinding(); } });
    connect(traces_, &QListWidget::currentRowChanged, this, [this] { if (!loading_) { refreshEditor(); refreshBinding(); } });
    connect(defaultDisabled_, &QCheckBox::toggled, this, [this](bool value) { if (!loading_) { document_.gestureSettings.defaultDisabled = value; commit(); } });
    connect(availability_, &QComboBox::currentIndexChanged, this, [this] { if (!loading_) { if (auto* profile = findProfile(document_, profileId())) { profile->gestures.availability = availability_->currentData().toInt(); commit(); } } });
    connect(add, &QPushButton::clicked, this, [this] { addRule(); });
    connect(remove, &QPushButton::clicked, this, [this] { removeRule(); });
    connect(apply, &QPushButton::clicked, this, [this] { editBinding(); });
}

QString GestureManager::profileId() const { return profiles_->currentItem() ? profiles_->currentItem()->data(Qt::UserRole).toString() : QString(); }
QString GestureManager::traceId() const { return traces_->currentItem() ? traces_->currentItem()->data(Qt::UserRole).toString() : QString(); }

void GestureManager::setDocument(const Document& document)
{
    const auto profile = profileId(); const auto trace = traceId(); document_ = document; refreshProfiles(profile); refreshTraces(trace); refreshEditor(); refreshBinding();
}
void GestureManager::selectProfile(const QString& id)
{
    for (int row = 0; row < profiles_->count(); ++row) if (profiles_->item(row)->data(Qt::UserRole) == id) { profiles_->setCurrentRow(row); return; }
    if (profiles_->count()) profiles_->setCurrentRow(0);
}
void GestureManager::refreshProfiles(const QString& selected)
{
    loading_ = true; profiles_->clear(); int row = 0;
    for (const auto& profile : document_.profiles) { auto* item = new QListWidgetItem(profile.title, profiles_); item->setData(Qt::UserRole, profile.id); if (profile.id == selected) row = profiles_->count() - 1; }
    profiles_->setCurrentRow(profiles_->count() ? row : -1); loading_ = false;
    defaultDisabled_->setChecked(document_.gestureSettings.defaultDisabled); defaultDisabled_->setVisible(profileId() == QStringLiteral("global"));
    const auto* profile = findProfile(document_, profileId()); availability_->setVisible(profileId() != QStringLiteral("global")); availability_->setCurrentIndex(availability_->findData(profile ? profile->gestures.availability : -1));
}
void GestureManager::refreshTraces(const QString& selected)
{
    loading_ = true; traces_->clear(); int row = 0;
    for (const auto& trace : document_.gestures) { auto* item = new QListWidgetItem(trace.name, traces_); item->setData(Qt::UserRole, trace.id); if (trace.id == selected) row = traces_->count() - 1; }
    traces_->setCurrentRow(traces_->count() ? row : -1); loading_ = false;
}
void GestureManager::refreshEditor()
{
    auto* canvas = static_cast<TraceCanvas*>(canvas_); const auto trace = std::find_if(document_.gestures.cbegin(), document_.gestures.cend(), [this](const GestureTrace& item) { return item.id == traceId(); });
    canvas->setPoints(trace == document_.gestures.cend() ? QVector<QPointF>{} : trace->points);
}
void GestureManager::refreshBinding()
{
    loading_ = true;
    auto* profile = findProfile(document_, profileId()); const auto id = traceId();
    const auto binding = profile ? profile->gestures.bindings.value(id) : GestureBinding{};
    name_->setText(binding.name);
    direct_->setDocument(document_); direct_->setAction(binding.direct.type == QuickActionType::None ? QuickAction{} : binding.direct);
    rules_->setRowCount(0);
    for (const auto& rule : binding.rules) {
        const int row = rules_->rowCount(); rules_->insertRow(row);
        auto* trigger = new QComboBox; trigger->setEditable(true); trigger->addItems({"F1", "F2", "LeftButton", "RightButton", "MiddleButton", "X1", "X2", "WheelUp", "WheelDown", "WheelLeft", "WheelRight", "Any"}); trigger->setCurrentText(rule.trigger); rules_->setCellWidget(row, 0, trigger);
        auto* target = actionChoices(document_); target->setCurrentIndex(target->findData(rule.actionId)); target->setEnabled(!rule.operation.has_value()); rules_->setCellWidget(row, 1, target);
        rules_->setItem(row, 2, new QTableWidgetItem(rule.parameters)); if (rule.operation) rules_->item(row, 2)->setFlags(rules_->item(row, 2)->flags() & ~Qt::ItemIsEditable);
        auto* edit = new QPushButton(rule.operation ? quickActionLabel(*rule.operation, document_) : QStringLiteral("设置…")); if (rule.operation) edit->setProperty("quickAction", QVariant::fromValue(*rule.operation)); rules_->setCellWidget(row, 3, edit);
        connect(edit, &QPushButton::clicked, this, [this, row] { editRule(row); });
    }
    loading_ = false;
}

void GestureManager::commit()
{
    refreshProfiles(profileId()); refreshTraces(traceId()); refreshEditor(); refreshBinding(); emit documentEdited(document_);
}

void GestureManager::addPredefined()
{
    for (const auto& trace : predefinedGestures()) if (std::none_of(document_.gestures.cbegin(), document_.gestures.cend(), [&trace](const GestureTrace& item) { return item.id == trace.id; })) document_.gestures.append(trace);
    commit();
}

void GestureManager::addCustom()
{
    bool ok = false; const auto name = QInputDialog::getText(this, QStringLiteral("添加手势轨迹"), QStringLiteral("轨迹名称"), QLineEdit::Normal, QStringLiteral("自定义手势"), &ok).trimmed(); if (!ok || name.isEmpty()) return;
    QDialog dialog(this); dialog.setWindowTitle(QStringLiteral("绘制手势轨迹")); auto* layout = new QVBoxLayout(&dialog); auto* canvas = new TraceCanvas; canvas->setDrawing(true); layout->addWidget(canvas); auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel); layout->addWidget(buttons); connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept); connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted || normalizeGesturePath(canvas->points()).isEmpty()) return;
    document_.gestures.append({newId(), name, canvas->points(), true}); commit();
}
void GestureManager::redraw()
{
    const auto id = traceId(); auto current = std::find_if(document_.gestures.begin(), document_.gestures.end(), [&id](const GestureTrace& item) { return item.id == id; }); if (current == document_.gestures.end() || !current->custom) return;
    QDialog dialog(this); dialog.setWindowTitle(QStringLiteral("重绘手势轨迹")); auto* layout = new QVBoxLayout(&dialog); auto* canvas = new TraceCanvas; canvas->setDrawing(true); layout->addWidget(canvas); auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel); layout->addWidget(buttons); connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept); connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted || normalizeGesturePath(canvas->points()).isEmpty()) return; current->points = canvas->points(); commit();
}
void GestureManager::removeTrace()
{
    const auto id = traceId(); if (id.isEmpty()) return;
    for (const auto& profile : document_.profiles) {
        const auto binding = profile.gestures.bindings.value(id);
        if (binding.direct.type != QuickActionType::None && binding.direct.type != QuickActionType::InheritGlobal) {
            QMessageBox::information(this, QStringLiteral("无法删除"), QStringLiteral("请先清除该轨迹在所有场景中的动作。")); return;
        }
        if (!binding.rules.isEmpty()) {
            QMessageBox::information(this, QStringLiteral("无法删除"), QStringLiteral("请先清除该轨迹在所有场景中的动作。")); return;
        }
    }
    document_.gestures.erase(std::remove_if(document_.gestures.begin(), document_.gestures.end(), [&id](const GestureTrace& item) { return item.id == id; }), document_.gestures.end()); for (auto& profile : document_.profiles) profile.gestures.bindings.remove(id); commit();
}
void GestureManager::editBinding()
{
    auto* profile = findProfile(document_, profileId()); if (!profile || traceId().isEmpty()) return;
    GestureBinding next = profile->gestures.bindings.value(traceId()); next.name = name_->text().trimmed(); next.direct = direct_->action(); if (next.direct.type == QuickActionType::None) next.direct = {};
    next.rules.clear();
    for (int row = 0; row < rules_->rowCount(); ++row) {
        const auto trigger = normalizeCircleTrigger(qobject_cast<QComboBox*>(rules_->cellWidget(row, 0))->currentText());
        const auto target = qobject_cast<QComboBox*>(rules_->cellWidget(row, 1));
        const auto stored = rules_->cellWidget(row, 3)->property("quickAction");
        if (stored.isValid()) next.rules.append({trigger, {}, {}, stored.value<QuickAction>()});
        else next.rules.append({trigger, target->currentData().toString(), rules_->item(row, 2)->text()});
    }
    GestureLayout candidate = profile->gestures; candidate.bindings.insert(traceId(), next);
    QSet<QString> traceIds; for (const auto& trace : document_.gestures) traceIds.insert(trace.id);
    QSet<QString> actionIds; for (const auto& action : document_.actions) actionIds.insert(action.id);
    GestureLayout normalized; QString error;
    if (!deserializeGestureLayout(serializeGestureLayout(candidate), traceIds, actionIds, normalized, error)) {
        QMessageBox::warning(this, QStringLiteral("无法应用手势动作"), error); return;
    }
    profile->gestures = normalized; commit();
}
void GestureManager::editRule(int row)
{
    if (row < 0 || row >= rules_->rowCount()) return;
    auto* edit = qobject_cast<QPushButton*>(rules_->cellWidget(row, 3));
    auto* target = qobject_cast<QComboBox*>(rules_->cellWidget(row, 1));
    if (!edit || !target || !rules_->item(row, 2)) return;
    QDialog dialog(this); dialog.setWindowTitle(QStringLiteral("按键触发操作")); dialog.setObjectName(QStringLiteral("gestureRuleOperationDialog")); dialog.resize(600, 360);
    auto* layout = new QVBoxLayout(&dialog); auto* editor = new QuickActionEditor(document_); layout->addWidget(editor);
    const auto stored = edit->property("quickAction");
    editor->setAction(stored.isValid() ? stored.value<QuickAction>() : QuickAction{QuickActionType::Action, target->currentData().toString(), rules_->item(row, 2)->text()});
    auto* status = new QLabel; status->setWordWrap(true); layout->addWidget(status);
    auto* footer = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel); layout->addWidget(footer);
    connect(footer, &QDialogButtonBox::accepted, &dialog, [this, &dialog, editor, status] {
        QSet<QString> actionIds; for (const auto& action : document_.actions) actionIds.insert(action.id);
        const auto error = validateQuickAction(editor->action(), actionIds); status->setText(error); if (error.isEmpty()) dialog.accept();
    });
    connect(footer, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) return;
    const auto result = editor->action();
    const bool action = result.type == QuickActionType::Action;
    const bool empty = result.type == QuickActionType::None;
    edit->setProperty("quickAction", action || empty ? QVariant{} : QVariant::fromValue(result));
    edit->setText(action || empty ? QStringLiteral("设置…") : quickActionLabel(result, document_));
    target->setEnabled(action || empty);
    if (action) { target->setCurrentIndex(target->findData(result.content)); rules_->item(row, 2)->setText(result.parameters); }
    if (empty) { target->setCurrentIndex(0); rules_->item(row, 2)->setText({}); }
}
void GestureManager::addRule()
{
    if (traceId().isEmpty() || rules_->rowCount() >= 256) return;
    const int row = rules_->rowCount(); rules_->insertRow(row);
    auto* trigger = new QComboBox; trigger->setEditable(true); trigger->addItems({"F1", "F2", "LeftButton", "RightButton", "MiddleButton", "X1", "X2", "WheelUp", "WheelDown", "WheelLeft", "WheelRight", "Any"}); trigger->setCurrentText(QStringLiteral("F1")); rules_->setCellWidget(row, 0, trigger);
    auto* target = actionChoices(document_); rules_->setCellWidget(row, 1, target); rules_->setItem(row, 2, new QTableWidgetItem);
    auto* edit = new QPushButton(QStringLiteral("设置…")); rules_->setCellWidget(row, 3, edit); connect(edit, &QPushButton::clicked, this, [this, row] { editRule(row); });
}
void GestureManager::removeRule() { if (rules_->currentRow() >= 0) rules_->removeRow(rules_->currentRow()); }
}
