# Event map

One Qt event loop supplies a total order.
Capture after controller callbacks, including while a modal dialog runs.
Use monotonic process time and one NDJSON stream per run.
Read the archive from disk by original UUID.
Compare both the current and stored ply, current and stored clock classes, active identity, selected snapshot, exported result, history length and PGN reader outcome.
The raw clock, result count and reader diagnostic are supplemental evidence.
A fresh clock has used less than 500 ms.
A spent clock has used at least 500 ms and still has time left.
A flag marks zero time left.
Use a local game, test mode, an isolated archive and the offscreen Qt platform.

| Event | Capture point | Source in src/app |
|---|---|---|
| Start | After startMatch and initial save | GameController.cpp 48–65, MainWindow.cpp 71–72 |
| Play | After e4 and save | GameController.cpp 156–182, 208–217 |
| Spend | After event processing while the clock runs | MatchClock.cpp 23–32 |
| Open | When the picker becomes active | MainWindow.cpp 228–255 |
| Timeout | When Game over appears, after autosave | GameController.cpp 323–354, MainWindow.cpp 489–501 |
| Rematch | When control returns to the picker | MainWindow.cpp 502–507 |
| Accept | After the original history call returns | MainWindow.cpp 256–276 |
| Paste | After the Paste Position action | MainWindow.cpp 528–536 |
| New | After confirming an untimed New game | MainWindow.cpp 286–296 |
| Review, Forward | After the navigation actions | MainWindow.cpp 319–326, GameController.cpp 252–268 |
| Edit | After replacing e4 with d4 | GameController.cpp 156–182, 208–217 |

GameController.cpp lines 408 onward and Study.cpp lines 85–112 supply the export and import observations.
