---------------------------- MODULE Replica ----------------------------
\* protocol.md 7-8. One receiving client, two distinct game identities.
\* Version 0 is the initial live board. Version 2 is a terminal decision.
\* Branch 0 or 1 stands for either of two locally legal first moves.
EXTENDS Naturals, FiniteSets
CONSTANT Faults
VARIABLES game, socket, view, votes, serial
vars == <<game, socket, view, votes, serial>>
Players == {"white", "black"}
Snapshot(g, s, rev, branch, valid) ==
    [gameId |-> g, source |-> s, version |-> rev, first |-> branch, legal |-> valid]
Empty(g, s) == Snapshot(g, s, 0, 0, TRUE)
Init ==
    /\ game = 1 /\ socket = 0 /\ votes = {} /\ serial = 0
    /\ view = Empty(1, 0)

\* A full snapshot can skip a version, but cannot change a known move.
Apply(m, seq) ==
    /\ seq > serial
    /\ serial' = seq
    /\ m.gameId = game
    /\ m.source = socket
    /\ m.legal
    /\ m.version >= view.version
    /\ m.version > 0 \/ m.first = 0
    /\ view.version = 0 \/ m.first = view.first
    /\ view' = m
    /\ UNCHANGED <<game, socket, votes>>

Reconnect ==
    /\ socket = 0 /\ socket' = 1
    /\ UNCHANGED <<game, view, votes, serial>>

\* Votes here are from authenticated seats for this game only.
Vote(p) ==
    /\ game = 1 /\ view.version = 2
    /\ votes' = votes \cup {p}
    /\ UNCHANGED <<game, socket, view, serial>>
Rematch ==
    /\ game = 1 /\ view.version = 2
    /\ votes = Players
    /\ game' = 2 /\ UNCHANGED socket /\ votes' = {}
    /\ serial' = serial + 1
    /\ view' = Empty(2, socket)

Next ==
    \/ \E g \in (IF Faults THEN 1..2 ELSE {game}),
          s \in (IF Faults THEN 0..1 ELSE {socket}),
          v \in 0..2, b \in (IF Faults THEN 0..1 ELSE {0}),
          ok \in (IF Faults THEN BOOLEAN ELSE {TRUE}), seq \in 0..5 :
          Apply(Snapshot(g, s, v, b, ok), seq)
    \/ Faults /\ Reconnect
    \/ \E p \in Players : Vote(p)
    \/ Rematch
    \/ UNCHANGED vars

Spec == Init /\ [][Next]_vars
Shape == game \in 1..2 /\ socket \in 0..1 /\ view.version \in 0..2 /\ votes \subseteq Players
SameGame == view.gameId = game
Replayed == view.legal
\* A reconnect does not itself invalidate the previously displayed prefix.
CurrentSource == [][(game' = game /\ view' # view => view'.source = socket)]_vars
ForwardOnly == [][(game' = game /\ view' # view => view'.version >= view.version)]_vars
OrderedSerial == [][(view' # view => serial' > serial)]_vars
KeepBinding == [][(game' # game => socket' = socket)]_vars
StablePrefix == [][(game = game' /\ view.version > 0 => view'.first = view.first)]_vars
MutualConsent == [][(game' # game => votes = Players /\ view.version = 2)]_vars
FreshGame == [][(game' # game => view'.version = 0 /\ votes' = {})]_vars
======================================================================
