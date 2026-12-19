#!/usr/bin/env python3
"""TruAspect ultrawide art without shipping game art.

compose  (players/installer): builds the final PDA/zoom PNGs from the player's OWN game textures plus
         the side strips (strips/*.png) and the recipe (strips/recipe.json).
extract  (maintainer): cuts the strips out of finished art, keeping only pixels that are NOT the
         resized stock texture. Needs the stock texture, so players never run it.
sig      (maintainer): prints the 96 PDA signature samples used by TruAspect.cpp.
"""
import argparse, json, os, sys
import numpy as np
from PIL import Image, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
STRIPS = os.path.join(HERE, "..", "plugins", "TruAspect", "strips")
RS = {"bilinear": Image.BILINEAR, "bicubic": Image.BICUBIC}

def load_pda_raw(p):
    d = open(p, "rb").read()
    if len(d) != 128 + 1280 * 720 * 4: sys.exit("pda_bg_1280.raw: unexpected size %d" % len(d))
    bgra = np.frombuffer(d[128:], np.uint8).reshape(720, 1280, 4)
    return Image.fromarray(bgra[..., [2, 1, 0, 3]].copy(), "RGBA")

def compose_one(stock, rec, overlay):
    W, H = rec["canvas"]; w, h = rec["stock_size"]
    st = stock.convert("RGBA").resize((w, h), RS[rec["resampler"]])
    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    canvas.paste(st, (rec["x"], rec.get("y", 0)))
    canvas.alpha_composite(overlay)
    return canvas

def cmd_compose(a):
    rec = json.load(open(os.path.join(STRIPS, "recipe.json")))
    jobs = [("pda_21x9", load_pda_raw(a.pda_raw), "PDA")]
    if a.lens:
        lens = Image.open(a.lens)
        jobs += [("zoom_21x9", lens, "Zoom"), ("zoom_32x9", lens, "Zoom")]
    for name, stock, sub in jobs:
        ov = Image.open(os.path.join(STRIPS, name + "_strips.png")).convert("RGBA")
        out = compose_one(stock, rec[name], ov)
        os.makedirs(os.path.join(a.out, sub), exist_ok=True)
        out.save(os.path.join(a.out, sub, name + ".png")); print("wrote", name)

def cmd_extract(a):
    rec = json.load(open(os.path.join(STRIPS, "recipe.json")))
    jobs = [("pda_21x9", a.pda_png, a.pda_stock)]
    if a.zoom21: jobs += [("zoom_21x9", a.zoom21, None), ("zoom_32x9", a.zoom32, None)]
    for name, finished, stock in jobs:
        r = rec[name]; fin = np.array(Image.open(finished).convert("RGBA")); H, W = fin.shape[:2]
        mask = np.zeros((H, W), bool); mask[:, :r["x"]] = True; mask[:, r["x"] + r["stock_size"][0]:] = True
        if stock and "diff_threshold" in r:   # NOT used any more: it kept stock UI pixels (logo, borders)
            st = compose_one(Image.open(stock), r, Image.new("RGBA", (W, H)))
            d = np.abs(fin[..., :3].astype(int) - np.array(st)[..., :3].astype(int)).mean(2) > r["diff_threshold"]
            m = Image.fromarray((d * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(r["grow"] * 2 + 1))
            mask |= np.array(m) > 0
        out = fin.copy(); out[~mask] = 0
        Image.fromarray(out, "RGBA").save(os.path.join(STRIPS, name + "_strips.png"), optimize=True)
        print(name, "kept %.1f%% of pixels" % (100 * mask.mean()))

def cmd_sig(a):
    im = np.array(Image.open(a.pda_stock).convert("RGBA"))
    rows = []
    for j in range(8):
        for i in range(12):
            x, y = (i * 2 + 1) * 1280 // 24, (j * 2 + 1) * 720 // 16
            rows.append(tuple(int(v) for v in im[y, x, [2, 1, 0]]))
    print(", ".join("{%d,%d,%d}" % t for t in rows))

if __name__ == "__main__":
    p = argparse.ArgumentParser(); s = p.add_subparsers(dest="c", required=True)
    c = s.add_parser("compose"); c.add_argument("--pda-raw", required=True); c.add_argument("--lens"); c.add_argument("--out", required=True)
    e = s.add_parser("extract"); e.add_argument("--pda-png", required=True); e.add_argument("--pda-stock")
    e.add_argument("--zoom21"); e.add_argument("--zoom32")
    g = s.add_parser("sig"); g.add_argument("--pda-stock", required=True)
    a = p.parse_args(); {"compose": cmd_compose, "extract": cmd_extract, "sig": cmd_sig}[a.c](a)
