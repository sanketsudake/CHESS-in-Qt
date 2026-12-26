# Integration and instrumentation plan

The reference checkout is CINES v1.9.0 at `b1964d2`.
The source locations below are existing local behavior.
That original checkout predates the network components below.

## Existing boundaries

| Local entry point | Required network behavior |
| --- | --- |
| `src/app/BoardView.cpp:202,276,356`, `GameController.cpp:159–214`, `MainWindow.cpp:580–590` | Convert click, drag, keyboard and promotion choices to one intent before local mutation. Invalidate any pending promotion or draw prompt when the room, game, generation or revision changes. |
| `src/core/src/Move.cpp:20–53`, `Game.cpp:51–79,98–105,157–174` | Check the canonical UCI form, active phase and current tip before playing on a candidate copy. Preserve full repetition history. A local move at a rewound ply can truncate later moves. |
| `src/core/src/Rules.cpp:162–171,256–275`, `src/app/MatchClock.cpp:14–47`, `GameController.cpp:216–232,268–295,369–400` | Reuse the rules for timeout and outcome. Replace the desktop timer, automatic engine move, local increment and game-over callbacks with authority decisions. |
| `src/app/GameController.hpp:54–55,80`, `MainWindow.cpp:313–395,532–556,599–612`, `ReviewPanel.cpp:42–69`, `Engine.cpp:238–270` | The current live clock guard is insufficient for untimed sessions. Disable all editing and assistance entry points in network mode. Cancel in-flight analysis and ignore stale replies. |
| `src/app/MainWindow.cpp:73–74,225–233,559–577`, `GameArchive.cpp:91–125,145–203` | Local autosave runs after the view changes and keeps a bounded archive. Use a separate durable writer before publishing a network decision. Restore an offline review copy only after a verified final state. |
| `src/app/GameController.cpp:470–507`, `src/core/src/Pgn.cpp:54–74` | Generate safe PGN locally from accepted moves and the authority result. Do not pass network metadata into PGN tag values. |

## Implemented observations

| Boundary | Implementation | Observation |
| --- | --- | --- |
| Admission, authorization and fencing | `src/net/Room.cpp` and `Storage.cpp` | `Authority.RecordCompetingClaimsAndDelayedClose` inspects the durable record and current socket bindings after each direct room call. |
| TLS and client delivery | `src/net/Pairing.cpp`, `Server.cpp`, `Client.cpp` and `Wire.cpp` | `Loopback.RecordAgreedGame` waits for the same committed snapshot on both clients and a cleared pending command before the next request. |
| Input and export | `src/app/NetworkDialog.cpp`, `GameController.cpp` and `src/net/Client.cpp` | Only verified state reaches the board. PGN uses the verified game and the final result. |

For the loopback case, the test checks consecutive room serials and the active seat on a single connection per player.
The second approval and start share one transaction.
The first subevent projects both approvals from that transaction before the phase changes.
Only the final snapshot is observed as a model delivery.
This is a client-side projection of a coordinated run.
It cannot observe server decisions that produce no client response.

Record again from a [development build](../release-plan.md) with Java and the verified TLC jar available.

```sh
export CINES_ROOM_TRACE="$PWD/build/net/loopback.ndjson"
export CINES_SEAT_TRACE="$PWD/build/net/seats.ndjson"
build/net/tests/network_test --gtest_filter='Loopback.RecordAgreedGame:Authority.RecordCompetingClaimsAndDelayedClose'
python3 -B verification/multiplayer/replay.py "$CINES_ROOM_TRACE" --control
python3 -B verification/multiplayer/replay.py "$CINES_SEAT_TRACE" --control
```

Only the test executable reads these variables.
Check the allowlist and replay results before updating either example.

## Trace boundary

For one instrumented test room use a single ordered NDJSON writer at the authority.
Start immediately after room creation and before the first seat action.
Record the writer's order of decisions, including rejections, and capture post-state under the same serialization boundary.
Use a test coordinator to order receiving callbacks with authority actions.
Record a separate stream per run.
Do not infer causality by sorting machine timestamps.

Test-only capture must convert identifiers to run-local roles in memory before writing.
Never collect request bodies, credentials, names, endpoint addresses, raw authentication failures, certificate identities, original IDs or raw clocks.
Use a private, disposable directory and disable instrumentation in shipped binaries.
Discard incomplete recordings or any run with dropped events.
The [synthetic fixture](../examples/synthetic.ndjson) describes the projection and is not evidence of implementation behavior.

Each event has `name`, `applied`, `post` and the extra fields below.
The boolean `applied` describes whether the modeled action took effect.
A rejected decision must have no effect and its action must be disabled.
Exclude framing and capacity rejections before authority dispatch.
Do not map such rejections to illegal chess moves.
Use `host` for the creator and `A` or `B` for the two possible guest claimants.
Connection generations start at zero.

| Observation | Event and extra fields |
| --- | --- |
| Atomic seat claim or rejected claim | `Claim(actor, valid)` with a boolean proof outcome |
| Expiry reaches the cutoff and later cleanup | `Elapse` followed by `ExpireInvite` |
| Approval on the assigned seat | `Confirm(actor, generation, matches)` with assignment comparison |
| Both approvals start play | `Start` |
| Binding drops or changes | `Detach(actor, generation)`, `Resume(actor, valid)` |
| Durable player decision or rejected intent | `Commit(actor, generation, room, base, op)`. Use 1 for this room and 2 for a foreign room. Operations are `move`, `offer`, `finish` for a terminal board, `resign`, `accept` or `illegal`. |
| Clock becomes due, flag commits, or interrupted game ends | `Deadline`, `Flag` or `Abort` |
| One client accepts or ignores a committed prefix | `Deliver(version)` after dispatch to the UI |

Derive proof, assignment and legality facts from controlled test inputs and independent checks.
Do not infer them from the observed success flag.
Emit ordered subevents for a combined confirmation and start, or a deadline comparison followed by a flag.
Project the committed action list in `post.line` using the operation vocabulary above.
Use the model's `ticket`, `guest`, `phase`, `due` and receiving cursor `seen`.
Capture `hostGen`, `guestGen`, `hostOnline`, `guestOnline`, `hostReady` and `guestReady`.
Use zero and false for the absent guest.
Readiness records the start approvals after the live transition.
It is separate from the cleared waiting controls on the wire.

[Trace.tla](Trace.tla) runs the same room actions as [Protocol.tla](Protocol.tla).
The invariant compares every projected field after each event.
The temporal property requires consumption of the entire file.
[replay.py](../replay.py) checks the allowlist and bounds before passing normalized events to TLC.
Use up to 256 lines of 1,024 bytes each within the room bounds.
Never count a rejection caused by a model bound as evidence for a real guard.
Extend the model for a longer run.

## Remaining evidence for release

1. Add test-only recorders and stable mappings at the actual network and store sites.
   Record preflight, durable append, acknowledgement, crash, recovery, active writer generation, increment count and retry decisions separately.
2. Add storage and receiver trace adapters for `Persistence` and `Replica`.
   Include client connection replacement, prefix identity, room serial, consent and rematch transitions.
   The existing replay covers only the room projection.
3. Capture real LAN and hosted traces for both colours.
   Include claim races, stale confirmations, deadline races, pending promotion, discarded callbacks, restart and duplicate decisions.
   Compare the same scenarios against the release builds with tracing disabled.
4. Replay the recorded traces before interpreting model violations as implementation findings.
   Report per-action coverage and reproduce observed discrepancies with executable Qt and server tests.
   Keep synthetic examples separate from captured traces.
