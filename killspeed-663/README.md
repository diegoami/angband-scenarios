# Native evidence for monster Haste and Slow

[Tracker issue](https://github.com/diegoami/neo-angband-tracker/issues/663) · [Source draft](https://github.com/diegoami/neo-angband-tracker/pull/674) · [Earlier evidence and native test gates](https://github.com/diegoami/neo-angband-tracker/pull/675)

| Native scenario | Original | Draft |
| --- | --- | --- |
| **`hunt-hasted`**: a level-12 warrior (161 HP, sling and 40 iron shots, Cure Light Wounds, Phase Door, Word of Recall), a **hasted giant spider** four grids east and up-stairs one grid west. Real game loop, nothing staged after load. | Tracks the spider at 110 when the game gives it 120, so it rates the spider at half its danger. Shoots twice, then stands and **fights to the death**: killed by the giant spider after 85 game turns. | Tracks 120. At the first bites it rates the danger past its limit: reads Word of Recall, then "Desperate for Stairs", steps onto the stairs and **leaves the level** with 108 HP, 40 game turns in. |
| `hunt-plain`: the same fight, spider not hasted. | Kills the spider, ends at 123 HP. | Byte-identical trace. |
| A visible shrieker casts Shriek. The game reports that the visible soldier starts moving faster. | Tracks the soldier at 110 when the game gives it 120. Borg danger on the soldier's square is 20. | Tracks 120. Danger on the soldier's square is 55. |
| A level-1 warrior starts next to a hasted wild dog. | Rates the starting square at danger 2 and kills the dog in the first action. Ends at 20 HP. | Rates danger at 4, drinks Berserk Strength, takes two bites, then kills the dog. Ends at 18 HP. |
| The same warrior faces an unhasted dog. | Kills the dog in the first action and ends at 20 HP. | Byte-identical trace. |
| The Borg first sees a hasted dog, refreshes a previously seen dog after Haste is applied, or loses sight of a hasted dog. | Tracks 110 in all three cases. | Tracks 120 in all three cases, including the last recorded speed once the dog is out of sight. |
| A dog has a Slow timer of 20, corresponding to effect level 2. | Tracks 110. | Tracks 106. |
| An unaffected dog in the tracking fixture. | Tracks 110. | Byte-identical trace. |

The Shriek fixture selects the stock monster's spell and resolves it through the normal spell handler. It captures the actual messages and then runs the Borg's normal tracking update. The adjacent-dog fixture starts with Haste in the save and runs the Borg through the normal command and world loops. The dog encounter establishes a tactical change with a cost in this particular setup. The staged fixtures show how the speed error feeds danger and changes an action. The stair retreat and any survival advantage remain unverified. [Shriek definition](https://github.com/angband/angband/blob/c14fa18b0c94c29904ce834f243a5d2af1152935/lib/gamedata/monster_spell.txt#L139)

Haste onset produces a message for a visible monster. The game also announces Slow without giving its exact effect level. The draft reads timed state directly for both effects and uses the exact internal Slow level. [Monster messages](https://github.com/angband/angband/blob/c14fa18b0c94c29904ce834f243a5d2af1152935/src/list-mon-message.h#L40) · [Engine speed calculation](https://github.com/angband/angband/blob/c14fa18b0c94c29904ce834f243a5d2af1152935/src/mon-move.c#L1919)

## Reproduce

From this checkout, with sibling checkouts of the scenario creator and tracker:

```sh
python3 ../angband-scenario-creator/scenario.py run killspeed-663 \
  --repo ../neo-angband-tracker --out out/killspeed-663-replay
```

The manifest pins original commit `574b618c3`, draft commit `91285793b`, and the Borg configuration. The runner generates disposable saves on the original build. Each observer receives a fresh copy of the same save bytes. It checks the save hash, the expected native assertions and behavior, and the two unchanged control traces. The fixtures use seed 663 for generation and the live loop, with the Borg's local seed set to 1000. Death cheats are disabled.

**The hunt, measured** (2026-11-28): the pinned seed is 1. Over seeds 1–20 of the same save the original died 11 times and **the draft never** (it left by the stairs every time); no seed went the other way. The original does not always die — the sling and Berserk Strength sometimes win the fight — so a game you play on the original may survive; on the draft expect the stairs. Result `2daf93b054b3` (20 of 20 observations, three byte-identical controls) in `out/killspeed-663-hunt2/result.json`.

**Staging notes for the hunt** (measured 2026-11-28, keep — each line cost a sweep of 20 seeds):
- The borg will not stay at depth 5 without cure potions ("heading up, not prep for current level: 2 cure") and climbs the stairs before the fight, so the warrior carries Cure Light Wounds and Phase Door.
- The live loop must load `pref.prf` (`process_pref_file()`) or the digit keys map to no walk command: the borg attacks but cannot walk, and spins on zero-energy commands.
- Recall alone is a slow escape: with no stairs in reach the draft read Recall and died during the countdown on 3 of 10 seeds. The draft also does not take stairs it is already standing on (seed 5 with the stairs under it): it reads Recall instead. Stairs **one grid away** are what it reliably reaches ("Desperate for Stairs").
- Without the sling the contrast is starker (original died 18/20) but the draft still died 2/20. Three Teleportation scrolls kept the draft alive 20/20 but let the original teleport out too (6/20 deaths): in this 24x40 arena the spider catches up after a teleport.
- With sling and stairs, starting distance is the lever: original deaths 7/20 at six grids, 11/20 at four, 10/20 at three, 8/20 at two; the draft 0/20 at every distance. A hasted hill giant dies to the sling every time (0/20 both); a level-10 warrior gave 7/20.
- The `KS_*` environment knobs in `savegen.c`/`saveplay.c` reproduce the sweeps; leave them unset for the manifest run.

Both earlier matrices matched 16 of 16 expected observations. The same patch was also applied to upstream `c14fa18b0` in a disposable clone and built as local verification commit `e3a411b38`. Observer logs were byte-identical across the two source bases.

The run writes the observer logs and `result.json` under the output directory.
Use a fresh output path for each run.

## Play the hunt

```sh
python3 ../angband-scenario-creator/scenario.py play out/killspeed-663-hunt2 base hunt-hasted
python3 ../angband-scenario-creator/scenario.py play out/killspeed-663-hunt2 fix  hunt-hasted
```

Press Ctrl+Z, confirm, then `z`. Look at the spider (`l`) to see "hasted". On the original the warrior shoots, then stands and trades blows; on the draft it heads for the stairs one step west as soon as the spider bites. Live play does not pin the seed: expect the original to die about half the time and the draft to leave by the stairs.

## Play the hasted-dog save

```sh
python3 ../angband-scenario-creator/scenario.py play out/killspeed-663-replay base live-hasted
python3 ../angband-scenario-creator/scenario.py play out/killspeed-663-replay fix live-hasted
```

Dismiss the startup banner, press Ctrl+Z, and confirm the Borg warning if
prompted. Press `x` and enter a count to single-step.
