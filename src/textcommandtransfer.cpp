#include "settingswindow.h"

#include <memory>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHostAddress>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTimer>
#include <QUrl>

namespace ap {
namespace {
bool validPackageUrl(const QUrl& url)
{
    if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() || url.hasFragment()) return false;
    return url.scheme() == "https" || (url.scheme() == "http" && QHostAddress(url.host()).isLoopback());
}
}

void SettingsWindow::transferTextCommands(bool upload)
{
    const auto selected = upload ? selectedTextCommands() : QVector<TextCommandRule>{};
    QByteArray package;
    QString error;
    if (upload && !encodeTextCommandPackage(selected, package, error)) {
        setAutomationStatus(selected.isEmpty() ? QStringLiteral("请选择要分享的文本指令。") : error);
        return;
    }
    QDialog dialog(this);
    dialog.setObjectName("textCommandTransferDialog");
    dialog.setWindowTitle(upload ? QStringLiteral("分享文本指令") : QStringLiteral("下载文本指令"));
    dialog.resize(530, 220);
    auto* form = new QFormLayout(&dialog);
    auto* help = new QLabel(upload
        ? QStringLiteral("已选 %1 条。填写支持 PUT 上传和 GET 下载的 HTTPS 目录。标题决定文件名，分享前请核对下方内容。").arg(selected.size())
        : QStringLiteral("粘贴 ActionPanel 文本指令包的 HTTPS 直链。下载后可预览并选择规则，保存后生效。"));
    help->setWordWrap(true);
    form->addRow(help);
    auto* address = new QLineEdit;
    address->setObjectName("textCommandTransferUrl");
    address->setPlaceholderText(upload ? "https://example.org/packages/" : "https://example.org/packages/demo.aptext.json");
    if (!upload) {
        const auto pasted = QApplication::clipboard()->text().trimmed();
        if (validPackageUrl(QUrl(pasted, QUrl::StrictMode))) address->setText(pasted);
    }
    form->addRow(upload ? QStringLiteral("分享目录") : QStringLiteral("配置包链接"), address);
    auto* title = new QLineEdit;
    title->setObjectName("textCommandTransferTitle");
    title->setMaxLength(80);
    form->addRow(QStringLiteral("配置包标题"), title);
    form->setRowVisible(title, upload);
    auto* overwrite = new QCheckBox(QStringLiteral("更新同名配置包（覆盖原内容）"));
    overwrite->setObjectName("textCommandTransferOverwrite");
    form->addRow(overwrite);
    form->setRowVisible(overwrite, upload);
    if (upload) {
        title->setText(selected.first().group);
        auto* preview = new QPlainTextEdit(QString::fromUtf8(package));
        preview->setObjectName("textCommandTransferPreview");
        preview->setReadOnly(true);
        preview->setMaximumHeight(160);
        form->addRow(preview);
    }
    auto* status = new QLabel;
    status->setObjectName("textCommandTransferStatus");
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    form->addRow(status);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto* submit = buttons->button(QDialogButtonBox::Ok);
    submit->setText(upload ? QStringLiteral("分享") : QStringLiteral("下载并预览"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    form->addRow(buttons);

    QVector<TextCommandRule> received;
    QUrl target;
    bool published = false;
    const auto setBusy = [&](bool busy) {
        submit->setEnabled(!busy);
        address->setReadOnly(busy || published);
        title->setEnabled(!busy && !published);
        overwrite->setEnabled(!busy && !published);
    };
    QNetworkAccessManager network;
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        if (published) {
            QApplication::clipboard()->setText(target.toString(QUrl::FullyEncoded));
            setAutomationStatus(QStringLiteral("配置包链接已复制。"));
            dialog.accept();
            return;
        }
        target = QUrl(address->text().trimmed(), QUrl::StrictMode);
        if (!validPackageUrl(target) || (upload && target.hasQuery())) {
            status->setText(upload ? QStringLiteral("请输入 HTTPS 目录地址，不含账号、查询或片段。")
                                   : QStringLiteral("请输入有效的 HTTPS 配置包链接。"));
            return;
        }
        if (upload) {
            const auto name = title->text().trimmed();
            if (name.isEmpty() || name == "." || name == ".." || name.contains('/') || name.contains('\\')) {
                status->setText(QStringLiteral("请输入有效标题，不能包含路径分隔符。"));
                return;
            }
            auto path = target.path(QUrl::FullyEncoded);
            if (!path.endsWith('/')) path += '/';
            path += QString::fromLatin1(QUrl::toPercentEncoding(name)) + ".aptext.json";
            target.setPath(path, QUrl::StrictMode);
        }
        QNetworkRequest request(target);
        request.setTransferTimeout(15000);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        request.setRawHeader("Accept", "application/json");
        if (upload) {
            request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json; charset=utf-8");
            request.setRawHeader(overwrite->isChecked() ? "If-Match" : "If-None-Match", "*");
        }
        setBusy(true);
        status->setText(upload ? QStringLiteral("正在上传…") : QStringLiteral("正在下载…"));
        auto* reply = upload ? network.put(request, package) : network.get(request);
        reply->setReadBufferSize(textCommandPackageMaxBytes + 1);
        connect(&dialog, &QDialog::rejected, reply, [reply, &dialog] {
            reply->disconnect(&dialog);
            if (!reply->isFinished()) reply->abort();
        });
        auto bytes = std::make_shared<QByteArray>();
        const auto drain = [reply, bytes] {
            if (!reply->isOpen() || bytes->size() > textCommandPackageMaxBytes) return;
            while (reply->bytesAvailable() > 0 && bytes->size() <= textCommandPackageMaxBytes) {
                const auto chunk = reply->read(textCommandPackageMaxBytes + 1 - bytes->size());
                if (chunk.isEmpty()) break;
                bytes->append(chunk);
            }
            if (bytes->size() > textCommandPackageMaxBytes && !reply->isFinished()) reply->abort();
        };
        connect(reply, &QNetworkReply::readyRead, &dialog, drain);
        QTimer::singleShot(30000, reply, [reply] {
            if (!reply->isFinished()) reply->abort();
        });
        connect(reply, &QNetworkReply::finished, &dialog, [&, reply, bytes, drain] {
            reply->deleteLater();
            drain();
            setBusy(false);
            const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (bytes->size() > textCommandPackageMaxBytes) {
                status->setText(QStringLiteral("响应超过 2 MiB。"));
            } else if (upload && code == 412) {
                status->setText(overwrite->isChecked() ? QStringLiteral("同名配置包不存在，请取消更新选项。")
                                                       : QStringLiteral("该标题已存在，可改名或选择更新。"));
            } else if (code >= 300 && code < 400) {
                status->setText(QStringLiteral("链接发生跳转，请填写最终的直链。"));
            } else if (reply->error() != QNetworkReply::NoError || (code != 200 && !(upload && (code == 201 || code == 204)))) {
                status->setText(QStringLiteral("传输失败（HTTP %1） %2").arg(code).arg(reply->errorString()));
            } else if (upload) {
                published = true;
                address->setText(target.toString(QUrl::FullyEncoded));
                address->setCursorPosition(0);
                setBusy(false);
                submit->setText(QStringLiteral("复制链接"));
                buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("关闭"));
                status->setText(QStringLiteral("分享成功。复制链接即可在另一台设备上下载。"));
                setAutomationStatus(QStringLiteral("已分享 %1 条文本指令。").arg(selected.size()));
            } else if (!decodeTextCommandPackage(*bytes, received, error)) {
                status->setText(error);
            } else dialog.accept();
        });
    });
    if (dialog.exec() == QDialog::Accepted && !upload && !received.isEmpty())
        previewTextCommands(std::move(received), target.toDisplayString(QUrl::RemoveQuery));
}
}
