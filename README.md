# CINES — Desktop Chess

Play chess offline against a friend or a computer on Linux, macOS and Windows.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="screenshot/board-dark.png">
  <img alt="CINES chessboard after White castles kingside" src="screenshot/board.png">
</picture>

## Start a game

Choose **New game** and select two players or a computer opponent.
Play White, Black or a random colour at one of four difficulty levels.
The built-in opponent works without downloads.
For stronger play, install [Stockfish](https://stockfishchess.org/download/) separately.
CINES looks for it on your system, or you can select a trusted executable in the dialog.
Resumed Stockfish games use the executable you selected on this device if it is still available.
If the selection has been reset, CINES tells you when it uses the system installation.
If the engine fails, the built-in opponent finishes the game.

Undo takes back your last turn and the computer reply together.
Choose **Game → Resign** on your turn to concede the game.
In a two-player game, choose **Game → Offer draw** and let the other player accept or decline.
The clock runs while the prompt is open.
If time runs out first, the clock decides the result.
At the end, choose **Rematch**, **Review game** or **New game**.

### Play with the keyboard

Press **F6** on the board or in a puzzle.
The cursor starts at e2 for White or e7 for Black, or on the selected piece.
Use the arrow keys to move the cursor.
They follow the view when you flip the board.
Press **Space** or **Enter** to select a piece, then press it again at the destination.
Press **T** to read the clocks and the side to move.
Press **Escape** to cancel selection and return the arrow keys to replay.

A black and white outline shows the current square.
CINES sends the square, piece, legal destinations and last move to the screen reader through Qt.

## Clocks and recent games

Choose untimed play or a 1+0, 3+2, 5+0 or 10+5 clock.
The first number is minutes per player.
The second is seconds added after each move.
Choose **Custom** to set a starting time from one second to 24 hours per side.
You can also set an increment from 0 to 3,600 seconds.
The clock starts when the game opens.
Timed games allow review once the game ends.
Enable **View → Move sound** for a system sound after moves.

CINES saves the last 50 games on this device after each move and when the window closes.
Use **Recent games** to resume a match with its remaining time or review a result.
The clock stops while the application is closed.
If a save fails, the current game stays open so you can copy the moves or retry.

## Study a game

Open one PGN file with **Game → Open PGN**.
CINES checks the moves in the main line and in each variation.
It keeps comments, move annotations and variations when you save the game or export PGN.
Use Left and Right to replay the game, or select a move in the list.
Playing a different move replaces the rest of the line.
Replaying the recorded move on the board works like stepping forward.
Review keeps the recorded result until you change the moves.
You can review moves saved by older versions after a draw by insufficient material.
You can also reopen a game that ended on time before the first move.
Use **Save PGN** to write the game to a new file.

**Hint** suggests a legal move with Stockfish when available or the built-in opponent.
**Review move** compares the last move with alternatives.
Assistance and the Study menu are disabled during live timed games.

### Edit a study

Choose **Study → Study editor** to edit the PGN.
Put the cursor after a move, then select **Comment** or **Variation**.
For example, enter `1. e4 {Controls the centre} e5 (1... c5 2. Nf3) 2. Nf3 *`.
Choose **Check and preview** and select a line to replay it.
**Open edited copy** keeps the main line and all the variations together.
The original game stays in recent games.
The reader accepts one game up to 1 MB with up to 4,096 half-moves per line, 16,384 in total, 2,048 variations and 32 levels of nesting.

### Explore an opening

Choose **Study → Opening explorer** to search 3,865 lines by name, ECO code or moves.
**Continue my moves** filters the list by the exact move order on your board.
Clear it to see all openings.
Use **Back** and **Next** to preview a line.
Choose **Study opening** to open it at the position shown.

### Set up a position

Choose **Study → Position editor**.
Pick a piece and click a square to place it.
Right-click to erase it.
Set the side to move, castling rights, en passant target and move counters.
Copy the FEN from the field below the board or select **Play position**.
CINES checks the position before play.

### Analyse a game

Choose **Analyse game** beside the board or in the **Training** menu.
CINES reviews the entire recorded line, even if you opened a PGN at its first move.
Select a point on the graph or a row in the table to see the position after that move.
Positive scores favour White.
Negative scores favour Black.
Use **Next blunder** to jump to a large loss, then **Show best move** to compare the two positions.
Closing the window stops the analysis and leaves the original game unchanged.

![CINES game analysis with a selected queen blunder](screenshot/analysis.png)

Both review tools use the built-in three-ply search.
They follow captures, promotions and replies to check for up to three extra plies.
The scores are estimates and can miss deeper tactics.
A mistake costs at least one pawn compared with the best move found.
A blunder costs at least three.
Each player's estimated accuracy is the mean of `100 × exp(−loss in pawns / 3)` over their moves.
An equally good move earns 100 points.
A loss of three pawns earns about 37.

## Practice and teach

Choose **Puzzles** to try today's position or filter 1,200 offline puzzles by level and theme.
Find mates, forks, pins, skewers, discovered attacks, deflections, sacrifices and hanging pieces.
Play the best continuation.
CINES plays the other side's replies.
Any immediate checkmate counts.

Choose **Practise my level** to start with beginner puzzles.
Solve ten different puzzles at that level to progress to intermediate, then ten more at intermediate to reach advanced.
You can select any level at any time.
**Next** prefers unsolved puzzles within the current filters.
**Hint** shows the next move.
**Retry** restarts the position.

Solve a puzzle each day to build a streak.
Your progress, current streak and longest streak stay on this device.

Right-click a square to circle it.
Drag with the right button to draw an arrow.
Repeat a mark to remove it.
A move clears the marks.
On the main board you can also press Escape.

**Statistics** counts completed local games and your results against the computer in the last 50 saves.
Studies, unfinished games and pasted positions with no moves do not count.
A match also counts if a player resigns, both players agree to a draw or a clock expires before the first move.

## What it does

Chess, by the actual rules.
Castling, en passant, promotion to any piece,
check, checkmate and stalemate,
and the three ways a game can be drawn without either side agreeing to it:
the fifty-move rule, threefold repetition, and material neither side can mate with.

The board scales with the window and stays square.
Pieces are drawn from SVG, so they stay sharp at any size and on a high density display.
Legal moves are shown as you pick a piece up —
a dot for a quiet move, a ring for a capture —
and the last move played stays marked so you can see what just happened.
A king in check is marked in red.

Move by clicking twice or by dragging.
Pieces glide to their squares rather than jumping.
The board follows your desktop's light or dark setting, or you can pick one.

Alongside the board: the moves so far in algebraic notation,
which you can click to rewind through the game;
what each side has captured, with the material difference;
and Copy Position (FEN) and Copy Game (PGN) for taking a game elsewhere.

## Installing

macOS, via Homebrew:

```
brew install --cask sanketsudake/tap/cines
```

Linux, Windows and macOS builds are attached to
[each release](https://github.com/sanketsudake/CINES/releases) —
an AppImage, a portable zip, and a disk image.

On Windows, extract the entire ZIP and run `cines.exe` from that folder.
The ZIP includes the Visual C++ runtime.

The universal macOS build requires macOS 12 or later and has no Apple Developer ID signature.
See [Apple's guidance for downloaded apps](https://support.apple.com/en-us/102445).

## Building

Needs CMake 3.25 or newer, a C++20 compiler, and Qt 6.8 or newer.

```
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

On Linux, run `./build/dev/src/app/cines`.
On macOS, open `build/dev/src/app/CINES.app`.
On Windows, run `build\dev\src\app\cines.exe`.

Qt is found through `CMAKE_PREFIX_PATH` if it is not on the default search path:

```
CMAKE_PREFIX_PATH=/opt/homebrew/opt/qt cmake --preset dev
```

Building only the rules, with no Qt at all, is `-DCINES_BUILD_APP=OFF`.

### Experimental private multiplayer

Standard builds keep networking off.
To try the CINES 2.0 development build, follow the [private room instructions](verification/multiplayer/release-plan.md).
The [verification results](verification/multiplayer/summary.md) explain which checks still need real devices.

### Presets

| Preset | For |
|---|---|
| `dev` | Debug, assertions on, warnings not fatal |
| `release` | Optimised, tests off |
| `ci` | Warnings are errors |
| `ci-asan` | Address and undefined-behaviour sanitizers |
| `ci-coverage` | gcov instrumentation |

## How it is put together

The rules are a static library that **includes no Qt header**.
That is the load-bearing constraint:
it is what lets the rules be tested without a display,
and what would let the interface be replaced without touching them.

```
src/core/     the rules      no Qt, ~250 tests
src/app/      the interface  Qt 6 Widgets
tools/        board_snapshot renders a position to a PNG with no window
```

Inside the rules, each type owns one thing:
`Board` is piece placement, `Position` adds side to move and castling rights,
`MoveGenerator` produces moves, `Rules` decides check and how a game ended,
`Game` keeps the history.
The interface never reasons about castling or whose turn it is —
`GameController` is the only place the two meet.

The [session checks](verification/README.md) replay timed games and test the archive, PGN exports and board controls.

### Are the rules right?

Move generation is checked by [perft](https://www.chessprogramming.org/Perft):
counting the leaf nodes of the move tree to a fixed depth
and comparing against published counts.
The numbers are exact,
so a single mishandled castling or en passant case shows up as a wrong number
rather than as a bug found during a game.

All six standard positions match, every one to depth 4,
and separately verified deeper — the start position to depth 6 (119,060,324 nodes)
and Kiwipete to depth 5 (193,690,690).

```
cmake --preset dev -DCINES_SLOW_TESTS=ON   # adds the deep levels
```

## History

Written in 2012 by Sagar Rakshe, Nisarg Patel, Sanket Sudake and Nikhil Pachpande,
as a Qt 4 application.
Rewritten in 2026 against Qt 6.

The original kept its state in globals — two of them named `exp` and `max`,
which shadow `<cmath>` — and fused board square, piece, painter and rule engine
into one `QLabel` subclass.
Its `check()` returned zero unconditionally, so no game ever ended,
and there was no castling, no en passant and no promotion.
The rules, the interface and the artwork are all new;
the piece set is generated by `packaging/generate-pieces.py`.

## Opening and puzzle data

The 3,865 opening lines in `assets/openings.tsv` come from the [Lichess chess openings database](https://github.com/lichess-org/chess-openings/tree/48a8c0e733facfdc9a3723fe882e51ec28014074) under CC0.
The file combines the five ECO tables and removes move numbers.

The original 30 exercises keep their position keys so that progress survives upgrades.
The other 1,170 puzzles come from the [Lichess open database](https://database.lichess.org/#puzzles) under CC0.
The third column in `assets/tactics.tsv` is the Lichess puzzle ID.
The selection script in `tools/select_puzzles.py` converts the published moves to SAN and groups them by theme and rating.

## Licence

Apache-2.0. See [LICENSE](LICENSE); [NOTICE](NOTICE) records the project's history
and the original authors.

Versions up to and including the 2012 program were GPL-3.0-or-later and remain
available under those terms in this repository's history.
