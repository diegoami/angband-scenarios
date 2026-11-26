# Light map and monster memory

The corridor is dark and a torch lights only the adjacent grid. The
`retreat` and `worm` saves put an awake ant or white worm mass two squares
east, outside the torchlight. The observer steps east, lets the Borg record
the monster, then steps west and runs the production observation pass.
The `stay` control starts with the ant adjacent and visible.

In `lure`, a level 1 Druid has a whip, 12 HP and a recall scroll. A kobold
waits to the west, and a white worm mass blocks the corridor east toward
the stairs. The observer has the Borg register the kobold and worm before
moving back out of torch range, then calls `borg_think()`.

| Case | Base | Fix |
| --- | --- | --- |
| `retreat` and `worm` | Forgets the monster in the dark | Keeps the record |
| `lure` | Keeps only the kobold, prices the worm's grid at 0 danger, and steps east | Keeps both records, prices the worm's grid at 35 danger, and chooses recall |
| `stay` | Keeps the visible ant | Same, byte-identical log |

In live play the Borg has to observe the monster while it is lit. For
example, put the monster in your torchlight and let the Borg take a turn
with **Ctrl+Z**, **x**, **1** so it records the monster. After it retreats
out of torch range, look for the base's `Forgetting a monster` note.
The observer controls the reveal and retreat sequence for a repeatable
comparison at the same point in both builds.

[Tracker issue #644](https://github.com/diegoami/neo-angband-tracker/issues/644) ·
[Original fixture and live-play notes](https://github.com/diegoami/neo-angband-tracker/blob/412446a7ff89fc3acdd13144dfe27793b4e86528/docs/audit/c-reports/lightmap-644/save-demo/README.md)
