# Angband Scenarios

Synthetic savefile scenarios for native C Angband. Each directory contains
a save generator, a Borg observer, a manifest with pinned builds and expected
outcomes, and live-play notes.

| Scenario | Before and after | Control |
| --- | --- | --- |
| [Flow kill and corridors](flowkillhall-98/README.md) | The base skips a valid target and leaves a corridor to chase a pack monster. The fix hunts the correct target and stays in the corridor. | Reverse the ant order or move the dog into the corridor. |
| [Light map and monster memory](lightmap-644/README.md) | The base forgets a monster just beyond torchlight and steps toward it in the lure. The fix remembers it and chooses recall. | Keep the ant inside the torchlight. |
| [Kill power and the 1-hp boundary](killpower-662/README.md) | The base tracks a living eye at 1 hp as 0 power (attack cap 0) and 2 hp as 1. The fix tracks the true hp. | Full health; and exactly 0 hp while alive. |
| [Speed model under timed effects](speedmodel-648/README.md) | The base plans a slowed character at full speed (energy 10 vs 5), terror at half bonus, haste+terror without terror. The fix matches the game. | No timed effect; haste only. |
| [Worn stat curses](statcurse-645/README.md) | The base derives STR 38 and carry 2400 for weakness gloves where the game gives 10 and 1200; sickliness likewise. The fix matches the game. | Uncursed gloves. |
| [Monster Haste and Slow](killspeed-663/README.md) | The draft tracks changes to monster speed and danger. | Repeat the encounter with an unhasted monster. |
| [Poison during Recall](recallpoison-661/README.md) | The base keeps resting when poison can kill the Borg before Recall. | Use survivable poison or remove the poison. |

## Run a scenario

With sibling checkouts of the creator and the tracker, run from this
repository:

```sh
python3 ../angband-scenario-creator/scenario.py run lightmap-644 \
  --repo ../neo-angband-tracker --out out/lightmap-644

python3 ../angband-scenario-creator/scenario.py play out/lightmap-644 base lure
python3 ../angband-scenario-creator/scenario.py play out/lightmap-644 fix lure
```

The tracker checkout must contain the Git objects named in the manifest.
See `README.md` in `angband-scenario-creator` for dependencies, fetch
commands and the authoring procedure. Add new bug-specific packages here
and keep their canonical issue links in the manifests.
