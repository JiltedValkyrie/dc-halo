#!/usr/bin/env python3
"""F-LANG-JA (#418): the committed ja font is a subset of IBM Plex Sans JP Medium (OFL 1.1, Gouache pick 2026-11-16): ASCII, every non-ASCII character of
src/lang_ja.json (or the file given) and Greek 0x384-0x3CE (the Greek language shares the font). Run after the ja text changes. usage: subset_ja_font.py FULL.ttf [ja.json]
FULL.ttf: the full IBMPlexSansJP-Medium.ttf (google/fonts ofl/ibmplexsansjp; 2.3 MB, not committed). Needs fontTools."""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
OUT = ROOT / "third_party" / "ibm-plex-sans-jp" / "IBMPlexSansJP-Medium-subset.ttf"


def main(argv):
    from fontTools import subset
    from fontTools.ttLib import TTFont
    src = Path(argv[1])
    js = Path(argv[2]) if len(argv) > 2 else ROOT / "src" / "lang_ja.json"
    ja = sorted({c for r in json.loads(js.read_text(encoding="utf-8"))["strings"] for c in r["tr"] if ord(c) > 126})
    text = "".join(chr(c) for c in range(32, 127)) + "".join(ja) + "".join(chr(c) for c in range(0x384, 0x3CF))
    opt = subset.Options()
    opt.layout_features, opt.hinting, opt.name_IDs, opt.notdef_outline = [], False, [0, 1, 2, 3, 4, 5, 6, 13, 14], True
    font = TTFont(src)
    s = subset.Subsetter(opt)
    s.populate(text=text)
    s.subset(font)
    OUT.parent.mkdir(parents=True, exist_ok=True)
    font.save(OUT)
    print(f"{OUT.name}: {OUT.stat().st_size} B, {len(ja)} ja characters")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
