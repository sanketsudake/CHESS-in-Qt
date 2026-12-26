#pragma once

#include "Wire.hpp"
#include <QSqlDatabase>

namespace cines::net {
// One database connection owned by the authority's event loop. A failed
// transaction disables that writer until a fresh recovery.
class Storage {
public:
    explicit Storage(const QString& path);
    ~Storage();
    Q_DISABLE_COPY_MOVE(Storage)

    bool healthy() const { return healthy_; }
    QList<Message> load();
    bool save(const Message& data, const Message& receipt = {});
    Message lookup(const QString& key);
    bool forget(const QString& room);

private:
    bool healthy_ = false;
    QSqlDatabase db_;
};
} // namespace cines::net
