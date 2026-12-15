"""Worst-case first-use VRAM of a match (#574): every texture a match can upload after its load, per Halo CE map and per Halo 2 arena.

A match uploads the world, the HUD and the models at its load; gun, effect and decal pictures upload the first time they are drawn (src/level.c lazy_reserve_decide
counts the effects\\ and weapons\\ ones). This tool walks the tags a match can reach and adds up those pictures:
  Halo CE map    the scenario's netgame and starting equipment, its vehicle, weapon and equipment palettes, and the globals' multiplayer information, grenades,
                 materials (bullet impacts), falling damage and first person interface, followed through every tag reference; the effects\\ and weapons\\ pictures reached.
  Halo 2 arena   the same globals and vehicle palette of the host map, the Halo CE items the arena's rows name (export_netgame_h2 swaps), the Halo 2 guns the arena
                 places or starts with (their pictures in bitmaps.pak, h2_weapon_model BITMAP_TAG_BASE + 64 x gun), one colour of the Halo 2 arms, the gun icons and the body.
                 Its imported Halo CE vehicles (mp_maps.MP_VEHICLE_ARENAS: the Banshee,
                 the Wraith) are walked in their donor map, from the vehicle and its gun.
                 The Halo 2 gun turret is not: it has no effects\\ or weapons\\ pictures.
  Ocean         Zanzibar's sky reflection (256 x 256 RGB565, 128 KB) and Damnation's (64 x 64, 8 KB), uploaded on the first water frame (src/level.c og_env).
A picture counts whole (every bitmap of its tag), rounded to 32 B as the PVR allocates.

In play a picture that does not fit pushes out the one drawn longest ago, which comes back
later from its RAM copy (src/level.c tex_make_room, the TEX RAM copy made at the end of the
load). So a demand over the free VRAM is covered when the RAM copy holds every first-use
picture; a picture is missing for a frame only when it has no RAM copy, or when one fight draws
more than the free VRAM within a few frames.

  python tools/assets/mp_vram_demand.py [--logs DIR] [map ...]
      the table per map: demand, the end-of-load free VRAM and how much the demand is over it, and
      whether the RAM copy covers it, from the newest serial log in DIR that loaded the map (DIR
      default: the launcher's serial log folder). tools/stage_discs.py prints it when it stages the
      MP maps; it never refuses an image.
"""
import json
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
CAP = 1056 * 1024   # the largest demand the match reserve holds (the whole effects\ + weapons\ pool of a host's bitmaps.pak)
LAZY_PREFIXES = ("effects\\", "weapons\\")   # src/level.c lazy_reserve_decide
SCENARIO_ROOTS = ("netgame equipment", "starting equipment", "vehicle palette", "weapon palette", "equipment palette")
GLOBAL_ROOTS = ("multiplayer information", "grenades", "materials", "falling damage", "first person interface")
# src/level.c tex_ram_fill: the match RAM floor plus TEX_RAM_MARGIN stay free
RAM_COPY_FLOOR_KB = 1024 + 256
OCEAN = {"zanzibar": 256 * 256 * 2, "damnation": 64 * 64 * 2}   # src/level.c og_env: OCEAN_ENV on Zanzibar, 64 on the others
H2_BITMAP_BASE, H2_GUN_SPAN = 0x00F90000, 64   # h2_weapon_model.BITMAP_TAG_BASE, its 64 tags a gun
H2_BODY, H2_ICONS, H2_ARMS = 0x00F9FD00, 0x00F9FE00, 0x00F9FF00   # mp_h2_body, h2_gun_icons, h2_arms


def aligned(n):
    return (n + 31) // 32 * 32


def walk(m, roots):
    """the tag ids reachable from roots through every reference (the BSP and the scenario themselves left out)"""
    seen, stack = set(), [t for t in roots if t]
    while stack:
        t = stack.pop()
        if t.id in seen:
            continue
        seen.add(t.id)
        if t.cls in ht.CLASS_STRUCT and t.cls not in ("sbsp", "scnr"):
            stack += [d.tag for d in m.deps(t.node)]
    return seen


def refs(m, node, keys):
    return [d.tag for k in keys for n in node[k] for d in m.deps(n)]


def pak_rows(host):
    """bitmaps.pak: {tag: [aligned bytes of each bitmap]}"""
    a = (ROOT / "assets_build" / host / "bitmaps.pak").read_bytes()
    count, = struct.unpack_from("<I", a, 4)
    rows = {}
    for i in range(count):
        tag, _, size = struct.unpack_from("<III", a, 8 + i * 32)
        rows.setdefault(tag, []).append(aligned(size))
    return rows


def lazy_pictures(host):
    """{bitmap path: bytes} of the host's effects\\ and weapons\\ pictures (bitmaps.json, the pak's names)"""
    rows = json.loads((ROOT / "assets_build" / host / "bitmaps.json").read_text(encoding="utf-8"))
    return {r["name"]: sum(aligned(d.get("bytes", 0)) for d in r.get("data", [])) for r in rows if r["name"].startswith(LAZY_PREFIXES)}


def ce_paths(m, lazy, roots):
    """the host's first-use pictures (lazy) that roots reach in map m, by path"""
    seen = walk(m, roots)
    return {t.path for t in m.tags if t.id in seen and t.cls == "bitm" and t.path in lazy}


def vehicle_paths(arena, lazy, donors):
    """the host's first-use pictures the arena's imported Halo CE vehicles reach in their donor
    maps (mp_banshee.VEHICLES); donors caches each donor map once"""
    import mp_banshee
    import mp_maps
    paths = set()
    for name in mp_maps.MP_VEHICLE_ARENAS.get(arena, ()):
        cfg = mp_banshee.VEHICLES[name]
        if "donor" not in cfg:
            continue   # the Halo 2 gun turret: no effects\ or weapons\ pictures
        if cfg["donor"] not in donors:
            donors[cfg["donor"]] = ht.load_map(cfg["donor"])
        dm = donors[cfg["donor"]]
        roots = [dm.tag("vehi", cfg["type"]), dm.tag("weap", cfg["gun"])]
        paths |= ce_paths(dm, lazy, roots)
    return paths


def h2_demand(pak, gun_numbers):
    guns = sum(sum(b) for tag, b in pak.items() if H2_BITMAP_BASE <= tag < H2_BODY and (tag - H2_BITMAP_BASE) // H2_GUN_SPAN in gun_numbers)
    arms = max(pak.get(H2_ARMS, [0]))   # one colour row: the local player's
    return guns, arms + sum(pak.get(H2_ICONS, [])) + sum(pak.get(H2_BODY, []))


def demands(host):
    """[(name, total bytes, parts dict)] for the host map and each Halo 2 arena it carries"""
    import mp_h2_guns as guns
    m = ht.load_map(host)
    scen = [t for t in m.tags if t.id == m.scenario_id][0].node
    glob = m.find("matg")[0].node
    lazy = lazy_pictures(host)
    common = refs(m, glob, GLOBAL_ROOTS)
    out = []
    ce = sum(lazy[p] for p in ce_paths(m, lazy, common + refs(m, scen, SCENARIO_ROOTS)))
    out.append((host, ce + OCEAN.get(host, 0), dict(halo_ce=ce, ocean=OCEAN.get(host, 0))))
    pak = pak_rows(host)
    by_path = {t.path: t for t in m.tags if t.cls in ("weap", "eqip", "itmc")}
    donors = {}
    for arena in guns.arenas_of(host):
        placed = guns.placed_paths(arena)
        ce_set = ce_paths(m, lazy, common + refs(m, scen, ("vehicle palette",))
                          + [by_path[p] for p in placed if p in by_path])
        own = vehicle_paths(arena, lazy, donors) - ce_set
        numbers = {guns.index(g) for g in guns.GUNS if g["weapon"] in placed}
        gun_b, kit_b = h2_demand(pak, numbers)
        parts = dict(halo_ce=sum(lazy[p] for p in ce_set),
                     imported_vehicles=sum(lazy[p] for p in own), halo2_guns=gun_b,
                     halo2_arms_icons_body=kit_b, ocean=OCEAN.get(arena, 0))
        out.append((arena, sum(parts.values()), parts))
    return out


TEX_RAM_ROW = r"TEX RAM: \d+ pictures, \d+ KB kept for play \(\d+ not kept, (\d+) KB"


def logged_loads(log_dir):
    """{map: its newest load's rows} from the serial logs, oldest file first: 'vram' the end-of-load
    free VRAM KB, 'heap' the HEAP after load free KB, 'not_kept' the KB of first-use pictures the
    TEX RAM row left without a RAM copy (None: a log from before the RAM copy)"""
    loads = {}
    if not log_dir or not Path(log_dir).is_dir():
        return loads
    for f in sorted(Path(log_dir).glob("*.txt"), key=lambda p: p.stat().st_mtime):
        row = None
        for line in f.read_text(encoding="utf-8", errors="replace").splitlines():
            g = re.match(r"MULTIPLAYER (\w+): .* starts, nav ", line)   # the match's own row (not 'MULTIPLAYER items:')
            if g:
                row = loads[g.group(1)] = dict(vram=None, heap=None, not_kept=None)
                continue
            if row is None:
                continue
            g = re.match(r"VRAM LEDGER: end of load: (\d+) KB free", line)
            if g:
                row["vram"] = int(g.group(1))
            g = re.match(TEX_RAM_ROW, line)
            if g:
                row["not_kept"] = int(g.group(1))
            g = re.match(r"HEAP after load: free (\d+) KB", line)
            if g:
                row["heap"] = int(g.group(1))
                row = None   # the load's last row this table reads
    return loads


def ram_copy(load, demand_kb):
    """whether the RAM copy holds the demand: from the TEX RAM row, else estimated from the free
    heap of a log from before the RAM copy ('-': no log)"""
    if load is None:
        return "-"
    if load["not_kept"] is not None:
        return "all" if load["not_kept"] == 0 else f"{load['not_kept']} KB not kept"
    if load["heap"] is None:
        return "-"
    over = demand_kb - (load["heap"] - RAM_COPY_FLOOR_KB)
    return "fits (est.)" if over <= 0 else f"{over} KB over (est.)"


def default_logs():
    """the launcher's serial log folder (launcher.py serial_log_dir): FLYCAST_LOG_DIR in config.local, else dc-halo-logs beside the repo"""
    return ht.config().get("FLYCAST_LOG_DIR") or str(ROOT.parent / "dc-halo-logs")


def report(maps=None, log_dir=None):
    """the table, for the image build: never refuses (a map over its free VRAM is listed with
    whether the RAM copy covers it); a missing disc image or bake skips it"""
    try:
        return main(([] if maps is None else list(maps)) + ["--logs", log_dir or default_logs()])
    except (SystemExit, OSError, KeyError, ValueError) as e:
        print(f"mp_vram_demand: no table ({e})")
        return 0


def main(argv):
    import mp_maps
    log_dir = argv[argv.index("--logs") + 1] if "--logs" in argv else default_logs()
    maps = [a for a in argv if a in mp_maps.MP_MAPS] or list(mp_maps.MP_MAPS)
    loads = logged_loads(log_dir)
    print(f"{'map':16} {'demand KB':>9} {'VRAM free KB':>12} {'short KB':>8}  "
          f"{'RAM copy':20}  parts (KB)")
    swapped, missing, capped = [], [], []
    for host in maps:
        for name, total, parts in demands(host):
            kb = (min(total, CAP) + 1023) // 1024
            load = loads.get(name)
            free = load["vram"] if load else None
            short = None if free is None else max(0, kb - free)
            copy = ram_copy(load, kb)
            if short:
                (swapped if copy in ("all", "fits (est.)") else missing).append(name)
            if total > CAP:
                capped.append(name)
            free_text = "-" if free is None else str(free)
            short_text = "-" if short is None else str(short)
            part_text = ", ".join(f"{k} {(v + 1023) // 1024}" for k, v in parts.items() if v)
            print(f"{name:16} {kb:9} {free_text:>12} {short_text:>8}  {copy:20}  {part_text}",
                  flush=True)
    if swapped:
        print("mp_vram_demand: worst case over the free VRAM, swapped from RAM in a big fight: "
              + ", ".join(swapped))
    if missing:
        print("mp_vram_demand: worst case over the free VRAM and the RAM copy "
              "(a picture may be missing for a frame): " + ", ".join(missing))
    if capped:
        print(f"mp_vram_demand: worst case over the {CAP // 1024} KB cap (shown capped): {', '.join(capped)}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
