"""Serial log check (Junior, QA): one PASS / FAIL / NONE line per boot check of a b-image log (Parity's Flycast logs, real hardware logs).

    python tools/log_check.py LOG [LOG ...]        exit 1 when any check is FAIL

Checks (rows are the ones the build prints; a NONE means the row is not in the log, which is not a failure by itself):
  VIDEO     `VIDEO preset=<name> res=<WxH> AA=<n> draw=<mode>` present (the settings label of every cost cell)
  HEAP      each `HEAP after load: free N KB`: FAIL under the 2048 KB gameplay gate (docs: gameplay map end load under 2 MB free)
  VRAM      each `VRAM LEDGER: end of load: N KB free (reserve R KB)`: FAIL when N < R
  UPFAIL    no `Texture upload failed` row
  BOMBARD   `BOMBARD tag T range R matched K`: FAIL when K = 0 (F-BOMBARD boot check: K > 0 on b40); NONE on a log of another map
  START     `START POINT: opening ran quiet, N ticks, ended|cap, M ms`: FAIL on `cap` (the quiet opening hit its tick cap)
  PLAYERPOS `PLAYERPOS x y z yaw=.. map=..` present and finite
  SFX       info only: the `SFX block ... NOT loaded` count and the last AICA resident / budget
"""
import math
import re
import sys
from pathlib import Path

GATE_KB = 2048


def read(path):
    return Path(path).read_text(encoding="utf-8", errors="replace")


def check(text):
    """-> list of (status, name, detail); status is PASS, FAIL, NONE or INFO."""
    out = []
    video = re.findall(r"^VIDEO preset=(\S+) res=(\S+) AA=(\S+) draw=(\S+)", text, re.M)
    if video:
        labels = sorted(set(video))
        out.append(("PASS", "VIDEO", "; ".join("preset=%s res=%s AA=%s draw=%s" % v for v in labels)))
    else:
        out.append(("NONE", "VIDEO", "no VIDEO preset= row (image older than b5)"))

    heaps = [int(n) for n in re.findall(r"^HEAP after load: free (\d+) KB", text, re.M)]
    if heaps:
        low = [h for h in heaps if h < GATE_KB]
        out.append(("FAIL" if low else "PASS", "HEAP", "loads free KB " + ", ".join(map(str, heaps)) + (f"; under the {GATE_KB} KB gate: " + ", ".join(map(str, low)) if low else "")))
    else:
        out.append(("NONE", "HEAP", "no HEAP after load row"))

    ledgers = re.findall(r"^VRAM LEDGER: end of load: (\d+) KB free \(reserve (\d+) KB\)", text, re.M)
    if ledgers:
        under = [f"{f}<{r}" for f, r in ledgers if int(f) < int(r)]
        out.append(("FAIL" if under else "PASS", "VRAM", "free KB " + ", ".join(f for f, _ in ledgers) + (" under reserve: " + ", ".join(under) if under else "")))
    else:
        out.append(("NONE", "VRAM", "no VRAM LEDGER end-of-load row"))

    fails = len(re.findall(r"Texture upload failed", text))
    out.append(("FAIL" if fails else "PASS", "UPFAIL", f"{fails} Texture upload failed rows"))

    bombs = re.findall(r"^BOMBARD tag (\d+) range ([\d.]+) matched (\d+)", text, re.M)
    if bombs:
        bad = [b for b in bombs if int(b[2]) == 0]
        out.append(("FAIL" if bad else "PASS", "BOMBARD", "; ".join(f"tag {t} range {r} matched {k}" for t, r, k in bombs) + (" (K=0: no shell matched)" if bad else "")))
    else:
        out.append(("NONE", "BOMBARD", "no BOMBARD row (not a b40 log, or ai.bin v2)"))

    if bombs:
        out.append(("INFO", "BOMBARD_ROW", "range/tag present: " + "; ".join(f"tag {t} range {r}" for t, r, _ in bombs)))
    starts = re.findall(r"^START POINT: opening ran quiet, (\d+) ticks, (\w+), (\d+) ms", text, re.M)
    if starts:
        capped = [s for s in starts if s[1] != "ended"]
        out.append(("FAIL" if capped else "PASS", "START", "; ".join(f"{t} ticks {e} {m} ms" for t, e, m in starts)))
    else:
        out.append(("NONE", "START", "no START POINT row"))

    pos = re.findall(r"^PLAYERPOS (\S+) (\S+) (\S+) yaw=(\S+) map=(\S+)", text, re.M)
    if pos:
        try:
            ok = all(math.isfinite(float(v)) for p in pos for v in p[:4])
        except ValueError:
            ok = False
        maps = sorted({p[4] for p in pos})
        out.append(("PASS" if ok else "FAIL", "PLAYERPOS", f"{len(pos)} rows, maps {', '.join(maps)}"))
    else:
        out.append(("NONE", "PLAYERPOS", "no PLAYERPOS row"))

    traffic = len(re.findall(r"^NET [AB] ms=", text, re.M))
    match = len(re.findall(r"^NET [AB] match ", text, re.M))
    out.append(("INFO", "NET", f"{traffic} traffic rows, {match} match rows; not gameplay proof"))

    blocks = re.findall(r"^SFX block (\S+) .*NOT loaded", text, re.M)
    aica = re.findall(r"resident (\d+) KB, budget (\d+) KB", text)
    out.append(("INFO", "SFX", f"{len(blocks)} blocks not loaded" + (f"; AICA {aica[-1][0]} / {aica[-1][1]} KB" if aica else "")))
    return out


def main(argv):
    if not argv:
        print(__doc__)
        return 2
    bad = 0
    for path in argv:
        print(f"== {Path(path).name}")
        for status, name, detail in check(read(path)):
            print(f"  [{status}] {name}: {detail}")
            bad += status == "FAIL"
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
