----------------------------- MODULE Trace ------------------------------
EXTENDS base, Json, Sequences
CONSTANT JsonFile
Events == ndJsonDeserialize(JsonFile)
VARIABLE l
ValidatePostState(i) ==
    /\ Events[i].tag = "trace"
    /\ Events[i].event.nid = "gui"
    /\ Events[i].event.state = Observed
    \* Training.cpp:statistics must count the original game exactly once,
    \* including the save between expiry and the next timer callback.
    /\ Events[i].event.completed = (IF ended THEN 1 ELSE 0)
TraceInit ==
    /\ Init /\ l = 1
    /\ Len(Events) > 1 /\ Events[1].event.name = "Start"
    /\ ValidatePostState(1)
TraceNext ==
    /\ l < Len(Events)
    /\ LET a == Events[l+1].event.name IN a \in Names /\ Step(a)
    /\ l' = l + 1
    /\ ValidatePostState(l)'
TraceSpec == TraceInit /\ [][TraceNext]_<<vars, l>> /\ WF_<<vars, l>>(TraceNext)
TraceMatched == <>(l = Len(Events))
=========================================================================
