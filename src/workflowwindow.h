#pragma once
#include "model.h"
#include <QMainWindow>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <functional>
#include <optional>
class QCloseEvent;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QListWidget;
class QPushButton;
class QTableWidget;
class QTabWidget;
class QTreeWidget;
class QTreeWidgetItem;
namespace ap {
class IconEditor;
class ModuleToolbox;
class WorkflowWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit WorkflowWindow(QWidget* parent = nullptr);
    void setDocument(const Document& document, const QString& actionId = {});
    const Document& document() const { return document_; }
    void setDefinitionDirectories(const QString& history,const QString& backups);
    void finishDefinitionSession();
    void setModulePreferencesPath(const QString& path);
    void setSaveHandler(std::function<bool(const Document&,QString&)> handler);
    void setBusy(bool busy);
    void setDebugState(const QString& location, const QVariantMap& values, const QString& scope = {}, const QStringList& callStack = {});
    void setRuntimeValues(const QVariantMap& values, const QString& scope = {});
    void setDebugLogPath(const QString& path);
    bool revealDebugStep(const Document& document,const QString& id,const QString& scope,
                         const QString& location,QString& error);
    void setAutoDebugAction(const QString& id) { autoDebugActionId_=id; }
    const QSet<QString>& breakpoints() const { return breakpoints_; }
signals:
    void definitionBackupFailed(const QString& error);
    void floatActionRequested(const QString& actionId,const QPoint& point);
    void documentEdited(const ap::Document& document);
    void runRequested(const QString& id, bool debug);
    void autoDebugRequested(const QString& id);
    void preparedRunRequested(const QString& id, bool debug);
    void selectionRunRequested(const QString& id, const QVector<ap::Step>& steps, const QString& scope,
                               const QVariantMap& values, bool debug, const QStringList& locations = {});
    void preparedSelectionRunRequested(const QString& id, const QVector<ap::Step>& steps, const QString& scope,
                                       const QVariantMap& values, bool debug, const QStringList& locations = {});
    void continueRequested();
    void stepRequested();
    void stepOverRequested();
    void stepOutRequested();
    void runToCursorRequested(const QString& location);
    void breakpointsChanged(const QSet<QString>& breakpoints);
    void cancelRequested();
protected:
    void showEvent(QShowEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
private:
    Action* action();
    QVector<Step>* activeSteps();
    QVector<Variable>* activeVariables();
    void refresh();
    void refreshTree();
    void refreshVariables();
    void filterVariables();
    void sortVariables();
    void cleanVariables();
    void duplicateVariable(const QString& name);
    void refreshSubprograms();
    void openListedSubprogram();
    void addPublicSubprogram();
    void showPublicMenu(const QString& target,const QPoint& position);
    void findPublicUsers(const QString& target);
    void copyPublicToLocal(const QString& target,bool replaceStep);
    void convertToPublic(const QString& name);
    void deletePublicSubprogram(const QString& target);
    void selectPublicSubprogram(const QString& target);
    Action variableScopeSnapshot(const QString& scope);
    void addModule(StepType type, bool edit = true);
    void editStep();
    void deleteStep();
    void moveStep(int delta);
    void editVariable(bool create, const Variable* prototype = nullptr);
    void addSubprogram();
    void showSubprogramMenu();
    void showSubprogramMenu(const QString& name, const QPoint& position);
    void highlightSubprogram(const QString& name);
    void findSubprogramUsages(const QString& name);
    bool selectStepLocation(const QString& scope,const QString& location);
    void nameSubprogram(bool duplicate);
    void deleteSubprogram(const QString& name);
    void updateSubprogramTools();
    void copySubprogram();
    void pasteSubprogram();
    void exportSubprogram();
    void importSubprogram();
    void cleanSubprograms();
    void selectImportedSubprogram(const QString& name);
    void copyStep();
    void cutSteps();
    void pasteStep();
    void pasteBefore();
    void toggleSteps();
    void convertCondition();
    void groupSteps(StepType type);
    void ungroupSteps();
    void expandSelected(bool expand);
    void openSelected();
    void insertWaits();
    void adjustDelay(QTreeWidgetItem* item, int ticks, bool coarse);
    void runSelected(bool debug, int delayMs = 0);
    void prepareRun(bool debug, int delayMs);
    void beginRunPreparation(bool debug, int delayMs, std::function<void()> request);
    void stopRun();
    void historyBack();
    void historyForward();
    void updateHistoryButtons();
    void beginDefinitionSession();
    void showDefinitionMenu();
    void clearDefinition();
    bool applyHotkey();
    void saveAction(bool keepOpen);
    void cancelEdits();
    bool flushAction();
    std::function<bool(const Document&,QString&)> saveHandler_;
    std::optional<Document> savedDocument_;
    QPushButton* saveAction_;
    QPushButton* cancelEdits_;
    QPushButton* definitionMenu_;
    void saveSessionDefinition(bool closing);
    void backupDefinition();
    void showDefinitionHistory();
    void loadDefinition(const QJsonObject& definition);
    QString historyRoot_,backupRoot_,sessionDirectory_;
    QJsonObject lastSnapshot_;
    QTimer definitionTimer_;
    QVector<QPushButton*> definitionButtons_;
    void highlightModule();
    void highlightVariable();
    void updateHighlights();
    void clearHighlights();
    void toggleBreakpoint();
    void runToCursor();
    QString itemLocation(QTreeWidgetItem* item) const;
    void refreshBreakpointMarkers();
    void commit();
    void readTree();
    void insertStep(Step step, QTreeWidgetItem* target);
    void insertSteps(const QVector<Step>& steps, QTreeWidgetItem* target, bool before = false);
    Document document_;
    QString actionId_;
    QString autoDebugActionId_;
    bool loading_ = false;
    bool busy_ = false;
    bool restoreTreeFocus_ = false;
    QTimer preparationTimer_;
    bool preparingRun_ = false;
    QTreeWidget* tree_;
    ModuleToolbox* toolbox_;
    QComboBox* scope_;
    QTabWidget* toolTabs_;
    QListWidget* subprograms_;
    QListWidget* publicList_;
    QLineEdit* publicSearch_;
    QPushButton* createPublic_;
    QPushButton *editListed_,*createListed_,*deleteListed_,*importListed_,*cleanListed_;
    QPushButton* browseShared_;
    QLineEdit* subprogramSearch_;
    QLabel* subprogramCount_;
    QLineEdit* title_;
    IconEditor* icon_;
    QLineEdit* description_;
    QCheckBox* realtimeSearch_;
    QPlainTextEdit* contextMenuEditor_;
    QPushButton* expandMenu_;
    QLineEdit* actionHotkey_;
    QPushButton* applyActionHotkey_;
    QTableWidget* variables_;
    QLineEdit* variableSearch_;
    QPushButton* sortVariables_;
    QPushButton* addVariable_;
    QPushButton* cleanVariables_;
    QLabel* debugStatus_;
    QListWidget* callStack_;
    QPushButton* run_;
    QPushButton* debug_;
    QPushButton* resume_;
    QPushButton* step_;
    QPushButton* stepOver_;
    QPushButton* stepOut_;
    QPushButton* runToCursor_;
    QPushButton* breakpointBtn_;
    QPushButton* stop_;
    QPushButton* undo_;
    QPushButton* redo_;
    QPushButton* debugLogButton_;
    QString debugLogPath_;
    QSet<QString> breakpoints_;
    QString pausedLocation_;
    Document committed_;
    QVector<Document> undoHistory_;
    QVector<Document> redoHistory_;
    QVariantMap runtimeValues_;
    QString highlightedModule_;
    QString highlightedVariable_;
    QString highlightedSubprogram_;
    QString highlightMessage_;
};
} // namespace ap
