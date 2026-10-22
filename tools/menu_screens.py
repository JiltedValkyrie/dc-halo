#!/usr/bin/env python3
"""Turn the PPMs of tests/menu_draw_render into PNGs and one contact sheet.

  python tools/menu_screens.py <ppm_dir> <out_dir> [--wide]

--wide also writes the 16:9 look: the 640x480 picture stretched to 854x480, as a TV in 16:9 mode shows it (WIDESCREEN only flags the TV).
"""
import sys
from pathlib import Path
from PIL import Image


def main():
    src, out = Path(sys.argv[1]), Path(sys.argv[2])
    wide = "--wide" in sys.argv
    out.mkdir(parents=True, exist_ok=True)
    names = sorted(src.glob("*.ppm"))
    ims = []
    for p in names:
        im = Image.open(p).convert("RGB")
        im.save(out / (p.stem + ".png"))
        if wide:
            im.resize((854, 480), Image.BILINEAR).save(out / (p.stem + "_169.png"))
        ims.append(im)
    cols = 3
    rows = (len(ims) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * 650 + 10, rows * 490 + 10), (30, 30, 30))
    for i, im in enumerate(ims):
        sheet.paste(im, (10 + (i % cols) * 650, 10 + (i // cols) * 490))
    sheet.save(out / "sheet.png")
    print(f"{len(ims)} pages -> {out}")


if __name__ == "__main__":
    main()
