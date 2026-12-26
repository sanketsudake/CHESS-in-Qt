# CINES 2.0 private multiplayer

**Target behavior for the experimental build.**
Start with a private LAN game between two people.
Use the same rules, messages and reconnect behavior for a private internet room.
The [release plan](release-plan.md) identifies the implemented subset and the open checks.
See the [verification results](summary.md) for what was checked.

## 1. Players and trust

**Host a LAN game** starts one authority on the selected private network interface.
The host selects a colour and clock, then shares a single-use invitation with one person.
**Join by address** accepts an address and pairing data.
Optional discovery only fills in an address after the player selects a result.
Show the authenticated endpoint, opponent assignment, colour and time control before either player confirms.

**Play online** connects both desktops outbound to a headless service.
The room creator has no server privileges.
Support a default service and an explicitly configured self-hosted endpoint.
Require no account, public lobby, ranking, chat, spectator connection, router configuration or peer IP exchange through the service.
The service sees connection addresses and game data.
An operator can read the game.

Offline games keep their present behavior.
Opening CINES or playing locally starts no listener, discovery traffic, account lookup, telemetry or online connection.
Leaving LAN hosting closes its sockets and stops announcements.
Warn that stopping the authority during play ends the game without a winner.

| Actor or failure | Control | Remaining exposure |
| --- | --- | --- |
| Nearby device advertises a fake room | Pair over a trusted channel and verify the endpoint before sending any secret | A player who trusts the wrong pairing data can still connect to the wrong host |
| Someone forwards an invite | One atomic redemption, short lifetime, separate approval of the assigned guest | A thief can occupy the seat and force a new room |
| Player runs a modified client | Determine the actor from the socket, validate and serialize every decision at the authority | External engine use cannot be ruled out |
| LAN host or service operator cheats | Each client verifies its own legal history, result consistency and clock bounds | A dishonest authority can withhold moves, misreport elapsed time, or show different legal lines to different players |
| Connection fails or a process restarts | Rotate credentials, fence old work, recover committed state and stop a game whose time is uncertain | Availability and progress during a partition are outside the guarantee |
| Untrusted sender or slow consumer | Limit bytes, grammar, rate, queues, CPU and lifetime in both directions | Local limits do not stop upstream link saturation |

The models trust one authority with exclusive write access.
On LAN the host controls that process.
Treat both the processes and their input as untrusted at the remote desktop, even after successful pairing.
TLS authenticates an endpoint.
It cannot establish fair play.

## 2. Transport and framing

Use Qt WebSockets over TLS 1.3 with the exact path `/cines/v1` and subprotocol `cines.v1`.
Require agreement on both before authentication.
Disable early data because [TLS 1.3 allows replay of 0-RTT data](https://www.rfc-editor.org/rfc/rfc8446.html#section-8).
Reject redirects, plaintext, credentials in URLs, queries, cookies, HTTP authentication, compression, unsupported extensions and fallback versions.
This endpoint is for native clients.
Reject browser Origin requests and require a valid capability even when Origin is absent.
Never treat a header, a source IP or a discovery label as seat authentication.

- For online rooms, verify the configured service name, certificate lifetime and chain with the platform trust store.
  An administrator may provision a private trust anchor for one endpoint.
  Check DNS and IP subject alternative names according to [RFC 9525](https://www.rfc-editor.org/rfc/rfc9525.html#section-6).
  The development client requires the exact DNS name in the certificate and does not accept wildcard names.
  An imported invitation must match an endpoint the user has selected.
  Never let a link silently redirect a credential or initiate contact with a local service.
- For LAN, show a pairing card on the host and transfer it in person or through an authenticated private channel.
  Include the protocol version, exact address and port, room ID, invitation secret, the room's temporary public trust anchor and the SHA-256 digest of the expected leaf certificate in DER form.
  No private key leaves the host.
  Use a connection-specific trust store and verify the chain, address SAN, validity and pin before sending the first application message.
  A changed address or certificate requires fresh pairing.
  Manual address entry requires the same trusted pairing data.
  Never add this anchor to the system store or suppress a TLS error.
- Discovery is opt-in and LAN-only.
  Advertise only protocol version, port and a temporary display label.
  Ignore URL paths, trust data and credentials from discovery.
  Limit records to 512 bytes, 32 cached entries for 30 seconds and the selected link.
  Display labels as plain text.
  Never follow arbitrary DNS targets, files or links.
  Do not enable automatic port forwarding.

One complete WebSocket text message carries one JSON object.
Apply the size limit to the frame and the entire reassembled message before buffering or parsing.
A client may send 1,024 bytes and a server may send 65,536 bytes per message.
Reject binary messages, invalid UTF-8, a byte order mark, escapes, duplicate keys, nested objects, nested arrays, extra keys and trailing data.
The v1 vocabulary uses only printable ASCII, space as optional whitespace, and no user text.
Use unsigned decimal integers from 0 through 2^53 − 1, with no leading zeroes, fraction or exponent.
Booleans are separate from integers.
Check duplicates before conversion to a map, as [JSON parsers differ on repeated names](https://www.rfc-editor.org/rfc/rfc8259.html#section-4).
Close malformed or oversized input with a fixed WebSocket close code and no echoed content.

Configure the [Qt frame and message limits](https://doc.qt.io/qt-6/qwebsocket.html#setMaxAllowedIncomingMessageSize) for both peers.
Enforce limits at the accepting endpoint before the first data frame can be queued.
Test this for the first frame arriving with the upgrade.
If the Qt backend cannot enforce this boundary, place a bounded transport adapter in front of it or block release on that platform.

## 3. First connection and consent

Every message has integer `v` equal to 1 and a case-sensitive `type`.
Every client message also has an `id`.
All fields in the tables are required and additional fields are forbidden.
IDs for requests, rooms, games and assignments are independent random 128-bit values encoded as 32 lowercase hexadecimal digits.
Secrets use 256 bits and 64 lowercase hexadecimal digits.
Generate them locally with an operating system cryptographic random source.
Follow the [OWASP session guidance](https://cheatsheetseries.owasp.org/cheatsheets/Session_Management_Cheat_Sheet.html) for unpredictable identifiers.
A public ID does not authorize a request.

| Client type | Other fields | Decision |
| --- | --- | --- |
| `create` | `invite nextSecret white initialMs incrementMs` | Allocate a room and game, bind the creator and store independent invite and seat verifiers |
| `claim` | `room invite nextSecret` | Redeem the invite once and bind the guest |
| `resume` | `room secret nextSecret` | Exchange the current seat capability for a fresh one on a new connection |
| `ready` | `room game assignment` | Confirm the presented seats and immutable settings for this connection |
| `cancel` | `room game` | Either seated player may close a waiting game |
| `move` | `room game base uci offer` | Play a legal move and optionally offer a draw |
| `accept` | `room game base` | Accept the opponent's outstanding offer |
| `resign` | `room game base` | Concede on the sender's turn |
| `sync` | `room game` | Request a complete snapshot of the bound game |
| `rematch` | `room game base` | Vote for another game after a completed result |

The first message must be `create`, `claim` or `resume`.
Process one such attempt per socket.
Reject all other commands until the server has bound the socket and sent its state.
The LAN creator connects to the same TLS listener and uses the same checks as the other player.
The creator chooses `white` as `creator` or `guest`.
The opposite seat is Black.
The game starts from the standard chess position.

The creator shares the selected endpoint, version, room ID and invite secret only after binding succeeds.
Use an in-app paste or scan flow with a strict length limit of 8 KiB including the LAN certificate material.
Keep invitations out of browser URLs, command lines and automatic clipboard writes.
Explain that clipboard history and synchronization can retain an invitation when the player copies it.
Do not share a seat secret with the other player.

Expire an unused invite after ten minutes on the authority clock.
At redemption, check the room, proof, deadline, empty seat and open status inside one transaction.
At the deadline the invite is invalid even if cleanup has not run.
Store the guest verifier, consume the invite and issue a fresh assignment ID atomically.
Out of two valid claimants only one can bind.
Close a waiting game after ten minutes without both approvals, cancellation, or an authority restart.
Never reopen its invite.
A lost create reply leaves an unshared, expiring room.
A guest who lost the claim reply may try to resume with the proposed seat secret.

A possession proof only identifies the holder of the invite.
Show both players the same assignment ID for comparison through their trusted contact channel.
Bind it to the endpoint, room, game, seats, colour and time control.
Both people must explicitly approve this assignment after the claim.
Reject approval before assignment and discard approval from a disconnected or superseded seat.
Do not automatically resend a prior approval.
Start once, with both seats attached and approved, by committing the initial live state and White's clock together.
If the guest is unexpected, cancel and create a new room.

## 4. Reconnect and credentials

A seat belongs to one room at one authority.
Each client generates its own `nextSecret` before admission or resume.
Require it to differ from the presented value and any active credential.
Use separate credential purposes for invitations and seats.
Keep only scoped verifiers on the authority, use a maintained library for digest comparison and restrict storage and backup access.
The client keeps secrets in memory by default.
An explicit resume-after-restart option requires an OS credential store.
If secure storage is unavailable, offer memory-only resume and explain the limitation.
Never put secrets in QSettings, game archives, PGN, analytics, traces, exception messages or diagnostic dumps.

1. Reconnect only to the authenticated endpoint for this room.
   Retry with jitter and exponential delay from 1 to 30 seconds, one attempt at a time.
2. In the room transaction, verify the current secret, scope and lifetime.
   Rotate the verifier, increment a non-wrapping generation and associate this socket with the seat.
   Persist before sending `bound`.
   A second request with the previous secret fails.
3. Fence the old socket at commit, then close it.
   Remember the connection identity and generation on each queued job.
   Check both again when it executes and when sending private responses.
   A delayed close from a former socket cannot clear the new binding.
4. On a lost resume reply, keep the previous and proposed secret until the outcome is known.
   Try the proposed secret first with a fresh replacement.
   Only retry the old secret after a definite authentication rejection from the same verified service.
   Stop automatic rotation on a second uncertain outcome and require recovery or a new game.
   Never restore an old verifier on the server.
5. Apply a verified full state before accepting input.
   Retry a pending game command only against its original game, base and ID.
   Discard old queued UI actions.
   Disconnect does not change whose clock runs.

Revoke capabilities when a room closes.
For a finished game allow authenticated readback and rematch for ten minutes.
Expire idle untimed games after 24 hours without a committed move and return an aborted result.
Use an absolute room lifetime of seven days, including rematches.
At that boundary close waiting games and abort live ones without a winner.
Delete expired room data within 24 hours and exclude secret verifiers from long-term backups.
State the service retention policy to players before they join.

## 5. Decisions and replies

| Server type | Other fields | Meaning |
| --- | --- | --- |
| `bound` | `id room seat` | Authentication succeeded for the matching first request, followed by a complete state |
| `state` | Fields below | Full committed view of the room, sent on bind, sync and each durable change |
| `receipt` | `id room game serial rev` | An accepted request committed at this position in the room log |
| `clock` | `room game rev leftMs` | Remaining time for the active player at this revision, for display only |
| `error` | `id code` | Fixed response for a well-formed rejected request |

Use `unavailable` for absent, expired, spent or wrong credentials without distinguishing cases.
Close the socket after an authentication failure.
Use `conflict` for a stale revision or changed request under a used ID, `illegal` for a disallowed move or action, `closed` for a finished game and `busy` for capacity.
Return no internal diagnostics or private room state to an unauthenticated peer.
A successful sync returns only a state.
Other successful requests after binding receive a receipt and the latest state.
For a rematch transition the vote receipt names the old game.

A move uses four lowercase square characters plus an optional promotion letter from `qrbn`.
Use the usual king destination for castling.
Require a promotion letter exactly when needed.
`offer` is a boolean.
The authority obtains the actor from the bound socket.
No client sets the actor, sequence, time, legality, history or outcome.

For each room use one serialized writer and one transactional store.
A LAN host uses the same decision rules as a server.
A second server must not serve a room while a former writer might still commit.
For v1, stop the room on uncertain ownership and disable automatic failover.

1. Check socket identity, generation, seat, room and game inside the writer.
   Reject queued work from detached connections even when it arrived earlier.
2. For authenticated mutations use the unique key `(room, game, seat, id)`.
   Store a canonical comparison of the parsed operation and fields with the original receipt in the same transaction.
   An identical retry returns that receipt and current state without reapplying the operation.
   An ID used for different content conflicts even at a later revision.
   Never replay a previous ready or rematch action as fresh consent.
   A retry on an obsolete game can only resync the current game after authentication.
3. Require the matching phase and, for play or rematch, `base == rev`.
   A player command at the tip of the live record must come from the side to move.
   Check the active deadline independently of input and again at the decision point.
   Reject stale commands without a clock increment.
4. Build the candidate move on a private copy of the full game.
   Check `Game::terminalReason` and call `Game::playUci` at the history tip.
   The same core computes checkmate, stalemate, repetition and other draws.
   A terminal board wins over a draw offer on that move.
   A nonterminal offer is attached to the move.
   Only the opponent may accept at the resulting revision.
   Playing another move declines it.
   Resignation ends the game for the side to move.
5. Commit the canonical move or decision, offer, clocks, result, revision, receipt and room serial together.
   No UI change, broadcast, response or increment becomes authoritative before durable success.
   On failure roll back the candidate.
   If the write outcome is uncertain, stop writes, recover the log and resolve the ID there.
   A missing reply cannot justify a second effect.
   A retry after the deadline can report an earlier committed receipt but cannot make a new move.

Retain accepted IDs for the game lifetime.
To bound storage, allow at most 4,096 plies and 8,192 accepted operations per game, including lifecycle changes.
Reserve a separate slot for forced termination.
At either limit keep an already determined board result, otherwise end the game as aborted.
Cap rematches at 32 per room.
Counters never wrap.

## 6. Time, failure and recovery

`initialMs` and `incrementMs` are whole multiples of 1,000.
Untimed play uses zero for both.
For timed play allow 1,000 through 86,400,000 ms initially and 0 through 3,600,000 ms per move.
Use checked 64-bit arithmetic within the wire range.
Ignore all client clock readings.

The authority samples a monotonic clock inside the serialized decision after validation and immediately before the write.
This is the effective time of a successful decision.
Queue and validation delay count against the mover.
If elapsed time is greater than or equal to the remaining balance, commit a flag before accepting a move, draw or resignation.
Use `chess::timeoutReason` to distinguish a loss from a draw.
Otherwise debit elapsed time once and credit the mover once for a legal move.
There is no increment for acceptance, resignation, flag, retries or reconnect.
Start the next clock at the same effective time.
A delayed write can consume the next player's time.
Measure this delay and block timed play on an authority that cannot meet the tested latency budget.

A timer schedules the flag even if neither player sends another message.
Disconnect, promotion selection and draw prompts do not pause the clock.
Snapshots contain balances at the last decision.
A `clock` sample at the same revision may only lower the displayed active balance.
Do not declare a local result from extrapolated time.
Request a fresh sample after reconnect.
Detect suspend or clock discontinuity and abort a live game if the deadline is no longer reliable.

After a crash, reload the last complete transaction, replay all moves with the same rules version, and verify the receipt index, clock bounds and result.
Discard uncommitted work and invalidate all sockets.
Never reconstruct a live clock from a client, file timestamp or the last displayed time.
In v1 an unclean authority restart closes waiting rooms and records one abort for every previously live game, including untimed games.
Keep completed results unchanged.
Allow authenticated retrieval of a final snapshot while its credentials remain valid.
Quarantine corrupt or ambiguous logs, block all play and show a recovery error.
No partial history may be reported as a win.

## 7. Snapshots and client behavior

A state includes `v`, `type` and exactly the following fields.
All array entries have the stated primitive type.

| Fields | Contract |
| --- | --- |
| `room game parent assignment` | IDs. Use an empty parent on the first game and the prior game ID on a rematch. Assignment is empty only before claim or after closing an unassigned lobby. |
| `serial phase` | Monotone room transaction number and one of `waiting live final closed`. Closed denotes a cancelled waiting game. |
| `white initialMs incrementMs` | Immutable colour assignment and settings for this game |
| `ready votes` | Arrays of distinct seat names, each from `creator guest`. Show approvals only while waiting and rematch votes only after a completed result. |
| `rev moves offers` | Decision count, ordered UCI strings and strictly increasing one-based ply numbers of offers |
| `whiteMs blackMs` | Committed balances. A side cannot gain more than its increment times its own move count. |
| `result reason` | PGN result and one reason from the table below |

| Phase or decision | Reason | Result | Revision |
| --- | --- | --- | --- |
| Waiting or live | `none` | `*` | Number of plies |
| Closed lobby | `cancelled` | `*` | 0 |
| Terminal move | `mate` or `draw` | Last mover wins or `1/2-1/2` from the rules | Number of plies |
| Concession | `resign` | Opponent of side to move wins | Plies + 1 |
| Agreed draw | `accepted` | `1/2-1/2` | Plies + 1 |
| Timeout | `flag` | Opponent wins or `1/2-1/2` from the rules | Plies + 1 |
| Interrupted game | `aborted` | `*` | Plies + 1 |

The winning result is `1-0` for White and `0-1` for Black.
A lobby change, resume or rematch vote can advance `serial` without changing the board revision.
A server flag or abort advances the decision count without adding a move.
A receipt is never a substitute for the board.

Apply only on the currently bound connection and room.
Tag all callbacks, dialogs and queued UI work with the current local connection generation and game.
Reject older serials and revisions.
An identical snapshot is a no-op.
At an equal serial require equal state.
At an equal revision only legal metadata changes are allowed.
Preserve all previously seen moves, offers, assignment and settings for this game.
Once final, preserve history, balances and result.
Validate skipped revisions by replaying the full new suffix against the known prefix, or replay from the start on a fresh client.
Check legal moves, promotion, terminal position, result, offer ownership and plausible time bounds before displaying anything.
Reject any continuation after the board ends.
On inconsistency freeze input, preserve the last verified view and resync once.
Close the connection on another mismatch.
A client cannot independently validate unseen consent or the authority's measurement of time.

Use an explicit network session mode while waiting, live, disconnected, recovering or uncertain.
Disable hints, opening names, Stockfish, analysis, puzzles, undo, redo, history jumps, FEN and PGN replacement, board editing and local time adjudication.
Apply the guard in handlers and controller APIs as well as menus.
Cancel outstanding engine work and ignore stale results.
Keep accessibility, orientation, local board marks and keyboard navigation.
All input methods submit intents.
Show a pending move until the corresponding state arrives.
Never move the local authoritative history cursor optimistically.

## 8. End of game and rematch

After a verified final state, export PGN from the validated moves and safe local tags.
Use the authoritative result and identify interrupted games as aborted with an unfinished score.
Exclude secrets, IP addresses and private IDs.
Review a separate copy.
Never reopen the network record as a live local game.
Exclude aborted and cancelled games from win statistics.

Either player may vote once after a scored game.
Both votes must name the same final game and revision.
Within the result retention window, atomically allocate one new game under the same room, swap colours and issue a new assignment.
Keep the room seats and their current authentication bindings.
Clear confirmations, votes, history, clocks, result and pending actions.
Require fresh readiness before starting.
An old receipt or state cannot advance the new game.
A connected client accepts a new game only when its parent is the current final game and the client voted.
After an uncertain transition the client must explicitly review the new lobby and approve it.
A player who never voted must refuse the transition.
An aborted game requires a new room.

## 9. Resource limits and release checks

These are proposed starting limits.
Test them on slow links and shared networks before deployment.
Follow the [OWASP WebSocket guidance](https://cheatsheetseries.owasp.org/cheatsheets/WebSocket_Security_Cheat_Sheet.html) on session checks, throttling and log redaction.

- Set a 5-second [handshake timeout](https://doc.qt.io/qt-6/qwebsocketserver.html#setHandshakeTimeout) and a further 5 seconds to authenticate.
  Allow 8 pending connections per source and 128 globally per server process.
  Default to 1 LAN room or 256 hosted rooms per process.
  Reject new allocations at capacity.
- Limit anonymous attempts to 10 per minute per source and room creation to 3 per minute per source.
  Apply a global admission budget of 100 attempts per second.
  Trust proxy addresses only from configured ingress peers.
  Count failed attempts without revealing whether a room exists.
- Limit a bound seat to 10 messages per second with a burst of 20 and 2 syncs per second.
  Bound the writer queue to 32 commands per room and outbound buffering to 256 KiB per socket.
  Coalesce obsolete clock samples and full snapshots.
  Close slow consumers and rate violators without pausing the game.
  Send a ping after 15 seconds of silence and detach after 30 seconds without a response.
- Run the authority without elevated privileges, engine execution, arbitrary file access or an administrative interface on the game port.
  Protect the service key and database with separate permissions.
  Disable payload logging at proxies, clients and servers.
  Retain only aggregate counters, timings and fixed reason codes.
  Bound rate-limit maps, TLS work, disk quota and log rotation as well as application queues.

| Release gate | Required evidence before enabling the feature |
| --- | --- |
| LAN pairing | Two real desktops, wrong host and changed certificate rejected before disclosure, no implicit discovery, no traffic in local modes |
| Room permissions | Parallel valid claims, late claim before cleanup, unexpected guest, stale ready, unauthorized seat, disconnect and replacement during a queued move |
| Rules and UI | Both colours, castling, en passant, promotion, mate, draws, timeout with insufficient material, resignation, PGN round trip, locked untimed controls and stale callbacks |
| Durability | Kill the authority before write, after write before reply and after reply. Verify exactly one decision, increment and result across retry, full disk and restart. |
| Private internet | Official and explicitly selected self-hosted endpoint, certificate validation, bounded upgrade and first frame, malformed input, slow peers, quota tests and secret inspection |
| Reconnect | Windows, macOS and Linux with packet loss, duplicate callbacks, lost resume reply, suspend, late timers, rematch isolation and an agreed clock latency budget |
| Specular | [Record and replay real sanitized traces](spec/instrumentation-spec.md), check model coverage, reproduce discrepancies and retain regression tests |

The [executable message profile](wire.py) checks shape and selected cross-field rules.
It cannot verify TLS, authority behavior, clock precision or legal chess.
See the [modeling brief](modeling-brief.md) and [verification summary](summary.md) for the remaining assumptions.
