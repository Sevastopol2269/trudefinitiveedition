# TruAspect art files

TruAspect can replace three pieces of art with ultrawide versions. The images are optional: if a file is missing, the game shows its stock art for that ratio.

## Files

| File | Install path (under the game folder) | Used by INI | Notes |
|---|---|---|---|
| `pda_21x9.png` | `TruAspect\PDA\pda_21x9.png` | `[PdaBackground] Image=` | PDA background at 21:9 and 32:9 (32:9 shows it at 21:9 width with black side bars) |
| `zoom_21x9.png` | `TruAspect\Zoom\zoom_21x9.png` | `[ZoomOverlay] Image21x9=` | Zoom / binocular lens art at 21:9. RGBA, any size; scaled to 1024x512 |
| `zoom_32x9.png` | `TruAspect\Zoom\zoom_32x9.png` | `[ZoomOverlay] Image32x9=` | Same, at 32:9 |

## Stock reference (fork only)

`PDA\pda_stock_1280x720.png` is the game's stock PDA art. TruAspect uses it only for the PDA background (`[PdaBackground] StockReference=`): it checks the PDA texture against it, and the PDA feature stays off if it is missing. The zoom overlay does not use it; a missing zoom image just gives the stock look.

**This file is included in this fork only.** It is game art, so it must not go to the upstream repository. The upstream PR should leave out `PDA/pda_stock_1280x720.png` and explain that users take it from their own game files.

## Status

- Files and INI keys: taken from the tester's installed `TruAspect.ini` and `TruAspect.asi` strings.
- In game: reported by the tester on their own install. Not verified by this repository.
- Included in this fork: the three modded PNGs and the stock PDA reference, under `PDA/` and `Zoom/`.
