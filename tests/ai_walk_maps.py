"""Old mover against OpenCE's biped mover over every BSP of every map that has an ai.bin (tests/ai_walk_test.c, AI_MOVER=old|bip).

  python tests/ai_walk_maps.py [map ...]          one line per BSP and the totals per map; AI_WALK_MAPS_CSV=path writes every number

The harness walks real firing-position legs (walk, shooting marine, shooting grunt) and runs the real encounters of ai.bin through the REAL gameplay.c + ai.c + ai_nav.c
+ collision.c, with level.c's actor_move replaced by the old path or the OpenCE mover (src/actor_mover.c). HOST x86-64 numbers; the Dreamcast was not timed.
Used for docs/PERF_NOTES.md "Actors on OpenCE's mover" (arrival and stuck numbers old vs new per map, microseconds per actor step and per steering probe)."""
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCES = ["tests/ai_walk_test.c", "src/ai.c", "src/ai_nav.c", "src/campaign.c", "src/gameplay.c", "src/weapon.c", "src/collision.c", "src/actor_mover.c", "src/bipmove.c", "src/objcoll.c"]
KEYS = ["leg_count", "walk_legs", "walk_arrived", "walk_blocked", "walk_thwarted", "fight_legs", "fight_arrived", "fight_blocked", "fight_thwarted", "fightgrunt_legs",
        "fightgrunt_arrived", "fightgrunt_thwarted", "enc_runs", "enc_actors", "enc_stuck_ticks", "enc_blocked", "enc_thwarted", "enc_moved_ticks", "step_calls", "step_us_mean",
        "probe_calls", "probe_us_mean", "mover_resets"]


def compiler():
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc and os.name == "nt" and Path("C:/msys64/mingw64/bin/gcc.exe").exists():
        cc = "C:/msys64/mingw64/bin/gcc.exe"
    return cc


def build(directory):
    cc = compiler()
    binary = Path(directory) / ("ai_walk" + (".exe" if os.name == "nt" else ""))
    env = os.environ.copy()
    env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
    subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc", "-Ithird_party/SH4DER-PVR/third_party/sh4zam/include", "-Dmemalign(a,n)=malloc(n)", *SOURCES, "-lm", "-o", str(binary)],
                   cwd=ROOT, env=env, check=True)
    return binary, env


def run(binary, env, bsp, mover):
    d = ROOT / "assets_build" / bsp[0] / "bsp"
    ai = ROOT / "assets_build" / bsp[0] / "campaign" / "ai.bin"
    e = dict(env, AI_MOVER=mover)
    out = subprocess.run([str(binary), str(d / f"{bsp[1]}.dcc"), str(d / f"{bsp[1]}.dcb"), str(d / f"{bsp[1]}.dcv"), str(ai)], cwd=ROOT, env=e, capture_output=True, text=True)
    values = {}
    for line in out.stdout.splitlines():
        parts = line.split()
        if len(parts) == 2:
            try:
                values[parts[0]] = float(parts[1])
            except ValueError:
                pass
    values["ok"] = out.returncode == 0
    return values


def targets(maps):
    found = []
    for name in maps:
        base = ROOT / "assets_build" / name
        index = base / "bsp" / "bsp_index.json"
        if not (base / "campaign" / "ai.bin").exists() or not index.exists():
            continue
        for bsp in json.loads(index.read_text(encoding="utf-8")):
            if all((base / "bsp" / f"{bsp}{s}").exists() for s in (".dcc", ".dcb", ".dcv", ".dcm")):
                found.append((name, bsp))
    return found


def main(argv):
    maps = argv or ["a10", "a30", "a50", "b30", "b40"]
    todo = targets(maps)
    rows = []
    with tempfile.TemporaryDirectory() as temp:
        binary, env = build(temp)
        for bsp in todo:
            old, new = run(binary, env, bsp, "old"), run(binary, env, bsp, "bip")
            rows.append((bsp, old, new))
            if not old.get("leg_count"):
                continue
            legs = old["walk_legs"] + old["fight_legs"] + old["fightgrunt_legs"]
            arrived_old = old["walk_arrived"] + old["fight_arrived"] + old["fightgrunt_arrived"]
            arrived_new = new["walk_arrived"] + new["fight_arrived"] + new["fightgrunt_arrived"]
            print(f"{bsp[0]:4} {bsp[1]:14} legs {int(legs):4}  arrived old {int(arrived_old):4} new {int(arrived_new):4}  stuck(thwarted) old {int(old['walk_thwarted'] + old['fight_thwarted'] + old['fightgrunt_thwarted']):5} "
                  f"new {int(new['walk_thwarted'] + new['fight_thwarted'] + new['fightgrunt_thwarted']):5}  enc stuck ticks old {int(old['enc_stuck_ticks']):6} new {int(new['enc_stuck_ticks']):6}  "
                  f"step us {old['step_us_mean']:.2f} -> {new['step_us_mean']:.2f}  probe us {old['probe_us_mean']:.1f} -> {new['probe_us_mean']:.1f}  ok {old['ok']} {new['ok']}", flush=True)
    print()
    totals = {}
    for (name, bsp), old, new in rows:
        t = totals.setdefault(name, {k: [0.0, 0.0] for k in ("legs", "arrived", "blocked", "thwarted", "enc_stuck", "enc_ticks", "step_calls", "step_us", "probe_calls", "probe_us")})
        for i, r in enumerate((old, new)):
            t["legs"][i] += r.get("walk_legs", 0) + r.get("fight_legs", 0) + r.get("fightgrunt_legs", 0)
            t["arrived"][i] += r.get("walk_arrived", 0) + r.get("fight_arrived", 0) + r.get("fightgrunt_arrived", 0)
            t["blocked"][i] += r.get("walk_blocked", 0) + r.get("fight_blocked", 0) + r.get("fightgrunt_blocked", 0)
            t["thwarted"][i] += r.get("walk_thwarted", 0) + r.get("fight_thwarted", 0) + r.get("fightgrunt_thwarted", 0)
            t["enc_stuck"][i] += r.get("enc_stuck_ticks", 0)
            t["enc_ticks"][i] += r.get("enc_moved_ticks", 0)
            t["step_calls"][i] += r.get("step_calls", 0)
            t["step_us"][i] += r.get("step_calls", 0) * r.get("step_us_mean", 0)
            t["probe_calls"][i] += r.get("probe_calls", 0)
            t["probe_us"][i] += r.get("probe_calls", 0) * r.get("probe_us_mean", 0)
    grand = {k: [0.0, 0.0] for k in ("legs", "arrived", "blocked", "thwarted", "enc_stuck", "step_calls", "step_us", "probe_calls", "probe_us")}
    for name, t in totals.items():
        print(f"{name}: legs {int(t['legs'][0])}  arrived old {int(t['arrived'][0])} new {int(t['arrived'][1])}  blocked old {int(t['blocked'][0])} new {int(t['blocked'][1])}  "
              f"thwarted old {int(t['thwarted'][0])} new {int(t['thwarted'][1])}  encounter stuck ticks old {int(t['enc_stuck'][0])} new {int(t['enc_stuck'][1])}  "
              f"step us {t['step_us'][0] / max(1, t['step_calls'][0]):.2f} -> {t['step_us'][1] / max(1, t['step_calls'][1]):.2f}  "
              f"probe us {t['probe_us'][0] / max(1, t['probe_calls'][0]):.1f} -> {t['probe_us'][1] / max(1, t['probe_calls'][1]):.1f}  probes {int(t['probe_calls'][0])} -> {int(t['probe_calls'][1])}")
        for k in grand:
            for i in range(2):
                grand[k][i] += t[k][i]
    g = grand
    print(f"ALL: legs {int(g['legs'][0])}  arrived old {int(g['arrived'][0])} new {int(g['arrived'][1])}  blocked old {int(g['blocked'][0])} new {int(g['blocked'][1])}  "
          f"thwarted old {int(g['thwarted'][0])} new {int(g['thwarted'][1])}  encounter stuck ticks old {int(g['enc_stuck'][0])} new {int(g['enc_stuck'][1])}  "
          f"step us {g['step_us'][0] / max(1, g['step_calls'][0]):.2f} -> {g['step_us'][1] / max(1, g['step_calls'][1]):.2f}  "
          f"probe us {g['probe_us'][0] / max(1, g['probe_calls'][0]):.1f} -> {g['probe_us'][1] / max(1, g['probe_calls'][1]):.1f}")
    csv = os.environ.get("AI_WALK_MAPS_CSV")
    if csv:
        with open(csv, "w", encoding="utf-8") as f:
            f.write("map,bsp,mover," + ",".join(KEYS) + "\n")
            for (name, bsp), old, new in rows:
                for label, r in (("old", old), ("bip", new)):
                    f.write(f"{name},{bsp},{label}," + ",".join(str(r.get(k, "")) for k in KEYS) + "\n")


if __name__ == "__main__":
    main(sys.argv[1:])
