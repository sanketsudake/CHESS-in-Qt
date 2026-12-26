# CINES 2.0 multiplayer modeling brief

## System and evidence

This is a Specular Category A system.
Two Qt clients exchange ordered messages with one room authority.
A LAN host runs the same authority locally.
The hard boundaries are the seat assignment, the durable decision, and delivery to a client that may have changed connections.
The [wire contract](protocol.md) defines the proposed behavior.

The supplied handoff contains a room model, configuration, Python runner, run log and design notes.
It contains no network transport, server, implementation trace, or reproduction harness.
The starting point is CINES v1.9.0 at `b1964d2`.
The [existing local verification](../README.md) and fixes in `0df500e` motivate separate checks for clocks, results, replay and local saves.
Local traces do not demonstrate multiplayer behavior.

## Scenarios and properties

| Boundary | Risk or question | Check |
| --- | --- | --- |
| Invitation | Two people hold the same invite, or a claim is queued as the invite expires | At most one guest, valid proof, no redemption after expiry even before cleanup |
| Consent | A host confirms an empty room or an old connection sends a delayed confirmation | Require an assigned guest, matching assignment and current connection, clear waiting approval when detached |
| Commands | Wrong room, wrong turn, illegal promotion, stale command or unsolicited draw acceptance | Only legal, current commands advance the authorized line |
| Clock | A timer callback arrives after a command or a storage operation stalls | Check the deadline inside the decision and resolve a due clock under explicit fairness |
| Reconnect | Two sockets race to resume or old work drains after a replacement | Consume one credential generation and check the socket again when committing |
| Persistence | Crash between validation, the durable write and the reply, followed by a retry | Preserve accepted history, result and increment count, never publish an uncommitted decision |
| Client | Older, divergent or previous game state arrives after a reconnect or rematch | Enforce connection and game identity, immutable prefixes, monotone revisions and final results |
| Local controls | Untimed play, disconnect, a delayed engine response or a promotion dialog bypasses a UI restriction | Require network mode checks on intent and apply paths, then test real Qt callbacks |

## Model and fault assumptions

The three checks separate room decisions, a storage transaction and receiver behavior.
Each check has its own bounded state and a separate set of faults.
Their conjunction does not prove refinement or end-to-end behavior.
The model trusts a single authoritative writer, a monotonic deadline comparison, a working durable transaction, and an authenticated channel for the chosen endpoint.
An untrusted LAN host can lie about time or present different legal games to the two players.
Client validation only detects local inconsistencies.
No delivery, reconnect, or crash recovery time bound is assumed.
The only liveness claim assumes weak fairness for handling a flag that stays due.

## Findings and exclusions

The original draft permits `Confirm("host",0)` while `guest = "none"`.
An added `GuestKnown` invariant fails on this first action.
Require both an assigned guest and a confirmation tied to the exact assignment.
Keep that removal as a negative control.
The original checks do not distinguish invitation expiry from cleanup, a durable write from its reply, or competing snapshot histories.
These are design gaps.
The implementation now has separate tests for each boundary.
See the [evidence and limits](summary.md) before applying the model results to a binary.

The [instrumentation plan](spec/instrumentation-spec.md) maps the initial local code, current network observations and missing coverage.
The release checks in the contract cover actual TLS, parsing, resource use, secret storage, legal chess positions and timing.
Do not use synthetic model transitions as evidence for those checks.
