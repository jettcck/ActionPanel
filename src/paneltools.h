#pragma once
#include "model.h"
#include <QDialog>
#include <QHash>
#include <optional>

class QLineEdit;
class QLabel;
class QListWidget;
class QPushButton;
class QMimeData;

namespace ap {

struct PanelToolEntry {
    enum Kind { Basic, Composite, Existing, Application } kind;
    QString key;
    QString title;
    QString detail;
    StepType type = StepType::OpenProgram;
};

class PanelToolsWindow final : public QDialog {
    Q_OBJECT
public:
    enum class Source { Toolbox, Applications, Picker };
    explicit PanelToolsWindow(Source source, QWidget* parent);
    void present(const Document& document, bool busy);
    void refreshActions(const Document& document);
    void setBusy(bool busy);
    bool includeApplication(const QString& path);
    std::optional<PanelToolEntry> selectedApplication() const;
    void accept() override;
    void invalidateDrags();
    static bool isToolDrag(const QMimeData* mime);
    std::optional<PanelToolEntry> resolve(const QMimeData* mime) const;
    static QList<PanelToolEntry> applicationsIn(const QStringList& roots);

private:
    void refreshApplications();
    void populate(const QList<PanelToolEntry>& entries, const Document* document);
    void filterResults();
    void updateSelection();
    QPushButton* save_ = nullptr;
    QLineEdit* selectedPath_ = nullptr;
    void addEntry(const PanelToolEntry& entry, const Document* document, int row);
    Source source_;
    QLineEdit* search_;
    QListWidget* list_;
    QLabel* status_;
    QPushButton* refresh_;
    QHash<QByteArray, PanelToolEntry> entries_;
    bool busy_ = false;
    bool loading_ = false;
};

} // namespace ap
