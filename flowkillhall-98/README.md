# Flow kill and corridors

The level 20 Human Warrior starts on depth 5 with a torch. In the room cases,
two soldier ants are visible. In the corridor cases, an awake wild dog is
visible. The observer uses the production load and level initialization,
observes the monsters through the Borg's own update, and calls
`borg_flow_kill(true, 250)`.

| Case | Base | Fix and reshaped head |
| --- | --- | --- |
| `leak` | No target after the first ant is skipped | Hunts the far ant, key `8` |
| `reverse` | Hunts the far ant, key `2` | Same |
| `hall` | Leaves the corridor toward the dog, key `6` | Stays |
| `hallctl` | Hunts the dog down the corridor, key `4` | Same |

After load, the Borg notes monsters in reverse screen-scan order. The
generator puts the ants on different rows to control note order through
the normal observation path. `reverse` and `hallctl` are byte-identical
across revisions, and every observer log matches between the first fix and
the reshaped head.

Use the `hall` or `leak` cases for live play. The sparse arena can leave
the Borg idle after its startup checks. Use the observer for a deterministic
measurement of the hunt decision.

[Tracker issue #98](https://github.com/diegoami/neo-angband-tracker/issues/98)
