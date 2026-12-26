# Model coverage

Every configuration checks TypeOK, CursorOK, ArchivePly and ReviewUntimed.
MC.cfg uses no flag falls.
The following configurations enable separate safety properties.
The real event sequences include a control for the switch path.

| Scenario | Actions of interest | Configuration | Property |
|---|---|---|---|
| History | Open, Timeout, Rematch, Accept | MC_hunt_history.cfg | FinalIsDurable |
| Clock | Spend, Paste or New, Open, Accept | MC_hunt_clock.cfg | NoTimeRefund |
| Review | Play, Timeout, Review, Forward or Replay | MC_hunt_review.cfg | ReviewKeepsResult |
| Import | Timeout before Play | MC_hunt_import.cfg | FinishedReopens |

UpdateFull.cfg checks all safety properties over MCNext.
Update.cfg calls the same bounded actions grouped by their role in this change.
The added properties are RematchSurvives, SwitchDebited and EditDropsResult.
The same and edit traces cover the active game selection and an alternative first move.
Replay follows the recorded line when the player repeats the first move.
PasteAtExpiry consumes the single expiry budget and sets the saved clock to flag.
The trace check compares the game count with the independent ended flag at each event.
No action is omitted, so no environment assumptions are needed beyond the model bounds.

No application liveness claims are made.
The additional rule and UI probes are outside the model.
