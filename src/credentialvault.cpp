#include "credentialvault.h"
#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QFile>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QTableWidget>
#include <QVBoxLayout>
#include <atomic>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincrypt.h>
#endif

namespace ap {
namespace {

std::atomic<const CredentialVault*> g_activeVault{nullptr};

#ifdef Q_OS_WIN
DATA_BLOB entropyBlob()
{
    static const char kEntropy[] = "ActionPanel.CredentialVault.DPAPI.v1";
    DATA_BLOB blob{};
    blob.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(kEntropy));
    blob.cbData = static_cast<DWORD>(sizeof(kEntropy) - 1);
    return blob;
}
#endif

bool validVaultKey(const QString& key)
{
    if (key.isEmpty() || key.size() > 128) return false;
    for (const QChar c : key) {
        if (!(c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('-') || c == QLatin1Char('.')))
            return false;
    }
    return true;
}

} // namespace

bool CredentialVault::protectString(const QString& plaintext, QString& outBase64, QString& error)
{
    const QByteArray utf8 = plaintext.toUtf8();
#ifdef Q_OS_WIN
    DATA_BLOB inBlob{};
    inBlob.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(utf8.data()));
    inBlob.cbData = static_cast<DWORD>(utf8.size());
    DATA_BLOB ent = entropyBlob();
    DATA_BLOB outBlob{};
    if (!CryptProtectData(&inBlob, L"ActionPanelSecret", &ent, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &outBlob)) {
        error = QStringLiteral("Windows DPAPI 加密失败（错误码 %1）。").arg(GetLastError());
        return false;
    }
    const QByteArray cipher(reinterpret_cast<const char*>(outBlob.pbData), static_cast<int>(outBlob.cbData));
    LocalFree(outBlob.pbData);
    outBase64 = QString::fromLatin1(cipher.toBase64());
    error.clear();
    return true;
#else
    outBase64 = QString::fromLatin1(utf8.toBase64());
    error.clear();
    return true;
#endif
}

bool CredentialVault::unprotectString(const QString& base64, QString& outPlaintext, QString& error)
{
    const QByteArray cipher = QByteArray::fromBase64(base64.toLatin1());
    if (cipher.isEmpty() && !base64.isEmpty()) {
        error = QStringLiteral("密文格式无效。");
        return false;
    }
#ifdef Q_OS_WIN
    DATA_BLOB inBlob{};
    inBlob.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(cipher.data()));
    inBlob.cbData = static_cast<DWORD>(cipher.size());
    DATA_BLOB ent = entropyBlob();
    DATA_BLOB outBlob{};
    if (!CryptUnprotectData(&inBlob, nullptr, &ent, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &outBlob)) {
        error = QStringLiteral("Windows DPAPI 解密失败（错误码 %1）。").arg(GetLastError());
        return false;
    }
    outPlaintext = QString::fromUtf8(reinterpret_cast<const char*>(outBlob.pbData), static_cast<int>(outBlob.cbData));
    SecureZeroMemory(outBlob.pbData, outBlob.cbData);
    LocalFree(outBlob.pbData);
    error.clear();
    return true;
#else
    outPlaintext = QString::fromUtf8(cipher);
    error.clear();
    return true;
#endif
}

void CredentialVault::setActiveVault(const CredentialVault* vault)
{
    g_activeVault.store(vault, std::memory_order_release);
}

const CredentialVault* CredentialVault::activeVault()
{
    return g_activeVault.load(std::memory_order_acquire);
}

bool CredentialVault::resolveActiveSecret(const QString& key, QString& outPlaintext, QString& error)
{
    const auto* v = activeVault();
    if (!v) {
        error = QStringLiteral("凭据保险箱未初始化，无法读取：%1").arg(key);
        return false;
    }
    return v->getSecret(key, outPlaintext, error);
}

bool CredentialVault::setSecret(const QString& key, const QString& plaintext, const QString& label, const QString& category, QString& error)
{
    const QString k = key.trimmed();
    if (!validVaultKey(k)) {
        error = QStringLiteral("凭据键名仅支持字母、数字、下划线、连字符和点号（1–128 字符）。");
        return false;
    }
    QString enc;
    if (!protectString(plaintext, enc, error)) return false;
    VaultEntry e;
    e.key = k;
    e.label = label.trimmed().isEmpty() ? k : label.trimmed();
    e.category = category.trimmed().isEmpty() ? QStringLiteral("通用") : category.trimmed();
    e.updatedAt = QDateTime::currentDateTimeUtc();
    e.encryptedBase64 = enc;
    entries_.insert(k, e);
    error.clear();
    return true;
}

bool CredentialVault::getSecret(const QString& key, QString& outPlaintext, QString& error) const
{
    const auto it = entries_.constFind(key.trimmed());
    if (it == entries_.constEnd()) {
        error = QStringLiteral("凭据保险箱中不存在键：%1").arg(key);
        return false;
    }
    return unprotectString(it.value().encryptedBase64, outPlaintext, error);
}

bool CredentialVault::hasSecret(const QString& key) const
{
    return entries_.contains(key.trimmed());
}

bool CredentialVault::removeSecret(const QString& key)
{
    return entries_.remove(key.trimmed()) > 0;
}

QVector<VaultEntry> CredentialVault::entries() const
{
    QVector<VaultEntry> list;
    list.reserve(entries_.size());
    for (auto it = entries_.cbegin(); it != entries_.cend(); ++it) {
        list.append(it.value());
    }
    return list;
}

void CredentialVault::clear()
{
    entries_.clear();
}

bool CredentialVault::saveToFile(const QString& path, QString& error) const
{
    QJsonArray arr;
    for (auto it = entries_.cbegin(); it != entries_.cend(); ++it) {
        const auto& e = it.value();
        arr.append(QJsonObject{
            {"key", e.key},
            {"label", e.label},
            {"category", e.category},
            {"updatedAt", e.updatedAt.toString(Qt::ISODate)},
            {"cipher", e.encryptedBase64}
        });
    }
    QJsonObject root{
        {"version", 1},
        {"scheme", QStringLiteral("windows-dpapi-current-user")},
        {"entries", arr}
    };
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) {
        error = QStringLiteral("无法写入凭据保险箱文件：%1").arg(out.errorString());
        return false;
    }
    out.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!out.commit()) {
        error = QStringLiteral("保存凭据保险箱失败：%1").arg(out.errorString());
        return false;
    }
    error.clear();
    return true;
}

bool CredentialVault::loadFromFile(const QString& path, QString& error)
{
    QFile in(path);
    if (!in.exists()) {
        entries_.clear();
        error.clear();
        return true;
    }
    if (!in.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("无法读取凭据保险箱：%1").arg(in.errorString());
        return false;
    }
    const auto doc = QJsonDocument::fromJson(in.readAll());
    if (!doc.isObject()) {
        error = QStringLiteral("凭据保险箱 JSON 格式无效。");
        return false;
    }
    entries_.clear();
    for (const auto& v : doc.object().value(QStringLiteral("entries")).toArray()) {
        const auto o = v.toObject();
        const QString k = o.value(QStringLiteral("key")).toString().trimmed();
        const QString cipher = o.value(QStringLiteral("cipher")).toString();
        if (k.isEmpty() || cipher.isEmpty()) continue;
        VaultEntry e;
        e.key = k;
        e.label = o.value(QStringLiteral("label")).toString(k);
        e.category = o.value(QStringLiteral("category")).toString(QStringLiteral("通用"));
        e.updatedAt = QDateTime::fromString(o.value(QStringLiteral("updatedAt")).toString(), Qt::ISODate);
        e.encryptedBase64 = cipher;
        entries_.insert(k, e);
    }
    error.clear();
    return true;
}

CredentialVaultDialog::CredentialVaultDialog(CredentialVault* vault, QWidget* parent)
    : QDialog(parent), vault_(vault)
{
    setWindowTitle(QStringLiteral("ActionPanel · 凭据加密保险箱 (Windows DPAPI)"));
    setObjectName(QStringLiteral("credentialVaultDialog"));
    resize(660, 440);

    auto* layout = new QVBoxLayout(this);
    auto* info = new QLabel(QStringLiteral(
        "🔐 凭据使用当前 Windows 账户 DPAPI 加密落盘，绝不以明文存入 actions.json。\n"
        "在工作流任意参数中可使用 $$...{vault:键名}... 或直接写 {vault:键名} 安全引用。"));
    info->setWordWrap(true);
    layout->addWidget(info);

    table_ = new QTableWidget(0, 4);
    table_->setObjectName(QStringLiteral("vaultTable"));
    table_->setHorizontalHeaderLabels({
        QStringLiteral("键名 (Key)"),
        QStringLiteral("名称 / 说明"),
        QStringLiteral("分类"),
        QStringLiteral("更新时间")
    });
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    layout->addWidget(table_, 1);

    auto* bar = new QHBoxLayout;
    auto* addBtn = new QPushButton(QStringLiteral("＋ 添加凭据"));
    auto* editBtn = new QPushButton(QStringLiteral("编辑"));
    auto* copyRefBtn = new QPushButton(QStringLiteral("复制引用 {vault:...}"));
    auto* copyValBtn = new QPushButton(QStringLiteral("复制解密值"));
    auto* delBtn = new QPushButton(QStringLiteral("删除"));
    auto* closeBtn = new QPushButton(QStringLiteral("关闭"));
    bar->addWidget(addBtn);
    bar->addWidget(editBtn);
    bar->addWidget(copyRefBtn);
    bar->addWidget(copyValBtn);
    bar->addWidget(delBtn);
    bar->addStretch();
    bar->addWidget(closeBtn);
    layout->addLayout(bar);

    connect(addBtn, &QPushButton::clicked, this, [this] { addOrEditEntry(); });
    connect(editBtn, &QPushButton::clicked, this, [this] {
        const QString k = selectedKey();
        if (!k.isEmpty()) addOrEditEntry(k);
    });
    connect(table_, &QTableWidget::cellDoubleClicked, this, [this](int, int) {
        const QString k = selectedKey();
        if (!k.isEmpty()) addOrEditEntry(k);
    });
    connect(copyRefBtn, &QPushButton::clicked, this, [this] {
        const QString k = selectedKey();
        if (!k.isEmpty()) QApplication::clipboard()->setText(QStringLiteral("{vault:%1}").arg(k));
    });
    connect(copyValBtn, &QPushButton::clicked, this, [this] {
        const QString k = selectedKey();
        if (!vault_ || k.isEmpty()) return;
        QString plain, err;
        if (vault_->getSecret(k, plain, err)) {
            QApplication::clipboard()->setText(plain);
            QMessageBox::information(this, QStringLiteral("凭据保险箱"), QStringLiteral("已将解密后的凭据值复制到剪贴板。"));
        } else {
            QMessageBox::warning(this, QStringLiteral("凭据保险箱"), err);
        }
    });
    connect(delBtn, &QPushButton::clicked, this, [this] {
        const QString k = selectedKey();
        if (!vault_ || k.isEmpty()) return;
        if (QMessageBox::question(this, QStringLiteral("删除凭据"), QStringLiteral("确定删除凭据 “%1”？").arg(k)) == QMessageBox::Yes) {
            vault_->removeSecret(k);
            refreshTable();
            emit vaultChanged();
        }
    });
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);

    refreshTable();
}

QString CredentialVaultDialog::selectedKey() const
{
    const int row = table_->currentRow();
    if (row < 0 || !table_->item(row, 0)) return {};
    return table_->item(row, 0)->text();
}

void CredentialVaultDialog::refreshTable()
{
    table_->setRowCount(0);
    if (!vault_) return;
    for (const auto& e : vault_->entries()) {
        const int r = table_->rowCount();
        table_->insertRow(r);
        table_->setItem(r, 0, new QTableWidgetItem(e.key));
        table_->setItem(r, 1, new QTableWidgetItem(e.label));
        table_->setItem(r, 2, new QTableWidgetItem(e.category));
        table_->setItem(r, 3, new QTableWidgetItem(e.updatedAt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))));
    }
    table_->resizeColumnToContents(0);
    table_->resizeColumnToContents(2);
}

void CredentialVaultDialog::addOrEditEntry(const QString& existingKey)
{
    if (!vault_) return;
    QDialog dlg(this);
    dlg.setWindowTitle(existingKey.isEmpty() ? QStringLiteral("添加加密凭据") : QStringLiteral("编辑加密凭据"));
    auto* form = new QFormLayout(&dlg);
    auto* keyEdit = new QLineEdit(existingKey);
    keyEdit->setPlaceholderText(QStringLiteral("如 openai_api_key / smtp_password"));
    keyEdit->setReadOnly(!existingKey.isEmpty());
    auto* labelEdit = new QLineEdit;
    auto* catEdit = new QLineEdit(QStringLiteral("API 密钥"));
    auto* valEdit = new QLineEdit;
    valEdit->setEchoMode(QLineEdit::Password);
    valEdit->setPlaceholderText(QStringLiteral("输入机密值（DPAPI 加密保存）"));

    if (!existingKey.isEmpty()) {
        for (const auto& e : vault_->entries()) {
            if (e.key == existingKey) {
                labelEdit->setText(e.label);
                catEdit->setText(e.category);
                break;
            }
        }
        QString plain, err;
        if (vault_->getSecret(existingKey, plain, err)) valEdit->setText(plain);
    }

    auto* revealBtn = new QPushButton(QStringLiteral("显示/隐藏"));
    connect(revealBtn, &QPushButton::clicked, &dlg, [valEdit] {
        valEdit->setEchoMode(valEdit->echoMode() == QLineEdit::Password ? QLineEdit::Normal : QLineEdit::Password);
    });
    auto* valRow = new QHBoxLayout;
    valRow->addWidget(valEdit, 1);
    valRow->addWidget(revealBtn);

    form->addRow(QStringLiteral("键名 (Key)"), keyEdit);
    form->addRow(QStringLiteral("说明名称"), labelEdit);
    form->addRow(QStringLiteral("分类"), catEdit);
    form->addRow(QStringLiteral("机密值"), valRow);

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(btns);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    connect(btns, &QDialogButtonBox::accepted, &dlg, [&] {
        QString err;
        if (!vault_->setSecret(keyEdit->text(), valEdit->text(), labelEdit->text(), catEdit->text(), err)) {
            QMessageBox::warning(&dlg, QStringLiteral("保存失败"), err);
            return;
        }
        dlg.accept();
    });

    if (dlg.exec() == QDialog::Accepted) {
        refreshTable();
        emit vaultChanged();
    }
}

} // namespace ap
