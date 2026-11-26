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

| Case | Situation | Base (574b618c3) | Fix (f87b535af) |
| --- | --- | --- | --- |
| `cross` | mage travelling east, eye at 1 hp beside the path | walks the whole crossing — `6 6 6 6 6`, reaches the eye's grid, `cast=0`: **the shot never fires** (cap 0) | stops at x=11 and **casts** `*p366665maa5` (`cast=1`) — the eye dies on her route |
| `cross-full` | mage travelling east, eye at full health | casts `*p366665maa5` at the same step | identical log (control) |
| `shoot` | mage, eye at 1 hp, three grids east | finds nothing worth casting — `acted=0 keys=0`, `cast_spell=0` | fires Magic Missile `*p6665maa5`, `cast_spell=1`, cap 2 |
| `shoot-full` | mage, eye at full health | fires the same shot | identical log (control) |
| `one` | warrior, eye at 1 hp | tracked power 0, cap 0 (fails) | power 1, cap 2 |
| `two` | warrior, eye at 2 hp | tracked power 1 (fails) | power 2, cap 4 |
| `full` | warrior, full health | tracked correctly | identical log (control) |
| `zero` | warrior, exactly 0 hp alive | tracked as 0 — the faithful reading | identical log (control) |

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
`shoot-full`, `full` and `zero` logs are byte-identical between the
builds.

Watch `TURN` and `OUTCOME` in `logs/observe-*-cross.log`: on the base
the mage walks the whole crossing (`6 6 6 6 6`, `OUTCOME crossed=1
cast=0`) and passes the eye within gaze range without firing; on the
fix the same bytes stop her at x=11 for the cast (`*p366665maa5`,
`OUTCOME crossed=0 cast=1`). The `shoot` pair shows the same decision
in isolation, and the `shoot-full`, `full` and `zero` logs are
byte-identical between the builds.

Live play: load `cross`, press **Ctrl+Z**, confirm the borg warning,
then **z** — on the fix the mage opens with Magic Missile at the wounded
eye as soon as it is on her route; on the base she walks straight past
it, and the gaze lands.
