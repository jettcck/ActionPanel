#include "iconeditor.h"
#include "actionicon.h"
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStandardPaths>

namespace ap {
IconEditor::IconEditor(const QString& prefix,QWidget* parent):QWidget(parent)
{
    setObjectName(prefix+"IconEditor");auto* layout=new QGridLayout(this);layout->setContentsMargins(0,0,0,0);
    preview_=new QLabel;preview_->setObjectName(prefix+"IconPreview");preview_->setFixedSize(40,40);preview_->setAlignment(Qt::AlignCenter);layout->addWidget(preview_,0,0,2,1);
    symbol_=new QLineEdit;symbol_->setObjectName(prefix+"Icon");symbol_->setMaxLength(16);symbol_->setPlaceholderText(QStringLiteral("符号"));symbol_->setAccessibleName(QStringLiteral("图标符号"));layout->addWidget(symbol_,0,1);
    file_=new QLineEdit;file_->setObjectName(prefix+"IconFile");file_->setMaxLength(32767);file_->setPlaceholderText(QStringLiteral("本地图片或程序图标路径"));file_->setAccessibleName(QStringLiteral("图标文件"));layout->addWidget(file_,1,1,1,3);
    auto* choose=new QPushButton(QStringLiteral("选择…"));choose->setObjectName(prefix+"ChooseIcon");layout->addWidget(choose,0,2);
    auto* clear=new QPushButton(QStringLiteral("清除"));clear->setObjectName(prefix+"ClearIcon");layout->addWidget(clear,0,3);
    program_=new QPushButton(QStringLiteral("使用程序图标"));program_->setObjectName(prefix+"ProgramIcon");layout->addWidget(program_,2,1,1,3);
    const auto edit=[this]{if(loading_)return;updatePreview();emit changed();};
    connect(symbol_,&QLineEdit::textChanged,this,edit);connect(file_,&QLineEdit::textChanged,this,edit);
    connect(choose,&QPushButton::clicked,this,[this]{const auto path=QFileDialog::getOpenFileName(this,QStringLiteral("选择动作图标"),file_->text(),QStringLiteral("图片与图标 (*.png *.jpg *.jpeg *.bmp *.gif *.ico *.svg *.exe *.dll *.icl);;全部文件 (*)"));if(!path.isEmpty())file_->setText(path);});
    connect(clear,&QPushButton::clicked,file_,&QLineEdit::clear);
    connect(program_,&QPushButton::clicked,this,[this]{auto path=programFile_;if(!QFileInfo(path).isFile())path=QStandardPaths::findExecutable(path);if(!path.isEmpty())file_->setText(QFileInfo(path).absoluteFilePath());});
    setProgramFile({});updatePreview();
}
void IconEditor::setIcon(const QString& symbol,const QString& file){loading_=true;symbol_->setText(symbol);file_->setText(file);loading_=false;updatePreview();}
QString IconEditor::symbol()const{return symbol_->text();}
QString IconEditor::file()const{return file_->text().trimmed();}
void IconEditor::setProgramFile(const QString& file){programFile_=file;program_->setEnabled(!file.isEmpty());}
void IconEditor::updatePreview()
{
    QString error;const auto image=loadActionIcon(file(),&error);preview_->clear();
    if(image.isNull())preview_->setText(symbol());else preview_->setPixmap(QPixmap::fromImage(image).scaled(36,36,Qt::KeepAspectRatio,Qt::SmoothTransformation));
    file_->setToolTip(error);preview_->setToolTip(error);
}
}
