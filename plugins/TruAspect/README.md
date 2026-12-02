# TruAspect — aspect ratio and FMV work in progress

This copy is part of the separate Definitive Edition branch. Build from the repository root with
`call plugins\build_plugin.cmd TruAspect`. The imported v21 cutscene guard is restricted to scripted camera
`0x00E80DE0`; the D-4 log records the owner's in-game report that gameplay, shooting, and cutscene cameras then
worked as expected. `PerFrameFovMonitor=1` enables this verified path in the repository INI.

This source implements the live-verified Bink behavior in the D-4 worktree:

- Verifies the original GOG 1.1 bytes at `0x4A12B0` and `0x4A128D` before patching either hook.
- Tracks the movie name so names containing `credit` keep stock framing.
- On display aspects above 2:1, crops the embedded matte only for the four observed base-game non-credit names (`prevontr`, `medsea_loop`, `intro`, `explode`). Other names, including credits, keep the original renderer path. Check DLC movie names for collisions with this whitelist before release.
- At 64:27, the cropped active image fills the viewport. At 32:9, it retains its 64:27 shape and the Bink destination rectangle pillars the sides.
- Logs initialization and each movie name to `%TEMP%\TruAspect.log`.
- Adds **21:9** and **32:9** after the three stock choices in the in-game display selector and the setup-dialog selector.
  The 21:9 label maps to the owner's preferred 64:27 registry value `23703`; 32:9 maps to `35556`. Stock 4:3,
  16:9, and 16:10 mappings remain in their existing order.
- Selector, label, apply, and setup-dialog hooks verify the expected GOG 1.1 code bytes before patching. If a check
  fails, the aspect-selector hooks roll back and refuse to install. Changes exist only in process memory.

The active-movie path reads the canonical configured ratio (`[GraphicsConfig+0x170]`) per draw. It updates both
Bink's source aspect and its cached display/destination aspect, restoring both original values when returning to a
stock ratio. This is the same integer field the projection code converts to its per-frame float, rather than the
derived UI cache used by the unverified S-aspect-3 build.

The cutscene projection guard is enabled by `PerFrameFovMonitor=1`. It preserves the camera-selected FOV and guards
the final perspective-matrix aspect input on every renderer command. When the active non-gameplay camera's FOV
matches the command's FOV, it multiplies the incoming aspect by `configuredAspect / incomingAspect`. This is 1 when
the configured ratio already arrived, and replaces a stale 16:9 input with the configured wide ratio if one slipped
in. The matrix keeps its vertical FOV and expands horizontal view. The gameplay camera passes through.
`TruAspect.log` records each shot's camera FOV and the input, multiplier, and effective matrix aspect.

The shared build command outputs the x86 ASI and INI under `build\TruAspect\`. Build output is ignored by Git.

The selector hooks change core display settings. Retest the owner-reported v7 FMV and v21 camera behavior together
before release.
The D-4 work log records these owner-reported milestones:

- The 21:9 and 32:9 choices work in both the in-game selector and standalone setup dialog.
- The base-game Bink path supports live aspect switching; the four observed non-credit movie names are cropped
  for ultrawide, while credits and unknown names retain the stock path. The main-menu loop was also confirmed.
- Cutscene FOV scaling was reported working at 21:9 (1.33x) and 32:9 (1.8x); v21 narrows the fix to the scripted
  camera so shooting/gameplay cameras are not changed.
- The outfit preview and five loading screens were owner-tested at 32:9. The 21:9 loading-screen path remains stock.

The owner confirms credits have worked correctly for a long time; their stock handling is not an outstanding aspect
test. Remaining checks include non-credit DLC presentation and PDA menu text layout; a candidate PDA adjustment had no
visible effect. The 16 ms UI scale worker validates object pointers and names before writing, but an object-lifetime
race is still a risk to account for in future testing. See the project status in `docs/DEFINITIVE_EDITION.md`.


## Outfit preview and loading crop (v19-v20)
- Outfit preview: the drawn transform is +0xE0 on UIRenderImage objects named outfit_* or dlc_outfit_*. The value is 0.16 times (16:9)/aspect; +0xE4 is untouched.
- v19 cropped `loading_bg_dungeon`; v20 generalized the same +0xE4 = 1.5 crop at 32:9 to `loading_bg_*` objects. Five loading screens were owner-tested at 32:9; at 21:9 they remain stock.
- Both are re-applied every 16 ms by the tick thread, which checks the object vtable and name before writing.
