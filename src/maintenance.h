#pragma once

#include "model.h"
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVector>

namespace ap {

struct BackupEntry {
    QString filePath;
    QString fileName;
    QString tag;
    QDateTime createdAt;
    qint64 sizeBytes = 0;
    QString sha256;
};

struct RecycledActionEntry {
    QString filePath;
    Action action;
    QString sourcePageId;
    QDateTime deletedAt;
};

struct ActionPackageMeta {
    QString name;
    QString author;
    QString version = QStringLiteral("1.10.0");
    QString description;
};

enum class PackageConflictPolicy { Rename, Overwrite, Skip };

class BackupManager {
public:
    static bool createBackup(const QString& configPath, const QString& backupDir,
                             const QString& tag, QString& outBackupPath, QString& error,
                             int maxKeep = 20);
    static QVector<BackupEntry> listBackups(const QString& backupDir);
    static bool restoreBackup(const QString& backupPath, const QString& targetConfigPath, QString& error);
};

class ActionRecycleBin {
public:
    static bool moveToRecycleBin(const QString& recycleDir, const Action& action,
                                 const QString& sourcePageId, QString& outEntryPath, QString& error);
    static QVector<RecycledActionEntry> listRecycled(const QString& recycleDir);
    static bool restoreRecycled(const QString& entryPath, Document& document,
                                QString& outRestoredId, QString& error);
    static bool purgeAll(const QString& recycleDir, QString& error);
};

bool exportActionListCsv(const Document& document, const QString& filePath, QString& error);

class ActionPackageManager {
public:
    static bool exportPackage(const QVector<Action>& actions, const QString& packagePath,
                              const ActionPackageMeta& meta, QString& error);
    static bool importPackage(const QString& packagePath, Document& document,
                              PackageConflictPolicy policy, QStringList& outImportedIds,
                              ActionPackageMeta* outMeta, QString& error);
};

class StartupManager {
public:
    static bool isAutoStartEnabled(const QString& appName,
                                   const QString& regSubKey = QStringLiteral("Software\\Microsoft\\Windows\\CurrentVersion\\Run"));
    static bool setAutoStartEnabled(const QString& appName, const QString& executablePath,
                                    bool enabled, QString& error,
                                    const QString& regSubKey = QStringLiteral("Software\\Microsoft\\Windows\\CurrentVersion\\Run"));
};

} // namespace ap
