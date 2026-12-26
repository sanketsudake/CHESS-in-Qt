--------------------------- MODULE Protocol ---------------------------
\* CINES 2.0 design, one room. See ../protocol.md for the abstraction map.
EXTENDS Naturals, Sequences, FiniteSets

CONSTANTS MaxMoves, Faults, HostWhite
VARIABLES lobbyDue, ticket, guest, admitted, epoch, ready, verified, phase, history, due, seen, online
vars == <<lobbyDue, ticket, guest, admitted, epoch, ready, verified, phase, history, due, seen, online>>

Guests == {"A", "B"}
Users == Guests \cup {"host"}
Seated == {"host", guest} \cap Users
Final == {"resigned", "agreed", "board", "flag", "aborted"}
Moves == {"move", "offer"}
Rev == Len(history)
\* A server-only result gets a version even though it adds no player command.
Version == Rev + (IF phase \in {"flag", "aborted"} THEN 1 ELSE 0)
Turn == IF (Rev % 2 = 0) = HostWhite THEN "host" ELSE guest
HasOffer == IF Rev = 0 THEN FALSE ELSE history[Rev].op = "offer"

Init ==
    /\ lobbyDue = FALSE
    /\ ticket = "open" /\ guest = "none" /\ admitted = <<>>
    /\ epoch = [p \in Users |-> 0]
    /\ ready = {} /\ verified = TRUE
    /\ phase = "waiting" /\ history = <<>> /\ due = FALSE /\ seen = 0 /\ online = {"host"}

\* protocol.md 3. Admission. Two claimants can hold the same valid invitation.
Claim(p, valid) ==
    /\ ticket = "open" /\ valid
    /\ ticket' = "used" /\ guest' = p /\ admitted' = Append(admitted,p)
    /\ verified' = (verified /\ valid)
    /\ online' = online \cup {p}
    /\ UNCHANGED <<epoch, ready, phase, history, due, seen>>

Elapse ==
    /\ ticket = "open" /\ ticket' = "elapsed"
    /\ UNCHANGED <<guest, admitted, epoch, ready, verified, phase, history, due, seen, online>>

ExpireInvite ==
    /\ ticket = "elapsed" /\ ticket' = "expired"
    /\ UNCHANGED <<guest, admitted, epoch, ready, verified, phase, history, due, seen, online>>

\* protocol.md 3. Settings are immutable in this room. Ready is tied to a current socket.
Confirm(p, g, matches) ==
    /\ guest # "none"
    /\ matches /\ p \in online
    /\ ~lobbyDue
    /\ phase = "waiting" /\ p \in Seated /\ p \notin ready
    /\ g = epoch[p]
    /\ ready' = ready \cup {p} /\ verified' = (verified /\ matches /\ g = epoch[p])
    /\ UNCHANGED <<ticket, guest, admitted, epoch, phase, history, due, seen, online>>
Start ==
    /\ phase = "waiting" /\ guest # "none"
    /\ ~lobbyDue /\ ready = Seated
    /\ phase' = "live"
    /\ UNCHANGED <<ticket, guest, admitted, epoch, ready, verified, history, due, seen, online>>

\* A close callback keeps the generation of the socket it belongs to.
Detach(p, g) ==
    /\ phase \in {"waiting", "live"} /\ p \in online /\ g = epoch[p]
    /\ verified' = (verified /\ g = epoch[p])
    /\ online' = online \ {p}
    /\ ready' = IF phase = "live" THEN ready ELSE ready \ {p}
    /\ UNCHANGED <<ticket, guest, admitted, epoch, phase, history, due, seen>>

\* protocol.md 4. A successful resume fences the old connection, even for queued work.
Resume(p, proof) ==
    /\ phase \in {"waiting", "live"} /\ p \in Seated /\ proof /\ epoch[p] = 0
    /\ verified' = (verified /\ proof)
    /\ ready' = IF phase = "waiting" THEN ready \ {p} ELSE ready
    /\ online' = online \cup {p}
    /\ epoch' = [epoch EXCEPT ![p] = 1]
    /\ UNCHANGED <<ticket, guest, admitted, phase, history, due, seen>>

\* Each command carries the server's socket identity plus untrusted inputs.
Request(p, op) ==
    [actor |-> p, op |-> op, generation |-> epoch[p], room |-> 1, revision |-> Rev]

Inputs(p, op) ==
    LET m == Request(p, op) IN
    IF ~Faults THEN {m} ELSE
        {m, [m EXCEPT !.room = 2], [m EXCEPT !.generation = 0],
            [m EXCEPT !.revision = IF Rev = 0 THEN 1 ELSE Rev - 1]}

\* protocol.md 5. One serialized, durable decision. Illegal includes invalid promotion.
MayPlay == phase = "live" /\ ~due
Commit(m) ==
    /\ MayPlay
    /\ m.actor \in online
    /\ m.room = 1 /\ m.generation = epoch[m.actor]
    /\ m.revision = Rev /\ m.actor = Turn
    /\ m.op # "illegal"
    /\ m.op # "accept" \/ HasOffer
    /\ m.op \notin Moves \/ Rev < MaxMoves
    /\ history' = Append(history, m)
    /\ phase' = CASE m.op = "resign" -> "resigned"
                  [] m.op = "accept" -> "agreed"
                  [] m.op = "finish" -> "board"
                  [] OTHER -> "live"
    /\ due' = FALSE
    /\ UNCHANGED <<ticket, guest, admitted, epoch, ready, verified, seen, online>>

\* protocol.md 6. The deadline can pass before the timer callback runs.
Deadline ==
    /\ phase = "live" /\ ~due /\ due' = TRUE
    /\ UNCHANGED <<ticket, guest, admitted, epoch, ready, verified, phase, history, seen, online>>

Finish(reason) ==
    /\ phase = "live"
    /\ phase' = reason /\ due' = FALSE
    /\ UNCHANGED <<ticket, guest, admitted, epoch, ready, verified, history, seen, online>>
Flag == due /\ Finish("flag")

\* protocol.md 7. A receiving client can see any committed prefix, including a delayed one.
Deliver(i) ==
    /\ i \in 0..Version /\ i > seen /\ seen' = i
    /\ UNCHANGED <<ticket, guest, admitted, epoch, ready, verified, phase, history, due, online>>

LobbyElapsed ==
    /\ phase = "waiting" /\ guest # "none" /\ ~lobbyDue
    /\ lobbyDue' = TRUE
    /\ UNCHANGED <<ticket, guest, admitted, epoch, ready, verified, phase, history, due, seen, online>>

RoomStep ==
    \/ \E p \in Guests, ok \in BOOLEAN : Claim(p, ok)
    \/ Elapse
    \/ ExpireInvite
    \/ \E p \in Users, g \in 0..1, matches \in BOOLEAN : Confirm(p, g, matches)
    \/ Start
    \/ \E p \in (IF Faults THEN Users ELSE {Turn}),
          op \in (Moves \cup {"finish", "resign", "accept", "illegal"}) :
          IF p \in Users THEN \E m \in Inputs(p, op) : Commit(m) ELSE FALSE
    \/ Deadline
    \/ Flag
    \/ \E i \in 0..Version : Deliver(i)
    \/ /\ Faults
       /\ \/ \E p \in Users, proof \in BOOLEAN : Resume(p, proof)
          \/ \E p \in Users : \E g \in 0..epoch[p] : Detach(p,g)
          \/ Finish("aborted")
    \/ /\ phase \in Final \/ ticket = "expired"
       /\ UNCHANGED vars

Next ==
    \/ RoomStep /\ UNCHANGED lobbyDue
    \/ Faults /\ LobbyElapsed
    \/ lobbyDue /\ UNCHANGED vars

LobbyClosed == [][(lobbyDue => phase' = "waiting" /\ ready' \subseteq ready)]_vars

Spec == Init /\ [][Next]_vars /\ WF_vars(Flag /\ UNCHANGED lobbyDue)

\* Independent checks on observable state and transitions.
TypeOK ==
    /\ ticket \in {"open", "elapsed", "expired", "used"}
    /\ guest \in Guests \cup {"none"} /\ admitted \in Seq(Guests)
    /\ epoch \in [Users -> 0..1] /\ due \in BOOLEAN
    /\ phase \in Final \cup {"waiting", "live"}
    /\ Rev <= MaxMoves + 1 /\ seen \in 0..Version
    /\ online \subseteq Users /\ ready \subseteq Seated /\ verified \in BOOLEAN
    /\ (phase # "waiting" => ticket = "used")
    /\ (due => phase = "live")

GuestKnown == guest = "none" => ready = {}
Attached == phase = "waiting" => ready \subseteq online
Authenticated == verified
BothReady == phase # "waiting" => ready = Seated

OneGuest ==
    /\ Len(admitted) <= 1
    /\ (ticket = "used" <=> guest \in Guests)
    /\ admitted = IF guest = "none" THEN <<>> ELSE <<guest>>

Ordered ==
    \A i \in 1..Rev :
        /\ history[i].revision = i - 1 /\ history[i].room = 1
        /\ history[i].actor = (IF (i % 2 = 1) = HostWhite THEN "host" ELSE guest)
        /\ history[i].op # "illegal"
        /\ (history[i].op = "accept" =>
             i > 1 /\ history[i-1].op = "offer")

Reconfirm ==
    [][(phase = "waiting" =>
        \A p \in Users : epoch'[p] # epoch[p] => p \notin ready')]_vars
InviteIsFinal == [][(ticket \in {"used", "expired"} => UNCHANGED <<ticket, guest>>)]_vars
ElapsedClosed == [][(ticket = "elapsed" => ticket' \in {"elapsed", "expired"})]_vars
ConnectedWriter == [][(Rev' > Rev => history'[Rev'].actor \in online)]_vars
CurrentSocket ==
    [][(Rev' > Rev => LET m == history'[Rev'] IN
                       m.generation = epoch[m.actor])]_vars
DeadlineWins == [][(due => history' = history)]_vars
FinalIsFinal == [][(phase \in Final => UNCHANGED <<phase, history>>)]_vars
NoRollback == [][(seen' >= seen)]_vars
ExpirySettles == due ~> (phase \in {"flag", "aborted"})

=======================================================================
