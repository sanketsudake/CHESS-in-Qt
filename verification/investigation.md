# Confirmation evidence

Review scope and prior reports are in [analysis-report.md](analysis-report.md).
The history search found no prior report matching these specific mechanisms.
The term NEW below applies only to that search.
Each pathway uses public controller methods or GUI actions.
All line numbers refer to v1.5.0.

| Candidate | Preconditions and caller evidence | Expected observation |
|---|---|---|
| History | MainWindow.cpp 227–264 reads before showing a dialog. The timer still delivers gameOver and Rematch changes ID at 470–486. | A completed entry remains completed across an older selection. |
| Clock | The paste action at MainWindow.cpp 509–518 replaces the position without the save at 275. | Resuming the original UUID cannot increase the active clock. |
| Review | GameController.cpp 247–255 clears options before 388–421 exports the full line. | Unchanged moves retain the adjudication on navigation. |
| Import | Study.cpp 105–109 rejects empty history. GameController.cpp 391–392 can adjudicate before move one. | A completed export opens in CINES. |
| Flag | Rules.cpp 231–238 maps every timeout to a win. A legal exchange can leave a bare king. | [FIDE article 6.9](https://handbook.fide.com/chapter/E012023) requires a draw when the opponent cannot mate. |
| Material | Rules.cpp 131–147 only handles one bishop per side in a two-bishop draw. | [FIDE article 5.2.2](https://handbook.fide.com/chapter/E012023) ends a dead position, including a king and two same-colour bishops against a lone king. |
| Flip | BoardScene.cpp 167–176 and 199–209 invalidate only a lifted item. BoardView.cpp 105–139 tracks a press earlier. | The cancellation intended by ce178b5 applies before the drag threshold too. |
| Tray | CapturedTray.cpp 79–99 uses differences in piece counts. A promotion removes a pawn. | The capture tray must stay empty when nobody captured. |
| Engine | NewGameDialog.cpp 56–60 and 114–116 trust a user-selected path. GameArchive.cpp 124–125 looks only at auto-discovery. | A saved game resumes the chosen available engine. |
| Statistics | Paste resets study mode at GameController.cpp 83–91. Training.cpp 65–74 counts a completed non-study entry. | Determine whether a pasted terminal board alone counts. The repair excludes a pasted final position and counts a timed match that ended before move one. |

Controls include the New game switch, post-lift flip, actual pawn capture and the preserved original review record.
The session clock, Qt actions, archive reader and PGN reader are production code.
No synthetic trace data or edits to game logic are required.
