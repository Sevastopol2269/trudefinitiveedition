# TruShadowHD 0.19e

Shadow resolution plugin for Tomb Raider: Underworld PC. Replaces TruShadowRes, which is abandoned.

## What it does
- Scales the real-time shadow atlas and the shadow slots by `Scale` (INI: 1, 2, 3 or 4), keeping the stock layout and light choice.
- Rescales the hard-coded atlas constants in shadow pixel shaders and uses a 16-sample filter (`Soften=1`).
- Priority settings: `SunFirst`, `SunBand`, `SpotScale`, `FlashScale`.

## Files
- `TruShadowHD.cpp`: the 0.19e source. Its header says it is 0.19 plus the 0.16e `CreatePixelShader` fallback, which fixes a DLC 2 crash in `dlc_yggdrasil_hall02`. Dated 14 Dec 2026.
- `TruShadowHD.ini`: the INI installed on the tester's game folder, with `Scale=3`.
- No built ASI is included.

## Build
From the repository root: `call plugins\build_plugin.cmd TruShadowHD`.

## Status (levels)
- **In game:** the owner reports the shadows work with this INI on the GOG build. The shadows are not finished: more work is needed. The installed ASI version is not confirmed.
- **Offline:** the 0.16e crash fix is the same code as in 0.16e, according to the source header. Not rebuilt or re-tested in this commit.
- **Not tested:** the Steam build, a full DLC 1 and DLC 2 playthrough, and other `Scale` values.

## Install
Back up the game's existing `TruShadowHD.asi` and `TruShadowHD.ini` first. Then copy in the built ASI and this INI. To roll back, restore the backup.
