#include "Storage.hpp"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>
#include <utility>

namespace cines::net {
using namespace Qt::StringLiterals;
namespace {
QByteArray checksum(const QByteArray& input)
{
    return QCryptographicHash::hash(input, QCryptographicHash::Sha256);
}
} // namespace

Storage::Storage(const QString& path)
    : db_(QSqlDatabase::addDatabase(u"QSQLITE"_s, QUuid::createUuid().toString()))
{
    if (path.isEmpty())
        return;
    db_.setDatabaseName(path);
    if (!db_.open())
        return;
    QSqlQuery q(db_);
    for (const auto& sql :
        {u"PRAGMA locking_mode=EXCLUSIVE"_s, u"PRAGMA journal_mode=DELETE"_s, u"PRAGMA synchronous=EXTRA"_s,
            u"PRAGMA fullfsync=ON"_s, u"BEGIN EXCLUSIVE"_s,
            u"CREATE TABLE IF NOT EXISTS rooms(id TEXT PRIMARY KEY, payload BLOB NOT NULL, digest BLOB NOT NULL)"_s,
            u"CREATE TABLE IF NOT EXISTS decisions(key TEXT PRIMARY KEY, room TEXT NOT NULL, payload BLOB NOT NULL, digest BLOB NOT NULL)"_s,
            u"CREATE INDEX IF NOT EXISTS room_decisions ON decisions(room)"_s, u"COMMIT"_s}) {
        if (!q.exec(sql))
            return;
        q.finish();
    }
    healthy_ = true;
}
Storage::~Storage()
{
    const auto name = db_.connectionName();
    db_.close();
    db_ = QSqlDatabase();
    QSqlDatabase::removeDatabase(name);
}

QList<Message> Storage::load()
{
    QList<Message> result;
    QHash<QString, int> remaining;
    QHash<QString, qint64> serial;
    QSqlQuery q(db_);
    if (!healthy_ || !q.exec(u"SELECT id,payload,digest FROM rooms"_s)) {
        healthy_ = false;
        return {};
    }
    while (q.next()) {
        const auto bytes = q.value(1).toByteArray();
        const auto data = QJsonDocument::fromJson(bytes).object();
        if (bytes.size() > 2 * kResponseBytes
            || data.value(u"state").toObject().value(u"room").toString() != q.value(0).toString()
            || checksum(bytes) != q.value(2).toByteArray()) {
            healthy_ = false;
            return {};
        }
        const QString id = q.value(0).toString();
        remaining.insert(id, data.value(u"decisions").toInt(-1));
        serial.insert(id, data.value(u"state").toObject().value(u"serial").toInteger(-1));
        result.append(data);
    }
    // A missing receipt must never turn a retry into a new command.
    if (q.lastError().isValid() || !q.exec(u"SELECT key,room,payload,digest FROM decisions"_s)) {
        healthy_ = false;
        return {};
    }
    while (q.next()) {
        const auto key = q.value(0).toString();
        const auto room = q.value(1).toString();
        const auto bytes = q.value(2).toByteArray();
        const auto data = QJsonDocument::fromJson(bytes).object();
        const auto receipt = data.value(u"receipt").toObject();
        if (remaining.value(room) <= 0 || bytes.size() > kRequestBytes
            || checksum(bytes) != q.value(3).toByteArray() || data.value(u"key").toString() != key
            || data.value(u"hash").toString().size() != 64 || receipt.value(u"type") != u"receipt"_s
            || !decode(encode(receipt), Direction::ToClient) || receipt.value(u"room").toString() != room
            || receipt.value(u"serial").toInteger() > serial.value(room)
            || !key.startsWith(receipt.value(u"game").toString())
            || !key.endsWith(receipt.value(u"id").toString())) {
            healthy_ = false;
            return {};
        }
        --remaining[room];
    }
    healthy_ = !q.lastError().isValid();
    for (int missing : std::as_const(remaining))
        if (missing != 0)
            healthy_ = false;
    return healthy_ ? result : QList<Message>{};
}

bool Storage::save(const Message& data, const Message& receipt)
{
    if (!healthy_ || !db_.transaction()) {
        healthy_ = false;
        return false;
    }
    const auto room = data.value(u"state").toObject().value(u"room").toString();
    QSqlQuery q(db_);
    const auto bytes = encode(data);
    q.prepare(u"INSERT OR REPLACE INTO rooms VALUES(?,?,?)"_s);
    q.addBindValue(room);
    q.addBindValue(bytes);
    q.addBindValue(checksum(bytes));
    bool ok = q.exec();
    if (ok && !receipt.isEmpty()) {
        const auto encoded = encode(receipt);
        q.prepare(u"INSERT INTO decisions VALUES(?,?,?,?)"_s);
        q.addBindValue(receipt.value(u"key").toString());
        q.addBindValue(room);
        q.addBindValue(encoded);
        q.addBindValue(checksum(encoded));
        ok = q.exec();
    }
    if (ok && db_.commit())
        return true;
    db_.rollback();
    healthy_ = false;
    return false;
}

Message Storage::lookup(const QString& key)
{
    QSqlQuery q(db_);
    q.prepare(u"SELECT payload,digest FROM decisions WHERE key=?"_s);
    q.addBindValue(key);
    if (!healthy_ || !q.exec()) {
        healthy_ = false;
        return {};
    }
    if (!q.next()) {
        healthy_ = !q.lastError().isValid();
        return {};
    }
    const auto bytes = q.value(0).toByteArray();
    const auto data = QJsonDocument::fromJson(bytes).object();
    if (checksum(bytes) != q.value(1).toByteArray() || data.value(u"key").toString() != key) {
        healthy_ = false;
        return {};
    }
    return data;
}

bool Storage::forget(const QString& room)
{
    if (!healthy_ || !db_.transaction()) {
        healthy_ = false;
        return false;
    }
    QSqlQuery q(db_);
    for (const auto& sql : {u"DELETE FROM decisions WHERE room=?"_s, u"DELETE FROM rooms WHERE id=?"_s}) {
        q.prepare(sql);
        q.addBindValue(room);
        if (!q.exec()) {
            db_.rollback();
            healthy_ = false;
            return false;
        }
    }
    healthy_ = db_.commit();
    return healthy_;
}
} // namespace cines::net
