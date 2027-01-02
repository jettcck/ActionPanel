#pragma once

#include "platform.h"
#include <QObject>
#include <QElapsedTimer>
#include <QSet>
#include <QTimer>

namespace ap {
enum class InputCommandType {
    Text, KeyDown, KeyUp, Delay, PasteText, PasteHtml, MouseMoveTo, MouseMove,
    MouseDown, MouseUp, Wheel, HorizontalWheel, PasteFiles, PasteImage, PasteClipboard
};
struct InputCommand {
    InputCommandType type = InputCommandType::Text;
    QString text;
    int value = 0;
    double x = 0;
    double y = 0;
    bool percentX = false;
    bool percentY = false;
};
QVector<InputCommand> textInputCommands(const QString& text,bool paste,bool appendEnter);
bool compileSendKeys(const QString& source, QVector<InputCommand>& commands, QString& error);
bool compileInputRecord(const QString& source, QVector<InputCommand>& commands, QString& error);
bool compileInputScript(const QString& source, QVector<InputCommand>& commands, QString& error);
bool compileKeystroke(const QString& source, QVector<InputCommand>& commands, QString& error);

class InputSequence : public QObject {
    Q_OBJECT
public:
    explicit InputSequence(QObject* parent = nullptr);
    ~InputSequence() override;
    bool busy() const { return busy_; }
    bool start(QVector<InputCommand> commands, platform::Window target, QString& error,
               platform::Window requiredFocus = 0);
    void cancel();
signals:
    void finished(bool success, const QString& message);
private:
    void next();
    bool execute(const InputCommand& command, QString& error);
    void finish(bool success, const QString& message);
    void releaseHeldInputs();
    QVector<InputCommand> commands_;
    qsizetype index_ = 0;
    platform::Window target_ = 0;
    platform::Window requiredFocus_ = 0;
    QTimer timer_;
    QElapsedTimer readyWait_;
    QSet<int> heldKeys_;
    QSet<int> heldButtons_;
    bool busy_ = false;
    bool preparing_ = false;
};
}
