# The tracked speed and the timed monster

Native C savefile scenario for [diegoami/neo-angband-tracker#663](https://github.com/diegoami/neo-angband-tracker/issues/663)
(slug `killspeed-663`, source draft #674, evidence package #675): the
C tracker copies the monster's base `mspeed` into `kill->speed` on both
tracking paths, but the engine grants a hasted monster **+10** and
takes **2 × effect level** from a slowed one before giving it energy.
The tracked value is the energy input for the danger math
(`borg_danger`) and the left side of every `kill->speed > BI_SPEED`
retreat and chooser gate — so a visibly hasted pursuer outran the borg
sooner than the danger and retreat comparisons predicted, and the
borg's own Slow spell bought no credit. The recorded Rust case was a
shrieker hastening soldiers during a stair retreat.

The saves: a Human Warrior, level 20, depth 5 on an open lit arena,
and a wild dog (base speed 110, a real pursuer — the timed state must
mean something for a monster that can actually catch you) three grids
east, awake and out of melee reach. The timed state is applied through
the production `mon_inc_timed()` and persists in the savefile; the
per-instance speed is normalized to the race value so the numbers read
exactly like the data file. The observer loads the save through the
production loader and observes the dog with real production
`borg_update()` passes — the arrival pass is the first sighting
(new-record path), a later pass refreshes the existing record. The
expected net speed is computed from the live monster with the engine's
own formula, so nothing is hardcoded.

| Case | Situation | Base (574b618c3) | Fix (91285793b) |
| --- | --- | --- | --- |
| `hasted-new` | hasted on first sight | tracks 110 — wrong from birth; dog's own-grid danger 1 | tracks **120**; danger 2 |
| `hasted-refresh` | haste arrives after the first sighting | keeps 110 on the refresh path (fails) | tracks 120 on the existing-record path |
| `slowed` | slowed, one effect level | tracks 110 — the Slow spell bought no credit (fails) | tracks **106** |
| `persists-offscreen` | hasted, then out of sight | never had it (110; fails) | keeps the last observation **120** |
| `plain` | no timed effect (control) | tracks 110 | identical log (control) |

Measured state lines: `SPEED race=wild dog base=110 ... net=120
tracked=110/120` for the hasted cases, `net=106 tracked=110/106`
slowed; the own-grid danger moves with the tracked energy (1 at the
original's reading, 2 at the corrected one). The `persists-offscreen`
case takes the dog out of sight after the first sighting: the borg
cannot re-read a monster it cannot see, so the last defensible
observation must persist.

Run it (see the creator's README for dependencies):

```sh
python3 ../angband-scenario-creator/scenario.py run killspeed-663 --repo ../neo-angband-tracker --out out/killspeed-663
```

Then play the comparison:

```sh
python3 ../angband-scenario-creator/scenario.py play out/killspeed-663 base hasted-new
python3 ../angband-scenario-creator/scenario.py play out/killspeed-663 fix  hasted-new
```

Ctrl+Z arms the Borg (`y`), `x 1` single-steps. The headline observable
is the tracked speed in the logs (`SPEED ... tracked=`), which is the
input the danger and retreat gates consume; on the screen, watch the
borg treat a visibly-hasted dog that is closing on it as slower than
itself on the base.

The borg's speculative slow-spell modifier is untouched — the
correction tracks the observed timed state, which is the input that
modifier was missing. A haste applied entirely off-screen is not
observable and stays out of scope. Result `0aa3180133ef` in
`out/killspeed-663/result.json`.
