#pragma once
#include <QWidget>
#include <functional>
class QLineEdit;
class QLabel;
class QPushButton;
namespace ap {
struct Action;
struct Step;
struct Document;
class IconEditor : public QWidget {
    Q_OBJECT
public:
    explicit IconEditor(const QString& prefix,QWidget* parent=nullptr);
    void setIcon(const QString& symbol,const QString& file);
    void setAppearance(const QString& color,const QString& title);
    void setTitle(const QString& title);
    QString symbol() const;
    QString file() const;
    void setIconSource(const Action* action,const Step* selected=nullptr);
    using DocumentReader=std::function<const Document&()>;
    void setDocumentReader(DocumentReader read){readDocument_=std::move(read);}
    using PasteCheck=std::function<bool(const QString&,QString&)>;
    void setPasteCheck(PasteCheck check){validatePaste_=std::move(check);}
signals:
    void changed();
    void iconError(const QString& message);
private:
    void updatePreview();
    void updateCaption();
    void apply(const QString& symbol,const QString& file);
    QLineEdit *symbol_,*file_;
    QLabel *preview_,*caption_;
    QPushButton *program_,*color_,*follow_,*clear_;
    DocumentReader readDocument_;
    PasteCheck validatePaste_;
    QString title_;
    QString embedded_;
    QString programFile_;
    bool sourceFolder_=false;
    bool sourceProgram_=false;
    QString defaultColor_=QStringLiteral("#696969");
    quint64 revision_=0;
    bool loading_=false;
};
}
