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

The saves: a Human Warrior, level 20, depth 5, alone on a quiet lit
arena square (danger 0), a wooden torch, a fixed low HP, an active
poison timer, `word_recall` 20, and — where the mode has one — a Cure
Critical Wounds potion. The observer loads the save through the
production loader, stages the fleeing goal after the arrival update
(the new-level reset wipes goal flags), and replays the production
`borg_caution()` decision, reading the keys it queues: `R 500` =
resting for Recall, `q <slot>` = quaffing the cure.

The pending poison is priced the way the engine ticks it: one damage
point per world turn, the timer decaying by `adj_con_fix(CON) + 1` per
turn (3 for this character), lift-off after `word_recall` (20) turns.

| Case | Situation | Base (574b618c3) | Fix (1128bd316) |
| --- | --- | --- | --- |
| `lethal-cure` | 7 HP, pending poison 14, cure in reach — the recorded shape | rests `R 500` — a poison tick every turn, dead before lift-off (fails) | **quaffs the cure** (`q b`), `rested=0 cured=1` |
| `lethal-no-cure` | 7 HP, pending poison 14, nothing that cures | rests (fails) | no rest, presses nothing — the regular flows keep it moving |
| `boundary` | 8 HP, poison timed so the pending damage reaches 8 on the last tick before lift-off | rests (fails) — poison is processed before the Recall countdown | cures (`q b`), `rested=0` |
| `survivable` | 20 HP, pending poison 3 — cannot kill before lift-off | rests — the right call | identical log (control) |
| `unpoisoned` | 7 HP, no poison | rests | identical log (control) |

Measured state lines (same in both builds, per mode):
`STATE hp=7 poison=40 recall=20 decr=3 pending=14` for the lethal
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

**What interactive play shows — and what it does not.** The recorded
death happened while the borg was *fleeing the level*: that is the
state in which `borg_caution()` skips the standing heal cascade and
reaches the rest-for-Recall branch. `goal.fleeing` is runtime borg
state and is not saved in the savefile, so interactive play — the real
game loop, nothing staged — takes the non-fleeing path on **both**
builds: the heal cascade fires first (the borg drinks its healing
potions, the Cure Critical clears the poison, Recall lifts off). That
is correct behaviour, and it is why the borg survives interactive play
of this save on either build. The decision flip lives in the matrix:
`scenario.py run` uses the saveplay observer, which stages the fleeing
goal after the arrival update exactly as the recorded death had it,
and its logs pin the flip — base `DECISION caution=1 keys=R500<Enter>`
(resting into a poison that kills before lift-off) vs fix
`DECISION caution=1 keys=qb` (curing instead). `survivable` and
`unpoisoned` rest in both builds in the matrix — waiting behavior
where waiting is safe is unchanged.

The decision to *start* Recall while poisoned is deliberately
unchanged: starting is safe once the waiting cures instead of resting,
because the borg keeps getting turns. The borg's damage-reduction state
is not credited — the pending poison is priced at one point per tick,
the conservative reading. Result `1867d946ae3e` in
`out/recallpoison-661/result.json`.
