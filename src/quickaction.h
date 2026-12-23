#pragma once

#include <QDateTime>
#include <QJsonValue>
#include <QSet>
#include <QString>
#include <QVector>

namespace ap {
struct Document;

enum class QuickActionType {
    None, Keystroke, SendKeys, InputText, InputScript, PasteText, PasteHtml,
    RunOrOpen, Operation, Action, ShowPanel, InheritGlobal, InputRecord
};

struct QuickAction {
    QuickActionType type = QuickActionType::None;
    QString content;
    QString parameters;
    bool operator==(const QuickAction&) const = default;
};

const QVector<QuickActionType>& quickActionTypes();
QString quickActionTypeKey(QuickActionType type);
QString inputRecordHint();
QString quickActionTypeLabel(QuickActionType type);
QVector<QPair<QString, QString>> quickOperations();
bool quickOperationSupportsParameters(const QString& operation);
QString quickActionLabel(const QuickAction& action, const Document& document);
QString validateQuickAction(const QuickAction& action, const QSet<QString>& actionIds);
QJsonObject serializeQuickAction(const QuickAction& action);
bool deserializeQuickAction(const QJsonValue& value, const QSet<QString>& actionIds,
                            QuickAction& action, QString& error);
bool readQuickText(const QString& source, QString& result, QString& error);
bool expandQuickText(const QString& source, const QString& clipboard, const QString& selection,
                     const QDateTime& now, QString& result, QString& error);
}
Q_DECLARE_METATYPE(ap::QuickAction)
