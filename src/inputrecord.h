#pragma once

#include <QVector>
#include <QString>
#include <functional>

namespace ap {

struct InputRecordEvent {
    QString type;
    int delayMs = 0;
    int x = 0;
    int y = 0;
    quint32 code = 0;
    quint32 data = 0;
    quint32 flags = 0;
    QString text;
};

bool encodeInputRecord(const QVector<InputRecordEvent>& events, QString& result, QString& error);
bool decodeInputRecord(const QString& text, QVector<InputRecordEvent>& events, QString& error);
bool recordInputSequence(bool recordMouseMove, double prepareSeconds, bool autoStart, QString& result, QString& error);
bool replayInputSequence(const QString& text, double speed, const std::function<bool()>& cancelled, QString& error);

} // namespace ap
