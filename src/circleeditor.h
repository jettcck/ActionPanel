#pragma once
#include "circlewindow.h"
#include <QDialog>
class QCheckBox;
class QComboBox;
class QListWidget;
class QLineEdit;
class QSpinBox;

namespace ap {
class CircleSettingsEditor : public QWidget {
    Q_OBJECT
public:
    explicit CircleSettingsEditor(QWidget* parent = nullptr);
    void setSettings(const CircleSettings& settings);
    void refreshSettings(const CircleSettings& previous, const CircleSettings& settings);
    CircleSettings settings() const;
signals:
    void manageRequested();
private:
    QComboBox* button_;
    QLineEdit* repeat_;
    QMap<QString,QSpinBox*> numbers_;
    QMap<QString,QCheckBox*> flags_;
    QMap<QString,QLineEdit*> text_;
};

class CircleManager : public QDialog {
    Q_OBJECT
public:
    explicit CircleManager(QWidget* parent = nullptr);
    void setDocument(const Document& document);
    void selectProfile(const QString& id);
signals:
    void documentEdited(const ap::Document& document);
    void editActionRequested(const QString& actionId);
    void manageProfilesRequested(const QString& profileId);
private:
    QString profileId() const;
    void refresh();
    void editPosition(int position);
    void positionMenu(int position,const QPoint& point);
    void commit();
    QString editableProfile(int position) const;
    Document document_;
    QListWidget* profiles_;
    CircleWindow* wheel_;
    QComboBox* availability_;
    QCheckBox* defaultDisabled_;
    bool loading_ = false;
};
}
