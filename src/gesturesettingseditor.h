#pragma once

#include "model.h"
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QSpinBox;
class QTableWidget;

namespace ap {
class GestureSettingsEditor : public QWidget {
    Q_OBJECT
public:
    explicit GestureSettingsEditor(QWidget* parent = nullptr);
    void setSettings(const GestureSettings& settings);
    GestureSettings settings() const;
signals:
    void manageRequested();
private:
    QComboBox* button_;
    QLineEdit* repeat_;
    QMap<QString, QCheckBox*> flags_;
    QMap<QString, QSpinBox*> numbers_;
    QMap<QString, QLineEdit*> colors_;
    QTableWidget* advanced_ = nullptr;
};
}
