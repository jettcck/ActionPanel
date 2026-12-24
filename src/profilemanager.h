#pragma once
#include "model.h"
#include <QDialog>
class QCheckBox;
class QGridLayout;
class QLineEdit;
class QListWidget;
class QPushButton;
class QRubberBand;
namespace ap {
class ProfileManager : public QDialog {
    Q_OBJECT
public:
    explicit ProfileManager(QWidget* parent = nullptr);
    void setDocument(const Document& document);
    const Document& document() const { return document_; }
    void selectProfile(const QString& id);
    bool addProcessName(const QString& processName);
    bool attachGenericPage(const QString& pageId);
    void setClipboardScope(const QString& scope) { clipboardScope_=scope; }
signals:
    void documentEdited(const ap::Document& document);
    void editActionRequested(const QString& id);
    void manageCircleRequested(const QString& profileId);
protected:
    bool eventFilter(QObject* watched,QEvent* event) override;
private:
    void slotMenu(const QString& pageId,int slot,const QPoint& position);
    void clipboardAction(const QString& pageId,int slot,int operation);
    QString profileId() const;
    QString pageId() const;
    void refreshProfiles(const QString& selected = {});
    void refreshPages(const QString& selected = {});
    void refreshSlots();
    void updateGenericPageAction();
    void addProfile();
    void deleteProfile();
    void addPage(int mode);
    void copyPage();
    void unlinkPage(const QString& sceneId,const QString& id);
    void confirmPageDeletion(const QString& sceneId,const QString& id);
    void movePage(int delta);
    bool canMovePageToProfile(const QString& sourceProfileId,const QString& pageId,const QString& targetProfileId) const;
    bool movePageToProfile(const QString& sourceProfileId,const QString& pageId,const QString& targetProfileId);
    void commit();
    Document document_;
    QListWidget* profiles_;
    QListWidget* pages_=nullptr;
    QRubberBand* sceneDropHighlight_;
    QLineEdit* profileTitle_;
    QLineEdit* processes_;
    QPushButton* pickProcess_;
    QPushButton* attachGenericPage_;
    QPushButton* removePage_;
    QPushButton* movePageButton_;
    QPushButton* currentPageHost_;
    QLineEdit* urlPattern_;
    QLineEdit* pageTitle_;
    QLineEdit* pageHost_;
    QCheckBox* returnToFirst_;
    QGridLayout* cells_;
    bool loading_ = false;
    QString clipboardScope_ = newId();
    QString pageDragRevision_ = newId();
};
} // namespace ap
