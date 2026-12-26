------------------------------ MODULE Trace -----------------------------
\* instrumentation-spec.md. A single ordered projection for one room.
EXTENDS Protocol, Json
CONSTANT JsonFile
Events == ndJsonDeserialize(JsonFile)
VARIABLE l

Dispatch(e) ==
    CASE e.name = "Claim" -> Claim(e.actor, e.valid)
      [] e.name = "Elapse" -> Elapse
      [] e.name = "ExpireInvite" -> ExpireInvite
      [] e.name = "Confirm" -> Confirm(e.actor, e.generation, e.matches)
      [] e.name = "Start" -> Start
      [] e.name = "Detach" -> Detach(e.actor, e.generation)
      [] e.name = "Resume" -> Resume(e.actor, e.valid)
      [] e.name = "Commit" -> Commit([actor |-> e.actor, op |-> e.op,
             generation |-> e.generation, room |-> e.room, revision |-> e.base])
      [] e.name = "Deadline" -> Deadline
      [] e.name = "Flag" -> Flag
      [] e.name = "Abort" -> Finish("aborted")
      [] e.name = "Deliver" -> Deliver(e.version)

\* The ready bits are latched when play starts. Project the decision
\* history as operation kinds, with no raw moves or persistent identifiers.
Observed ==
    [ticket |-> ticket, guest |-> guest, phase |-> phase, due |-> due,
     hostOnline |-> "host" \in online, guestOnline |-> guest \in online,
     hostReady |-> "host" \in ready, guestReady |-> guest \in ready,
     hostGen |-> epoch["host"], guestGen |-> IF guest = "none" THEN 0 ELSE epoch[guest],
     line |-> [i \in 1..Rev |-> history[i].op], seen |-> seen]

TraceInit == Init /\ l = 1
TraceNext ==
    /\ l <= Len(Events)
    /\ UNCHANGED lobbyDue
    /\ LET e == Events[l] IN
       IF e.applied THEN Dispatch(e)
       ELSE /\ ~ENABLED Dispatch(e)
            /\ UNCHANGED vars
    /\ l' = l + 1

ValidatePostState == IF l = 1 THEN TRUE ELSE Events[l-1].post = Observed
TraceSpec == TraceInit /\ [][TraceNext]_<<vars,l>> /\ WF_<<vars,l>>(TraceNext)
TraceMatched == <>(l > Len(Events))
========================================================================
