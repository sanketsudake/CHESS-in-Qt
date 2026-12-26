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
