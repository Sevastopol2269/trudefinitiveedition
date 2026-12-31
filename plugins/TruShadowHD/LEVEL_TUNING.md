# TruShadowHD 0.19h: per-level tuning

Evidence levels: **in game** (seen by the owner in the game), **offline** (checked by a tool or the code), **hypothesis** (not yet tested).

## Decided rules (owner)
| Rule | Level | Source |
|---|---|---|
| Sun: the second sun gets 4096 (SunBand), other suns 2048 (SunBandOther). One sun = 4096 | in game | owner tests on l2_cliffclimb |
| Spot lights: SpotScale 2 x their stock request. Minimum spot size is proposed, not built | hypothesis | owner, areas table |
| Flashlight: fixed at 1x (FlashScale/FlashDiv), never selectable or scaled. Lower is allowed | in game | owner, 2026-12-10 |
| Mediterranean Sea (unit prefix `l1_`): run at 2x. Sun 4096 stays for `l1` and `l2` | hypothesis | owner decision, to fine-tune |
| If the second sun only affects underwater shadows, leave it at default | hypothesis | owner rule; not yet confirmed |
| Out of scope: faint shadows (art style), baked shadows (TexMod) | in game | owner, 2026-12-08 |

## Tuning results
- **l2_cliffclimb (two suns):** second sun 4096 and first sun 2048 (default) gives good above-water shadows. Swapping them made Lara and the boat shadows low quality. In game, owner test 2026-12-13.
- **Thailand boat deck:** stable since 0.11. Do not change the sun path.
- **l2_puzzleroom, l2_towerroom:** not too bad, only Lara slightly jagged and shimmery. Low priority. In game, owner 2026-12-10.
- **Mediterranean Sea:** quality complete, but a major performance concern even with the flashlight off. In game, owner.
- **Andaman Sea:** complete, no performance concerns outside the flashlight. In game, owner.

## Areas and their state
Table from the owner's logs (built 2026-12-13). "Stock" is the game's requested size before scaling.

| Area | Level | Suns | Lights | Spot requests | Note |
|---|---|---|---|---|---|
| l1_seatop | Mediterranean Sea | 1 | 1 | - | |
| l1_ship_exterior | Mediterranean Sea | 2 | 3 | 1024 | Two suns. Mediterranean 2x, sun 4096 stays |
| l1_ship_natla_room | Mediterranean Sea | 0 | 3 | 1024 | |
| l1_kraken_room, l1_ship_engine_hall | Mediterranean Sea | 0 | 3 | 1024 | |
| l1_baldrsstairs_a, l1_ship_lower_hallway | Mediterranean Sea | 0 | 2-3 | 1024 | |
| l1_ship_sinking_hall | Mediterranean Sea | 0 | 1 | 1024 | |
| l2_cliffclimb | Thailand | 2 | 3 | 1024 | Probably the Thailand boat. Second-sun test above |
| l2_puzzleroom | Thailand | 1 | 2 | 1024 | Not too bad |
| l2_towerroom | Thailand | 1 | 1 | - | Not too bad |
| l4_ballcourt | Southern Mexico | 1 | 3 | 256, 512, 1024 | Mayan calendar; near shadows incl. Lara from the 256 spot. Candidate fix: raise small requests to 1024 (not built) |
| l4_trailstart | Southern Mexico | 0 | 1-2 | 1024 | Poor even at 4096 (one spot, wide area?) |
| l4_trailtube | Southern Mexico | 1 | 1 | - | Sun uses 4 slots at 4096 |
| l4_traprooms | Southern Mexico | 0 | 3 | 1024 | Statue rooms (assumed). Sharp in the middle, worse further out |
| l4_staircase_upper | Southern Mexico | 0 | 1 | 1024 | Xibalba statue puzzles |
| l4_temple | Southern Mexico | 1 | 2 | 512 | |
| l5_valaskjalf | Jan Mayen | 0 | 3-4 | 256, 512 | Small spots lifted only to 1024-2048. Candidate fix (not built) |
| l5_valaskjalf_entryb | Jan Mayen | 0 | 3 | 256 | Three 256 spots |
| l5_valgrind | Jan Mayen | 0 | 3 | 1024 | Outdoors. Light shadow jagged, dark one fine. Rotating puzzle is the worst. Cause (wide spot cone) is a guess |
| l5_valgrind_tunnel | Jan Mayen | 0 | 5 | 256, 1024 | Very faint (art style, out of scope) |

Notes:
- Suns and lights are the largest counts seen in one frame. A sun uses 4 slots, any other light 1.
- Unit prefixes seen: l1, l2, l4, l5. Nothing logged for any other level.
- Gaps: no sun was logged indoors on the ship; the Thailand boat deck has not been logged in a two-sun layout with F7.

## Diagnostic keys (disabled by default)
These keys are available in the source and were used for tuning. Keep `Keys=0` for a normal install:
- F8: select the next light (flashlight skipped). Its shadows go blocky for about 1.2 s.
- F6: step the selected light down (planned: /2, /4).
- F5: swap which sun gets `SunBand`.
- F7: log state (`iso keys:` lines in `TruShadowHD.log`). Ctrl+F7 resets.
- Overrides and the swap clear on area change.

Keys are useful for finding which light is the bad shadow. Normal-install INI and source defaults are now `Keys=0`.

## Latest runtime state
Owner notes record 0.19h in game at Scale 3, SoftRadius 1, SpotScale 2, SunBand 4096, SunBandOther 2048, and FlashScale/FlashDiv 1. The per-area `Overrides` list was used for selected spots in `l2_shrineroom`, `dlc_dungeonhallb`, and `l3_chapel`. This is limited runtime evidence, not a full regression pass; the installed ASI hash is not recorded.

## Open items
- Per-level scale: the plugin already reads the unit name. The rule "Mediterranean at 2x, flashlight 1x" is not built.
- Small spot requests (256, 512) are lifted only to 1024 or 2048 at Scale 3. Candidate: raise them to 4096 (hypothesis).
- The rotating puzzle and the spread-thin spots in `l5_valgrind` are still poor. Measured cause: none yet.
- Second-sun rule for underwater: confirm with a boat deck and seabed screenshot pair at Scale 4 vs 3.
- Performance on heavy areas with a moving flashlight: not solved. Flashlight at 1x is the planned fix.
- Level changes, Alt+Tab, and long sessions: not checked.
- The Steam build is untested.

## Install
The checked-in INI defaults to `Scale=2` for lower memory use. The owner's tested tuning used `Scale=3`,
`SunFirst=1`, `SunBand=4096`, `SunBandOther=2048`, `SpotScale=2`, `FlashScale=1`, `FlashDiv=1`, and
`SoftRadius=1`. `Overrides` is empty by default. Keep a backup of the previous ASI before any future install.
