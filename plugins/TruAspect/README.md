# TruAspect v25

TruAspect v25 provides ultrawide PDA and binocular zoom support without publishing game art.

## Included

- updated `TruAspect.cpp` with a 96-sample built-in PDA stock signature
- `TruAspect.ini`
- side-only PDA and zoom strips
- `strips/recipe.json`
- `tools/tru_aspect_art.py`
- `plugins/TruAspect/sites.json` (expected signatures and patch descriptions)

The stock PDA file `pda_stock_1280x720.png` is no longer read. The plugin recognizes that texture using 96 sample pixels built into the source. No stock file or finished PNG is stored in this repository.

See [ASSETS.md](ASSETS.md) for the asset and composition details.

## Build

The C++ source builds with MSVC 2022 Build Tools and mingw32. No compiled `.asi` is included in this repository.

## Compose the artwork

The command below writes `PDA` and `Zoom` under the game's `TruAspect` folder, matching the paths in `TruAspect.ini`:

```powershell
python tools/tru_aspect_art.py compose --pda-raw <path-to-pda_bg_1280.raw> --lens <path-to-player-lens-texture> --out <game-folder>\TruAspect
```

The composer rebuilds the final PNGs locally from the player's own stock textures and the side-only strips. The lens image must be supplied separately; automatic extraction from `g_binoculars.drm` is not included. Relative jump/call displacements in `sites.json` are resolved at runtime, so their final bytes depend on the plugin's load address.

## Test status

Owner-confirmed on the GOG 1.1 base game, without the port core: a fresh launch with `pda_stock_1280x720.png` renamed worked for the PDA and zoom overlay. Other TruAspect features, Steam, and the port core were not tested in that run.
