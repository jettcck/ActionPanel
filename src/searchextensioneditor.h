#pragma once
#include "searchextensions.h"
#include <QWidget>
class QLabel;
class QCheckBox;

namespace ap {
class SearchExtensionEditor final : public QWidget {
public:
    explicit SearchExtensionEditor(QWidget* parent=nullptr);
    void setSettings(const SearchExtensions& settings);
    SearchExtensions settings() const { return settings_; }
private:
    void refresh(const SearchSource& source);
    SearchExtensions settings_=defaultSearchExtensions();
    QMap<QString,QCheckBox*> toggles_;
    QMap<QString,QLabel*> summaries_;
};
} // namespace ap
