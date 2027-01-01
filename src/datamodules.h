#pragma once
#include "executioncontext.h"
#include "actionadornment.h"
#include "actioncontext.h"
#include "platform.h"
#include <functional>
namespace ap {
class VariableStateStore;
class WebSocketPool;
class WebSocketService;
struct ModuleServices {
    const VariableStateStore* stateStore = nullptr;
    QString actionId;
    std::function<bool(const QString&,QString&)> promptState;
    std::function<bool()> cancelled;
    const AdornmentStore* adornmentStore = nullptr;
    std::function<void(const ActionAdornment&)> adornmentChanged;
    platform::Window targetWindow = 0;
    const ActionExtraContextData* extraContext = nullptr;
    std::function<QStringList()> openedFolders;
    // true means the Shell interface handled the request, including an empty selection.
    std::function<bool(platform::Window,QStringList&,QString&)> selectedFiles;
    std::function<platform::SelectionCaptureResult(platform::Window,int,const std::function<bool()>&)> copySelectedFiles;
    std::function<bool(platform::Window,const QString&,int&,QString&,const std::function<bool()>&)> setSelectedFiles;
    // Phase, transferred bytes and total bytes (-1 when unknown), on the module's calling thread.
    std::function<void(const QString&,qint64,qint64)> networkProgress;
    // Synchronous acknowledgement keeps lines in order and prevents retries after delivery.
    using LineHandler = std::function<bool(const QString&, const QString&, const std::function<bool()>&, QString&)>;
    LineHandler sseLine;
    WebSocketPool* webSockets = nullptr;
    WebSocketService* webSocketService = nullptr;
    // Complete a text message asynchronously before the next message on this connection.
    using MessageDone = std::function<void(bool, const QString&)>;
    using MessageHandler = std::function<void(QObject*, const QString&, const QString&, MessageDone)>;
    MessageHandler webSocketMessage;
    std::function<bool(const QStringList&,QString&)> launchExplorer;
    ApplicationControlHandler controlApplication;
};
enum class ModuleFieldKind { Text, Multiline, Choice, Boolean, Variable, Output, Subprogram };
struct ModuleField {
    QString key;
    QString label;
    ModuleFieldKind kind=ModuleFieldKind::Text;
    QString initial;
    QVector<QPair<QString,QString>> choices;
    bool required=false;
};
QString applicationOperationCode(const QString& key);
QString applicationOperationKey(const QString& code);
bool isDynamicOperation(const QString& value);
bool runActionFieldActive(const QString& operation, const QString& key, bool wait = true);
bool stateStorageFieldActive(const QString& operation,const QString& key,bool prompt=false);
bool isDataModule(StepType type);
QVector<ModuleField> dataModuleFields(StepType type);
QString validateDataModule(const Step& step);
bool executeDataModule(const Step& step,ExecutionContext& context,QString& error,const ModuleServices& services = {});
} // namespace ap
