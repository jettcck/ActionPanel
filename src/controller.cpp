#include "controller.h"
#include "basicactiondialog.h"
#include <algorithm>
#include "actionicon.h"
#include "debuglocation.h"
#include "definitionhistory.h"
#include "workflowrefactor.h"
#include <QStatusBar>
#include "phoneconnection.h"
#include "keyboardstatus.h"
#include "visionmodules.h"
#include <QHostAddress>
#include "theme.h"
#include "actiondata.h"
#include "datamodules.h"
#include "uiamodules.h"
#include "utilitymodules.h"

#include <QApplication>
#include <QClipboard>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDateTime>
#include <QCursor>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QImage>
#include <QJsonDocument>
#include <QJsonArray>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPixmap>
#include <QProgressBar>
#include <QProgressDialog>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLineEdit>
#include <QLocale>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QSaveFile>
#include <QScreen>
#include <QSignalBlocker>
#include <QScopedValueRollback>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTextStream>
#include <QTemporaryFile>
#include <QMimeData>
#include <QToolTip>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QRegularExpression>
#include <QUuid>
#include <functional>
#include <limits>
#include <utility>
#include <windows.h>
#include <shlobj.h>

namespace ap {
class TransferWindow final : public QDialog {
public:
    explicit TransferWindow(QWidget* parent)
        : QDialog(parent, Qt::Dialog | Qt::WindowTitleHint | Qt::WindowCloseButtonHint
                            | Qt::WindowStaysOnTopHint)
    {
        setObjectName("networkProgress");
        setWindowTitle(QStringLiteral("传输进度 · ActionPanel"));
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_QuitOnClose, false);
        setMinimumWidth(396);
        setStyleSheet(QStringLiteral(
            "QDialog#networkProgress { background: #F8FAFF; }"
            "QLabel#transferAmount { color: #334155; }"
            "QProgressBar#transferBar { border: none; background: #DBE4F4; border-radius: 4px; }"
            "QProgressBar#transferBar::chunk { background: #4F46E5; border-radius: 4px; }"));
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(18, 16, 18, 14);
        layout->setSpacing(14);
        rows_ = new QVBoxLayout;
        rows_->setSpacing(12);
        layout->addLayout(rows_);
        auto* cancel = new QPushButton(QStringLiteral("取消动作"), this);
        cancel->setObjectName("cancelNetworkAction");
        cancel->setAutoDefault(false);
        layout->addWidget(cancel, 0, Qt::AlignRight);
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    }

    QString updateTransfer(int branch, const QString& phase, qint64 bytes, qint64 total)
    {
        auto& row = items_[branch];
        if (!row.widget) {
            row.widget = new QWidget(this);
            auto* layout = new QVBoxLayout(row.widget);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(6);
            auto* heading = new QHBoxLayout;
            row.phase = new QLabel(row.widget);
            row.amount = new QLabel(row.widget);
            row.amount->setObjectName("transferAmount");
            row.amount->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            heading->addWidget(row.phase);
            heading->addStretch();
            heading->addWidget(row.amount);
            layout->addLayout(heading);
            row.bar = new QProgressBar(row.widget);
            row.bar->setObjectName("transferBar");
            row.bar->setTextVisible(false);
            row.bar->setFixedHeight(10);
            layout->addWidget(row.bar);
            // Parallel requests can report their first packet in any order.
            const auto pos = std::distance(items_.cbegin(), items_.constFind(branch));
            rows_->insertWidget(static_cast<int>(pos), row.widget);
            row.widget->show();
        }
        const QString title = branch > 0 ? QStringLiteral("分支 %1 · %2").arg(branch).arg(phase) : phase;
        row.phase->setText(title);
        row.bar->setAccessibleName(title);
        const QLocale locale;
        const auto size = [&](qint64 value) { return locale.formattedDataSize(value, 1); };
        QString amount = size(bytes);
        if (total > 0) {
            const auto fraction = qBound(0.0, double(bytes) / double(total), 1.0);
            const int percent = bytes >= total ? 100 : qMin(99, int(fraction * 100));
            row.bar->setRange(0, 100);
            row.bar->setValue(percent);
            amount = QStringLiteral("%1 / %2  ·  %3%").arg(amount, size(total)).arg(percent);
        } else {
            row.bar->setRange(0, 0);
        }
        row.amount->setText(amount);
        // Make room immediately when the first Content-Length arrives.
        row.amount->setMinimumWidth(row.amount->sizeHint().width());
        row.widget->layout()->activate();
        row.amount->setToolTip(QStringLiteral("已传输 %1 字节").arg(bytes));
        if (!isVisible()) { adjustSize(); show(); }
        return title + QStringLiteral(" · ") + amount;
    }

    bool removeTransfer(int branch)
    {
        const auto item = items_.take(branch);
        if (item.widget) {
            rows_->removeWidget(item.widget);
            item.widget->hide();
            item.widget->deleteLater();
            adjustSize();
        }
        return items_.isEmpty();
    }

private:
    struct Row {
        QWidget* widget = nullptr;
        QLabel* phase = nullptr;
        QLabel* amount = nullptr;
        QProgressBar* bar = nullptr;
    };
    QVBoxLayout* rows_;
    QMap<int, Row> items_;
};

namespace {
void pruneFloatingLinks(QVector<FloatingWidgetConfig>& configs);
QMap<QString, QString> globalHotkeys(const Document& document)
{
    QMap<QString, QString> result{{QString(), document.hotkey}};
    const auto legacyHotkey=document.panel.quickCaptureLegacyHotkey.trimmed().isEmpty()&&document.panel.quickCaptureTrigger.contains(QLatin1Char('+'))
        ?document.panel.quickCaptureTrigger:document.panel.quickCaptureLegacyHotkey;
    if(document.panel.quickCaptureEnabled&&!legacyHotkey.trimmed().isEmpty())
        result.insert(QStringLiteral("__quick_capture_legacy__"),legacyHotkey);
    for(const auto& entry:functionHotkeys){
        const auto key=(document.panel.*entry.field).trimmed();
        if(!key.isEmpty())result.insert(entry.id,key);
    }
    return result;
}
QMap<QString,QString> documentHotkeys(const Document& document)
{
    auto result=globalHotkeys(document);
    const auto targets=actionHotkeyTargets(document);
    for(auto it=targets.cbegin();it!=targets.cend();++it)
        if(!it->binding.combination.trimmed().isEmpty())result.insert(it.key(),it->binding.combination);
    return result;
}
bool applicationBlocked(const PanelSettings& panel,platform::Window target,bool extended=false)
{
    if((extended && !panel.blockExtendedHotkeys) || (panel.blockedApplications.isEmpty() && !panel.blockFullscreen))return false;
    return triggerBlocked(panel,platform::processName(target),
        panel.blockFullscreen && platform::fullscreenApplication(target),extended);
}

QMap<QString, QString> eligibleHotkeys(const Document& document, const QString& process,bool blocked)
{
    auto result=globalHotkeys(document);
    if(blocked)result.remove(QString());
    const auto targets=actionHotkeyTargets(document);
    for(auto it=targets.cbegin();it!=targets.cend();++it)
        if(!it->binding.combination.isEmpty()&&hotkeyAllowed(it->binding,process))result.insert(it.key(),it->binding.combination);
    return result;
}
bool hotkeyConfigurationChanged(const Document& a,const Document& b)
{
    if(documentHotkeys(a)!=documentHotkeys(b))return true;
    for(const auto& action:a.actions){const auto* other=findAction(b,action.id);
        if(other&&(action.hotkeyWhitelist!=other->hotkeyWhitelist||action.hotkeyBlacklist!=other->hotkeyBlacklist||action.hotkeyWaitForRelease!=other->hotkeyWaitForRelease||action.hotkeyParameters!=other->hotkeyParameters||action.additionalHotkeys!=other->additionalHotkeys))return true;}
    return false;
}
QString profileForIdentifier(const Document& document,const QString& identifier)
{
    const auto hostName=QSysInfo::machineHostName();
    if(const auto* profile=findProfile(document,identifier);profile&&profile->id!="global"
        &&(profile->id=="desktop"||profile->id=="taskbar"||!availablePageIds(document,*profile,hostName).isEmpty()))return profile->id;
    const auto matched=profileForContext(document,identifier,{}, {},hostName);
    if(matched!="generic")return matched;
    for(const auto& profile:document.profiles)
        if(profile.id!="global"&&!availablePageIds(document,profile,hostName).isEmpty()&&profile.title.compare(identifier,Qt::CaseInsensitive)==0)return profile.id;
    return {};
}
platform::Window windowAtPoint(QPoint point)
{
    return reinterpret_cast<platform::Window>(GetAncestor(WindowFromPoint(POINT{point.x(),point.y()}),GA_ROOT));
}

void showClipboardText(QWidget* owner, const QString& text, const QString& title = QStringLiteral("文本内容"))
{
    auto* dialog = new QDialog(owner);
    dialog->setObjectName("clipboardTextWindow");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(title);
    dialog->resize(620, 420);
    auto* layout = new QVBoxLayout(dialog);
    auto* editor = new QPlainTextEdit(text, dialog);
    editor->setReadOnly(true);
    layout->addWidget(editor);
    dialog->show();
}

QMenu* createClipboardContextMenu(QWidget* owner)
{
    const auto* mime = QApplication::clipboard()->mimeData();
    if (!mime) return nullptr;
    const QString text = mime->text();
    QList<QUrl> urls;
    for (const auto& url : mime->urls()) {
        if (url.isLocalFile() && !url.toLocalFile().isEmpty()) urls.append(url);
    }
    const QImage image = mime->hasImage() ? qvariant_cast<QImage>(mime->imageData()) : QImage();
    const bool hasExplicitText = mime->formats().contains(QStringLiteral("text/plain"));
    const bool hasText = mime->hasText() && !text.isEmpty() && (urls.isEmpty() || hasExplicitText);
    const int contentKinds = int(hasText) + int(!image.isNull()) + int(!urls.isEmpty());
    if (contentKinds == 0) return nullptr;

    auto* menu = new QMenu(owner);
    menu->setObjectName("clipboardContextMenu");
    menu->setAttribute(Qt::WA_DeleteOnClose);

    const auto addTextItems = [&](QMenu* destination) {
        auto* process = destination->addMenu(QStringLiteral("文本处理"));
        const auto addTransform = [&](const QString& label, const QString& operation) {
            auto* action = process->addAction(label);
            QObject::connect(action, &QAction::triggered, menu, [text, operation, owner] {
                ExecutionContext context;
                QString error;
                if (!context.initialize({{"clipboardInput", VariableType::Text, {}, {}},
                                         {"clipboardOutput", VariableType::Text, {}, {}}}, error)
                    || !context.assign(QStringLiteral("clipboardInput"), text, error)) return;
                Step step;
                step.type = StepType::ProcessText;
                step.parameters = {{"operation", operation}, {"input", "{clipboardInput}"}, {"result", "clipboardOutput"}};
                if (!executeDataModule(step, context, error)) {
                    QMessageBox::warning(owner, QStringLiteral("文本处理"), error);
                    return;
                }
                QApplication::clipboard()->setText(context.values().value("clipboardOutput").toString());
            });
        };
        addTransform(QStringLiteral("大写"), QStringLiteral("upper"));
        addTransform(QStringLiteral("小写"), QStringLiteral("lower"));
        addTransform(QStringLiteral("URL编码"), QStringLiteral("urlEncode"));
        addTransform(QStringLiteral("URL解码"), QStringLiteral("urlDecode"));
        addTransform(QStringLiteral("HTML编码"), QStringLiteral("htmlEncode"));
        addTransform(QStringLiteral("HTML解码"), QStringLiteral("htmlDecode"));
        auto* unicode = process->addAction(QStringLiteral("Unicode转义"));
        QObject::connect(unicode, &QAction::triggered, menu, [text] {
            QString result;
            for (const auto character : text) {
                if (character.unicode() <= 127) result += character;
                else result += QStringLiteral("\\u%1").arg(character.unicode(), 4, 16, QLatin1Char('0'));
            }
            QApplication::clipboard()->setText(result);
        });
        addTransform(QStringLiteral("Unicode反转义"), QStringLiteral("unicodeDecode"));
        addTransform(QStringLiteral("Base64编码"), QStringLiteral("base64Encode"));
        const auto trimmed = text.trimmed();
        const QRegularExpression base64(QStringLiteral("^(?:[A-Za-z0-9+/]{4})*(?:[A-Za-z0-9+/]{2}==|[A-Za-z0-9+/]{3}=)?$"));
        if (!trimmed.isEmpty() && base64.match(trimmed).hasMatch())
            addTransform(QStringLiteral("Base64解码"), QStringLiteral("base64Decode"));
        if (trimmed.startsWith('{') || trimmed.startsWith('['))
            addTransform(QStringLiteral("格式化JSON"), QStringLiteral("formatJson"));
        if (text.contains('\\')) {
            auto* unescape = process->addAction(QStringLiteral("取消转义(Unescape)"));
            QObject::connect(unescape, &QAction::triggered, menu, [text] {
                QString result;
                for (qsizetype i = 0; i < text.size(); ++i) {
                    if (text[i] != '\\' || i + 1 == text.size()) {
                        result += text[i];
                        continue;
                    }
                    const auto next = text[++i];
                    if (next == 'n') result += '\n';
                    else if (next == 'r') result += '\r';
                    else if (next == 't') result += '\t';
                    else {
                        if (next != '\\') result += '\\';
                        result += next;
                    }
                }
                QApplication::clipboard()->setText(result);
            });
        }
        auto* search = destination->addAction(QStringLiteral("搜索"));
        QObject::connect(search, &QAction::triggered, menu, [text] {
            QUrl url(QStringLiteral("https://getquicker.net/s"));
            QUrlQuery query;
            query.addQueryItem(QStringLiteral("q"), text);
            url.setQuery(query);
            QDesktopServices::openUrl(url);
        });
        auto* run = destination->addAction(QStringLiteral("运行"));
        QObject::connect(run, &QAction::triggered, menu, [text, owner] {
            QString error;
            if (!platform::openTarget(text, error)) QMessageBox::warning(owner, QStringLiteral("运行"), error);
        });
        auto* tools = destination->addMenu(QStringLiteral("工具"));
        auto* show = tools->addAction(QStringLiteral("使用文本窗口显示"));
        QObject::connect(show, &QAction::triggered, menu, [text, owner] { showClipboardText(owner, text); });
        auto* notepad = tools->addAction(QStringLiteral("使用记事本打开"));
        QObject::connect(notepad, &QAction::triggered, menu, [text, owner] {
            auto* file = new QTemporaryFile(QDir::temp().filePath(QStringLiteral("ActionPanel-clipboard-XXXXXX.txt")), owner);
            const auto bytes = text.toUtf8();
            if (!file->open() || file->write(bytes) != bytes.size() || !file->flush()) {
                QMessageBox::warning(owner, QStringLiteral("使用记事本打开"), file->errorString());
                delete file;
                return;
            }
            const auto path = file->fileName();
            file->close();
            QString error;
            if (!platform::openTarget(QStringLiteral("notepad.exe \"%1\"").arg(path), error))
                QMessageBox::warning(owner, QStringLiteral("使用记事本打开"), error);
        });
        auto* count = tools->addAction(QStringLiteral("字数统计"));
        QObject::connect(count, &QAction::triggered, menu, [text, owner] {
            QMessageBox::information(owner, QStringLiteral("字数统计"),
                QStringLiteral("字符数：%1\n行数：%2").arg(text.size()).arg(text.count('\n') + 1));
        });
    };
    const auto addImageItems = [&](QMenu* destination) {
        auto* show = destination->addAction(QStringLiteral("显示图片"));
        QObject::connect(show, &QAction::triggered, menu, [image, owner] {
            auto* dialog = new QDialog(owner);
            dialog->setObjectName("clipboardImageWindow");
            dialog->setAttribute(Qt::WA_DeleteOnClose);
            dialog->setWindowTitle(QStringLiteral("图片内容"));
            auto* layout = new QVBoxLayout(dialog);
            auto* label = new QLabel(dialog);
            label->setPixmap(QPixmap::fromImage(image).scaled(900, 700, Qt::KeepAspectRatio, Qt::SmoothTransformation));
            layout->addWidget(label);
            dialog->resize(label->pixmap(Qt::ReturnByValue).size() + QSize(20, 20));
            dialog->show();
        });
        auto* copy = destination->addAction(QStringLiteral("复制图片"));
        QObject::connect(copy, &QAction::triggered, menu, [image] { QApplication::clipboard()->setImage(image); });
        auto* search = destination->addAction(QStringLiteral("搜图"));
        QObject::connect(search, &QAction::triggered, menu, [] {
            QDesktopServices::openUrl(QUrl(QStringLiteral("https://lens.google.com/upload")));
        });
    };
    const auto addFileItems = [&](QMenu* destination) {
        auto* copy = destination->addMenu(QStringLiteral("复制"));
        const auto addPathCopy = [&](const QString& label, const std::function<QString(const QFileInfo&)>& value) {
            auto* action = copy->addAction(label);
            QObject::connect(action, &QAction::triggered, menu, [urls, value] {
                QStringList result;
                for (const auto& url : urls) result.append(value(QFileInfo(url.toLocalFile())));
                QApplication::clipboard()->setText(result.join(QStringLiteral("\r\n")));
            });
        };
        auto* copyFiles = copy->addAction(QStringLiteral("复制文件"));
        QObject::connect(copyFiles, &QAction::triggered, menu, [urls] {
            auto* data = new QMimeData;
            data->setUrls(urls);
            QApplication::clipboard()->setMimeData(data);
        });
        addPathCopy(QStringLiteral("完整路径和文件名"), [](const QFileInfo& info) { return QDir::toNativeSeparators(info.absoluteFilePath()); });
        addPathCopy(QStringLiteral("带引号的完整路径和文件名"), [](const QFileInfo& info) {
            return QStringLiteral("\"%1\"").arg(QDir::toNativeSeparators(info.absoluteFilePath()));
        });
        addPathCopy(QStringLiteral("文件名"), [](const QFileInfo& info) { return info.fileName(); });
        addPathCopy(QStringLiteral("去除扩展名的文件名"), [](const QFileInfo& info) { return info.completeBaseName(); });
        auto* directory = copy->addAction(QStringLiteral("所在文件夹路径"));
        QObject::connect(directory, &QAction::triggered, menu, [urls] {
            QApplication::clipboard()->setText(QDir::toNativeSeparators(QFileInfo(urls.first().toLocalFile()).absolutePath()));
        });
        auto* move = destination->addMenu(QStringLiteral("移动到..."));
        auto* choose = move->addAction(QStringLiteral("选择路径..."));
        QObject::connect(choose, &QAction::triggered, menu, [urls, owner] {
            const auto folder = QFileDialog::getExistingDirectory(owner, QStringLiteral("选择要移动到的文件夹"));
            if (folder.isEmpty()) return;
            QStringList failures;
            for (const auto& url : urls) {
                const QFileInfo info(url.toLocalFile());
                const auto target = QDir(folder).filePath(info.fileName());
                if (QDir::cleanPath(info.absoluteFilePath()).compare(QDir::cleanPath(target), Qt::CaseInsensitive) == 0) continue;
                const bool moved = info.isDir() ? QDir().rename(info.absoluteFilePath(), target) : QFile::rename(info.absoluteFilePath(), target);
                if (!moved) failures.append(QDir::toNativeSeparators(info.absoluteFilePath()));
            }
            if (!failures.isEmpty()) QMessageBox::warning(owner, QStringLiteral("移动文件失败"), failures.join('\n'));
        });
        auto* tools = destination->addMenu(QStringLiteral("工具"));
        auto* hash = tools->addAction(QStringLiteral("计算文件哈希值"));
        QObject::connect(hash, &QAction::triggered, menu, [urls, owner] {
            QStringList lines;
            for (const auto& url : urls) {
                QFile file(url.toLocalFile());
                if (!file.open(QIODevice::ReadOnly)) {
                    lines.append(QStringLiteral("%1\n%2").arg(url.toLocalFile(), file.errorString()));
                    continue;
                }
                QCryptographicHash md5(QCryptographicHash::Md5), sha1(QCryptographicHash::Sha1), sha256(QCryptographicHash::Sha256);
                while (!file.atEnd()) {
                    const auto bytes = file.read(1024 * 1024);
                    if (bytes.isEmpty()) break;
                    md5.addData(bytes);
                    sha1.addData(bytes);
                    sha256.addData(bytes);
                }
                lines.append(QStringLiteral("%1\nMD5 %2\nSHA1 %3\nSHA256 %4").arg(
                    QDir::toNativeSeparators(url.toLocalFile()),
                    QString::fromLatin1(md5.result().toHex()),
                    QString::fromLatin1(sha1.result().toHex()),
                    QString::fromLatin1(sha256.result().toHex())));
            }
            showClipboardText(owner, lines.join(QStringLiteral("\n\n")), QStringLiteral("文件哈希值"));
        });
    };
    if (contentKinds == 1) {
        if (hasText) addTextItems(menu);
        else if (!image.isNull()) addImageItems(menu);
        else addFileItems(menu);
    } else {
        if (hasText) addTextItems(menu->addMenu(QStringLiteral("文本内容")));
        if (!image.isNull()) addImageItems(menu->addMenu(QStringLiteral("图片内容")));
        if (!urls.isEmpty()) addFileItems(menu->addMenu(QStringLiteral("文件内容(%1个)").arg(urls.size())));
    }
    return menu;
}
}
Controller::Controller(QString configPath, QObject* parent)
    : QObject(parent), store_(std::move(configPath)),hotkeys_(this)
{
    const auto clipboardScope=QFileInfo(store_.filePath()).absoluteFilePath().toCaseFolded();palette_.setClipboardScope(clipboardScope);manager_.setClipboardScope(clipboardScope);
    runner_.setStateDirectory(QFileInfo(store_.filePath()).absolutePath()+"/states");
    runner_.setDebugProfile(commandProfileKey(store_.filePath()));
    runner_.setActionCatalog([this]() -> const Document& {return document_;},
                             [this](const QString& id){return autoDebugActionId_==id;});
    runner_.setActionMenuFactory([this](const QString& id,bool customOnly,const ActionMenuRun& run,QString& error){
        return palette_.createWorkflowActionMenu(id,customOnly,run,error);
    },[this](const QString& id){return palette_.extraActionMenu(id);});
    connect(&runner_,&ActionRunner::invokedDebugLog,this,&Controller::saveDebugLog);
    connect(&runner_,&ActionRunner::invokedActionFinished,this,[this](const QString& id,bool ok,const QString& message){
        log((ok?"INVOKED_OK ":"INVOKED_STOP ")+id+' '+message);
    });
    connect(&runner_,&ActionRunner::actionStopped,this,[this](const QString& title){
        const auto message=QStringLiteral("动作已停止：%1").arg(title);
        status(message);
        if(!quitting_ && tray_.isVisible())tray_.showMessage("ActionPanel",message,QSystemTrayIcon::Information,1800);
    });
    runner_.setWebSocketService(&webSocketService_);
    connect(&webSocketService_, &WebSocketService::fileReceived, this, [this](const QString& path) {
        status(QStringLiteral("已接收文件 %1").arg(path));
    });
    connect(&webSocketService_, &WebSocketService::clientsChanged, &settings_, [this] {
        settings_.setWebSocketStatus(webSocketService_.port()
            ? QStringLiteral("%1 正在监听 %2  ·  已验证客户端 %3")
                .arg(webSocketService_.secure() ? "WSS" : "WS")
                .arg(webSocketService_.port()).arg(webSocketService_.clientCount())
            : QStringLiteral("服务已停止"),webSocketService_.publicCertificate());
    });
    connect(&runner_, &ActionRunner::webSocketServerClosed, this, [this](const QString& id) {
        if (quitting_) return;
        pendingWebSocketClosures_.append(id);
        dispatchWebSocketClose();
    }, Qt::QueuedConnection);
    connect(&runner_, &ActionRunner::finished, this, &Controller::dispatchWebSocketClose, Qt::QueuedConnection);
    connect(&quickRunner_, &QuickActionRunner::finished, this, &Controller::dispatchWebSocketClose, Qt::QueuedConnection);
    connect(&runner_, &ActionRunner::webSocketHandlerFailed, this, [this](const QString& id, const QString& message) {
        status(QStringLiteral("WebSocket 连接 %1 已关闭，消息处理失败：%2").arg(id, message));
    });
    connect(&runner_,&ActionRunner::stateFlushFailed,this,[this](const QString& error){status(QStringLiteral("状态保存失败：%1").arg(error));log("STATE_FLUSH_ERROR "+error);});
    connect(qApp,&QCoreApplication::aboutToQuit,this,[this]{superSearch_.hide();cancelExecution();QString error;if(!runner_.flushState(error))log("STATE_EXIT_FLUSH_ERROR "+error);});
    editor_.setWindowIcon(appIcon()); palette_.setWindowIcon(appIcon()); manager_.setWindowIcon(appIcon()); workflow_.setWindowIcon(appIcon());settings_.setWindowIcon(appIcon());
    connect(&quickCapture_,&QuickCaptureWindow::captured,this,&Controller::finishQuickCapture);
    connect(&quickCapture_,&QuickCaptureWindow::canceled,this,[this]{status(QStringLiteral("快速截图已取消。"));});
    connect(&trigger_,&PanelTrigger::quickCaptureRequested,this,[this](quintptr target){startQuickCapture(static_cast<platform::Window>(target));});
    settings_.setGestureApplyHandler([this](const PanelSettings& panel,const CircleSettings& circle,const GestureSettings& gesture,const QString& hotkey,const QMap<QString,ActionHotkeyTarget>& bindings,QString& error){
        auto next=document_;next.panel=panel;next.circle=circle;next.gestureSettings=gesture;next.hotkey=hotkey;const auto previous=document_;QString ignored;
        for(auto& action:next.actions){
            if(bindings.contains(action.id)){const auto binding=bindings.value(action.id).binding;action.hotkey=binding.combination;action.hotkeyWhitelist=binding.whitelist;action.hotkeyBlacklist=binding.blacklist;action.hotkeyWaitForRelease=binding.waitForRelease;action.hotkeyParameters=binding.parameters;}
            action.additionalHotkeys.clear();
            for(const auto& target:bindings)if(target.actionId==action.id&&!target.additionalId.isEmpty())action.additionalHotkeys.append({target.additionalId,target.binding});
        }
        QMap<QString,QString> normalized;if(!normalizeHotkeyBindings(documentHotkeys(next),normalized,error))return false;
        if(!trigger_.apply(panel,circle,next.gestureSettings,error)){trigger_.apply(previous.panel,previous.circle,previous.gestureSettings,ignored);return false;}
        const auto previousBindings=hotkeys_.bindings();
        if(!hotkeys_.apply(eligibleHotkeys(next,platform::processName(platform::foregroundWindow()),applicationBlocked(next.panel,platform::foregroundWindow())),error)){trigger_.apply(previous.panel,previous.circle,previous.gestureSettings,ignored);return false;}
        // Selecting a folder alone must not make an older local document win over a newer remote one.
        auto previousAtNewPath = previous;
        previousAtNewPath.panel.syncFolder = next.panel.syncFolder;
        const bool onlyFolderChanged = !dirty_ && previous.panel.syncFolder != next.panel.syncFolder
                                    && previousAtNewPath == next;
        const auto keepTime = onlyFolderChanged ? QFileInfo(store_.filePath()).lastModified() : QDateTime{};
        if(!store_.save(next,error,keepTime)){trigger_.apply(previous.panel,previous.circle,previous.gestureSettings,ignored);hotkeys_.apply(previousBindings,ignored);return false;}
        updateDocument(next,nullptr,true);saveTimer_.stop();dirty_=false;status(QStringLiteral("设置已保存并应用"));return true;
    });
    connect(&settings_,&SettingsWindow::openDataRequested,this,[this]{QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(store_.filePath()).absolutePath()));});
    connect(&settings_,&SettingsWindow::manageCircleRequested,this,&Controller::showCircleManager);
    connect(&settings_,&SettingsWindow::manageGesturesRequested,this,&Controller::showGestureManager);
    saveTimer_.setSingleShot(true); saveTimer_.setInterval(350);
    connect(&saveTimer_, &QTimer::timeout, this, [this] { save(); });
    connect(&editor_, &EditorWindow::documentEdited, this, [this](const Document& doc) {
        updateDocument(doc, &editor_);
    });
    connect(&palette_, &PaletteWindow::documentEdited, this, [this](const Document& doc) { updateDocument(doc, &palette_); });
    connect(&manager_, &ProfileManager::documentEdited, this, [this](const Document& doc) { updateDocument(doc, &manager_); });
    connect(&circleManager_, &CircleManager::documentEdited, this, [this](const Document& doc) { updateDocument(doc,&circleManager_); });
    connect(&gestureManager_, &GestureManager::documentEdited, this, [this](const Document& doc) { updateDocument(doc,&gestureManager_); });
    connect(&circleManager_, &CircleManager::manageProfilesRequested, this, [this](const QString& id){showManager();manager_.selectProfile(id);});
    connect(&manager_, &ProfileManager::manageCircleRequested, this, [this](const QString& id){showCircleManager();if(circleManager_.isVisible())circleManager_.selectProfile(id);});
    connect(&workflow_,&WorkflowWindow::definitionBackupFailed,this,[this](const QString& message){
        log("DEFINITION_BACKUP_ERROR "+message);
    });
    workflow_.setSaveHandler([this](const Document& draft,QString& error){
        if(draft!=document_){
            error=QStringLiteral("动作更改未应用，请检查快捷键是否冲突。");
            return false;
        }
        if(save())return true;
        error=QStringLiteral("配置写入失败，修改仍在内存中。请检查文件大小和目录写入权限。");
        return false;
    });
    connect(&workflow_,&WorkflowWindow::floatActionRequested,this,[this](const QString& id,const QPoint& point){
        QString error;
        if(!busy() && !floatAction(id,point,true,error,floatingProcess(),true))
            workflow_.statusBar()->showMessage(error);
    });
    connect(&workflow_, &WorkflowWindow::documentEdited, this, [this](const Document& doc) { updateDocument(doc, &workflow_); });
    connect(&editor_, &EditorWindow::workflowRequested, this, &Controller::showWorkflow);
    connect(&workflow_, &WorkflowWindow::runRequested, this, &Controller::runWorkflow);
    connect(&workflow_, &WorkflowWindow::autoDebugRequested, this,&Controller::toggleAutoDebug);
    connect(&workflow_, &WorkflowWindow::preparedRunRequested, this,[this](const QString& id,bool debug){
        const auto foreground=platform::foregroundWindow();
        target_=platform::isExternalWindow(foreground)?foreground:0;
        runWorkflow(id,debug);
    });
    connect(&workflow_, &WorkflowWindow::selectionRunRequested, this,&Controller::runWorkflowSelection);
    connect(&workflow_, &WorkflowWindow::preparedSelectionRunRequested, this,[this](const QString& id,const QVector<Step>& steps,const QString& scope,const QVariantMap& values,bool debug,const QStringList& locations){
        const auto foreground=platform::foregroundWindow();
        target_=platform::isExternalWindow(foreground)?foreground:0;
        runWorkflowSelection(id,steps,scope,values,debug,locations);
    });
    connect(&workflow_, &WorkflowWindow::continueRequested, &runner_, &ActionRunner::resume);
    connect(&workflow_, &WorkflowWindow::stepRequested, &runner_, &ActionRunner::stepOnce);
    connect(&workflow_, &WorkflowWindow::stepOverRequested, &runner_, &ActionRunner::stepOver);
    connect(&workflow_, &WorkflowWindow::stepOutRequested, &runner_, &ActionRunner::stepOut);
    connect(&workflow_, &WorkflowWindow::runToCursorRequested, this, [this](const QString& location){
        if(runner_.busy()){
            runner_.runToLocation(location);
        }
    });
    connect(&workflow_, &WorkflowWindow::breakpointsChanged, &runner_, &ActionRunner::setBreakpoints);
    connect(&workflow_, &WorkflowWindow::cancelRequested, this, &Controller::cancelExecution);
    connect(&runner_, &ActionRunner::debugPaused, this, [this](const QString& location,const QVariantMap& values){workflow_.setDebugState(location,values,runner_.activeScope(),runner_.callStack());});
    connect(&runner_, &ActionRunner::variablesChanged, this, [this](const QVariantMap& values){workflow_.setRuntimeValues(values,runner_.activeScope());});
    connect(&runner_, &ActionRunner::adornmentChanged,&palette_,&PaletteWindow::setAdornment);
    connect(&editor_, &EditorWindow::hotkeyRequested, this, &Controller::changeHotkey);
    connect(&editor_, &EditorWindow::showPaletteRequested, this, &Controller::showPalette);
    connect(&editor_, &EditorWindow::guideRequested, this, &Controller::showGuide);
    connect(&editor_, &EditorWindow::configFolderRequested, this, [this] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(store_.filePath()).absolutePath()));
    });
    connect(&editor_, &EditorWindow::runRequested, this, &Controller::run);
    connect(&palette_, &PaletteWindow::runRequested, this, &Controller::run);
    connect(&palette_, &PaletteWindow::runWithParametersRequested, this, [this](const QString& id, const QString& parameters){
        runWithParameters(id, parameters, false, false);
    });
    connect(&palette_, &PaletteWindow::debugRunRequested, this,[this](const QString& id){runWithParameters(id,{},true,false);});
    connect(&palette_,&PaletteWindow::debugWithParametersRequested,this,[this](const QString& id,const QString& parameters){
        runWithParameters(id,parameters,true,false);
    });
    connect(&palette_, &PaletteWindow::autoDebugRequested, this,&Controller::toggleAutoDebug);
    connect(&palette_, &PaletteWindow::editRequested, this, &Controller::showEditor);
    connect(&palette_, &PaletteWindow::manageRequested, this, &Controller::showManager);
    connect(&palette_,&PaletteWindow::blockApplicationRequested,this,[this]{
        const auto name=palette_.blockableApplication();
        if(!palette_.isVisible() || name.isEmpty() || !document_.panel.showSceneHint)return;
        auto names=triggerProcessNames(document_.panel.blockedApplications);
        if(names.contains(name))return;
        names.append(name);
        auto next=document_;
        next.panel.blockedApplications=names.join(';');
        if(next.panel.blockedApplications.size()>4096 ||
           (settings_.isVisible() && !settings_.canAppendBlockedApplication(name))){
            status(QStringLiteral("黑名单最多 4096 字符，请先移除部分程序。"));
            return;
        }
        QString error;
        if(!store_.save(next,error)){
            status(QStringLiteral("未能加入黑名单：%1").arg(error));
            return;
        }
        if(settings_.isVisible())settings_.mergeBlockedApplication(name,next.panel.blockedApplications);
        updateDocument(next,nullptr,true);
        palette_.hide();
        status(QStringLiteral("已将 %1 加入黑名单，可在设置中移除。").arg(name));
    });
    connect(&palette_, &PaletteWindow::settingsRequested, this, &Controller::showSettings);
    connect(&palette_, &PaletteWindow::guideRequested, this, &Controller::showGuide);
    using Section=SettingsWindow::Section;
    const auto openSection=[this](Section section) {
        showSettings();
        return settings_.openSection(section);
    };
    connect(&palette_,&PaletteWindow::extendedHotkeysRequested,this,[openSection]{ openSection(Section::ExtendedHotkeys); });
    connect(&palette_,&PaletteWindow::textCommandsRequested,this,[openSection]{ openSection(Section::TextCommands); });
    connect(&palette_,&PaletteWindow::syncHistoryRequested,this,[openSection]{ openSection(Section::SyncHistory); });
    connect(&palette_,&PaletteWindow::recycleBinRequested,this,[openSection]{ openSection(Section::RecycleBin); });
    connect(&palette_,&PaletteWindow::aboutRequested,this,[openSection]{ openSection(Section::About); });
    connect(&palette_,&PaletteWindow::dataFolderRequested,&settings_,&SettingsWindow::openDataRequested);
    connect(&palette_,&PaletteWindow::checkUpdatesRequested,this,&Controller::checkUpdatesNow);
    connect(&palette_,&PaletteWindow::circleManagerRequested,this,&Controller::showCircleManager);
    connect(&palette_,&PaletteWindow::gestureManagerRequested,this,&Controller::showGestureManager);
    connect(&palette_,&PaletteWindow::syncNowRequested,this,[this,openSection] {
        if (syncing_) return;
        if (settings_.isVisible() && !settings_.apply()) return;
        if (document_.panel.syncFolder.trimmed().isEmpty()) {
            if (!openSection(Section::SyncFolder)) return;
            settings_.setMaintenanceStatus(QStringLiteral("请先选择同步目录。"));
            return;
        }
        emit settings_.syncFolderNowRequested(document_.panel.syncFolder);
    });
    connect(&palette_,&PaletteWindow::keyboardStatusRequested,this,&Controller::showKeyboardStatus);
    connect(&palette_,&PaletteWindow::resetTextNotesRequested,this,&Controller::resetTextNotes);
    connect(&palette_,&PaletteWindow::exportActionListRequested,this,[this] {
        if (!palette_.pinned()) palette_.hide();
        auto* picker=new QFileDialog(&editor_,QStringLiteral("导出动作列表"));
        picker->setObjectName("panelCsvDialog");
        picker->setAttribute(Qt::WA_DeleteOnClose);
        picker->setAcceptMode(QFileDialog::AcceptSave);
        picker->setNameFilter(QStringLiteral("CSV 文件 (*.csv)"));
        picker->setDefaultSuffix("csv");
        picker->selectFile(QStringLiteral("ActionPanel-动作列表.csv"));
        connect(picker,&QFileDialog::fileSelected,this,[this](const QString& path) {
            QString error;
            if (!path.endsWith(".csv",Qt::CaseInsensitive)) error=QStringLiteral("请选择扩展名为 .csv 的文件。");
            else if (exportActionListCsv(document_,path,error)) {
                status(QStringLiteral("已导出 %1 个动作至 %2").arg(document_.actions.size()).arg(path));
                return;
            }
            QMessageBox::warning(&editor_,QStringLiteral("导出动作列表失败"),error);
        });
        picker->open();
    });
    connect(&palette_, &PaletteWindow::actionHotkeyRequested, this,[this](const QString& id){showSettings();settings_.selectActionHotkey(id);});
    connect(&palette_, &PaletteWindow::actionDataRequested,this,&Controller::manageActionData);
    connect(&palette_, &PaletteWindow::quitRequested, this, &Controller::shutdown);
    connect(&palette_, &PaletteWindow::editActionRequested, this, &Controller::editAction);
    connect(&manager_, &ProfileManager::editActionRequested, this, &Controller::editAction);
    connect(&circleManager_, &CircleManager::editActionRequested, this, &Controller::editAction);
    connect(&palette_, &PaletteWindow::newActionRequested, this, [this](const QString& pageId, int slot) {
        if (busy() || quitting_ || document_.actions.size() >= 1000 || slot < 0 || slot >= PageSlots || !findPage(document_, pageId)) return;
        const auto action=newWorkflowAction(document_,pageId);
        auto next = document_; next.actions.append(action); findPage(next, pageId)->actionIds[slot] = action.id;
        updateDocument(next, nullptr); showWorkflow(action.id);
    });
    connect(&palette_,&PaletteWindow::newBasicActionRequested,this,[this](const QString& pageId,int slot,StepType type){
        createBasicAction(pageId,slot,type);
    });
    connect(&palette_,&PaletteWindow::newBasicChoiceRequested,this,[this](const QString& pageId,int slot){
        createBasicAction(pageId,slot,std::nullopt);
    });
    connect(&palette_, &PaletteWindow::cancelRequested, this, &Controller::cancelExecution);
    connect(&editor_, &EditorWindow::cancelRequested, this, &Controller::cancelExecution);
    connect(&hotkeys_, &HotkeyBindings::activated, this, [this](const QString& id) {
        const auto foreground=platform::foregroundWindow();
        if(id.isEmpty()){log("HOTKEY");triggerPanel(false,foreground);return;}
        if(id==QStringLiteral("__quick_capture_legacy__")){startQuickCapture(foreground);return;}
        if(id==QStringLiteral("__super_search__")){showSuperSearch();return;}
        if(id=="__stop_actions__"){
            hotkeyRelease_.cancel();
            pendingHotkeyTarget_=0;
            const QScopedValueRollback<bool> guard(stoppingFromWorkflow_,true);
            cancelExecution();
            return;
        }
        if(id=="__pause__"){if(pauseAction_)pauseAction_->toggle();return;}
        if(id=="__settings__"){showSettings();return;}
        if(id=="__close_buttons__"){
            QString error;
            if(!closeFloatButtons(error))status(error);
            return;
        }
        if(id=="__run_last__"){
            if(busy() || quitting_)return;
            if(!findAction(document_,lastAction_.id)){status(QStringLiteral("尚无可再次运行的动作。"));return;}
            pendingHotkeyTarget_=foreground;
            hotkeyRelease_.request(id);
            return;
        }
        if(id=="__text_float__"){
            if(textFloatAction_)textFloatAction_->trigger();
            return;
        }
        if(id=="__dashboard__"){
            if(palette_.dismissDashboard())return;
            ApplicationControlRequest request;
            request.mode=ApplicationControlRequest::Mode::Dashboard;
            request.target=foreground;
            ApplicationControlResult result;
            QString error;
            if(!controlApplication(request,result,error))status(error);
            return;
        }
        const auto targets=actionHotkeyTargets(document_);const auto entry=targets.constFind(id);
        if(entry==targets.cend()||!hotkeys_.bindings().contains(id)||!hotkeyAllowed(entry->binding,platform::processName(foreground)))return;
        const auto binding=entry->binding;const auto actionId=entry->actionId;
        hotkeyRelease_.cancel();pendingHotkeyTarget_=0;
        if(busy()){status(QStringLiteral("已有动作正在运行，可等待完成或取消。"));return;}
        if(binding.waitForRelease){pendingHotkeyTarget_=foreground;hotkeyRelease_.request(id);log("HOTKEY_WAIT "+id);return;}
        if(platform::isExternalWindow(foreground))target_=foreground;
        log("ACTION_HOTKEY "+id);runWithParameters(actionId,binding.parameters);
    });
    connect(&hotkeyRelease_,&HotkeyReleaseWait::ready,this,[this](const QString& id){
        const auto foreground=platform::foregroundWindow();const auto expected=pendingHotkeyTarget_;pendingHotkeyTarget_=0;const auto targets=actionHotkeyTargets(document_);const auto entry=targets.constFind(id);
        if(id=="__run_last__"){
            if(quitting_ || busy() || foreground!=expected || !hotkeys_.bindings().contains(id))return;
            const auto previous=lastAction_;
            if(!findAction(document_,previous.id)){status(QStringLiteral("尚无可再次运行的动作。"));return;}
            target_=platform::isExternalWindow(foreground) ? foreground : 0;
            QString error;
            if(!startAction(previous.id,previous.parameters,false,error))status(error);
            return;
        }
        if(quitting_||busy()||foreground!=expected||entry==targets.cend()||!hotkeys_.bindings().contains(id)||
            !hotkeyAllowed(entry->binding,platform::processName(foreground))){log("HOTKEY_WAIT_CANCEL "+id);return;}
        if(platform::isExternalWindow(foreground))target_=foreground;
        log("ACTION_HOTKEY "+id);runWithParameters(entry->actionId,entry->binding.parameters);
    });
    connect(&trigger_, &PanelTrigger::activated, this, &Controller::triggerPanel);
    connect(&trigger_,&PanelTrigger::panelButtonReleased,this,[this](quint64 press,const QPoint& physical){
        if(quitting_ || !palette_.isVisible() || trigger_.isPaused())return;
        POINT point{physical.x(),physical.y()};
        const auto hwnd=reinterpret_cast<HWND>(palette_.internalWinId());
        if(!hwnd || GetAncestor(WindowFromPoint(point),GA_ROOT)!=hwnd || !ScreenToClient(hwnd,&point))return;
        const auto scale=palette_.devicePixelRatioF();
        palette_.releaseOnAction(press,QPoint(int(point.x/scale),int(point.y/scale)));
    });
    trigger_.setMouseTestArea([this](POINT point){
        if(!settings_.isVisible())return false;
        const auto hwnd=reinterpret_cast<HWND>(settings_.internalWinId());
        if(!hwnd || GetAncestor(WindowFromPoint(point),GA_ROOT)!=hwnd || !ScreenToClient(hwnd,&point))return false;
        const auto scale=settings_.devicePixelRatioF();
        const auto* hit=settings_.childAt(int(point.x/scale),int(point.y/scale));
        return hit && hit->objectName()=="settingsMouseTestArea";
    });
    trigger_.setFloatingWindowTest([this](quintptr native){
        for(const auto& window:std::as_const(floatingWindows_)){
            if(!window || !window->isVisible() || window->internalWinId()!=native)continue;
            return window->config().kind==FloatingKind::ActionButton || window->config().kind==FloatingKind::ActionGrid;
        }
        return false;
    });
    trigger_.setSearchWindowProvider([this]() -> quintptr {
        return superSearch_.isVisible() ? superSearch_.internalWinId() : 0;
    });
    trigger_.setPanelWindowProvider([this]() -> quintptr {
        // Changing the pin state can recreate the native window.
        return palette_.isVisible()?palette_.internalWinId():0;
    });
    trigger_.setCircleEligibility([this](quintptr target,const QString& surface){
        return !quitting_&&!settings_.isVisible()&&!circleManager_.isVisible()
            &&circleEnabled(document_,circleProfileForContext(document_,platform::processName(target),surface));
    });
    connect(&trigger_,&PanelTrigger::circleStarted,this,[this](const QPoint& point,quintptr target,const QString& surface){
        const auto profile=circleProfileForContext(document_,platform::processName(target),surface);
        if(busy()||!circle_.presentAt(point,profile)){trigger_.finishCircle();return;}
        target_=target;
    });
    connect(&trigger_,&PanelTrigger::circleMoved,&circle_,&CircleWindow::track);
    connect(&trigger_,&PanelTrigger::circleReleased,this,[this](const QPoint& point,bool menu,bool debug){circle_.track(point);circle_.release(menu,debug);});
    connect(&trigger_,&PanelTrigger::circleInput,this,[this](const QString& input){circle_.track(QCursor::pos());circle_.trigger(input);});
    connect(&trigger_,&PanelTrigger::circleCancelled,&circle_,&CircleWindow::cancel);
    connect(&circle_,&CircleWindow::dismissed,&trigger_,&PanelTrigger::finishCircle);
    trigger_.setGestureEligibility([this](quintptr target,const QString& surface){
        if(quitting_||settings_.isVisible()||circleManager_.isVisible())return false;
        return gestureEnabled(document_,circleProfileForContext(document_,platform::processName(target),surface));
    });
    trigger_.setGestureProfileResolver([this](quintptr target,const QString& surface){
        return circleProfileForContext(document_, platform::processName(target), surface);
    });
    connect(&trigger_,&PanelTrigger::gestureStarted,this,[this](const QPoint& point,quintptr target,const QString& surface){
        const auto profile=circleProfileForContext(document_,platform::processName(target),surface);
        if(busy()||!gestureEnabled(document_,profile)){trigger_.finishGesture();return;}
        if(document_.gestureSettings.activateWindow && platform::isExternalWindow(target))
            platform::restoreWindow(target);
        target_=target;gesture_.begin(point,profile);
    });
    connect(&trigger_,&PanelTrigger::gestureStartedForProfile,this,[this](const QPoint& point,quintptr target,const QString& surface,const QString& configuredProfile){
        const auto profile=configuredProfile.isEmpty() ? circleProfileForContext(document_,platform::processName(target),surface) : configuredProfile;
        if(busy()||!gestureEnabled(document_,profile)){trigger_.finishGesture();return;}
        if(document_.gestureSettings.activateWindow && platform::isExternalWindow(target))
            platform::restoreWindow(target);
        target_=target;gesture_.begin(point,profile);
    });
    connect(&trigger_,&PanelTrigger::gestureMoved,&gesture_,&GestureWindow::track);
    connect(&trigger_,&PanelTrigger::gestureInput,&gesture_,&GestureWindow::input);
    connect(&trigger_,&PanelTrigger::gestureReleased,&gesture_,&GestureWindow::release);
    connect(&trigger_,&PanelTrigger::gestureCancelled,&gesture_,&GestureWindow::cancel);
    connect(&gesture_,&GestureWindow::dismissed,&trigger_,&PanelTrigger::finishGesture);
    connect(&gesture_,&GestureWindow::runRequested,this,[this](const QString& id,const QString& parameters){runWithParameters(id,parameters,false,false);});
    connect(&gesture_,&GestureWindow::quickActionRequested,this,&Controller::runQuickAction);
    connect(&circle_,&CircleWindow::runRequested,this,[this](const QString& id,const QString& parameters,bool debug){runWithParameters(id,parameters,debug,false);});
    connect(&circle_,&CircleWindow::quickActionRequested,this,&Controller::runQuickAction);
    connect(&trigger_, &PanelTrigger::leftButtonAssistActionTriggered, this,
            [this](const QuickAction& action, quintptr target) {
        if (quitting_ || busy() || platform::selectionCaptureInProgress()
            || !platform::isExternalWindow(target) || !platform::isForeground(target)) return;
        target_ = target;
        if (action.type == QuickActionType::Action) {
            runWithParameters(action.content, action.parameters, false, false);
            return;
        }
        runQuickAction(action);
    });
    connect(&quickRunner_,&QuickActionRunner::applicationOperationRequested,this,
            [this](const QuickAction& action,quint64 requestId){
        QString error;
        bool deferred=false;
        const bool success=runApplicationOperation(action,requestId,error,deferred);
        if(deferred)return;
        const auto message=success?QStringLiteral("快速操作已完成。"):error;
        quickRunner_.finishApplicationOperation(requestId,success,message);
        log(QStringLiteral("QUICK_OPERATION %1 %2").arg(success?"OK":"STOP",action.content));
    });
    connect(&quickRunner_,&QuickActionRunner::hintRequested,this,[](const QString& message){
        QToolTip::showText(QCursor::pos(),message,nullptr,{},1600);
    });
    connect(&quickRunner_,&QuickActionRunner::finished,this,[this](bool success,const QString& message){
        setBusy(busy());status(message);log((success?"QUICK_OK ":"QUICK_STOP ")+message);
    });
    connect(&circle_,&CircleWindow::actionMenuRequested,&palette_,&PaletteWindow::showActionMenu);
    runner_.setApplicationControlHandler([this](const ApplicationControlRequest& request,ApplicationControlResult& result,QString& error) {
        return controlApplication(request,result,error);
    });
    runner_.setPageLoader([this](const QString& id, QString& error) { return palette_.loadPage(id, error); });
    contextTimer_.setInterval(200);
    hotkeyContextTimer_.setInterval(50);
    connect(&hotkeyContextTimer_,&QTimer::timeout,this,&Controller::refreshHotkeys);
    connect(&contextTimer_, &QTimer::timeout, this, [this] {
        if(textFloat_.isVisible() && !platform::isForeground(textFloatTarget_))textFloat_.hide();
        if (!palette_.isVisible()) return;
        const auto foreground = platform::foregroundWindow();
        if (foreground != target_ && platform::isExternalWindow(foreground)) {
            target_ = foreground;
            refreshPaletteContext();
        }
    });
    connect(&runner_, &ActionRunner::progress, this, [this](int step, int total, const QString& text) {
        status(QStringLiteral("运行中 %1/%2 · %3").arg(step).arg(total).arg(text));
    });
    connect(&runner_, &ActionRunner::networkProgress, this,
            [this](int step, int total, const QString& label, qint64 bytes, qint64 length, int branch) {
        if (!networkProgress_) {
            auto* window = new TransferWindow(&editor_);
            networkProgress_ = window;
            connect(window, &QDialog::rejected, this, [this, window] {
                if (networkProgress_ == window) runner_.cancel();
            });
        }
        const auto summary = networkProgress_->updateTransfer(branch, label, bytes, length);
        status(QStringLiteral("运行中 %1/%2 · %3").arg(step).arg(total).arg(summary));
    });
    const auto hideTransfer = [this](int branch) {
        auto* window = networkProgress_.data();
        if (!window || (branch >= 0 && !window->removeTransfer(branch))) return;
        networkProgress_.clear();
        window->hide();
        window->deleteLater();
    };
    connect(&runner_, &ActionRunner::networkProgressEnded, this, hideTransfer);
    connect(&runner_, &ActionRunner::finished, this, [this, hideTransfer](bool success, const QString& message) {
        // Publish the completed invocation before callbacks can start another run.
        auto completed=std::exchange(pendingAction_,{});
        if(success && !completed.id.isEmpty())lastAction_=std::move(completed);
        hideTransfer(-1);
        setBusy(busy());
        status(message); log((success ? "OK " : "STOP ") + message);
        saveDebugLog(runner_.debugLog());
        const bool external=externalRun_;externalRun_=false;
        const bool stopped=stoppingFromWorkflow_ || runner_.stoppedByPeer();
        auto completion=std::move(externalCompletion_);externalCompletion_={};
        const auto actionId=std::exchange(externalActionId_,{});
        if(completion)completion({true,actionId,success?QString():message,true,success,runner_.returnValue(),false});
        if (quitting_) return;
        if (!success&&!external&&!stopped) { palette_.present(); QMessageBox::warning(&palette_, QStringLiteral("动作未完成"), message); }
        else if (success&&tray_.isVisible()) tray_.showMessage("ActionPanel", message, QSystemTrayIcon::Information, 1800);
    });

    // Wire AutomationTriggerEngine
    connect(&automation_, &AutomationTriggerEngine::actionTriggered, this,
            [this](const QString& actionId, const QString& parameters, const QString& reason) {
        if (quitting_ || busy() || !findAction(document_, actionId)) return;
        QString err;
        log(QStringLiteral("AUTO_TRIGGER %1 (%2)").arg(actionId, reason));
        if (!startAction(actionId, parameters, false, err, false))
            status(err);
    });
    connect(QApplication::clipboard(), &QClipboard::dataChanged, this, [this] {
        if (quitting_ || platform::selectionCaptureInProgress()) return;
        const auto& triggers = automation_.config().autoTriggers;
        bool hasClipRule = false;
        for (const auto& t : triggers)
            if (t.enabled && t.kind == AutoTriggerKind::ClipboardChanged) { hasClipRule = true; break; }
        if (!hasClipRule) return;
        automation_.evaluateClipboardChanged(QApplication::clipboard()->text());
    });

    // Wire SettingsWindow automation, floating windows & maintenance actions
    connect(&settings_, &SettingsWindow::automationConfigChanged, this, [this](const AutomationTriggerConfig& cfg) {
        QString error;
        if (!saveAutomationConfig(cfg, error)) {
            settings_.setAutomationStatus(QStringLiteral("自动化规则保存失败：%1").arg(error));
            return;
        }
        automation_.setConfig(cfg);
        refreshAutomationKeyboard();
        if (superSearch_.isVisible()) superSearch_.setDocument(document_);
        bool needSched = false;
        for (const auto& t : cfg.autoTriggers)
            if (t.enabled && (t.kind == AutoTriggerKind::Interval || t.kind == AutoTriggerKind::DailyTime
                              || t.kind == AutoTriggerKind::FileModified || t.kind == AutoTriggerKind::ProcessStarted
                              || t.kind == AutoTriggerKind::ProcessExited || t.kind == AutoTriggerKind::NetworkConnected
                              || t.kind == AutoTriggerKind::NetworkDisconnected)) { needSched = true; break; }
        if (needSched) automation_.startScheduler(); else automation_.stopScheduler();
        settings_.setAutomationStatus(QStringLiteral("自动化触发规则已保存并生效"));
        status(QStringLiteral("自动化触发规则已更新"));
    });
    connect(&settings_, &SettingsWindow::floatingConfigsChanged, this, [this](const QVector<FloatingWidgetConfig>& cfgs) {
        auto next=cfgs;
        pruneFloatingLinks(next);
        if (!saveFloatingConfigs(next)) return;
        dormantFloatingIds_.clear();
        floatingConfigs_ = next;
        settings_.setFloatingConfigs(next);
        rebuildFloatingWindows();
        settings_.setMaintenanceStatus(QStringLiteral("悬浮窗配置已保存并生效"));
        status(QStringLiteral("悬浮窗配置已更新"));
    });
    connect(&settings_, &SettingsWindow::autoStartToggled, this, [this](bool enabled) {
        QString err;
        if (!StartupManager::setAutoStartEnabled(QStringLiteral("ActionPanel"), QCoreApplication::applicationFilePath(),
                                                 enabled, err, startupRegSubKey_)) {
            settings_.setAutoStartChecked(StartupManager::isAutoStartEnabled(QStringLiteral("ActionPanel"), startupRegSubKey_));
            settings_.setMaintenanceStatus(QStringLiteral("开机启动设置失败：%1").arg(err));
        } else {
            settings_.setMaintenanceStatus(enabled ? QStringLiteral("已开启开机自动启动") : QStringLiteral("已关闭开机自动启动"));
        }
    });
    connect(&settings_, &SettingsWindow::createBackupRequested, this, [this] {
        if (dirty_ && !save()) return;
        QString outPath, err;
        const QString dir = QFileInfo(store_.filePath()).absolutePath() + QStringLiteral("/backups");
        if (BackupManager::createBackup(store_.filePath(), dir, QStringLiteral("manual"), outPath, err)) {
            refreshMaintenanceViews();
            settings_.setMaintenanceStatus(QStringLiteral("已创建配置备份：%1").arg(QFileInfo(outPath).fileName()));
            log(QStringLiteral("BACKUP_CREATE %1").arg(outPath));
        } else {
            settings_.setMaintenanceStatus(QStringLiteral("备份失败：%1").arg(err));
        }
    });
    connect(&settings_, &SettingsWindow::restoreBackupRequested, this, [this](const QString& backupPath) {
        QString err;
        if (!BackupManager::restoreBackup(backupPath, store_.filePath(), err)) {
            settings_.setMaintenanceStatus(QStringLiteral("恢复备份失败：%1").arg(err));
            return;
        }
        Document reloaded;
        if (!store_.load(reloaded, err)) {
            settings_.setMaintenanceStatus(QStringLiteral("重新加载配置失败：%1").arg(err));
            return;
        }
        updateDocument(reloaded, nullptr, true);
        settings_.refreshSettings(reloaded.panel, reloaded.hotkey);
        refreshMaintenanceViews();
        settings_.setMaintenanceStatus(QStringLiteral("已恢复配置备份：%1").arg(QFileInfo(backupPath).fileName()));
        log(QStringLiteral("BACKUP_RESTORE %1").arg(backupPath));
    });
    connect(&settings_, &SettingsWindow::exportPackageRequested, this, [this] {
        const QString path = QFileDialog::getSaveFileName(&settings_, QStringLiteral("导出动作包"),
            QFileInfo(store_.filePath()).absolutePath() + QStringLiteral("/actions.apkg.json"),
            QStringLiteral("ActionPanel 动作包 (*.apkg.json);;JSON (*.json)"));
        if (path.isEmpty()) return;
        QString err;
        if (exportActionsToPackage(path, err))
            settings_.setMaintenanceStatus(QStringLiteral("已导出动作包：%1").arg(QFileInfo(path).fileName()));
        else
            settings_.setMaintenanceStatus(QStringLiteral("导出动作包失败：%1").arg(err));
    });
    connect(&settings_, &SettingsWindow::importPackageRequested, this, [this] {
        const QString path = QFileDialog::getOpenFileName(&settings_, QStringLiteral("导入动作包"),
            QFileInfo(store_.filePath()).absolutePath(),
            QStringLiteral("ActionPanel 动作包 (*.apkg.json);;JSON (*.json)"));
        if (path.isEmpty()) return;
        QStringList imported; QString err;
        if (importActionsFromPackage(path, PackageConflictPolicy::Rename, imported, err))
            settings_.setMaintenanceStatus(QStringLiteral("已导入 %1 个动作").arg(imported.size()));
        else
            settings_.setMaintenanceStatus(QStringLiteral("导入动作包失败：%1").arg(err));
    });
    connect(&settings_, &SettingsWindow::restoreRecycledRequested, this, [this](const QString& entryPath) {
        auto next = document_;
        QString restoredId, err;
        if (!ActionRecycleBin::restoreRecycled(entryPath, next, restoredId, err)) {
            settings_.setMaintenanceStatus(QStringLiteral("恢复动作失败：%1").arg(err));
            return;
        }
        placeInGlobal(next, restoredId);
        updateDocument(next, nullptr);
        refreshMaintenanceViews();
        settings_.setMaintenanceStatus(QStringLiteral("已从回收站恢复动作：%1").arg(restoredId));
    });
    connect(&settings_, &SettingsWindow::purgeRecycleRequested, this, [this] {
        QString err;
        const QString dir = QFileInfo(store_.filePath()).absolutePath() + QStringLiteral("/recycle");
        if (ActionRecycleBin::purgeAll(dir, err)) {
            refreshMaintenanceViews();
            settings_.setMaintenanceStatus(QStringLiteral("回收站已清空"));
        } else {
            settings_.setMaintenanceStatus(QStringLiteral("清空回收站失败：%1").arg(err));
        }
    });
    connect(&trigger_, &PanelTrigger::globalKeyTapped, this, [this](const QString& key, qint64 ts, quintptr target) {
        if (quitting_ || applicationBlocked(document_.panel,target,true))return;
        ExtendedHotkeyRule rule;
        automation_.feedKeyTap(key, ts, platform::processName(target), rule);
    });
    connect(&trigger_, &PanelTrigger::globalKeyHeld, this, [this](const QString& key, int heldMs, quintptr target) {
        if (quitting_ || applicationBlocked(document_.panel,target,true))return;
        ExtendedHotkeyRule rule;
        automation_.feedKeyHold(key, heldMs, platform::processName(target), rule);
    });
    connect(&textFloat_,&TextFloatWindow::modeChanged,&trigger_,&PanelTrigger::setTextFloatMode);
    connect(&textFloat_,&TextFloatWindow::saveFailed,this,&Controller::status);
    connect(&textFloat_,&TextFloatWindow::disabled,this,[this]{
        QString error;
        if(!enableTextFloat(false,error))status(error);
    });
    connect(&palette_,&PaletteWindow::floatActionRequested,this,[this](const QString& id,const QPoint& point,const QString& process,const QString& sourcePageId){
        QString error;
        if(busy())return;
        if(!floatAction(id,point,true,error,process,true,sourcePageId))status(error);
        else if(!palette_.pinned())palette_.hide();
    });
    connect(&palette_,&PaletteWindow::floatPageRequested,this,[this](const QString& id,const QPoint& point,const QString& process){
        QString error;
        if(busy())return;
        if(!floatPage(id,point,process,error))status(error);
        else if(!palette_.pinned())palette_.hide();
    });
    connect(&palette_,&PaletteWindow::addTextPageRequested,this,[this](const QString& id){
        if(textFloat_.addPage(id))status(QStringLiteral("已添加到文本悬浮窗，可从托盘开启。"));
    });
    connect(&palette_,&PaletteWindow::textPagesChanged,&textFloat_,&QWidget::hide);
    connect(&trigger_,&PanelTrigger::dismissTextFloatRequested,&textFloat_,&QWidget::hide);
    connect(&trigger_,&PanelTrigger::textFloatRequested,this,[this](const QPoint& pos,quintptr target){
        if(!textFloatAction_ || !textFloatAction_->isChecked() || quitting_ || busy() || trigger_.isPaused()
           || !platform::isExternalWindow(target) || !platform::isForeground(target))return;
        selectionAssist_.hide();
        textFloatTarget_=target;
        textFloat_.present(pos);
    });
    connect(&textFloat_,&TextFloatWindow::runRequested,this,[this](const QString& id){
        if(quitting_ || busy() || trigger_.isPaused() || !platform::isExternalWindow(textFloatTarget_)
           || !platform::isForeground(textFloatTarget_))return;
        target_=textFloatTarget_;
        run(id);
    });
    connect(&trigger_, &PanelTrigger::selectionGestureFinished, this, [this](const QPoint& pos, quintptr target) {
        if (quitting_ || busy()) return;
        textFloat_.hide();
        const auto selected = platform::captureSelectedContent(target, [this](std::function<void()> restore) {
            QTimer::singleShot(1500, this, std::move(restore));
        });
        if (!selected.isEmpty()) {
            target_ = target;
            selectionAssist_.showForSelection(selected, pos);
        }
    });
    connect(&trigger_, &PanelTrigger::leftButtonAssistTriggered, this,
            [this](const QString& command, quintptr target) {
        if (quitting_ || busy() || platform::selectionCaptureInProgress()
            || !platform::isExternalWindow(target) || !platform::isForeground(target)) return;
        if (command == QStringLiteral("Search") || command == QStringLiteral("Run")) {
            const auto selected = platform::captureSelectedContent(target, [this](std::function<void()> restore) {
                QTimer::singleShot(1500, this, std::move(restore));
            });
            const auto text = selectionContentText(selected);
            if (text.isEmpty()) {
                status(command == QStringLiteral("Search")
                    ? QStringLiteral("没有捕获到可搜索的选区。")
                    : QStringLiteral("没有捕获到可运行的选区。"));
                return;
            }
            if (command == QStringLiteral("Search")) {
                QUrl url(QStringLiteral("https://www.bing.com/search"));
                QUrlQuery query;
                query.addQueryItem(QStringLiteral("q"), text);
                url.setQuery(query);
                if (!QDesktopServices::openUrl(url)) status(QStringLiteral("无法打开搜索页面。"));
            } else {
                QString error;
                if (!platform::openTarget(text, error)) status(error);
            }
            return;
        }
        if (command == QStringLiteral("CopyOrPaste")) {
            target_ = target;
            runQuickAction({QuickActionType::Operation, QStringLiteral("operation_copy_or_paste"), {}});
            return;
        }
        QString error;
        if (!platform::sendKeys(target, command, error)) status(error);
    });
    connect(&selectionAssist_, &SelectionAssistPopup::openTargetRequested, this, [this](const QString& t) {
        QString err;
        if (!platform::openTarget(t, err)) status(err);
    });
    connect(&selectionAssist_, &SelectionAssistPopup::revealRequested, this, [this](const QString& t) {
        QString path = t.trimmed();
        const QUrl url(path, QUrl::StrictMode);
        if (url.scheme().compare(QStringLiteral("file"), Qt::CaseInsensitive) == 0)
            path = url.toLocalFile();
        const QFileInfo info(path);
        if (!info.exists()) {
            status(QStringLiteral("文件不存在，无法定位：%1").arg(path));
            return;
        }
        const auto nativePath = QDir::toNativeSeparators(info.absoluteFilePath());
        const QStringList arguments = info.isDir()
            ? QStringList{nativePath}
            : QStringList{QStringLiteral("/select,%1").arg(nativePath)};
        if (!QProcess::startDetached(QStringLiteral("explorer.exe"), arguments))
            status(QStringLiteral("无法打开文件所在位置。"));
    });
    connect(&selectionAssist_, &SelectionAssistPopup::openFilesRequested, this, [this](const QStringList& paths) {
        for (const auto& path : paths) {
            QString err;
            if (!platform::openTarget(path, err)) {
                status(err);
                break;
            }
        }
    });
    connect(&selectionAssist_, &SelectionAssistPopup::revealFilesRequested, this, [this](const QStringList& paths) {
        for (const auto& path : paths) {
            const QFileInfo info(path);
            if (!info.exists()) {
                status(QStringLiteral("文件不存在，无法定位：%1").arg(path));
                continue;
            }
            const auto nativePath = QDir::toNativeSeparators(info.absoluteFilePath());
            const QStringList arguments = info.isDir()
                ? QStringList{nativePath}
                : QStringList{QStringLiteral("/select,%1").arg(nativePath)};
            if (!QProcess::startDetached(QStringLiteral("explorer.exe"), arguments))
                status(QStringLiteral("无法打开文件所在位置。"));
        }
    });
    connect(&selectionAssist_, &SelectionAssistPopup::runPanelRequested, this, &Controller::showPalette);
    const auto clipboard = QApplication::clipboard();
    connect(clipboard, &QClipboard::dataChanged, this, [this, clipboard] {
        if (quitting_) return;
        if (platform::selectionCaptureInProgress()) return;
        const QString proc = platform::processName(platform::foregroundWindow());
        if (clipboardHistory_.recordFromMime(QApplication::clipboard()->mimeData(), proc)) {
            if (clipboardHistoryWindow_ && clipboardHistoryWindow_->isVisible())
                clipboardHistoryWindow_->refreshList();
        }
    });
    connect(&settings_, &SettingsWindow::syncFolderNowRequested, this, &Controller::startFolderSync);
    connect(&settings_, &SettingsWindow::openVaultRequested, this, &Controller::showCredentialVault);
    superSearch_.engine().setSettingsPages(SettingsWindow::searchablePages());
    superSearch_.engine().setTextCommandSource(&automation_,{});
    connect(&superSearch_,&SuperSearchWindow::textCommandRequested,this,&Controller::runSearchTextCommand);
    connect(&superSearch_,&SuperSearchWindow::snippetPasteRequested,this,&Controller::pasteSearchSnippet);
    connect(&superSearch_,&SuperSearchWindow::settingsPageRequested,this,[this](const QString& id) {
        showSettings();
        QString error;
        if (!settings_.selectPageByIdentifier(id,&error)) status(error);
    });
    superSearch_.engine().setUsageFile(store_.filePath()+".search-usage.json");
    superSearch_.setPlacementFile(QFileInfo(store_.filePath()).absolutePath()+"/search-window.json");
    connect(&settings_,&SettingsWindow::resetSuperSearchRequested,&superSearch_,&SuperSearchWindow::resetPlacement);
    connect(&superSearch_,&SuperSearchWindow::searchSettingsRequested,this,[this] {
        showSettings();
        settings_.openSection(SettingsWindow::Section::SuperSearch);
    });
    connect(&superSearch_,&SuperSearchWindow::placementSaveFailed,this,[this](const QString& reason) {
        const auto message = QStringLiteral("搜索框位置未保存 · ")+reason;
        status(message);
        QToolTip::showText(QCursor::pos(),message);
    });
    connect(&settings_, &SettingsWindow::openSuperSearchRequested, this, &Controller::showSuperSearch);
    connect(&settings_, &SettingsWindow::checkUpdatesRequested, this, &Controller::checkUpdatesNow);
    connect(&superSearch_,&SuperSearchWindow::realtimeSearchCancelled,this,[this] {
        searchRequest_ = 0;
        searchRunner_.cancel();
    });
    connect(&searchRunner_,&ActionRunner::finished,this,[this](bool ok,const QString& message) {
        const auto token = std::exchange(searchRequest_,quint64(0));
        if (token && !quitting_)
            superSearch_.setRealtimeResults(token,searchRunner_.returnValue(),ok ? QString() : message);
    });
    connect(&superSearch_,&SuperSearchWindow::realtimeSearchRequested,this,
            [this](const QString& id,const QString& query,quint64 token) {
        const auto* action = findAction(document_,id);
        if (quitting_ || !action || !action->supportsRealtimeSearch) {
            superSearch_.setRealtimeResults(token,{},QStringLiteral("动作已失效"));
            return;
        }
        searchRequest_ = token;
        if (!searchRunner_.startSearch(withPublicSubprograms(document_,*action),searchTarget_,query,runner_) && searchRequest_==token) {
            searchRequest_ = 0;
            superSearch_.setRealtimeResults(token,{},QStringLiteral("搜索动作未启动"));
        }
    });
    connect(&superSearch_,&SuperSearchWindow::realtimeCallbackRequested,this,
            [this](const QString& id,const QString& data) {
        const auto* action = findAction(document_,id);
        if (quitting_ || !action || !action->supportsRealtimeSearch) return;
        ActionExtraContextData context;
        context.trigger = ActionTrigger::SearchResult;
        QString error;
        if (!startAction(id,data,false,error,false,false,context)) status(error);
    });
    connect(&superSearch_,&SuperSearchWindow::realtimeInputRequested,this,
            [this](QuickActionType type,const QString& data) {
        if (quitting_ || busy()) return;
        QString error;
        if (!platform::isExternalWindow(searchTarget_)) error = QStringLiteral("未找到原输入窗口。");
        else if (quickRunner_.startSearchInput(type,data,searchTarget_,error)) { setBusy(true); return; }
        status(error);
        QToolTip::showText(QCursor::pos(),error);
    });
    connect(&superSearch_, &SuperSearchWindow::actionActivated, this, &Controller::run);
    connect(&superSearch_, &SuperSearchWindow::actionParametersRequested, this,
            [this](const QString& id, const QString& parameters) {
        if (!quitting_ && findAction(document_,id)) runWithParameters(id,parameters,false,false);
    });
    connect(&superSearch_, &SuperSearchWindow::floatActionRequested, this, [this](const QString& id, const QPoint& point) {
        QString error;
        const auto process=platform::isExternalWindow(searchTarget_)?platform::processName(searchTarget_):floatingProcess();
        if(!floatAction(id,point,true,error,process))status(error);
    });
    connect(&superSearch_, &SuperSearchWindow::copyResultRequested, this, [this](const QString& val) {
        status(QStringLiteral("已复制计算结果：%1").arg(val));
    });
    connect(&superSearch_, &SuperSearchWindow::revealFileRequested, this, [this](const QString& path) {
        const QFileInfo target(path);
        if (!target.exists()) {
            status(QStringLiteral("目标已不存在，无法定位。"));
            return;
        }
        const auto native=QDir::toNativeSeparators(target.absoluteFilePath()).toStdWString();
        PIDLIST_ABSOLUTE item=nullptr;
        HRESULT hr=SHParseDisplayName(native.c_str(),nullptr,&item,0,nullptr);
        if (SUCCEEDED(hr)) {
            // With a zero child count the shell selects this absolute item in its parent.
            hr=SHOpenFolderAndSelectItems(item,0,nullptr,0);
            CoTaskMemFree(item);
        }
        if (FAILED(hr)) status(QStringLiteral("无法打开目标所在位置。"));
    });
    connect(&superSearch_, &SuperSearchWindow::openTargetRequested, this, [this](const QString& target) {
        QString err;
        if (!platform::openTarget(target, err)) status(err);
    });
    connect(&superSearch_, &SuperSearchWindow::commandActivated, this, [this](const QString& cmd) {
        if (cmd == QStringLiteral("settings")) showSettings();
        else if (cmd == QStringLiteral("clipboard")) showClipboardHistory();
        else if (cmd == QStringLiteral("vault")) showCredentialVault();
        else if (cmd == QStringLiteral("editor")) showEditor();
        else if (cmd == QStringLiteral("profiles")) showManager();
        else if (cmd == QStringLiteral("guide")) showGuide();
        else if (cmd == QStringLiteral("update")) checkUpdatesNow();
        else if (cmd == QStringLiteral("sync")) {
            emit palette_.syncNowRequested();
        } else if (cmd == QStringLiteral("remote")) {
            toggleRemoteDashboard();
        }
    });
    connect(&pushClient_,&PushClient::stateChanged,this,&Controller::refreshPushMenu);
    connect(&palette_,&PaletteWindow::userCenterRequested,this,[this] { showPushProfile(false); });
    connect(&palette_,&PaletteWindow::pushActivationRequested,&pushClient_,&PushClient::requestActivation);
    connect(&palette_,&PaletteWindow::pushToggleRequested,this,[this] {
        if (pushClient_.active()) pushClient_.stop();
        else if (pushProfile_.endpoint.isEmpty()) showPushProfile(true);
        else pushClient_.start(pushProfile_);
    });
    connect(&palette_,&PaletteWindow::pushToolRequested,this,[this] {
        if (pushProfile_.endpoint.isEmpty()) showPushProfile(false);
        else if (!QDesktopServices::openUrl(pushProfile_.toolUrl()))
            status(QStringLiteral("无法打开推送工具网页。"));
    });
    connect(&palette_,&PaletteWindow::phoneConnectionRequested,this,&Controller::showPhoneConnection);
    connect(&settings_,&SettingsWindow::phoneConnectionRequested,this,&Controller::showPhoneConnection);
    connect(&settings_,&SettingsWindow::copyRemoteAddressRequested,this,[this] {
        if (!remoteDashboard_.isRunning()) return;
        QApplication::clipboard()->setText(remoteDashboard_.accessUrl());
        status(QStringLiteral("手机遥控连接地址已复制。"));
    });
    remoteDashboard_.setActionsProvider([this] { return document_.actions; });
    remoteDashboard_.setTriggerCallback([this](const QString& id, const QString& params, QString& err) -> bool {
        if (quitting_ || !findAction(document_, id)) {
            err = QStringLiteral("动作不存在。");
            return false;
        }
        runWithParameters(id, params, false, false);
        return true;
    });
    connect(&updateChecker_, &UpdateChecker::checkFinished, this, [this](bool ok, const UpdateInfo& info, const QString& err) {
        const bool silent = silentUpdateCheck_;
        silentUpdateCheck_ = false;
        if (!ok) {
            if (!silent) {
                status(QStringLiteral("检查更新失败：%1").arg(err));
                QMessageBox::warning(&settings_, QStringLiteral("检查更新失败"), err);
            }
            return;
        }
        if (info.updateAvailable) {
            status(QStringLiteral("发现新版本 %1（当前 %2）").arg(info.latestVersion, info.currentVersion));
            QMessageBox box(QMessageBox::Information, QStringLiteral("发现新版本 %1").arg(info.latestVersion),
                QStringLiteral("当前版本：%1\n最新版本：%2\n\n%3\n\n是否通过镜像源自动下载、校验 SHA-256 并覆盖重启更新？")
                    .arg(info.currentVersion, info.latestVersion, info.releaseNotes.left(400)),
                QMessageBox::NoButton, &settings_);
            auto* autoBtn = box.addButton(QStringLiteral("🚀 镜像下载并自动更新"), QMessageBox::AcceptRole);
            auto* webBtn = box.addButton(QStringLiteral("前往发布页"), QMessageBox::ActionRole);
            box.addButton(QStringLiteral("稍后再说"), QMessageBox::RejectRole);
            box.exec();
            if (box.clickedButton() == autoBtn) {
                startMirrorAutoUpdate(info);
            } else if (box.clickedButton() == webBtn && !info.releaseUrl.isEmpty()) {
                QDesktopServices::openUrl(QUrl(info.releaseUrl));
            }
        } else if (!silent) {
            status(QStringLiteral("当前已是最新版本（%1）").arg(info.currentVersion));
            QMessageBox::information(&settings_, QStringLiteral("检查更新"),
                QStringLiteral("当前已是最新版本（%1）。").arg(info.currentVersion));
        }
    });
    connect(&updateChecker_, &UpdateChecker::downloadProgress, this, [this](qint64 received, qint64 total, const QString& source) {
        if (!updateProgress_) return;
        if (total > 0) {
            updateProgress_->setMaximum(100);
            updateProgress_->setValue(static_cast<int>(std::clamp<qint64>(received * 100 / total, 0, 100)));
            updateProgress_->setLabelText(QStringLiteral("正在通过镜像 [%1] 下载更新包… %2 / %3 MB")
                .arg(source)
                .arg(QString::number(received / 1048576.0, 'f', 2))
                .arg(QString::number(total / 1048576.0, 'f', 2)));
        } else {
            updateProgress_->setMaximum(0);
            updateProgress_->setLabelText(QStringLiteral("正在通过镜像 [%1] 下载更新包… %2 KB")
                .arg(source)
                .arg(received / 1024));
        }
    });
    connect(&updateChecker_, &UpdateChecker::downloadFinished, this, [this](bool ok, const QString& zipPath, const QString& usedUrl, const QString& err) {
        if (updateProgress_) {
            updateProgress_->hide();
            updateProgress_->deleteLater();
            updateProgress_.clear();
        }
        if (!ok) {
            status(QStringLiteral("自动更新失败：%1").arg(err));
            QMessageBox::warning(&settings_, QStringLiteral("自动更新失败"), err);
            return;
        }
        status(QStringLiteral("更新包下载并校验通过（源：%1），正在准备替换并重启…").arg(QUrl(usedUrl).host()));
        if (dirty_) save();
        QString scriptPath, launchErr;
        const QString exePath = QCoreApplication::applicationFilePath();
        const QString installDir = QCoreApplication::applicationDirPath();
        if (!UpdateChecker::createAndLaunchUpdaterScript(zipPath, installDir, exePath, QCoreApplication::applicationPid(), scriptPath, launchErr)) {
            QMessageBox::warning(&settings_, QStringLiteral("启动更新器失败"), launchErr);
            return;
        }
        log("AUTO_UPDATE_LAUNCH " + scriptPath);
        shutdown();
    });
}

bool Controller::initialize(bool editorFirst, bool startHidden, bool settingsFirst)
{
    QString error;
    if (store_.exists()) {
        if (!store_.load(document_, error)) {
            QMessageBox::critical(nullptr, QStringLiteral("配置读取失败"),
                QStringLiteral("%1\n\n%2\n\n原配置已保留。修复或重命名该文件后重新启动。").arg(store_.filePath(), error));
            return false;
        }
    } else {
        document_ = starterDocument();
        if (!store_.save(document_, error)) {
            QMessageBox::critical(nullptr, QStringLiteral("配置创建失败"), error);
            return false;
        }
    }
    savedActions_=document_.actions;
    savedPublicSubprograms_=document_.publicSubprograms;
    workflow_.setModulePreferencesPath(store_.filePath()+".toolbox.json");
    workflow_.setDefinitionDirectories(store_.filePath()+".versions",
        QFileInfo(store_.filePath()).absolutePath()+"/_actionBackups");
    syncHistory_ = FolderSyncManager::history(store_.filePath(), syncHistoryError_);
    refreshSyncHistory();
    editor_.setDocument(document_); palette_.setDocument(document_); manager_.setDocument(document_); gesture_.setDocument(document_);
    circle_.setDocument(document_);circleManager_.setDocument(document_);gestureManager_.setDocument(document_);settings_.setCircleSettings(document_.circle);settings_.setGestureSettings(document_.gestureSettings);
    QMap<QString,ActionAdornment> adornments;QString adornmentError;
    if(AdornmentStore(QFileInfo(store_.filePath()).absolutePath()+"/states").load(adornments,adornmentError))palette_.setAdornments(adornments);
    else log("ADORNMENT_LOAD_ERROR "+adornmentError);
    tray_.setObjectName("actionPanelTray");
    tray_.setParent(this);
    tray_.setIcon(trayIcon(document_.panel.trayIconColor));
    tray_.setToolTip("ActionPanel");
    connect(this,&Controller::startupNoticeRequested,&tray_,[this](const QString& message){
        if(tray_.isVisible() && QSystemTrayIcon::supportsMessages())
            tray_.showMessage("ActionPanel",message,QSystemTrayIcon::Information,2000);
    });
    auto* menu = new QMenu(&editor_);
    menu->addAction(QStringLiteral("打开动作面板"), this, &Controller::showPalette);
    menu->addAction(QStringLiteral("🔎 全局超级搜索"), this, &Controller::showSuperSearch);
    menu->addAction(QStringLiteral("管理动作"), this, &Controller::showEditor);
    menu->addAction(QStringLiteral("场景与动作管理"), this, &Controller::showManager);
    menu->addAction(QStringLiteral("轮盘动作管理"), this, &Controller::showCircleManager);
    menu->addAction(QStringLiteral("快速截图"), this, [this]{startQuickCapture(platform::foregroundWindow());});
    menu->addAction(QStringLiteral("📋 剪贴板历史"), this, &Controller::showClipboardHistory);
    menu->addAction(QStringLiteral("🔐 凭据加密保险箱"), this, &Controller::showCredentialVault);
    textFloatAction_=menu->addAction(QStringLiteral("开启文本悬浮窗"));
    textFloatAction_->setObjectName("trayTextFloat");
    textFloatAction_->setCheckable(true);
    connect(textFloatAction_,&QAction::triggered,this,[this](bool enabled){
        QString error;
        if(!enableTextFloat(enabled,error))status(error);
    });
    auto* selAssistAct = menu->addAction(QStringLiteral("✨ 划词菜单与左键辅助")); selAssistAct->setCheckable(true);
    connect(selAssistAct, &QAction::toggled, &trigger_, &PanelTrigger::setSelectionAssistEnabled);
    remoteAction_ = menu->addAction(QStringLiteral("局域网手机遥控"));
    remoteAction_->setObjectName("trayRemoteToggle");
    remoteAction_->setCheckable(true);
    connect(remoteAction_,&QAction::triggered,this,&Controller::toggleRemoteDashboard);
    menu->addAction(QStringLiteral("连接手机APP"),this,&Controller::showPhoneConnection)
        ->setObjectName("trayPhoneConnection");
    copyRemoteAction_ = menu->addAction(QStringLiteral("复制手机遥控连接地址"));
    copyRemoteAction_->setObjectName("trayRemoteCopy");
    connect(copyRemoteAction_,&QAction::triggered,&settings_,&SettingsWindow::copyRemoteAddressRequested);
    menu->addAction(QStringLiteral("🔄 检查更新"), this, &Controller::checkUpdatesNow);
    menu->addAction(QStringLiteral("📖 使用与配置指南"), this, &Controller::showGuide);
    menu->addAction(QStringLiteral("设置"), this, &Controller::showSettings);
    auto* pause = menu->addAction(QStringLiteral("暂停"));
    pause->setObjectName("trayPause");
    pause->setCheckable(true);
    pause->setToolTip(QStringLiteral("暂停鼠标与轻按 Ctrl 触发"));
    pauseAction_=pause;
    connect(pause, &QAction::toggled, &trigger_, &PanelTrigger::setPaused);
    connect(pause,&QAction::toggled,this,[this,pause](bool paused){
        if(paused)textFloat_.hide();
        pause->setText(paused ? QStringLiteral("恢复") : QStringLiteral("暂停"));
        pause->setToolTip(paused ? QStringLiteral("恢复鼠标与轻按 Ctrl 触发")
                                 : QStringLiteral("暂停鼠标与轻按 Ctrl 触发"));
    });
    menu->addAction(QStringLiteral("键盘状态"),this,&Controller::showKeyboardStatus)
        ->setObjectName("trayKeyboardStatus");
    menu->addAction(QStringLiteral("重置键盘状态"),this,[this]{
        QString error;
        status(resetKeyboard(error) ? QStringLiteral("键盘状态已重置。") : error);
    })->setObjectName("trayResetKeyboard");
    menu->addAction(QStringLiteral("关闭所有悬浮按钮"),this,[this]{
        QString error;
        if(!closeFloatButtons(error))status(error);
    })->setObjectName("trayCloseFloatButtons");
    menu->addAction(QStringLiteral("中止正在运行的动作"), this, &Controller::cancelExecution);
    menu->addSeparator();
    menu->addAction(QStringLiteral("退出 ActionPanel"), this, &Controller::shutdown);
    tray_.setContextMenu(menu);
    connect(&tray_, &QSystemTrayIcon::activated, this, [this,pause](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::DoubleClick) pause->toggle();
        else if (reason == QSystemTrayIcon::Trigger) showPalette();
    });
    if (QSystemTrayIcon::isSystemTrayAvailable()) tray_.show();
    settings_.setActions(document_.actions);refreshHotkeys();hotkeyContextTimer_.start();
    if(hotkeyErrors_.isEmpty())status(QStringLiteral("动作快捷键已按进程范围启用 · 所有修改自动保存在本机"));
    if (!trigger_.apply(document_.panel, document_.circle, document_.gestureSettings, error)) { status(error); log("TRIGGER_ERROR " + error); }
    // A headless palette has a simulated context, independent of the desktop's foreground app.
    if(QGuiApplication::platformName()=="windows")contextTimer_.start();
    loadSidecarConfigs();
    textFloat_.load(QFileInfo(store_.filePath()).absolutePath()+QStringLiteral("/text-float.json"));
    if(!enableTextFloat(document_.panel.textFloatAtStartup,error))status(error);
    clipboardHistory_.loadFromFile(QFileInfo(store_.filePath()).absolutePath() + QStringLiteral("/clipboard-history.json"));
    {
        QString vaultErr;
        vault_.loadFromFile(QFileInfo(store_.filePath()).absolutePath() + QStringLiteral("/vault.dpapi.json"), vaultErr);
        CredentialVault::setActiveVault(&vault_);
    }
    loadActionHistory();
    superSearch_.setDocument(document_);
    applyEnhancedSettings();
    const auto pushPath=store_.filePath()+".push.dpapi";
    if (QFileInfo::exists(pushPath)) {
        QString pushError;
        if (!pushProfile_.load(pushPath,pushError)) status(pushError);
        else if (pushProfile_.autoConnect) pushClient_.start(pushProfile_);
    }
    refreshPushMenu();
    refreshAutomationKeyboard();
    automation_.attachNativeEventWindow(static_cast<quintptr>(palette_.winId()));
    settings_.setDataFolderPath(QFileInfo(store_.filePath()).absolutePath());
    rebuildFloatingWindows();
    refreshMaintenanceViews();
    if (!automation_.config().autoTriggers.isEmpty()) {
        automation_.fireStartupTriggers();
        automation_.startScheduler();
    }
    if (!startHidden || (!tray_.isVisible() && !hotkeys_.bindings().contains(QString()))) {
        activate(editorFirst,settingsFirst);
    }
    if (document_.panel.autoCheckUpdates && QGuiApplication::platformName() != QStringLiteral("offscreen")) {
        QTimer::singleShot(4000, this, [this] {
            if (!quitting_) checkUpdatesSilent();
        });
    }
    if(document_.panel.showStartupNotice){
        QTimer::singleShot(0,this,[this]{
            if(!quitting_ && document_.panel.showStartupNotice)
                emit startupNoticeRequested(hotkeys_.bindings().contains(QString())
                    ? QStringLiteral("启动完成，按 %1 打开动作面板。").arg(document_.hotkey)
                    : QStringLiteral("启动完成，单击托盘图标打开动作面板。"));
        });
    }
    log(QStringLiteral("START %1 · %2").arg(QCoreApplication::applicationVersion(), document_.hotkey));
    return true;
}

void Controller::refreshPaletteContext(const QString& surface)
{
    const auto path=platform::processImagePath(target_);
    palette_.setContext(QFileInfo(path).completeBaseName(),
        surface.isEmpty()?platform::windowSurface(target_):surface,detectBrowserUrl(target_),path);
}

void Controller::showPalette()
{
    const auto foreground = platform::foregroundWindow();
    if (platform::isExternalWindow(foreground)) target_ = foreground;
    refreshPaletteContext();
    palette_.present(document_.panel.keyboardAtCursor);
}
void Controller::manageActionData(const QString& id,bool openFile)
{
    const auto* action=findAction(document_,id);if(!action)return;
    const ActionDataStore data(QFileInfo(store_.filePath()).absolutePath()+"/states");
    if(openFile){
        QString error;if(!runner_.flushActionState(id,error)){status(QStringLiteral("状态保存失败：%1").arg(error));log("STATE_OPEN_FLUSH_ERROR "+error);return;}
        const auto path=data.statePath(id);
        if(!QFileInfo(path).isFile()){status(QStringLiteral("此动作尚无状态文件。"));return;}
        if(!QDesktopServices::openUrl(QUrl::fromLocalFile(path)))status(QStringLiteral("打开动作状态文件失败。"));
        return;
    }
    if(runner_.busy() || searchRunner_.busy()){status(QStringLiteral("动作正在运行，结束后可删除动作数据。"));return;}
    const auto title=action->title;
    if(QMessageBox::question(&palette_,QStringLiteral("删除动作数据"),QStringLiteral("删除“%1”的本地状态、徽标和附加菜单？").arg(title),
        QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
    if(runner_.busy() || searchRunner_.busy()){status(QStringLiteral("动作正在运行，结束后可删除动作数据。"));return;}
    QString error;
    if(runner_.clearActionData(id,error)){palette_.setAdornment(id,{});status(QStringLiteral("“%1”的动作数据已删除").arg(title));log("ACTION_DATA_CLEAR "+id);}
    else{
        QMap<QString,ActionAdornment> adornments;QString ignored;
        if(AdornmentStore(QFileInfo(store_.filePath()).absolutePath()+"/states").load(adornments,ignored))palette_.setAdornments(adornments);
        status(error);log("ACTION_DATA_CLEAR_ERROR "+id+" "+error);
    }
}

void Controller::triggerPanel(bool mouse, platform::Window target, const QString& surface, quint64 press)
{
    if (palette_.isVisible() && palette_.isActiveWindow()) { palette_.hide(); return; }
    if(applicationBlocked(document_.panel,target))return;
    target=platform::panelTriggerTarget(target,mouse,document_.panel.keyboardActivateAtCursor,
        platform::pointedApplicationWindow,platform::restoreWindow);
    if (platform::isExternalWindow(target)) target_ = target;
    refreshPaletteContext(surface);
    palette_.present(mouse || document_.panel.keyboardAtCursor,mouse ? press : 0,
                     mouse ? PaletteWindow::OpenSource::Mouse : PaletteWindow::OpenSource::Keyboard);
}

void Controller::updateDocument(const Document& doc, QObject* source, bool persisted)
{
    const auto next=doc;
    const bool bindingsChanged=hotkeyConfigurationChanged(next,document_);
    if(bindingsChanged&&!persisted){
        QString error,ignored;const auto previousBindings=hotkeys_.bindings();
        QMap<QString,QString> normalized;
        if(!normalizeHotkeyBindings(documentHotkeys(next),normalized,error)||!hotkeys_.apply(eligibleHotkeys(next,platform::processName(platform::foregroundWindow()),applicationBlocked(next.panel,platform::foregroundWindow())),error)||!store_.save(next,error)){
            hotkeys_.apply(previousBindings,ignored);
            // Restore the emitting editor after its current signal handler returns.
            QTimer::singleShot(0,this,[this,error]{editor_.setDocument(document_);palette_.setDocument(document_);manager_.setDocument(document_);workflow_.setDocument(document_);circle_.setDocument(document_);gesture_.setDocument(document_);circleManager_.setDocument(document_);gestureManager_.setDocument(document_);settings_.refreshCircleSettings(document_.circle);settings_.refreshGestureSettings(document_.gestureSettings);status(error);});
            log("HOTKEY_CHANGE_ERROR "+error);return;
        }
    }
    // Archive any deleted actions into the local recycle bin automatically
    const QString recycleDir = QFileInfo(store_.filePath()).absolutePath() + QStringLiteral("/recycle");
    bool archivedRecycled = false;
    for (const auto& oldAction : document_.actions) {
        if (!findAction(next, oldAction.id)) {
            QString trashPath, trashErr;
            if (ActionRecycleBin::moveToRecycleBin(recycleDir, oldAction, {}, trashPath, trashErr))
                archivedRecycled = true;
        }
    }
    if (document_.panel.remoteDashboardEnabled != next.panel.remoteDashboardEnabled ||
        document_.panel.remoteDashboardPort != next.panel.remoteDashboardPort ||
        document_.panel.remoteDashboardToken != next.panel.remoteDashboardToken)
        remoteOverride_.reset();
    if(!findAction(next,lastAction_.id))lastAction_={};
    if(!findAction(next,pendingAction_.id))pendingAction_={};
    updateActionHistory(next);
    if(document_.panel.trayIconColor!=next.panel.trayIconColor)
        tray_.setIcon(trayIcon(next.panel.trayIconColor));
    document_ = next; dirty_ = !bindingsChanged&&!persisted;
    if (!dirty_) { recordDefinitionChanges(); saveActionHistory(); }
    syncPending_ = !document_.panel.syncFolder.trimmed().isEmpty();
    refreshSyncStatus();
    if(!findAction(document_,autoDebugActionId_)){autoDebugActionId_.clear();palette_.setAutoDebugAction({});workflow_.setAutoDebugAction({});}
    hotkeyRelease_.cancel();
    if(dirty_)saveTimer_.start();else saveTimer_.stop();
    if (source != &editor_) editor_.setDocument(document_);
    if (source != &palette_) palette_.setDocument(document_);
    for(const auto& window:std::as_const(floatingWindows_))
        if(window)refreshFloatingContent(window);
    updateFloatingVisibility(floatingProcess());
    if (source != &manager_) manager_.setDocument(document_);
    if (source != &workflow_) workflow_.setDocument(document_);
    circle_.setDocument(document_);
    gesture_.setDocument(document_);
    if(source!=&circleManager_)circleManager_.setDocument(document_);
    if(source!=&gestureManager_)gestureManager_.setDocument(document_);
    settings_.refreshCircleSettings(document_.circle);settings_.refreshGestureSettings(document_.gestureSettings);
    superSearch_.setDocument(document_);
    applyEnhancedSettings();
    QString triggerError;
    if(!trigger_.apply(document_.panel,document_.circle,document_.gestureSettings,triggerError))status(triggerError);
    settings_.setActions(document_.actions);refreshHotkeys();
    if (archivedRecycled) refreshMaintenanceViews();
    editor_.setStatus(bindingsChanged?QStringLiteral("动作快捷键已保存并应用"):QStringLiteral("正在保存…"));
}

void Controller::showManager()
{
    if(!palette_.pinned())palette_.hide(); manager_.selectProfile(palette_.contextProfile());
    manager_.show(); manager_.raise(); manager_.activateWindow();
}

void Controller::showSettings()
{
    palette_.hide();
    settings_.setActions(document_.actions);refreshHotkeys();
    if(!settings_.isVisible()){settings_.setCircleSettings(document_.circle);settings_.setGestureSettings(document_.gestureSettings);settings_.setSettings(document_.panel,document_.hotkey);}
    refreshMaintenanceViews();
    settings_.show();settings_.raise();settings_.activateWindow();
}
void Controller::showGuide()
{
    showSettings();
    settings_.showGuidePage();
}
void Controller::showCircleManager()
{
    if(settings_.isVisible()&&!settings_.apply())return;
    palette_.hide();circle_.cancel();circleManager_.selectProfile(palette_.contextProfile());
    circleManager_.show();circleManager_.raise();circleManager_.activateWindow();
}
void Controller::showGestureManager()
{
    if(settings_.isVisible()&&!settings_.apply())return;
    palette_.hide();circle_.cancel();gesture_.cancel();
    gestureManager_.show();gestureManager_.raise();gestureManager_.activateWindow();
}

void Controller::refreshHotkeys()
{
    if(pendingHotkeyTarget_&&platform::foregroundWindow()!=pendingHotkeyTarget_){hotkeyRelease_.cancel();pendingHotkeyTarget_=0;}
    const auto foreground=platform::foregroundWindow();
    const auto process=platform::processName(foreground);
    const bool blocked=triggerBlocked(document_.panel,process,
        document_.panel.blockFullscreen && platform::fullscreenApplication(foreground));
    if(blocked!=trigger_.applicationBlocked() && document_.panel.blockExtendedHotkeys)automation_.resetKeySequence();
    trigger_.setApplicationBlocked(blocked);
    if (process.compare(lastActiveProcess_, Qt::CaseInsensitive) != 0) {
        lastActiveProcess_ = process;
        updateFloatingVisibility(platform::isExternalWindow(foreground)?process:floatingProcess());
        if (!automation_.config().autoTriggers.isEmpty())
            automation_.evaluateWindowActivated(process, {});
    }
    const auto desired=eligibleHotkeys(document_,process,blocked);auto active=hotkeys_.bindings();QString error;
    // Release out-of-scope keys before trying additions, so a conflict cannot keep them captured.
    for(auto it=active.begin();it!=active.end();)if(desired.value(it.key())!=it.value())it=active.erase(it);else ++it;
    hotkeys_.apply(active,error);
    QMap<QString,QString> errors;
    for(auto it=desired.cbegin();it!=desired.cend();++it){
        if(active.value(it.key())==it.value())continue;
        auto next=active;next.insert(it.key(),it.value());
        if(hotkeys_.apply(next,error))active=next;
        else {errors.insert(it.key(),error);if(hotkeyErrors_.value(it.key())!=error)log("HOTKEY_ERROR "+it.key()+" "+error);}
    }
    hotkeyErrors_=errors;
    QMap<QString,QString> states;
    const auto targets=actionHotkeyTargets(document_);
    for(auto it=targets.cbegin();it!=targets.cend();++it){
        QString state=QStringLiteral("未设置");
        if(!it->binding.combination.isEmpty()){
            if(!desired.contains(it.key()))state=QStringLiteral("进程范围外");
            else if(errors.contains(it.key()))state=errors.value(it.key());
            else state=QStringLiteral("已启用");
        }
        states.insert(it.key(),state);
    }
    for(const auto& entry:functionHotkeys)if(desired.contains(entry.id))
        states.insert(entry.id,errors.value(entry.id,QStringLiteral("已启用")));
    settings_.setHotkeyStates(states);
}

void Controller::startQuickCapture(platform::Window target)
{
    if(quitting_||busy()||!document_.panel.quickCaptureEnabled){return;}
    quickCaptureTarget_=platform::isExternalWindow(target)?target:0;
    if(!quickCapture_.begin())status(QStringLiteral("未找到可用显示器，无法开始快速截图。"));
}

void Controller::finishQuickCapture(const QImage& image,const QRect& screenRect)
{
    QString error;
    QString path;
    if(document_.panel.quickCaptureAutoCopy&&!copyQuickCaptureImage(image,error)){
        status(error);return;
    }
    const bool needsPath=document_.panel.quickCaptureAutoSave||document_.panel.quickCaptureAutoRunAction;
    if(needsPath&&!saveQuickCaptureImage(image,path,error)){
        status(error);return;
    }
    if(document_.panel.quickCaptureAutoShowMenu)showQuickCapturePreview(&palette_,image,path,document_.panel.quickCapturePinImage);
    if(document_.panel.quickCaptureAutoRunAction&&!document_.panel.quickCaptureActionId.isEmpty()){
        target_=quickCaptureTarget_;
        QString actionError;
        ActionExtraContextData extraContext;
        extraContext.captureImage=image;
        extraContext.captureArea=screenRect;
        extraContext.trigger=ActionTrigger::QuickScreenShot;
        if(!startAction(document_.panel.quickCaptureActionId,path,false,actionError,true,false,extraContext))status(actionError);
    }
    status(path.isEmpty()?QStringLiteral("快速截图已完成。"):QStringLiteral("截图已保存：%1").arg(path));
}

void Controller::activate(bool editorFirst, bool settingsFirst)
{
    if (settingsFirst) showSettings(); else if (editorFirst) showEditor(); else showPalette();
}

void Controller::createBasicAction(const QString& pageId,int slot,std::optional<StepType> type)
{
    const auto* page=findPage(document_,pageId);
    if(quitting_ || busy() || !page || slot<0 || slot>=page->actionIds.size() ||
       document_.actions.size()>=1000 || (type && !BasicActionDialog::supports(*type)))return;
    showBasicDraft(pageId,slot,type,std::nullopt);
}

bool Controller::showBasicDraft(const QString& pageId,int slot,std::optional<StepType> type,std::optional<Action> initial)
{
    if(quitting_)return false;
    if(basicDraft_ && basicDraft_->isVisible()){
        basicDraft_->raise();basicDraft_->activateWindow();
        const bool same=initial && basicDraft_->actionId()==initial->id;
        if(!same)status(QStringLiteral("请先保存或取消正在编辑的基础动作。"));
        return same;
    }
    const auto* page=findPage(document_,pageId);
    if(!initial && (!page || slot<0 || slot>=page->actionIds.size()))return false;
    const auto previous=initial?QString():page->actionIds[slot];
    auto* draft=initial?new BasicActionDialog(document_,*initial,&editor_):
        new BasicActionDialog(document_,type,&editor_);
    basicDraft_=draft;
    if(!initial)draft->setWindowTitle(QStringLiteral("%1 · %2 行 %3 列").arg(page->title).arg(slot/4+1).arg(slot%4+1));
    draft->setAttribute(Qt::WA_DeleteOnClose);
    draft->setBusy(busy());
    draft->saveAction=[this,draft,pageId,slot,previous,initial](const Action& action,QString& error){
        if(quitting_ || busy() || basicDraft_!=draft || !draft->isVisible()){
            error=QStringLiteral("当前无法保存，请等待动作运行结束。");return false;
        }
        auto next=document_;
        if(initial){
            auto it=std::find_if(next.actions.begin(),next.actions.end(),[&](const Action& a){return a.id==initial->id;});
            if(it==next.actions.end() || *it!=*initial || action.id!=initial->id){
                error=QStringLiteral("原动作已修改或删除，未覆盖当前配置。请重新打开编辑器。");return false;
            }
            if(action==*initial)return true;
            *it=action;
        }else{
            auto* target=findPage(next,pageId);
            if(!target || slot>=target->actionIds.size() || target->actionIds[slot]!=previous){
                error=QStringLiteral("目标动作页或槽位已变化，请重新打开编辑器。");return false;
            }
            if(next.actions.size()>=1000 || findAction(next,action.id)){
                error=QStringLiteral("动作数量已达上限或标识已被使用。");return false;
            }
            next.actions.append(action);
            target->actionIds[slot]=action.id;
        }
        if(action.steps.first().type==StepType::LoadPage && !findPage(next,action.steps.first().value)){
            error=QStringLiteral("目标动作页已移除。");return false;
        }
        if(!store_.save(next,error))return false;
        updateDocument(next,nullptr,true);
        status(QStringLiteral("已保存动作 %1").arg(action.title));
        return true;
    };
    if(!palette_.pinned())palette_.hide();
    draft->show();draft->raise();draft->activateWindow();
    return draft->isVisible();
}

bool Controller::editAction(const QString& id)
{
    const auto* action=findAction(document_,id);
    if(!action || quitting_)return false;
    if(!BasicActionDialog::supports(*action)){
        showWorkflow(id);
        return workflow_.isVisible();
    }
    return showBasicDraft({},-1,action->steps.first().type,*action);
}

void Controller::showEditor()
{
    palette_.hide(); editor_.show(); editor_.raise(); editor_.activateWindow();
}

void Controller::run(const QString& id)
{
    if(!busy()) runner_.setDebugMode(false);
    runWorkflow(id, false);
}

void Controller::toggleAutoDebug(const QString& id)
{
    const auto* action=findAction(document_,id);if(!action)return;
    autoDebugActionId_=autoDebugActionId_==id?QString():id;
    palette_.setAutoDebugAction(autoDebugActionId_);
    workflow_.setAutoDebugAction(autoDebugActionId_);
    status(autoDebugActionId_.isEmpty()?QStringLiteral("自动调试已关闭"):QStringLiteral("自动调试：%1（重启后关闭）").arg(action->title));
    log("AUTO_DEBUG "+(autoDebugActionId_.isEmpty()?QStringLiteral("OFF"):autoDebugActionId_));
}

void Controller::showWorkflow(const QString& id)
{
    if(!findAction(document_,id))return;
    palette_.hide();workflow_.setDocument(document_,id);
    workflow_.show();workflow_.raise();workflow_.activateWindow();
}

void Controller::saveDebugLog(const DebugLog& debug)
{
    if(!debug.enabled())return;
    const auto folder=QFileInfo(store_.filePath()).absolutePath()+"/debug-logs";
    const auto path=folder+"/"+QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss-zzz")+"-"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".html";
    QString error;
    if(QDir().mkpath(folder)&&debug.save(path,error,commandProfileKey(store_.filePath()))){
        workflow_.setDebugLogPath(path);log("DEBUG_LOG "+path);
        if(!quitting_&&!QDesktopServices::openUrl(QUrl::fromLocalFile(path)))status(QStringLiteral("调试日志已保存：")+path);
    }else{
        if(error.isEmpty())error=QStringLiteral("创建日志目录失败：")+folder;
        status(QStringLiteral("调试日志保存失败：")+error);log("DEBUG_LOG_ERROR "+error);
    }
}

void Controller::runWorkflow(const QString& id, bool debug)
{
    runWithParameters(id,{},debug);
}

void Controller::runWorkflowSelection(const QString& id,const QVector<Step>& steps,const QString& scope,const QVariantMap& values,bool debug,const QStringList& locations)
{
    if(busy())return;const auto* action=findAction(document_,id);if(!action)return;const auto initial=values;
    if(dirty_&&!save())return;if(!palette_.pinned())palette_.hide();editor_.hide();manager_.hide();
    setBusy(true);runner_.setDebugMode(debug||autoDebugActionId_==id,debug);
    log(QStringLiteral("RUN_SELECTION %1 (%2 steps)").arg(id).arg(steps.size()));
    runner_.startSelection(withPublicSubprograms(document_,*action,true),steps,scope,initial,target_,locations);
}

void Controller::runWithParameters(const QString& id,const QString& parameters,bool debug,bool pauseBeforeFirst)
{
    QString error;
    if(!startAction(id,parameters,debug,error,pauseBeforeFirst)){
        status(error);
        if(!busy())QMessageBox::warning(palette_.isVisible()?static_cast<QWidget*>(&palette_):&editor_,QStringLiteral("动作未启动"),error);
    }
}

CommandReply Controller::executeExternal(const ExternalCommand& command)
{
    ExternalCommand checked;QString error;
    if(!decodeCommand(encodeCommand(command),checked,error))return {false,{},error};
    if(quitting_)return {false,{},QStringLiteral("ActionPanel 正在退出。")};
    if(command.command=="debugfile"){
        DebugFileLink link;
        if(!decodeDebugFile(command.selector,link))return {false,{},QStringLiteral("调试文件链接无效。")};
        const auto respond=[this](bool success,const QString& message){
            status(message);
            if(workflow_.isVisible())workflow_.statusBar()->showMessage(message);
            return CommandReply{success,{},success?QString():message};
        };
        const auto path=resolveDebugFile(store_.filePath(),link);
        if(path.isEmpty())return respond(false,QStringLiteral("未找到当前配置的原始调试日志。"));
        if(link.operation==DebugFileLink::Copy){
            const QList<QUrl> files{QUrl::fromLocalFile(path)};
            auto* mime=new QMimeData;
            mime->setUrls(files);
            auto* clipboard=QApplication::clipboard();
            clipboard->setMimeData(mime);
            const auto* current=clipboard->mimeData();
            if(!current || current->urls()!=files)return respond(false,QStringLiteral("复制调试日志失败。"));
            return respond(true,QStringLiteral("已复制调试日志文件。"));
        }
        const QStringList args{QStringLiteral("/select,")+QDir::toNativeSeparators(path)};
        const bool launched=debugExplorerLauncher_?debugExplorerLauncher_(args)
            :QProcess::startDetached(QStringLiteral("explorer.exe"),args);
        if(!launched)return respond(false,QStringLiteral("无法打开日志所在目录。"));
        return respond(true,QStringLiteral("已请求在资源管理器中查看调试日志。"));
    }
    if(command.command=="debugstep"){
        DebugLocation link;
        if(!decodeDebugStep(command.selector,link) || link.profile!=commandProfileKey(store_.filePath()))
            return {false,{},QStringLiteral("调试日志与当前配置不匹配。")};
        const auto reject=[this,&link](const QString& message){
            status(message);
            if(workflow_.isVisible())workflow_.statusBar()->showMessage(message);
            return CommandReply{false,link.actionId,message};
        };
        if(busy() || QApplication::activeModalWidget())
            return reject(QStringLiteral("请在当前运行或对话框结束后定位步骤。"));
        const auto* source=findAction(document_,link.actionId);
        if(!source)return reject(QStringLiteral("日志对应的动作已不存在。"));
        const auto action=withPublicSubprograms(document_,*source,true);
        const auto* steps=debugScopeSteps(action,link.scope);
        if(!steps || debugScopeRevision(*steps)!=link.revision || !debugStepAt(*steps,link.location))
            return reject(QStringLiteral("日志对应的步骤已更改，请重新调试。"));
        if(!workflow_.revealDebugStep(document_,link.actionId,link.scope,link.location,error))
            return reject(error);
        if(!palette_.pinned())palette_.hide();
        return {true,link.actionId,{}};
    }
    if(command.command=="showmessage"){
        auto* box=new QMessageBox(&settings_);
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setWindowModality(Qt::NonModal);
        box->setWindowTitle(QStringLiteral("ActionPanel"));
        box->setText(command.parameters);
        box->setTextFormat(Qt::PlainText);
        if(command.selector.compare(QStringLiteral("success"),Qt::CaseInsensitive)==0)
        {
            QPixmap icon(48,48);icon.fill(Qt::transparent);
            QPainter painter(&icon);painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(Qt::NoPen);painter.setBrush(QColor(QStringLiteral("#2eaa62")));
            painter.drawEllipse(QRectF(3,3,42,42));
            painter.setPen(QPen(Qt::white,4,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            painter.drawLine(QPointF(14,25),QPointF(21,32));painter.drawLine(QPointF(21,32),QPointF(35,16));
            box->setIconPixmap(icon);
        }
        else if(command.selector.compare(QStringLiteral("warning"),Qt::CaseInsensitive)==0)
            box->setIcon(QMessageBox::Warning);
        else if(command.selector.compare(QStringLiteral("error"),Qt::CaseInsensitive)==0)
            box->setIcon(QMessageBox::Critical);
        else
            box->setIcon(QMessageBox::Information);
        box->show();box->raise();box->activateWindow();
        return {true,{},{}};
    }
    if(command.command=="manager"){
        showManager();
        return {true,{},{}};
    }
    if(command.command!="run"){
        activate(command.command=="editor",command.command=="settings");
        if(command.command=="settings"&&!command.selector.isEmpty()
            &&!settings_.selectPageByIdentifier(command.selector,&error))
            return {false,{},error};
        return {true,{},{}};
    }
    const auto id=resolveActionSelector(document_,command.selector,error);
    if(id.isEmpty())return {false,{},error};
    const auto previousTarget=target_;
    const auto candidate=command.target?command.target:platform::foregroundWindow();
    target_=platform::isExternalWindow(candidate)?candidate:0;
    if(!startAction(id,command.parameters,command.debug,error,false)){target_=previousTarget;log("EXTERNAL_REJECT "+id);return {false,id,error};}
    externalRun_=true;externalActionId_=id;
    log("EXTERNAL_ACCEPT "+id);return {true,id,{}};
}

CommandReply Controller::executeExternalAsync(const ExternalCommand& command,LocalCommandServer::Completion completion)
{
    const auto reply=executeExternal(command);
    if(reply.accepted&&command.command=="run"&&command.waitMilliseconds>0)externalCompletion_=std::move(completion);
    return reply;
}

bool Controller::startAction(const QString& id,const QString& parameters,bool debug,QString& error,
                             bool pauseBeforeFirst,bool allowQuickActionRunner,
                             const ActionExtraContextData& extraContext)
{
    if (runner_.busy()||(quickRunner_.busy()&&!allowQuickActionRunner)) {
        error=QStringLiteral("已有动作正在运行，可等待完成或取消。");return false;
    }
    for (const auto& source : document_.actions) {
        if (source.id != id) continue;
        const auto action=withPublicSubprograms(document_,source);
        error = validateAction(action);if(!error.isEmpty())return false;
        ExecutionContext context;
        if(!context.initialize(action.variables,error)||!context.applyActionParameters(parameters,error,extraContext.trigger!=ActionTrigger::SearchResult))return false;
        if (dirty_ && !save()) {error=QStringLiteral("配置保存失败，动作未启动。");return false;}
        if (!palette_.pinned()) palette_.hide();
        editor_.hide(); manager_.hide();
        setBusy(true);
        runner_.setDebugMode(debug||autoDebugActionId_==id,debug&&pauseBeforeFirst);
        log(QStringLiteral("RUN %1 (%2 steps)").arg(action.id).arg(action.steps.size()));
        if(!runner_.start(action,extraContext.trigger==ActionTrigger::SearchResult ? searchTarget_ : target_,parameters,extraContext)){setBusy(busy());error=QStringLiteral("执行器未能启动动作。");return false;}
        hotkeyRelease_.cancel();pendingHotkeyTarget_=0;
        pendingAction_={id,parameters};
        error.clear();return true;
    }
    error=QStringLiteral("未找到动作：%1").arg(id);return false;
}

void Controller::dispatchWebSocketClose()
{
    // A disconnect may arrive inside another action's event loop. Wait for both runners.
    while (!quitting_ && !busy() && !pendingWebSocketClosures_.isEmpty()) {
        const auto id = pendingWebSocketClosures_.takeFirst();
        if (!findAction(document_, id)) continue;
        QString error;
        if (startAction(id, QStringLiteral("websocketclosed"), false, error, false)) return;
        status(error);
    }
}

bool Controller::busy() const { return runner_.busy()||quickRunner_.busy(); }

void Controller::setBusy(bool value)
{
    if(value)textFloat_.hide();
    palette_.setBusy(value);editor_.setBusy(value);workflow_.setBusy(value);
    if(basicDraft_)basicDraft_->setBusy(value);
    for(const auto& window:std::as_const(floatingWindows_))if(window)window->setActionsEnabled(!value);
}

void Controller::cancelExecution()
{
    if (clipboardMenu_) {
        clipboardMenu_->close();
        clipboardMenu_->deleteLater();
        clipboardMenu_.clear();
    }
    quickRunner_.cancel();
    runner_.cancel();
}

bool Controller::showClipboardMenu()
{
    if (clipboardMenu_) {
        clipboardMenu_->close();
        clipboardMenu_->deleteLater();
    }
    clipboardMenu_ = createClipboardContextMenu(&editor_);
    if (!clipboardMenu_) return false;
    const auto expected = clipboardMenu_;
    QTimer::singleShot(0, this, [this, expected] {
        if (!quitting_ && expected && clipboardMenu_ == expected)
            expected->popup(QCursor::pos());
    });
    return true;
}

void Controller::runQuickAction(const QuickAction& action)
{
    if(quitting_)return;
    if(action.type==QuickActionType::Action){runWithParameters(action.content,action.parameters,false,false);return;}
    if(busy()){status(QStringLiteral("已有动作正在运行，可等待完成或取消。"));return;}
    if(dirty_&&!save())return;
    if(!palette_.pinned())palette_.hide();
    editor_.hide();manager_.hide();setBusy(true);
    QString error;
    if(!quickRunner_.start(action,target_,error)){setBusy(busy());status(error);log("QUICK_REJECT "+error);}
}

bool Controller::runApplicationOperation(const QuickAction& action,quint64 requestId,QString& error,bool& deferred)
{
    deferred=false;
    if(quitting_){error=QStringLiteral("应用正在退出。");return false;}
    const auto& operation=action.content;
    bool success=false;
    if(operation=="quicker_show_main_win"){
        showPalette();
        const auto identifier=action.parameters.trimmed();
        if(!identifier.isEmpty()){
            const auto profileId=profileForIdentifier(document_,identifier);
            if(profileId.isEmpty()){error=QStringLiteral("未找到场景：%1").arg(identifier);status(error);return false;}
            palette_.selectContext(profileId,true);
        }
        success=true;
    }
    else if(operation=="quicker_show_main_win_auto_activate"){
        const auto point=QCursor::pos();
        const auto target=windowAtPoint(point);
        if(platform::isExternalWindow(target)){
            target_=target;
            platform::restoreWindow(target_);
        }
        refreshPaletteContext();
        palette_.present(true);
        success=true;
    }
    else if(operation=="showConfigWindow"){showSettings();success=settings_.isVisible();}
    else if(operation=="showExeSettingWindow"){showManager();success=manager_.isVisible();}
    else if(operation=="showCircleMenu"){
        const auto point=QCursor::pos();
        const auto pointedWindow=windowAtPoint(point);
        if(platform::isExternalWindow(pointedWindow))target_=pointedWindow;
        const auto contextWindow=platform::isExternalWindow(pointedWindow)?pointedWindow:target_;
        auto profileId=circleProfileForContext(document_,platform::processName(contextWindow),platform::windowSurface(contextWindow));
        const auto identifier=action.parameters.trimmed();
        if(!identifier.isEmpty()){
            const auto selected=profileForIdentifier(document_,identifier);
            if(selected.isEmpty()){error=QStringLiteral("未找到场景：%1").arg(identifier);status(error);return false;}
            profileId=selected;
        }
        success=circle_.presentAt(point,profileId,true);
        if(!success){error=QStringLiteral("该场景未启用轮盘菜单。");status(error);}
    }
    else if(operation=="quicker_show_search"){showSearchWithPreset(action.parameters);success=true;}
    else if(operation=="toggle_lock_panel"){palette_.toggleContextLock();success=true;}
    else if(operation=="quicker_disable"&&pauseAction_){pauseAction_->toggle();success=true;}
    else if(operation=="operation_show_context_menu"||operation=="operation_copy_and_show_contextmenu"){
        showClipboardMenu();success=true;
    }
    else if(operation=="quicker_run_last_action"){
        const auto previous=lastAction_;
        if(findAction(document_,previous.id)){
            auto* quickRunner=&quickRunner_;
            const auto connection=connect(&runner_,&ActionRunner::finished,quickRunner,
                                          [quickRunner,requestId](bool actionSuccess,const QString& result){
                quickRunner->finishApplicationOperation(requestId,actionSuccess,result);
            },Qt::SingleShotConnection);
            QString startError;
            success=startAction(previous.id,previous.parameters,false,startError,false,true);
            if(!success){disconnect(connection);status(startError);error=startError;}
            else deferred=true;
        }
        else {error=QStringLiteral("尚无可再次运行的动作。");status(error);}
    }
    else error=operation=="quicker_disable"
        ?QStringLiteral("当前没有可用的暂停控制。"):QStringLiteral("尚未实现此常用功能。");
    return success;
}

bool Controller::save()
{
    saveTimer_.stop();
    if (!dirty_) return true;
    QString error;
    if (!store_.save(document_, error)) {
        status(QStringLiteral("保存失败，当前修改仍在内存：%1").arg(error));
        return false;
    }
    dirty_ = false;
    recordDefinitionChanges();
    saveActionHistory();
    editor_.setStatus(QStringLiteral("已保存 · %1").arg(store_.filePath()));
    return true;
}

void Controller::recordDefinitionChanges()
{
    // Use the last successful save as the baseline, including debounced edits.
    const bool libraryChanged=savedPublicSubprograms_!=document_.publicSubprograms;
    if(!libraryChanged && savedActions_==document_.actions)return;
    Document baseline;
    baseline.publicSubprograms=savedPublicSubprograms_;
    QHash<QString,const Action*> previous;
    for(const auto& action:std::as_const(savedActions_))previous.insert(action.id,&action);
    DefinitionHistory history(store_.filePath()+".versions");
    for(const auto& action:std::as_const(document_.actions)){
        const auto* old=previous.value(action.id);
        if(!old)continue;
        if(old->steps==action.steps && old->variables==action.variables &&
           old->subprograms==action.subprograms && (!libraryChanged ||
           referencedPublicSubprograms(baseline,*old)==referencedPublicSubprograms(document_,action)))continue;
        QString error;
        if(!history.save(action.id,workflowDefinitionSnapshot(baseline,*old),false,{},true,error)){
            log("DEFINITION_HISTORY_ERROR "+error);
            workflow_.statusBar()->showMessage(QStringLiteral("自动历史版本保存失败：%1").arg(error));
        }
    }
    savedActions_=document_.actions;
    savedPublicSubprograms_=document_.publicSubprograms;
}

void Controller::loadActionHistory()
{
    QFile file(store_.filePath()+".recent.json");
    if (!file.open(QIODevice::ReadOnly) || file.size()>1024*1024) return;
    const auto obj = QJsonDocument::fromJson(file.readAll()).object();
    const auto load = [this](const QJsonArray& array) {
        QStringList ids;
        for (const auto& value : array) {
            const auto id = value.toString();
            if (!id.isEmpty() && !ids.contains(id) && findAction(document_,id)) ids.append(id);
            if (ids.size()>=100) break;
        }
        return ids;
    };
    recentEdits_ = load(obj.value("edited").toArray());
    recentAdditions_ = load(obj.value("added").toArray());
    superSearch_.engine().setRecentActions(recentEdits_,recentAdditions_);
}

void Controller::updateActionHistory(const Document& next)
{
    if (document_.actions==next.actions) return;
    auto edited = recentEdits_;
    auto added = recentAdditions_;
    QHash<QString,const Action*> previous;
    for (const auto& a : document_.actions) previous.insert(a.id,&a);
    const auto record = [](QStringList& ids,const QString& id) {
        ids.removeAll(id);
        ids.prepend(id);
        if (ids.size()>100) ids.removeLast();
    };
    for (const auto& a : next.actions) {
        const auto* old = previous.take(a.id);
        if (!old) record(added,a.id);
        else if (*old!=a) record(edited,a.id);
    }
    for (auto it=previous.cbegin();it!=previous.cend();++it) {
        edited.removeAll(it.key());
        added.removeAll(it.key());
    }
    if (edited==recentEdits_ && added==recentAdditions_) return;
    historyDirty_ = true;
    recentEdits_ = edited;
    recentAdditions_ = added;
    superSearch_.engine().setRecentActions(edited,added);
}

void Controller::saveActionHistory()
{
    if (!historyDirty_) return;
    const QJsonObject obj{{"edited",QJsonArray::fromStringList(recentEdits_)},
                          {"added",QJsonArray::fromStringList(recentAdditions_)}};
    const auto bytes = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    QSaveFile file(store_.filePath()+".recent.json");
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit()) {
        log("SEARCH_HISTORY_SAVE_FAILED "+file.errorString());
        return;
    }
    historyDirty_ = false;
}

void Controller::changeHotkey(const QString& text)
{
    HotkeySpec spec;QString error;
    if(!parseHotkey(text,spec,error)){editor_.setHotkeyText(document_.hotkey);status(error);return;}
    auto next=document_;next.hotkey=spec.text;updateDocument(next,nullptr);
}

void Controller::status(const QString& message) { editor_.setStatus(message); palette_.setStatus(message); }

void Controller::log(const QString& message)
{
    const auto path = QFileInfo(store_.filePath()).absolutePath() + "/activity.log";
    QFile file(path);
    if (file.size() > 1024 * 1024) {
        QFile::remove(path + ".previous");
        file.rename(path + ".previous"); file.setFileName(path);
    }
    if (file.open(QIODevice::Append | QIODevice::Text)) {
        QTextStream out(&file); out.setEncoding(QStringConverter::Utf8);
        out << QDateTime::currentDateTime().toString(Qt::ISODate) << ' ' << message << '\n';
    }
}

void Controller::shutdown()
{
    if (quitting_) return;
    if (settings_.isVisible() && !settings_.apply()) { settings_.raise(); settings_.activateWindow(); return; }
    if (dirty_ && !save()) { showEditor(); return; }
    // Cancellation synchronously publishes the final status. Do not reopen the
    // palette or a debug log while the application is shutting down.
    QScopedValueRollback<bool> closing(quitting_,true);
    superSearch_.hide();
    cancelExecution();
    QString error;
    if(!runner_.flushState(error)){
        status(QStringLiteral("状态保存失败，未退出：%1").arg(error));
        log("STATE_EXIT_FLUSH_ERROR "+error);
        return;
    }
    closing.commit();
    workflow_.finishDefinitionSession();
    hotkeyRelease_.cancel(); trigger_.setPaused(true); gesture_.cancel(); automation_.stopScheduler();
    palette_.dismissDashboard();
    textFloat_.hide();
    selectionAssist_.hide();
    pushClient_.stop();
    webSocketService_.stop();
    remoteDashboard_.stop();
    CredentialVault::setActiveVault(nullptr);
    clipboardHistory_.saveToFile(QFileInfo(store_.filePath()).absolutePath() + QStringLiteral("/clipboard-history.json"));
    for (auto& fw : floatingWindows_) if (fw) { fw->hide(); fw->deleteLater(); }
    floatingWindows_.clear();
    cleanupAutoTempPaths();
    contextTimer_.stop();hotkeyContextTimer_.stop(); cancelExecution(); tray_.hide(); log("EXIT");
    QApplication::quit();
}

void Controller::loadSidecarConfigs()
{
    const QString dir = QFileInfo(store_.filePath()).absolutePath();
    QFile autoFile(dir + QStringLiteral("/automation-triggers.json"));
    if (autoFile.open(QIODevice::ReadOnly)) {
        const auto doc = QJsonDocument::fromJson(autoFile.readAll());
        AutomationTriggerConfig cfg; QString err;
        if (doc.isObject() && deserializeAutomationConfig(doc.object(), cfg, err)) {
            automation_.setConfig(cfg);
            settings_.setAutomationConfig(cfg);
        }
    }
    QFile floatFile(dir + QStringLiteral("/floating-widgets.json"));
    if (floatFile.open(QIODevice::ReadOnly)) {
        const auto doc = QJsonDocument::fromJson(floatFile.readAll());
        QVector<FloatingWidgetConfig> list;
        if (doc.isArray()) {
            for (const auto& v : doc.array()) {
                FloatingWidgetConfig item; QString err;
                if (v.isObject() && deserializeFloatingConfig(v.toObject(), item, err))
                    list.append(item);
            }
        }
        pruneFloatingLinks(list);
        floatingConfigs_ = list;
        dormantFloatingIds_.clear();
        if(!document_.panel.restoreFloatingActions){
            for(const auto& cfg:std::as_const(list))
                if(cfg.kind==FloatingKind::ActionButton || cfg.kind==FloatingKind::ActionGrid)
                    dormantFloatingIds_.insert(cfg.id);
        }
        settings_.setFloatingConfigs(list);
    }
}

bool Controller::saveAutomationConfig(const AutomationTriggerConfig& config, QString& error)
{
    const QString path = QFileInfo(store_.filePath()).absolutePath() + QStringLiteral("/automation-triggers.json");
    QSaveFile out(path);
    const auto data = QJsonDocument(serializeAutomationConfig(config)).toJson(QJsonDocument::Indented);
    if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit()) {
        error = out.errorString();
        return false;
    }
    return true;
}

void Controller::refreshAutomationKeyboard()
{
    handleTextCommandKey({}, {}, 0, 0);
    const auto& config = automation_.config();
    const auto enabled = [](const auto& rule) { return rule.enabled; };
    trigger_.setGlobalKeyboardTriggersEnabled(std::any_of(config.extendedHotkeys.cbegin(), config.extendedHotkeys.cend(), enabled));
    if (config.textCommandsEnabled && std::any_of(config.textCommands.cbegin(), config.textCommands.cend(), enabled))
        trigger_.setTextCommandHandler([this](QChar ch, const QString& key, quintptr target, quintptr focus) {
            return handleTextCommandKey(ch, key, target, focus);
        });
    else
        trigger_.setTextCommandHandler({});
}

bool Controller::handleTextCommandKey(QChar ch, const QString& key, quintptr target, quintptr focus)
{
    const auto generation = ++textCommandGeneration_;
    if (quitting_ || (ch.isNull() && key.isEmpty()) || !focus || !platform::isExternalWindow(target)) {
        automation_.resetTextBuffer();
        textCommandWindow_ = textCommandFocus_ = 0;
        textCommandProcess_.clear();
        return false;
    }
    if (textCommandWindow_ != target) textCommandProcess_ = platform::processName(target);
    if (textCommandWindow_ != target || textCommandFocus_ != focus) automation_.resetTextBuffer();
    textCommandWindow_ = target;
    textCommandFocus_ = focus;

    TextCommandMatch match;
    if (!automation_.feedTextCommandKey(ch, key, textCommandProcess_, match, false)) return false;
    if (!match.rule.actionId.isEmpty() && (busy() || !findAction(document_, match.rule.actionId))) return false;
    if (match.rule.operation.type != QuickActionType::None && busy()) return false;
    if (match.replacementText.size() > 32768) return false;
    QMetaObject::invokeMethod(this, [this, target, focus, generation, match] {
        if (quitting_ || trigger_.isPaused() || generation != textCommandGeneration_) return;
        if (!match.rule.actionId.isEmpty() && (busy() || !findAction(document_, match.rule.actionId))) return;
        executeTextCommand(match,target,focus);
    }, Qt::QueuedConnection);
    // Let the final character of an immediate match reach the target. If the
    // queued replacement is cancelled, the user's original text is preserved.
    return match.consumesTriggerKey;
}

void Controller::withSearchFocus(std::function<void(platform::Window,platform::Window)> operation,
                                 std::function<void()> cancelled)
{
    if (quitting_) return;
    const auto target=searchTarget_;
    const auto focus=searchFocus_;
    const auto pid=searchProcessId_;
    const auto valid=[this,target,focus,pid] {
        DWORD owner=0;
        GetWindowThreadProcessId(reinterpret_cast<HWND>(target),&owner);
        return !quitting_ && !busy() && pid && owner==pid && searchTarget_==target && searchFocus_==focus &&
               focus && platform::isExternalWindow(target);
    };
    if (!valid() || (!platform::isForeground(target) && !platform::restoreWindow(target))) {
        cancelled();
        return;
    }
    // Activation across UI threads may complete after SetForegroundWindow returns.
    // Request it once. Stop immediately if a different control gets focus.
    auto* timer=new QTimer(this);
    connect(timer,&QTimer::timeout,this,[this,timer,valid,target,focus,operation,cancelled,remaining=20]() mutable {
        const bool alive=valid();
        const auto current=alive && platform::isForeground(target) ? platform::focusedControl(target) : 0;
        if (alive && !current && --remaining>0) return;
        timer->stop();
        timer->deleteLater();
        if (quitting_) return;
        if (current==focus) operation(target,focus);
        else cancelled();
    });
    timer->start(15);
}

void Controller::pasteSearchSnippet(const QString& text)
{
    const auto report=[this](const QString& reason) {
        status(reason);
        QToolTip::showText(QCursor::pos(),reason);
    };
    const auto copied=GetClipboardSequenceNumber();
    withSearchFocus([report,text,copied](platform::Window target,platform::Window focus) {
        // Read back the literal text. A clipboard change while focus was being
        // restored must not paste unrelated data into the original application.
        if (QApplication::clipboard()->text()!=text || GetClipboardSequenceNumber()!=copied) {
            report(QStringLiteral("剪贴板内容已变化，已取消粘贴"));
            return;
        }
        if (platform::focusedControl(target)!=focus) {
            report(QStringLiteral("原输入框已变化，已取消粘贴"));
            return;
        }
        QString error;
        if (!platform::paste(target,error)) report(error);
    },[report] { report(QStringLiteral("原输入框不可用，已取消粘贴")); });
}

void Controller::runSearchTextCommand(const TextCommandMatch& match)
{
    if (quitting_) return;
    const auto report=[this](const QString& reason) {
        status(reason);
        QToolTip::showText(QCursor::pos(),reason);
    };
    if (busy()) { report(QStringLiteral("已有动作正在运行，请稍后再试")); return; }
    if (!match.rule.actionId.isEmpty() && !findAction(document_,match.rule.actionId)) {
        report(QStringLiteral("文本指令关联的动作已删除"));
        return;
    }
    const bool needsFocus=match.rule.operation.type!=QuickActionType::None ||
        !match.rule.shortcut.isEmpty() || !match.rule.inputScript.isEmpty() || !match.replacementText.isEmpty();
    if (searchTarget_ || needsFocus || !match.rule.processFilter.trimmed().isEmpty()) {
        DWORD pid=0;
        if (searchTarget_) GetWindowThreadProcessId(reinterpret_cast<HWND>(searchTarget_),&pid);
        if (!pid || pid!=searchProcessId_ || !platform::isExternalWindow(searchTarget_)) {
            report(QStringLiteral("原输入窗口已失效，请从目标窗口重新打开搜索框"));
            return;
        }
        if (needsFocus) {
            const auto revision=automation_.textCommandRevision();
            withSearchFocus([this,match,report,revision](platform::Window target,platform::Window focus) {
                if (automation_.textCommandRevision()!=revision) {
                    report(QStringLiteral("文本指令已更新，请重新搜索"));
                    return;
                }
                executeTextCommand(match,target,focus);
            },[report] { report(QStringLiteral("原输入框的焦点已变化，已取消文本指令")); });
            return;
        }
    }
    executeTextCommand(match,searchTarget_,searchFocus_);
}

void Controller::executeTextCommand(const TextCommandMatch& match,platform::Window target,platform::Window focus)
{
    QString error;
    if (match.rule.operation.type != QuickActionType::None) {
        if (busy()) return;
        target_ = target;
        if (quickRunner_.startTextCommand(match.rule.operation, target, focus, match.eraseLength,
                                          match.rule.imeBackspace, error))
            setBusy(true);
        else status(error);
        return;
    }
    if ((match.eraseLength || !match.replacementText.isEmpty() || !match.rule.shortcut.isEmpty() ||
         !match.rule.inputScript.isEmpty()) && !platform::replaceTypedText(target, focus, match.eraseLength, match.replacementText,
                                    match.rule.imeBackspace, match.rule.shortcut,
                                    match.rule.inputScript, error)) {
        status(error);
        return;
    }
    if (!match.rule.actionId.isEmpty()) {
        target_ = target;
        if (!startAction(match.rule.actionId, match.parameters, false, error, false)) status(error);
    }
}

bool Controller::saveFloatingConfigs(const QVector<FloatingWidgetConfig>& configs)
{
    QJsonArray arr;
    for (const auto& f : configs)
        arr.append(serializeFloatingConfig(f));
    const auto bytes = QJsonDocument(arr).toJson(QJsonDocument::Indented);
    QSaveFile out(QFileInfo(store_.filePath()).absolutePath() + "/floating-widgets.json");
    if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit()) {
        const auto message = QStringLiteral("悬浮窗配置保存失败：%1").arg(out.errorString());
        settings_.setMaintenanceStatus(message);
        status(message);
        return false;
    }
    return true;
}

void Controller::clearKeyboardTracking()
{
    hotkeyRelease_.cancel();
    pendingHotkeyTarget_=0;
    trigger_.resetKeyboardState();
    automation_.resetKeySequence();
    handleTextCommandKey({}, {}, 0, 0);
}

bool Controller::resetKeyboard(QString& error)
{
    const bool desktop=QGuiApplication::platformName()==QStringLiteral("windows");
    const auto detected=desktop ? platform::pressedKeyboardKeys() : QVector<quint16>{};
    clearKeyboardTracking();
    if(!detected.isEmpty() && !platform::releaseDetectedKeys(detected)){
        error=QStringLiteral("热键等待已清除，Windows 未接受全部抬键请求。");
        return false;
    }
    return true;
}

void Controller::showKeyboardStatus()
{
    if (!palette_.pinned()) palette_.hide();
    if (!keyboardDialog_) {
        auto* dialog = new KeyboardStatusDialog(&editor_,platform::pressedKeyboardKeys,platform::releaseDetectedKeys);
        keyboardDialog_ = dialog;
        connect(dialog,&KeyboardStatusDialog::resetRequested,this,&Controller::clearKeyboardTracking);
    }
    keyboardDialog_->showNormal();
    keyboardDialog_->raise();
    keyboardDialog_->activateWindow();
}

bool Controller::enableTextFloat(bool enabled,QString& error)
{
    if(!textFloatAction_){error=QStringLiteral("文本悬浮窗不可用。");return false;}
    const bool ok=trigger_.setTextFloatEnabled(enabled,error);
    const bool active=ok ? enabled : !enabled;
    textFloatAction_->setChecked(active);
    textFloatAction_->setText(active ? QStringLiteral("关闭文本悬浮窗") : QStringLiteral("开启文本悬浮窗"));
    if(!active)textFloat_.hide();
    return ok;
}

void Controller::resetTextNotes()
{
    if(textFloatAction_ && textFloatAction_->isChecked()){
        if(textFloat_.resetPosition())status(QStringLiteral("已重置文本悬浮窗的浮标位置。"));
        return;
    }
    auto* screen = palette_.isVisible() ? palette_.screen() : QGuiApplication::primaryScreen();
    if (!screen || !screen->availableGeometry().isValid()) {
        status(QStringLiteral("没有找到可用屏幕。"));
        return;
    }
    auto next = floatingConfigs_;
    int count = 0;
    for (auto& cfg : next) {
        if (cfg.kind == FloatingKind::TextNote)
            cfg.position = FloatingWindow::defaultNotePosition(screen->availableGeometry(),cfg.size,count++);
    }
    if (count == 0) {
        status(QStringLiteral("没有已启用的文本悬浮窗。"));
        return;
    }
    if (next != floatingConfigs_ && !saveFloatingConfigs(next)) return;
    floatingConfigs_ = next;
    for (const auto& win : floatingWindows_) {
        if (!win || win->config().kind != FloatingKind::TextNote) continue;
        for (const auto& cfg : std::as_const(floatingConfigs_)) {
            if (cfg.id != win->config().id || cfg.kind != FloatingKind::TextNote) continue;
            const QSignalBlocker block(win.data());
            win->moveToPosition(cfg.position);
            break;
        }
    }
    settings_.refreshNotePositions(floatingConfigs_);
    const auto message = QStringLiteral("已重置 %1 个文本悬浮窗的位置。").arg(count);
    settings_.setMaintenanceStatus(message);
    status(message);
}

namespace {
// Persist the parent ID, but derive the side from the saved rectangles.
// A manual position edit, removal or a missing parent breaks the link.
void pruneFloatingLinks(QVector<FloatingWidgetConfig>& configs)
{
    QHash<QString,int> buttons;
    for(int i=0;i<configs.size();++i)
        if(configs.at(i).kind==FloatingKind::ActionButton)buttons.insert(configs.at(i).id,i);
    for(auto& cfg:configs){
        if(cfg.attachedTo.isEmpty())continue;
        const int index=buttons.value(cfg.attachedTo,-1);
        if(index>=0 && cfg.kind==FloatingKind::ActionButton && cfg.id!=cfg.attachedTo){
            const auto& parent=configs.at(index);
            if(cfg.position==parent.position+QPoint(parent.size.width(),0) ||
               cfg.position==parent.position+QPoint(0,parent.size.height()))continue;
        }
        cfg.attachedTo.clear();
    }
}

struct FloatingPlacement {
    QPoint position;
    QString attachedTo;
    QSet<QString> moving;
};

FloatingPlacement floatingPlacement(const FloatingWidgetConfig& source,const QPoint& desired,
                                    const QVector<FloatingWidgetConfig>& configs,const QSet<QString>& visible,
                                    const QRect& available)
{
    FloatingPlacement placement{desired,{}, {source.id}};
    QMultiHash<QString,int> children;
    for(int i=0;i<configs.size();++i)
        if(!configs[i].attachedTo.isEmpty())children.insert(configs[i].attachedTo,i);
    QList<QString> queue{source.id};
    QRect group(source.position,source.size);
    while(!queue.isEmpty()){
        const auto parent=queue.takeFirst();
        for(int i:children.values(parent)){
            const auto& cfg=configs.at(i);
            if(placement.moving.contains(cfg.id))continue;
            placement.moving.insert(cfg.id);
            queue.append(cfg.id);
            group=group.united(QRect(cfg.position,cfg.size));
        }
    }
    placement.position=platform::clampWindowToScreen(desired,group.size(),available);
    int best=std::numeric_limits<int>::max();
    for(const auto& anchor:configs){
        if(anchor.kind!=FloatingKind::ActionButton || !visible.contains(anchor.id) ||
           placement.moving.contains(anchor.id))continue;
        const int range=std::clamp(qMin(anchor.size.width(),anchor.size.height())/3,8,28);
        for(const auto& offset:{QPoint(anchor.size.width(),0),QPoint(0,anchor.size.height())}){
            const auto target=anchor.position+offset;
            const auto delta=desired-target;
            if(qAbs(delta.x())>range || qAbs(delta.y())>range ||
               !available.contains(QRect(target,group.size())))continue;
            const int distance=delta.x()*delta.x()+delta.y()*delta.y();
            if(distance>=best)continue;
            const auto shift=target-source.position;
            const auto occupied=[&](const FloatingWidgetConfig& other){
                if(other.kind!=FloatingKind::ActionButton || !visible.contains(other.id) ||
                   placement.moving.contains(other.id))return false;
                const QRect area(other.position,other.size);
                if(area.intersects(QRect(target,source.size)))return true;
                for(const auto& member:configs)
                    if(placement.moving.contains(member.id) && member.id!=source.id &&
                       area.intersects(QRect(member.position+shift,member.size)))return true;
                return false;
            };
            if(std::any_of(configs.cbegin(),configs.cend(),occupied))continue;
            placement.position=target;
            placement.attachedTo=anchor.id;
            best=distance;
        }
    }
    return placement;
}
}

QSet<QString> Controller::visibleFloatingButtons() const
{
    QSet<QString> ids;
    for(const auto& window:floatingWindows_)
        if(window && window->isVisible() && window->config().kind==FloatingKind::ActionButton)
            ids.insert(window->config().id);
    return ids;
}

void Controller::moveFloatingGroup(const QString& id,const QPoint& desired,bool preview)
{
    const auto it=std::find_if(floatingConfigs_.cbegin(),floatingConfigs_.cend(),
        [&](const auto& cfg){return cfg.id==id;});
    if(it==floatingConfigs_.cend())return;
    const auto& root=*it;
    auto* screen=QGuiApplication::screenAt(desired+QPoint(root.size.width()/2,root.size.height()/2));
    if(!screen)screen=QGuiApplication::screenAt(desired);
    if(!screen)screen=QGuiApplication::primaryScreen();
    const auto placement=floatingPlacement(root,desired,floatingConfigs_,visibleFloatingButtons(),screen->availableGeometry());
    const auto delta=placement.position-root.position;
    auto next=floatingConfigs_;
    QHash<QString,int> affected;
    for(int i=0;i<next.size();++i){
        auto& cfg=next[i];
        if(!placement.moving.contains(cfg.id))continue;
        affected.insert(cfg.id,i);
        cfg.position+=delta;
        if(cfg.id==id)cfg.attachedTo=placement.attachedTo;
    }
    if(!preview){
        if(next!=floatingConfigs_ && saveFloatingConfigs(next)){
            floatingConfigs_=next;
            for(int i:affected)settings_.updateFloatingConfig(next.at(i));
        }
        // Restore every member, including the initiating button, on save failure.
        next=floatingConfigs_;
    }
    for(const auto& window:std::as_const(floatingWindows_)){
        if(!window)continue;
        const int i=affected.value(window->config().id,-1);
        if(i<0)continue;
        if(preview)window->move(next.at(i).position);
        else window->setPlacement(next.at(i).position,next.at(i).attachedTo);
    }
}

bool Controller::floatAction(const QString& id,const QPoint& point,bool center,QString& error,
                             const QString& process,bool fromPanel,const QString& sourcePageId)
{
    if(quitting_) { error=QStringLiteral("ActionPanel 正在退出。");return false; }
    const auto* action=findAction(document_,id);
    if(!action) { error=QStringLiteral("未找到动作：%1").arg(id);return false; }
    auto* screen=QGuiApplication::screenAt(point);
    if(!screen) { error=QStringLiteral("悬浮位置不在任何屏幕内。");return false; }
    FloatingWidgetConfig cfg;
    cfg.id=newId();
    cfg.title=action->title;
    cfg.actionId=id;
    cfg.panelButton=fromPanel;
    if(fromPanel)cfg.sourcePageId=sourcePageId;
    if(fromPanel){
        cfg.size=QSize(document_.panel.tileWidth+2,document_.panel.tileHeight+2);
        int nearest=std::numeric_limits<int>::max();
        for(const auto& window:std::as_const(floatingWindows_)){
            if(!window || !window->isVisible() || !window->config().panelButton)continue;
            const int distance=(window->geometry().center()-point).manhattanLength();
            if(distance<nearest){
                nearest=distance;
                cfg.size=window->size();
            }
        }
        cfg.opacity=100;
    }else cfg.size.setWidth(std::clamp(superSearch_.fontMetrics().horizontalAdvance(cfg.title)+28,96,280));
    const auto topLeft=center ? point-QPoint(cfg.size.width()/2,cfg.size.height()/2) : point;
    cfg.position=platform::clampWindowToScreen(topLeft,cfg.size,screen->availableGeometry());
    if(fromPanel){
        const auto placement=floatingPlacement(cfg,cfg.position,floatingConfigs_,visibleFloatingButtons(),screen->availableGeometry());
        cfg.position=placement.position;
        cfg.attachedTo=placement.attachedTo;
    }
    return addFloating(cfg,process,error);
}

bool Controller::floatPage(const QString& id,const QPoint& point,const QString& process,QString& error)
{
    const auto* page=palette_.localTextPage(id);
    auto* screen=QGuiApplication::screenAt(point);
    if(!page || !screen || quitting_){
        error=QStringLiteral("当前动作页或悬浮位置不可用。");
        return false;
    }
    FloatingWidgetConfig cfg;
    cfg.id=newId();
    cfg.kind=FloatingKind::ActionGrid;
    cfg.pageId=id;
    cfg.title=page->title;
    cfg.columns=4;
    cfg.opacity=100;
    cfg.size=QSize(document_.panel.tileWidth*4+2,document_.panel.tileHeight*(palette_.textPageSlotCount(id)/4)+30)
        .boundedTo(screen->availableGeometry().size());
    cfg.position=platform::clampWindowToScreen(point-QPoint(22,22),QSize(44,44),screen->availableGeometry());
    return addFloating(cfg,process,error);
}

QString Controller::floatingProcess() const
{
    const auto foreground=platform::foregroundWindow();
    if(platform::isExternalWindow(foreground))return platform::processName(foreground);
    if(superSearch_.isVisible() && platform::isExternalWindow(searchTarget_))
        return platform::processName(searchTarget_);
    if(platform::isExternalWindow(target_))return platform::processName(target_);
    return {};
}

bool Controller::addFloating(FloatingWidgetConfig cfg,const QString& process,QString& error)
{
    const auto names=triggerProcessNames(process);
    if(document_.panel.bindFloatingToProcess && names.size()==1)cfg.boundProcess=names.first();
    auto next=floatingConfigs_;
    next.append(cfg);
    if(!saveFloatingConfigs(next)) { error=QStringLiteral("悬浮窗配置保存失败。");return false; }
    floatingConfigs_=next;
    settings_.appendFloatingConfig(cfg);
    rebuildFloatingWindows();
    return true;
}

void Controller::refreshFloatingContent(FloatingWindow* window)
{
    const auto& cfg=window->config();
    if(!cfg.panelButton && cfg.pageId.isEmpty()){
        if(cfg.kind!=FloatingKind::ActionGrid && cfg.kind!=FloatingKind::ActionButton)return;
        const auto visible=cfg.kind==FloatingKind::ActionButton?QStringList{cfg.actionId}:cfg.actionIds;
        QMap<QString,QString> names;
        QMap<QString,QImage> images;
        for(const auto& id:visible){
            const auto* item=findAction(document_,id);
            if(!item)continue;
            names.insert(id,item->title);
            const auto image=actionImage(item->iconFile,item->icon,document_.panel.iconColor);
            if(!image.isNull())images.insert(id,image);
        }
        window->setActionTitles(names,images);
        return;
    }
    QString title;
    QStringList ids;
    if(cfg.panelButton){
        const auto* action=findAction(document_,cfg.actionId);
        if(!action)return;
        title=action->title;
        ids.append(cfg.actionId);
    }else{
        const auto* page=palette_.localTextPage(cfg.pageId);
        if(!page)return;
        title=page->title;
        ids=page->actionIds.mid(0,palette_.textPageSlotCount(cfg.pageId));
    }
    window->setPanelContent(title,ids,[this](QWidget* parent,const QString& id){
        return palette_.createTextFloatButton(parent,id);
    });
    window->setPanelBackground(QColor(document_.panel.backgroundColor),palette_.backgroundImage(),document_.panel.backgroundImageOpacity);
    window->setActionsEnabled(!busy());
}

bool Controller::closeFloatButtons(QString& error)
{
    QSet<QString> removed;
    auto next=floatingConfigs_;
    next.removeIf([&](const FloatingWidgetConfig& cfg){
        if(cfg.kind!=FloatingKind::ActionButton && cfg.kind!=FloatingKind::ActionGrid)return false;
        removed.insert(cfg.id);
        return true;
    });
    if(removed.isEmpty())return true;
    if(!saveFloatingConfigs(next)){
        error=QStringLiteral("悬浮窗配置保存失败，未关闭悬浮按钮。");
        return false;
    }
    floatingConfigs_=std::move(next);
    floatingWindows_.removeIf([&](const QPointer<FloatingWindow>& win){
        if(!win)return true;
        if(!removed.contains(win->config().id))return false;
        win->hide();
        win->deleteLater();
        return true;
    });
    dormantFloatingIds_.subtract(removed);
    settings_.removeFloatingConfigs(removed);
    return true;
}

void Controller::rebuildFloatingWindows()
{
    for (auto& fw : floatingWindows_) {
        if (fw) { fw->hide(); fw->deleteLater(); }
    }
    floatingWindows_.clear();
    const QString activeProc=floatingProcess();
    for (const auto& cfg : std::as_const(floatingConfigs_)) {
        if(dormantFloatingIds_.contains(cfg.id))continue;
        auto* win = new FloatingWindow(cfg);
        win->setAdornments(palette_.adornments());
        win->setActionsEnabled(!busy());
        connect(&palette_,&PaletteWindow::adornmentsChanged,win,&FloatingWindow::setAdornments);
        connect(win,&FloatingWindow::populateActionMenu,this,[this,win](QMenu* menu,const QString& id){
            const auto* action=findAction(document_,id);
            if(!action || quitting_ || busy())return;
            const auto valid=[owner=QPointer<Controller>(this),win,menu,id]{
                return owner && !owner->quitting_ && !owner->busy() && win->acceptsMenuChoice(menu) &&
                       findAction(owner->document_,id);
            };
            const auto choose=[win,id](const QString& params,bool debug){
                if(debug)emit win->debugRequested(id,params);
                else emit win->actionTriggered(id,params);
            };
            const auto& config=win->config();
            palette_.appendFloatingActionMenu(*menu,id,config.pageId.isEmpty()?config.sourcePageId:config.pageId,
                win->geometry().center(),floatingProcess(),config.parameters,valid,choose);
        });
        refreshFloatingContent(win);
        connect(win,&FloatingWindow::editRequested,this,[this](const QString& id){
            if(!quitting_ && !busy() && findAction(document_,id))editAction(id);
        });
        connect(win,&FloatingWindow::movePreview,this,[this](const QString& id,const QPoint& point){
            moveFloatingGroup(id,point,true);
        });
        connect(win,&FloatingWindow::moveCancelled,this,[this]{
            for(const auto& member:std::as_const(floatingWindows_))
                if(member && member->config().kind==FloatingKind::ActionButton)
                    member->move(member->config().position);
        });
        const auto runFloating=[this](const QString& actionId,const QString& params,bool debug){
            if(quitting_ || busy() || !findAction(document_,actionId))return;
            const auto foreground=platform::foregroundWindow();
            if(platform::isExternalWindow(foreground))target_=foreground;
            runWithParameters(actionId,params,debug,false);
        };
        connect(win,&FloatingWindow::actionTriggered,this,[runFloating](const QString& id,const QString& params){
            runFloating(id,params,false);
        });
        connect(win,&FloatingWindow::debugRequested,this,[runFloating](const QString& id,const QString& params){
            runFloating(id,params,true);
        });
        connect(win, &FloatingWindow::configChanged, this, [this,win](const FloatingWidgetConfig& updated) {
            auto next = floatingConfigs_;
            for (auto& existing : next) {
                if (existing.id != updated.id) continue;
                const auto original = existing;
                if(updated.kind==FloatingKind::ActionButton && original.position!=updated.position){
                    moveFloatingGroup(updated.id,updated.position,false);
                    return;
                }
                existing = updated;
                if (!saveFloatingConfigs(next)) {
                    const QSignalBlocker block(win);
                    win->applyConfig(original);
                    updateFloatingVisibility(floatingProcess());
                    return;
                }
                floatingConfigs_ = next;
                settings_.updateFloatingConfig(updated);
                if(original.boundProcess!=updated.boundProcess)updateFloatingVisibility(floatingProcess());
                return;
            }
        });
        connect(win, &FloatingWindow::closeRequested, this, [this](const QString& id) {
            auto next = floatingConfigs_;
            next.removeIf([&id](const FloatingWidgetConfig& c) { return c.id == id; });
            pruneFloatingLinks(next);
            if (!saveFloatingConfigs(next)) {
                updateFloatingVisibility(floatingProcess());
                return;
            }
            floatingConfigs_ = next;
            for (int i = floatingWindows_.size() - 1; i >= 0; --i) {
                if (!floatingWindows_[i] || floatingWindows_[i]->config().id == id) {
                    if (floatingWindows_[i]) {
                        floatingWindows_[i]->hide();
                        floatingWindows_[i]->deleteLater();
                    }
                    floatingWindows_.removeAt(i);
                }
            }
            for(const auto& window:std::as_const(floatingWindows_)){
                if(!window || window->config().attachedTo!=id)continue;
                window->setPlacement(window->config().position,{});
                settings_.updateFloatingConfig(window->config());
            }
            settings_.removeFloatingConfigs({id});
        });
        floatingWindows_.append(win);
    }
    updateFloatingVisibility(activeProc);
}

void Controller::updateFloatingVisibility(const QString& activeProcess)
{
    for (const auto& fw : floatingWindows_) {
        if (!fw) continue;
        using Visibility=ApplicationControlRequest::FloatVisibility;
        const auto kind=fw->config().kind;
        const bool button=kind==FloatingKind::ActionButton || kind==FloatingKind::ActionGrid;
        if(button)fw->setActiveProcess(activeProcess);
        const auto& cfg=fw->config();
        const bool available=(!cfg.panelButton || findAction(document_,cfg.actionId)) &&
                             (cfg.pageId.isEmpty() || palette_.localTextPage(cfg.pageId));
        const bool shouldShow=available && (button && floatVisibility_!=Visibility::Auto
            ? floatVisibility_==Visibility::Shown : fw->matchesProcess(activeProcess));
        if (shouldShow && !fw->isVisible()) fw->show();
        else if (!shouldShow && fw->isVisible()) fw->hide();
    }
}

void Controller::refreshMaintenanceViews()
{
    const QString dir = QFileInfo(store_.filePath()).absolutePath();
    settings_.setAutoStartChecked(StartupManager::isAutoStartEnabled(QStringLiteral("ActionPanel"), startupRegSubKey_));
    settings_.setBackupEntries(BackupManager::listBackups(dir + QStringLiteral("/backups")));
    settings_.setRecycledEntries(ActionRecycleBin::listRecycled(dir + QStringLiteral("/recycle")));
}

bool Controller::exportActionsToPackage(const QString& packagePath, QString& error)
{
    ActionPackageMeta meta;
    meta.name = QStringLiteral("ActionPanel 导出包");
    meta.author = QStringLiteral("ActionPanel");
    meta.version = QCoreApplication::applicationVersion();
    meta.description = QStringLiteral("包含 %1 个动作").arg(document_.actions.size());
    return ActionPackageManager::exportPackage(document_.actions, packagePath, meta, error);
}

bool Controller::importActionsFromPackage(const QString& packagePath, PackageConflictPolicy policy,
                                          QStringList& importedIds, QString& error)
{
    auto next = document_;
    if (!ActionPackageManager::importPackage(packagePath, next, policy, importedIds, nullptr, error))
        return false;
    for (const auto& id : importedIds)
        placeInGlobal(next, id);
    updateDocument(next, nullptr);
    return true;
}

void Controller::showClipboardHistory()
{
    if (!clipboardHistoryWindow_) {
        clipboardHistoryWindow_ = new ClipboardHistoryWindow(&clipboardHistory_, &editor_);
        connect(clipboardHistoryWindow_, &ClipboardHistoryWindow::modelChanged, this, [this] {
            clipboardHistory_.saveToFile(QFileInfo(store_.filePath()).absolutePath() + QStringLiteral("/clipboard-history.json"));
        });
    }
    clipboardHistoryWindow_->refreshList();
    clipboardHistoryWindow_->show();
    clipboardHistoryWindow_->raise();
    clipboardHistoryWindow_->activateWindow();
}

void Controller::showCredentialVault()
{
    if (!vaultDialog_) {
        vaultDialog_ = new CredentialVaultDialog(&vault_, &editor_);
        connect(vaultDialog_, &CredentialVaultDialog::vaultChanged, this, [this] {
            QString err;
            if (!vault_.saveToFile(QFileInfo(store_.filePath()).absolutePath() + QStringLiteral("/vault.dpapi.json"), err)) {
                status(err);
            }
        });
    }
    vaultDialog_->refreshTable();
    vaultDialog_->show();
    vaultDialog_->raise();
    vaultDialog_->activateWindow();
}

void Controller::showSuperSearch()
{
    showSearchWithPreset({});
}

void Controller::showSearchWithPreset(const QString& preset)
{
    prepareSearch(platform::foregroundWindow());
    superSearch_.presentCentered(preset);
}

bool Controller::controlApplication(const ApplicationControlRequest& request,ApplicationControlResult& result,QString& error)
{
    using Mode=ApplicationControlRequest::Mode;
    if (quitting_) { error=QStringLiteral("ActionPanel 正在退出。");return false; }
    if (request.mode==Mode::ResetKeyboard)return resetKeyboard(error);
    if (request.mode==Mode::ClipboardMenu) {
        if(showClipboardMenu())return true;
        error=QStringLiteral("剪贴板中没有可处理的文本、图片或本地文件。");
        return false;
    }
    if(request.mode==Mode::RunLastAction){
        if(!runner_.canRepeatFrom(request.callerId)){
            error=QStringLiteral("不能嵌套调用上次动作。");
            return false;
        }
        // Keep the wrapper out of repeat history, even if it handles a failure.
        pendingAction_={};
        const auto previous=lastAction_;
        const auto* action=findAction(document_,previous.id);
        if(!action){error=QStringLiteral("尚无可再次运行的动作。");return false;}
        return runner_.repeatAction(withPublicSubprograms(document_,*action),previous.parameters,request.target,request.cancelled,error);
    }
    if(request.mode==Mode::ToggleTextFloat)
        return enableTextFloat(!textFloatAction_ || !textFloatAction_->isChecked(),error);
    if (request.mode==Mode::TogglePause) {
        if(!pauseAction_) { error=QStringLiteral("暂停命令不可用。");return false; }
        pauseAction_->toggle();
        return trigger_.isPaused()==pauseAction_->isChecked();
    }
    if (request.mode==Mode::StopAllActions) {
        const QScopedValueRollback<bool> guard(stoppingFromWorkflow_,true);
        cancelExecution();
        return true;
    }
    if (request.mode==Mode::CloseFloatButtons)return closeFloatButtons(error);
    if (request.mode==Mode::FloatAction) {
        const auto id=resolveActionSelector(document_,request.selector,error);
        const auto process=platform::isExternalWindow(request.target)?platform::processName(request.target):floatingProcess();
        return !id.isEmpty() && floatAction(id,request.position,false,error,process);
    }
    if (request.mode==Mode::ToggleFloatButtons) {
        using Visibility=ApplicationControlRequest::FloatVisibility;
        if(request.visibility==Visibility::Toggle)
            floatVisibility_=floatVisibility_==Visibility::Hidden ? Visibility::Auto : Visibility::Hidden;
        else floatVisibility_=request.visibility;
        updateFloatingVisibility(floatingProcess());
        return true;
    }
    if (request.mode==Mode::GetActionInfo) {
        const auto* action=findAction(document_,request.selector);
        if (!action) {
            error=QStringLiteral("未找到动作 ID：%1").arg(request.selector);
            return false;
        }
        result.actionTitle=action->title;
        result.actionIcon=action->iconFile.isEmpty() ? action->icon : action->iconFile;
        return true;
    }
    if (request.mode==Mode::EditAction) {
        const auto id=resolveActionSelector(document_,request.selector,error);
        return !id.isEmpty() && editAction(id);
    }
    if (request.mode==Mode::Settings) {
        showSettings();
        return settings_.isVisible();
    }
    if (request.mode==Mode::Panel) {
        auto target=request.target;
        if (request.activateWindow) {
            const auto pointed=windowAtPoint(QCursor::pos());
            if (platform::isExternalWindow(pointed)) {
                platform::restoreWindow(pointed);
                target=pointed;
            }
        }
        if (platform::isExternalWindow(target)) target_=target;
        refreshPaletteContext();
        palette_.present(request.atCursor);
        return true;
    }
    if (request.mode==Mode::Page) return palette_.loadPage(request.selector,error);
    if (request.mode==Mode::ToggleLock) {
        palette_.toggleContextLock();
        return true;
    }
    if (request.mode==Mode::Dashboard || request.mode==Mode::Manager || request.mode==Mode::Circle ||
        request.mode==Mode::Scene || request.mode==Mode::LockedScene) {
        // Management can open a page-less or host-specific profile by ID.
        QString profile;
        if (!request.selector.isEmpty()) {
            if (request.mode==Mode::Manager && findProfile(document_,request.selector))
                profile=request.selector;
            else profile=profileForIdentifier(document_,request.selector);
            if (profile.isEmpty()) {
                error=QStringLiteral("未找到可用场景：%1").arg(request.selector);
                return false;
            }
        }
        if(request.mode==Mode::Dashboard){
            if(profile.isEmpty()){
                profile=palette_.contextLocked() ? palette_.contextProfile()
                    : profileForContext(document_,platform::processName(request.target),
                                        platform::windowSurface(request.target),detectBrowserUrl(request.target),QSysInfo::machineHostName());
            }
            if(!palette_.presentDashboard(profile,error))return false;
            if(platform::isExternalWindow(request.target))target_=request.target;
            return true;
        }
        if (request.mode==Mode::Manager) {
            showManager();
            if (!profile.isEmpty()) manager_.selectProfile(profile);
            return manager_.isVisible();
        }
        if (request.mode==Mode::Circle) {
            if (profile.isEmpty()) profile=circleProfileForContext(document_,platform::processName(request.target),
                                                                   platform::windowSurface(request.target));
            if (!circle_.presentAt(QCursor::pos(),profile,true)) {
                error=QStringLiteral("该场景未启用轮盘菜单。");
                return false;
            }
            return true;
        }
        const auto* scene=findProfile(document_,profile);
        if (!scene || availablePageIds(document_,*scene,QSysInfo::machineHostName()).isEmpty()) {
            error=QStringLiteral("该场景在本机没有可用动作页。");
            return false;
        }
        const bool lock=request.mode==Mode::LockedScene;
        if (palette_.contextLocked()!=lock) palette_.toggleContextLock();
        palette_.selectContext(profile,true);
        palette_.present(document_.panel.keyboardAtCursor);
        return true;
    }
    if (request.mode==Mode::Close) {
        superSearch_.hide();
        return true;
    }
    QString provider;
    if (request.mode==Mode::Current || request.mode==Mode::Specified) {
        provider=request.mode==Mode::Current ? request.selector : resolveActionSelector(document_,request.selector,error);
        if (provider.isEmpty()) {
            if (error.isEmpty()) error=QStringLiteral("当前动作不可用。");
            return false;
        }
        const auto* action=findAction(document_,provider);
        if (!action) { error=QStringLiteral("实时搜索动作已不存在。");return false; }
        if (!action->supportsRealtimeSearch) {
            error=QStringLiteral("动作「%1」未开启“支持实时搜索”。").arg(action->title);
            return false;
        }
    }
    prepareSearch(platform::isExternalWindow(request.target) ? request.target : platform::foregroundWindow());
    return superSearch_.presentFromWorkflow(provider,request.query,error);
}

void Controller::prepareSearch(platform::Window foreground)
{
    if (platform::isExternalWindow(foreground) || !superSearch_.isVisible()) {
        searchTarget_ = platform::isExternalWindow(foreground) ? foreground : 0;
        searchFocus_=searchTarget_ ? platform::focusedControl(searchTarget_) : 0;
        DWORD process=0;
        if (searchTarget_) GetWindowThreadProcessId(reinterpret_cast<HWND>(searchTarget_),&process);
        searchProcessId_=process;
        superSearch_.engine().setTextCommandSource(&automation_,searchTarget_ ? platform::processName(searchTarget_) : QString());
        superSearch_.setExplorerTarget(searchTarget_);
        superSearch_.setFileDialogTarget(platform::captureFileDialog(searchTarget_));
        superSearch_.setSnippetTargetAvailable(searchFocus_ && searchProcessId_ &&
                                                platform::windowSurface(searchTarget_).isEmpty());
    }
    superSearch_.setDocument(document_);
}

void Controller::applyEnhancedSettings()
{
    trigger_.setSelectionAssistEnabled(document_.panel.selectionAssistEnabled);
    trigger_.setLeftButtonAssistRules(document_.panel.leftButtonAssistRules);
    trigger_.setLeftButtonAssistExcludedProcesses(document_.panel.leftButtonAssistExcludedProcesses);
    trigger_.setEdgeTriggerEnabled(document_.panel.edgeHotCorner);
    clipboardHistory_.setExcludedProcesses(document_.panel.clipboardExcludedProcesses);
    const auto& panel = document_.panel;
    if (!panel.webSocketEnabled) {
        webSocketService_.stop();
        settings_.setWebSocketStatus(QStringLiteral("服务已停止"));
    } else {
        QString error;
        const auto identity = panel.webSocketSecure
            ? store_.filePath() + QStringLiteral(".wss.dpapi") : QString();
        const auto folder = panel.webSocketReceiveFiles
            ? (panel.webSocketReceiveFolder.isEmpty() ? WebSocketService::defaultReceiveFolder()
                                                     : panel.webSocketReceiveFolder) : QString();
        using Mode = WebSocketService::ClipboardMode;
        const auto mode = !panel.webSocketClipboard ? Mode::Disabled
                         : panel.webSocketPaste ? Mode::CopyAndPaste : Mode::Copy;
        if (!webSocketService_.start(static_cast<quint16>(panel.webSocketPort),
                                     panel.webSocketLan, panel.webSocketCode, error, identity, folder, mode)) {
            settings_.setWebSocketStatus(error);
            log("WEBSOCKET_SERVICE_ERROR " + error);
        }
    }
    if (remoteOverride_.value_or(panel.remoteDashboardEnabled)) {
        const auto port = static_cast<quint16>(std::clamp(panel.remoteDashboardPort,1024,65535));
        if (!remoteDashboard_.isRunning() || remoteDashboard_.port() != port ||
            remoteDashboard_.authToken() != panel.remoteDashboardToken.trimmed()) {
            QString error;
            if (!startRemoteDashboard(port,panel.remoteDashboardToken,error))
                log("REMOTE_DASHBOARD_ERROR " + error);
        } else {
            refreshRemoteDashboard();
        }
    } else {
        stopRemoteDashboard();
    }
}

void Controller::refreshRemoteDashboard(const QString& error)
{
    const bool running = remoteDashboard_.isRunning();
    const auto port = running ? int(remoteDashboard_.port()) : document_.panel.remoteDashboardPort;
    if (remoteAction_) {
        remoteAction_->setChecked(running);
        remoteAction_->setText(QStringLiteral("局域网手机遥控 (%1)").arg(port));
        copyRemoteAction_->setEnabled(running);
    }
    QString state = error;
    if (state.isEmpty()) {
        state = running ? QStringLiteral("正在监听端口 %1 · %2").arg(port).arg(
            remoteDashboard_.authToken().isEmpty() ? QStringLiteral("未设置访问令牌") : QStringLiteral("已设置访问令牌"))
            : QStringLiteral("遥控服务已停止");
        if (remoteOverride_.has_value() && *remoteOverride_ != document_.panel.remoteDashboardEnabled)
            state += QStringLiteral("（临时切换）");
    }
    palette_.setPhoneConnectionAvailable(running);
    settings_.setRemoteDashboardStatus(state,running);
}

void Controller::refreshPushMenu()
{
    palette_.setPushStatus(pushProfile_.account,pushClient_.description(),pushClient_.active(),
                           pushClient_.state()==PushClient::State::Online,pushClient_.deviceActivity());
    if (pushDialog_) {
        if (auto* state=pushDialog_->findChild<QLabel*>("pushProfileStatus"))
            state->setText(pushClient_.description());
    }
}

void Controller::showPushProfile(bool connectNow)
{
    if (!palette_.pinned()) palette_.hide();
    if (pushDialog_ && pushDialog_->isVisible()) {
        pushDialog_->raise();
        pushDialog_->activateWindow();
        return;
    }
    auto* dialog=new QDialog(&editor_);
    pushDialog_=dialog;
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setObjectName("pushProfile");
    dialog->setWindowTitle(QStringLiteral("用户中心 · 推送服务"));
    dialog->setMinimumWidth(470);
    auto* layout=new QVBoxLayout(dialog);
    layout->setContentsMargins(22,20,22,18);
    layout->setSpacing(12);
    auto* info=new QLabel(QStringLiteral("连接自己的 ActionPanel 中继，从手机网页向这台电脑推送文字。"));
    info->setWordWrap(true);
    layout->addWidget(info);
    auto* form=new QFormLayout;
    auto field=[form](const QString& label,const char* name,const QString& value) {
        auto* edit=new QLineEdit(value);
        edit->setObjectName(name);
        form->addRow(label,edit);
        return edit;
    };
    auto* endpoint=new QLineEdit(pushProfile_.endpoint.toString());
    endpoint->setObjectName("pushEndpoint");
    endpoint->setPlaceholderText("wss://example.org/ws");
    endpoint->setMinimumWidth(endpoint->fontMetrics().horizontalAdvance("ws://127.0.0.1:18777/ws")+36);
    auto* scan=new QPushButton(QStringLiteral("手机扫码"));
    scan->setObjectName("pushScan");
    scan->setAutoDefault(false);
    auto* service=new QHBoxLayout;
    service->addWidget(endpoint,1);
    service->addWidget(scan);
    form->addRow(QStringLiteral("服务地址"),service);
    auto* user=field(QStringLiteral("用户"),"pushUser",pushProfile_.account);
    auto* device=field(QStringLiteral("设备"),"pushDevice",pushProfile_.device.isEmpty()
                        ? QSysInfo::machineHostName() : pushProfile_.device);
    auto* code=field(QStringLiteral("推送验证码"),"pushCode",pushProfile_.code);
    code->setEchoMode(QLineEdit::Password);
    layout->addLayout(form);
    auto* allow=new QCheckBox(QStringLiteral("允许推送文字替换本机剪贴板内容"));
    allow->setObjectName("pushAllowCopy");
    allow->setChecked(pushProfile_.allowCopy);
    layout->addWidget(allow);
    auto* reopen=new QCheckBox(QStringLiteral("启动 ActionPanel 时自动连接"));
    reopen->setObjectName("pushAutoConnect");
    reopen->setChecked(pushProfile_.autoConnect);
    layout->addWidget(reopen);
    auto* state=new QLabel(pushClient_.description());
    state->setTextFormat(Qt::PlainText);
    state->setWordWrap(true);
    state->setObjectName("pushProfileStatus");
    for (auto* edit : {endpoint,user,device,code})
        connect(edit,&QLineEdit::textChanged,state,[this,state]{ state->setText(pushClient_.description()); });
    layout->addWidget(state);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    auto* save=buttons->addButton(QStringLiteral("保存"),QDialogButtonBox::AcceptRole);
    auto* open=buttons->addButton(QStringLiteral("保存并连接"),QDialogButtonBox::ActionRole);
    auto* clear=buttons->addButton(QStringLiteral("清除本机配置…"),QDialogButtonBox::ResetRole);
    clear->setObjectName("pushClear");
    clear->setAutoDefault(false);
    const auto profilePath=store_.filePath()+".push.dpapi";
    clear->setVisible(!pushProfile_.endpoint.isEmpty() || QFileInfo::exists(profilePath));
    connect(clear,&QPushButton::clicked,dialog,[=,this] {
        auto* prompt=new QMessageBox(QMessageBox::Question,QStringLiteral("清除本机推送配置"),
            QStringLiteral("断开推送并移除本机保存的中继地址、用户、设备、验证码和权限设置？"),
            QMessageBox::Yes|QMessageBox::Cancel,dialog);
        prompt->setObjectName("pushClearConfirm");
        prompt->setAttribute(Qt::WA_DeleteOnClose);
        prompt->setInformativeText(QStringLiteral("此操作立即生效。其他电脑、中继和本机动作不受影响。"));
        prompt->button(QMessageBox::Yes)->setText(QStringLiteral("清除并断开"));
        prompt->button(QMessageBox::Cancel)->setText(QStringLiteral("取消"));
        prompt->setDefaultButton(QMessageBox::Cancel);
        connect(prompt,&QDialog::finished,dialog,[=,this](int result) {
            if (result!=QMessageBox::Yes) return;
            if (QFileInfo::exists(profilePath) && !QFile::remove(profilePath)) {
                state->setText(QStringLiteral("无法删除本机推送配置，原设置已保留。请检查文件权限后重试。"));
                return;
            }
            pushProfile_={};
            pushClient_.stop();
            endpoint->setText(QString());
            user->setText(QString());
            device->setText(QSysInfo::machineHostName());
            code->setText(QString());
            allow->setChecked(false);
            reopen->setChecked(false);
            clear->hide();
            state->setText(QStringLiteral("本机推送配置已清除，已断开。可重新填写并保存。"));
            endpoint->setFocus(Qt::OtherFocusReason);
        });
        prompt->open();
    });
    save->setObjectName("pushSave");
    open->setObjectName("pushSaveConnect");
    open->setProperty("accentRole","primary");
    (connectNow?open:save)->setDefault(true);
    connect(buttons,&QDialogButtonBox::rejected,dialog,&QDialog::reject);
    const auto formProfile=[=] {
        return PushProfile{QUrl(endpoint->text().trimmed(),QUrl::StrictMode),user->text().trimmed(),
            device->text().trimmed(),code->text(),allow->isChecked(),reopen->isChecked()};
    };
    connect(scan,&QPushButton::clicked,dialog,[=] {
        const auto profile=formProfile();
        QString error;
        if (!profile.validate(error)) {
            state->setText(error);
            return;
        }
        const auto url=profile.toolUrl();
        auto host=url.host().toLower();
        if (host.endsWith('.')) host.chop(1);
        if (host=="localhost" || host.endsWith(".localhost") || QHostAddress(host).isLoopback() ||
            QHostAddress(host)==QHostAddress::AnyIPv4 || QHostAddress(host)==QHostAddress::AnyIPv6) {
            state->setText(QStringLiteral("本机地址仅供电脑测试。请配置手机可访问的 HTTPS 站点，并填写对应的 wss 地址。"));
            return;
        }
        const auto encoded=url.toEncoded();
        const auto image=connectionQrImage(encoded,252);
        auto* preview=new QDialog(dialog);
        preview->setObjectName("pushScanDialog");
        preview->setWindowTitle(QStringLiteral("手机扫码打开推送工具"));
        preview->setAttribute(Qt::WA_DeleteOnClose);
        preview->setMinimumWidth(400);
        auto* column=new QVBoxLayout(preview);
        column->setContentsMargins(20,18,20,16);
        column->setSpacing(12);
        auto* help=new QLabel(image.isNull() ? QStringLiteral("网址过长，请复制下方地址，在手机浏览器中打开。") :
            QStringLiteral("用手机相机扫码，在浏览器中打开推送工具。请核对站点，再填写用户和推送验证码。"));
        help->setWordWrap(true);
        column->addWidget(help);
        auto* qr=new QLabel;
        qr->setObjectName("pushToolQr");
        qr->setAlignment(Qt::AlignCenter);
        qr->setStyleSheet("background:white;padding:8px;");
        if (!image.isNull()) qr->setPixmap(QPixmap::fromImage(image));
        else qr->hide();
        column->addWidget(qr);
        auto* address=new QLineEdit(QString::fromLatin1(encoded));
        address->setObjectName("pushToolAddress");
        address->setReadOnly(true);
        address->setCursorPosition(0);
        column->addWidget(address);
        auto* actions=new QDialogButtonBox(QDialogButtonBox::Close);
        actions->button(QDialogButtonBox::Close)->setText(QStringLiteral("关闭"));
        auto* copy=actions->addButton(QStringLiteral("复制网址"),QDialogButtonBox::ActionRole);
        copy->setObjectName("pushToolCopy");
        connect(copy,&QPushButton::clicked,preview,[address,copy] {
            QApplication::clipboard()->setText(address->text());
            copy->setText(QStringLiteral("已复制"));
        });
        connect(actions,&QDialogButtonBox::rejected,preview,&QDialog::reject);
        connect(preview,&QDialog::finished,qr,&QLabel::clear);
        column->addWidget(actions);
        preview->open();
    });
    const auto commit=[=,this](bool start) {
        const auto next=formProfile();
        QString error;
        if (!next.save(profilePath,error)) {
            state->setText(error);
            return;
        }
        const bool reconnect=pushClient_.active() && next!=pushProfile_;
        pushProfile_=next;
        if (start || reconnect) pushClient_.start(pushProfile_);
        else refreshPushMenu();
        dialog->accept();
    };
    connect(save,&QPushButton::clicked,dialog,[commit]{ commit(false); });
    connect(open,&QPushButton::clicked,dialog,[commit]{ commit(true); });
    layout->addWidget(buttons);
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}

void Controller::showPhoneConnection()
{
    if (!palette_.pinned()) palette_.hide();
    if (!remoteDashboard_.isRunning()) {
        showSettings();
        settings_.selectPageByIdentifier("ecosystem");
        return;
    }
    if (!phoneConnection_) {
        auto* dialog = new PhoneConnectionDialog(&editor_);
        phoneConnection_ = dialog;
        dialog->setWindowIcon(appIcon());
        const auto refresh = [this,dialog] {
            dialog->setAddresses(remoteDashboard_.phoneAddresses(),remoteDashboard_.selectedPhoneAddress(),true);
        };
        connect(dialog,&PhoneConnectionDialog::refreshRequested,this,refresh);
        connect(dialog,&PhoneConnectionDialog::addressChosen,this,[this,dialog,refresh](const QString& address) {
            if (!remoteDashboard_.selectPhoneAddress(address)) {
                refresh();
                return;
            }
            const auto url = remoteDashboard_.accessUrl();
            if (QUrl(url).host()!=address) {
                refresh();
                return;
            }
            dialog->showConnection(address,remoteDashboard_.port(),url,!remoteDashboard_.authToken().isEmpty());
        });
        connect(dialog,&PhoneConnectionDialog::copyRequested,this,[this,dialog,refresh] {
            const auto url = remoteDashboard_.accessUrl();
            if (dialog->displayedAddress().isEmpty() || QUrl(url).host()!=dialog->displayedAddress()) {
                refresh();
                return;
            }
            QApplication::clipboard()->setText(url);
            status(QStringLiteral("手机遥控连接地址已复制。"));
        });
    }
    phoneConnection_->setAddresses(remoteDashboard_.phoneAddresses(),remoteDashboard_.selectedPhoneAddress());
    phoneConnection_->show();
    phoneConnection_->raise();
    phoneConnection_->activateWindow();
}

void Controller::toggleRemoteDashboard()
{
    if (remoteDashboard_.isRunning()) {
        remoteOverride_ = false;
        stopRemoteDashboard();
        status(QStringLiteral("局域网遥控已停止"));
        return;
    }
    const auto& panel = document_.panel;
    QString error;
    remoteOverride_ = true;
    if (!startRemoteDashboard(static_cast<quint16>(panel.remoteDashboardPort),panel.remoteDashboardToken,error)) {
        remoteOverride_.reset();
        status(error);
        return;
    }
    status(QStringLiteral("局域网遥控已启动，可从托盘复制连接地址。"));
}

QString Controller::detectBrowserUrl(platform::Window hwnd) const
{
    if (!hwnd) return {};
    bool hasUrlProfile = false;
    for (const auto& p : document_.profiles) {
        if (!p.urlPattern.trimmed().isEmpty()) { hasUrlProfile = true; break; }
    }
    if (!hasUrlProfile) return {};
    const QString proc = platform::processName(hwnd).toLower();
    if (proc == QStringLiteral("chrome") || proc == QStringLiteral("msedge")
        || proc == QStringLiteral("firefox") || proc == QStringLiteral("brave")
        || proc == QStringLiteral("vivaldi") || proc == QStringLiteral("opera")) {
        return queryBrowserUrlViaUia(hwnd);
    }
    return {};
}

bool Controller::startRemoteDashboard(quint16 port, const QString& token, QString& error)
{
    if (phoneConnection_) phoneConnection_->close();
    const bool started = remoteDashboard_.start(port,token,error);
    refreshRemoteDashboard(error);
    return started;
}

void Controller::stopRemoteDashboard()
{
    if (phoneConnection_) phoneConnection_->close();
    remoteDashboard_.stop();
    refreshRemoteDashboard();
}

void Controller::checkUpdatesNow()
{
    silentUpdateCheck_ = false;
    status(QStringLiteral("正在检查最新版本…"));
    updateChecker_.checkLatestAsync(QStringLiteral("jettcck/ActionPanel"), QCoreApplication::applicationVersion(),
                                    document_.panel.updateMirrorMode, document_.panel.updateCustomMirror);
}

void Controller::checkUpdatesSilent()
{
    silentUpdateCheck_ = true;
    updateChecker_.checkLatestAsync(QStringLiteral("jettcck/ActionPanel"), QCoreApplication::applicationVersion(),
                                    document_.panel.updateMirrorMode, document_.panel.updateCustomMirror);
}

void Controller::startMirrorAutoUpdate(const UpdateInfo& info)
{
    if (updateProgress_) {
        updateProgress_->deleteLater();
    }
    updateProgress_ = new QProgressDialog(QStringLiteral("正在连接镜像源下载更新…"), QStringLiteral("取消"), 0, 100, &settings_);
    updateProgress_->setWindowTitle(QStringLiteral("ActionPanel 自动更新 (%1)").arg(info.latestVersion));
    updateProgress_->setWindowModality(Qt::NonModal);
    updateProgress_->setAutoClose(false);
    updateProgress_->setAutoReset(false);
    updateProgress_->setMinimumDuration(0);
    connect(updateProgress_, &QProgressDialog::canceled, &updateChecker_, &UpdateChecker::cancelDownload);
    updateProgress_->show();

    const QString stagingDir = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
        .filePath(QStringLiteral("ActionPanelUpdate"));
    updateChecker_.downloadAndVerifyAsync(info, document_.panel.updateMirrorMode,
                                          document_.panel.updateCustomMirror, stagingDir);
}

bool Controller::importActionFromShareCode(const QString& code, QString& outActionId, QString& error)
{
    Action decoded;
    if (!ActionShareCodec::decodeAction(code, decoded, error))
        return false;
    decoded.id = newId();
    auto next = document_;
    next.actions.append(decoded);
    placeInGlobal(next, decoded.id);
    updateDocument(next, nullptr);
    outActionId = decoded.id;
    return true;
}

QString Controller::exportActionToShareCode(const QString& actionId, QString& error) const
{
    const auto* act = findAction(document_, actionId);
    if (!act) {
        error = QStringLiteral("未找到指定动作。");
        return {};
    }
    return ActionShareCodec::encodeAction(*act, error);
}

void Controller::refreshSyncStatus()
{
    using State = PaletteWindow::SyncState;
    auto state = State::Idle;
    QString text;
    if (syncing_) {
        state = State::Running;
        text = QStringLiteral("正在同步…");
    } else if (syncPending_) {
        state = State::Pending;
        text = QStringLiteral("待同步数据：1 份配置    等待手动同步");
    } else if (!syncHistory_.isEmpty() && syncHistory_.first().failed()) {
        state = State::Failed;
        text = QStringLiteral("同步出错，请查看下方记录。");
    } else if (document_.panel.syncFolder.trimmed().isEmpty()) {
        text = QStringLiteral("请选择同步目录");
    } else {
        text = syncHistory_.isEmpty() ? QStringLiteral("尚未同步")
                                      : QStringLiteral("上次同步成功");
    }
    palette_.setSyncState(state);
    settings_.setSyncStatus(text, syncing_);
}

void Controller::refreshSyncHistory()
{
    QStringList lines;
    if (!syncHistoryError_.isEmpty()) lines.append(syncHistoryError_);
    for (const auto& record : std::as_const(syncHistory_)) {
        const auto result = record.failed() ? QStringLiteral("失败") :
            record.direction == "pulled" ? QStringLiteral("成功 · 拉取") :
            record.direction == "pushed" ? QStringLiteral("成功 · 推送") : QStringLiteral("成功 · 无变化");
        lines.append(record.time.toLocalTime().toString("yyyy-MM-dd HH:mm:ss") + "  " + result
                     + '\n' + record.message);
    }
    settings_.setSyncHistory(lines.join("\n\n"));
    refreshSyncStatus();
}

void Controller::startFolderSync(const QString& folder)
{
    if (syncing_ || quitting_) return;
    syncing_ = true;
    syncPending_ = false;
    refreshSyncStatus();
    if (dirty_ && !save()) {
        FolderSyncPlan failure;
        failure.result.message = QStringLiteral("保存当前配置失败，未同步。");
        finishFolderSync(failure);
        return;
    }
    auto* watcher = new QFutureWatcher<FolderSyncPlan>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        watcher->deleteLater();
        if (!quitting_) finishFolderSync(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run(&FolderSyncManager::prepare, store_.filePath(), folder));
}

void Controller::finishFolderSync(const FolderSyncPlan& plan)
{
    QString error;
    SyncResult result;
    if (plan.result.direction == "pulled" &&
        (syncPending_ || dirty_ || (settings_.isVisible() && (!settings_.apply() || syncPending_)))) {
        result.message = QStringLiteral("等待同步时本机设置有变化，请保存后重试。");
    } else {
        result = FolderSyncManager::finish(store_.filePath(), plan, error);
        if (result.ok && result.direction == "pulled") {
            Document reloaded;
            if (!store_.load(reloaded, error)) {
                result = {false, {}, QStringLiteral("重新读取配置失败：%1").arg(error)};
            } else {
                updateDocument(reloaded, nullptr, true);
                syncPending_ = false;
                settings_.refreshSettings(reloaded.panel, reloaded.hotkey);
                refreshMaintenanceViews();
            }
        }
    }
    syncing_ = false;
    if (!result.ok) syncPending_ = false;
    syncHistory_.prepend({QDateTime::currentDateTimeUtc(),
                          result.ok ? result.direction : QStringLiteral("failed"), result.message.left(512)});
    if (syncHistory_.size() > FolderSyncManager::HistoryLimit) syncHistory_.removeLast();
    if (!FolderSyncManager::saveHistory(store_.filePath(), syncHistory_, syncHistoryError_))
        syncHistoryError_ = QStringLiteral("同步历史未保存：%1").arg(syncHistoryError_);
    refreshSyncHistory();
    settings_.setMaintenanceStatus(result.message);
    status(result.message);
}

} // namespace ap
