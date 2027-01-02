#pragma once
#include "model.h"
#include <QDialog>
#include <functional>
#include <optional>

class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QScrollArea;

namespace ap {
class IconEditor;
class LaunchOptions;
class WindowStyleOptions;
class BrowserOptions;
class SendTextOptions;
class WebsiteIcon;

class BasicActionDialog final : public QDialog {
    Q_OBJECT
public:
    BasicActionDialog(const Document& document,std::optional<StepType> type,QWidget* owner=nullptr);
    BasicActionDialog(const Document& document,const Action& action,QWidget* owner=nullptr);
    static bool supports(const Action& action);
    QString actionId() const {return draft_.id;}
    static bool supports(StepType type);
    std::function<bool(const Action&,QString&)> saveAction;
    void setBusy(bool busy);
    void accept() override;
protected:
    void hideEvent(QHideEvent* event) override;
private:
    Step value() const;
    Step readFields() const;
    bool fitsIcon(const QString& path,QString& message) const;
    void selectType();
    void edited();
    void showError(const QString& text);
    void refreshIcon();
    void fetchWebsite();
    void cancelWebsite();
    void expandField();
    void choosePath(bool installed);
    void applyPath(const QString& path,StepType type,bool fromPicker);
    Document snapshot_;
    Action draft_;
    QString originalSymbol_,originalFile_;
    Step loadedStep_,loadedFields_;
    QMap<StepType,Step> steps_;
    std::optional<StepType> current_;
    bool loading_=false,busy_=false;
    quint64 revision_=0;
    QScrollArea* area_;
    QWidget* body_;
    QFormLayout* form_;
    QComboBox *type_,*language_,*page_;
    QLineEdit *target_,*arguments_,*directory_,*title_,*description_;
    QPlainTextEdit *fallback_,*path_;
    QLabel* fallbackHint_;
    QPlainTextEdit* content_;
    QWidget *targetRow_,*argumentRow_;
    QLabel *targetLabel_,*contentLabel_,*error_;
    QPushButton *browse_,*getIcon_,*save_,*expandUrl_;
    LaunchOptions* options_;
    WindowStyleOptions* style_;
    QLabel* directoryHint_;
    BrowserOptions* browser_;
    SendTextOptions* sendText_;
    IconEditor* icon_;
    WebsiteIcon* site_=nullptr;
};
} // namespace ap
