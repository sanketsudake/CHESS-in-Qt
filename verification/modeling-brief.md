# CINES session model

## 1. System

The target is the CINES repair following the [v1.5.0 audit](confirmed-bugs.md).
Use Specular category A for the Qt event loop and durable archive.
The controller receives ordered signals on one GUI thread.
Modal dialogs run nested event loops, so timeouts can occur between reading and accepting a selection.
The worker thread never edits the position directly.
This study excludes search internals.

## 2. Scenarios

- **History** — Read a live entry, let the game end, start a rematch, then accept the earlier selection.
  Check whether the archive preserves the finished result across the UUID change.
  Also select the current game before a timeout.
- **Clock** — Spend time, paste the current position and resume.
  Compare the save path taken by New game.
  Also paste at the deadline before the timer callback and check that the expired game counts once.
- **Review** — Let Black flag after e4, navigate back, then forward.
  Export the full line without editing it.
  Compare stepping forward with playing the same e4 again by hand.
  In a second run, replace e4 with d4 and check that the timeout no longer applies.
- **Import** — Let White flag before moving and reopen the export.

## 3. Model boundaries

Track one original game ID, one outstanding history picker and one replacement game.
Use a 1+0 local game with zero or one move.
Track elapsed time by the active player's clock relative to its initial allocation.
A new turn has a fresh clock in this prefix.
The archive variable refers to the original game even while a different game is active.
Allow the clock to expire inside the history picker.
Do not assume the picker refreshes.
Allow one flag fall per hunt and no flag falls in the baseline.
Assume valid input, successful disk writes, a working timer and no other writer.
Exclude further edits, search, later board positions, process crashes and scheduling fairness.
Check safety at completed callback boundaries.

## 4. Extensions

Observe the state of the original archive entry independently from the current game.
Track whether the original has ever ended and whether the player already spent time on this turn.
These are observer facts, independent of the current result and the running clock.

## 5. Properties

Check types, history cursor bounds, matching live and archived plies and time control during review.
Require final results to survive selection, elapsed time to survive switching,
PGN results to survive navigation and finished exports to reopen.
Test these separately so the first failure cannot hide another.
Check the active rematch, saved time before resuming and cleared result after an edit in both Update configurations.

## 6. Defect ledger

The four scenarios above need model checking and real event traces.
Check promotion display, dead material, timeouts against a lone king, pasted results and custom engine selection directly with C++ probes.
Record exclusions and controls in [the investigation](investigation.md).

## 7. Sources

Use the [action map](spec/instrumentation-spec.md) and [review history](analysis-report.md).
