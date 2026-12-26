# CINES session verification

The [regression summary](summary.md) covers the [v1.5.0 audit](confirmed-bugs.md) and six follow-up cases.
The tests check the repaired behavior.

See the [CINES 2.0 release plan](multiplayer/release-plan.md) and [multiplayer checks](multiplayer/summary.md).
The room tests capture two implementation traces and keep the synthetic example separate.
The nine traces below come from the local application.

The [Specular workflow](https://github.com/specular-org/Specular/blob/cd680abbdaba0530832c9b07b511fc2371943169/skills/workflow-overview.md) was run phase by phase.
This directory contains a TLA+ model, nine Qt event traces, a recorder and application tests.

## Replay with Java and Python

Use Java 21, Python 3.10 or newer and the [official TLC 1.8.0 jar](https://github.com/tlaplus/tlaplus/releases/tag/v1.8.0).
Run commands from the repository root.
Set TLA2TOOLS to the downloaded jar or put it in build/specular as shown below.

```sh
mkdir -p build/specular
gh release download v1.8.0 -R tlaplus/tlaplus --pattern tla2tools.jar -D build/specular
echo '9b36e67cd0e1200c7c9cb7cb33ee3b23ace9df55d15e90a9a939f04a5a771ea1  build/specular/tla2tools.jar' | shasum -a 256 -c -
python3 verification/check.py --samples
```

The command checks all nine [samples](samples), the baseline, the four original properties and the [update checks](spec/brief-coverage.md).
It returns 2 when the modeled violations are present, 1 for a replay or tooling error and 0 when all safety properties hold.
See [TLC results](spec/bug-report.md) for the current and original runs.
Detailed TLC logs go in verification/spec/output.

## Run the application checks

Use the normal C++20, CMake and Qt build setup with Ninja and Qt Test.
Set CMAKE_PREFIX_PATH if CMake cannot find Qt.
The harness uses the Qt offscreen platform and separate temporary home directories.
The executable is optional and stays out of the regular build and CTest.

```sh
verification/harness/run.sh
python3 verification/check.py
python3 verification/repro/test_bugs.py
```

Linux CI also runs the application tests against its Qt 6.9 build.
Set `CINES_TRACE_BINARY` to use another build of the trace executable.
After a code change, record fresh traces and verify them before replacing the samples.

The quick checks set a three-second clock through the controller.
Export `CINES_FULL_MINUTE=1` to run with the real 1+0 time control.
For both engine tests, set `CINES_TEST_ENGINE` to a trusted Stockfish executable outside the locations CINES searches.
The engine tests skip if the variable is absent.

See [instrumentation](harness/INSTRUMENTATION.md) and [trace coverage](harness/trace-coverage.md) for details.
