# Real action coverage

The nine offscreen executions contain 39 events including nine initial states.
All thirteen base action names occur in real callbacks.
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
| replay | Play, Timeout, Review, Replay |
| deadline | PasteAtExpiry |

The archive is read from disk after each event.
Trace validation compares every field of the projected state, including both live and saved clock classes.
TLC compares the completed-game count with the original game’s end state.
The application tests also check exact milliseconds.
The pending choice is sampled when the dialog appears, before any timeout.
There is no instrumentation inside a worker thread.
No trace covers a simultaneous AI move, a second expiry or a failed disk write.
The failed-save probe checks a real archive write failure separately.
