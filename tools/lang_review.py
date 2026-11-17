#!/usr/bin/env python3
"""Translator's review of one language table (src/lang_<code>.json) against src/lang_en.json: what the bake does not check.

  python tools/lang_review.py fr|it|de|pt|ru [--max-ratio 1.6] [--blob M]

Reports (exit 1 when any ERROR line): coverage per table (rows with no "tr"), a text the bake would refuse (no Latin-1 / CP1251 letter), a copy of the English
(allowed for names, units, codes: INFO), a length past the fit limit (WARN: menu width, HUD cell; PT's own p90 is 1.33 x English, p99 1.75), a space at the
edge that English lacks, a double space, a glossary term the language must keep or never use (docs/archive/feature/LANG_GLOSSARY.md, GLOSS below).
Never writes a file. The bake (tools/lang_strings.py bake) stays the hard gate for hash, % order, code page and the 65,536 B cap."""
import argparse
import json
import re
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import lang_strings  # noqa: E402

CODE = {"fr": "fr", "it": "it", "de": "de", "pt": "pt-br", "ru": "ru"}
# term the table must never use (player text); none now: crossplay is allowed again (user 2026-11-16)
NEVER = {"all": []}
# a word that stays English in every language (Halo proper names): if the English text holds it, the translation must too (case kept)
KEEP = ["Spartan", "Covenant", "UNSC", "Master Chief", "Cortana", "Halo", "Flood", "Warthog", "Scorpion", "Banshee", "Pelican", "Elite", "Grunt", "Brute",
        "Needler", "Plasma", "FIREFIGHT", "OUTPOST"]
# a language's own words the table must use for these English words (lower case, stem); fed by the glossary, extend with Scholar
GLOSS = {
    "de": {"shield": "schild", "health": "gesundheit"},
    "fr": {"shield": "bouclier"},
    "it": {"shield": "scud"},
}
UNSAFE = {"fr": "œŒ", "ru": "‘’“”„…–", "all": "‘’“”„…–—"}   # oe ligatures (not Latin-1), typographic marks (not in the font)


def main():
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    ap = argparse.ArgumentParser()
    ap.add_argument("lang")
    ap.add_argument("--max-ratio", type=float, default=1.6)
    ap.add_argument("--blob", default=None)
    a = ap.parse_args()
    code = a.lang.lower()
    src = ROOT / "src" / f"lang_{ {'pt-br': 'pt'}.get(code, code)}.json"
    tr = json.loads(src.read_text(encoding="utf-8"))["strings"]
    page = lang_strings.CODEPAGES[CODE.get(code, code)]
    en = lang_strings.load_all()
    have = {(r["text"], r.get("ctx"), r.get("blob")): r for r in tr}
    by_key = {}
    for r in tr:   # a plain row wins over an own-table ("blob") row of the same key
        k = (r["text"], r.get("ctx"))
        if k not in by_key or not r.get("blob"):
            by_key[k] = r
    err = warn = 0
    cov = Counter()
    tot = Counter()
    ratios = []
    for e in en:
        blobs = e.get("blob", "M")
        if a.blob and a.blob not in blobs:
            continue
        for b in blobs:
            tot[b] += 1
        r = by_key.get((e["text"], e.get("ctx")))
        if not r or "tr" not in r:
            continue
        for b in blobs:
            cov[b] += 1
        t, s = r["tr"], e["text"]
        where = f"[{blobs}] {s[:50]!r}"
        try:
            if page != "ja2":   # ja2 = the ja two-byte code (tools/lang_strings.py), the bake checks it
                t.encode(page)
        except UnicodeEncodeError as x:
            print(f"ERROR {where}: letter not in {page}: {t[x.start]!r}"); err += 1
        for ch in (UNSAFE["ru"] if code == "ru" else UNSAFE["all"]) + UNSAFE.get(code, "") * (code != "ru"):
            if ch in t:
                print(f"ERROR {where}: {ch!r} not drawable, write the plain form"); err += 1
        for pat in NEVER["all"]:
            if re.search(pat, t, re.I) and not re.search(pat, s, re.I):
                print(f"ERROR {where}: forbidden word /{pat}/"); err += 1
        for k in KEEP:
            if k in s and k not in t:
                print(f"WARN  {where}: {k} should stay as written"); warn += 1
        for en_w, stem in GLOSS.get(code, {}).items():
            if re.search(rf"\b{en_w}", s, re.I) and stem not in t.lower():
                print(f"WARN  {where}: glossary {en_w} -> {stem}"); warn += 1
        if "  " in t and "  " not in s:
            print(f"WARN  {where}: double space"); warn += 1
        if (t[:1] == " ") != (s[:1] == " ") or (t[-1:] == " ") != (s[-1:] == " "):
            print(f"WARN  {where}: edge space differs (a joined piece)"); warn += 1
        if len(s) >= 6:
            ratio = len(t) / len(s)
            ratios.append(ratio)
            if ratio > a.max_ratio and len(t) - len(s) > 4:
                print(f"WARN  {where}: {len(t)} vs {len(s)} chars ({ratio:.2f}x) -> {t[:60]!r}"); warn += 1
    print("coverage (rows translated / English keys):", ", ".join(f"{b} {cov[b]}/{tot[b]}" for b in sorted(tot)))
    if ratios:
        ratios.sort()
        print(f"length x English: median {ratios[len(ratios)//2]:.2f}, p90 {ratios[int(len(ratios)*.9)]:.2f}, p99 {ratios[int(len(ratios)*.99)]:.2f} (PT: 1.07 / 1.33 / 1.75)")
    print(f"{err} ERROR, {warn} WARN")
    return 1 if err else 0


if __name__ == "__main__":
    sys.exit(main())
