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

## The bounce: a death in the real game loop

`live-bounce` and `play-bounce` play the game's own command loop (no
staging after load). A level 1 Warrior with a torch stands at depth 5,
too deep, so the Borg climbs. The way to the up staircase is a dark
one-grid corridor holding an awake green worm mass (slow, breeds,
acid). A longer bypass runs above it.

```
#################
#...............#
#.#############.#
#@......1......<#
#################
```

The Borg walks east and meets the worm. It turns back toward the
bypass (cost 20). One step west, the worm is two grids away in the
dark, and the base Borg forgets it (`# Forgetting a monster 'green worm
mass'`). The short corridor costs 10 again, so it steps back east,
sees the worm, and turns back. It bounces between the same two grids
while the worms breed and crawl on it, until it dies. The fix keeps the
record, walks the bypass and takes the stairs.

| Case | Base | Fix |
| --- | --- | --- |
| `live-bounce` (loop reseeded, `LM_SEED`, default 1) | dies to the worms | takes the stairs |
| `live-bounce-lit` control: every floor grid lit | takes the stairs | same, byte-identical log |
| `play-bounce` (the save's own RNG, as a real game loads it) | dies to the worms | takes the stairs |

Seeds 1-30 of `live-bounce` with `LM_CLASS` set to Warrior, Mage or
Priest: the base dies in 29, 30 and 30 runs, the fix in none. In the
lit control neither build dies in any of the 90 runs. Save seeds 1-12
of `play-bounce` (`LM_SAVE_SEED`) all give base death and fix survival.
Recorded in the real `angband` binary with `scenario.py record`, the
base forgets the worm 26 times and dies; the fix leaves the level.

The `arena` save builds its level from `LM_MAP` (rows split by `/`;
`#` granite, `.` floor, `<` `>` stairs, `@` the player, `1`..`9` the
races in `LM_MON1`..`LM_MON9`), memorized whole, with `LM_CLASS`,
`LM_CLEVEL`, `LM_DEPTH`, `LM_ITEMS` (`Name:count,...`), `LM_SLEEP` and
`LM_GLOW`. The bounce modes set these defaults only where they are
unset, so a sweep can vary them.

What it took: in the first live attempts the Borg never stood two grids
from a monster it had seen. The monster walked up to it, or the Borg
walked into it in the dark, so both builds saw it adjacent and behaved
the same. The bounce needs a slow monster that stays put, and a second
route whose cost the forgotten monster flips.

[Tracker issue #644](https://github.com/diegoami/neo-angband-tracker/issues/644) ·
[Original fixture and live-play notes](https://github.com/diegoami/neo-angband-tracker/blob/412446a7ff89fc3acdd13144dfe27793b4e86528/docs/audit/c-reports/lightmap-644/save-demo/README.md)

`tools/bounce-gif.py TAKES OUT.gif` renders the two `play-bounce`
recordings (`scenario.py record ... base|fix play-bounce`) side by side
as an animated GIF, one frame per player turn, from the takes
directory `out/<run>/recording/takes`.
