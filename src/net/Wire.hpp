#pragma once

#include "chess/Game.hpp"

#include <QJsonArray>
#include <QJsonObject>
#include <optional>

namespace cines::net {
using Message = QJsonObject;
enum class Direction { ToServer, ToClient };

constexpr int kMaxPlies = 4096;
constexpr int kRequestBytes = 1024;
constexpr int kResponseBytes = 65536;

QString randomHex(int bytes = 16);
QByteArray encode(const Message& message);
std::optional<Message> decode(const QByteArray& data, Direction direction);
Message request(const QString& type);
Message reply(const QString& type, const Message& command);
QString otherSeat(const QString& seat);
QString mover(const Message& state);
QString timeField(chess::Color side);
bool validateState(const Message& state, chess::Game& game);

class Replica {
public:
    enum class Change { Applied, Duplicate, Invalid };
    Change apply(const Message& candidate, bool votedForRematch);
    const Message& state() const { return state_; }
    const chess::Game& game() const { return game_; }

private:
    Message state_;
    chess::Game game_;
};
} // namespace cines::net
