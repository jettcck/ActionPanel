#pragma once
#include <QWidget>
class QLineEdit;
class QLabel;
class QPushButton;
namespace ap {
class IconEditor : public QWidget {
    Q_OBJECT
public:
    explicit IconEditor(const QString& prefix,QWidget* parent=nullptr);
    void setIcon(const QString& symbol,const QString& file);
    QString symbol() const;
    QString file() const;
    void setProgramFile(const QString& file);
signals:
    void changed();
private:
    void updatePreview();
    QLineEdit *symbol_,*file_;
    QLabel* preview_;
    QPushButton* program_;
    QString programFile_;
    bool loading_=false;
};
}
