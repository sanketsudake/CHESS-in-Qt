# Recording sessions

Run harness/run.sh from verification or the repository root.
The driver builds an optional executable linked to cines_app and Qt Test.
It starts each scenario in a separate process.
An offscreen platform and a temporary home directory isolate settings, clipboard and games.
The program stops before opening a window if Qt would store its archive outside the temporary home.
Use Linux or macOS with a writable build directory.

Each trace records actual state at [these boundaries](../spec/instrumentation-spec.md).
A 25 ms dialog poll dispatches the same buttons and menu actions as a player.
The clock is never mocked.
The quick run starts the controller at three seconds.
Set CINES_FULL_MINUTE=1 for the production 1+0 preset.
The control selects Untimed in the New game dialog.
The model omits the engine because the measured sessions use two local players.

When updating the model, keep the observation of disk state separate from the controller.
Compare the exported token with readPgn on the actual export.
Recheck the active dialog, button labels and widget types if the UI changes.
Do not edit traces to make replay pass.
