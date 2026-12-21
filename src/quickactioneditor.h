#pragma once

#include "model.h"
#include <QWidget>
class QComboBox;
class QLineEdit;
class QPlainTextEdit;
class QFormLayout;

namespace ap {
class QuickActionEditor : public QWidget {
    Q_OBJECT
public:
    explicit QuickActionEditor(const Document& document, QWidget* parent=nullptr);
    void setDocument(const Document& document);
    QuickAction action() const;
    void setAction(const QuickAction& action);
private:
    void refresh();
    QComboBox* type_;
    QComboBox* action_;
    QComboBox* operation_;
    QLineEdit* parameters_;
    QPlainTextEdit* content_;
    QFormLayout* form_;
};
}
