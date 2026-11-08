#!/usr/bin/env python3
"""SH4ZAM sweep scanner (her order 2026-11-08: "ALL hand-written maths must be changed to SH4ZAM"; AGENTS.md: SH4ZAM first for all math).

Reads src/*.c and src/*.h (comments and string literals blanked, line numbers kept) and lists
  1. libm calls (sqrtf sinf cosf atan2f powf fabsf floorf fmodf ... and the double versions) with the SH4ZAM function that replaces them;
  2. typical hand-written vector / matrix / scalar patterns: dot, cross, length / normalize, lerp, clamp / saturate, abs, smoothstep, matrix multiply loops.
Each hit gets: file:line, kind, the source text, the SH4ZAM name, and the owner group of the sweep (senior | cortana | junior).
Heuristic, regex over single statements: it can miss a pattern split over lines and can flag a harmless one; the leftovers a human decides to keep go in
tests/sh4zam_allowed.json with the reason 'no SH4ZAM equivalent' (or a stricter one), and tests/test_sh4zam_scan.py pins them and a per-file count ratchet.

usage:  python tools/sh4zam_scan.py [--root DIR] [--owner senior|cortana|junior] [--file SUBSTR] [--kind KIND] [--json] [--summary] [--check] [--write-pins]
  --summary  counts per file; --json machine readable; --check exit 1 when a hit is neither allowed nor within the pinned per-file count;
  --write-pins  rewrite tests/sh4zam_pending.json from the current open counts (run it only to LOWER the pins after a sweep step, never to admit new hand-written math).
No window, no side effects (read only); run it hidden like any worker: stdout is the report.
"""
import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

# --- the sweep's owner groups (Lead 2026-11-08): senior = the gameplay core, cortana = render / camera / fx, junior = everything else
SENIOR = ("level.c", "objfunc", "aim", "dmgtarget", "player_motion", "secondary_motion", "ai", "actor_mover", "bipmove", "objcoll", "collision",
          "gameplay", "campaign", "devices", "projectile", "weapon", "fp_weapon", "footstep", "corpse", "seat_view", "portal_door", "water")
CORTANA = ("cam_observer", "jet_glow", "fx", "matfx", "gallery", "cinematic", "camera", "render", "scene", "dynlight", "confetti", "frame_pace")


def owner_of(name: str) -> str:
    stem = name.rsplit("/", 1)[-1]
    if any(stem.startswith(p) or stem == p for p in CORTANA):
        return "cortana"
    if any(stem.startswith(p) or stem == p for p in SENIOR):
        return "senior"
    return "junior"


# --- libm -> SH4ZAM (third_party/sh4zam/include/sh4zam/shz_scalar.h, shz_trig.h)
LIBM = {
    "sqrtf": "shz_sqrtf", "sqrt": "shz_sqrtf (float)", "sinf": "shz_sinf", "sin": "shz_sinf (float)", "cosf": "shz_cosf", "cos": "shz_cosf (float)",
    "tanf": "shz_tanf", "tan": "shz_tanf (float)", "atan2f": "shz_atan2f", "atan2": "shz_atan2f (float)", "atanf": "shz_atanf", "atan": "shz_atanf (float)",
    "asinf": "shz_asinf", "asin": "shz_asinf (float)", "acosf": "shz_acosf", "acos": "shz_acosf (float)", "powf": "shz_powf", "pow": "shz_powf (float)",
    "expf": "shz_expf", "exp": "shz_expf (float)", "logf": "shz_logf", "log": "shz_logf (float)", "log2f": "shz_log2f", "log10f": "shz_log10f",
    "fabsf": "shz_fabsf", "fabs": "shz_fabsf (float)", "floorf": "shz_floorf", "floor": "shz_floorf (float)", "ceilf": "shz_ceilf", "ceil": "shz_ceilf (float)",
    "truncf": "shz_truncf", "roundf": "shz_roundf", "fmodf": "shz_fmodf", "fmod": "shz_fmodf (float)", "hypotf": "shz_hypotf", "hypot": "shz_hypotf (float)",
    "fminf": "shz_fminf", "fmaxf": "shz_fmaxf", "copysignf": "shz_copysignf", "cbrtf": "shz_cbrtf", "sincosf": "shz_sincosf", "cosh": "shz_coshf",
    "sinh": "shz_sinhf", "tanh": "shz_tanhf",
}
LIBM_RE = re.compile(r"(?<![\w.>])(" + "|".join(sorted(LIBM, key=len, reverse=True)) + r")\s*\(")

AX = r"(?:\[\s*%d\s*\]|\.\s*%s\b|->\s*%s\b)"   # index / member of component k


def comp(k):
    name = "xyz"[k]
    return AX % (k, name, name)


ID = r"[A-Za-z_][\w]*(?:\s*(?:\.|->)\s*\w+|\s*\[[^\]\[]*\])*"   # a.b, a->b, a[i], a[i].x
PATTERNS = []   # (kind, regex, SH4ZAM name)

# dot product: a.x*b.x + a.y*b.y (+ a.z*b.z), also a[0]*b[0] + a[1]*b[1]
PATTERNS.append(("dot", re.compile(r"\w+(?:\.|->)?\w*" + comp(0) + r"\s*\*\s*[\w.>\-\[\]]+" + comp(0) + r"\s*\+\s*[\w.>\-\[\]]+" + comp(1) + r"\s*\*\s*[\w.>\-\[\]]+" + comp(1)),
                 "shz_vec3_dot / shz_vec2_dot / shz_dot6f"))
# the same with a scalar product list: x*x + y*y (length squared)
PATTERNS.append(("length_sq", re.compile(r"\b(\w+)\s*\*\s*\1\s*\+\s*(\w+)\s*\*\s*\2\b"), "shz_vec2_magnitude_sqr / shz_vec3_magnitude_sqr / shz_mag_sqr3f"))
# cross product: a.y*b.z - a.z*b.y
PATTERNS.append(("cross", re.compile(comp(1) + r"\s*\*\s*[\w.>\-\[\]]+" + comp(2) + r"\s*-\s*[\w.>\-\[\]]+" + comp(2) + r"\s*\*\s*[\w.>\-\[\]]+" + comp(1)), "shz_vec3_cross"))
# lerp: a + (b - a) * t
PATTERNS.append(("lerp", re.compile(r"(" + ID + r")\s*\+\s*\(\s*(" + ID + r")\s*-\s*\1\s*\)\s*\*\s*(" + ID + r"|\d+\.\d*f?)"), "shz_lerpf / shz_vec3_lerp"))
# lerp: a * (1 - t) + b * t
PATTERNS.append(("lerp", re.compile(r"(" + ID + r")\s*\*\s*\(\s*1(?:\.0*f?)?\s*-\s*(" + ID + r")\s*\)\s*\+\s*(" + ID + r")\s*\*\s*\2\b"), "shz_lerpf / shz_vec3_lerp"))
# lerp, mirrored weights: x * w + y * (1 - w), (1 - t) * a + t * b, t * b + (1 - t) * a ... both terms carry the SAME weight w and its complement 1 - w (a backreference), in either order of the
# two terms and either order of the factors; a pair whose weights are not complementary (a * w + b * (1 - v)) is no lerp and is refused
ONE = r"1(?:\.0*f?)?"
CW = r"\(\s*" + ONE + r"\s*-\s*(?P=w)\s*\)"
W_DEF = r"(?P<w>" + ID + r")"
W_REF = r"(?P=w)"
A1, A2 = r"(?P<a>" + ID + r")", r"(?P<b>" + ID + r")"
for w_first in (True, False):
    for w_left in (True, False):       # weight factor on the left of its product
        for c_left in (True, False):   # (1 - w) on the left of its product
            if w_first:
                t1 = (W_DEF + r"\s*\*\s*" + A1) if w_left else (A1 + r"\s*\*\s*" + W_DEF)
                t2 = (CW + r"\s*\*\s*" + A2) if c_left else (A2 + r"\s*\*\s*" + CW)
            else:
                t1 = (r"\(\s*" + ONE + r"\s*-\s*" + W_DEF + r"\s*\)\s*\*\s*" + A1) if c_left else (A1 + r"\s*\*\s*\(\s*" + ONE + r"\s*-\s*" + W_DEF + r"\s*\)")
                t2 = (W_REF + r"\s*\*\s*" + A2) if w_left else (A2 + r"\s*\*\s*" + W_REF + r"(?![\w.\[>(])")
            if not w_first and not c_left and not w_left:
                continue   # a * (1 - w) + b * w: the rule above
            PATTERNS.append(("lerp", re.compile(r"(?<![\w.>\])])" + t1 + r"\s*\+\s*" + t2), "shz_lerpf / shz_vec3_lerp (mirrored weights)"))
# clamp: x < lo ? lo : (x > hi ? hi : x)  and  x > hi ? hi : (x < lo ? lo : x)
PATTERNS.append(("clamp", re.compile(r"\b(\w+)\s*<\s*([\w.]+)\s*\?\s*\2\s*:\s*\(?\s*\1\s*>\s*([\w.]+)\s*\?\s*\3\s*:\s*\1\b"), "shz_clampf / shz_saturatef"))
PATTERNS.append(("clamp", re.compile(r"\b(\w+)\s*>\s*([\w.]+)\s*\?\s*\2\s*:\s*\(?\s*\1\s*<\s*([\w.]+)\s*\?\s*\3\s*:\s*\1\b"), "shz_clampf / shz_saturatef"))
# abs: x < 0 ? -x : x
PATTERNS.append(("abs", re.compile(r"\(?\s*(" + ID + r")\s*<\s*0(?:\.0*f?)?\s*\)?\s*\?\s*-\s*\(?\s*\1\s*\)?\s*:\s*\1\b"), "shz_fabsf"))
# 1 / sqrtf(x)
PATTERNS.append(("inv_sqrt", re.compile(r"1(?:\.0*f?)?\s*/\s*\(?\s*(?:sqrtf|sqrt)\s*\("), "shz_inv_sqrtf"))
# smoothstep: t*t*(3 - 2*t)
PATTERNS.append(("smoothstep", re.compile(r"\b(\w+)\s*\*\s*\1\s*\*\s*\(\s*3(?:\.0*f?)?\s*-\s*2(?:\.0*f?)?\s*\*\s*\1\s*\)"), "shz_smoothstepf"))
# matrix multiply loop body: c[i][j] += a[i][k] * b[k][j]
PATTERNS.append(("matmul", re.compile(r"\+=\s*[\w.>\-]+\s*\[\s*\w+\s*\]\s*\[\s*\w+\s*\]\s*\*\s*[\w.>\-]+\s*\[\s*\w+\s*\]\s*\[\s*\w+\s*\]"), "shz_xmtrx_* / shz_matrix4x4_multiply"))
# normalize: v.x /= len (or *= inv)
PATTERNS.append(("normalize", re.compile(r"(" + ID + r")" + comp(0) + r"\s*\*?/?=\s*\w*(?:len|inv|mag)\w*\s*;\s*\1" + comp(1) + r"\s*\*?/?=\s*\w*(?:len|inv|mag)\w*"), "shz_vec3_normalize / shz_vec2_normalize"))


def blank(text: str) -> str:
    """Comments and string / char literals replaced by spaces; newlines kept so line numbers stay."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        two = text[i:i + 2]
        if two == "//":
            while i < n and text[i] != "\n":
                out.append(" ")
                i += 1
        elif two == "/*":
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("".join(ch if ch == "\n" else " " for ch in text[i:j]))
            i = j
        elif c in "\"'":
            q, j = c, i + 1
            while j < n and text[j] != q:
                j += 2 if text[j] == "\\" else 1
            j = min(j + 1, n)
            out.append("".join(ch if ch == "\n" else " " for ch in text[i:j]))
            i = j
        else:
            out.append(c)
            i += 1
    return "".join(out)


def scan_text(text: str, name: str = "x.c") -> list:
    """Hits of one source text: dicts with file, line, kind, text, sh4zam, owner."""
    clean = blank(text)
    raw = text.split("\n")
    lines = clean.split("\n")
    hits = []
    for no, line in enumerate(lines, 1):
        for m in LIBM_RE.finditer(line):
            hits.append({"file": name, "line": no, "kind": "libm:" + m.group(1), "text": raw[no - 1].strip()[:140], "sh4zam": LIBM[m.group(1)], "owner": owner_of(name)})
        # patterns see the statement: this line plus the next two joined (a product split over lines), reported on the first line
        if "*" not in line and "?" not in line and "/" not in line:
            continue   # every pattern needs a product, a ?: or a division on its first line
        window = " ".join(lines[no - 1:no + 2])
        seen = set()
        for kind, rx, fix in PATTERNS:
            m = rx.search(window)
            if m and m.start() < len(line) + 1 and (kind, m.start()) not in seen:
                seen.add((kind, m.start()))
                hits.append({"file": name, "line": no, "kind": kind, "text": raw[no - 1].strip()[:140], "sh4zam": fix, "owner": owner_of(name)})
    return hits


def scan_tree(root: Path, file_filter: str = "") -> list:
    hits = []
    for path in sorted((root / "src").glob("*.[ch]")):
        rel = path.relative_to(root).as_posix()
        if file_filter and file_filter not in rel:
            continue
        hits.extend(scan_text(path.read_text(encoding="utf-8", errors="replace"), rel))
    return hits


def load_allowed(root: Path) -> list:
    path = root / "tests" / "sh4zam_allowed.json"
    return json.loads(path.read_text(encoding="utf-8")).get("allowed", []) if path.is_file() else []


def load_pins(root: Path) -> dict:
    path = root / "tests" / "sh4zam_pending.json"
    return json.loads(path.read_text(encoding="utf-8")).get("pending", {}) if path.is_file() else {}


def open_counts(hits: list) -> dict:
    out = {}
    for h in hits:
        if not h.get("allowed"):
            out[h["file"]] = out.get(h["file"], 0) + 1
    return dict(sorted(out.items()))


def is_allowed(hit: dict, allowed: list) -> bool:
    return any(a["file"] == hit["file"] and a["kind"] == hit["kind"] and a["contains"] in hit["text"] for a in allowed)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--root", type=Path, default=ROOT)
    ap.add_argument("--owner", choices=("senior", "cortana", "junior"))
    ap.add_argument("--file", default="")
    ap.add_argument("--kind", default="", help="only kinds starting with this (libm, dot, cross, lerp, clamp, abs, ...)")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--summary", action="store_true")
    ap.add_argument("--check", action="store_true", help="exit 1 when a hit is neither allowed (tests/sh4zam_allowed.json) nor inside the pinned per-file count")
    ap.add_argument("--write-pins", action="store_true", help="rewrite tests/sh4zam_pending.json from the current open counts (lowering only)")
    args = ap.parse_args(argv)
    hits = scan_tree(args.root, args.file)
    if args.owner:
        hits = [h for h in hits if h["owner"] == args.owner]
    if args.kind:
        hits = [h for h in hits if h["kind"].startswith(args.kind)]
    allowed = load_allowed(args.root)
    for h in hits:
        h["allowed"] = is_allowed(h, allowed)
    open_hits = [h for h in hits if not h["allowed"]]
    if args.json:
        print(json.dumps(hits, indent=1))
    elif args.summary:
        per = {}
        for h in open_hits:
            per[h["file"]] = per.get(h["file"], 0) + 1
        for f, n in sorted(per.items(), key=lambda kv: (-kv[1], kv[0])):
            print(f"{n:4d}  {owner_of(f):7s} {f}")
        print(f"{len(open_hits)} open hits in {len(per)} files ({len(hits) - len(open_hits)} allowed)")
    else:
        for h in hits:
            print(f"{h['file']}:{h['line']}: {h['kind']:14s} {'ALLOWED ' if h['allowed'] else ''}-> {h['sh4zam']}\n    {h['text']}")
        print(f"\n{len(open_hits)} open hits ({len(hits) - len(open_hits)} allowed)")
    if args.write_pins:
        pins = open_counts(hits)
        (args.root / "tests" / "sh4zam_pending.json").write_text(json.dumps({"_note": "open hand-written-math hits per src file, pinned by tests/test_sh4zam_scan.py: a count may only go DOWN",
                                                                           "pending": pins}, indent=1) + "\n", encoding="utf-8", newline="\n")
        print(f"pinned {sum(pins.values())} hits in {len(pins)} files")
    if args.check:
        pins, over = load_pins(args.root), []
        for f, n in open_counts(hits).items():
            if n > pins.get(f, 0):
                over.append(f"{f}: {n} open hits, pinned {pins.get(f, 0)}")
        print("\n".join(over) if over else "within the pins")
        return 1 if over else 0
    return 0


if __name__ == "__main__":
    sys.exit(main())
