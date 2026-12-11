"""MULTIPLAYER play trace -> bot nav findings (F-MP-PLAYTRACE, #40; 2026-11-07: does recording her own play help the bots' paths). PC side only.

Input: a serial log with the PLAYTRACE rows of a PARITYTEST match (src/level.c mp_playtrace_tick, SERIAL_VERBOSE images only; this tool fixes their format):
  PT tttt xxxx yyyy zzzz YY PP bbbb g WW one sample (about 4 Hz): tick u16, feet x y z int16 at 1/16 wu (two's complement), yaw u8 (2 pi / 256),
                                         pitch int8 (PITCH_STEP rad), buttons u16, grounded 0 / 1, weapon kind u8 (FF none; #169: a 36 B row without WW is still read)
  PE tttt k [dd]                         an edge: F fire, J jump, C crouch, L land, D death, S spawn, W weapon switch (#169); F and W: dd whole wu to the
                                         nearest living enemy (FF none or 255 and more; #169 S3; older rows have none)
  PI tttt kk aa xxxx yyyy zzzz           #169: a pickup of the host's human: kind kk (level.c GP_PICKUP_*), amount aa, at the feet (1/16 wu)
  PV tttt vv ss                          #169: vehicle slot vv and seat ss as they change (enter, seat change, exit: vv FF on foot)
  PD tttt xxxx yyyy zzzz ss              #169: a dwell: within 3 wu of (x y z) from tick tttt for 20 s; ss seconds at the row (once per dwell)
  BOT stuck n at x,y,z ...               (level.c, read for the table: bots stuck near a finding)
The map's own mpnav.bin and collision (mp_nav_bake.map_paths, arena_bake.Coll) give the graph. Each sample goes to the node the bots would plan from (the #40 cause 6
rule, src/mp_bot.h mp_bot_nearest_seen: the nearest of NEAR_TRIES by the height-weighted metric the ray reaches at CHEST, else the nearest). Two samples at most
PAIR_TICKS apart on different nodes with no direct link and a graph cost over DETOUR x their distance (or no route) are a MISSING LINK candidate: JUMP (a jump edge
or a rise over STEP_UP in the air), DROP (a fall over STEP_UP in the air), else WALK (on the ground: the flood refused it: standable, body or tight). Samples with
no node within GAP_WU are COVERAGE gaps (the flood never reached there). A death / spawn or a move over JUMP_WU between samples (a teleporter, a respawn) is no pair.
Findings are candidates, never links: a WALK / DROP one enters the bake only after the bake's own walkable / ray test (a change to step "mp-nav", DEPARTURE row);
a JUMP one waits for a bot jump action. Run: python tools/assets/mp_playtrace.py --map <name> [--arena <h2>] <serial log>"""
import heapq
import math
import re
import sys
from pathlib import Path

POS_STEP = 1.0 / 16.0                  # wu per int16 unit: +-2048 wu, every MP map fits
PITCH_STEP = 1.5707963 / 127.0         # rad per int8 unit
TICK_HZ = 30.0
PAIR_TICKS = 15                        # samples at most 0.5 s apart make a pair
JUMP_WU = 8.0                          # a move longer than this between two samples is a teleporter or a respawn, not a pair
DETOUR = 2.0                           # a graph cost over this x the straight distance: the graph lacks the way she went
GAP_WU = 1.5                           # no node this near (height-weighted): a coverage gap
GAP_CELL = 1.0                         # gaps are counted per cell of this size
STUCK_NEAR_WU = 3.0                    # a BOT stuck row this near a candidate's ends is listed with it
NEAR_TRIES = 3                         # src/mp_bot.h MP_BOT_NEAR_TRIES
Z_WEIGHT = 3.0                         # src/mp_nav.h MP_NAV_Z_WEIGHT

PT_RE = re.compile(r"\bPT ([0-9a-fA-F]{1,4}) ([0-9a-fA-F]{1,4}) ([0-9a-fA-F]{1,4}) ([0-9a-fA-F]{1,4}) ([0-9a-fA-F]{1,2}) ([0-9a-fA-F]{1,2}) ([0-9a-fA-F]{1,4}) ([01])(?: ([0-9a-fA-F]{1,2}))?\b")
PE_RE = re.compile(r"\bPE ([0-9a-fA-F]{1,4}) ([FJCLDSW])(?: ([0-9a-fA-F]{2}))?\b")
WU_NONE = 0xFF                         # PE dd: no enemy, or 255 wu and more
PI_RE = re.compile(r"\bPI ([0-9a-fA-F]{1,4}) ([0-9a-fA-F]{1,2}) ([0-9a-fA-F]{1,2}) ([0-9a-fA-F]{1,4}) ([0-9a-fA-F]{1,4}) ([0-9a-fA-F]{1,4})\b")
PV_RE = re.compile(r"\bPV ([0-9a-fA-F]{1,4}) ([0-9a-fA-F]{1,2}) ([0-9a-fA-F]{1,2})\b")
PD_RE = re.compile(r"\bPD ([0-9a-fA-F]{1,4}) ([0-9a-fA-F]{1,4}) ([0-9a-fA-F]{1,4}) ([0-9a-fA-F]{1,4}) ([0-9a-fA-F]{1,2})\b")
STUCK_RE = re.compile(r"\bBOT stuck (\d+) at (-?[\d.]+),(-?[\d.]+),(-?[\d.]+)")
WPN_NONE = 0xFF                        # src/level.c MP_PLAYTRACE_WPN_NONE
VEH_NONE = 0xFF                        # PV vehicle field on foot
SIM_HEADER = "PLAYTRACE SIM"           # #586: the first row of a simulated walk (tools/assets/mp_simwalk.py); a booted trace never has it

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parent))
import mp_nav_bake as nb  # noqa: E402


def _s16(v):
    return v - 0x10000 if v & 0x8000 else v


def _s8(v):
    return v - 0x100 if v & 0x80 else v


def encode_sample(tick, pos, yaw, pitch, buttons, grounded, weapon=None):
    """The PT row the game prints for one sample (the in-game side follows this). weapon None: the 36 B row of the build before #169."""
    q = [round(c / POS_STEP) & 0xFFFF for c in pos]
    y = round((yaw % (2.0 * math.pi)) / (2.0 * math.pi) * 256.0) & 0xFF
    p = max(-127, min(127, round(pitch / PITCH_STEP))) & 0xFF
    w = "" if weapon is None else f" {weapon & 0xFF:02x}"
    return f"PT {tick & 0xFFFF:04x} {q[0]:04x} {q[1]:04x} {q[2]:04x} {y:02x} {p:02x} {buttons & 0xFFFF:04x} {1 if grounded else 0}{w}"


def encode_event(tick, kind, wu=None):
    return f"PE {tick & 0xFFFF:04x} {kind}" + ("" if wu is None else f" {wu & 0xFF:02x}")


def parse_all(lines):
    """Every row kind in one pass. samples [(tick, (x, y, z), yaw, pitch, buttons, grounded, weapon | None)], events [(tick, kind)],
    stuck [(bot, (x, y, z))], pickups [(tick, kind, amount, (x, y, z))], vehicles [(tick, slot | None, seat | None)] (None on foot),
    dwells [(tick, (x, y, z), seconds)], ranges [(tick, kind, wu | None)] (#169: a PE row with dd; None: no enemy or 255 wu and more).
    Ticks unwrapped from u16 in log order."""
    out = {"samples": [], "events": [], "stuck": [], "pickups": [], "vehicles": [], "dwells": [], "ranges": []}
    base, last = 0, None

    def unwrap(t):
        nonlocal base, last
        if last is not None and t + base < last - 0x8000:
            base += 0x10000
        last = t + base
        return last

    def pos(*v):
        return tuple(_s16(int(c, 16)) * POS_STEP for c in v)

    for line in lines:
        if line.startswith(SIM_HEADER):
            raise ValueError("a simulated walk log (tests/mp_simwalk_probe.c): read it with mp_simwalk.parse_sim, not as a booted play trace")
        m = PT_RE.search(line)
        if m:
            t, x, y, z, yw, pt, bt, g, wp = m.groups()
            out["samples"].append((unwrap(int(t, 16)), pos(x, y, z), int(yw, 16) / 256.0 * 2.0 * math.pi,
                                   _s8(int(pt, 16)) * PITCH_STEP, int(bt, 16), g == "1", None if wp is None else int(wp, 16)))
            continue
        m = PE_RE.search(line)
        if m:
            out["events"].append((unwrap(int(m.group(1), 16)), m.group(2)))
            if m.group(3) is not None:
                wu = int(m.group(3), 16)
                out["ranges"].append((out["events"][-1][0], m.group(2), None if wu == WU_NONE else wu))
            continue
        m = PI_RE.search(line)
        if m:
            t, kind, amount, x, y, z = m.groups()
            out["pickups"].append((unwrap(int(t, 16)), int(kind, 16), int(amount, 16), pos(x, y, z)))
            continue
        m = PV_RE.search(line)
        if m:
            t, veh, seat = m.groups()
            v, s = int(veh, 16), int(seat, 16)
            out["vehicles"].append((unwrap(int(t, 16)), None if v == VEH_NONE else v, None if v == VEH_NONE else s))
            continue
        m = PD_RE.search(line)
        if m:
            t, x, y, z, secs = m.groups()
            out["dwells"].append((unwrap(int(t, 16)), pos(x, y, z), int(secs, 16)))
            continue
        m = STUCK_RE.search(line)
        if m:
            out["stuck"].append((int(m.group(1)), tuple(float(v) for v in m.groups()[1:])))
    return out


def parse(lines):
    """(samples, events, stuck) as before #169: the table's three inputs. parse_all has the rest."""
    r = parse_all(lines)
    return r["samples"], r["events"], r["stuck"]


def _metric(q, p):
    return (q[0] - p[0]) ** 2 + (q[1] - p[1]) ** 2 + ((q[2] - p[2]) * Z_WEIGHT) ** 2


def node_of(nodes, coll, p):
    """The node a bot at p plans from (src/mp_bot.h mp_bot_nearest_seen): the nearest of NEAR_TRIES the ray reaches at CHEST, else the nearest; -1 for no nodes."""
    if not nodes:
        return -1
    best = sorted(range(len(nodes)), key=lambda i: _metric(nodes[i], p))[:NEAR_TRIES]
    if coll is None or _metric(nodes[best[0]], p) < 1.0e-12:
        return best[0]
    a = (p[0], p[1], p[2] + nb.CHEST)
    for i in best:
        q = nodes[i]
        if coll.ray_clear(a, (q[0], q[1], q[2] + nb.CHEST)):
            return i
    return best[0]


def route_cost(out, a, b, limit):
    """Dijkstra cost a -> b over the links, None when there is none under limit."""
    dist, todo = {a: 0.0}, [(0.0, a)]
    while todo:
        d, n = heapq.heappop(todo)
        if n == b:
            return d
        if d > dist.get(n, math.inf) or d > limit:
            continue
        for to, _, c in out[n]:
            if d + c < dist.get(to, math.inf):
                dist[to] = d + c
                heapq.heappush(todo, (d + c, to))
    return None


def analyse(nodes, out, coll, samples, events, stuck=()):
    """{'candidates': {(a, b, kind): count}, 'gaps': {(cx, cy, cz): count}, 'pairs': n, 'stuck_near': {(a, b, kind): [bot, ...]}}."""
    ev = sorted(events)
    at = [node_of(nodes, coll, s[1]) for s in samples]
    cands, gaps, pairs = {}, {}, 0
    for s in samples:
        if not nodes or min(_metric(q, s[1]) for q in nodes) > GAP_WU * GAP_WU:
            key = tuple(math.floor(c / GAP_CELL) for c in s[1])
            gaps[key] = gaps.get(key, 0) + 1
    for k in range(1, len(samples)):
        s0, s1 = samples[k - 1], samples[k]
        between = [kind for t, kind in ev if s0[0] < t <= s1[0]]
        if s1[0] - s0[0] > PAIR_TICKS or "D" in between or "S" in between or math.dist(s0[1], s1[1]) > JUMP_WU:
            continue
        a, b = at[k - 1], at[k]
        if a < 0 or a == b:
            continue
        pairs += 1
        if any(to == b for to, _, _ in out[a]):
            continue
        straight = math.dist(nodes[a], nodes[b])
        cost = route_cost(out, a, b, DETOUR * straight)
        if cost is not None and cost <= DETOUR * straight:
            continue
        dz = nodes[b][2] - nodes[a][2]
        air = not (s0[5] and s1[5])
        if "J" in between or (air and dz > nb.STEP_UP):
            kind = "JUMP"
        elif air and dz < -nb.STEP_UP:
            kind = "DROP"
        else:
            kind = "WALK"
        cands[(a, b, kind)] = cands.get((a, b, kind), 0) + 1
    near = {}
    for key in cands:
        a, b, _ = key
        bots = sorted({bot for bot, p in stuck if min(math.dist(p, nodes[a]), math.dist(p, nodes[b])) <= STUCK_NEAR_WU})
        if bots:
            near[key] = bots
    return {"candidates": cands, "gaps": gaps, "pairs": pairs, "stuck_near": near}


def table(name, nodes, result, top=20):
    """The per-map report: counts by kind, the top candidates by times walked, gaps, bots stuck near."""
    c = result["candidates"]
    kinds = {k: sum(v for (_, _, kk), v in c.items() if kk == k) for k in ("WALK", "DROP", "JUMP")}
    rows = [f"{name}: {len(nodes)} nodes, {result['pairs']} node-to-node moves, candidates WALK {kinds['WALK']} DROP {kinds['DROP']} JUMP {kinds['JUMP']}"
            f" ({len(c)} distinct), coverage gaps {len(result['gaps'])} cells ({sum(result['gaps'].values())} samples)"]
    for (a, b, kind), n in sorted(c.items(), key=lambda kv: (-kv[1], kv[0]))[:top]:
        pa, pb = nodes[a], nodes[b]
        bots = result["stuck_near"].get((a, b, kind))
        rows.append(f"  {kind:4} x{n:<3} node {a} ({pa[0]:.1f} {pa[1]:.1f} {pa[2]:.1f}) -> {b} ({pb[0]:.1f} {pb[1]:.1f} {pb[2]:.1f})"
                    + (f"  bots stuck near: {', '.join(map(str, bots))}" if bots else ""))
    for cell, n in sorted(result["gaps"].items(), key=lambda kv: (-kv[1], kv[0]))[:top]:
        rows.append(f"  GAP  x{n:<3} at ({cell[0] * GAP_CELL:.0f} {cell[1] * GAP_CELL:.0f} {cell[2] * GAP_CELL:.0f})")
    return "\n".join(rows)


PICKUP_NAMES = {}                      # kind -> name, filled by the caller when it knows the GP_PICKUP_* table; the report prints the number otherwise


def play_table(name, parsed, top=12):
    """#169 the play rows (PI pickups, PV vehicles, PD dwells, PT weapons) as a report: counts, then the dwells and the vehicle rows (the first top)."""
    ks = {}
    for _, k, _, _ in parsed["pickups"]:
        ks[k] = ks.get(k, 0) + 1
    picks = ", ".join(f"{PICKUP_NAMES.get(k, 'kind ' + str(k))} x{n}" for k, n in sorted(ks.items())) or "none"
    wpn = {}
    for s in parsed["samples"]:
        if s[6] is not None and s[6] != WPN_NONE:
            wpn[s[6]] = wpn.get(s[6], 0) + 1
    switches = sum(1 for _, k in parsed["events"] if k == "W")
    rows = [f"{name}: play rows: pickups {len(parsed['pickups'])} ({picks}), vehicle rows {len(parsed['vehicles'])}, dwells {len(parsed['dwells'])},"
            f" weapon switches {switches}, samples with a weapon byte {sum(wpn.values())} (kinds {', '.join(f'{k}x{n}' for k, n in sorted(wpn.items())) or 'none'})"]
    for t, veh, seat in parsed["vehicles"][:top]:
        rows.append(f"  VEH tick {t}: " + ("on foot" if veh is None else f"vehicle {veh} seat {seat}"))
    for kind, what in (("F", "fire"), ("W", "switch")):   # #169 S3: her range at a burst / a switch
        wus = sorted(wu for _, k, wu in parsed.get("ranges", []) if k == kind and wu is not None)
        if wus:
            rows.append(f"  RANGE at {what}: n {len(wus)}, median {wus[len(wus) // 2]} wu, p25 {wus[len(wus) // 4]}, p75 {wus[3 * len(wus) // 4]}"
                        f" (close < 5: {sum(w < 5 for w in wus)}, far > 20: {sum(w > 20 for w in wus)})")
    for t, p, secs in parsed["dwells"][:top]:
        rows.append(f"  DWELL tick {t} at ({p[0]:.1f} {p[1]:.1f} {p[2]:.1f}) for {secs} s or more")
    return "\n".join(rows)


def main(argv):
    args, name, arena = list(argv[1:]), None, None
    if "--map" in args:
        i = args.index("--map"); name = args[i + 1]; del args[i:i + 2]
    if "--arena" in args:
        i = args.index("--arena"); arena = args[i + 1]; del args[i:i + 2]
    if not name or len(args) != 1:
        print(__doc__.split("Run: ")[1])
        return 2
    import arena_bake
    dcc, _game, nav = nb.map_paths(name, arena=arena)
    nodes, out = nb.unpack(Path(nav).read_bytes())
    parsed = parse_all(Path(args[0]).read_text(encoding="utf-8", errors="replace").splitlines())
    label = name + ("/" + arena if arena else "")
    print(table(label, nodes, analyse(nodes, out, arena_bake.Coll(Path(dcc)), parsed["samples"], parsed["events"], parsed["stuck"])))
    print(play_table(label, parsed))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
