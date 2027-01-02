#pragma once
#include "model.h"
#include <QMainWindow>
class QCloseEvent;
class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

namespace ap {
class IconEditor;
class WebsiteIcon;
class LaunchOptions;
class WindowStyleOptions;
class BrowserOptions;
class SendTextOptions;
class EditorWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit EditorWindow(QWidget* parent = nullptr);
    void setDocument(const Document& document);
    const Document& document() const { return document_; }
    void setStatus(const QString& message);
    void setBusy(bool busy);
    void setHotkeyText(const QString& hotkey);
    void editAction(const QString& id);
signals:
    void documentEdited(const ap::Document& document);
    void hotkeyRequested(const QString& hotkey);
    void runRequested(const QString& id);
    void workflowRequested(const QString& id);
    void showPaletteRequested();
    void guideRequested();
    void cancelRequested();
    void configFolderRequested();
protected:
    void closeEvent(QCloseEvent* event) override;
    void hideEvent(QHideEvent* event) override;
private:
    Action* currentAction();
    Step* currentStep();
    void refreshActions(const QString& selectedId = {});
    void selectAction();
    void refreshSteps(int row = 0);
    void selectStep();
    void updateStepFields();
    void chooseInstalledApplication();
    void browsePath();
    void fetchWebsiteIcon();
    void cancelWebsiteIcon();
    void updateWebsiteButton();
    void applyApplication(const Action& initial, int row, const QString& path, StepType type, bool fromBrowser=false);
    void commit();
    void addAction();
    void deleteAction();
    void moveAction(int delta);
    void addStep();
    void deleteStep();
    void moveStep(int delta);
    Document document_;
    bool loading_ = false;
    QListWidget* actions_;
    QListWidget* steps_;
    QFrame* editorSurface_;
    QLineEdit* title_;
    QLineEdit* description_;
    QCheckBox* realtimeSearch_;
    IconEditor* icon_;
    QLineEdit* hotkey_;
    QLineEdit* actionHotkey_;
    QComboBox* type_;
    QComboBox* scriptLanguage_;
    QComboBox* pageTarget_;
    QPlainTextEdit* value_;
    QLineEdit* arguments_;
    QLineEdit* directory_;
    QPlainTextEdit* fallbackPath_;
    QWidget* fallbackRow_;
    LaunchOptions* launchOptions_;
    WindowStyleOptions* windowStyle_;
    BrowserOptions* browser_;
    SendTextOptions* sendText_;
    QLabel* parameterHint_;
    QLabel* count_;
    QLabel* valueLabel_;
    QPushButton* run_;
    QPushButton* cancel_;
    QPushButton* browse_;
    QPushButton* websiteButton_;
    WebsiteIcon* website_=nullptr;
    QWidget* argumentsRow_;
    QWidget* directoryRow_;
};
} // namespace ap
