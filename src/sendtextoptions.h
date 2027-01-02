#pragma once
#include "model.h"
#include <QWidget>

class QCheckBox;

namespace ap {
class SendTextOptions final : public QWidget {
    Q_OBJECT
public:
    explicit SendTextOptions(QWidget* parent=nullptr);
    void load(const Step& step);
    void save(Step& step) const;
    bool usesClipboard() const;
signals:
    void changed();
private:
    QCheckBox *clipboard_,*enter_;
};
} // namespace ap
