# TruAspect v25 Assets

This release ships no game art.

The repository contains only:

- side-only PDA strip: `strips/pda_21x9_strips.png`
- side-only zoom strips: `strips/zoom_21x9_strips.png` and `strips/zoom_32x9_strips.png`
- composition recipe: `strips/recipe.json`
- composer: `tools/tru_aspect_art.py`
- checked executable patch-site list: `plugins/TruAspect/sites.json`

The stock PDA texture is not required and is not read by the plugin. TruAspect recognizes it using 96 sample pixels built into `TruAspect.cpp`; the sample signature uses a mean absolute BGR difference threshold of 5.0.

Build the final PNGs from the player's own textures. Set `--out` to the `TruAspect` folder under the game directory; the generated `PDA` and `Zoom` folders then match the paths in `TruAspect.ini`. Provide `--lens` to generate both zoom images:

```powershell
python tools/tru_aspect_art.py compose --pda-raw <path-to-pda_bg_1280.raw> --lens <path-to-player-lens-texture> --out <game-folder>\TruAspect
```

The composer rebuilds the final PDA and zoom images from the player's stock textures and the side-only strips. It does not extract the lens texture from the game's DRM; that extraction/installer step remains separate. It does not publish or contain the stock or finished images.

The source builds with MSVC 2022 Build Tools and also compiles with mingw32.

The site list records each expected executable signature and the patch form. Relative jump/call displacements are resolved at runtime and therefore are not fixed byte strings.

## Test status

Verified by the owner on GOG 1.1: a fresh launch worked for the PDA and zoom overlay with `pda_stock_1280x720.png` removed. The GOG 1.1 result only. Steam and other configurations were not re-tested.
