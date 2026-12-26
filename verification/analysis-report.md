# Source review

## Follow-up on PR 20

Changes since 44d3134 require a model change (MODEL_CHANGE_REQUIRED).
GameController::playBoardMove handles an identical move as navigation.
GameController::snapshot can save a timeout inside the paste action before the timer callback.
The new Replay and PasteAtExpiry actions capture these ordered GUI operations.
Trace validation now also compares the count of completed games at each step.
The existing model assumes successful writes and excludes engine settings, arbitrary endgames and old files.
The [additional cases](summary.md) exercise those boundaries directly.

## Incremental assessment for PR 20

The comparison from 3b8a0fb to 9003676 requires a model change (MODEL_CHANGE_REQUIRED).
MainWindow checks the active ID and the selected record again after the nested dialog.
It saves the clock before replacing a live game with a pasted position.
GameController copies the result on entry to review and removes it on a new move.
Study accepts finished movetext with zero moves.
These changes affect the four [modeled scenarios](modeling-brief.md) and introduce one new action, Edit.
The event loop still provides a total order at the observation points.
The remaining repairs concern specific boards, input gestures, local preferences and statistics outside that model.
They have separate regression tests.

## Original v1.5.0 investigation

The starting point is [Specular at cd680ab](https://github.com/specular-org/Specular/blob/cd680abbdaba0530832c9b07b511fc2371943169/skills/workflow-overview.md).
The review covered the Qt match controller, history and clock, PGN reader and writer, game adjudication, training statistics and display code.
It also checked engine response handling and existing tests.
It does not establish correctness of the full legal move generator or every UI path.

The local history contained 55 commits.
A keyword scan matched 21 non-merge messages.
The four explicit runtime fixes in src/core and src/app concerned square validation and FEN handling (f4920fa), move lifetime (310d5d7), position validation and move bounds (04d1b35), and drag and controller state (ce178b5).
5a19e34 concerned builds.
The controller, clocks and training paths arrived later.

The GitHub inventory contained 18 entries, including 16 closed PRs and two issues.
Both issues and all their comments were read.
[Issue 2](https://github.com/sanketsudake/CINES/issues/2) concerned the legacy move list.
[Issue 3](https://github.com/sanketsudake/CINES/issues/3) concerned legacy game termination.
Neither describes a specific trigger below.
There were zero open PRs, zero confirmed duplicates and zero issue reports rejected as false.
The four feature PRs had no issue comments.
[PR 16](https://github.com/sanketsudake/CINES/pull/16) describes computer play,
[PR 17](https://github.com/sanketsudake/CINES/pull/17) promises PGN flag results and resume,
[PR 18](https://github.com/sanketsudake/CINES/pull/18) adds review and
[PR 19](https://github.com/sanketsudake/CINES/pull/19) defines the statistics scope.

The key boundary is the copy of the archive held across QInputDialog in MainWindow.cpp lines 229–264.
The timer continues to run and GameController.cpp lines 332–339 send positionChanged before gameOver.
MainWindow.cpp lines 71–82 therefore save the finished game before opening the result dialog.
The history reader has a same-ID guard but the rematch creates a different ID.
