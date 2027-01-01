#include "actionclipboard.h"
#include "workflowrefactor.h"
#include <QApplication>
#include <QClipboard>
#include <QJsonDocument>
#include <QMimeData>
#include <QUuid>
#include <cmath>

namespace ap {
namespace {
constexpr auto ActionMime = "application/x-actionpanel-action";
constexpr qint64 MaximumBytes = 8 * 1024 * 1024;

const QString& session()
{
    static const auto id = QUuid::createUuid().toString();
    return id;
}

QString librarySession(const QString& scope)
{
    // Distinguish local references from portable snapshots without copying
    // the source configuration path to the clipboard.
    static QMap<QString,QString> ids;
    if(!ids.contains(scope))ids.insert(scope,newId());
    return ids.value(scope);
}

QJsonObject actionJson(const Action& action)
{
    Document shell;
    shell.actions = {action};
    return serialize(shell).value("actions").toArray()[0].toObject();
}

bool decode(QJsonObject& envelope, Action& action, QString& error)
{
    const auto* mime = QApplication::clipboard()->mimeData();
    if (!mime) {
        error = QStringLiteral("剪贴板中没有动作。");
        return false;
    }
    const auto bytes = mime->hasFormat(ActionMime) ? mime->data(ActionMime) : mime->text().toUtf8();
    if (bytes.size() > MaximumBytes) {
        error = QStringLiteral("剪贴板动作超过 8 MB。");
        return false;
    }
    QJsonParseError parse;
    const auto json = QJsonDocument::fromJson(bytes, &parse);
    if (parse.error != QJsonParseError::NoError || !json.isObject()) {
        error = QStringLiteral("剪贴板中没有有效动作。");
        return false;
    }
    envelope = json.object();
    if (envelope.value("format") != "actionpanel-action" || envelope.value("version") != QJsonValue(1) ||
        !envelope.value("action").isObject() || !envelope.value("cut").isBool()) {
        error = QStringLiteral("剪贴板动作格式或版本无效。");
        return false;
    }
    // Reuse configuration validation without importing any pages, settings or runtime state.
    auto shell = serialize(starterDocument());
    shell["actions"] = QJsonArray{envelope.value("action")};
    if(envelope.contains("publicSubprograms"))shell["publicSubprograms"]=envelope.value("publicSubprograms");
    auto pages = shell.value("pages").toArray();
    for (int i = 0; i < pages.size(); ++i) {
        auto page = pages[i].toObject();
        QJsonArray positions;
        for (int j = 0; j < PageSlots; ++j) positions.append("");
        page["slots"] = positions;
        pages[i] = page;
    }
    shell["pages"] = pages;
    Document checked;
    if (!deserialize(shell, checked, error)) return false;
    action = checked.actions[0];
    if (envelope.value("cut").toBool()) {
        const auto index = envelope.value("slot");
        const double number = index.toDouble(-1);
        if (!envelope.value("scope").isString() || envelope.value("scope").toString().isEmpty() ||
            !envelope.value("session").isString() || envelope.value("session").toString().isEmpty() ||
            !envelope.value("page").isString() || envelope.value("page").toString().isEmpty() ||
            !index.isDouble() || !std::isfinite(number) || number != std::floor(number) || number < 0 || number >= PageSlots) {
            error = QStringLiteral("剪切动作的来源无效。");
            return false;
        }
    }
    return true;
}

void publish(const QJsonObject& envelope)
{
    const auto bytes = QJsonDocument(envelope).toJson(QJsonDocument::Compact);
    auto* mime = new QMimeData;
    mime->setData(ActionMime, bytes);
    mime->setText(QString::fromUtf8(bytes));
    QApplication::clipboard()->setMimeData(mime);
}

bool publishChecked(const QJsonObject& envelope, QString& error)
{
    if (QJsonDocument(envelope).toJson(QJsonDocument::Compact).size() > MaximumBytes) {
        error = QStringLiteral("剪贴板动作超过 8 MB。");
        return false;
    }
    publish(envelope);
    return true;
}
}

bool ActionClipboard::copy(const Document& document, const QString& actionId, const QString& scope,
                           const QString& pageId, int slot, bool cut, QString& error)
{
    error.clear();
    const auto* action = findAction(document, actionId);
    if (!action) {
        error = QStringLiteral("动作不存在。");
        return false;
    }
    if (cut) {
        const auto* page = findPage(document, pageId);
        if (scope.isEmpty() || !page || slot < 0 || slot >= page->actionIds.size() || page->actionIds[slot] != actionId) {
            error = QStringLiteral("剪切动作的来源已变化。");
            return false;
        }
    }
    QJsonObject envelope{{"format", "actionpanel-action"}, {"version", 1}, {"action", actionJson(*action)}, {"cut", cut}};
    const auto dependencies=referencedPublicSubprograms(document,*action);
    if(!dependencies.isEmpty()){
        envelope.insert("publicSubprograms",serializeSubprograms(dependencies));
        envelope.insert("librarySession",librarySession(scope));
    }
    if (cut) {
        envelope.insert("scope", scope);
        envelope.insert("session", session());
        envelope.insert("page", pageId);
        envelope.insert("slot", slot);
    }
    return publishChecked(envelope, error);
}

bool ActionClipboard::copy(const Action& action, QString& error)
{
    error.clear();
    return publishChecked({{"format", "actionpanel-action"}, {"version", 1}, {"action", actionJson(action)}, {"cut", false}}, error);
}

bool ActionClipboard::available()
{
    QJsonObject envelope;
    Action action;
    QString error;
    return decode(envelope, action, error);
}

bool ActionClipboard::paste(Document& document, const QString& scope, const QString& pageId, int slot, QString& error)
{
    error.clear();
    QJsonObject envelope;
    Action action;
    if (!decode(envelope, action, error)) return false;
    const auto* target = findPage(document, pageId);
    if (!target || slot < 0 || slot >= target->actionIds.size()) {
        error = QStringLiteral("粘贴位置已变化。");
        return false;
    }
    auto next = document;
    const bool moving = envelope.value("cut").toBool() && envelope.value("session").toString() == session() &&
                        envelope.value("scope").toString() == scope;
    if (moving) {
        const auto fromPage = envelope.value("page").toString();
        const int from = envelope.value("slot").toInt(-1);
        const auto* current = findAction(document, action.id);
        auto* source = findPage(next, fromPage);
        if (!source || from < 0 || from >= source->actionIds.size() || source->actionIds[from] != action.id ||
            !current || actionJson(*current) != actionJson(action)) {
            error = QStringLiteral("剪切动作已修改或移动，请重新剪切。");
            return false;
        }
        if (fromPage == pageId && from == slot) {
            error = QStringLiteral("来源和目标是同一位置。");
            return false;
        }
        source->actionIds[from].clear();
    } else {
        if (next.actions.size() >= 1000) {
            error = QStringLiteral("动作数量超过 1000。");
            return false;
        }
        if(envelope.contains("publicSubprograms")){
            Document snapshot;
            if(!deserializeSubprograms(envelope.value("publicSubprograms").toArray(),snapshot.publicSubprograms,error))return false;
            const bool same=envelope.value("librarySession").toString()==librarySession(scope) &&
                publicCallsResolved(document,action);
            if(!same && !localizePublicCalls(snapshot,action,error))return false;
        }
        action.id = newId();
        action.hotkey.clear();
        action.additionalHotkeys.clear();
        next.actions.append(action);
    }
    findPage(next, pageId)->actionIds[slot] = action.id;
    const auto json = serialize(next);
    Document checked;
    if (!deserialize(json, checked, error)) return false;
    if (QJsonDocument(json).toJson(QJsonDocument::Indented).size() > MaximumBytes) {
        error = QStringLiteral("粘贴后配置超过 8 MB。");
        return false;
    }
    document = std::move(next);
    if (moving) {
        envelope["cut"] = false;
        for (const auto& key : {"scope", "session", "page", "slot"}) envelope.remove(key);
        publish(envelope);
    }
    return true;
}
}
