#include "Study.hpp"

#include "chess/Fen.hpp"

#include <QRegularExpression>

namespace cines {

std::optional<SavedGame> readPgn(const QString& text, QString& error)
{
    error.clear();
    auto reject = [&error](const QString& reason) -> std::optional<SavedGame> {
        error = reason;
        return {};
    };
    if (text.size() > 1024 * 1024)
        return reject(QObject::tr("Open one game smaller than 1 MB."));
    SavedGame study;
    static const QRegularExpression tag(
        QStringLiteral(R"tag(^\s*\[(\w+)\s+"((?:[^"\\]|\\.)*)"\s*\]\s*$)tag"));
    QString body;
    bool started = false;
    for (const auto& line : text.split(QChar(u'\n'))) {
        if (line.trimmed().isEmpty())
            continue;
        const auto pair = tag.match(line);
        if (pair.hasMatch()) {
            if (started)
                return reject(QObject::tr("Open one game at a time."));
            if (pair.captured(2).size() > 512)
                return reject(QObject::tr("PGN tag too long."));
            if (QStringList{QStringLiteral("White"), QStringLiteral("Black"), QStringLiteral("Date"),
                    QStringLiteral("Round"), QStringLiteral("Site"), QStringLiteral("Event"),
                    QStringLiteral("SetUp"), QStringLiteral("FEN"), QStringLiteral("Result")}
                    .contains(pair.captured(1))) {
                study.headers.insert(pair.captured(1), pair.captured(2));
            }
        } else {
            started = true;
            body += line + QChar(u'\n');
        }
    }
    const auto fen = study.headers.value(QStringLiteral("FEN")).toString();
    if (!fen.isEmpty()) {
        const auto parsed = chess::fen::parse(fen.toStdString());
        const auto* position = std::get_if<chess::Position>(&parsed);
        if (!position || chess::validatePosition(*position) != chess::PositionError::None)
            return reject(QObject::tr("Invalid starting position."));
        study.game.reset(*position);
    } else if (study.headers.value(QStringLiteral("SetUp")).toString() == QStringLiteral("1")) {
        return reject(QObject::tr("Missing starting position."));
    }

    int variation = 0;
    bool comment = false;
    bool lineComment = false;
    QString moves;
    for (const QChar c : body) {
        if (lineComment) {
            if (c == QChar(u'\n'))
                lineComment = false;
        } else if (comment) {
            if (c == QChar(u'}'))
                comment = false;
        } else if (c == QChar(u'{') || c == QChar(u';')) {
            comment = c == QChar(u'{');
            lineComment = !comment;
            moves += QChar(u' ');
        } else if (c == QChar(u'(')) {
            ++variation;
            moves += QChar(u' ');
        } else if (c == QChar(u')')) {
            if (--variation < 0)
                return reject(QObject::tr("Unexpected end of variation."));
        } else if (variation == 0) {
            moves += c;
        }
    }
    if (comment || variation != 0)
        return reject(QObject::tr("Unclosed comment or variation."));
    static const QRegularExpression number(QStringLiteral(R"(^\d+\.{1,3})"));
    static const QRegularExpression annotation(QStringLiteral(R"(\$\d+)"));
    static const QStringList results{
        QStringLiteral("*"), QStringLiteral("1-0"), QStringLiteral("0-1"), QStringLiteral("1/2-1/2")};
    bool ended = false;
    moves.replace(annotation, QStringLiteral(" "));
    for (auto token : moves.simplified().split(QChar(u' '), Qt::SkipEmptyParts)) {
        if (ended)
            return reject(QObject::tr("Found moves after the result."));
        token.remove(number);
        if (token.isEmpty() || token == QStringLiteral("...") || token == QStringLiteral("e.p."))
            continue;
        if (results.contains(token)) {
            ended = true;
            study.headers.insert(QStringLiteral("Result"), token);
            continue;
        }
        if (token.size() > 32 || study.game.currentPly() >= 4096 || !study.canReplayMove()
            || !study.game.playSan(token.toStdString())) {
            return reject(QObject::tr("Cannot play %1 at ply %2.")
                    .arg(token.left(32))
                    .arg(study.game.currentPly() + 1));
        }
    }
    // A flag can fall before the first move. Require a finished movetext
    // result so empty, header-only and unfinished records stay invalid.
    if (study.game.history().empty()
        && (!ended || study.headers.value(QStringLiteral("Result")).toString() == QStringLiteral("*")))
        return reject(QObject::tr("No moves found."));
    study.game.goToPly(0);
    study.study = true;
    return study;
}

QString openingName(const chess::Game& game)
{
    if (game.startPosition() != chess::Position::starting())
        return {};
    struct Opening {
        const char* line;
        const char* name;
    };
    static constexpr Opening book[]{
        {"e4 e5 Nf3 Nc6 Bb5", "Ruy Lopez"},
        {"e4 e5 Nf3 Nc6 Bc4", "Italian Game"},
        {"e4 e5 Nf3 Nc6 d4", "Scotch Game"},
        {"e4 e5 Nf3 Nf6", "Petrov Defence"},
        {"e4 e5 f4", "King's Gambit"},
        {"e4 e5 Nc3", "Vienna Game"},
        {"e4 c5", "Sicilian Defence"},
        {"e4 c6", "Caro-Kann Defence"},
        {"e4 e6", "French Defence"},
        {"e4 d5", "Scandinavian Defence"},
        {"e4 d6 d4 Nf6 Nc3 g6", "Pirc Defence"},
        {"e4 Nf6", "Alekhine Defence"},
        {"d4 d5 c4 e6", "Queen's Gambit Declined"},
        {"d4 d5 c4 dxc4", "Queen's Gambit Accepted"},
        {"d4 d5 c4 c6", "Slav Defence"},
        {"d4 d5 c4", "Queen's Gambit"},
        {"d4 d5 Bf4", "London System"},
        {"d4 Nf6 c4 g6 Nc3 Bg7", "King's Indian Defence"},
        {"d4 Nf6 c4 e6 Nc3 Bb4", "Nimzo-Indian Defence"},
        {"d4 f5", "Dutch Defence"},
        {"c4", "English Opening"},
        {"Nf3", "Zukertort Opening"},
    };
    std::string played;
    for (std::size_t i = 0; i < game.currentPly() && i < 6; ++i) {
        played += game.history()[i].san + " ";
    }
    for (const auto& opening : book) {
        if (played.starts_with(std::string(opening.line) + " "))
            return QString::fromUtf8(opening.name);
    }
    return {};
}
} // namespace cines
