------------------------------ MODULE MC --------------------------------
EXTENDS base
CONSTANT MaxFlags
VARIABLE flags
MCInit == Init /\ flags = 0
MCStep(a) ==
    /\ IF a \in {"Timeout","PasteAtExpiry"} THEN flags < MaxFlags ELSE TRUE
    /\ Step(a)
    /\ flags' = IF a \in {"Timeout","PasteAtExpiry"} THEN flags + 1 ELSE flags
MCNext == \E a \in Names : MCStep(a)
MCSpec == MCInit /\ [][MCNext]_<<vars, flags>>
=========================================================================
