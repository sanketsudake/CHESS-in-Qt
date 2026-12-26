# Real action coverage

The seven offscreen executions contain 32 events including seven initial states.
All eleven base action names occur in real callbacks.
A trace exercises one path through an action, without implying coverage of every guard.

| Stream | Observed actions after Start |
|---|---|
| history | Open, Timeout, Rematch, Accept |
| clock | Play, Spend, Paste, Open, Accept |
| control | Play, Spend, New, Open, Accept |
| review | Play, Timeout, Review, Forward |
| import | Timeout |
| same | Open, Accept |
| edit | Play, Timeout, Review, Edit |

The archive is read from disk after each event.
Trace validation compares every field of the projected state, including both live and saved clock classes.
Exact milliseconds and the completed-game count feed the reproduction checks.
The pending choice is sampled when the dialog appears, before any timeout.
There is no instrumentation inside a worker thread.
No trace covers a simultaneous AI move, a second expiry or a failed disk write.
