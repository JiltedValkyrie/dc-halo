"""Host-only VRAM predictor for the gameplay load (P0 b12/b14). No src change.

What it can say exactly: the SHRINK CAPACITY of each map (how many KB level.c fit_shrink_one can still recover from the world textures down to FIT_MIN_SIDE 64),
from the staged assets_build/<map>/bitmaps.json. What it can say for a map with a serial log: the shortfall (the textures that failed + the lazy reserve against the free
VRAM at that moment), and whether the F112 retry (a failed upload at the load shrinks the largest world map one level and retries) covers it.

Calibration (b12 log, 20261031-v0.5.0b12-1310): a30a 5 upload fails (pelican_bay 23, c_dropship 23, lifepod_burn 23, cyborg hands 23, cubemap mirror 42 KB) with 35 KB free,
end of load 460 KB free against the 448 KB lazy reserve, 'fit levels 32 saved 512 KB'; b30a 6 fails (warthog 23, warthog chaingun 23, c_dropship 23, hands 23, cyborg body 23,
cubemap 42 KB) with 36 KB free, 448 KB free, 'fit levels 29 saved 464 KB'. A map with no log has no demand figure here (the loaded set is the BSP materials + placed models + cards,
not the pak): run it once and add its numbers to LOGS.

Usage: python tools/vram_predict.py [map ...]"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FIT_MIN_SIDE = 64
LAZY_RESERVE_KB = 448
MAPS = "a10 a30 a50 b30 b40 c10 c20 c40 d20 d40".split()
# map: (free KB when the first must-have texture failed, [KB asked by each failed upload], fit levels, KB saved by the fit ladder at the end of the b12 load)
LOGS = {
    "a30": (35, [23, 23, 23, 23, 42], 32, 512),
    "b30": (36, [23, 23, 23, 23, 23, 42], 29, 464),
}


def aligned(n):
    return (n + 31) // 32 * 32


def capacity_kb(name):
    """KB the shrink ladder can free from this map's world textures (levels\\ entries, halved down to FIT_MIN_SIDE): an upper bound, every material texture loaded."""
    rows = json.loads((ROOT / "assets_build" / name / "bitmaps.json").read_text(encoding="utf-8"))
    total = 0
    count = 0
    for r in rows:
        if not r["name"].startswith("levels\\"):
            continue
        for d in r["data"]:
            if "bytes" not in d or d.get("height") or not (d["flags"] & 4) or d.get("mips", 0) < 2 or d["side"] <= FIT_MIN_SIDE:
                continue
            levels, side = 0, d["side"]
            while side > FIT_MIN_SIDE:
                side //= 2
                levels += 1
            total += aligned(d["bytes"]) * (1 - 4.0 ** -levels)
            count += levels
    return total / 1024.0, count


def main(argv):
    maps = argv or MAPS
    print(f"{'map':4} {'capacity KB':>11} {'levels':>6} | {'log: asked KB':>13} {'free KB':>8} {'reserve gap KB':>14} {'b14 fails':>9}")
    for m in maps:
        if not (ROOT / "assets_build" / m / "bitmaps.json").is_file():
            print(f"{m:4} (no bitmaps.json)")
            continue
        cap, levels = capacity_kb(m)
        if m in LOGS:
            free, asked, _, _ = LOGS[m]
            short = max(0, sum(asked) - free)
            verdict = "0" if cap >= short + LAZY_RESERVE_KB else f"{len(asked)}"
            print(f"{m:4} {cap:11.0f} {levels:6d} | {sum(asked):13d} {free:8d} {short:14d} {verdict:>9}")
        else:
            print(f"{m:4} {cap:11.0f} {levels:6d} | {'no log':>13} {'-':>8} {'-':>14} {'?':>9}")


if __name__ == "__main__":
    main(sys.argv[1:])
