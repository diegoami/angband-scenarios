# Kill power and the 1-hp boundary

Native C savefile scenario for [diegoami/neo-angband-tracker#662](https://github.com/diegoami/neo-angband-tracker/issues/662)
(slug `killpower-662`, source draft #669, evidence package #668): both
monster-tracking paths routed the known true hp through a rounded
percentage and back, so a floating eye at 1 of its hit points was
tracked as **0 power** — no health worth attacking, attack cap 0 —
while the game keeps a monster alive at exactly 0 hp (its death test is
`hp < 0`).

The saves: an open lit arena, a Human Warrior wielding a wooden torch,
and one awake floating eye one grid east, visible in the save itself.
The eye's true hp is set by the mode before saving. The observer loads
each save through the production loader, activates the borg, and runs
two production `borg_update()` passes — the first creates the kill
record, the second refreshes it — then compares the tracked power with
the eye's true hp.

| Case | Saved hp | Base (574b618c3) | Fix (f87b535af) |
| --- | --- | --- | --- |
| `one` | 1 of the eye's hp | tracked power 0, attack cap 0 (scenario fails) | tracked power 1, cap 2 (passes) |
| `two` | 2 hp | tracked power 1 (fails) | tracked power 2, cap 4 |
| `full` | full health | tracked correctly | identical log (control) |
| `zero` | exactly 0, alive | tracked as 0 — faithful | identical log (control) |

The stock floating eye's maxhp is rolled per instance (12 in these
saves); the recorded Rust case's 1-of-9 eye fails the same way
(11% then 0).

Run it (see the creator's README for dependencies):

```sh
python3 ../angband-scenario-creator/scenario.py run killpower-662 \
  --repo ../neo-angband-tracker --out out/killpower-662
```

Watch `OUTCOME power_ok=` and `KILLINFO ... game_hp=... borg_power=...
attack_cap=...` in `logs/*-killpower-662-saveplay-*.log`: on the base
the wounded eye reads `borg_power=0` with `attack_cap=0` — no health
worth attacking — and on the fix the numbers match the game. The
`full` and `zero` logs are byte-identical between the builds.

Live play: the save has no real decision recorded; the tracking slip
shows in the borg's monster memory on the first turn. Load `one`, press
**Ctrl+Z**, then **x** and step — the borg prices the wounded eye as if
it had no hp.
