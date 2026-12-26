# CINES 2.0 private multiplayer release plan

**Keep multiplayer off in distributed builds.**
Use the current development build for local tests.
Keep v1.9.0 as the stable release.
No public room service is configured.
Release a candidate only after the checks below pass for that exact commit.

## Build and try the development version

Install the [normal build dependencies](../../README.md#building), Qt Network, Qt WebSockets, Qt SQL with the SQLite driver and OpenSSL 3 development files.
Use a Qt TLS backend that supports TLS 1.3.
Keep the build separate from the stable package.

```sh
cmake --preset ci -B build/net -DCINES_VERSION=2.0.0-dev -DCINES_BUILD_MULTIPLAYER=ON
cmake --build build/net
ctest --test-dir build/net --output-on-failure
```

Open CINES from `build/net/src/app`.
Choose **Game → Private multiplayer** outside an active timed or computer turn.
Local play requires no server.
The standard build omits the network targets and multiplayer menu.

1. Select **Host a LAN game** and the private IPv4 address of your network interface.
   Select a colour and time control.
   The host listens only on that address and selects a temporary port.
2. Give your friend the host address, port and invitation through a trusted private channel.
   The invitation includes the temporary certificate authority and a pin for this host.
   Clipboard history or synchronization can retain copied invitations.
   Clear them after use.
3. Your friend selects **Join with an invitation** and enters the expected host and port separately.
   Check the assignment code, colour and clock together before confirming.
   Cancel if the code or player is wrong.
   The room waits up to ten minutes for both players.
4. Play on the board or press F6 for keyboard play.
   Use T to hear the clock.
   Offer a draw with a move.
   On your turn you can accept an outstanding offer or resign.
   The authority keeps time through disconnects.
5. Keep the window open for automatic reconnect.
   Closing it discards the seat credential.
   Stopping the LAN host ends play and removes the temporary store on normal exit.
   A crash can leave a temporary file and the LAN room cannot resume after host restart.
6. Save PGN after the final state and before a rematch.
   Open the exported file separately for offline review.
   A rematch swaps colours and requires both players to confirm again.

### Isolated private server test

Build only the headless server when a desktop is unnecessary.

```sh
cmake --preset ci -B build/roomd -DCINES_BUILD_MULTIPLAYER=ON -DCINES_BUILD_APP=OFF -DCINES_BUILD_TESTS=OFF
cmake --build build/roomd --target cines-roomd
build/roomd/src/net/cines-roomd --help
```

Use an isolated network with an explicit interface, a dedicated unprivileged user, a private directory for SQLite and one writer.
Supply an existing PEM certificate chain for the exact DNS name and its owner-only private key file.
The clients must trust the issuing certificate authority.
The following command uses example paths and a documentation address.
Replace them with the test configuration.

```sh
build/roomd/src/net/cines-roomd --bind 192.0.2.4 --port 8443 \
  --cert /etc/cines/chain.pem --key /etc/cines/key.pem \
  --database /var/lib/cines/rooms.sqlite
```

Choose **Create on a private server** and enter the DNS name and port.
The other player must supply the same endpoint.
The server operator can see connection addresses and game data.
Anyone with access to the listener can request a room within its limits.
Restrict access to testers.
Keep credentials, invitations, private keys, database files and wire messages out of logs and issue reports.

## Release sequence

Use the [contract and acceptance checks](protocol.md#9-resource-limits-and-release-checks) for every stage.
Record the commit, platform, Qt and TLS backend, sanitized evidence and test result for each row.
A failed safety check blocks progression.

| Stage | Evidence required to exit |
| --- | --- |
| Development | Reproduce the [bounded checks](summary.md), 42 negative controls, two fresh [implementation replays](spec/instrumentation-spec.md), native tests and offline regressions. Require a green CI run. |
| LAN alpha | Complete real games between two different devices on Windows, macOS and Linux. Test both colours, keyboard and promotion, castling, en passant, wrong address and changed certificate, stolen invite cancellation, interface changes, reconnect and normal host shutdown. Check offline traffic and PGN round trips. |
| Private beta | Test separate desktops against an isolated self-hosted server and a managed staging endpoint. Verify real DNS, chain renewal, first-frame limits, origin and redirect rejection, overload, slow clients, clock drift, suspend and lost replies. Exercise process failure before commit and before reply, full storage and corrupt records. Collect separate storage and receiver traces. |
| Release candidate | Fix each discrepancy and retain a regression. Check every installer on a clean machine with WebSockets, SQLite, TLS backend, OpenSSL and licence files included. Test upgrade, rollback, accessibility and local archive compatibility. Publish service ownership, retention, incident response and support information before public access. |
| Stable v2.0.0 | Require review of the candidate evidence, platform checks and service readiness. Enable only the approved features in packaging. Tag the verified commit, publish signed packages and checksums, then verify clean downloads and distribution metadata. |

The [loopback results](summary.md#native-tests-and-replay) cover one machine.
The local development linker warned that OpenSSL targets macOS 14.0 and Qt targets 14.4.
CINES advertises macOS 12.
Build with compatible dependencies and test on the oldest supported OS before distributing any Mac package.
The server process test uses a temporary test identity and bypasses public DNS provisioning.
The model assumes atomic durable storage and an authenticated channel.
A LAN host or service operator can still misreport elapsed time or present different legal histories.
The current prototype has no discovery, managed endpoint, accounts, public lobby, persistent client credentials or matchmaking.

## Stop and recovery

Stop rollout for a wrong seat, divergent history, duplicate decision, incorrect result, secret exposure, broken TLS validation or offline regression.
Block new room creation at the service boundary and preserve completed records for the documented retrieval window where safe.
Invalidate affected credentials.
Do not infer winners from an uncertain clock.
For client rollback rebuild with `CINES_BUILD_MULTIPLAYER=OFF` or restore the stable package.
The local archive remains separate from the room database.
Repeat the failed scenario and all earlier gates before resuming rollout.
