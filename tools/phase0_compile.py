#!/usr/bin/env python3
"""Phase 0: syntax-check every OpenCE game source with the Dreamcast compiler (kos-cc).

Counts errors per file and per message so we can size the porting work.
Run inside the KOS environment (tools/phase0-compile.sh does that).
Env: HALO_DECOMP (OpenCE checkout), optional OUT_DIR (default build/phase0).
"""
import json
import os
import re
import shlex
import subprocess
import sys
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

decomp = Path(os.environ["HALO_DECOMP"])
here = Path(os.environ.get("HALO_DC_ROOT", Path(__file__).resolve().parent.parent))
out = Path(os.environ.get("OUT_DIR", "build/phase0"))
out.mkdir(parents=True, exist_ok=True)
cfg = json.loads((decomp / "port/linux/port.json").read_text(encoding="utf-8"))
game = cfg["game"]
root = decomp / game["root"]
excl = [decomp / e for e in game["exclude"]]


def excluded(p):
    return any(p == e or (str(e).endswith(("/", "\\")) and e in p.parents) or e in p.parents for e in excl)


sources = sorted(p for p in root.rglob("*.c") if not excluded(p))
extra = [Path(os.environ["SH4ZAM_INC"])] if os.environ.get("SH4ZAM_INC") else []
sem = out.resolve() / "halo_msvc_semantics.h"
subprocess.run([sys.executable, "tools/linux_msvc_semantics.py", "--output", str(sem), "--all-inlines",
                "--tags", "source", "--inlines", "source", "--inlines", "port/include/xdk"],
               cwd=decomp, check=True)
flags = [
    "-fsyntax-only", "-std=gnu89", "-fms-extensions", "-fshort-wchar", "-w",
    "-D__STRICT_ANSI__", "-DHALO_ARM64_GUEST",
    f"-I{here / 'port/dreamcast/include'}", f"-I{decomp / 'port/linux/include'}", f"-I{decomp / 'port/include'}",
    f"-include{here / 'port/dreamcast/include/halo_dc_prefix.h'}", f"-include{sem}",
    f"-iquote{decomp / 'port/linux/game'}", f"-idirafter{decomp / 'port/include/xdk'}",
    *[f"-D{d}" for d in game["defines"]],
    *[f"-I{decomp / d}" for d in game["include_dirs"]],
]


CC = os.environ["KOS_CC"]
CC_FLAGS = shlex.split(os.environ.get("KOS_CFLAGS", ""))


def run(src):
    r = subprocess.run([CC, *CC_FLAGS, *flags, str(src)], capture_output=True, text=True, errors="replace")
    errs = [l for l in r.stderr.splitlines() if re.search(r"\berror:|fatal error:", l)]
    return src, errs


results = []
with ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as ex:
    results = list(ex.map(run, sources))

msgs = Counter()
for _, errs in results:
    for e in errs:
        m = re.search(r"(?:fatal )?error: (.*)", e)
        msgs[re.sub(r"'[^']*'|\"[^\"]*\"|‘[^’]*’", "X", m.group(1)) if m else e] += 1

ok = sum(1 for _, e in results if not e)
lines = [f"files: {len(results)}  clean: {ok}  failing: {len(results) - ok}  total errors: {sum(len(e) for _, e in results)}", ""]
lines += ["Top error kinds:"] + [f"{n:6d}  {m}" for m, n in msgs.most_common(40)]
lines += ["", "Worst files:"] + [f"{len(e):5d}  {s.relative_to(decomp)}" for s, e in sorted(results, key=lambda x: -len(x[1]))[:25] if e]
(out / "summary.txt").write_text("\n".join(lines), encoding="utf-8")
(out / "errors.txt").write_text("\n".join(l for _, e in results for l in e), encoding="utf-8")
print("\n".join(lines))
