# CINES v1.5.0 verification summary

The [confirmed report](confirmed-bugs.md) contains nine reproduced faults.
Four have a TLA+ counterexample and five have direct functional evidence.
The effect of pasting a finished position on Statistics is recorded separately.

## Run

- Target commit 3b8a0fb on macOS arm64 with Qt 6.12.0 and Stockfish 19.
- Specular revision cd680ab, with its skills applied interactively.
  TLC ran from the official 1.8.0 jar on Java 21.
- Five real streams, 24 events, all replayed successfully with TraceMatched.
- One TLC worker with a 512 MiB Java heap limit.
  The largest bounded search reached 78 distinct states at depth 12.
  All queues drained.
- Nine of nine witness tests reproduced the reported behavior.
  All 270 existing tests passed.

## Limits

The [model](modeling-brief.md) checks the opening of a local timed game, one history snapshot and one game replacement at a time.
Its four safety properties address stored results, elapsed time and exports.
It does not exhaust chess positions, worker interleavings, operating systems or failures of the storage device.
The direct checks run native Qt code offscreen.
The results describe the audited commit and do not prove the absence of other bugs.
