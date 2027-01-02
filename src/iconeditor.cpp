#include "iconeditor.h"
#include "actionicon.h"
#include "actioncaption.h"
#include "vectoricon.h"
#include "model.h"
#include <QApplication>
#include <QClipboard>
#include <QMenu>
#include <QShortcut>
#include <QColorDialog>
#include "iconpicker.h"
#include "iconcrop.h"
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace ap {
IconEditor::IconEditor(const QString& prefix,QWidget* parent):QWidget(parent)
{
    setObjectName(prefix+"IconEditor");
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);layout->setSpacing(4);
    auto* tile=new QWidget;
    tile->setObjectName(prefix+"IconTile");
    tile->setFixedSize(88,88);
    tile->setStyleSheet("QWidget#"+tile->objectName()+"{background:#e9f5f8;border:1px solid #757575;border-radius:0;}"
                        "QWidget#"+tile->objectName()+":focus{border-color:#2588d9;}");
    auto* card=new QVBoxLayout(tile);
    card->setSpacing(0);card->setContentsMargins(2,4,2,4);
    preview_=new QLabel;
    preview_->setObjectName(prefix+"IconPreview");preview_->setFixedSize(48,48);
    preview_->setTextFormat(Qt::PlainText);preview_->setAlignment(Qt::AlignCenter);
    card->addWidget(preview_,0,Qt::AlignCenter);
    caption_=new QLabel;
    caption_->setObjectName(prefix+"IconCaption");caption_->setAlignment(Qt::AlignCenter);
    caption_->setStyleSheet("color:#5f605f;background:transparent;padding:0;");
    caption_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
    caption_->setTextFormat(Qt::PlainText);
    card->addWidget(caption_);
    tile->setContextMenuPolicy(Qt::CustomContextMenu);
    tile->setFocusPolicy(Qt::StrongFocus);
    tile->setAccessibleName(QStringLiteral("动作图标预览"));
    const auto paste=[this]{
        if(!isEnabled())return;
        const auto revision=revision_;
        QString error;
        const auto data=pastedActionIcon(QApplication::clipboard()->mimeData(),error);
        if(revision_!=revision || !isEnabled())return;
        if(data.isEmpty() || (validatePaste_ && !validatePaste_(data,error))){
            emit iconError(error);
            return;
        }
        apply(symbol(),data);
    };
    connect(tile,&QWidget::customContextMenuRequested,this,[this,tile,paste](const QPoint& point){
        QMenu menu(tile);
        menu.setObjectName("iconPreviewMenu");
        auto* insert=menu.addAction(QStringLiteral("粘贴图标"));
        connect(insert,&QAction::triggered,this,[this,insert,paste,revision=revision_]{
            if(insert->isEnabled() && revision_==revision)paste();
        });
        insert->setObjectName("pasteActionIcon");
        insert->setEnabled(isEnabled() && canPasteActionIcon(QApplication::clipboard()->mimeData()));
        connect(QApplication::clipboard(),&QClipboard::dataChanged,insert,[insert]{insert->setEnabled(false);});
        auto* crop=menu.addAction(QStringLiteral("裁剪图标…"));
        crop->setObjectName("cropActionIcon");
        crop->setEnabled(isEnabled() && croppableIcon(file()) && !loadActionIcon(file()).isNull());
        connect(crop,&QAction::triggered,this,[this,crop,revision=revision_]{
            if(!crop->isEnabled() || !isEnabled() || revision_!=revision)return;
            const auto path=file();
            const auto source=cropIconSource(path);
            if(source.isNull()){emit iconError(QStringLiteral("请选择可读取的位图文件或粘贴图片。"));return;}
            QString result,error;
            if(!cropActionIcon(this,source,result) || revision_!=revision || !isEnabled())return;
            if(!embeddedActionIcon(path) && cropIconSource(path)!=source){
                emit iconError(QStringLiteral("原图已变化，请重新裁剪。"));return;
            }
            if(validatePaste_ && !validatePaste_(result,error)){emit iconError(error);return;}
            apply(symbol(),result);
        });
        menu.exec(tile->mapToGlobal(point));
    });
    auto* shortcut=new QShortcut(QKeySequence::Paste,tile);
    shortcut->setContext(Qt::WidgetShortcut);
    connect(shortcut,&QShortcut::activated,this,paste);
    auto* visual=new QHBoxLayout;
    visual->setContentsMargins(0,0,0,0);visual->setSpacing(7);
    visual->addWidget(tile,0,Qt::AlignCenter);
    layout->addLayout(visual);

    auto* tools=new QHBoxLayout;
    tools->setContentsMargins(0,0,0,0);tools->setSpacing(1);
    const auto button=[&](const QString& key,const QString& description,const QString& glyph,const QString& color="#666666"){
        auto* item=new QPushButton;
        item->setObjectName(prefix+key);item->setToolTip(description);item->setAccessibleName(description);
        item->setFixedSize(27,27);item->setIconSize(QSize(20,20));
        item->setAutoDefault(false);
        item->setStyleSheet(QStringLiteral(
            "QPushButton{padding:0;border:0;border-radius:0;background:transparent;}"
            "QPushButton:hover,QPushButton:focus,QPushButton:checked{background:#eef3f7;}"
            "QPushButton:pressed{background:#dceafa;}"));
        item->setIcon(actionIcon({},"fa:Light_"+glyph+":"+color));
        tools->addWidget(item);return item;
    };
    auto* choose=button("ChooseIcon",QStringLiteral("选择图标"),"Image");
    auto* library=button("VectorIcon",QStringLiteral("从内置图标库选择"),"Flag");
    color_=button("IconColor",QStringLiteral("自定义矢量图标颜色"),"Pipette");
    follow_=button("FollowIconColor",QStringLiteral("使用外观设定颜色"),"Shirt","#0096ad");
    follow_->setCheckable(true);
    clear_=button("ClearIcon",QStringLiteral("清除图标"),"X","#ed2020");
    program_=button("ProgramIcon",QStringLiteral("使用程序图标"),"AppWindow");
    auto* more=button("IconDetails",QStringLiteral("编辑符号或图标路径"),"Ellipsis");more->setCheckable(true);
    layout->addLayout(tools);layout->setAlignment(tools,Qt::AlignHCenter);
    auto* fields=new QWidget;
    auto* details=new QVBoxLayout(fields);details->setContentsMargins(0,0,0,0);details->setSpacing(3);
    symbol_=new QLineEdit;symbol_->setObjectName(prefix+"Icon");symbol_->setMaxLength(128);
    symbol_->setPlaceholderText(QStringLiteral("符号或 fa:风格_名称"));symbol_->setAccessibleName(QStringLiteral("图标符号"));
    file_=new QLineEdit;file_->setObjectName(prefix+"IconFile");file_->setMaxLength(32767);
    file_->setPlaceholderText(QStringLiteral("本地图片或程序图标路径"));file_->setAccessibleName(QStringLiteral("图标文件"));
    details->addWidget(symbol_);details->addWidget(file_);
    visual->addWidget(fields,1);fields->hide();
    setMinimumHeight(117);
    connect(more,&QPushButton::toggled,fields,&QWidget::setVisible);
    const auto edit=[this]{if(loading_)return;++revision_;updatePreview();emit changed();};
    connect(symbol_,&QLineEdit::textChanged,this,edit);
    connect(file_,&QLineEdit::textChanged,this,[this,edit](const QString& path){
        if(!loading_ && !path.trimmed().isEmpty() && !embedded_.isEmpty()){
            embedded_.clear();file_->setPlaceholderText(QStringLiteral("本地图片或程序图标路径"));
        }
        edit();
    });
    connect(choose,&QPushButton::clicked,this,[this]{
        const auto revision=revision_;
        const auto snapshot=readDocument_?readDocument_():Document{};
        PickedIcon selected{symbol(),file()};
        if(!chooseActionIcon(this,snapshot,selected))return;
        if(!isEnabled() || revision!=revision_ || (readDocument_ && snapshot!=readDocument_()))return;
        QString error;
        if(validatePaste_ && !validatePaste_(selected.path,error)){emit iconError(error);return;}
        apply(selected.symbol,selected.path);
    });
    connect(library,&QPushButton::clicked,this,[this]{
        const auto revision=revision_;
        VectorChoice choice;
        if(isVectorIcon(symbol()))choice={symbol().section(':',1,1),symbol().section(':',2,2)};
        if(chooseVectorIcon(this,choice,QColor(defaultColor_)) && revision==revision_ && isEnabled())
            apply(choice.spec(),{});
    });
    connect(color_,&QPushButton::clicked,this,[this]{
        const auto revision=revision_;
        const auto original=symbol().count(':')==1?defaultColor_:symbol().section(':',2,2);
        const auto selected=QColorDialog::getColor(QColor(original),this,QStringLiteral("自定义矢量图标颜色"),
                                                   QColorDialog::DontUseNativeDialog);
        if(selected.isValid() && revision==revision_ && isEnabled())apply(symbol().section(':',0,1)+":"+selected.name(),{});
    });
    connect(follow_,&QPushButton::clicked,this,[this]{apply(symbol().section(':',0,1),{});updatePreview();});
    connect(clear_,&QPushButton::clicked,this,[this]{apply(file().isEmpty()?QString():symbol(),{});});
    connect(program_,&QPushButton::clicked,this,[this]{
        if(!isEnabled() || programFile_.isEmpty())return;
        const auto before=revision_;
        QString path,error;
        if(sourceProgram_){
            auto file=programFile_;
            if(!QFileInfo(file).isFile())file=QStandardPaths::findExecutable(file);
            if(!file.isEmpty())path=QFileInfo(file).absoluteFilePath();
            else error=QStringLiteral("未找到程序，已保留原图标。");
        }else path=fileActionIcon(programFile_,sourceFolder_,error);
        if(revision_!=before || !isEnabled())return;
        if(path.isEmpty() || (validatePaste_ && !validatePaste_(path,error))){
            emit iconError(error);return;
        }
        apply(symbol(),path);
    });
    setIconSource(nullptr);updatePreview();
}

void IconEditor::setIcon(const QString& symbol,const QString& file)
{
    ++revision_;
    loading_=true;
    embedded_=embeddedActionIcon(file)?file:QString();
    symbol_->setText(symbol);
    file_->setText(embedded_.isEmpty()?file:QString());
    file_->setPlaceholderText(embedded_.isEmpty()?QStringLiteral("本地图片或程序图标路径"):QStringLiteral("已嵌入图标，输入路径可替换"));
    loading_=false;updatePreview();
}
void IconEditor::apply(const QString& value,const QString& path)
{
    if(symbol()==value && file()==path)return;
    setIcon(value,path);
    emit changed();
}
void IconEditor::setTitle(const QString& title)
{
    title_=title;
    updateCaption();
}
void IconEditor::updateCaption()
{
    const bool onlyText=preview_->isHidden();
    const bool multiline=actionCaption(title_).contains('\n');
    const int previewHeight=multiline?36:48;
    preview_->setFixedHeight(previewHeight);
    const auto room=QSize(80,onlyText?74:76-previewHeight);
    auto font=caption_->font();
    font.setPixelSize(onlyText?15:13);
    const auto layout=fitCaption(title_,room,font,onlyText || multiline);
    caption_->setFont(layout.font);
    caption_->setText(layout.text);
    caption_->setToolTip(actionCaption(title_).toHtmlEscaped());
    caption_->setAccessibleName(actionCaption(title_));
}
void IconEditor::setAppearance(const QString& color,const QString& title)
{
    defaultColor_=QColor::isValidColorName(color)?color:QStringLiteral("#696969");
    setTitle(title);updatePreview();
}
QString IconEditor::symbol() const{return symbol_->text();}
QString IconEditor::file() const
{
    const auto path=file_->text().trimmed();
    return path.isEmpty()?embedded_:path;
}
void IconEditor::setIconSource(const Action* action,const Step* selected)
{
    const auto eligible=[](const Step& step){
        return step.type==StepType::OpenProgram || step.type==StepType::OpenFile || step.type==StepType::OpenFolder;
    };
    const Step* source=selected && eligible(*selected)?selected:nullptr;
    if(action && !source){
        for(const auto& step:action->steps){
            if(!eligible(step) || step.value.trimmed().isEmpty())continue;
            if(!source || step.type==StepType::OpenProgram)source=&step;
            if(step.type==StepType::OpenProgram)break;
        }
    }
    programFile_=source?source->value.trimmed():QString();
    sourceFolder_=source && source->type==StepType::OpenFolder;
    sourceProgram_=source && source->type==StepType::OpenProgram;
    const auto label=sourceFolder_?QStringLiteral("使用文件夹图标"):
        (sourceProgram_ || !source?QStringLiteral("使用程序图标"):QStringLiteral("使用文件图标"));
    program_->setAccessibleName(label);program_->setToolTip(label);
    program_->setEnabled(!programFile_.isEmpty());
}
void IconEditor::updatePreview()
{
    QString error;
    const auto image=actionImage(file(),symbol(),defaultColor_,&error);
    preview_->clear();
    preview_->setVisible(!image.isNull() || !symbol().isEmpty());
    updateCaption();
    if(image.isNull()){
        preview_->setStyleSheet("font-family:'Segoe UI Symbol';font-size:32px;color:"+QColor(defaultColor_).name()+";");
        preview_->setText(symbol().left(16));
    }else{
        const int size=qRound(qMin(40,preview_->height()-2)*devicePixelRatioF());
        auto pixmap=QPixmap::fromImage(image).scaled(size,size,Qt::KeepAspectRatio,Qt::SmoothTransformation);
        pixmap.setDevicePixelRatio(devicePixelRatioF());preview_->setPixmap(pixmap);
    }
    const bool vector=file().isEmpty() && isVectorIcon(symbol());
    color_->setEnabled(vector);follow_->setEnabled(vector);follow_->setChecked(vector && symbol().count(':')==1);
    clear_->setEnabled(!file().isEmpty() || !symbol().isEmpty());
    file_->setToolTip(error);
    preview_->setToolTip(error.isEmpty()?QStringLiteral("右键可粘贴图标"):error);
}
} // namespace ap
