#pragma once
#include "model.h"
#include <QVector>

class QComboBox;
class QIcon;
class QMenu;
class QPlainTextEdit;
class QWidget;

namespace ap {
enum class ConditionOperand { None, Text, Number, Count, Range, Date, Boolean };
struct ConditionRule {
    QString key;
    QString label;
    ConditionOperand operand = ConditionOperand::None;
};
QVector<ConditionRule> conditionRules(VariableType type);
bool acceptsConditionOperand(ConditionOperand kind, VariableType type);

// Produces the expression body, without the editor's $= prefix.
QString buildCondition(const Variable& variable, const QString& rule, const QString& literal,
                       const Variable* other, const QString& upper, QString& error);

QIcon formulaVariableIcon(VariableType type);
void appendFormulaVariable(QMenu* menu, QPlainTextEdit* editor, const Variable& variable, bool text);
enum class FormulaLayout { InlineCondition, StackedCondition, StackedNumber, StackedList, StackedText, InlineText, CallText };
QWidget* formulaInput(QPlainTextEdit* editor, QComboBox* source,
                      QVector<Variable> variables, bool mainProgram,
                      FormulaLayout mode=FormulaLayout::InlineCondition);
} // namespace ap
