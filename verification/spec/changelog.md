# Verification log

## Round 1

SANY accepted the base, MC and Trace modules.
The harness needed a direct QAbstractButton include.
The first temporary home resolved through a platform path alias.
The archive guard stopped execution.
Moving each temporary home under the build directory preserved the guard and isolated the tests.

All five real traces matched.
The baseline passed.
The result parser initially treated the TLC counterexample heading as an extra diagnostic.
The parser now checks both the exact invariant message and the accompanying heading before reporting a violation.
No state comparison or modeled guard was weakened.

## Round 2

Repeated replay on both the recorded 1+0 sessions and fresh short-clock runs.
The baseline passed and the same four safety properties failed.
The [results](bug-report.md) include independent negative and counterfactual controls.
The original model still describes the released implementation.

## Round 3

The [original model and witnesses](https://github.com/sanketsudake/CINES/tree/fd668a6743bcf17b85081a1e475d8e500a6db821/verification) record the pre-fix behavior.
The new model checks the history selection and saves the elapsed clock before Paste.
It tracks a separate PGN header through navigation and an alternative first move.
It accepts a completed zero-move export.
Update.tla uses MCStep for all changed and interacting actions.
The [current checks](bug-report.md) include new same-game and edit controls.

## Round 4

Replay uses the Forward transition for an identical move.
PasteAtExpiry records a flag before switching positions.
Trace compares the actual count of completed games after every event.
The [results](bug-report.md) cover the stored samples and fresh three-second and one-minute sessions.
