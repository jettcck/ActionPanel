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
    void setAppearance(const QString& color,const QString& title);
    void setTitle(const QString& title);
    QString symbol() const;
    QString file() const;
    void setProgramFile(const QString& file);
signals:
    void changed();
private:
    void updatePreview();
    void apply(const QString& symbol,const QString& file);
    QLineEdit *symbol_,*file_;
    QLabel *preview_,*caption_;
    QPushButton *program_,*color_,*follow_,*clear_;
    QString programFile_;
    QString defaultColor_=QStringLiteral("#696969");
    quint64 revision_=0;
    bool loading_=false;
};
}
