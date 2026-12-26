#include "GameArchive.hpp"

#include "chess/Fen.hpp"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

namespace cines {
namespace {
constexpr int kMaxGames = 50;
constexpr int kMaxArchiveBytes = 64 * 1024 * 1024;
constexpr int kMaxPlies = 4096;

QJsonObject encode(const SavedGame& record)
{
    const auto& options = record.options;
    QJsonArray moves;
    for (const auto& played : record.game.history()) {
        moves.append(QString::fromStdString(played.move.toUci()));
    }
    QString finish;
    if (record.finish == chess::TerminalReason::Resignation)
        finish = QStringLiteral("resignation");
    if (record.finish == chess::TerminalReason::DrawAgreement)
        finish = QStringLiteral("agreement");
    return {
        {QStringLiteral("finish"), finish},
        {QStringLiteral("id"), record.id.toString()},
        {QStringLiteral("saved"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
        {QStringLiteral("result"), record.result},
        {QStringLiteral("outcome"), static_cast<int>(record.outcome())},
        {QStringLiteral("study"), record.study},
        {QStringLiteral("headers"), record.headers},
        {QStringLiteral("start"), QString::fromStdString(chess::fen::serialise(record.game.startPosition()))},
        {QStringLiteral("moves"), moves},
        {QStringLiteral("ply"), static_cast<int>(record.game.currentPly())},
        {QStringLiteral("computer"), options.computer ? static_cast<int>(*options.computer) : -1},
        {QStringLiteral("stockfish"), !options.stockfish.isEmpty()},
        {QStringLiteral("level"), static_cast<int>(options.level)},
        {QStringLiteral("seconds"), options.seconds},
        {QStringLiteral("increment"), options.increment},
        {QStringLiteral("white"), record.remaining[0]},
        {QStringLiteral("black"), record.remaining[1]},
    };
}
} // namespace

chess::Outcome SavedGame::outcome() const
{
    const auto player = game.sideToMove();
    auto reason = game.terminalReason();
    if (reason == chess::TerminalReason::None && !game.canRedo())
        reason = finish;
    if (reason == chess::TerminalReason::None && options.seconds > 0
        && remaining[static_cast<std::size_t>(player)] == 0)
        reason = chess::timeoutReason(game.position());
    return chess::outcomeFor(reason, player);
}

bool SavedGame::canReplayMove() const
{
    const auto reason = game.terminalReason();
    if (reason == chess::TerminalReason::None)
        return true;
    if (reason != chess::TerminalReason::InsufficientMaterial || game.position().halfmoveClock >= 100)
        return false;

    // Older releases could play on with multiple bishops of one side on
    // the same colour, or before a forced capture exhausted the material.
    // Keep those moves available for review. Each must still pass the
    // normal SAN or UCI legality check.
    const auto& position = game.position();
    if (!chess::hasInsufficientMaterial(position))
        return true;
    for (const auto side : {chess::Color::White, chess::Color::Black}) {
        if (chess::countMaterial(position.board, side).of(chess::PieceType::Bishop) > 1)
            return true;
    }
    return false;
}

GameArchive::GameArchive(QString path)
    : path_(std::move(path))
{
}

QList<QJsonObject> GameArchive::entries() const
{
    QFile file(path_);
    QList<QJsonObject> list;
    if (!file.open(QIODevice::ReadOnly) || file.size() > kMaxArchiveBytes)
        return list;
    const auto array = QJsonDocument::fromJson(file.readAll()).array();
    for (const auto& item : array) {
        if (item.isObject())
            list.append(item.toObject());
        if (list.size() == kMaxGames)
            break;
    }
    return list;
}

bool GameArchive::save(const SavedGame& record)
{
    if (record.game.history().size() > kMaxPlies)
        return false;
    QJsonArray data{encode(record)};
    for (const auto& item : entries()) {
        if (item.value(QStringLiteral("id")).toString() != record.id.toString())
            data.append(item);
        if (data.size() == kMaxGames)
            break;
    }
    if (!QDir().mkpath(QFileInfo(path_).absolutePath()))
        return false;
    const auto bytes = QJsonDocument(data).toJson(QJsonDocument::Compact);
    if (bytes.size() > kMaxArchiveBytes)
        return false;
    QSaveFile file(path_);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
}

bool GameArchive::clockExpired(const QJsonObject& entry)
{
    return entry.value(QStringLiteral("seconds")).toInt() > 0
        && (entry.value(QStringLiteral("white")).toInteger(-1) == 0
            || entry.value(QStringLiteral("black")).toInteger(-1) == 0);
}

chess::Outcome GameArchive::recordedOutcome(const QJsonObject& entry)
{
    // Before v1.5 the archive had only a translated result. v1.5.0
    // stored a win on every flag fall, even for a bare king.
    const auto outcome = entry.value(QStringLiteral("outcome")).toInt(-1);
    if (outcome >= 0 && outcome <= static_cast<int>(chess::Outcome::Draw) && !clockExpired(entry))
        return static_cast<chess::Outcome>(outcome);
    const auto saved = decode(entry);
    return saved ? saved->outcome() : chess::Outcome::Ongoing;
}

std::optional<SavedGame> GameArchive::decode(const QJsonObject& entry)
{
    SavedGame result;
    result.id = QUuid(entry.value(QStringLiteral("id")).toString());
    result.study = entry.value(QStringLiteral("study")).toBool();
    result.headers = entry.value(QStringLiteral("headers")).toObject();
    result.result = entry.value(QStringLiteral("result")).toString();
    const auto fen = chess::fen::parse(entry.value(QStringLiteral("start")).toString().toStdString());
    const auto* start = std::get_if<chess::Position>(&fen);
    if (result.id.isNull() || !start || chess::validatePosition(*start) != chess::PositionError::None)
        return {};
    result.game.reset(*start);
    const auto moves = entry.value(QStringLiteral("moves")).toArray();
    if (moves.size() > kMaxPlies)
        return {};
    for (const auto& move : moves) {
        if (!result.canReplayMove() || !result.game.playUci(move.toString().toStdString()))
            return {};
    }
    const int ply = entry.value(QStringLiteral("ply")).toInt(-1);
    if (ply < 0 || !result.game.goToPly(static_cast<std::size_t>(ply)))
        return {};
    auto& opts = result.options;
    const int side = entry.value(QStringLiteral("computer")).toInt(-1);
    const int level = entry.value(QStringLiteral("level")).toInt(-1);
    if (side < -1 || side > 1 || level < 0 || level > 3)
        return {};
    if (side >= 0)
        opts.computer = static_cast<chess::Color>(side);
    opts.level = static_cast<Level>(level);
    if (opts.computer && entry.value(QStringLiteral("stockfish")).toBool())
        opts.stockfish = Engine::preferredStockfish();
    opts.seconds = entry.value(QStringLiteral("seconds")).toInt();
    opts.increment = entry.value(QStringLiteral("increment")).toInt();
    result.remaining = {entry.value(QStringLiteral("white")).toInteger(-1),
        entry.value(QStringLiteral("black")).toInteger(-1)};
    if (opts.seconds > 0 && result.game.canRedo())
        return {};
    if (opts.seconds < 0 || opts.seconds > 86400 || opts.increment < 0 || opts.increment > 3600)
        return {};
    for (auto time : result.remaining) {
        if (time < 0 || time > 86400000LL + static_cast<qint64>(kMaxPlies) * opts.increment * 1000)
            return {};
    }
    const auto finish = entry.value(QStringLiteral("finish"));
    if (!finish.isUndefined() && !finish.isString())
        return {};
    if (!finish.toString().isEmpty()) {
        if (result.study || result.game.canRedo() || result.game.isOver() || clockExpired(entry)
            || opts.computer == result.game.sideToMove())
            return {};
        if (finish.toString() == QStringLiteral("resignation"))
            result.finish = chess::TerminalReason::Resignation;
        else if (finish.toString() == QStringLiteral("agreement") && !opts.computer)
            result.finish = chess::TerminalReason::DrawAgreement;
        else
            return {};
    }
    return result;
}
} // namespace cines
