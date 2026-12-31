# TruShadowHD 0.19h

Experimental shadow-resolution plugin for Tomb Raider: Underworld PC. Replaces TruShadowRes, which is abandoned.

## What it does
- Scales the real-time shadow atlas by `Scale` (INI: 1, 2, 3 or 4) and assigns slots according to the sun, spot and flashlight settings.
- Rescales hard-coded atlas constants in shadow pixel shaders and uses the configured soften filter.
- `SunFirst=1` enables the sun-first layout; unexpected layouts fall back to uniform scaling.
- `SoftRadius` controls the shader-filter footprint; `Overrides` accepts comma-separated `area:spot:size` entries.
- Diagnostic tuning keys are off by default (`Keys=0`).

## Files
- `TruShadowHD.cpp`: 0.19h source, including the 0.16e `CreatePixelShader` fallback for the reported DLC 2 crash in `dlc_yggdrasil_hall02`.
- `TruShadowHD.ini`: conservative atlas setting (`Scale=2`), diagnostic keys disabled, no per-area overrides by default.
- `sites.json`: guarded executable patch sites for the extras gate.
- No built ASI is included.

## Build
From the repository root: `call plugins\build_plugin.cmd TruShadowHD`. The build only creates files under ignored
`build/`; it does not install them.

## Runtime evidence and limits
- Owner notes record 0.19h in game at Scale 3, with SoftRadius 1 and per-area spot overrides. This is limited runtime evidence, not a full regression pass.
- An earlier GOG log (2026-12-20, 0.19e) records shader rescaling and atlas packing in `l3_caverns_start`, but
  also has one `ERROR: no probe device - shaders NOT rescaled` startup. It has no ASI hash and does not prove
  visual quality for 0.19h.
- The extras gate passes against the local installed GOG executable (18 catalogued core sites; no complete catalog profile). Stage-52 core compatibility remains unverified.
- `sites.json` covers fixed `tru.exe` patch sites. The `CreatePixelShader` hook is found dynamically in `d3d9.dll`, and the area-name string is read from runtime game state.
- Not verified: Steam, a full DLC 1/2 playthrough, other `Scale` values, or the remaining per-level tuning items in `LEVEL_TUNING.md`.

## Install
Back up the game's existing `TruShadowHD.asi` and `TruShadowHD.ini` first. Then copy in the built ASI and this INI. To roll back, restore the backup.
