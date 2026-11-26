# Kill power and the 1-hp boundary

Native C savefile scenario for [diegoami/neo-angband-tracker#662](https://github.com/diegoami/neo-angband-tracker/issues/662)
(slug `killpower-662`, source draft #669, evidence package #668): both
monster-tracking paths routed the known true hp through a rounded
percentage and back, so a floating eye at 1 of its hit points was
tracked as **0 power** — no health worth attacking, attack cap 0 —
while the game keeps a monster alive at exactly 0 hp (its death test is
`hp < 0`).

The saves: an open lit arena, and one awake floating eye whose true hp
is set by the mode before saving. Half the cases are the **tracked
model** (a Warrior, one grid from the eye, two production
`borg_update()` passes so both tracking paths run); two cases are the
**decision**: a level-1 mage with her spellbook and the mana to cast,
the eye three grids east — out of melee reach, so the only way to act
on it is the ranged attack — and the production attack chooser
(`borg_attack()`, acting mode) runs with the drained key sequence in
the log.

| Case | Situation | Base (574b618c3) | Fix (f87b535af) |
| --- | --- | --- | --- |
| `shoot` | mage, eye at 1 hp, three grids east | **the shot never fires** — the chooser's only answer is `+6` (shove east), `cast_spell=0` | fires Magic Missile — `*p65maa5`, `cast_spell=1`, cap 2 |
| `shoot-full` | mage, eye at full health | fires the same shot | identical log (control) |
| `one` | warrior, eye at 1 hp | tracked power 0, cap 0 (fails) | power 1, cap 2 |
| `two` | warrior, eye at 2 hp | tracked power 1 (fails) | power 2, cap 4 |
| `full` | warrior, full health | tracked correctly | identical log (control) |
| `zero` | warrior, exactly 0 hp alive | tracked as 0 — the faithful reading | identical log (control) |

The recorded game behind this (a Rust-port recording, quoted on the
issue): the wounded eye sat beside a pathway the borg had to cross; the
killing shot scored zero, so the borg declined to spend it, walked past
the eye within gaze range, and was paralysed to death. This scenario
measures the first link of that chain natively — the shot the base borg
declines to fire — and the tracked model behind it; the full
corridor-crossing death itself is not replayed here.

Run it (see the creator's README for dependencies):

```sh
python3 ../angband-scenario-creator/scenario.py run killpower-662 \
  --repo ../neo-angband-tracker --out out/killpower-662
```

Watch `DECISION` and `KILLINFO ... borg_power=... attack_cap=...` in
`logs/observe-*-shoot.log`: on the base the wounded eye reads
`sequence=+6` with `cast_spell=0` — the mage has mana, line of sight,
and a spell that always hits, and her only answer is to shove east —
while on the fix the same bytes produce the cast (`*p65maa5`). The
`shoot-full`, `full` and `zero` logs are byte-identical between the
builds.

Live play: load `shoot`, press **Ctrl+Z**, confirm the borg warning,
then **z** — on the fix the mage opens with Magic Missile at the eye;
on the base she stands and stares at a monster she believes has no
health worth attacking.
