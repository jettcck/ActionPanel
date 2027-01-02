#include "browseroptions.h"
#include "urlbrowser.h"
#include <QComboBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QSignalBlocker>
#include <QResizeEvent>
#include <QTimer>

namespace ap {
namespace {
class BrowserPathEdit final : public QPlainTextEdit {
public:
    BrowserPathEdit()
    {
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        document()->setDocumentMargin(2);
        setWordWrapMode(QTextOption::WrapAnywhere);
        setFixedHeight(53);
        connect(this,&QPlainTextEdit::textChanged,this,[this]{scheduleResize();});
    }
protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QPlainTextEdit::resizeEvent(event);
        scheduleResize();
    }
private:
    void scheduleResize()
    {
        if(pending_)return;
        pending_=true;
        QTimer::singleShot(0,this,[this]{
            pending_=false;
            const int width=qMax(1,viewport()->width()-6);
            const auto bounds=fontMetrics().boundingRect(QRect(0,0,width,5000),Qt::TextWrapAnywhere,toPlainText());
            const int line=qMax(16,fontMetrics().lineSpacing());
            const int height=qBound(2*line,qMax(33,bounds.height()),4*line)+22;
            if(minimumHeight()!=height)setFixedHeight(height);
        });
    }
    bool pending_=false;
};
}
BrowserOptions::BrowserOptions(QFormLayout* form,QComboBox* combo)
    :QObject(form),form_(form),choice_(combo?combo:new QComboBox)
{
    choice_->setObjectName("urlBrowser");
    choice_->setAccessibleName(QStringLiteral("浏览器"));
    choice_->setMaximumWidth(240);
    for(const auto& item:browserChoices())choice_->addItem(item.label,item.key);
    form_->addRow(QStringLiteral("浏览器"),choice_);
    path_=new BrowserPathEdit;
    path_->setObjectName("urlBrowserPath");
    path_->setAccessibleName(QStringLiteral("自定义浏览器"));
    path_->setTabChangesFocus(true);
    path_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));

    path_->setPlaceholderText(QStringLiteral("浏览器程序的完整路径 (.exe)"));
    form_->addRow(QStringLiteral("自定义浏览器"),path_);
    hint_=new QLabel(QStringLiteral("使用自定义浏览器时，指定该浏览器的完整路径。"));
    hint_->setWordWrap(true);
    hint_->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
    form_->addRow(new QLabel,hint_);
    connect(choice_,&QComboBox::currentIndexChanged,this,[this]{refresh();emit changed();});
    connect(path_,&QPlainTextEdit::textChanged,this,&BrowserOptions::changed);
    refresh();
}

void BrowserOptions::load(const Step& step,bool visible)
{
    const QSignalBlocker updating(this);
    visible_=visible && step.type==StepType::OpenUrl;
    const auto mode=visible_?step.parameters.value("browser"):QString();
    choice_->setCurrentIndex(choice_->findData(mode));
    choice_->setPlaceholderText(mode.isEmpty()?QString():QStringLiteral("请选择支持的浏览器"));
    path_->setPlainText(visible_?step.parameters.value("browserPath"):QString());
    refresh();
}

void BrowserOptions::save(Step& step) const
{
    if(step.type!=StepType::OpenUrl || choice_->currentIndex()<0)return;
    const auto mode=choice_->currentData().toString();
    if(mode.isEmpty())step.parameters.remove("browser");
    else step.parameters["browser"]=mode;
    if(mode=="custom")step.parameters["browserPath"]=path_->toPlainText().trimmed();
    else step.parameters.remove("browserPath");
}

void BrowserOptions::refresh()
{
    const bool custom=visible_ && choice_->currentData()=="custom";
    form_->setRowVisible(choice_,visible_);
    form_->setRowVisible(path_,custom);
    form_->setRowVisible(hint_,custom);
}

void BrowserOptions::setEnabled(bool enabled)
{
    choice_->setEnabled(enabled);
    path_->setEnabled(enabled);
}

void BrowserOptions::focusError()
{
    if(choice_->currentData()=="custom")path_->setFocus();
    else choice_->setFocus();
}
} // namespace ap
