# CINES session regression results

All nine [v1.5.0 cases](confirmed-bugs.md) and the six follow-up cases passed.
The application fixes end at fa7fde4.
The [test commands](README.md) use the application library, a temporary archive and Qt offscreen.

| Audit | Observed after repair |
|---|---|
| 1. [History](samples/history.ndjson) | The rematch stays active and the previous result stays saved with zero time left. |
| 2. [Clock](samples/clock.ndjson) | Resuming after a paste preserves the elapsed time, as does [New game](samples/control.ndjson). |
| 3. [Review](samples/review.ndjson) | The line keeps 1-0 during navigation. An [edit](samples/edit.ndjson) clears that result. |
| 4. [Import](samples/import.ndjson) | The reader reopens a 0-1 export before White moves. |
| 5. Timeout | After 34 plies the bare king draws when White flags. |
| 6. Dead position | Promoting to a second bishop on the same square colour ends play. |
| 7. Board flip | Releasing the button plays no move, before or after the drag threshold. |
| 8. Capture tray | A quiet promotion leaves the tray empty. A real capture adds a pawn. |
| 9. Stockfish | The resumed opponent uses the manually selected executable without a warning. |
| 10. Forced capture | A game ends in a draw when the only reply leaves two bare kings. |
| 11. Old files | The reader retains legal moves recorded after the newly detected promotion draw. |
| 12. [Identical move](samples/replay.ndjson) | Replaying the same move by hand keeps the full line and result. |
| 13. [Expiry during paste](samples/deadline.ndjson) | The expired game appears in Statistics immediately, before the timer callback. |
| 14. Engine reset | A status message announces system Stockfish if the preference is missing. |
| 15. Failed save | New game and Paste retain the active game until the save succeeds. |

Selecting the [current game](samples/same.ndjson) leaves it active.
A pasted terminal position adds no game to Statistics.
A timed game that ends before move one still counts.

## Follow-up checks

- In `8/8/8/8/8/1K6/8/kR6 b - - 13 52` the only legal move is Kxb1.
  The 103-ply reproduction ended before the clock could award a win.
  The rules tests also cover a forced capture with a rook remaining and a position with another legal reply.
- The archive and PGN from v1.5.0 both opened with the line `1. a8=B Ke7` intact.
  The controller stops new moves at the draw and allows navigation through the recorded continuation.
  The reader still rejects illegal moves.
- A blocked archive path stopped the replacement and left e4 available to copy.
  Cancelling the close prompt kept the game open.
  Once the archive was writable, the next attempt saved e4 before starting a new match.
- Both engine tests use a trusted executable in a temporary profile.
  The reset test links it into a directory on the test process’s search path.

## Verification

- 286 C++ tests and 16 application regression tests passed locally on macOS arm64 with Qt 6.12.0 and Stockfish 19.
- The Specular skills at cd680ab guided the update.
  TLC 1.8.0 on Java 21 matched 39 events in nine sessions for both short and one-minute clocks.
- [All bounded searches](spec/bug-report.md) completed with no counterexample.
  The largest had 37 distinct states and depth 9.

## Limits

The [model](modeling-brief.md) covers the start of a local timed game with one history picker and one replacement at a time.
The other cases have direct rule and application tests.
The rules check material and immediate forced captures.
They do not solve every dead position, such as permanently blocked pawn structures.
The tests do not cover every chess position, worker schedule, platform or storage failure.
