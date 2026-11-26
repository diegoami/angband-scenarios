# Speed model under timed effects

Native C savefile scenario for [diegoami/neo-angband-tracker#648](https://github.com/diegoami/neo-angband-tracker/issues/648)
(slug `speedmodel-648`, source draft #665, evidence package #664): the
borg's speed model added +10 for haste or sprint and *otherwise* +5 for
terror, and never applied the slow penalty; the game adds +10
haste/sprint, −10 slow and +10 terror, independently. A slowed
character is planned at full speed (energy 10 per turn budgeted where
the game grants 5), a terrified one at half the bonus, and haste plus
terror loses the terror bonus.

The saves: an open lit arena, a Human Warrior wielding a wooden torch,
with the mode's timed effect set through the game's own
`player_set_timed()` before saving — the timers ride in the savefile.
The observer loads each save through the production loader (PU_BONUS
recomputes the game's speed from the saved timers), activates the borg,
runs one production `borg_update()`, then one production
`borg_notice()` and compares the model with `player->state.speed`.

| Case | Timers | Game speed | Base (574b618c3) | Fix (4a2f98f68) |
| --- | --- | --- | --- | --- |
| `slow` | Slow | 100 | model 110 (scenario fails; energy 10 vs 5) | model 100 (passes) |
| `terror` | Terror | 120 | model 115 | model 120 |
| `fast-terror` | Haste + Terror | 130 | model 120 | model 130 |
| `none` | none | 110 | model 110 | identical log (control) |
| `fast` | Haste | 120 | model 120 | identical log (control) |

Run it (see the creator's README for dependencies):

```sh
python3 ../angband-scenario-creator/scenario.py run speedmodel-648 \
  --repo ../neo-angband-tracker --out out/speedmodel-648
```

Watch `OUTCOME speed_ok=` and `ENERGYINFO` in
`logs/*-speedmodel-648-saveplay-*.log`: on the base the slowed save
reads `borg_speed=110 engine_speed=100` with `borg_energy=10
engine_energy=5`, and on the fix the model matches the game. The `none`
and `fast` logs are byte-identical between the builds.

Live play: load `slow`, press **Ctrl+Z**, then **x** and step — every
monster-speed comparison (approach, wait, retreat) runs against a model
that says the slowed character is as fast as it was before the potion
wore off.
