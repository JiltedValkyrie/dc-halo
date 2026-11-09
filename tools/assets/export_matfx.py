#!/usr/bin/env python3
"""Export the material effects (the effect half of OpenCE material_effect_new) as matfx.bin: splashes of feet in water, the slip dust,
spray, grass and sparks of vehicle tyres.

  python tools/assets/export_matfx.py --map b30

Run after bitmaps (bitmaps.json: the sprite rectangles) and footsteps (footsteps.json: the foot order of footsteps.bin).
Output: assets_build/<map>/sfx/matfx.bin (staged with the other sfx/*.bin) and assets_build/<map>/matfx.json (PC only report).
docs/CAMPAIGN_PRESENTATION.md "Material effects" has the OpenCE trace and every departure.

OpenCE evidence (CONFIRMED, source/):
  effects/material_effects.c material_effect_new :114-129 the material row's effect -> effect_new_unattached_from_markers at the hit
  point + 0.01 normal, forward = the normal, scale_a = the caller's scale, scale_b 0. The sound half (:131) is src/footstep.c.
  units/bipeds.c biped_make_footstep :1984 (scale 0); units/vehicles.c create_slipping_effects :1820 (events 9 / 10, scale
  PIN((speed - 0.03) * 4.545)). Halo CE foot tags (read with halotags.py): globals\\cyborg, elite, grunt, hunter carry an effect only
  on material 28 (water, "effects\\footsteps water"); vehicles\\vehicle carries dirt / sand / stone / snow / metal / grass / water
  effects on events 9 and 10. No foot tag has a dust effect: none is invented.
  effects/effects.c: events (delay, duration, skip fraction; effect_update :2335-2468, event 0 never rolls the skip), particle rows
  (effect_generate_particles :1900-2180), particles/particles.c particle_new, point_physics.c the drag / gravity of the part's pphy.

Layout of matfx.bin ('DCMX', little endian, src/matfx.c reads it):
  0   'DCMX', version u16 (1), foot_count u16, vehicle_foot u16 (0xFFFF none), vehi_count u16, recipe_count u16, event_count u16,
      emitter_count u16, part_count u16, sprite_count u16, pad u16 -> 24, pad to 32
  32  feet      foot_count x 352: u8 recipe[11 events][32 materials], 255 none. Foot i = footsteps.bin foot i; vehicle_foot = the
                vehicles\\vehicle table appended after them
      vehis     vehi_count x 8:    vehi tag index u32, foot u8, pad 3   (the vehi's `material effects`)
                (also one row per projectile tag with a water response effect: its foot has events 0 default / 1 potential /
                2 detonation effect on material 28, src/level.c projectile_water_fx; tag indexes are one space)
      recipes   recipe_count x 4:  first_event u16, event_count u16      (one effe tag)
      events    event_count x 24:  skip, delay lo, delay hi, duration lo, duration hi f32, first_emitter u16, emitter_count u16
      emitters  emitter_count x 112: part u16, flags u8, distribution u8, environment u8, disposition u8, camera u8, pad u8,
                count lo u16, count hi u16, scale_a u32, scale_b u32, direction f32[3], offset f32[3], distribution radius f32[2],
                velocity f32[2], cone f32, angular velocity f32[2], radius f32[2], tint lower f32[4] (a r g b), tint upper f32[4]
      parts     part_count x 44:   bitmap tag u32, first_sprite u16, sprite_count u16, blend u8 (0 alpha, 1 add), orientation u8,
                flags u16 (part flags), life lo, life hi, fade in, fade out, radius animation lo, hi, grav (wu/s^2 down), drag_k f32
      sprites   sprite_count x 20: bitmap data index u8, pad 3, uv f32[4] (u0 v0 u1 v1)

Materials: the ones footsteps keeps (export_footsteps.material_set), plus any material the vehicle foot tag has an effect for that some
BSP's floors use at all (share > 0: b30's beach sand is 0.66% of b30a). DREAMCAST ADAPTATIONS (docs): one sprite sequence per part, no
sprite animation; particle death effects, collision effects and effect parts (sounds, lights, decals) are not exported."""
import argparse
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import export_footsteps as ef  # noqa: E402
import halotags as ht  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
MAGIC = b"DCMX"
VERSION = 1
EVENTS, MATERIALS = 11, 32
NONE8, NONE16 = 255, 0xFFFF
HEADER_SIZE, FOOT_SIZE, VEHI_SIZE, RECIPE_SIZE, EVENT_SIZE, EMITTER_SIZE, PART_SIZE, SPRITE_SIZE = 32, EVENTS * MATERIALS, 8, 4, 24, 112, 44, 20
VEHICLE_FOOT = "vehicles\\vehicle"
DEATH_EFFECT_KEYS = ("body depleted effect", "body destroyed effect")   # objects/damage.c object_deplete_body :549 / object_destroy :623 (the collision model's)
# #111 the Flood's death effects (OpenCE objects/damage.c: object_deplete_body :549 the infection form's `body depleted effect` at its death, object_destroy :648 the
# carrier's `body destroyed effect` at its pop, object_damage_body :1410-1418 a combat form's or carrier's `area damage effect` on an explosion's hit, threshold 0): one foot
# per effect (event 0 / material 0) after the thruster feet, listed under a fixed key (src/matfx.h MATFX_FLOOD_*), the same paths in c10 c20 c40 d20 d40.
# DREAMCAST ADAPTATION: each recipe's particles capped to FLOOD_CAPS in all (the tags: 73, 61, 34; a clump of infection forms dies in a chain); the flying flood bits (garb)
# and the carrier's particle system (pctl) are effect parts, never exported.
FLOOD_KEYS = {"infection": 0xF1000001, "carrier": 0xF1000002, "area": 0xF1000003}
FLOOD_CAPS = {"infection": 12, "carrier": 20, "area": 8}
FLOOD_SOURCES = (("infection", "characters\\flood_infection\\flood_infection", "body depleted effect"),
                 ("carrier", "characters\\floodcarrier\\floodcarrier", "body destroyed effect"),
                 ("area", "characters\\floodcombat_human\\floodcombat_human", "area damage effect"),
                 ("area", "characters\\floodcombat elite\\floodcombat elite", "area damage effect"),
                 ("area", "characters\\floodcarrier\\floodcarrier", "area damage effect"))


def cap_counts(rows, cap):
    """#111: scale the emitters' counts so their upper bounds add up to about `cap` (a row that makes any keeps at least 1). -> the total before."""
    total = sum(row["count"][1] for row in rows)
    if total > cap:
        k = cap / total
        for row in rows:
            row["count"] = tuple(max(1, int(round(c * k))) if c > 0 else 0 for c in row["count"])
    return total


DEATH_BURN_CAP = 40     # DREAMCAST ADAPTATION: the particles one burning event of a death effect spawns in all (tag: 240 to 360), the lead's cap
PROJECTILE_WATER = 28   # game_globals.h _material_water: the projectile material response row whose effects the projectiles' water entry plays
DEFAULT_DUST = 0        # _material_dirt: the vehicle foot's dirt row is always kept, the tyres' default dust (src/matfx.h MATFX_MATERIAL_DUST)
GRAVITY = 0.0035651792 * 30.0 * 30.0    # physics.c:287 global_gravity (wu/tick^2) x TICKS_PER_SECOND^2 (point_physics.c :160)
AIR_MASS = 0.0011 * 118613.34           # point_physics.c:44 global_air_mass_over_radius_cubed (global_air_density 0.0011)
MAX_RECIPES = 254                       # u8 recipe index, 255 = none
MAX_EMITTERS_PER_EVENT = 8              # src/matfx.h MATFX_EMITTERS: OpenCE effect->particle_counts holds 8 (effects.c :2430 port cap)

# enums as halotags spells them (Invader definitions); the index is the OpenCE value
CREATE_IN = ["any environment", "air only", "water only", "space only"]
VIOLENCE = ["either mode", "violent mode only", "nonviolent mode only"]
CAMERA = ["independent of camera mode", "only in first person", "only in third person", "in first person if possible"]
DISTRIBUTION = ["start", "end", "constant", "buildup", "falloff", "buildup and falloff"]
ORIENTATION = ["screen facing", "parallel to direction", "perpendicular to direction"]
BLEND = ["alpha blend", "multiply", "double multiply", "add", "subtract", "component min", "component max", "alpha-multiply add"]
ADDITIVE_BLENDS = {"add", "alpha-multiply add"}
PPHY_NO_GRAVITY = 1 << 5


def enum_index(value, options, what):
    if isinstance(value, int):
        return value
    if value not in options:
        raise ValueError(f"unknown {what} '{value}'")
    return options.index(value)


def pack_matfx(feet, vehicle_foot, vehis, recipes, events, emitters, parts, sprites):
    """feet: [table[11][32] of recipe index or None]; vehicle_foot: index into feet or None; vehis: [(vehi tag, foot)];
    recipes: [(first_event, count)]; events: [dict]; emitters: [dict]; parts: [dict]; sprites: [(bitmap, (u0, v0, u1, v1))]."""
    out = bytearray(MAGIC + struct.pack("<10H", VERSION, len(feet), NONE16 if vehicle_foot is None else vehicle_foot, len(vehis),
                                        len(recipes), len(events), len(emitters), len(parts), len(sprites), 0))
    out += b"\0" * (HEADER_SIZE - len(out))
    for table in feet:
        assert len(table) == EVENTS and all(len(row) == MATERIALS for row in table)
        for row in table:
            out += bytes(NONE8 if r is None else r for r in row)
    for tag, foot in vehis:
        out += struct.pack("<IB3x", tag, foot)
    for first, count in recipes:
        out += struct.pack("<2H", first, count)
    for e in events:
        out += struct.pack("<5f2H", e["skip"], *e["delay"], *e["duration"], e["first_emitter"], e["emitter_count"])
    for m in emitters:
        out += struct.pack("<H6B2H2I", m["part"], m["flags"], m["distribution"], m["environment"], m["disposition"], m["camera"], 0,
                           *m["count"], m["scale_a"], m["scale_b"])
        out += struct.pack("<23f", *m["direction"], *m["offset"], *m["distribution_radius"], *m["velocity"], m["cone"],
                           *m["angular_velocity"], *m["radius"], *m["tint_lower"], *m["tint_upper"])
    for p in parts:
        out += struct.pack("<I2H2BH8f", p["bitmap"], p["first_sprite"], p["sprite_count"], p["blend"], p["orientation"], p["flags"],
                           *p["life"], p["fade_in"], p["fade_out"], *p["radius_animation"], p["grav"], p["drag_k"])
    for bitmap, uv in sprites:
        out += struct.pack("<B3x4f", bitmap, *uv)
    assert len(out) == matfx_size(len(feet), len(vehis), len(recipes), len(events), len(emitters), len(parts), len(sprites))
    return bytes(out)


def matfx_size(feet, vehis, recipes, events, emitters, parts, sprites):
    return (HEADER_SIZE + feet * FOOT_SIZE + vehis * VEHI_SIZE + recipes * RECIPE_SIZE + events * EVENT_SIZE + emitters * EMITTER_SIZE
            + parts * PART_SIZE + sprites * SPRITE_SIZE)


def read_matfx(data):
    """The inverse of pack_matfx (tests)."""
    magic = data[:4]
    version, nf, vfoot, nv, nr, ne, nm, np_, ns, _ = struct.unpack_from("<10H", data, 4)
    if magic != MAGIC or version != VERSION:
        raise ValueError("not a DCMX version 1 file")
    if len(data) != matfx_size(nf, nv, nr, ne, nm, np_, ns):
        raise ValueError("DCMX size does not match its counts")
    at = HEADER_SIZE
    feet = []
    for _ in range(nf):
        feet.append([[None if b == NONE8 else b for b in data[at + e * MATERIALS: at + (e + 1) * MATERIALS]] for e in range(EVENTS)])
        at += FOOT_SIZE
    vehis = [struct.unpack_from("<IB", data, at + VEHI_SIZE * i) for i in range(nv)]
    at += nv * VEHI_SIZE
    recipes = [struct.unpack_from("<2H", data, at + RECIPE_SIZE * i) for i in range(nr)]
    at += nr * RECIPE_SIZE
    events = []
    for i in range(ne):
        v = struct.unpack_from("<5f2H", data, at + EVENT_SIZE * i)
        events.append(dict(skip=v[0], delay=v[1:3], duration=v[3:5], first_emitter=v[5], emitter_count=v[6]))
    at += ne * EVENT_SIZE
    emitters = []
    for i in range(nm):
        b = at + EMITTER_SIZE * i
        h = struct.unpack_from("<H6B2H2I", data, b)
        f = struct.unpack_from("<23f", data, b + 20)
        emitters.append(dict(part=h[0], flags=h[1], distribution=h[2], environment=h[3], disposition=h[4], camera=h[5], count=h[7:9],
                             scale_a=h[9], scale_b=h[10], direction=f[0:3], offset=f[3:6], distribution_radius=f[6:8], velocity=f[8:10],
                             cone=f[10], angular_velocity=f[11:13], radius=f[13:15], tint_lower=f[15:19], tint_upper=f[19:23]))
    at += nm * EMITTER_SIZE
    parts = []
    for i in range(np_):
        v = struct.unpack_from("<I2H2BH8f", data, at + PART_SIZE * i)
        parts.append(dict(bitmap=v[0], first_sprite=v[1], sprite_count=v[2], blend=v[3], orientation=v[4], flags=v[5], life=v[6:8],
                          fade_in=v[8], fade_out=v[9], radius_animation=v[10:12], grav=v[12], drag_k=v[13]))
    at += np_ * PART_SIZE
    sprites = []
    for i in range(ns):
        v = struct.unpack_from("<B3x4f", data, at + SPRITE_SIZE * i)
        sprites.append((v[0], v[1:5]))
    return dict(feet=feet, vehicle_foot=None if vfoot == NONE16 else vfoot, vehis=vehis, recipes=recipes, events=events, emitters=emitters,
                parts=parts, sprites=sprites)


def part_sprites(entry, part_node):
    """The sprite list of a part from its bitmaps.json entry: the initial sequences when the part has any (particle_next_sequence :476),
    else the looping ones, flattened; a sequence without sprite rectangles (a plain 2D bitmap) is its bitmap data, whole."""
    seqs = entry["sequences"]
    first, initial, looping = part_node["first sequence index"], part_node["initial sequence count"], part_node["looping sequence count"]
    lo, n = (first, initial) if initial > 0 else (first + initial, looping)
    if not seqs:
        return []
    picked = range(max(0, min(lo, len(seqs) - 1)), max(0, min(lo, len(seqs) - 1)) + max(1, n))   # sequence_index PIN(0, count - 1)
    out = []
    for s in picked:
        if s >= len(seqs):
            break
        seq = seqs[s]
        if seq["sprites"]:
            out += [(sp["bitmap"], (sp["left"], sp["top"], sp["right"], sp["bottom"])) for sp in seq["sprites"]]
        else:
            out += [(seq["first"] + k, (0.0, 0.0, 1.0, 1.0)) for k in range(max(1, seq["count"]))]
    return out


def part_physics(part_node):
    """(grav wu/s^2 downwards, drag_k) of a part's point physics (point_physics.c point_physics_update :143-176)."""
    dep = part_node["physics"]
    if not dep:
        return 0.0, 0.0
    p = dep.tag.node
    mass = p["mass scale"] + AIR_MASS                    # runtime_mass_over_radius_cubed + air
    buoyancy = 0.0 if p["flags"] & PPHY_NO_GRAVITY else p["air gravity scale"]
    drag_k = p["air friction"] / mass if mass > 0 else 0.0
    return -GRAVITY * buoyancy, drag_k


def material_sets(root, vehicle_node):
    """(kept materials for every foot, extra materials only the vehicle foot keeps, share)."""
    kept, share = ef.material_set(root / "bsp")
    extra = set()
    if vehicle_node is not None:
        for ev in vehicle_node["effects"]:
            for m, row in enumerate(ev["materials"]):
                # DEFAULT_DUST at any share: src/matfx.c matfx_vehicle runs it for a material without a row of its own (Halo: DCE DEPARTURE, matfx.h)
                if m < MATERIALS and row["effect"] and (share.get(m, 0.0) > 0.0 or m == DEFAULT_DUST) and m not in kept:
                    extra.add(m)
    return kept, extra, share


def export(name):
    root = ROOT / "assets_build" / name
    report_path = root / "footsteps.json"
    if not report_path.exists():
        raise SystemExit(f"{report_path} missing: run export_footsteps.py first")
    foot_paths = json.loads(report_path.read_text(encoding="utf-8"))["feet"]
    bitmaps = {b["tag"]: b for b in json.loads((root / "bitmaps.json").read_text(encoding="utf-8"))}
    m = ht.load_map(name)
    foot_by_path = {t.path: t for t in m.find("foot")}
    vehicle_foot_tag = foot_by_path.get(VEHICLE_FOOT)
    vehis = [(t.index, t.node["material effects"].tag) for t in m.find("vehi") if t.node["material effects"]]
    kept, extra, share = material_sets(root, vehicle_foot_tag.node if vehicle_foot_tag else None)
    problems, notes = [], []

    feet_tags = []
    for p in foot_paths:
        if p not in foot_by_path:
            raise SystemExit(f"footsteps.json foot {p} is not a foot tag of {name}")
        feet_tags.append(foot_by_path[p])
    vehicle_foot = None
    used_vehicle_feet = sorted({f.index for _, f in vehis})
    if used_vehicle_feet:
        if len(used_vehicle_feet) > 1 or vehicle_foot_tag is None or used_vehicle_feet[0] != vehicle_foot_tag.index:
            problems.append(f"vehicle material effects other than {VEHICLE_FOOT}: {used_vehicle_feet} (only {VEHICLE_FOOT} is exported)")
        if vehicle_foot_tag is not None:
            vehicle_foot = len(feet_tags)
            feet_tags.append(vehicle_foot_tag)

    recipes, events, emitters, parts, sprites = [], [], [], [], []
    recipe_of, part_of = {}, {}

    def add_part(dep):
        idx = dep.tag.index
        if idx in part_of:
            return part_of[idx]
        node = dep.tag.node
        part_of[idx] = None
        bm = node["bitmap"]
        entry = bitmaps.get(bm.tag.index) if bm else None
        if entry is None:
            problems.append(f"part {dep.path}: bitmap {bm.path if bm else None} not in bitmaps.json: its rows are dropped")
            return None
        sp = part_sprites(entry, node)
        if not sp:
            problems.append(f"part {dep.path}: bitmap {bm.path} has no sequence: its rows are dropped")
            return None
        grav, drag_k = part_physics(node)
        blend = node["framebuffer blend function"]
        if blend not in ADDITIVE_BLENDS and blend != "alpha blend":
            notes.append(f"part {dep.path}: blend '{blend}' drawn as alpha blend")
        orientation = enum_index(node["orientation"], ORIENTATION, "orientation")
        if orientation == 2:   # parallel (1) is drawn along the velocity (#179, level.c draw_fx); perpendicular stays a screen-facing card
            notes.append(f"part {dep.path}: orientation '{node['orientation']}' drawn screen facing")
        if node["death effect"]:
            notes.append(f"part {dep.path}: death effect {node['death effect'].path} not spawned")
        parts.append(dict(bitmap=bm.tag.index, first_sprite=len(sprites), sprite_count=len(sp), blend=1 if blend in ADDITIVE_BLENDS else 0,
                          orientation=orientation, flags=node["flags"] & 0xFFFF, life=tuple(node["lifespan"]), fade_in=node["fade in time"],
                          fade_out=node["fade out time"], radius_animation=tuple(node["radius animation"]), grav=grav, drag_k=drag_k,
                          path=dep.path))
        sprites.extend(sp)
        part_of[idx] = len(parts) - 1
        return part_of[idx]

    def add_recipe(dep):
        idx = dep.tag.index
        if idx in recipe_of:
            return recipe_of[idx]
        node = dep.tag.node
        if len(recipes) >= MAX_RECIPES:
            problems.append(f"more than {MAX_RECIPES} recipes: {dep.path} dropped")
            recipe_of[idx] = None
            return None
        first_event = len(events)
        nloc = len(node["locations"])
        for e in node["events"]:
            if e["parts"]:
                notes.append(f"{dep.path}: {len(e['parts'])} effect part(s) (sound/light/decal) not exported")
            first_emitter = len(emitters)
            rows = e["particles"]
            if len(rows) > MAX_EMITTERS_PER_EVENT:
                problems.append(f"{dep.path}: an event with {len(rows)} particle rows: the first {MAX_EMITTERS_PER_EVENT} kept (OpenCE port cap)")
                rows = rows[:MAX_EMITTERS_PER_EVENT]
            for r in rows:
                if not r["particle type"] or r["location"] < 0 or r["location"] >= nloc:
                    continue   # effect_generate_particles :1934-1940 skips a row without a location the effect holds
                part = add_part(r["particle type"])
                if part is None:
                    continue
                emitters.append(dict(part=part, flags=r["flags"] & 0xFF, distribution=enum_index(r["distribution function"], DISTRIBUTION, "distribution"),
                                     environment=enum_index(r["create in"], CREATE_IN, "create in"),
                                     disposition=enum_index(r["violence mode"], VIOLENCE, "violence mode"),
                                     camera=enum_index(r["create"], CAMERA, "camera mode"), count=tuple(r["count"]),
                                     scale_a=r["a scales values"], scale_b=r["b scales values"], direction=tuple(r["relative direction vector"]),
                                     offset=tuple(r["relative offset"]), distribution_radius=tuple(r["distribution radius"]),
                                     velocity=tuple(r["velocity"]), cone=r["velocity cone angle"], angular_velocity=tuple(r["angular velocity"]),
                                     radius=tuple(r["radius"]), tint_lower=tuple(r["tint lower bound"]), tint_upper=tuple(r["tint upper bound"])))
            events.append(dict(skip=e["skip fraction"], delay=tuple(e["delay bounds"]), duration=tuple(e["duration bounds"]),
                               first_emitter=first_emitter, emitter_count=len(emitters) - first_emitter))
        recipes.append((first_event, len(events) - first_event))
        recipe_of[idx] = len(recipes) - 1
        report_recipes.append(dep.path)
        return recipe_of[idx]

    report_recipes = []
    feet = []
    for i, tag in enumerate(feet_tags):
        materials = kept | (extra if i == vehicle_foot else set())
        table = [[None] * MATERIALS for _ in range(EVENTS)]
        for e, ev in enumerate(tag.node["effects"]):
            if e >= EVENTS:
                if any(r["effect"] for r in ev["materials"]):
                    problems.append(f"{tag.path}: event {e} has effects past the {EVENTS} the runtime raises")
                continue
            for mat, row in enumerate(ev["materials"]):
                if mat < MATERIALS and mat in materials and row["effect"]:
                    table[e][mat] = add_recipe(row["effect"])
        feet.append(table)

    # Projectile water effects (projectiles.c projectile_collision :1759 and :1775, projectile_detonate :1465): one more foot table per projectile
    # tag whose water response (material 28) has an effect: event 0 the response's default effect, 1 its potential effect, 2 its detonation effect,
    # all on material 28. Listed with the vehi rows (the tag index -> foot, matfx_vehicle_foot): tag indexes are one space.
    proj_rows, proj_report = [], {}
    for t in m.find("proj"):
        responses = t.node["projectile material response"]
        if len(responses) <= PROJECTILE_WATER:
            continue
        row = responses[PROJECTILE_WATER]
        effects = {e: row[k] for e, k in enumerate(("default effect", "potential effect", "detonation effect")) if row[k] and row[k].tag}
        if not effects:
            continue
        table = [[None] * MATERIALS for _ in range(EVENTS)]
        for e, dep in effects.items():
            table[e][PROJECTILE_WATER] = add_recipe(dep)
        proj_rows.append((t.index, len(feet)))
        proj_report[t.path] = {str(e): dep.path for e, dep in effects.items()}
        feet.append(table)
    # Vehicle death effects (damage.c object_deplete_body :549 body_depleted_effect, object_destroy :623 body_destroyed_effect: effect_new_from_object): the
    # particle events of the effect are a recipe; one more foot table per effect tag (event 0, material 0), keyed by the EFFECT's tag index in the vehis rows
    # (matfx_vehicle_foot(tag), src/matfx.h matfx_effect). The burning events (every event after the first) are capped to DEATH_BURN_CAP particles in all.
    death_rows, death_report, death_seen = [], {}, set()
    for t in m.find("vehi"):
        dep = t.node["collision model"]
        coll = dep.tag.node if dep and dep.tag else None
        if coll is None:
            continue
        for key in DEATH_EFFECT_KEYS:
            eff = coll[key]
            if not eff or not eff.tag or eff.tag.index in death_seen:
                continue
            death_seen.add(eff.tag.index)
            before = len(recipes)
            r = add_recipe(eff)
            if r is None:
                continue
            if len(recipes) > before:   # a recipe made for this effect: cap its burning events (a shared recipe was capped when it was made)
                first, count = recipes[r]
                for ev in events[first + 1:first + count]:
                    rows = emitters[ev["first_emitter"]:ev["first_emitter"] + ev["emitter_count"]]
                    total = sum(row["count"][1] for row in rows)
                    if total > DEATH_BURN_CAP:
                        k = DEATH_BURN_CAP / total
                        for row in rows:
                            row["count"] = tuple(max(1, int(round(c * k))) if c > 0 else 0 for c in row["count"])
                        notes.append(f"{eff.path}: a burning event capped from {total} to {sum(row['count'][1] for row in rows)} particles")
            table = [[None] * MATERIALS for _ in range(EVENTS)]
            table[0][0] = r
            death_rows.append((eff.tag.index, len(feet)))
            death_report[eff.path] = {"vehicle": t.path, "key": key, "recipe": r}
            feet.append(table)
    # Vehicle hover thruster effects (units/vehicles.c create_ghost_effect :1224-1294, the vehi tag's `effect`: the Wraith's, Banshee's and dropship's `antigravity particles`, the
    # Pelican's `pelican landing dust`): one foot table per effect tag with the recipe on event 0 / material 0, listed under the vehi tag index | 0x80000000 (the plain vehi tag
    # index is the slip foot; src/level.c vehicle_thruster_dust). Only the alien scout / fighter call create_ghost_effect, and only a model with a `hover thrusters` marker makes
    # anything at run time; the recipes are exported for every vehi that has an effect.
    thruster_rows, thruster_report = [], {}
    for t in m.find("vehi"):
        eff = t.node["effect"]
        if not eff or not eff.tag:
            continue
        r = add_recipe(eff)
        if r is None:
            continue
        table = [[None] * MATERIALS for _ in range(EVENTS)]
        table[0][0] = r
        thruster_rows.append((t.index | 0x80000000, len(feet)))
        thruster_report[t.path] = {"effect": eff.path, "recipe": r}
        feet.append(table)
    flood_rows, flood_report = [], {}   # #111 (FLOOD_KEYS)
    by_path = {t.path: t for t in m.find("bipd")}
    for role, path, key in FLOOD_SOURCES:
        if FLOOD_KEYS[role] in {k for k, _ in flood_rows} or path not in by_path:
            continue
        dep = by_path[path].node["collision model"]
        eff = dep.tag.node[key] if dep and dep.tag else None
        if not eff or not eff.tag:
            continue
        before = len(recipes)
        r = add_recipe(eff)
        if r is None:
            continue
        if len(recipes) > before:   # a recipe made for this effect (a shared one keeps its counts)
            first, count = recipes[r]
            rows = [row for ev in events[first:first + count] for row in emitters[ev["first_emitter"]:ev["first_emitter"] + ev["emitter_count"]]]
            total = cap_counts(rows, FLOOD_CAPS[role])
            notes.append(f"{eff.path}: the Flood {role} effect capped from {total} to {sum(row['count'][1] for row in rows)} particles")
        table = [[None] * MATERIALS for _ in range(EVENTS)]
        table[0][0] = r
        flood_rows.append((FLOOD_KEYS[role], len(feet)))
        flood_report[role] = {"effect": eff.path, "biped": path, "key": key, "recipe": r}
        feet.append(table)
    vehi_rows = sorted(death_rows + thruster_rows + flood_rows + [(tag, vehicle_foot) for tag, f in vehis if vehicle_foot is not None and f.index == vehicle_foot_tag.index] + proj_rows)
    data = pack_matfx(feet, vehicle_foot, vehi_rows, recipes, events, emitters, parts, sprites)
    (root / "sfx").mkdir(parents=True, exist_ok=True)
    (root / "sfx" / "matfx.bin").write_bytes(data)
    used = {(f, e, mat): r for f, t in enumerate(feet) for e, row in enumerate(t) for mat, r in enumerate(row) if r is not None}
    report = {"map": name, "feet": [t.path for t in feet_tags], "vehicle_foot": vehicle_foot, "vehis": [[t, f] for t, f in vehi_rows], "projectile_water": proj_report, "vehicle_death": death_report, "vehicle_thrusters": thruster_report, "flood_death": flood_report,
              "materials_kept": sorted(kept), "vehicle_extra_materials": sorted(extra),
              "material_share": {str(k): round(v, 4) for k, v in sorted(share.items())},
              "recipes": report_recipes, "table": {f"{f}/{e}/{mat}": report_recipes[r] for (f, e, mat), r in sorted(used.items())},
              "events": len(events), "emitters": len(emitters), "parts": [p["path"] for p in parts], "sprites": len(sprites),
              "problems": problems, "notes": sorted(set(notes)), "file_bytes": len(data)}
    (root / "matfx.json").write_text(json.dumps(report, indent=1), encoding="utf-8")
    print(f"matfx.bin {len(data)} B: {len(feet)} foot table(s), {len(recipes)} recipes, {len(emitters)} emitters, {len(parts)} parts, "
          f"{len(sprites)} sprites, materials {sorted(kept)} + vehicle {sorted(extra)}")
    for p in problems:
        print(f"  WARNING {p}")
    return report


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--map", default="a10")
    args = parser.parse_args(argv)
    export(args.map)


if __name__ == "__main__":
    main()
