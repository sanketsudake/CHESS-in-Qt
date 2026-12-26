------------------------------ MODULE base ------------------------------
EXTENDS Naturals

\* All source references are relative to src/app unless marked core.
\* GameController.cpp:48-59,213-225 and MainWindow.cpp:71-72,218-225.
\* Follow one saved ID through replacement. "fresh" and "spent" are
\* positive clocks, separated at half a second of elapsed time.
VARIABLES s, paid, ended
vars == <<s, paid, ended>>
Positive == {"fresh", "spent"}
Init ==
    /\ s = [active |-> "original", ply |-> 0, clock |-> "fresh",
            saved |-> "fresh", storedPly |-> 0, picker |-> "closed"]
    /\ paid = FALSE
    /\ ended = FALSE

\* GameController.hpp:53-55,78 and MainWindow.cpp:250-251.
Live == s.active = "original" /\ s.clock \in Positive
Free == s.picker = "closed"
\* GameController.cpp:388-421, core/src/Pgn.cpp:54-104, Study.cpp:98-109.
\* Export always includes the complete line. Neither prefix is a board mate.
Length == IF s.active = "review" THEN s.storedPly ELSE s.ply
Result == IF s.clock = "flag" THEN IF s.ply = 0 THEN "0-1" ELSE "1-0" ELSE "*"
Reopens == Length > 0
Observed == [session |-> s, result |-> Result, reopens |-> Reopens, length |-> Length]

\* GameController.cpp:151-175,203-210,311-336. White plays e4.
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

\* GameController.cpp:26-30,239-245,311-340. The modal picker still
\* dispatches the timer. positionChanged saves before gameOver.
Timeout ==
    /\ Live
    /\ s' = [s EXCEPT !.clock = "flag", !.saved = "flag"]
    /\ ended' = TRUE /\ paid' = FALSE

\* MainWindow.cpp:227-251. The selected entry is copied before exec().
Open ==
    /\ Free /\ s.saved \in Positive /\ s.active \in {"original","other"}
    /\ s' = [s EXCEPT !.picker = s.saved]
    /\ UNCHANGED <<paid, ended>>

\* MainWindow.cpp:470-486 and GameController.cpp:48-59. The rematch
\* gets its own ID. A nested pre-existing picker is still on the stack.
Rematch ==
    /\ s.active = "original" /\ s.clock = "flag"
    /\ s' = [s EXCEPT !.active = "rematch", !.clock = "fresh", !.ply = 0]
    /\ UNCHANGED <<paid, ended>>

\* MainWindow.cpp:252-264. The same-ID guard protects only that ID.
\* GameController.cpp:227-237 restores the captured, not latest, entry.
\* MainWindow.cpp:72,218-225, GameArchive.cpp:76-91 save by UUID again.
Accept ==
    /\ ~Free
    /\ s' = IF s.active = "original"
            THEN [s EXCEPT !.picker = "closed"]
            ELSE [s EXCEPT !.picker = "closed", !.active = "original",
                           !.ply = s.storedPly, !.clock = s.picker, !.saved = s.picker]
    /\ UNCHANGED <<paid, ended>>

\* MainWindow.cpp:509-518, GameController.cpp:83-92. Paste resets the
\* clock and identity. The empty untimed replacement is not archived.
Paste ==
    /\ Live /\ Free
    /\ s' = [s EXCEPT !.active = "other", !.clock = "off", !.ply = 0]
    /\ UNCHANGED <<paid, ended>>

\* MainWindow.cpp:267-277. Starting an untimed game first saves.
New ==
    /\ Live /\ Free
    /\ s' = [s EXCEPT !.active = "other", !.clock = "off",
                      !.ply = 0, !.saved = s.clock]
    /\ UNCHANGED <<paid, ended>>

\* GameController.cpp:247-255,299-308,311-326. A review has a new UUID,
\* no clock and no copied adjudication header. The old record remains.
Review ==
    /\ Free /\ s.active = "original" /\ s.clock = "flag" /\ s.ply = 1
    /\ s' = [s EXCEPT !.active = "review", !.ply = 0, !.clock = "off"]
    /\ UNCHANGED <<paid, ended>>

\* MainWindow.cpp:300-307, GameController.cpp:299-308.
Forward ==
    /\ s.active = "review" /\ s.ply = 0
    /\ s' = [s EXCEPT !.ply = 1]
    /\ UNCHANGED <<paid, ended>>

Names == {"Play","Spend","Timeout","Open","Rematch","Accept","Paste","New","Review","Forward"}
Step(a) == CASE a = "Play" -> Play [] a = "Spend" -> Spend
             [] a = "Timeout" -> Timeout [] a = "Open" -> Open
             [] a = "Rematch" -> Rematch [] a = "Accept" -> Accept
             [] a = "Paste" -> Paste [] a = "New" -> New
             [] a = "Review" -> Review [] a = "Forward" -> Forward
Next == \E a \in Names : Step(a)
Spec == Init /\ [][Next]_vars

TypeOK ==
    /\ s \in [active : {"original","other","rematch","review"}, ply : 0..1,
              clock : Positive \cup {"flag","off"}, saved : Positive \cup {"flag"},
              storedPly : 0..1, picker : Positive \cup {"closed"}]
    /\ paid \in BOOLEAN /\ ended \in BOOLEAN
CursorOK == s.ply <= Length
ArchivePly == s.active = "original" => s.ply = s.storedPly
ReviewUntimed == s.active = "review" => s.clock = "off"

\* Intent: README.md:31-42,65 and PR 17. These predicates are independent
\* of the branch that did or did not save, select or copy the result.
FinalIsDurable == ended => s.saved = "flag"
NoTimeRefund == (Live /\ paid) => s.clock = "spent"
ReviewKeepsResult == (s.active = "review" /\ ended) => Result = "1-0"
FinishedReopens == s.clock = "flag" => Reopens
=========================================================================
