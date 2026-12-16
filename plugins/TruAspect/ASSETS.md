# TruAspect art files

TruAspect can replace three pieces of art with ultrawide versions. The images are optional: if a file is missing, the game shows its stock art for that ratio.

## Files

| File | Install path (under the game folder) | Used by INI | Notes |
|---|---|---|---|
| `pda_21x9.png` | `TruAspect\PDA\pda_21x9.png` | `[PdaBackground] Image=` | PDA background at 21:9 and 32:9 (32:9 shows it at 21:9 width with black side bars) |
| `zoom_21x9.png` | `TruAspect\Zoom\zoom_21x9.png` | `[ZoomOverlay] Image21x9=` | Zoom / binocular lens art at 21:9. RGBA, any size; scaled to 1024x512 |
| `zoom_32x9.png` | `TruAspect\Zoom\zoom_32x9.png` | `[ZoomOverlay] Image32x9=` | Same, at 32:9 |

## Stock reference (not included)

`TruAspect\PDA\pda_stock_1280x720.png` is the stock PDA art. TruAspect reads it to check the PDA background it found, so the PDA feature stays off if it is missing. It is game art, so this repository does not include it. Copy it from your own game files with your own extraction, then place it at the path above.

## Status

- Files and INI keys: taken from the tester's installed `TruAspect.ini` and `TruAspect.asi` strings.
- In game: reported by the tester on their own install. Not verified by this repository.
- Not in this commit: the PNG files themselves. They are added separately, because they are binary art files.
