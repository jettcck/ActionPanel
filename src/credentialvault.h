#pragma once

#include <QDateTime>
#include <QDialog>
#include <QMap>
#include <QString>
#include <QVector>

class QTableWidget;

namespace ap {

struct VaultEntry {
    QString key;
    QString label;
    QString category;
    QDateTime updatedAt;
    QString encryptedBase64;
    bool operator==(const VaultEntry&) const = default;
};

class CredentialVault {
public:
    static bool protectString(const QString& plaintext, QString& outBase64, QString& error);
    static bool unprotectString(const QString& base64, QString& outPlaintext, QString& error);

    // Process-wide active vault pointer used by ExecutionContext for {vault:key} resolution.
    static void setActiveVault(const CredentialVault* vault);
    static const CredentialVault* activeVault();
    static bool resolveActiveSecret(const QString& key, QString& outPlaintext, QString& error);

    bool setSecret(const QString& key, const QString& plaintext, const QString& label, const QString& category, QString& error);
    bool getSecret(const QString& key, QString& outPlaintext, QString& error) const;
    bool hasSecret(const QString& key) const;
    bool removeSecret(const QString& key);
    QVector<VaultEntry> entries() const;
    void clear();

    bool saveToFile(const QString& path, QString& error) const;
    bool loadFromFile(const QString& path, QString& error);

private:
    QMap<QString, VaultEntry> entries_;
};

class CredentialVaultDialog : public QDialog {
    Q_OBJECT
public:
    explicit CredentialVaultDialog(CredentialVault* vault, QWidget* parent = nullptr);
    void refreshTable();

signals:
    void vaultChanged();

private:
    void addOrEditEntry(const QString& existingKey = {});
    QString selectedKey() const;

    CredentialVault* vault_;
    QTableWidget* table_;
};

} // namespace ap
