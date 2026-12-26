#pragma once

#include "Storage.hpp"
#include <functional>

namespace cines::net {
using Connection = quint64;
using Clock = std::function<qint64()>;

// Serial access only. The transport allocates a fresh, nonzero connection
// handle for every socket. No handle or role is accepted from a player.
class Room {
public:
    Room(Storage& db, Clock clock);
    bool recover(const Message& record);
    Message execute(Connection socket, const Message& message);
    void detach(Connection socket);
    void tick(bool clockLost = false);
    Message sample() const;
    bool expired() const;
    const Message& state() const { return state_; }
    QString seat(Connection socket) const;

private:
    bool commit(Message next, Message metadata, const Message& receipt = {});
    Message bind(Connection socket, const Message& command);
    Message mutate(const QString& actor, const Message& command);
    qint64 remaining(qint64 now) const;

    Storage& db_;
    Clock clock_;
    Message state_;
    Message metadata_;
    Connection creator_ = 0;
    Connection guest_ = 0;
    chess::Game game_;
};
} // namespace cines::net
