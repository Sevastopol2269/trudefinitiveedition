# TruBlobShadow

Experimental screen-space shadow prototype. It reconstructs world positions from the game's depth buffer and
approximates Lara's silhouette with capsules; it does not add a game light or replace the game's shadow maps.

## Files and build

- `TruBlobShadow.cpp`: x86 ASI source.
- `TruBlobShadow.hlsl`: runtime-loaded pixel/vertex shader; keep it beside the ASI.
- `TruBlobShadow.lights`: per-area bulb list.

From the repository root, run `call plugins\build_plugin.cmd TruBlobShadow`. The helper writes the ASI and sidecar
files under ignored `build/`; it does not install them. No built ASI is included.

## Evidence and limits

A custom shadow shape was confirmed in game in `l3_caverns_start`. The current stairhall bulb setup showed the
shape in the debug view, but the normal-view range/fade adjustment has not been confirmed. Walls do not block
the shadow, and flashlight occlusion, other areas, performance on other GPUs, and Steam compatibility are
unverified. This is a prototype, not a ready-to-use profile.

Ctrl+F9 toggles the shadow, Ctrl+PgUp/PgDn changes its strength, Ctrl+F10 cycles debug views, and Ctrl+F7 toggles
the weapon-shape stand-ins.

The plugin is not part of the DLC installer. Do not install it as part of this source update.
