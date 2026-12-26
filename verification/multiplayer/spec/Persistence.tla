-------------------------- MODULE Persistence --------------------------
\* protocol.md 4-6. One game writer. Keys identify (seat, command ID).
\* Turns, legality and flags are checked separately in Protocol.
EXTENDS Naturals, Sequences, FiniteSets
CONSTANTS Faults, Limit
VARIABLES log, credits, rotations, pending, published, mode
vars == <<log, credits, rotations, pending, published, mode>>
Rev == Len(log)
Generation == Len(rotations)
Terminal == IF Rev = 0 THEN FALSE ELSE log[Rev].ending
Active == mode = "up" /\ ~Terminal
Keys == {1, 2}
Init ==
    /\ log = <<>> /\ credits = 0 /\ rotations = <<>>
    /\ pending = <<>> /\ published = 0 /\ mode = "up"

\* protocol.md 4. Two contenders may present the same credential.
\* A generation number denotes possession of that version's secret.
Rotate(c) ==
    /\ Active /\ Generation < 2
    /\ c = Generation
    /\ rotations' = Append(rotations, c)
    /\ UNCHANGED <<log, credits, pending, published, mode>>

\* protocol.md 5. Receipt is not the commit point. The input remains
\* bound to the receiving socket even if a replacement wins meanwhile.
Receive(key, base, kind) ==
    /\ Active /\ Rev < Limit /\ pending = <<>>
    /\ pending' = <<[key |-> key, expected |-> base, socket |-> Generation,
                     ending |-> kind # "move", isMove |-> kind # "resign"]>>
    /\ UNCHANGED <<log, credits, rotations, published, mode>>

Write ==
    /\ Active /\ Len(pending) = 1
    /\ LET m == pending[1] IN
       /\ m.socket = Generation
       /\ m.expected = Rev
       /\ \A i \in 1..Rev : log[i].key # m.key
       /\ log' = Append(log, m)
       /\ credits' = credits + (IF m.isMove THEN 1 ELSE 0)
    /\ pending' = <<>>
    /\ UNCHANGED <<rotations, published, mode>>

\* Retries, conflicts, rejects and cancelled work can all leave no effect.
Drop ==
    /\ Len(pending) = 1 /\ pending' = <<>>
    /\ UNCHANGED <<log, credits, rotations, published, mode>>

Publish ==
    /\ mode = "up" /\ published < Rev
    /\ published' = published + 1
    /\ UNCHANGED <<log, credits, rotations, pending, mode>>

\* protocol.md 6. An unclean restart of the authority closes live games.
\* Model one outage, without liveness assumptions about recovery.
Crash ==
    /\ mode = "up" /\ mode' = "down" /\ pending' = <<>>
    /\ UNCHANGED <<log, credits, rotations, published>>
Recover ==
    /\ mode = "down" /\ mode' = IF Terminal THEN "finished" ELSE "aborted"
    /\ UNCHANGED <<log, credits, rotations, pending, published>>

Next ==
    \/ \E key \in Keys, base \in (IF Faults THEN 0..Limit ELSE {Rev}),
          kind \in {"move","mate","resign"} : Receive(key, base, kind)
    \/ Write \/ Drop \/ Publish
    \/ /\ Faults
       /\ \/ \E c \in 0..Generation : Rotate(c)
          \/ Crash \/ Recover
    \/ UNCHANGED vars

Spec == Init /\ [][Next]_vars
Shape ==
    /\ Rev <= Limit /\ Generation <= 2 /\ Len(pending) <= 1
    /\ mode \in {"up", "down", "finished", "aborted"}
    /\ (mode # "up" => pending = <<>>)
CredentialOnce == \A i \in 1..Generation : rotations[i] = i - 1
SocketAtWrite == [][(Rev' > Rev => log'[Rev'].socket = Generation)]_vars
ExpectedBase == \A i \in 1..Rev : log[i].expected = i - 1
NoRepeat == Cardinality({log[i].key : i \in 1..Rev}) = Rev
IncrementOnce == credits = Cardinality({i \in 1..Rev : log[i].isMove})
ReplyIsDurable == published <= Rev
PrefixSurvives == [][(Rev' >= Rev /\ SubSeq(log', 1, Rev) = log)]_vars
RecoveryResult ==
    /\ (mode = "aborted" => ~Terminal)
    /\ (mode = "finished" => Terminal)
    /\ \A i \in 1..Rev : log[i].ending => i = Rev
=======================================================================
