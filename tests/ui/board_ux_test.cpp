#include "BoardGeometry.hpp"
#include "BoardScene.hpp"
#include "BoardView.hpp"
#include "GameController.hpp"
#include "Theme.hpp"

#include <QGraphicsSimpleTextItem>
#include <QGraphicsSvgItem>
#include <QSignalSpy>
#include <QTest>

#include <gtest/gtest.h>

namespace cines {
namespace {

using chess::Square;

TEST(BoardView, KeyboardPlayUsesTheSameSquaresInEitherOrientation)
{
    for (bool flip : {false, true}) {
        GameController game;
        BoardScene scene(game);
        scene.setFlipped(flip);
        BoardView view(game, scene);
        view.show();
        view.focusBoard();
        EXPECT_TRUE(view.accessibleDescription().contains(QStringLiteral("e2 White pawn")));
        QTest::keyClick(&view, Qt::Key_Space);
        EXPECT_EQ(game.selectedSquare(), Square::E2);
        const auto up = flip ? Qt::Key_Down : Qt::Key_Up;
        QTest::keyClick(&view, up);
        QTest::keyClick(&view, up);
        EXPECT_TRUE(view.accessibleDescription().contains(QStringLiteral("e4 empty")));
        EXPECT_TRUE(view.accessibleDescription().contains(QStringLiteral("Legal destination")));
        QTest::keyClick(&view, Qt::Key_Return);
        ASSERT_EQ(game.currentPly(), 1U);
        EXPECT_EQ(game.game().lastMove()->san, "e4");
        EXPECT_TRUE(view.accessibleDescription().contains(QStringLiteral("Last move e4")));
        QTest::keyClick(&view, Qt::Key_T);
        EXPECT_TRUE(view.accessibleDescription().contains(QStringLiteral("Untimed")));
        view.focusBoard();
        QTest::keyClick(&view, Qt::Key_Space);
        EXPECT_EQ(game.selectedSquare(), Square::E7);
        QTest::keyClick(&view, Qt::Key_Escape);
        EXPECT_EQ(game.selectedSquare(), Square::None);
        EXPECT_TRUE(view.accessibleDescription().contains(QStringLiteral("F6")));
    }
}

TEST(BoardView, KeyboardCannotEditAReadOnlyPreviewOrLeaveTheBoard)
{
    GameController game;
    BoardScene scene(game);
    BoardView view(game, scene);
    view.show();
    view.focusBoard();
    for (int i = 0; i < 10; ++i)
        QTest::keyClick(&view, Qt::Key_Left);
    EXPECT_TRUE(view.accessibleDescription().contains(QStringLiteral("a2 White pawn")));
    view.setAttribute(Qt::WA_TransparentForMouseEvents);
    view.focusBoard();
    QTest::keyClick(&view, Qt::Key_Space);
    EXPECT_EQ(game.selectedSquare(), Square::None);
}

TEST(BoardView, ClockAnnouncementReportsBothTimesOnDemand)
{
    GameController game;
    MatchOptions options;
    options.seconds = 165;
    game.startMatch(options);
    BoardScene scene(game);
    BoardView view(game, scene);
    view.focusBoard();
    QTest::keyClick(&view, Qt::Key_T);
    EXPECT_TRUE(view.accessibleDescription().contains(QStringLiteral("White ")));
    EXPECT_TRUE(view.accessibleDescription().contains(QStringLiteral("Black 02:45")));
}

TEST(BoardView, FlipCancelsPressesBeforeAndAfterDragThreshold)
{
    GameController game;
    ASSERT_TRUE(game.setPositionFromFen(QStringLiteral("4k3/8/8/8/3Q4/8/8/4K3 w - - 0 1")));
    BoardScene scene(game);
    BoardView view(game, scene);
    view.resize(500, 500);
    view.show();
    for (const bool lift : {false, true}) {
        const auto start = view.mapFromScene(geometry::squareCentre(Square::D4, scene.isFlipped()));
        const auto finish = start + QPoint(5, 0);
        QTest::mousePress(view.viewport(), Qt::LeftButton, Qt::NoModifier, start);
        if (lift)
            QTest::mouseMove(view.viewport(), finish);
        scene.setFlipped(!scene.isFlipped());
        QTest::mouseMove(view.viewport(), finish);
        QTest::mouseRelease(view.viewport(), Qt::LeftButton, Qt::NoModifier, finish);
        EXPECT_EQ(game.currentPly(), 0U);
        EXPECT_FALSE(scene.hasLiftedPiece());
    }
    const auto start = view.mapFromScene(geometry::squareCentre(Square::D4, false));
    QTest::mousePress(view.viewport(), Qt::RightButton, Qt::NoModifier, start);
    scene.setFlipped(true);
    QTest::mouseRelease(view.viewport(), Qt::RightButton, Qt::NoModifier, start);
    EXPECT_EQ(view.markCount(), 0);
}

TEST(BoardMarks, MarksToggleAndTrackBoardOrientationWithoutMovingPieces)
{
    GameController game;
    BoardScene scene(game);
    BoardView view(game, scene);
    view.resize(500, 500);
    view.show();
    const auto point
        = [&](Square square) { return view.mapFromScene(geometry::squareCentre(square, scene.isFlipped())); };
    const auto circle
        = [&] { QTest::mouseClick(view.viewport(), Qt::RightButton, Qt::NoModifier, point(Square::E2)); };
    circle();
    EXPECT_EQ(view.markCount(), 1);
    scene.setFlipped(true);
    circle();
    EXPECT_EQ(view.markCount(), 0);
    QTest::mousePress(view.viewport(), Qt::RightButton, Qt::NoModifier, point(Square::E2));
    QTest::mouseRelease(view.viewport(), Qt::RightButton, Qt::NoModifier, point(Square::E4));
    circle();
    EXPECT_EQ(view.markCount(), 2);
    EXPECT_FALSE(view.grab().isNull());
    EXPECT_EQ(game.currentPly(), 0U);
    game.selectSquare(Square::E2);
    ASSERT_TRUE(game.moveTo(Square::E4));
    EXPECT_EQ(view.markCount(), 0);
}

// Collects the coordinate labels, which are the only simple-text items on the
// board.
QList<QGraphicsSimpleTextItem*> coordinateLabels(const BoardScene& scene)
{
    QList<QGraphicsSimpleTextItem*> labels;
    for (QGraphicsItem* item : scene.items()) {
        if (auto* text = dynamic_cast<QGraphicsSimpleTextItem*>(item)) {
            labels.append(text);
        }
    }
    return labels;
}

QStringList labelTexts(const BoardScene& scene)
{
    QStringList texts;
    for (QGraphicsSimpleTextItem* label : coordinateLabels(scene)) {
        texts.append(label->text());
    }
    texts.sort();
    return texts;
}

TEST(Theme, FollowsTheColourSchemeAndTreatsUnknownAsLight)
{
    EXPECT_EQ(Theme::forScheme(Qt::ColorScheme::Dark).lightSquare, Theme::dark().lightSquare);
    EXPECT_EQ(Theme::forScheme(Qt::ColorScheme::Light).lightSquare, Theme::light().lightSquare);

    // A platform with no preference is not a reason to guess dark.
    EXPECT_EQ(Theme::forScheme(Qt::ColorScheme::Unknown).lightSquare, Theme::light().lightSquare);
}

TEST(Theme, AnExplicitChoiceIgnoresTheDesktop)
{
    EXPECT_EQ(themeFor(ThemeChoice::Light).darkSquare, Theme::light().darkSquare);
    EXPECT_EQ(themeFor(ThemeChoice::Dark).darkSquare, Theme::dark().darkSquare);
}

TEST(Theme, LightAndDarkAreActuallyDifferent)
{
    EXPECT_NE(Theme::light().lightSquare, Theme::dark().lightSquare);
    EXPECT_NE(Theme::light().darkSquare, Theme::dark().darkSquare);
    EXPECT_NE(Theme::light().check, Theme::dark().check);
}

TEST(BoardCoordinates, EightFilesAndEightRanksAreDrawn)
{
    GameController controller;
    BoardScene scene(controller);

    EXPECT_EQ(coordinateLabels(scene).size(), 16);
    EXPECT_EQ(labelTexts(scene),
        (QStringList{QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("3"), QStringLiteral("4"),
            QStringLiteral("5"), QStringLiteral("6"), QStringLiteral("7"), QStringLiteral("8"),
            QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c"), QStringLiteral("d"),
            QStringLiteral("e"), QStringLiteral("f"), QStringLiteral("g"), QStringLiteral("h")}));
}

// The labels live inside the edge squares rather than in a margin, so the
// board is still exactly eight squares wide.
TEST(BoardCoordinates, StayInsideTheBoard)
{
    GameController controller;
    BoardScene scene(controller);

    for (QGraphicsSimpleTextItem* label : coordinateLabels(scene)) {
        const QRectF bounds = label->mapRectToScene(label->boundingRect());
        EXPECT_TRUE(geometry::boardRect().contains(bounds)) << label->text().toStdString();
    }
    EXPECT_EQ(scene.sceneRect(), geometry::boardRect());
}

TEST(BoardCoordinates, FollowTheBoardWhenItIsFlipped)
{
    GameController controller;
    BoardScene scene(controller);

    QList<QPointF> before;
    for (QGraphicsSimpleTextItem* label : coordinateLabels(scene)) {
        before.append(label->pos());
    }

    scene.setFlipped(true);

    QList<QPointF> after;
    for (QGraphicsSimpleTextItem* label : coordinateLabels(scene)) {
        after.append(label->pos());
    }

    EXPECT_NE(before, after);
    EXPECT_EQ(labelTexts(scene).size(), 16) << "the same labels, in new places";
}

TEST(BoardCoordinates, ChangeColourWithTheTheme)
{
    GameController controller;
    BoardScene scene(controller);
    scene.setTheme(Theme::light());

    const QColor lightThemeColour = coordinateLabels(scene).first()->brush().color();

    scene.setTheme(Theme::dark());
    const QColor darkThemeColour = coordinateLabels(scene).first()->brush().color();

    EXPECT_NE(lightThemeColour, darkThemeColour);
}

// Animation is cosmetic: the rebuild has already put every piece where the
// rules say it is, and the animation only changes where it is drawn on the way
// there. With animation off, the piece is simply there.
TEST(BoardAnimation, WithAnimationOffThePieceIsAtItsDestinationImmediately)
{
    GameController controller;
    BoardScene scene(controller);
    scene.setAnimationEnabled(false);

    controller.selectSquare(Square::E2);
    ASSERT_TRUE(controller.moveTo(Square::E4));
    scene.noteMovePlayed(controller.lastMove()->move);
    scene.rebuildPieces();

    QGraphicsSvgItem* pawn = scene.pieceItemAt(Square::E4);
    ASSERT_NE(pawn, nullptr);

    const QRectF drawn = pawn->mapRectToScene(pawn->boundingRect());
    EXPECT_TRUE(geometry::squareRect(Square::E4, false).contains(drawn.center()));
}

TEST(BoardAnimation, DraggedPieceSettlesFromItsDropPoint)
{
    GameController controller;
    BoardScene scene(controller);
    controller.selectSquare(Square::E2);
    scene.liftPiece(Square::E2);
    const auto drop = geometry::squareCentre(Square::E4, false) + QPointF(10, 5);
    scene.moveLiftedPieceTo(drop);
    ASSERT_TRUE(controller.moveTo(Square::E4));
    scene.noteMovePlayed(controller.lastMove()->move);
    scene.rebuildPieces();
    auto* pawn = scene.pieceItemAt(Square::E4);
    ASSERT_NE(pawn, nullptr);
    EXPECT_EQ(pawn->sceneBoundingRect().center(), drop);
}

TEST(BoardAnimation, WithAnimationOnThePieceStartsFromWhereItCameFrom)
{
    GameController controller;
    BoardScene scene(controller);
    ASSERT_TRUE(scene.isAnimationEnabled());

    controller.selectSquare(Square::E2);
    ASSERT_TRUE(controller.moveTo(Square::E4));
    scene.noteMovePlayed(controller.lastMove()->move);
    scene.rebuildPieces();

    QGraphicsSvgItem* pawn = scene.pieceItemAt(Square::E4);
    ASSERT_NE(pawn, nullptr);

    // The animation has been started but not stepped, so the piece is drawn on
    // the square it left.
    const QRectF drawn = pawn->mapRectToScene(pawn->boundingRect());
    EXPECT_TRUE(geometry::squareRect(Square::E2, false).contains(drawn.center()));
}

TEST(BoardAnimation, AnUndoneMoveTravelsTheOtherWay)
{
    GameController controller;
    BoardScene scene(controller);

    controller.selectSquare(Square::E2);
    ASSERT_TRUE(controller.moveTo(Square::E4));
    const chess::Move move = controller.lastMove()->move;

    controller.undo();
    scene.noteMoveUndone(move);
    scene.rebuildPieces();

    QGraphicsSvgItem* pawn = scene.pieceItemAt(Square::E2);
    ASSERT_NE(pawn, nullptr);

    const QRectF drawn = pawn->mapRectToScene(pawn->boundingRect());
    EXPECT_TRUE(geometry::squareRect(Square::E4, false).contains(drawn.center()))
        << "it starts where it was and returns to where it came from";
}

// A castle moves two pieces. Animating only the king would look like it
// teleported past a rook that never moved.
TEST(BoardAnimation, CastlingMovesTheRookAsWell)
{
    GameController controller;
    ASSERT_TRUE(controller.setPositionFromFen(QStringLiteral("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1")));
    BoardScene scene(controller);

    controller.selectSquare(Square::E1);
    ASSERT_TRUE(controller.moveTo(Square::G1));
    scene.noteMovePlayed(controller.lastMove()->move);
    scene.rebuildPieces();

    QGraphicsSvgItem* rook = scene.pieceItemAt(Square::F1);
    ASSERT_NE(rook, nullptr);

    const QRectF drawn = rook->mapRectToScene(rook->boundingRect());
    EXPECT_TRUE(geometry::squareRect(Square::H1, false).contains(drawn.center()))
        << "the rook sets off from the corner it stood in";
}

TEST(BoardAnimation, ARebuildWithNoNotedMoveDoesNotAnimate)
{
    GameController controller;
    BoardScene scene(controller);
    scene.rebuildPieces();

    QGraphicsSvgItem* pawn = scene.pieceItemAt(Square::E2);
    ASSERT_NE(pawn, nullptr);

    const QRectF drawn = pawn->mapRectToScene(pawn->boundingRect());
    EXPECT_TRUE(geometry::squareRect(Square::E2, false).contains(drawn.center()));
}

// A piece with nowhere to go is not selected at all. Highlighting it would
// invite the player to drag it around only for every drop to be refused, and
// the documented contract says as much.
TEST(GameControllerSelection, APieceWithNoLegalMoveIsNotSelected)
{
    GameController controller;
    // The knight on e2 is pinned to the king on e1 by the rook on e8.
    ASSERT_TRUE(controller.setPositionFromFen(QStringLiteral("4r2k/8/8/8/8/8/4N3/4K3 w - - 0 1")));

    QSignalSpy selectionSpy(&controller, &GameController::selectionChanged);
    controller.selectSquare(Square::E2);

    EXPECT_EQ(controller.selectedSquare(), Square::None);
    EXPECT_TRUE(controller.legalTargets().isEmpty());
    EXPECT_EQ(selectionSpy.count(), 0) << "nothing changed, so nothing was announced";
}

TEST(GameControllerSelection, APieceThatCanMoveIsStillSelected)
{
    GameController controller;
    controller.selectSquare(Square::E2);
    EXPECT_EQ(controller.selectedSquare(), Square::E2);
    EXPECT_FALSE(controller.legalTargets().isEmpty());
}

// A rebuild deletes the item being dragged. Whoever is dragging has to be told,
// or the view keeps believing the drag is live and plays a move when the button
// finally comes up.
TEST(BoardScene, RebuildingDuringADragAnnouncesThatThePieceIsGone)
{
    GameController controller;
    BoardScene scene(controller);
    QSignalSpy invalidatedSpy(&scene, &BoardScene::draggedPieceInvalidated);

    scene.liftPiece(Square::E2);
    ASSERT_TRUE(scene.hasLiftedPiece());

    scene.setFlipped(true);

    EXPECT_EQ(invalidatedSpy.count(), 1);
    EXPECT_FALSE(scene.hasLiftedPiece());
}

TEST(BoardScene, RebuildingWithNoDragInProgressAnnouncesNothing)
{
    GameController controller;
    BoardScene scene(controller);
    QSignalSpy invalidatedSpy(&scene, &BoardScene::draggedPieceInvalidated);

    scene.rebuildPieces();

    EXPECT_EQ(invalidatedSpy.count(), 0);
}

TEST(GameControllerAnimation, UndoAnnouncesTheMoveItTookBack)
{
    GameController controller;
    QSignalSpy undoneSpy(&controller, &GameController::moveUndone);

    controller.selectSquare(Square::E2);
    ASSERT_TRUE(controller.moveTo(Square::E4));

    controller.undo();

    ASSERT_EQ(undoneSpy.count(), 1);
    EXPECT_EQ(undoneSpy.at(0).at(0).value<chess::Move>().to, Square::E4);
}

TEST(GameControllerAnimation, UndoWithNothingToTakeBackSaysNothing)
{
    GameController controller;
    QSignalSpy undoneSpy(&controller, &GameController::moveUndone);

    controller.undo();

    EXPECT_EQ(undoneSpy.count(), 0);
}

// Redo replays a move, so it announces one just as playing it did, and the
// board animates it the same way.
TEST(GameControllerAnimation, RedoAnnouncesTheMoveAgain)
{
    GameController controller;
    controller.selectSquare(Square::E2);
    ASSERT_TRUE(controller.moveTo(Square::E4));
    controller.undo();

    QSignalSpy moveSpy(&controller, &GameController::moveMade);
    controller.redo();

    ASSERT_EQ(moveSpy.count(), 1);
    EXPECT_EQ(moveSpy.at(0).at(0).value<chess::Move>().to, Square::E4);
    EXPECT_EQ(moveSpy.at(0).at(1).toString(), QStringLiteral("e4"));
}

} // namespace
} // namespace cines
