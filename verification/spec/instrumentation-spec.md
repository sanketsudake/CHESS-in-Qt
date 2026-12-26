# Event map

One Qt event loop supplies a total order.
Capture after controller callbacks, including while a modal dialog runs.
Use monotonic process time and one NDJSON stream per run.
Read the archive from disk by original UUID.
Compare both the current and stored ply, current and stored clock classes, active identity, selected snapshot, exported result, history length and PGN reader outcome.
Compare the count of completed local games with whether the original match has ended.
The raw clock and reader diagnostic are supplemental evidence.
A fresh clock has used less than 500 ms.
A spent clock has used at least 500 ms and still has time left.
A flag marks zero time left.
Use a local game, test mode, an isolated archive and the offscreen Qt platform.

| Event | Capture point | Source in src/app |
|---|---|---|
| Start | After startMatch and initial save | GameController.cpp 48–65, MainWindow.cpp 71–72 |
| Play | After e4 and save | GameController.cpp 156–175, 197–222 |
| Spend | After event processing while the clock runs | MatchClock.cpp 23–32 |
| Open | When the picker becomes active | MainWindow.cpp 228–258 |
| Timeout | When Game over appears, after autosave | GameController.cpp 333–364, MainWindow.cpp 501–513 |
| Rematch | When control returns to the picker | MainWindow.cpp 514–520 |
| Accept | After the original history call returns | MainWindow.cpp 259–279 |
| Paste | After the Paste Position action | MainWindow.cpp 541–549 |
| New | After confirming an untimed New game | MainWindow.cpp 291–300 |
| Review, Forward | After the navigation actions | MainWindow.cpp 323–330, GameController.cpp 262–278 |
| Edit | After replacing e4 with d4 | GameController.cpp 156–175, 197–222 |
| Replay | After replaying e4 by hand | GameController.cpp 197–204, 305–319 |
| PasteAtExpiry | After the clock reaches zero with the timer callback pending | GameController.cpp 223–240, MainWindow.cpp 541–549 |

GameController.cpp lines 427 onward and Study.cpp lines 85–112 supply the export and import observations.
