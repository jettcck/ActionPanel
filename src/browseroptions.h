#pragma once
#include "model.h"
#include <QObject>

class QComboBox;
class QFormLayout;
class QLabel;
class QPlainTextEdit;

namespace ap {
class BrowserOptions final : public QObject {
    Q_OBJECT
public:
    explicit BrowserOptions(QFormLayout* form,QComboBox* combo=nullptr);
    void load(const Step& step,bool visible=true);
    void save(Step& step) const;
    void setEnabled(bool enabled);
    void focusError();
signals:
    void changed();
private:
    void refresh();
    QFormLayout* form_;
    QComboBox* choice_;
    QPlainTextEdit* path_;
    QLabel* hint_;
    bool visible_=false;
};
} // namespace ap
