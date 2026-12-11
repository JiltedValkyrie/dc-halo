"""Game code must use the fast SH-4 routines, never the slow libc ones.

Scans every C source and header under src/ (comments and strings removed) for calls
that have a SH4ZAM or KOSMATHS replacement, plus a few other slow patterns.

memcpy, memmove, memset and the KOS texture copies are never allowed:
shz_memcpy takes any alignment and size.

For the other rules old code still has hits, so each file has a fixed allowance in
tests/fast_paths_baseline.json. The test fails when:
  - a file gains a hit (new slow code), or
  - a file has fewer hits than its allowance (lower the allowance, so it never grows back).

After removing hits, lower the allowances with:
    python tests/test_fast_paths.py --update
--update never raises an allowance or adds a new one.
"""
import json
import re
import sys
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BASELINE = ROOT / "tests" / "fast_paths_baseline.json"
SOURCES = ("src/**/*.c", "src/**/*.h")
ZERO_ALLOWANCE = re.compile(r"(^|/)(mp_)?h2_[^/]*\.[ch]$")   # Halo 2 code: no allowance at all

SH4ZAM_MATH = (
    "sqrtf", "sinf", "cosf", "tanf", "asinf", "acosf", "atanf", "atan2f",
    "powf", "expf", "logf", "log2f", "floorf", "ceilf", "roundf", "truncf",
    "fmodf", "fabsf", "hypotf", "fmaf", "copysignf", "remainderf",
)
DOUBLE_MATH = (
    "sqrt", "sin", "cos", "tan", "asin", "acos", "atan", "atan2",
    "pow", "exp", "log", "log2", "floor", "ceil", "round", "trunc", "fmod", "fabs",
)

# (rule name, pattern, what to use instead)
RULES = (
    ("memcpy", r"\bmemcpy\s*\(", "shz_memcpy / shz_memcpy4..128 / shz_sq_memcpy32"),
    ("memmove", r"\bmemmove\s*\(", "shz_memmove"),
    ("memset", r"\bmemset\s*\(", "shz_memset / shz_memset2/4/32"),
    ("libm float", r"\b(?:%s)\s*\(" % "|".join(SH4ZAM_MATH), "the shz_ function of the same name"),
    ("libm double", r"\b(?:%s)\s*\(" % "|".join(DOUBLE_MATH), "the shz_ float function"),
    ("divide by cast", r"/\s*\(float\)", "shz_divf, or shz_invf once and multiply"),
    ("sprintf", r"\bs?n?printf\s*\(\s*[a-z_]+\s*,", "format once at load, not in a frame"),
    ("KOS texture copy", r"\b(?:pvr_txr_load\w*|sq_cpy)\s*\(",
     "PVR DMA: sh4der_pvrx_vram_upload to VRAM, sh4der_pvrx_vram_download from VRAM"),
)
NEVER = ("memcpy", "memmove", "memset", "KOS texture copy")   # no allowance in any file
NOT_A_MEMBER = r"(?<![\w.])(?<!->)"   # ops->floor(...) is a struct member, not the libc call
COMPILED = tuple((name, re.compile(NOT_A_MEMBER + pat), fix) for name, pat, fix in RULES)

COMMENT_OR_STRING = re.compile(
    r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'',
    re.S,
)


def blank(match):
    """Keep newlines so line numbers stay right; drop everything else in the match."""
    return re.sub(r"[^\n]", " ", match.group(0))


def code_only(text):
    return COMMENT_OR_STRING.sub(blank, text)


def source_files():
    seen = set()
    for pattern in SOURCES:
        for path in ROOT.glob(pattern):
            seen.add(path)
    return sorted(seen)


def scan():
    """{(file, rule): count} and [(file, line, rule, fix)] for every hit."""
    counts, hits = Counter(), []
    for path in source_files():
        rel = path.relative_to(ROOT).as_posix()
        text = code_only(path.read_text(encoding="utf-8", errors="replace"))
        for number, line in enumerate(text.splitlines(), 1):
            for name, pattern, fix in COMPILED:
                for _ in pattern.finditer(line):
                    counts[(rel, name)] += 1
                    hits.append((rel, number, name, fix))
    return counts, hits


def load_baseline():
    if not BASELINE.exists():
        return {}
    rows = json.loads(BASELINE.read_text(encoding="utf-8"))
    return {(row["file"], row["rule"]): row["count"] for row in rows}


def save_baseline(counts):
    """Write the allowances. Once a baseline exists, an allowance only ever goes down."""
    old = load_baseline()
    if BASELINE.exists():
        counts = {key: min(n, counts.get(key, 0)) for key, n in old.items()}
    counts = {key: n for key, n in counts.items() if n and key[1] not in NEVER}
    rows = [
        {"file": file, "rule": rule, "count": count}
        for (file, rule), count in sorted(counts.items())
    ]
    BASELINE.write_text(json.dumps(rows, indent=1) + "\n", encoding="utf-8")


class FastPaths(unittest.TestCase):
    def test_no_new_slow_calls(self):
        counts, hits = scan()
        allowed = load_baseline()
        grown = [key for key, n in counts.items() if n > allowed.get(key, 0)]
        lines = []
        for file, rule in sorted(grown):
            lines.append(f"{file}: {rule} {counts[(file, rule)]}, allowed "
                         f"{allowed.get((file, rule), 0)}")
            for hit_file, number, hit_rule, fix in hits:
                if hit_file == file and hit_rule == rule:
                    lines.append(f"    line {number}: use {fix}")
        self.assertFalse(grown, "new slow calls:\n" + "\n".join(lines))

    def test_no_libc_copies(self):
        _, hits = scan()
        bad = [h for h in hits if h[2] in NEVER]
        files = sorted({h[0] for h in bad})
        lines = [f"{f}: {sum(1 for h in bad if h[0] == f)}" for f in files]
        self.assertFalse(bad, f"{len(bad)} slow copies, use shz_mem.h or SH4DER-PVR:\n"
                         + "\n".join(lines))

    def test_halo2_code_has_none(self):
        _, hits = scan()
        bad = [h for h in hits if ZERO_ALLOWANCE.search(h[0])]
        lines = [f"{file} line {number}: {rule}, use {fix}" for file, number, rule, fix in bad]
        self.assertFalse(bad, "Halo 2 code with slow calls:\n" + "\n".join(lines))
        allowed = [key for key in load_baseline() if ZERO_ALLOWANCE.search(key[0])]
        self.assertFalse(allowed, f"Halo 2 files may not have an allowance: {allowed}")

    def test_allowance_follows_removals(self):
        counts, _ = scan()
        allowed = load_baseline()
        stale = [key for key, n in allowed.items() if counts.get(key, 0) < n]
        lines = [
            f"{file}: {rule} now {counts.get((file, rule), 0)}, allowance {allowed[(file, rule)]}"
            for file, rule in sorted(stale)
        ]
        self.assertFalse(stale, "lower the allowance (--update):\n" + "\n".join(lines))

    def test_every_game_file_includes_dce_mem(self):
        """The copies the compiler makes itself (struct copies, fill loops) reach SH4ZAM only
        in a file that includes dce_mem.h."""
        include = re.compile(r'^\s*#\s*include\s*"(\.\./)*dce_mem\.h"', re.M)
        missing = [
            path.relative_to(ROOT).as_posix()
            for path in sorted(ROOT.glob("src/**/*.c"))
            if path.name != "dce_mem.c"
            and not include.search(path.read_text(encoding="utf-8", errors="replace"))
        ]
        self.assertFalse(missing, "add #include \"dce_mem.h\":\n" + "\n".join(missing))


if __name__ == "__main__":
    if "--update" in sys.argv:
        save_baseline(scan()[0])
        print(f"wrote {BASELINE.relative_to(ROOT)}")
    else:
        unittest.main()
