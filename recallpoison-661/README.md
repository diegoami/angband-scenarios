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
| `hunted` | 7 HP (small body), pending poison 100, **Neutralize Poison** as the only cure (no heal), **hill giant throwing boulders** on a loop corridor — the full recorded shape, executed turn by turn | its first decision under fire is flee-only — the cure comes one turn later, through emergency paths | **quaffs the cure at its first decision** (`q b`, turn 1, mid-flight) — cured under fire |
| `lethal-cure` | 7 HP, pending poison 14, cure in reach, quiet square | rests (fails) | quaffs the cure |
| `lethal-no-cure` | 7 HP, pending poison 14, nothing that cures | rests (fails) | no rest, presses nothing — the regular flows keep it moving |
| `boundary` | 8 HP, poison timed so the pending damage reaches 8 on the last tick before lift-off | rests (fails) — poison is processed before the Recall countdown | cures (`q b`), `rested=0` |
| `survivable` | 20 HP, pending poison 3 — cannot kill before lift-off | rests — the right call | identical log (control) |
| `unpoisoned` | 7 HP, no poison | rests | identical log (control) |

Measured state lines (same in both builds, per mode):
`STATE hp=7 poison=200 recall=100 decr=3 pending=67` for the hunt,
`pending=14` for the lethal quiet modes, `pending=8` at the boundary,
`pending=3` for the survivable control. In the executed hunt **both
builds survive** — the base finds its cure through emergency paths one
turn after the fix — and neither build ever rests while the poison is
active; the decision flip is pinned turn by turn.

Run it (see the creator's README for dependencies):

```sh
python3 ../angband-scenario-creator/scenario.py run recallpoison-661 --repo ../neo-angband-tracker --out out/recallpoison-661
```

Then play it:

```sh
python3 ../angband-scenario-creator/scenario.py play out/recallpoison-661 base lethal-cure
python3 ../angband-scenario-creator/scenario.py play out/recallpoison-661 fix  lethal-cure
```

**What interactive play shows.** The `hunted` save is the playable
chase: the giant's boulder prices danger at range, so the borg sets
its own fleeing goal and runs the loop with boulders landing behind
it — and the heal cascade is skipped while fleeing, exactly as the
recorded death had it. Both builds run the same chase and both find
their cure within two decisions: the fix at its **first** decision
under fire, the base one turn later through emergency paths. On this
engine's cadence (poison deals one damage per ten world turns, timer
decaying 3 per turn) neither body dies — the recorded D0017 death is
not reproducible at this pin with a cure in the pack, because the
fork's post-recording flee-healing already prevents it. The decision
flip itself is what the matrix pins: at the isolated first decision,
base flees uncured, fix cures.

**Staging notes for future hunts** (measured 2026-11-27, keep — these
are four full iterations of dead ends):

- A pure-melee hunter prices **zero danger at range**: the borg does
  not flee, it rests, lets the hunter walk up, and trades blows. The
  hunter needs a ranged attack (hill giant's boulder) for the flee to
  fire while it is still far away.
- A dead-end refuge corners the fleeing borg: the hunter (equal speed)
  walks around the bend and melees it. Measured: killed by a hill
  giant, turn 220, cure unused. The loop corridor removes the corner
  death — the chase can run forever.
- This engine's poison deals **1 damage per ten game turns**
  (`process_world` is gated `turn % 10`; a player turn ≈ 10 game
  ticks), so no poison timer can outrun regeneration: the recorded
  death does not reproduce mechanically at this pin. Confirmed
  identical between the base pin and current `angband/master`.
- With **any cure in the pack**, the base build's full think loop
  finds it by its second decision (its emergency paths — the
  flee-healing the fork added after the recording). Measured with both
  a Cure Critical and a Neutralize Poison, at two body sizes: cure at
  turn 1-2, both builds survive. The only reproducible difference is
  the first decision under fire: fix cures, base flees uncured — and
  on a 2 hp body with a Neutralize Poison and an adjacent slower
  golem, both builds then die to the golem's melee at the corner
  (measured: hp −7 and −3 at turn 7). The decision flip is the
  artifact; a live death is not, at this pin.

`survivable` and `unpoisoned` rest in both builds in the matrix —
waiting behavior where waiting is safe is unchanged.

The decision to *start* Recall while poisoned is deliberately
unchanged: starting is safe once the waiting cures instead of resting,
because the borg keeps getting turns. The borg's damage-reduction state
is not credited — the pending poison is priced at one point per tick,
the conservative reading. Result `9ce736389b9d` in
`out/recallpoison-661/result.json`.
