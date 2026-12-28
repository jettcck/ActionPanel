#include "maintenance.h"
#include "actionstore.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QMap>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <algorithm>
#include <windows.h>

namespace ap {
namespace {

QString computeSha256Hex(const QByteArray& bytes)
{
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

QJsonObject serializeSingleAction(const Action& a)
{
    Document tmp = starterDocument();
    tmp.actions = {a};
    const auto docObj = serialize(tmp);
    const auto arr = docObj.value("actions").toArray();
    return arr.isEmpty() ? QJsonObject{} : arr.first().toObject();
}

bool deserializeSingleAction(const QJsonObject& actionObj, Action& outAction, QString& error)
{
    Document tmp = starterDocument();
    // Clear any cross-references in starterDocument (circle/gesture/quickCapture) so single-action parsing stays self-contained
    for (auto& profile : tmp.profiles) {
        profile.circle = CircleLayout{};
        profile.gestures = GestureLayout{};
    }
    tmp.panel.quickCaptureActionId.clear();
    QJsonObject docObj = serialize(tmp);
    docObj.insert(QStringLiteral("actions"), QJsonArray{actionObj});
    QJsonArray pages = docObj.value("pages").toArray();
    for (int i = 0; i < pages.size(); ++i) {
        auto p = pages[i].toObject();
        QJsonArray ids;
        for (int s = 0; s < PageSlots; ++s) ids.append(QString());
        p.insert(QStringLiteral("slots"), ids);
        pages[i] = p;
    }
    docObj.insert(QStringLiteral("pages"), pages);
    Document parsed;
    if (!deserialize(docObj, parsed, error))
        return false;
    if (parsed.actions.isEmpty()) {
        error = QStringLiteral("动作数据为空。");
        return false;
    }
    outAction = parsed.actions.first();
    return true;
}

} // namespace

bool exportActionListCsv(const Document& document, const QString& filePath, QString& error)
{
    error.clear();
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        error=file.errorString();
        return false;
    }
    const auto write=[&](const QByteArray& bytes) {
        if (file.write(bytes)==bytes.size()) return true;
        error=file.errorString();
        return false;
    };
    // Keep one record per action, including unplaced actions and repeated slots.
    QMap<QString,QStringList> scenes, locations;
    for (const auto& profile:document.profiles)
        for (const auto& pageId:profile.pageIds) scenes[pageId].append(profile.title);
    for (const auto& page:document.pages) {
        const auto parents=scenes.value(page.id).join(QStringLiteral(" / "));
        for (int i=0;i<page.actionIds.size();++i) {
            const auto& id=page.actionIds[i];
            if (!id.isEmpty())
                locations[id].append((parents.isEmpty()?QString():parents+" / ")+page.title+" #"+QString::number(i+1));
        }
    }
    if (!write(QByteArray::fromHex("efbbbf")+QStringLiteral("动作名称,说明,动作ID,快捷键,面板位置,步骤数\r\n").toUtf8()))
        return false;
    const auto quoted=[](QString value) {
        // A CSV quote alone does not prevent a spreadsheet from evaluating a cell.
        const auto trimmed=value.trimmed();
        if (!trimmed.isEmpty() && QStringLiteral("=+-@").contains(trimmed.front())) value.prepend('\'');
        return '"'+value.replace("\"","\"\"")+'"';
    };
    for (const auto& action:document.actions) {
        QStringList keys;
        if (!action.hotkey.isEmpty()) keys.append(action.hotkey);
        for (const auto& extra:action.additionalHotkeys)
            if (!extra.binding.combination.isEmpty()) keys.append(extra.binding.combination);
        const QStringList fields{quoted(action.title),quoted(action.description),quoted(action.id),
                                 quoted(keys.join("; ")),quoted(locations.value(action.id).join("; ")),
                                 QString::number(action.steps.size())};
        if (!write((fields.join(',')+"\r\n").toUtf8())) return false;
    }
    if (file.commit()) return true;
    error=file.errorString();
    return false;
}

// ============================================================================
// BackupManager
// ============================================================================

bool BackupManager::createBackup(const QString& configPath, const QString& backupDir,
                                 const QString& tag, QString& outBackupPath, QString& error,
                                 int maxKeep)
{
    QFile src(configPath);
    if (!src.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("无法读取待备份配置：%1").arg(src.errorString());
        return false;
    }
    const QByteArray bytes = src.readAll();
    src.close();

    // Validate before backing up
    Document checked;
    const auto doc = QJsonDocument::fromJson(bytes);
    if (!doc.isObject() || !deserialize(doc.object(), checked, error)) {
        if (error.isEmpty()) error = QStringLiteral("配置文件格式无效，无法备份。");
        return false;
    }

    if (!QDir().mkpath(backupDir)) {
        error = QStringLiteral("无法创建备份目录：%1").arg(backupDir);
        return false;
    }

    QString safeTag = tag.trimmed();
    safeTag.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_\\-]")), QStringLiteral("_"));
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));
    const QString fileName = safeTag.isEmpty()
        ? QStringLiteral("backup_%1.json").arg(stamp)
        : QStringLiteral("backup_%1_%2.json").arg(stamp, safeTag);
    const QString dstPath = QDir(backupDir).filePath(fileName);

    QSaveFile out(dstPath);
    if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit()) {
        error = QStringLiteral("写入备份文件失败：%1").arg(out.errorString());
        return false;
    }

    // Prune older backups if exceeding maxKeep
    if (maxKeep > 0) {
        auto entries = listBackups(backupDir);
        while (entries.size() > maxKeep) {
            QFile::remove(entries.last().filePath);
            entries.removeLast();
        }
    }

    outBackupPath = dstPath;
    error.clear();
    return true;
}

QVector<BackupEntry> BackupManager::listBackups(const QString& backupDir)
{
    QVector<BackupEntry> list;
    QDir dir(backupDir);
    if (!dir.exists())
        return list;
    const auto files = dir.entryInfoList({QStringLiteral("backup_*.json")}, QDir::Files, QDir::Name);
    for (const auto& info : files) {
        QFile f(info.absoluteFilePath());
        QString sha;
        if (f.open(QIODevice::ReadOnly))
            sha = computeSha256Hex(f.readAll());
        QString base = info.completeBaseName(); // backup_yyyyMMdd_HHmmss_zzz[_tag]
        QString tag;
        const auto parts = base.split(QLatin1Char('_'));
        if (parts.size() > 4)
            tag = parts.mid(4).join(QLatin1Char('_'));
        list.append({info.absoluteFilePath(), info.fileName(), tag, info.lastModified(), info.size(), sha});
    }
    std::sort(list.begin(), list.end(), [](const BackupEntry& a, const BackupEntry& b) {
        return a.fileName > b.fileName; // newest first
    });
    return list;
}

bool BackupManager::restoreBackup(const QString& backupPath, const QString& targetConfigPath, QString& error)
{
    QFile src(backupPath);
    if (!src.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("无法读取备份文件：%1").arg(src.errorString());
        return false;
    }
    const QByteArray bytes = src.readAll();
    src.close();

    Document parsed;
    const auto doc = QJsonDocument::fromJson(bytes);
    if (!doc.isObject() || !deserialize(doc.object(), parsed, error)) {
        if (error.isEmpty()) error = QStringLiteral("备份文件损坏或格式无效。");
        return false;
    }

    if (QFileInfo::exists(targetConfigPath)) {
        const QString safetyPath = targetConfigPath + QStringLiteral(".pre-restore.bak");
        QFile::remove(safetyPath);
        QFile::copy(targetConfigPath, safetyPath);
    }

    ActionStore store(targetConfigPath);
    return store.save(parsed, error);
}

// ============================================================================
// ActionRecycleBin
// ============================================================================

bool ActionRecycleBin::moveToRecycleBin(const QString& recycleDir, const Action& action,
                                        const QString& sourcePageId, QString& outEntryPath, QString& error)
{
    if (!QDir().mkpath(recycleDir)) {
        error = QStringLiteral("无法创建回收站目录：%1").arg(recycleDir);
        return false;
    }
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const QJsonObject payload{
        {"version", 1},
        {"deletedAt", now.toString(Qt::ISODateWithMs)},
        {"sourcePageId", sourcePageId},
        {"action", serializeSingleAction(action)}};
    const QString fileName = QStringLiteral("trash_%1_%2.json")
        .arg(now.toString(QStringLiteral("yyyyMMdd_HHmmss_zzz")), action.id.isEmpty() ? newId() : action.id);
    const QString dst = QDir(recycleDir).filePath(fileName);

    QSaveFile out(dst);
    const QByteArray bytes = QJsonDocument(payload).toJson(QJsonDocument::Indented);
    if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit()) {
        error = QStringLiteral("写入回收站失败：%1").arg(out.errorString());
        return false;
    }
    outEntryPath = dst;
    error.clear();
    return true;
}

QVector<RecycledActionEntry> ActionRecycleBin::listRecycled(const QString& recycleDir)
{
    QVector<RecycledActionEntry> list;
    QDir dir(recycleDir);
    if (!dir.exists())
        return list;
    const auto files = dir.entryInfoList({QStringLiteral("trash_*.json")}, QDir::Files, QDir::Name);
    for (const auto& info : files) {
        QFile f(info.absoluteFilePath());
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const auto obj = QJsonDocument::fromJson(f.readAll()).object();
        Action act;
        QString err;
        if (!deserializeSingleAction(obj.value("action").toObject(), act, err))
            continue;
        list.append({info.absoluteFilePath(), std::move(act), obj.value("sourcePageId").toString(),
                     QDateTime::fromString(obj.value("deletedAt").toString(), Qt::ISODateWithMs)});
    }
    std::sort(list.begin(), list.end(), [](const RecycledActionEntry& a, const RecycledActionEntry& b) {
        return a.deletedAt > b.deletedAt;
    });
    return list;
}

bool ActionRecycleBin::restoreRecycled(const QString& entryPath, Document& document,
                                       QString& outRestoredId, QString& error)
{
    QFile f(entryPath);
    if (!f.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("无法读取回收站条目：%1").arg(f.errorString());
        return false;
    }
    const auto obj = QJsonDocument::fromJson(f.readAll()).object();
    f.close();

    Action act;
    if (!deserializeSingleAction(obj.value("action").toObject(), act, error))
        return false;

    if (findAction(document, act.id))
        act.id = newId();
    document.actions.append(act);
    outRestoredId = act.id;
    QFile::remove(entryPath);
    error.clear();
    return true;
}

bool ActionRecycleBin::purgeAll(const QString& recycleDir, QString& error)
{
    QDir dir(recycleDir);
    if (!dir.exists())
        return true;
    const auto files = dir.entryInfoList({QStringLiteral("trash_*.json")}, QDir::Files);
    for (const auto& info : files) {
        if (!QFile::remove(info.absoluteFilePath())) {
            error = QStringLiteral("无法删除回收站文件：%1").arg(info.fileName());
            return false;
        }
    }
    error.clear();
    return true;
}

// ============================================================================
// ActionPackageManager (.apkg.json)
// ============================================================================

bool ActionPackageManager::exportPackage(const QVector<Action>& actions, const QString& packagePath,
                                         const ActionPackageMeta& meta, QString& error)
{
    if (actions.isEmpty()) {
        error = QStringLiteral("导出的动作列表不能为空。");
        return false;
    }
    QJsonArray arr;
    for (const auto& a : actions)
        arr.append(serializeSingleAction(a));

    const QByteArray payloadBytes = QJsonDocument(arr).toJson(QJsonDocument::Compact);
    const QJsonObject pkg{
        {"format", "actionpanel.package"},
        {"formatVersion", 1},
        {"exportedAt", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
        {"meta", QJsonObject{{"name", meta.name}, {"author", meta.author}, {"version", meta.version}, {"description", meta.description}}},
        {"sha256", computeSha256Hex(payloadBytes)},
        {"actions", arr}};

    if (!QDir().mkpath(QFileInfo(packagePath).absolutePath())) {
        error = QStringLiteral("无法创建导出目录。");
        return false;
    }
    QSaveFile out(packagePath);
    const QByteArray bytes = QJsonDocument(pkg).toJson(QJsonDocument::Indented);
    if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit()) {
        error = QStringLiteral("写入动作包失败：%1").arg(out.errorString());
        return false;
    }
    error.clear();
    return true;
}

bool ActionPackageManager::importPackage(const QString& packagePath, Document& document,
                                         PackageConflictPolicy policy, QStringList& outImportedIds,
                                         ActionPackageMeta* outMeta, QString& error)
{
    outImportedIds.clear();
    QFile f(packagePath);
    if (!f.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("无法读取动作包：%1").arg(f.errorString());
        return false;
    }
    const auto obj = QJsonDocument::fromJson(f.readAll()).object();
    f.close();

    if (obj.value("format").toString() != "actionpanel.package") {
        error = QStringLiteral("无效的动作包格式。");
        return false;
    }
    const auto arr = obj.value("actions").toArray();
    const QString expectedSha = obj.value("sha256").toString();
    if (!expectedSha.isEmpty()) {
        const QString actualSha = computeSha256Hex(QJsonDocument(arr).toJson(QJsonDocument::Compact));
        if (actualSha.compare(expectedSha, Qt::CaseInsensitive) != 0) {
            error = QStringLiteral("动作包 SHA256 校验失败，文件可能已损坏。");
            return false;
        }
    }

    if (outMeta) {
        const auto m = obj.value("meta").toObject();
        outMeta->name = m.value("name").toString();
        outMeta->author = m.value("author").toString();
        outMeta->version = m.value("version").toString();
        outMeta->description = m.value("description").toString();
    }

    // Parse all actions first for atomicity
    QVector<Action> parsed;
    parsed.reserve(arr.size());
    for (const auto& entry : arr) {
        Action a;
        if (!deserializeSingleAction(entry.toObject(), a, error))
            return false;
        parsed.append(std::move(a));
    }

    Document next = document;
    for (auto a : parsed) {
        int existingIdx = -1;
        for (int i = 0; i < next.actions.size(); ++i) {
            if (next.actions[i].id == a.id) { existingIdx = i; break; }
        }
        if (existingIdx >= 0) {
            if (policy == PackageConflictPolicy::Skip)
                continue;
            if (policy == PackageConflictPolicy::Overwrite) {
                next.actions[existingIdx] = a;
                outImportedIds.append(a.id);
                continue;
            }
            // Rename
            a.id = newId();
            a.title += QStringLiteral(" (导入)");
        }
        next.actions.append(a);
        outImportedIds.append(a.id);
    }
    document = std::move(next);
    error.clear();
    return true;
}

// ============================================================================
// StartupManager (HKCU Run)
// ============================================================================

bool StartupManager::isAutoStartEnabled(const QString& appName, const QString& regSubKey)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, regSubKey.toStdWString().c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS)
        return false;
    DWORD type = 0, size = 0;
    const LONG rc = RegQueryValueExW(key, appName.toStdWString().c_str(), nullptr, &type, nullptr, &size);
    RegCloseKey(key);
    return rc == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && size > 0;
}

bool StartupManager::setAutoStartEnabled(const QString& appName, const QString& executablePath,
                                         bool enabled, QString& error, const QString& regSubKey)
{
    HKEY key = nullptr;
    const LONG openRc = RegCreateKeyExW(HKEY_CURRENT_USER, regSubKey.toStdWString().c_str(),
                                        0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr);
    if (openRc != ERROR_SUCCESS) {
        error = QStringLiteral("无法打开启动项注册表键（错误码 %1）。").arg(openRc);
        return false;
    }
    LONG rc = ERROR_SUCCESS;
    if (enabled) {
        const std::wstring cmd = (QStringLiteral("\"") + QDir::toNativeSeparators(executablePath) + QStringLiteral("\" --hidden")).toStdWString();
        rc = RegSetValueExW(key, appName.toStdWString().c_str(), 0, REG_SZ,
                            reinterpret_cast<const BYTE*>(cmd.c_str()),
                            static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
    } else {
        rc = RegDeleteValueW(key, appName.toStdWString().c_str());
        if (rc == ERROR_FILE_NOT_FOUND)
            rc = ERROR_SUCCESS;
    }
    RegCloseKey(key);
    if (rc != ERROR_SUCCESS) {
        error = QStringLiteral("写入启动项注册表失败（错误码 %1）。").arg(rc);
        return false;
    }
    error.clear();
    return true;
}

} // namespace ap
