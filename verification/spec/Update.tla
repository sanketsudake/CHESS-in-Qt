----------------------------- MODULE Update -----------------------------
EXTENDS MC

\* base!Accept and Paste correspond to MainWindow::openHistory and
\* pasteFenFromClipboard. Review and Edit call GameController::beginReview
\* and announceMove. Replay uses playBoardMove. PasteAtExpiry reads the
\* snapshot before a tick. Timeout exposes Study.cpp readPgn through Reopens.
AffectedActions ==
    \E a \in {"Accept","Paste","Review","Edit","Timeout","Replay","PasteAtExpiry"} : MCStep(a)

\* base!Play, Spend, Open, Rematch, New and Forward set up or observe
\* the changed paths. These are the remaining bounded GUI actions.
InteractionActions ==
    \E a \in {"Play","Spend","Open","Rematch","New","Forward"} : MCStep(a)
UpdateSpec == MCInit /\ [][AffectedActions \/ InteractionActions]_<<vars, flags>>

\* History: onGameOver starts a rematch. The picker from the expired
\* match must not take the player back to the original game.
RematchSurvives == (ended /\ s.clock \in Positive) => s.active = "rematch"
\* Clock: saveGame must debit time before either replacement is visible.
SwitchDebited == (s.active = "other" /\ paid) => s.saved = "spent"
\* Edit: after replacing e4 with d4, pgn must drop the old timeout result.
EditDropsResult == edited => (Result = "*" /\ s.saved = "flag")
=========================================================================
