#include "PieceRenderer.hpp"
#include "StudyDialogs.hpp"
#include "chess/Fen.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QSpinBox>
#include <QSvgRenderer>
#include <QToolButton>

namespace cines {
namespace {
using Rights = chess::CastlingRights;
constexpr std::array<Rights::Flag, 4> flags{
    Rights::WhiteKingSide, Rights::WhiteQueenSide, Rights::BlackKingSide, Rights::BlackQueenSide};

QString positionError(const chess::Position& pos)
{
    const auto error = chess::validatePosition(pos);
    if (error != chess::PositionError::None)
        return QString::fromStdString(std::string(chess::describe(error)));
    for (const auto side : {chess::Color::White, chess::Color::Black}) {
        const int rank = side == chess::Color::White ? 0 : 7;
        for (const int file : {0, 7}) {
            const auto flag = file == 0 ? Rights::queenSideFor(side) : Rights::kingSideFor(side);
            if (pos.castling.has(flag)
                && (pos.board.pieceAt(chess::makeSquare(4, rank))
                        != chess::Piece{chess::PieceType::King, side}
                    || pos.board.pieceAt(chess::makeSquare(file, rank))
                        != chess::Piece{chess::PieceType::Rook, side}))
                return QObject::tr("Clear castling rights for a missing king or rook.");
        }
    }
    const auto target = pos.enPassantTarget;
    if (chess::isValid(target)) {
        const auto pushed = chess::opposite(pos.sideToMove);
        const bool white = pushed == chess::Color::White;
        const auto file = static_cast<int>(chess::fileOf(target));
        if (static_cast<int>(chess::rankOf(target)) != (white ? 2 : 5) || !pos.board.isEmpty(target)
            || !pos.board.isEmpty(chess::makeSquare(file, white ? 1 : 6)) || pos.halfmoveClock != 0
            || pos.board.pieceAt(chess::makeSquare(file, white ? 3 : 4))
                != chess::Piece{chess::PieceType::Pawn, pushed})
            return QObject::tr("Check the en passant square and half-move clock after the last pawn move.");
    }
    return {};
}
} // namespace

std::optional<QString> editPosition(QWidget* parent, const Theme& theme, const chess::Position& start)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("Position editor"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* body = new QHBoxLayout;
    auto* grid = new QGridLayout;
    grid->setSpacing(0);
    body->addLayout(grid);
    auto* settings = new QVBoxLayout;
    body->addLayout(settings, 1);
    layout->addLayout(body);
    QComboBox palette;
    palette.setAccessibleName(QObject::tr("Piece to place"));
    palette.setIconSize({30, 30});
    palette.addItem(QObject::tr("Erase"));
    PieceRenderer pieces;
    const auto choices = QByteArrayLiteral(" KQRBNPkqrbnp");
    const QStringList names{QObject::tr("White king"), QObject::tr("White queen"), QObject::tr("White rook"),
        QObject::tr("White bishop"), QObject::tr("White knight"), QObject::tr("White pawn"),
        QObject::tr("Black king"), QObject::tr("Black queen"), QObject::tr("Black rook"),
        QObject::tr("Black bishop"), QObject::tr("Black knight"), QObject::tr("Black pawn")};
    for (qsizetype i = 1; i < choices.size(); ++i) {
        QPixmap pixmap(96, 96);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        if (auto* svg = pieces.rendererFor(*chess::pieceFromChar(choices[i])))
            svg->render(&painter);
        painter.end();
        palette.addItem(QIcon(pixmap), names[i - 1]);
    }
    settings->addWidget(&palette);
    auto* guide = new QLabel(QObject::tr("Select a piece and click a square. Right-click to erase."));
    guide->setWordWrap(true);
    settings->addWidget(guide);
    auto* form = new QFormLayout;
    settings->addLayout(form);
    QComboBox side;
    side.addItems({QObject::tr("White"), QObject::tr("Black")});
    form->addRow(QObject::tr("To move"), &side);
    std::array<QCheckBox, 4> rights;
    const QStringList labels{QObject::tr("White O-O"), QObject::tr("White O-O-O"), QObject::tr("Black O-O"),
        QObject::tr("Black O-O-O")};
    auto* castling = new QGridLayout;
    settings->addLayout(castling);
    for (int i = 0; i < 4; ++i) {
        auto& box = rights[static_cast<std::size_t>(i)];
        box.setText(labels[i]);
        castling->addWidget(&box, i / 2, i % 2);
    }
    QComboBox ep;
    ep.addItem(QStringLiteral("-"));
    for (int rank : {2, 5})
        for (int file = 0; file < 8; ++file)
            ep.addItem(QString::fromStdString(chess::toString(chess::makeSquare(file, rank))));
    QSpinBox half, full;
    half.setRange(0, 1000000000);
    full.setRange(1, 1000000000);
    auto* clocks = new QFormLayout;
    clocks->addRow(QObject::tr("En passant"), &ep);
    clocks->addRow(QObject::tr("Half-move clock"), &half);
    clocks->addRow(QObject::tr("Move number"), &full);
    settings->addLayout(clocks);
    auto* reset = new QPushButton(QObject::tr("Starting position"));
    auto* clear = new QPushButton(QObject::tr("Clear board"));
    settings->addStretch();
    settings->addWidget(reset);
    settings->addWidget(clear);
    QLineEdit fen;
    fen.setAccessibleName(QObject::tr("Position in FEN"));
    fen.setReadOnly(true);
    layout->addWidget(&fen);
    QLabel status;
    status.setTextFormat(Qt::PlainText);
    status.setWordWrap(true);
    layout->addWidget(&status);
    QDialogButtonBox buttons(QDialogButtonBox::Cancel);
    auto* open = buttons.addButton(QObject::tr("Play position"), QDialogButtonBox::AcceptRole);
    layout->addWidget(&buttons);
    QObject::connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    chess::Position pos;
    std::array<QToolButton*, 64> squares{};
    auto refresh = [&] {
        pos.sideToMove = side.currentIndex() == 0 ? chess::Color::White : chess::Color::Black;
        pos.castling = {};
        for (std::size_t i = 0; i < flags.size(); ++i)
            if (rights[i].isChecked())
                pos.castling.add(flags[i]);
        pos.halfmoveClock = half.value();
        pos.fullmoveNumber = full.value();
        pos.enPassantTarget
            = chess::squareFromString(ep.currentText().toStdString()).value_or(chess::Square::None);
        fen.setText(QString::fromStdString(chess::fen::serialise(pos)));
        const auto error = positionError(pos);
        status.setText(error.isEmpty() ? QObject::tr("Ready to play") : error);
        open->setEnabled(error.isEmpty());
    };
    auto paint = [&] {
        for (std::size_t i = 0; i < squares.size(); ++i) {
            auto square = static_cast<chess::Square>(i);
            auto piece = pos.board.pieceAt(square);
            int choice = piece.isEmpty() ? 0 : static_cast<int>(choices.indexOf(chess::toChar(piece)));
            squares[i]->setIcon(palette.itemIcon(choice));
            squares[i]->setAccessibleName(QString::fromStdString(chess::toString(square)) + QChar(u' ')
                + (choice == 0 ? QObject::tr("empty") : palette.itemText(choice)));
        }
        refresh();
    };
    for (std::size_t i = 0; i < squares.size(); ++i) {
        auto* tile = new QToolButton;
        squares[i] = tile;
        const auto square = static_cast<chess::Square>(i);
        tile->setObjectName(QString::fromStdString(chess::toString(square)));
        tile->setFixedSize(48, 48);
        tile->setIconSize({43, 43});
        tile->setStyleSheet(QStringLiteral(
            "QToolButton { background: %1; border: none; } QToolButton:focus { border: 2px solid #1362ae; }")
                .arg((chess::isLightSquare(square) ? theme.lightSquare : theme.darkSquare).name()));
        grid->addWidget(
            tile, 7 - static_cast<int>(chess::rankOf(square)), static_cast<int>(chess::fileOf(square)));
        tile->setContextMenuPolicy(Qt::CustomContextMenu);
        QObject::connect(tile, &QWidget::customContextMenuRequested, &dialog, [&, square] {
            pos.board.clearSquare(square);
            paint();
        });
        QObject::connect(tile, &QToolButton::clicked, &dialog, [&, square] {
            pos.board.setPiece(
                square, chess::pieceFromChar(choices[palette.currentIndex()]).value_or(chess::Piece{}));
            paint();
        });
    }
    auto load = [&](const chess::Position& value) {
        pos = value;
        side.setCurrentIndex(value.sideToMove == chess::Color::White ? 0 : 1);
        for (std::size_t i = 0; i < flags.size(); ++i)
            rights[i].setChecked(value.castling.has(flags[i]));
        ep.setCurrentText(QString::fromStdString(chess::toString(value.enPassantTarget)));
        half.setValue(value.halfmoveClock);
        full.setValue(value.fullmoveNumber);
        paint();
    };
    QObject::connect(reset, &QPushButton::clicked, &dialog, [&] { load(chess::Position::starting()); });
    QObject::connect(clear, &QPushButton::clicked, &dialog, [&] {
        load({});
        palette.setCurrentIndex(1);
    });
    for (auto& right : rights)
        QObject::connect(&right, &QCheckBox::toggled, &dialog, refresh);
    QObject::connect(&side, &QComboBox::currentIndexChanged, &dialog, refresh);
    QObject::connect(&ep, &QComboBox::currentIndexChanged, &dialog, refresh);
    QObject::connect(&half, &QSpinBox::valueChanged, &dialog, refresh);
    QObject::connect(&full, &QSpinBox::valueChanged, &dialog, refresh);
    load(start);
    if (dialog.exec() != QDialog::Accepted || !open->isEnabled())
        return {};
    return fen.text();
}
} // namespace cines
