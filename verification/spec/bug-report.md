# Model-checking results

## Follow-up on PR 20

TLC matched all 39 events in nine sessions at both clock speeds.
The original four searches and both update configurations completed without a violation.
The baseline and the search without timeout each found 20 distinct states.
Each search with one timeout found 37 distinct states at depth 9.
All queues drained.
The two new traces check [expiry during paste](../samples/deadline.ndjson) and [manual replay](../samples/replay.ndjson).
The stored samples combine the original seven sessions with these two new one-minute sessions.

## Repaired application at 9003676

The seven real traces matched all 32 recorded states.
Both short clocks and 1+0 reproduced the same state transitions.
TLC found no violation in the four original searches, the full update check or the grouped update check.

| Configuration | Distinct states | Depth | States left |
|---|---:|---:|---:|
| MC, MC_hunt_clock | 20 each | 7 | 0 |
| MC_hunt_history, MC_hunt_review, MC_hunt_import | 35 each | 9 | 0 |
| UpdateFull, Update | 35 each | 9 | 0 |

The [coverage map](brief-coverage.md) names the checks.
The clock search excludes timeouts to isolate the debit before a switch.
The full update permits one timeout.
Each search exhausted its bounded graph.

## Original v1.5.0 findings

The five traces matched all 24 observed states.
TLC completed breadth-first search in all configurations with zero states left on the queue.
Each hunt checks the structural invariants and one additional property.
The reported counts cover distinct states per run and overlap across configurations.

| Configuration | States | Depth | First counterexample after Start |
|---|---:|---:|---|
| MC | 28 | 7 | None |
| MC_hunt_history | 78 | 12 | Open → Timeout → Rematch → Accept |
| MC_hunt_clock | 28 | 7 | Spend → Paste → Open → Accept |
| MC_hunt_review | 78 | 12 | Play → Timeout → Review |
| MC_hunt_import | 78 | 12 | Timeout |

- **FinalIsDurable** fails when a stale selection replaces a finished entry with a live one.
- **NoTimeRefund** fails when the clock returns to fresh after the player spent time.
  The recorded session adds e4 before the shortest model example.
- **ReviewKeepsResult** fails because the complete PGN loses its result after stepping back.
- **FinishedReopens** fails when the first clock expires before any moves.

Each violation maps to an observed consumer outcome in [the confirmation report](../confirmed-bugs.md).
These are Specular Case C results.
TLC used continued checking to exhaust the remaining states after each counterexample.
The runner inspects invariant diagnostics even when TLC prints a success footer.
Simulation was unnecessary because all searches finished.
Deadlock checks were disabled for the deliberately finite prefixes.
The study makes no liveness claim.

## Controls

An intentionally inconsistent archive assignment in a temporary copy failed replay with `Temporal property TraceMatched was violated.`
The original input was unchanged.

Four separate model-only experiments removed the corresponding violation.
Rejecting a stale choice after a flag left 42 states.
Saving the clock on paste left 20.
Keeping the reviewed result and accepting a finished empty line each left 78.
These checks isolate causes within the model.
They do not validate a production repair.
