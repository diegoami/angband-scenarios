# Worn stat curses and the derived stats

Native C savefile scenario for [diegoami/neo-angband-tracker#645](https://github.com/diegoami/neo-angband-tracker/issues/645)
(slug `statcurse-645`, source draft #667, evidence package #666): the
borg's equipment scan skips known-cursed non-artifact items entirely,
so the four stat-curse traits are never recorded for ordinary cursed
gear, and the penalties it did apply went to current-stat traits that
the effective-stat pass overwrites with the game's base stat. The game
adds a curse's own modifiers into its equipment total, so a Borg
wearing weakness gloves believes it has STR 38 and a carry allowance of
2400 where the game gives STR 10 and allows 1200.

The saves: an open lit arena, a Human Warrior wielding a wooden torch,
wearing the mode's item — uncursed gloves, gloves with a known weakness
curse, or an Iron Helm with a known sickliness curse — attached with
the game's own `append_object_curse()` and learned through the real
wear-time notice path, so item, curse and knowledge all ride in the
savefile. The observer loads each save through the production loader,
activates the borg, runs one production `borg_update()` and one
production `borg_notice()`, and compares every derived stat with the
game's own effective stat.

| Case | Worn | Game (STR/DEX/CON) + carry | Base (574b618c3) | Fix (e56b1dbb9) |
| --- | --- | --- | --- | --- |
| `weak` | weakness gloves | 10/18/18, carry 1200 | 38/18/18, carry 2400 (fails) | matches the game (passes) |
| `sickly` | sickliness helm | 15/13/13, carry 1700 | 38/18/18, carry 2400 (fails) | matches the game |
| `plain` | uncursed gloves | 38/18/18, carry 2400 | matches | identical log (control) |

Run it (see the creator's README for dependencies):

```sh
python3 ../angband-scenario-creator/scenario.py run statcurse-645 \
  --repo ../neo-angband-tracker --out out/statcurse-645
```

Watch `STATINFO`, `CURSEINFO` and `OUTCOME` in
`logs/*-statcurse-645-saveplay-*.log`: on the base the weak save reads
`borg=38 game=10` with `carry=2400`, and on the fix every stat and the
carry allowance match the game. The `plain` log is byte-identical
between the builds.

Limits: the borg's wider skip of worn known-cursed non-artifacts (their
own modifiers, armor, speed and weight totals while worn) is untouched
by the fix and is recorded on the issue as a separate owner question.
