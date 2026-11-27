# Native evidence for monster Haste and Slow

[Tracker issue](https://github.com/diegoami/neo-angband-tracker/issues/663) · [Source draft](https://github.com/diegoami/neo-angband-tracker/pull/674) · [Earlier evidence and native test gates](https://github.com/diegoami/neo-angband-tracker/pull/675)

| Native scenario | Original | Draft |
| --- | --- | --- |
| **`hunt-hasted`**: a level-12 warrior (161 HP, Cure Light Wounds, Phase Door, Word of Recall) and a **hasted giant spider** six grids east; up-stairs three grids west. Real game loop, nothing staged after load. | Tracks the spider at 110 when the game gives it 120, so it rates the spider at half its danger. Drinks Berserk Strength and **fights to the death**: killed by the giant spider after 160 game turns. | Tracks 120. When the spider reaches it, rates the danger past its limit, tries to teleport (nothing to teleport with), **reads Word of Recall** ("Fleeing the level (recall)"), holds out and **lifts off to town** with 50 HP. |
| `hunt-plain`: the same fight, spider not hasted. | Wins the fight, ends at 42 HP. | Byte-identical trace. |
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

**The hunt, measured** (2026-11-28): the pinned seed (663) is one draw. Over seeds 1–10 of the same save the original died 8 times and the draft 3; 5 seeds flip original-dies/draft-lives and none flip the other way. The draft makes the escape more likely, not certain — Recall takes 15–34 player turns and the spider is still biting while it counts down. The same sweep with a hasted hill giant (level 12) gave 8 vs 4 deaths, and a level-15 warrior against the spider 7 vs 3. Result `eb22e5d6ec47` (20 of 20 observations, three byte-identical controls) in `out/killspeed-663-hunt/result.json`.

**Staging notes for the hunt** (keep, these cost iterations): the borg will not stay at depth 5 without cure potions ("heading up, not prep for current level: 2 cure") and climbs the stairs before the fight, so the warrior carries Cure Light Wounds and Phase Door (levels below 12 were only tried without that kit). The live loop must load `pref.prf` (`process_pref_file()`) or the digit keys map to no walk command — the borg then "flows" toward the stairs for hundreds of zero-energy commands without moving. The `KS_*` environment knobs in `savegen.c`/`saveplay.c` reproduce the sweep; leave them unset for the manifest run.

Both earlier matrices matched 16 of 16 expected observations. The same patch was also applied to upstream `c14fa18b0` in a disposable clone and built as local verification commit `e3a411b38`. Observer logs were byte-identical across the two source bases.

The run writes the observer logs and `result.json` under the output directory.
Use a fresh output path for each run.

## Play the hunt

```sh
python3 ../angband-scenario-creator/scenario.py play out/killspeed-663-hunt base hunt-hasted
python3 ../angband-scenario-creator/scenario.py play out/killspeed-663-hunt fix  hunt-hasted
```

Press Ctrl+Z, confirm, then `z`. Look at the spider (`l`) to see "hasted". On the original the warrior stands and trades blows until it dies; on the draft it reads Word of Recall as the spider closes. Live play does not pin the seed, so a given game may go either way; the rates above are what to expect.

## Play the hasted-dog save

```sh
python3 ../angband-scenario-creator/scenario.py play out/killspeed-663-replay base live-hasted
python3 ../angband-scenario-creator/scenario.py play out/killspeed-663-replay fix live-hasted
```

Dismiss the startup banner, press Ctrl+Z, and confirm the Borg warning if
prompted. Press `x` and enter a count to single-step.
