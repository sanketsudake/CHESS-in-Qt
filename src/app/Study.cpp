#include "Study.hpp"

#include "chess/Fen.hpp"

#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QRegularExpression>

namespace cines {

std::optional<SavedGame> readPgn(const QString& text, QString& error, std::vector<StudyLine>* lines)
{
    error.clear();
    if (lines)
        lines->clear();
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

    // Keep the text of each side line with the move it replaces. Each
    // branch has its own position, so even deeply nested SAN is checked.
    static const QRegularExpression lex(
        QStringLiteral(R"(\{[^}]*\}|;[^\n]*|\$\d+|\d+\.{1,3}|[^\s(){};$]+|[(){}$])"));
    static const QStringList results{
        QStringLiteral("*"), QStringLiteral("1-0"), QStringLiteral("0-1"), QStringLiteral("1/2-1/2")};
    struct Branch {
        SavedGame record;
        QStringList text;
        chess::Position before;
        std::size_t index = 0;
    };
    std::vector<Branch> stack(1);
    stack.front().record = std::move(study);
    QStringList notes{QString()};
    auto annotate = [&notes](const QString& value) {
        if (!notes.last().isEmpty())
            notes.last() += QChar(u' ');
        notes.last() += value;
    };
    bool ended = false;
    int plies = 0;
    int variations = 0;
    auto tokens = lex.globalMatch(body);
    while (tokens.hasNext()) {
        auto token = tokens.next().captured();
        auto& branch = stack.back();
        auto& record = branch.record;
        auto& game = record.game;
        const bool main = stack.size() == 1;
        if (token == QStringLiteral("{") || token == QStringLiteral("}") || token == QStringLiteral("$"))
            return reject(QObject::tr("Invalid comment or annotation."));
        if (token.startsWith(QChar(u';'))) {
            token = QStringLiteral("{%1}").arg(token.mid(1).replace(QChar(u'}'), QChar(u']')));
        }
        if (token.startsWith(QChar(u'{')) || token.startsWith(QChar(u'$'))) {
            if (main)
                annotate(token);
            else
                branch.text.append(token);
            continue;
        }
        if (ended)
            return reject(QObject::tr("Found moves after the result."));
        if (token == QStringLiteral("(")) {
            if (!game.canUndo() || stack.size() >= 33 || ++variations > 2048)
                return reject(QObject::tr("Missing parent move or too many variations."));
            Branch child;
            child.record.game.reset(branch.before);
            if (lines) {
                child.index = lines->size();
                lines->emplace_back();
            }
            stack.push_back(std::move(child));
            continue;
        }
        if (token == QStringLiteral(")")) {
            if (main || !game.canUndo())
                return reject(QObject::tr("Empty or unmatched variation."));
            const auto line = branch.text.join(QChar(u' '));
            if (lines)
                (*lines)[branch.index] = {line, std::move(game)};
            stack.pop_back();
            const auto wrapped = QStringLiteral("(%1)").arg(line);
            if (stack.size() == 1)
                annotate(wrapped);
            else
                stack.back().text.append(wrapped);
            continue;
        }
        if (results.contains(token)) {
            if (!main)
                return reject(QObject::tr("Unexpected result inside a variation."));
            ended = true;
            record.headers.insert(QStringLiteral("Result"), token);
            continue;
        }
        if (!main)
            branch.text.append(token);
        if (token.endsWith(QChar(u'.'))) {
            // Some writers put a continuation in parentheses and explicitly
            // number the next move instead of repeating the previous number.
            if (!main && !game.canUndo()) {
                const auto& next = stack[stack.size() - 2].record.game.position();
                const auto suffix
                    = next.sideToMove == chess::Color::White ? QStringLiteral(".") : QStringLiteral("...");
                if (token == QString::number(next.fullmoveNumber) + suffix)
                    game.reset(next);
            }
            if (token == QStringLiteral("e.p.") || token == QStringLiteral("...") || token.front().isDigit())
                continue;
        }
        if (token.size() > 32 || ++plies > 16384 || game.currentPly() >= 4096)
            return reject(QObject::tr("Move or game is too long."));
        branch.before = game.position();
        if (!record.canReplayMove() || !game.playSan(token.toStdString()))
            return reject(QObject::tr("Cannot play %1 at ply %2.").arg(token).arg(game.currentPly() + 1));
        if (main) {
            notes.append(QString());
            static const QRegularExpression glyph(QStringLiteral(R"([!?]+$)"));
            const auto mark = glyph.match(token).captured();
            if (!mark.isEmpty())
                annotate(mark);
        }
    }
    if (stack.size() != 1)
        return reject(QObject::tr("Unclosed variation."));
    study = std::move(stack.front().record);
    while (!notes.isEmpty() && notes.last().isEmpty())
        notes.removeLast();
    if (!notes.isEmpty())
        study.headers.insert(QStringLiteral("Annotations"), QJsonArray::fromStringList(notes));
    // A flag can fall before the first move. Require a finished movetext
    // result so empty, header-only and unfinished records stay invalid.
    if (study.game.history().empty()
        && (!ended || study.headers.value(QStringLiteral("Result")).toString() == QStringLiteral("*")))
        return reject(QObject::tr("No moves found."));
    study.game.goToPly(0);
    study.study = true;
    return study;
}

const QList<Opening>& openings()
{
    static const auto book = [] {
        QList<Opening> rows;
        QFile file(QStringLiteral(":/study/openings.tsv"));
        if (file.open(QIODevice::ReadOnly)) {
            while (!file.atEnd()) {
                const auto fields = QString::fromUtf8(file.readLine()).trimmed().split(QChar(u'\t'));
                if (fields.size() == 3)
                    rows.append(Opening{fields[0], fields[1], fields[2]});
            }
        }
        return rows;
    }();
    return book;
}

QString playedLine(const chess::Game& game)
{
    if (game.startPosition() != chess::Position::starting())
        return {};
    QStringList moves;
    for (std::size_t i = 0; i < game.currentPly(); ++i)
        moves << QString::fromStdString(game.history()[i].san);
    return moves.join(QChar(u' '));
}

QString openingName(const chess::Game& game)
{
    if (game.startPosition() != chess::Position::starting())
        return {};
    static const auto names = [] {
        QHash<QString, QString> byLine;
        for (const auto& row : openings())
            byLine.insert(row.moves, row.name);
        return byLine;
    }();
    QString line;
    QString name;
    for (std::size_t i = 0; i < game.currentPly() && i < 100; ++i) {
        if (i != 0)
            line += QChar(u' ');
        line += QString::fromStdString(game.history()[i].san);
        const auto found = names.constFind(line);
        if (found != names.cend())
            name = found.value();
    }
    return name;
}
} // namespace cines
