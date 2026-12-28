#include "actionstore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>
#include <QStandardPaths>

namespace ap {

ActionStore::ActionStore(QString filePath) : filePath_(std::move(filePath)) {}

QString ActionStore::defaultPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/actions.json";
}

bool ActionStore::exists() const { return QFileInfo::exists(filePath_); }

bool ActionStore::load(Document& document, QString& error) const
{
    QFile file(filePath_);
    if (!file.open(QIODevice::ReadOnly)) { error = file.errorString(); return false; }
    const auto bytes = file.read(MaxBytes + 1);
    if (file.error() != QFile::NoError) { error = file.errorString(); return false; }
    return decode(bytes, document, error);
}

bool ActionStore::decode(const QByteArray& bytes, Document& document, QString& error)
{
    if (bytes.size() > MaxBytes) { error = QStringLiteral("配置文件超过 8 MB。"); return false; }
    QJsonParseError parseError;
    const auto json = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        error = QStringLiteral("JSON 字节 %1：%2").arg(parseError.offset).arg(parseError.errorString());
        return false;
    }
    if (!json.isObject()) { error = QStringLiteral("配置根节点必须是对象。"); return false; }
    return deserialize(json.object(), document, error);
}

bool ActionStore::save(const Document& document, QString& error, const QDateTime& keepTime) const
{
    const auto object = serialize(document);
    Document checked;
    if (!deserialize(object, checked, error)) return false;
    const auto bytes = QJsonDocument(object).toJson(QJsonDocument::Indented);
    if (bytes.size() > MaxBytes) { error = QStringLiteral("配置文件超过 8 MB，未覆盖原配置。"); return false; }
    const auto directory = QFileInfo(filePath_).absolutePath();
    if (!QDir().mkpath(directory)) { error = QStringLiteral("无法创建配置目录：%1").arg(directory); return false; }
    QFile previous(filePath_);
    if (previous.exists()) {
        if (!previous.open(QIODevice::ReadOnly)) { error = previous.errorString(); return false; }
        const auto old = QJsonDocument::fromJson(previous.read(MaxBytes)); previous.close();
        const auto version=old.object().value("version").toInt();
        const auto backup=filePath_+QStringLiteral(".v%1.bak").arg(version);
        if (old.isObject() && version>=1 && version<4 && !QFile::exists(backup)) {
            if (!QFile::copy(filePath_, backup)) {
                error = QStringLiteral("旧版配置备份失败，未覆盖原配置。"); return false;
            }
        }
    }
    QSaveFile file(filePath_);
    if (!file.open(QIODevice::WriteOnly)) { error = file.errorString(); return false; }
    if (file.write(bytes) != bytes.size()) { error = file.errorString(); return false; }
    if (keepTime.isValid() && (!file.flush() || !file.setFileTime(keepTime, QFileDevice::FileModificationTime))) {
        error = QStringLiteral("保留配置修改时间失败，未更改同步目录。");
        return false;
    }
    if (!file.commit()) { error = file.errorString(); return false; }
    error.clear();
    return true;
}

} // namespace ap
