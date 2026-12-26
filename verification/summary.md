# CINES session regression results

All nine [v1.5.0 faults](confirmed-bugs.md) passed their regression tests at 9003676.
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

Selecting the [current game](samples/same.ndjson) leaves it active.
A pasted terminal position adds no game to Statistics.
A timed game that ends before move one still counts.

## Verification

- 280 C++ tests and 12 application regression tests passed locally on macOS arm64 with Qt 6.12.0 and Stockfish 19.
- The Specular skills at cd680ab guided the update.
  TLC 1.8.0 on Java 21 matched 32 events in seven sessions for both short and one-minute clocks.
- [All bounded searches](spec/bug-report.md) completed with no counterexample.
  The largest had 35 distinct states and depth 9.

## Limits

The [model](modeling-brief.md) covers the start of a local timed game with one history picker and one replacement at a time.
The five other defects have direct application tests.
The material checks cannot detect every dead position with permanently blocked pawns.
The tests do not cover every chess position, worker schedule, platform or storage failure.
