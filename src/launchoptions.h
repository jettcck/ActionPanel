#pragma once
#include "model.h"
#include <QWidget>

class QCheckBox;
class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;

namespace ap {
class WindowStyleOptions final : public QObject {
    Q_OBJECT
public:
    explicit WindowStyleOptions(QFormLayout* form,QComboBox* combo=nullptr);
    void load(const Step& step,bool show=true);
    void save(Step& step) const;
    void setEnabled(bool enabled);
signals:
    void changed();
private:
    QFormLayout* form_;
    QComboBox* style_;
    QLabel* hint_;
};

QPlainTextEdit* fallbackEditor(const QString& name,const QString& text={});

class LaunchOptions : public QWidget {
    Q_OBJECT
public:
    explicit LaunchOptions(QWidget* parent = nullptr);
    void placeShortcut(QFormLayout* form);
    void showShortcut(bool visible);
    void load(const Step& step);
    void save(Step& step) const;
signals:
    void changed();
private:
    void refresh();
    QCheckBox* activate_;
    QCheckBox* administrator_;
    QLineEdit* shortcut_;
    QFormLayout* externalForm_=nullptr;
    QLabel* shortcutHint_=nullptr;
    bool externalVisible_=false;
    QLabel* error_;
};
}
