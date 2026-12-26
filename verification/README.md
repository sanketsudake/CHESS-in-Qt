# CINES session verification

[Nine reproducible bugs](confirmed-bugs.md) were found in v1.5.0.
Start with the result lost after Rematch, the bare-king timeout and the move played on a board flip.
The [summary](summary.md) describes coverage and limits.

The [Specular workflow](https://github.com/specular-org/Specular/blob/cd680abbdaba0530832c9b07b511fc2371943169/skills/workflow-overview.md) was run phase by phase.
This directory contains an executable TLA+ model, five Qt event traces, a recorder and independent reproduction checks.
No production behavior has been changed.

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

The command checks all five [samples](samples), the baseline and four safety properties.
It returns 2 when the modeled violations are present, 1 for a replay or tooling error and 0 when all safety properties hold.
See [TLC results](spec/bug-report.md) for the expected counterexamples.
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

Run the last command even when the checker reports the four known violations.
A passing reproduction test means that the faulty outcome was observed.
After a fix, replace that witness with a positive regression test and update the model to match the implementation.
Use a new run of the recorder for the changed code.
The samples describe the original version.

The quick checks set a three-second clock through the controller.
Export `CINES_FULL_MINUTE=1` to run with the real 1+0 time control.
For the engine witness, set `CINES_TEST_ENGINE` to a trusted Stockfish executable outside the locations CINES searches.
The engine test skips if the variable is absent.

See [instrumentation](harness/INSTRUMENTATION.md) and [trace coverage](harness/trace-coverage.md) for details.
