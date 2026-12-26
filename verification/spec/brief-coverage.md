# Model coverage

Every configuration checks TypeOK, CursorOK, ArchivePly and ReviewUntimed.
MC.cfg uses no flag falls.
The following configurations enable separate safety properties.
The real event sequences include a control for the switch path.

| Scenario | Actions of interest | Configuration | Property |
|---|---|---|---|
| History | Open, Timeout, Rematch, Accept | MC_hunt_history.cfg | FinalIsDurable |
| Clock | Spend, Paste or New, Open, Accept | MC_hunt_clock.cfg | NoTimeRefund |
| Review | Play, Timeout, Review, Forward | MC_hunt_review.cfg | ReviewKeepsResult |
| Import | Timeout before Play | MC_hunt_import.cfg | FinishedReopens |

No liveness claims are made.
The additional rule and UI probes are outside the model.
