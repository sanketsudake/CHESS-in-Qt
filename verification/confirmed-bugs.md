# Nine reproducible faults in CINES v1.5.0

The first four have both TLC counterexamples and Qt reproductions.
The remaining five have direct application reproductions.
All nine have Specular status REPRODUCED and novelty NEW within the [reviewed history](analysis-report.md).
The severity ratings below are engineering estimates.
The [current results](summary.md) cover all nine fixes.

Use the [audit revision](https://github.com/sanketsudake/CINES/tree/fd668a6743bcf17b85081a1e475d8e500a6db821/verification) to run the original witness tests.
The commands, source lines and observations below refer to that audit of commit 3b8a0fb.
On the current branch, the same triggers check the repaired behavior.

## 1. A stale history selection deletes a finished result

**High** · `test_bug1_history_reopens_a_finished_game`

1. Start a 1+0 local match and open **Recent games** before moving.
2. Leave the current match selected until White runs out of time.
3. Select **Rematch**, then accept the still-open history dialog.

CINES restores the original ID with 60,000 ms and zero completed games.
The original entry had 0 ms and one recorded result before selection.
[The trace](https://github.com/sanketsudake/CINES/blob/fd668a6743bcf17b85081a1e475d8e500a6db821/verification/samples/history.ndjson) shows the archive itself changed.

MainWindow.cpp lines 227–264 retain a copied record while the dialog runs.
The same-game guard compares against the rematch ID.
GameController.cpp lines 227–237 restore stale data and the autosave at MainWindow.cpp line 72 overwrites the finished record.
Look up the selected UUID again after the dialog returns and reject a missing or changed record.

## 2. Paste Position refunds elapsed time

**Medium** · `test_bug2_paste_refunds_time`

Start 1+0, play e4, wait, copy and paste the current FEN, then resume the earlier game.
[Black's time](https://github.com/sanketsudake/CINES/blob/fd668a6743bcf17b85081a1e475d8e500a6db821/verification/samples/clock.ndjson) increased from 58,899 ms to 60,000 ms.
The [New game control](https://github.com/sanketsudake/CINES/blob/fd668a6743bcf17b85081a1e475d8e500a6db821/verification/samples/control.ndjson) resumed at 58,868 ms.

MainWindow.cpp lines 509–518 replace the game without saving elapsed time.
GameController.cpp lines 83–91 discard the active clock.
Save the previous timed game on successful replacement, as on the New game path at line 275.

## 3. Reviewing a game changes its exported result

**Medium** · `test_bug3_review_changes_the_full_result`

Play e4, let Black flag, select **Review game**, then press Left and Right.
The same one-move line changes from `1. e4 1-0` to `1. e4 *`.
[The original archive entry](https://github.com/sanketsudake/CINES/blob/fd668a6743bcf17b85081a1e475d8e500a6db821/verification/samples/review.ndjson) still has the result.

GameController.cpp lines 247–255 clear the clock and computer options.
Lines 388–421 export the full move list without its prior adjudication.
Copy the result and player names into the review headers before clearing the match options.
Clear the copied result only after an actual edit.

## 4. CINES cannot reopen its own timeout export before move one

**Medium** · `test_bug4_finished_export_cannot_reopen`

Let White flag without moving, save the PGN and open it.
The PGN ends in `0-1`.
The reader returns `No moves found.`
[The trace](https://github.com/sanketsudake/CINES/blob/fd668a6743bcf17b85081a1e475d8e500a6db821/verification/samples/import.ndjson) includes the writer's result and reader's error.

GameController.cpp lines 391–392 can adjudicate an empty line.
Study.cpp lines 105–106 reject every empty history.
Allow an explicit finished result without moves while still rejecting empty input.

## 5. A lone king wins on time

**High** · `test_bug5_bare_king_wins`

The [probe](harness/src/probes.cpp) plays 34 legal plies from the starting position and lets White flag.
The final position is `8/2k5/8/4R3/8/8/1PPP1K2/1NB3N1 w - - 0 18`.
Black has only a king.
The exported result is `0-1`.
[Article 6.9 of the FIDE Laws](https://handbook.fide.com/chapter/E012023) requires a draw when the opponent cannot mate by any legal sequence.

GameController.cpp lines 315–317 select TimeForfeit.
In src/core/src/Rules.cpp lines 231–238, the outcome depends only on whose flag fell.
Use one position-aware timeout decision for the controller, PGN and archive.
Check whether the opponent can ever mate, including the bare-king case.

## 6. The game continues after a dead bishop promotion

**Medium** · `test_bug6_dead_position_continues`

Paste `4k3/P7/8/8/8/8/8/3BK3 w - - 0 1` and play a8=B.
The two white bishops occupy squares of the same colour.
Black has only a king.
The controller reports `gameOver=0` even though no mate is possible.
[Article 5.2.2 of the FIDE Laws](https://handbook.fide.com/chapter/E012023) calls for a draw.

In src/core/src/Rules.cpp lines 131–147 the two-bishop check requires one bishop per side.
Check all remaining bishops together when there are no other non-king pieces.

## 7. Flipping during a press can play an unintended move

**High** · `test_bug7_flip_commits_an_unintended_move`

Paste `4k3/8/8/8/3Q4/8/8/4K3 w - - 0 1`.
Press and hold the queen on d4, press F, move five pixels within the original screen square and release.
CINES plays `Qe5+`.
Moving five pixels before the flip cancels the drag and leaves the game at ply zero.

BoardView.cpp lines 105–139 remember a press before the piece is lifted.
BoardScene.cpp lines 199–209 cancel only an already lifted piece.
Clear the pending press and the lifted drag whenever the board orientation changes.

## 8. A quiet promotion appears as an opponent capture

**Low** · `test_bug8_promotion_appears_as_capture`

Paste `4k3/P7/8/8/8/8/8/4K3 w - - 0 1` and play a8=Q+.
Black has made no move.
The displayed tray icon matches a real pawn capture after e4 d5 Nf3 dxe4.
The test compares rendered pixels against both the empty tray and that capture.

CapturedTray.cpp lines 79–99 treat a decrease in the pawn count as a capture.
Derive captured icons from the played moves through the current ply, accounting for en passant.
Keep material balance separate.

## 9. Resume can silently replace a manually selected Stockfish

**Medium** · `test_bug9_custom_engine_silently_replaced`

Select a trusted Stockfish executable outside the normal search path and play as Black.
After the engine moves, start a new game and reopen the saved match.
With Stockfish 19 available only at the chosen location, the probe observed `sameEngine=0 builtIn=1 warnings=0`.
The original ID and locally configured path were unchanged.

GameArchive.cpp lines 35 and 124–125 store a flag and use auto-discovery during decode.
NewGameDialog.cpp lines 56–60 and 114–116 already support a separately trusted setting.
Validate that setting before falling back to auto-discovery and tell the player about any substitution.
Keep executable paths out of game files.

## Product question outside the count

Pasting a terminal kings-only FEN produced `ply=0 localGames=1`.
Run `build/specular/app/src/app/cines_trace stats` from the repository root after building the harness.
The product does not define whether a pasted final position is a completed local game.
The [investigation](investigation.md) records the relevant paths.
