# Kill power and the 1-hp boundary

Native C savefile scenario for [diegoami/neo-angband-tracker#662](https://github.com/diegoami/neo-angband-tracker/issues/662)
(slug `killpower-662`, source draft #669, evidence package #668): both
monster-tracking paths routed the known true hp through a rounded
percentage and back, so a floating eye at 1 of its hit points was
tracked as **0 power** — no health worth attacking, attack cap 0 —
while the game keeps a monster alive at exactly 0 hp (its death test is
`hp < 0`).

The saves: an open lit arena, and one awake floating eye whose true hp
is set by the mode before saving. The cases come in three families.
The **corridor crossing** (`cross`, `cross-full`) is the recorded
situation: a level-1 mage with her spellbook and mana, on a lit
corridor whose dark continuation east is the only thing left to
explore, and the wounded eye in a lit pocket beside the path — right
where she has to pass. The observer runs real per-turn `borg_think()`
decisions and follows the chosen movement, so the world advances the
way it does in play. The **attack decision** (`shoot`, `shoot-full`)
stands three grids east of a level-1 mage and runs the production
attack chooser (`borg_attack()`, acting mode) with the drained key
sequence. The **tracked model** (`one`, `two`, `full`, `zero`) is a
Warrior one grid from the eye under two production `borg_update()`
passes, so both tracking paths run.

| Case | Situation | Base (574b618c3) | Fix (d13398c3f) |
| --- | --- | --- | --- |
| `cross` | mage travelling east, eye at 1 hp beside the path | walks the whole crossing — `6 6 6 6 6`, reaches the eye's grid, `cast=0`: **the shot never fires** (cap 0) | stops at x=11 and **casts** `*p366665maa5` (`cast=1`) — the eye dies on her route |
| `cross-full` | mage travelling east, eye at full health | casts `*p366665maa5` at the same step | identical log (control) |
| `shoot` | mage, eye at 1 hp, three grids east | finds nothing worth casting — `acted=0 keys=0`, `cast_spell=0` | fires Magic Missile `*p6665maa5`, `cast_spell=1`, cap 2 |
| `shoot-full` | mage, eye at full health | fires the same shot | identical log (control) |
| `one` | warrior, eye at 1 hp (bar: 1 star) | tracked power 0, cap 0 (fails) | power 1, cap 2 |
| `two` | warrior, eye at 2 hp (bar: 2 stars) | tracked power 1 (fails) | power 2, cap 4 |
| `full` | warrior, full health | tracked correctly | identical log (control) |
| `zero` | warrior, exactly 0 hp alive (bar: 1 star) | tracked as 0 (fails) | power 1, the bar reading |

A third build, **zero** (`446ddac23`, on top of the fix), caps attack
damage at twice *at least 1* (a monster at 0 hp is alive) and counts a
bolt as a kill only when its damage exceeds the power, as melee already
does. It is byte-identical to the fix on every case above, and adds:

| Case | Situation | Base | Fix (d13398c3f) | Zero (446ddac23) |
| --- | --- | --- | --- | --- |
| `live-cross` | the crossing in the **real game loop** (eye at 1 of 13 hp; seed 4) | walks next to the eye; paralysed by its gaze chain and **killed by the floating eye** | casts from x=11, never gazed | same as the fix (identical log) |
| `live-cross-hp0` | the same, a 9-hp eye at **0 hp** (bar 10% → power 0) | killed by the floating eye | **killed by the floating eye** (power still 0) | casts from x=11, never gazed |
| `shoot-hp0` | the shot, 9-hp eye at 0 hp | no shot | no shot | fires `*p6665maa5` |
| `live-cross-full` | real loop, eye at full health | two missiles kill it | same | same (identical to the fix) |
| `play-cross` | the `live-cross` save, saved with the RNG state the **real game** dies from (seed 4 before saving) | observer: same as `live-cross`; real game: **killed by the floating eye** at game turn 238 | casts, never gazed | same as the fix |

**Why the base walks past (measured, `DANGER`/`NOTE` lines in
`observe-*-cross.log`).** The danger is not the problem: the eye's share
of danger next to it is 366 (grid 400) against `avoidance` 10 in both
builds. The motive is the up staircase at the corridor's east end: a
level-1 mage at depth 5 is too deep (`# Needing to get back on correct
depth`, `# Climbing (too deep: Clevel < depth)`), and the stairs lie in
the unlit part, so she flows toward the dark grids that lead to them.
Power 0 makes every *ranged* attack worth 0 — the cap
`power * 2` runs before the danger bonus is added, and the bolt scorer
returns at `d <= 0`. At x=14, with the danger grid ahead and no attack, it boosts
bravery (`# Boosting bravery (3) from 10 to 30000!`) and steps in. Next
to the eye it reads Word of Recall, then melees: the mage melee
penalty `dam * 8 / 10 + 1` runs after the cap, so melee scores 1 even at
power 0 — the only attack left to it is the one inside gaze range.

**Why it dies.** The gaze (`blow:GAZE:PARALYZE`) has no damage dice, but
`melee_effect_handler_PARALYZE()` (`mon-blows.c`) deals at least 1 damage
to an already-paralysed player ("Prevent perma-paralysis via damage"),
so a chain of gazes takes the 10-hp mage down one point at a time.

**Seed sweep (`KP_SEED=1..30`, 2026-11-28).** `live-cross`: base 5/30
deaths and gazed on every seed; fix and zero 0/30, never gazed.
`live-cross-hp0`: base 3/30, fix 3/30, zero 0/30 (never gazed). Seed 4
dies on base in both cases and on the fix in hp0, so the manifest pins
it. Result `83079d71cae8` in `out/killpower-662-final/result.json`
(45 observations, 16 byte-identical comparisons).

**Staging notes** (measured 2026-11-28):
- The staged `cross` loop moves the player with `player_place()`, so the
  eye never acts there; only `live-cross` shows the gaze. Load
  `pref.prf` in the live loop or the borg cannot walk.
- Power 0 needs a bar estimate below 1: with the fix that is a monster
  under 10 max hp at under 10% (the hp0 modes force `maxhp = 9`).
- A full-health live run is not byte-identical between base and fix:
  after the first missile the two estimates of the wounded eye differ
  (4 vs 5 hp), which is the change itself.

The recorded game behind this (a Rust-port recording, quoted on the
issue): the wounded eye sat beside a pathway the borg had to cross; the
killing shot scored zero, so the borg declined to spend it, walked past
the eye within gaze range, and was paralysed to death. The `cross`
cases now reproduce that decision natively, end to end: same savefile,
base walks past without firing, fix stops and fires. (One measured
difference from the recording: with a *fear* motive — a scary monster
in a dark room — the C borg suppresses attacks entirely and both builds
walk past, so the corridor uses exploration as the travel motive
instead.)

Run it (see the creator's README for dependencies):

```sh
python3 ../angband-scenario-creator/scenario.py run killpower-662 \
  --repo ../neo-angband-tracker --out out/killpower-662
```

Watch `DECISION` and `KILLINFO ... borg_power=... attack_cap=...` in
`logs/observe-*-shoot.log`: on the base the wounded eye reads
`acted=0 keys=0` with `cast_spell=0` — the mage has mana, line of
sight, and a spell that always hits, and nothing is worth casting at
zero damage — while on the fix the same bytes produce the cast
(`*p6665maa5`). The
`shoot-full` and `full` logs are byte-identical between the builds.

Watch `TURN` and `OUTCOME` in `logs/observe-*-cross.log`: on the base
the mage walks the whole crossing (`6 6 6 6 6`, `OUTCOME crossed=1
cast=0`) and passes the eye within gaze range without firing; on the
fix the same bytes stop her at x=11 for the cast (`*p366665maa5`,
`OUTCOME crossed=0 cast=1`). The `shoot` pair shows the same decision
in isolation, and the `shoot-full`, `full` and `cross-full` logs are
byte-identical between the builds.

**The contract (since d13398c3f).** Following review on
angband/angband#6862, the fix estimates health from what a player can
see: the percentage rounded the way the game draws the health bar
(`ui-display.c`, one star per tenth, at least one). The observer
derives that bar reading independently from the game's star formula
(`bar_power`) and requires the tracked power to equal it and never be
below the true hp, on both tracking paths. The bar always lies at or
above the true percentage, so the estimate cannot read a living
monster as 0 while it has 10+ max hp. Result `0fd586b713c6` in
`out/killpower-662-bar/result.json`; the earlier true-hp fix
(`f87b535af`, result `37f03c965757`) is the first commit of the same
branch.

Live play: load `cross`, press **Ctrl+Z**, confirm the borg warning,
then **z** — on the fix the mage opens with Magic Missile at the wounded
eye as soon as it is on her route; on the base she walks straight past
it, and the gaze lands.

## Play and record the death in the real game

The savefile stores the RNG state, so a game loaded from a save plays the
same way every time. `live-cross` loaded in the real game happens to be a
survival (the observer pins its own seed instead); `play-cross` is the
same save, reseeded before saving (`KP_SAVE_SEED`, sweep 2026-11-28:
the real base game died for 6 of seeds 1-30), so the real game plays out
the death:

```sh
python3 ../angband-scenario-creator/scenario.py play out/killpower-662-final base play-cross
python3 ../angband-scenario-creator/scenario.py play out/killpower-662-final fix  play-cross
```

Ctrl+Z, confirm both warnings, `y`, then `z`. Base: the mage heads east
for the up stairs, never casts, reads Recall next to the eye and is
paralysed to death (turn 238). Fix: Magic Missile at turn 41, never
gazed. The same save on upstream master `c14fa18b0` (2026-11-28) dies the
same way at turn 238.

Recorded with angband-recorder (screens, messages and keys of each take):

```sh
python3 ../angband-scenario-creator/scenario.py record out/killpower-662-final base play-cross \
  --repo ../neo-angband-tracker --recorder ../angband-recorder
```

## Trace the attack choice with gdb

`trace/` runs a save in the real game under gdb (a Debug build with the
Borg and the test frontend, e.g. upstream master in `~/angband-vanilla`):

```sh
GAME=~/angband-vanilla/build/game killpower-662/trace/trace.sh \
  out/killpower-662-final/generated/save/killpower662-play-cross.sav           # -> trace.log
GAME=~/angband-vanilla/build/game killpower-662/trace/trace.sh \
  out/killpower-662-final/generated/save/killpower662-play-cross.sav \
  killpower-662/trace/note-stack.gdb note-stack.log                             # call stacks
```

`trace-attack.gdb` prints, on every Borg turn, the damage cap in
`borg_launch_damage_one()` with `kill->power`, the bolt's damage at the
`d <= 0` early return, each attack type's score in `borg_attack()` and
the best score. On master `c14fa18b0` the base reads `cap=0` → `d=0` →
Magic Missile `-1` (no target worth it, `borg_launch_bolt()`'s initial
`b_n`) → best `0` on every turn of the walk; next to the regenerated eye
(power 2) the missile scores 374 and melee 601 wins. `note-stack.gdb`
prints the call stack of chosen Borg notes (`$_regex` matches from the
start of the text, so keep the leading `# `).

`check-missile.gdb` stops instead of printing, like a debugger session:
at the cap for Magic Missile against the eye, it checks `kill->power` 0
and `dam` 7 (true hp 1), steps over the cap (`dam` 0), finishes the
function (returns 0), continues to the bolt's `d <= 0` return and to
`borg_attack()` giving up (best score 0, attack -1), then prints up to
nine more `borg_attack()` decisions and quits. On master `c14fa18b0` it
stops at game turn 41 with the mage at (11,12), the turn and grid where
the fix casts; every decision of the walk (turns 41-81, four of them at
turn 81 while bravery is boosted) scores 0 with eye power 0; the ninth,
at turn 201 next to the regenerated eye (power 2), is melee at 601, the
last before the paralysis chain. Run it with
`trace.sh SAVE killpower-662/trace/check-missile.gdb check.log`.

## High max hp at 1 hp: a baby blue dragon

`dragon-awake` / `dragon-sleep`: a baby blue dragon (maxhp 102 in the
save) at 1 hp, three grids east of the level-1 mage, awake or asleep
(sleep timer 100). Production `borg_attack()`, acting mode.

| Case | Base | Fix (d13398c3f) | Zero (446ddac23) |
| --- | --- | --- | --- |
| `dragon-awake` | power 0 (`pct` 1, 102*1/100 = 0): no shot | power 10: casts `*p6665maa5` | same as the fix |
| `dragon-sleep` | power 0: no shot | power 10: no shot | same as the fix |

gdb on the observers (`dragon-sleep`): base stops at the `d <= 0` return
(`d=0 power=0`); fix and zero pass it (`d=7 power=10`) and return -999 at
the sleeping-monster test (`awake=0`, danger 20 > half avoidance 5, `d`
7 not above power 10). The base misses any monster over 100 max hp at
1 hp the same way it misses the small eye; with the health-bar estimate
the borg shoots the awake dragon and, reading 10% as up to 10 hp, does
not risk waking the sleeping one with a 7-damage shot.
