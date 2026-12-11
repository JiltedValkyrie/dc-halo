"""Simulated bot walks per persona (#586). PC side only: nothing of it reaches the disc.

The real bot brain (src/mp_bot.h) walks the real mover (src/actor_mover.c) over a built multiplayer map, with no fighting (tests/mp_simwalk_probe.c says what is
and is not modelled). Each persona row of mp_bot.h gets one job: 8 bodies, 4 of that persona (their rows are recorded) and 4 drawn from the other personas, so the
walkers meet the crowd a match has. A last job walks the explorer (random nav nodes) for coverage. Every recorded life goes through the booted play trace analysis
(mp_playtrace.analyse: node-to-node moves the graph lacks, coverage gaps), so a simulated finding and a booted one read the same.

Output, under assets_build/simwalk/<map or arena>/:
  world_<p>.txt, walk_<p>.log      the job's world file and the probe's rows (PLAYTRACE SIM header, ST / SE rows)
  cand_<p>.tsv                     per persona: a b kind walks walkers (walkers: distinct lives that walked it)
  links.tsv                        all personas merged: a b kind walks walkers persona_mask, sorted by walks; a row is a candidate, never a link
  blocked.tsv                      a body pushed a second with no progress from node a toward node b: a b link(kind or NOLINK) pushes bodies persona_mask, the
                                   two node positions; a WALK row the bodies cannot walk is a link the mover refuses (the probe's `line` mode walks it alone)
  refused.tsv                      the route links bodies blocked on (BLOCKED: 2 s, no progress):
                                   a b kind refusals bodies passes persona_mask, the two node
                                   positions; passes = walks to the link's end (mp_nav_train.py)
  summary.txt                      per persona: lives, samples, pairs, candidates by kind, gap cells, blocked / fall / hop / teleport counts
Run: python tools/assets/mp_simwalk.py --map <name> [--arena <h2>] [--quick] [--ticks n] [--seed s]
     [--build <assets_build>]"""
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parent))
import export_netgame as en  # noqa: E402
import mp_nav_bake as nb  # noqa: E402
import mp_playtrace as pt  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
SH4ZAM = ROOT / "third_party/SH4DER-PVR/third_party/sh4zam"
SOURCES = ["tests/mp_simwalk_probe.c", "src/actor_mover.c", "src/bipmove.c", "src/collision.c"]
PERSONAS = 14                          # src/mp_bot.h MP_PERSONA_COUNT (the probe's `personas` mode lists them)
EXPLORER = 254                         # tests/mp_simwalk_probe.c MP_SIM_EXPLORER
BODIES, TRACED = 8, 4
TICKS, LIFE, QUICK_TICKS = 30 * 600, 30 * 60, 30 * 120   # 10 min a job, 1 min a life; --quick: 2 min
JOBS = 4                               # at most 4 jobs at once, below normal priority (the machine stays usable)
NO_WINDOW, BELOW_NORMAL = 0x08000000, 0x00004000
SIM_RE = re.compile(r"^PLAYTRACE SIM v1\b")
ST_RE = re.compile(r"^ST ([0-9a-f]{2}) ([0-9a-f]+) ([0-9a-f]{4}) ([0-9a-f]{4}) ([0-9a-f]{4}) ([01])$")
SE_RE = re.compile(r"^SE ([0-9a-f]{2}) ([0-9a-f]+) ([SDFJLBT])$")
SW_RE = re.compile(r"^SW ([0-9a-f]{2}) [0-9a-f]+ at (\S+) (\S+) (\S+) .* to (\S+) (\S+) (\S+) \(")
ROUTE_RE = re.compile(r"^S([RP]) ([0-9a-f]{2}) [0-9a-f]+ link (\d+) (\d+)$")
END_RE = re.compile(r"^SIM END stuck (\d+) falls (\d+) hops (\d+) teleports (\d+)")

# The bot item row of a netgame item's first permutation (src/mp_bot_items.h mp_bot_item_row): (kind, wpn, value). kind: mp_bot.h MP_ITEM_*.
ITEM_WEAPON, ITEM_POWER, ITEM_HEALTH, ITEM_AMMO = 0, 1, 2, 3
POWER_VALUE, WEAPON_VALUE = 200, 80
WPN_NONE = 0xFF
CE_WPN = {"pistol": 0, "assault rifle": 1, "plasma pistol": 2, "plasma rifle": 3, "sniper rifle": 4, "shotgun": 5, "rocket launcher": 6, "needler": 7}
H2_WPN = {"battle_rifle": 8, "magnum": 9, "smg": 10, "shotgun": 11, "sniper_rifle": 12, "plasma_rifle": 13, "needler": 14, "plasma_pistol": 15,
          "covenant_carbine": 16, "rocket_launcher": 17, "beam_rifle": 18, "energy_blade": 19}   # src/weapon.h WPN_H2_* order
BOT_GUNS = {0, 1, 2, 3, 4, 5, 6, 7, 10, 13}   # src/mp_bot_fill.h mp_bot_kind_class: every other kind is refused (value 0)


def item_row(path):
    p = (path or "").lower().replace("/", "\\")
    stem = p.rsplit("\\", 1)[-1]
    if "ammo" in p:
        return ITEM_AMMO, WPN_NONE, 0
    if "health" in p:
        return ITEM_HEALTH, WPN_NONE, 0
    if "camouflage" in p or "over shield" in p or "overshield" in p:
        return ITEM_POWER, WPN_NONE, POWER_VALUE
    wpn = H2_WPN.get(stem) if p.startswith("objects\\weapons") else CE_WPN.get(stem)
    if wpn is None:
        return ITEM_WEAPON, WPN_NONE, 0   # a grenade, a flag, a ball: no goal
    if wpn in (4, 6):
        return ITEM_POWER, wpn, POWER_VALUE
    return ITEM_WEAPON, wpn, WEAPON_VALUE if wpn in BOT_GUNS else 0


def wpn_numbers():
    """WPN_* name -> number, from the two enums of src/weapon.h (the Halo CE kinds, then the Halo 2 kinds after WPN_CE_TYPES)."""
    text = (ROOT / "src/weapon.h").read_text(encoding="utf-8")
    ce = re.search(r"enum \{ (WPN_PISTOL[^}]*) \}", text).group(1)
    h2 = re.search(r"enum \{ WPN_H2_BATTLE_RIFLE = WPN_CE_TYPES([^}]*) \}", text).group(1)
    names = [n.strip() for n in ce.split(",") if n.strip() != "WPN_CE_TYPES"] + ["WPN_H2_BATTLE_RIFLE"] + [n.strip() for n in h2.split(",") if n.strip()]
    return {n: i for i, n in enumerate(names)}


def kit(arena):
    """(primary, secondary) a bot spawns with (src/mp_loadout.h mp_kit_of): the arena's row, else the Halo CE kit; 255 none."""
    nums = wpn_numbers()
    row = r'\{ "(\w+)", (\w+), (\w+), MP_GRENADES_\w+ \}'
    rows = re.findall(row, (ROOT / "src/mp_loadout.h").read_text(encoding="utf-8"))
    for name, a, b in rows:
        if name == arena:
            return nums[a], nums.get(b, 255)
    return nums["WPN_RIFLE"], nums["WPN_PISTOL"]


def world(mpgame, persona, ticks, seed, h2, arena=None):
    """The probe's world file text for one persona's job."""
    starts, _flags, items, colls, paths = en.unpack(Path(mpgame).read_bytes())[:5]
    k = kit(arena)
    rows = [f"T {ticks} {LIFE} {seed}", f"H {1 if h2 else 0}", f"K {k[0]} {k[1]}"]
    rows += [f"S {p[0]:.4f} {p[1]:.4f} {p[2]:.4f} {facing:.4f}" for p, facing, *_ in starts]
    for pos, _facing, _types, _team, _spawn, _flags2, coll in items[:64]:
        perms = colls[coll][1] if 0 <= coll < len(colls) else []
        path = paths[perms[0][1]] if perms and 0 <= perms[0][1] < len(paths) else None
        kind, wpn, value = item_row(path)
        rows.append(f"I {pos[0]:.4f} {pos[1]:.4f} {pos[2]:.4f} {kind} {wpn} {value}")
    others = [p for p in range(PERSONAS) if p != persona]
    for k in range(BODIES):
        mine = k < TRACED
        rows.append(f"B {persona if mine else others[(seed + k * 5) % len(others)]} 2 {1 if mine else 0}")
    return "\n".join(rows) + "\n"


def parse_sim(lines):
    """{body: [life, ...]} with life = (samples, events) in the mp_playtrace.parse_all shapes, plus the SIM END counts. Raises on a log with no SIM header."""
    lines = list(lines)
    if not lines or not SIM_RE.match(lines[0]):
        raise ValueError("not a PLAYTRACE SIM log")
    lives, end = {}, None
    for line in lines[1:]:
        m = ST_RE.match(line)
        if m:
            b, t, x, y, z, g = m.groups()
            pos = tuple(pt._s16(int(c, 16)) * pt.POS_STEP for c in (x, y, z))
            lives.setdefault(int(b, 16), [([], [])])[-1][0].append((int(t, 16), pos, 0.0, 0.0, 0, g == "1", None))
            continue
        m = SE_RE.match(line)
        if m:
            b, t, k = int(m.group(1), 16), int(m.group(2), 16), m.group(3)
            body = lives.setdefault(b, [([], [])])
            if k == "S" and (body[-1][0] or body[-1][1]):
                body.append(([], []))
            body[-1][1].append((t, {"F": "D", "T": "S"}.get(k, k)))   # a fall is a death, a teleport ends the pair as a respawn does (mp_playtrace.analyse)
            continue
        m = END_RE.match(line)
        if m:
            end = dict(zip(("stuck", "falls", "hops", "teleports"), map(int, m.groups())))
    return lives, end


def build_probe(out):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise SystemExit("mp_simwalk: no gcc")
    exe = out / ("mp_simwalk_probe" + (".exe" if os.name == "nt" else ""))
    cmd = [cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-DDCE_MULTIPLAYER=1", "-Isrc", "-I", str(SH4ZAM / "include"), "-Dmemalign(a,n)=malloc(n)",
           *SOURCES, "-lm", "-o", str(exe)]
    with open(out / "build.log", "w") as log:
        r = subprocess.run(cmd, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, creationflags=NO_WINDOW if os.name == "nt" else 0)
    if r.returncode:
        raise SystemExit(f"mp_simwalk: the probe did not build, see {out / 'build.log'}")
    return exe


def run_jobs(exe, dcc, dcm, nav, out, jobs):
    """Run the jobs, at most JOBS at once, hidden, below normal priority; each writes walk_<p>.log."""
    todo, live = list(jobs), []
    flags = (NO_WINDOW | BELOW_NORMAL) if os.name == "nt" else 0
    while todo or live:
        while todo and len(live) < JOBS:
            p = todo.pop(0)
            log = open(out / f"walk_{p}.log", "w")
            live.append((subprocess.Popen([str(exe), "walk", str(dcc), str(dcm), str(nav), str(out / f"world_{p}.txt")], stdout=log,
                                          stderr=subprocess.STDOUT, creationflags=flags), log, p))
        proc, log, p = live.pop(0)
        if proc.wait():
            log.close()
            raise SystemExit(f"mp_simwalk: job {p} failed, see {out / f'walk_{p}.log'}")
        log.close()


def pushes(nodes, lines):
    """{(a, b): (rows, bodies)}: the pushes with no progress (SW rows), from the node nearest the body to the node nearest what it walked at."""
    rows, bodies = {}, {}
    for line in lines:
        m = SW_RE.match(line)
        if not m:
            continue
        v = [float(x) for x in m.groups()[1:]]
        key = (pt.node_of(nodes, None, v[:3]), pt.node_of(nodes, None, v[3:]))
        rows[key] = rows.get(key, 0) + 1
        bodies.setdefault(key, set()).add(m.group(1))
    return {k: (n, len(bodies[k])) for k, n in rows.items()}


def route_links(lines):
    """({(a, b): (refusals, {body})}, {(a, b): passes}): the route links the bodies blocked
    on (SR rows) and the ones they walked to the end (SP rows)."""
    refused, passed = {}, {}
    for line in lines:
        m = ROUTE_RE.match(line)
        if not m:
            continue
        key = (int(m.group(3)), int(m.group(4)))
        if m.group(1) == "P":
            passed[key] = passed.get(key, 0) + 1
            continue
        n, bodies = refused.get(key, (0, set()))
        bodies.add(m.group(2))
        refused[key] = (n + 1, bodies)
    return refused, passed


def analyse_job(nodes, links, coll, lines):
    lives, end = parse_sim(lines)
    cands, walkers, gaps, pairs, samples, n = {}, {}, set(), 0, 0, 0
    for body, ls in sorted(lives.items()):
        for k, (s, e) in enumerate(ls):
            if len(s) < 2:
                continue
            n += 1
            samples += len(s)
            r = pt.analyse(nodes, links, coll, s, e)
            pairs += r["pairs"]
            gaps.update(r["gaps"])
            for key, c in r["candidates"].items():
                cands[key] = cands.get(key, 0) + c
                walkers.setdefault(key, set()).add((body, k))
    return {"cands": cands, "walkers": {k: len(v) for k, v in walkers.items()}, "gaps": gaps, "pairs": pairs, "samples": samples, "lives": n, "end": end or {}}


def main(argv):
    args = list(argv[1:])

    def opt(name, default=None):
        if name in args:
            i = args.index(name); v = args[i + 1]; del args[i:i + 2]; return v
        return default
    name, arena = opt("--map"), opt("--arena")
    quick = "--quick" in args
    if quick:
        args.remove("--quick")
    ticks, seed = int(opt("--ticks", QUICK_TICKS if quick else TICKS)), int(opt("--seed", 586))
    build = Path(opt("--build", ROOT / "assets_build"))   # the built maps; output to its simwalk/
    if not name or args:
        print(__doc__.split("Run: ")[1])
        return 2
    out = build / "simwalk" / (arena or name)
    if out.resolve().drive.upper() == "C:":
        raise SystemExit("mp_simwalk: no output on C:")
    out.mkdir(parents=True, exist_ok=True)
    dcc, mpgame, nav = nb.map_paths(name, root=build, arena=arena)
    dcm = dcc.with_suffix(".dcm")
    for p in (dcc, dcm, mpgame, nav):
        if not p.exists():
            raise SystemExit(f"mp_simwalk: {p} missing (build the map first)")
    if arena:   # the arena's .dcm has no biped rows: staging splices in the host's (stage_h2_arena.stage), so the walk does the same
        import stage_h2_arena as sa
        spliced = out / f"{arena}.mover.dcm"
        spliced.write_bytes(sa.splice_phys(dcm.read_bytes(), sa.host_phys(build / name)))
        dcm = spliced
    import arena_bake
    nodes, links = nb.unpack(nav.read_bytes())
    coll = arena_bake.Coll(dcc)
    jobs = list(range(PERSONAS)) + [EXPLORER]
    for p in jobs:
        (out / f"world_{p}.txt").write_text(world(mpgame, p, ticks, seed + p, arena is not None, arena), encoding="utf-8")
    run_jobs(build_probe(out), dcc, dcm, nav, out, jobs)
    merged, summary, blocked, refused, passed = {}, [], {}, {}, {}
    for p in jobs:
        lines = (out / f"walk_{p}.log").read_text(encoding="utf-8").splitlines()
        for key, (n, b) in pushes(nodes, lines).items():
            m = blocked.setdefault(key, [0, 0, 0])
            m[0] += n; m[1] += b; m[2] |= 1 << (p if p < PERSONAS else PERSONAS)
        job_refused, job_passed = route_links(lines)
        for key, (n, bodies) in job_refused.items():
            m = refused.setdefault(key, [0, 0, 0])
            m[0] += n; m[1] += len(bodies); m[2] |= 1 << (p if p < PERSONAS else PERSONAS)
        for key, n in job_passed.items():
            passed[key] = passed.get(key, 0) + n
        r = analyse_job(nodes, links, coll, lines)
        rows = sorted(r["cands"].items(), key=lambda kv: (-kv[1], kv[0]))
        (out / f"cand_{p}.tsv").write_text("".join(f"{a}\t{b}\t{k}\t{c}\t{r['walkers'][(a, b, k)]}\n" for (a, b, k), c in rows), encoding="utf-8")
        for key, c in r["cands"].items():
            m = merged.setdefault(key, [0, 0, 0])
            m[0] += c; m[1] += r["walkers"][key]; m[2] |= 1 << (p if p < PERSONAS else PERSONAS)
        kinds = {k: sum(1 for (_, _, kk) in r["cands"] if kk == k) for k in ("WALK", "DROP", "JUMP")}
        e = r["end"]
        summary.append(f"persona {p if p < PERSONAS else 'explorer'}: lives {r['lives']}, samples {r['samples']}, pairs {r['pairs']}, candidates WALK {kinds['WALK']} "
                       f"DROP {kinds['DROP']} JUMP {kinds['JUMP']}, gap cells {len(r['gaps'])}, blocked {e.get('stuck', '?')}, falls {e.get('falls', '?')}, "
                       f"hops {e.get('hops', '?')}, teleports {e.get('teleports', '?')}")
    rows = sorted(merged.items(), key=lambda kv: (-kv[1][0], kv[0]))
    (out / "links.tsv").write_text("".join(f"{a}\t{b}\t{k}\t{w}\t{n}\t{m:#06x}\n" for (a, b, k), (w, n, m) in rows), encoding="utf-8")
    kinds = {(a, b): k for a in range(len(nodes)) for b, k, _ in links[a]}
    names = ("WALK", "DROP", "JUMP", "TELEPORT", "CROUCH", "CLIMB")   # mp_nav_bake.LINK_* (4 and 5 are WALK links in the file)
    rows = sorted(blocked.items(), key=lambda kv: (-kv[1][0], kv[0]))
    (out / "blocked.tsv").write_text("".join(f"{a}\t{b}\t{names[kinds[(a, b)]] if (a, b) in kinds else 'NOLINK'}\t{n}\t{w}\t{m:#06x}\t"
                                             f"{nodes[a][0]:.2f} {nodes[a][1]:.2f} {nodes[a][2]:.2f}\t{nodes[b][0]:.2f} {nodes[b][1]:.2f} {nodes[b][2]:.2f}\n"
                                             for (a, b), (n, w, m) in rows), encoding="utf-8")
    rows = sorted(refused.items(), key=lambda kv: (-kv[1][1], kv[0]))
    text = []
    for (a, b), (n, w, m) in rows:
        kind = names[kinds[(a, b)]] if (a, b) in kinds else "NOLINK"
        at = " ".join(f"{v:.2f}" for v in nodes[a])
        to = " ".join(f"{v:.2f}" for v in nodes[b])
        fields = (a, b, kind, n, w, passed.get((a, b), 0), f"{m:#06x}", at, to)
        text.append("\t".join(str(f) for f in fields) + "\n")
    (out / "refused.tsv").write_text("".join(text), encoding="utf-8")
    blocks = sum(v[0] for v in refused.values())
    summary.append(f"route links blocked on: {blocks} BLOCKED, {len(refused)} links (refused.tsv)")
    summary.append(f"pushes with no progress: {sum(v[0] for v in blocked.values())} rows on {len(blocked)} node pairs (blocked.tsv: a b link pushes bodies persona_mask)")
    (out / "summary.txt").write_text("\n".join(summary) + "\n", encoding="utf-8")
    print(f"{arena or name}: {len(nodes)} nodes, {len(rows)} candidate links from {len(jobs)} jobs; {out}")
    print("\n".join(summary))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
