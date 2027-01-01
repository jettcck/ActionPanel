#pragma once
#include "model.h"
#include <QWidget>
#include <QSet>
#include <QHash>
class QButtonGroup;
class QLineEdit;
class QListWidget;
class QMenu;
class QToolButton;

namespace ap {
class ModuleToolbox : public QWidget {
    Q_OBJECT
public:
    explicit ModuleToolbox(QWidget* parent=nullptr);
    void setPreferencesPath(const QString& path);
    void setActions(const QVector<Action>& actions,bool reset=false);
    static QIcon moduleIcon(StepType type);
    static QIcon publicProgramIcon();
    static QIcon sharedProgramIcon();
    static QIcon toolboxIcon();
    void focusSearch();
    void resetFilter();
signals:
    void moduleActivated(ap::StepType type);
    void preferencesError(const QString& error);
private:
    void refresh();
    void showTools();
    void showFavoriteMenu(const QPoint& point);
    void applyPreferences(const QSet<QString>& favorites,bool sortByUse);
    QVector<StepType> sorted(bool byUse) const;
    QListWidget* list_;
    QLineEdit* search_;
    QToolButton* tools_;
    QButtonGroup* categories_;
    QHash<StepType,int> counts_;
    QSet<QString> favorites_;
    QVector<Action> actions_;
    bool sortByUse_=true;
    QString path_;
};
} // namespace ap
