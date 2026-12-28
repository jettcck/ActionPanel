#pragma once

#include "quickaction.h"
#include "inputsequence.h"
#include <QMimeData>
#include <QVector>
#include <memory>

namespace ap {
bool nextMonitorBrightness(quint8 current, const QVector<quint8>& levels, double delta, quint8& target);
bool adjustedMonitorBrightnessValue(quint32 minimum, quint32 current, quint32 maximum, double delta, quint32& target);

class QuickActionRunner : public QObject {
    Q_OBJECT
public:
    explicit QuickActionRunner(QObject* parent = nullptr);
    ~QuickActionRunner() override;
    bool busy() const { return busy_; }
    bool start(const QuickAction& action, platform::Window target, QString& error);
    bool startSearchInput(QuickActionType type, const QString& data, platform::Window target, QString& error);
    bool startTextCommand(const QuickAction& action, platform::Window target, platform::Window focus,
                          int eraseLength, bool imeBackspace, QString& error);
    void cancel();
    bool finishApplicationOperation(quint64 requestId, bool success, const QString& message);
signals:
    void finished(bool success, const QString& message);
    void applicationOperationRequested(const ap::QuickAction& action, quint64 requestId);
    void hintRequested(const QString& message);
private:
    bool begin(const QuickAction& action, platform::Window target, platform::Window focus,
               int eraseLength, bool imeBackspace, QString& error);
    bool targetUnchanged() const;
    void execute();
    void captureSelection();
    void captureClipboardChange();
    void restoreClipboard();
    void finish(bool success, const QString& message);
    InputSequence input_;
    QuickAction action_;
    platform::Window target_ = 0;
    platform::Window requiredFocus_ = 0;
    bool busy_ = false;
    bool capturing_ = false;
    bool textExpanded_ = false;
    bool waitingForApplicationOperation_ = false;
    quint64 generation_ = 0;
    QString clipboardText_;
    QString selection_;
    quint32 clipboardSequence_ = 0;
    quint32 capturedSequence_ = 0;
    bool capturedContent_ = false;
    QTimer selectionTimer_;
    QElapsedTimer selectionWait_;
    std::unique_ptr<QMimeData> savedClipboard_;
};
}
