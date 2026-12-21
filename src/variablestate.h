#pragma once
#include "executioncontext.h"
#include <QObject>
#include <QTimer>

namespace ap {
class VariableStateStore : public QObject {
    Q_OBJECT
public:
    enum class WriteMode { Immediate, Deferred };
    explicit VariableStateStore(QString directory = {}, WriteMode mode = WriteMode::Immediate);
    ~VariableStateStore() override;
    QString filePath(const QString& actionId) const;
    QString globalFilePath() const;
    bool read(const QString& actionId, bool global, const QString& key, QString& value, bool& found, QString& error) const;
    bool write(const QString& actionId, bool global, const QString& key, const QString& value, QString& error) const;
    bool load(const Action& action, ExecutionContext& context, QString& error) const;
    bool save(const Action& action, const ExecutionContext& context, QString& error) const;
    bool saveAssigned(const Action& action, const ExecutionContext& context, QString& error) const;
    bool flush(QString& error) const;
    bool flushAction(const QString& actionId, QString& error) const;
    void invalidateAction(const QString& actionId) const;
    bool hasPendingWrites() const;
signals:
    void flushFailed(const QString& error);
private:
    struct Entry {
        QJsonObject state;
        QJsonObject changes;
        qint64 bytes = 0;
        quint64 accessed = 0;
    };
    bool readObject(const QString& path, QJsonObject& state, QString& error) const;
    bool updateObject(const QString& path, const QJsonObject& changes, QString& error) const;
    bool reserve(const QString& path, qint64 bytes, QString& error) const;
    bool flushPath(const QString& path, QString& error) const;
    QString directory_;
    WriteMode mode_;
    mutable QMap<QString, Entry> cache_;
    mutable quint64 access_ = 0;
    mutable QTimer timer_;
};
}
