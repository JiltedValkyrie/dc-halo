#!/usr/bin/env python3
"""F-LANG-EL (#420): the committed Greek font is a subset of IBM Plex Sans Medium (OFL 1.1, Gouache pick 2026-11-16: Plex JP has no tonos and no final sigma): Greek
0x384-0x3CE (tonos, dialytika, final sigma, capitals) and the marks a Greek line carries (angle quotes, dashes, degree, middle dot). usage: subset_el_font.py FULL.ttf
FULL.ttf: IBMPlexSans-Medium.ttf from IBM's public repo (github.com/IBM/plex packages/plex-sans/fonts/complete/ttf; 210 KB, not committed). Needs fontTools."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
OUT = ROOT / "third_party" / "ibm-plex-sans-greek" / "IBMPlexSans-Medium-subset.ttf"


def main(argv):
    from fontTools import subset
    from fontTools.ttLib import TTFont
    text = " " + "".join(chr(c) for c in range(0x384, 0x3CF)) + "\u00ab\u00bb\u2013\u2014\u00b0\u00b7"
    opt = subset.Options()
    opt.layout_features, opt.hinting, opt.name_IDs, opt.notdef_outline = [], False, [0, 1, 2, 3, 4, 5, 6, 13, 14], True
    font = TTFont(argv[1])
    s = subset.Subsetter(opt)
    s.populate(text=text)
    s.subset(font)
    OUT.parent.mkdir(parents=True, exist_ok=True)
    font.save(OUT)
    print(f"{OUT.name}: {OUT.stat().st_size} B")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
