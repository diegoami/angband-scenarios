# The Recall wait and the poison in your veins

Native C savefile scenario for [diegoami/neo-angband-tracker#661](https://github.com/diegoami/neo-angband-tracker/issues/661)
(slug `recallpoison-661`, source draft #672, evidence package #673): a
poisoned Borg can keep resting for a pending Word of Recall even when
the poison already in its system can kill it before Recall activates.
The borg keeps the poison timer only as a boolean, the rest-for-Recall
branch checks the square but never compares the timer with the hit
points, and the engine deals one point of poison damage per world turn
*before* the Recall countdown — every resting turn is a poison tick.
While fleeing (exactly the Recall-wait situation) the standing heal
cascade is skipped, so the rest branch won every turn: the recorded
native case died at 7 HP with nine Cure Critical Wounds potions and
Herbal Curing available.

The saves: a Human Warrior, level 20, depth 5, fixed low HP, an active
poison timer, a Word of Recall already counting down (`word_recall`
100 — long enough for the hunt to play out), and — where the mode has
one — a Cure Critical Wounds potion. The quiet modes stage an open lit
arena square (danger 0). The `hunted` mode stages the full recorded
shape interactively: a **hill giant** (strong melee **and** a boulder
it throws from range — a pure melee threat prices zero danger until it
is adjacent, and the borg just rests or stands its ground; the boulder
makes the danger real while the giant is still far away) seven grids
east in a lit corridor with an L-bend, and the borg has to **run**.
The giant is speed 110 — the borg's own pace, so it keeps pursuit but
never catches the runner. The observer loads the save through the
production loader, stages the fleeing goal after the arrival update
(the new-level reset wipes goal flags), and replays the production
`borg_caution()` decision, reading the keys it queues: `R 500` =
resting for Recall, `q <slot>` = quaffing the cure.

The pending poison is priced the way the engine ticks it: one damage
point per world turn, the timer decaying by `adj_con_fix(CON) + 1` per
turn (3 for this character), lift-off after `word_recall` (100) turns.

| Case | Situation | Base (574b618c3) | Fix (1128bd316) |
| --- | --- | --- | --- |
| `hunted` | 7 HP, pending poison 14, cure in reach, **hill giant throwing boulders down the corridor** | flees uncured — the heal cascade is skipped while fleeing, and the giant's boulder danger is priced too low to trigger a cure: the poison kills during the flight (fails) | **quaffs the cure mid-flight** (`q b`), `rested=0 cured=1` |
| `lethal-cure` | 7 HP, pending poison 14, cure in reach, quiet square | rests (fails) | quaffs the cure |
| `lethal-no-cure` | 7 HP, pending poison 14, nothing that cures | rests (fails) | no rest, presses nothing — the regular flows keep it moving |
| `boundary` | 8 HP, poison timed so the pending damage reaches 8 on the last tick before lift-off | rests (fails) — poison is processed before the Recall countdown | cures (`q b`), `rested=0` |
| `survivable` | 20 HP, pending poison 3 — cannot kill before lift-off | rests — the right call | identical log (control) |
| `unpoisoned` | 7 HP, no poison | rests | identical log (control) |

Measured state lines (same in both builds, per mode):
`STATE hp=7 poison=40 recall=100 decr=3 pending=14` for the lethal
modes, `pending=8` at the boundary, `pending=3` for the survivable
control — the flip is entirely in the decision.

Run it (see the creator's README for dependencies):

```sh
python3 ../angband-scenario-creator/scenario.py run recallpoison-661 --repo ../neo-angband-tracker --out out/recallpoison-661
```

Then play it:

```sh
python3 ../angband-scenario-creator/scenario.py play out/recallpoison-661 base lethal-cure
python3 ../angband-scenario-creator/scenario.py play out/recallpoison-661 fix  lethal-cure
```

**What interactive play shows.** The `hunted` save is the interactive
showpiece: the giant's boulder prices danger at range, so the borg
sets its own fleeing goal through the production think loop (no
staging trick) — and the heal cascade is skipped while fleeing,
exactly as the recorded death had it. Play it on both builds: the borg
runs west down the corridor with the boulders landing around it — and
with the poison still in its veins, the base borg never cures (the
fleeing state suppresses the heal cascade, and the boulder danger is
priced below the cure threshold at that range), so the poison kills it
during the flight. The fixed borg **quaffs the cure mid-flight** — its
corrected wait weighs the pending poison against the boulder danger
and takes the cure. After the corner, out of the giant's sight, the
quiet wait plays out: base rests and gambles, fix waits cured. The
quiet-square modes (the other cases) rest and heal identically in both
builds interactively: the fleeing precondition, not the savefile, is
what the flip hangs on.

`survivable` and `unpoisoned` rest in both builds in the matrix —
waiting behavior where waiting is safe is unchanged.

The decision to *start* Recall while poisoned is deliberately
unchanged: starting is safe once the waiting cures instead of resting,
because the borg keeps getting turns. The borg's damage-reduction state
is not credited — the pending poison is priced at one point per tick,
the conservative reading. Result `e1aa0b571a98` in
`out/recallpoison-661/result.json`.
