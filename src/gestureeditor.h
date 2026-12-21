#pragma once

#include "model.h"
#include <QDialog>

class QCheckBox;
class QComboBox;
class QListWidget;
class QTableWidget;
class QLineEdit;

namespace ap {
class GestureManager : public QDialog {
    Q_OBJECT
public:
    explicit GestureManager(QWidget* parent = nullptr);
    void setDocument(const Document& document);
    void selectProfile(const QString& id);
signals:
    void documentEdited(const ap::Document& document);
private:
    QString profileId() const;
    QString traceId() const;
    void refreshProfiles(const QString& selected = {});
    void refreshTraces(const QString& selected = {});
    void refreshEditor();
    void refreshBinding();
    void commit();
    void addPredefined();
    void addCustom();
    void redraw();
    void removeTrace();
    void editBinding();
    void editRule(int row);
    void addRule();
    void removeRule();
    Document document_;
    QListWidget* profiles_ = nullptr;
    QListWidget* traces_ = nullptr;
    QComboBox* availability_ = nullptr;
    QCheckBox* defaultDisabled_ = nullptr;
    QLineEdit* name_ = nullptr;
    QWidget* canvas_ = nullptr;
    class QuickActionEditor* direct_ = nullptr;
    QTableWidget* rules_ = nullptr;
    bool loading_ = false;
};
}
