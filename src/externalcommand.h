#pragma once
#include "model.h"
#include "platform.h"
#include <QLocalServer>
#include <functional>

namespace ap {
inline constexpr qsizetype MaxCommandBytes = 512 * 1024;
struct ExternalCommand {
    QString command = "palette";
    QString selector;
    QString parameters;
    platform::Window target = 0;
    int waitMilliseconds = 0;
    bool debug = false;
};
struct CommandReply {
    bool accepted = false;
    QString actionId;
    QString error;
    bool completed = false;
    bool success = false;
    QString result;
    bool timedOut = false;
};
bool parseRunCommand(const QString& text, ExternalCommand& result, QString& error);
bool parseConsoleWaitOption(const QString& option, int& waitMilliseconds, QString& error);
QString resolveActionSelector(const Document& document, const QString& selector, QString& error);
QByteArray encodeCommand(const ExternalCommand& command);
bool decodeCommand(const QByteArray& bytes, ExternalCommand& command, QString& error);

class LocalCommandServer : public QObject {
public:
    using Handler = std::function<CommandReply(const ExternalCommand&)>;
    using Completion = std::function<void(const CommandReply&)>;
    using AsyncHandler = std::function<CommandReply(const ExternalCommand&, Completion)>;
    explicit LocalCommandServer(QObject* parent = nullptr);
    bool listen(const QString& name, Handler handler, QString& error);
    bool listenAsync(const QString& name, AsyncHandler handler, QString& error);
private:
    QLocalServer server_;
    AsyncHandler handler_;
};
// true means a valid acknowledgement arrived, including a rejected request.
bool sendLocalCommand(const QString& name, const ExternalCommand& command,
                      CommandReply& reply, QString& error, int timeoutMs = 3000, bool* submitted = nullptr);
} // namespace ap
