#pragma once
#include "model.h"
#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;

namespace ap {
class LaunchOptions : public QWidget {
    Q_OBJECT
public:
    explicit LaunchOptions(QWidget* parent = nullptr);
    void load(const Step& step);
    void save(Step& step) const;
signals:
    void changed();
private:
    void refresh();
    QCheckBox* activate_;
    QLineEdit* shortcut_;
    QLabel* error_;
};
}
