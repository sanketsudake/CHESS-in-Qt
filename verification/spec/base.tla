------------------------------ MODULE base ------------------------------
EXTENDS Naturals

\* All source references are relative to src/app unless marked core.
\* GameController.cpp:48-65,223-240 and MainWindow.cpp:71-72,218-225.
\* Follow one saved ID through replacement. "fresh" and "spent" are
\* positive clocks, separated at half a second of elapsed time.
VARIABLES s, paid, ended, header, edited
vars == <<s, paid, ended, header, edited>>
Positive == {"fresh", "spent"}
Init ==
    /\ s = [active |-> "original", ply |-> 0, clock |-> "fresh",
            saved |-> "fresh", storedPly |-> 0, picker |-> "closed"]
    /\ paid = FALSE
    /\ ended = FALSE
    /\ header = "*" /\ edited = FALSE

\* GameController.hpp:liveTimed and MainWindow.cpp:openHistory.
Live == s.active = "original" /\ s.clock \in Positive
Free == s.picker = "closed"
\* GameController.cpp:pgn, core/src/Pgn.cpp:serialise and Study.cpp:readPgn.
\* Export always includes the complete line. Neither prefix is a board mate.
Length == IF s.active = "review" THEN s.storedPly ELSE s.ply
Result == IF s.clock = "flag" THEN (IF s.ply = 0 THEN "0-1" ELSE "1-0") ELSE header
Reopens == Length > 0 \/ Result # "*"
Observed == [session |-> s, result |-> Result, reopens |-> Reopens, length |-> Length]

\* GameController.cpp:156-176,197-222,333-364. White plays e4.
\* MatchClock.cpp:40-47. Black's clock starts with the full allocation.
Play ==
    /\ Live /\ Free /\ s.ply = 0
    /\ s' = [s EXCEPT !.ply = 1, !.storedPly = 1,
                      !.clock = "fresh", !.saved = "fresh"]
    /\ paid' = FALSE /\ UNCHANGED ended

\* MatchClock.cpp:23-32. Timer ticks do not persist elapsed time.
Spend ==
    /\ Live /\ s.clock = "fresh"
    /\ s' = [s EXCEPT !.clock = "spent"]
    /\ paid' = TRUE /\ UNCHANGED ended

\* GameController.cpp:26-34,254-260,333-364. The modal picker still
\* dispatches the timer. positionChanged saves before gameOver.
Timeout ==
    /\ Live
    /\ s' = [s EXCEPT !.clock = "flag", !.saved = "flag"]
    /\ ended' = TRUE /\ paid' = FALSE

\* MainWindow.cpp:228-258. The selected entry is copied before exec().
Open ==
    /\ Free /\ s.saved \in Positive /\ s.active \in {"original","other"}
    /\ s' = [s EXCEPT !.picker = s.saved]
    /\ UNCHANGED <<paid, ended>>

\* MainWindow.cpp:501-520 and GameController.cpp:48-59. The rematch
\* gets its own ID. A nested pre-existing picker is still on the stack.
Rematch ==
    /\ s.active = "original" /\ s.clock = "flag"
    /\ s' = [s EXCEPT !.active = "rematch", !.clock = "fresh", !.ply = 0]
    /\ UNCHANGED <<paid, ended>>

\* MainWindow.cpp:259-279 rejects a changed active ID or record.
\* Only Rematch can change IDs with the picker open. Only Timeout
\* can update the saved clock there. Restore via GameController.cpp:242-252.
Accept ==
    /\ ~Free
    /\ s' = IF s.active \in {"original","rematch"} \/ s.picker # s.saved
            THEN [s EXCEPT !.picker = "closed"]
            ELSE [s EXCEPT !.picker = "closed", !.active = "original",
                           !.ply = s.storedPly, !.clock = s.picker, !.saved = s.picker]
    /\ UNCHANGED <<paid, ended>>

\* MainWindow.cpp:541-549 saves a timed snapshot before replacement.
\* GameController.cpp:setPositionFromFen resets the clock and identity.
Paste ==
    /\ Live /\ Free
    /\ s' = [s EXCEPT !.active = "other", !.clock = "off", !.ply = 0,
                      !.saved = s.clock]
    /\ UNCHANGED <<paid, ended>>

\* MainWindow.cpp:pasteFenFromClipboard, GameController.cpp:snapshot.
\* The deadline passes before the next timer callback. The original
\* snapshot is final even though Paste has already replaced the board.
PasteAtExpiry ==
    /\ Live /\ Free
    /\ s' = [s EXCEPT !.active = "other", !.clock = "off", !.ply = 0,
                      !.saved = "flag"]
    /\ ended' = TRUE /\ paid' = FALSE

\* MainWindow.cpp:291-300. Starting an untimed game first saves.
New ==
    /\ Live /\ Free
    /\ s' = [s EXCEPT !.active = "other", !.clock = "off",
                      !.ply = 0, !.saved = s.clock]
    /\ UNCHANGED <<paid, ended>>

\* GameController.cpp:262-278,321-331. Review copies the adjudication
\* before clearing the clock. A new study ID keeps the old record intact.
Review ==
    /\ Free /\ s.active = "original" /\ s.clock = "flag" /\ s.ply = 1
    /\ s' = [s EXCEPT !.active = "review", !.ply = 0, !.clock = "off"]
    /\ UNCHANGED <<paid, ended>>

\* MainWindow.cpp:buildMenus, GameController.cpp:goToPly.
Forward ==
    /\ s.active = "review" /\ s.ply = 0
    /\ s' = [s EXCEPT !.ply = 1]
    /\ UNCHANGED <<paid, ended>>

\* GameController.cpp:playBoardMove routes another e4 through redo.
Replay == Forward

\* GameController.cpp:moveTo and announceMove replace e4 with d4.
Edit ==
    /\ s.active = "review" /\ s.ply = 0
    /\ s' = [s EXCEPT !.ply = 1]
    /\ UNCHANGED <<paid, ended>>

\* The Result tag belongs to the exported line. Track edits separately
\* so the navigation property does not depend on the stored tag value.
Headers(a) ==
    /\ header' = CASE a = "Review" -> Result [] a = "Edit" -> "*" [] OTHER -> header
    /\ edited' = (edited \/ a = "Edit")

Names == {"Play","Spend","Timeout","Open","Rematch","Accept","Paste","New","Review","Forward","Edit",
          "Replay","PasteAtExpiry"}
Action(a) == CASE a = "Play" -> Play [] a = "Spend" -> Spend
             [] a = "Timeout" -> Timeout [] a = "Open" -> Open
             [] a = "Rematch" -> Rematch [] a = "Accept" -> Accept
             [] a = "Paste" -> Paste [] a = "New" -> New
             [] a = "Review" -> Review [] a = "Forward" -> Forward [] a = "Edit" -> Edit
             [] a = "Replay" -> Replay [] a = "PasteAtExpiry" -> PasteAtExpiry
Step(a) == Action(a) /\ Headers(a)
Next == \E a \in Names : Step(a)
Spec == Init /\ [][Next]_vars

TypeOK ==
    /\ s \in [active : {"original","other","rematch","review"}, ply : 0..1,
              clock : Positive \cup {"flag","off"}, saved : Positive \cup {"flag"},
              storedPly : 0..1, picker : Positive \cup {"closed"}]
    /\ paid \in BOOLEAN /\ ended \in BOOLEAN
    /\ header \in {"*","1-0","0-1"} /\ edited \in BOOLEAN
CursorOK == s.ply <= Length
ArchivePly == s.active = "original" => s.ply = s.storedPly
ReviewUntimed == s.active = "review" => s.clock = "off"

\* Intent: README.md (Clocks, Study and Statistics) and PR 17. These predicates are independent
\* of the branch that did or did not save, select or copy the result.
FinalIsDurable == ended => s.saved = "flag"
NoTimeRefund == (Live /\ paid) => s.clock = "spent"
ReviewKeepsResult == (s.active = "review" /\ ended /\ ~edited) => Result = "1-0"
FinishedReopens == s.clock = "flag" => Reopens
=========================================================================
