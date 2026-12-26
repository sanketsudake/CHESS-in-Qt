# Multiplayer design verification

**The bounded checks and two implementation replays passed.**
The opt-in client and room server are ready for controlled testing.
The [release plan](release-plan.md) keeps public distribution on hold.
The [protocol](protocol.md) describes the target behavior.

## Reproduce

Use Java 21, Python 3.10 or newer and the [verified TLC 1.8.0 jar](../README.md#replay-with-java-and-python).
Run these commands at the repository root.

```sh
python3 -B verification/multiplayer/test_wire.py -v
python3 -B verification/multiplayer/replay.py --control
python3 -B verification/multiplayer/replay.py verification/multiplayer/examples/seats.ndjson --control
python3 -B verification/multiplayer/replay.py verification/multiplayer/examples/loopback.ndjson --control
python3 -B verification/multiplayer/check.py --controls
python3 verification/check.py --samples
```

The multiplayer tools check the jar digest and use `build/specular/tla2tools.jar` by default.
Set `TLA2TOOLS` to override the path.
Use `--suite Protocol`, `--suite Persistence` or `--suite Replica` with the multiplayer checker for a single model.
TLC runs with one worker and a 512 MiB heap in an isolated directory.
Local logs go in `verification/multiplayer/spec/output`.
See the [integration plan](spec/instrumentation-spec.md) for the event mapping.
Pass a sanitized projection to `replay.py path/to/room.ndjson`.
Add `--host-black` when the creator plays Black.

## Evidence

The handoff used CINES v1.9.0 at `b1964d2` and the [Specular workflow](https://github.com/specular-org/Specular/blob/7c134b37f2a716984f064a7119d8e42db4c26181/skills/workflow-overview.md).
The original runner reproduced 654 baseline states, 8,124 fault states and 14 expected violations.
Those properties did not require the host to know which guest was joining.

Adding `guest = "none" => ready = {}` to the untouched logic produced `Invariant GuestKnown is violated`.
The first action was `Confirm("host",0)` in an empty lobby.
The original rules would retain that approval through `Claim("A",TRUE)`, allowing the guest to confirm and start.
The new guard requires an assigned guest and matching assignment.
The authority also checks the connection and removes waiting approval on detachment or replacement.

### Revised model checks

| Model | Baseline distinct states | Faults enabled | Expected violations caught |
| --- | ---: | ---: | ---: |
| [Protocol](spec/Protocol.tla) | 653 | 25,828 with creator White and 25,828 with creator Black | 24 |
| [Persistence](spec/Persistence.tla) | 61 | 1,377 | 9 |
| [Replica](spec/Replica.tla) | 42 | 218 | 9 |

All seven unmodified configurations exhausted the search queue with no reported violations.
The negative controls change one decision in a temporary copy.
They must trigger the designated invariant or action property.
A tool failure or a different violation fails the check.
All 42 controls detected their intended changes.
They only test sensitivity to those changes.

- The room model checks one creator, two potential claimants, one invitation, up to three nonterminal moves and one terminal decision.
  It permits one disconnect before a single replacement per seat.
  Checks include late redemption, readiness, socket and turn authorization, revision order, legal move classification, offers, flag precedence, immutable results and stale delivery.
  `ExpirySettles` assumes weak fairness for a continuously enabled flag action.
  It does not establish when the clock becomes due.
- The persistence model separates receipt, write and publication for up to two operations with two abstract keys, two credential rotations and one outage.
  It checks the commit-time socket and revision, duplicate effects, credited move count, reply order and survival of committed decisions.
  It assumes an atomic store and models a terminating recovery policy.
  It does not exercise a database, clock arithmetic or a failover system.
- The receiver model has two game IDs, two seats, two connection generations per game, two possible first moves and versions 0 through 2.
  It checks the active source, game identity, validation result, prefix continuity, forward progress of accepted snapshots, bilateral votes and a clean successor game.
  It abstracts an authenticated vote and the board legality check.
  It cannot detect a dishonest authority showing two different legal lines to isolated clients.

### Message and replay checks

Six [wire tests](test_wire.py) cover both directions, required fields, malformed data, type and range checks, move syntax, result consistency and a 4,096-ply size example.
The Python profile does not exercise C++ or the network.

The [synthetic trace](examples/synthetic.ndjson) consumed 13 events in 14 TLC states.
It includes a competing claimant, a stale socket, acceptance of a draw and an older delivery.
Changing the last observed state triggered `ValidatePostState`.
In separate checks, accepting the stale command or selecting the wrong starting colour failed `TraceMatched`.
An unknown field and a repeated key failed before TLC ran.
The nine existing local samples and 16 session regressions also passed independently.

### Native tests and replay

- [Seat decisions](examples/seats.ndjson) covered eight events in nine TLC states.
  The test read the persisted room and connection bindings after each decision.
  It exercised early confirmation, competing claims, rotation, stale confirmation and a delayed close.
- [TLS loopback](examples/loopback.ndjson) covered seven events in eight TLC states.
  Two real clients agreed on the same snapshot at each step.
  The sequence included a claim, two confirmations, start, a move with an offer, draw acceptance and final delivery.
  The test expands one atomic start into two model actions.
  Both replays consumed every record and rejected a changed final observation.
- [Room tests](../../tests/net/room_test.cpp) exercise legal moves, turn checks, expiry, deadline precedence, replay, increment accounting and storage.
  They check that a failed receipt insertion rolls back the snapshot and that recovery fails when a receipt is missing.
- [Transport tests](../../tests/net/transport_test.cpp) cover concurrent confirmations, a race for the guest seat, pin mismatch, reconnect, host shutdown, PGN and colour swap.
  During testing we found that an unrelated broadcast could clear a pending command.
  The client now waits for the matching receipt and state, or a new binding and snapshot.
  The separate server process test stops it after both players receive a committed move.
  After restart both clients recover the same history and an aborted game.
  That test uses a temporary loopback identity.
- [Controller tests](../../tests/ui/game_controller_test.cpp) check that the board sends one intent, blocks local edits in untimed play and ignores a promotion response after an update.

### Local verification run

The macOS development run passed 329 tests with multiplayer and 310 with the default configuration.
Both passed the 16 existing session regressions.
A late change to raw TLS socket tracking caused three segmentation faults during teardown.
The server now uses guarded Qt pointers that become null when the transport is destroyed.
Each of the five transport tests then passed five consecutive runs.
All 17 multiplayer tests passed in a separate headless debug build with AddressSanitizer and UndefinedBehaviorSanitizer enabled.
The [release plan](release-plan.md) records the deployment target warning from those local dependencies.

## Boundaries

The checks use separate projections.
They do not prove that the combined design, Qt callbacks, TLS, access controls, deployment, storage or timekeeping are safe.
The [modeling brief](modeling-brief.md) lists the assumptions and decisions to recheck.
Next, capture two-device LAN and private hosted sessions and test reconnect across operating systems.
The [trace mapping](spec/instrumentation-spec.md) distinguishes observed events from abstract steps.
