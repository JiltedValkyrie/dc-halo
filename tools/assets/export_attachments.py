#!/usr/bin/env python3
"""Object attachments of the placed objects of one map (CE fidelity plan Phase B1, docs/CAMPAIGN_PRESENTATION.md "Attachment emitters").

  python tools/assets/export_attachments.py --map a10

OpenCE (<OpenCE checkout>/source):
  objects/objects.c attachments_new :3272-3370   every object makes, per entry of its tag's `attachments` block: a light (ligh, light_new), a
        looping sound (lsnd, game_looping_sound_new), a looping effect (effe, effect_new_looping), a contrail (cont) or an attached particle
        system (pctl, particle_system_new_attached), on the attachment's marker, gated and scaled by its primary scale function
        (reference - 1: none = always, scale 1)
  objects/objects.c object_get_marker_by_name :1960-1996   a marker name the model does not have gives no marker: nothing is emitted. An empty
        name is node 0's origin.
  models/models.c model_get_marker_by_name :832-905   every instance of the name on the object's chosen permutation of its region
  effects/effects.c effect_build_locations :2748-2803   an effect's own `locations` name the markers its particles leave from
  effects/effects.c effect_allowed_by_environment :2595-2631   `space only` (vacuum) never emits

One walk over every scenario placement kind (scenery, bipeds, vehicles, equipment, weapons, machines, controls, light fixtures) and its
palette tag's `attachments` block, as export_vehicles.py sound_attachments (:332-348) and vehicle_audio.py census do for vehicles.

Output (assets_build/<map>/):
  attachments.json   PC only: every attachment row of every placed object (ligh / pctl / effe / lsnd / cont: tag, marker, the markers found,
                     primary and secondary scale function, change colour), the owner's object functions, and per pctl / effe what the runtime
                     keeps and leaves out. Phase B2 (dynamic lights) reads the ligh rows from its own exporter.
  bsp/<name>.att     the DCAT emitter table of the pctl / effe attachments (src/fx.h, layout there): the flattened particle systems and
                     effects of the map, then this BSP's instances (static placements of its .pl, plus one template per vehicles.bin type,
                     and one per attachment of the projectiles in PROJECTILE_EMITTERS: owner_kind 5)

A non-empty marker or effect location name the owner's model lacks emits nothing there, as OpenCE; it is listed in attachments.json
missing_markers and printed, and is a build error on a10 / a30 (STRICT_MAPS, --strict): retail c20 (platform `lightning`) and d20 (coolant
bubble `reflection`) carry such tags, so the other maps keep OpenCE's silence instead of failing. Permutation 0 of every region is the one whose marker instances count (DREAMCAST ADAPTATION: OpenCE picks the
object's region permutations; the a10 / a30 emitters have one permutation)."""
import argparse
import json
import math
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import cutscene_profiles as cp  # noqa: E402
import export_dynamic_lights as edl  # noqa: E402  (object incoming values, phase B2)
import object_functions as of  # noqa: E402
import projectile_effects  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
MAGIC, VERSION = b"DCAT", 2
SECTIONS = ("sprites", "seqs", "keys", "tstates", "gens", "events", "effects", "insts", "locs", "points", "funcs", "parts")
ROW_SIZE = dict(sprites=24, seqs=4, keys=84, tstates=56, gens=192, events=28, effects=20, insts=52, locs=4, points=48, funcs=64, parts=12)
# v2 (2026-10-21, scripted effects): an event carries its effect parts (effects.c effect_generate_parts :1293-1898), one 12 B row each:
#   kind u8 (PART_*), location u8, effect u16 (PART_PCTL: the fx_effect_t of the particle system the part makes), tag u32 (the part's tag index:
#   snd! / ligh / proj), pad u32. The runtime starts a PART_PCTL system at the event's location and plays a PART_SOUND; the other kinds are listed
#   for the report and left to the caller (src/fx.h fx_part_t).
PART_PCTL, PART_SOUND, PART_LIGHT, PART_PROJ, PART_OTHER = 0, 1, 2, 3, 4
PART_KINDS = {"pctl": PART_PCTL, "snd!": PART_SOUND, "ligh": PART_LIGHT, "proj": PART_PROJ}
# owner_kind of the scripted instances (one per effect a script fires, effect_new at a cutscene flag; one per particle system such an effect's parts
# make): no owner object, one identity point per location, the caller places the emitter (src/level.c scripted effects)
OWNER_SCRIPTED_EFFECT, OWNER_SCRIPTED_PCTL = 2, 3
# owner_kind 4: an object tag's attachment for its CUTSCENE actors (objects.c attachments_new runs for every object, the ones a cutscene creates too:
# x30's poa_fire_emitter debris on the Autumn). One template per palette object tag with emitters, keyed by its model tag (owner_model); the runtime
# runs one emitter per cutscene actor of that model (src/level.c att_cinematic)
OWNER_CINEMATIC = 4
# owner_kind 5: a projectile's attachment (objects.c attachments_new makes a projectile's attachments when it is created). One template per projectile
# tag in PROJECTILE_EMITTERS: owner_model is the proj tag index (the weapon table's projectile record carries the same index, export_weapons.py), and the
# runtime runs one emitter per live projectile of that tag (src/level.c proj_att_update).
OWNER_PROJECTILE = 5
# The projectile tags whose attachments the runtime runs, and whose hand-drawn look it drops (2026-12-11, #593: the rocket, the frag and plasma grenades,
# the charged plasma rifle bolt and the two fuel rods join the Wraith mortar). The rest of the projectiles with a pctl / effe attachment are listed in
# attachments.json ("projectiles") and not packed: the plain plasma bolts, the Ghost and turret bolts and the Scorpion shell keep the port's look.
# Each tag adds its generators to every BSP's .att (resident RAM; attachments.json "bytes_tables") and its live particles to the pool.
PROJECTILE_EMITTERS = ("vehicles\\wraith\\wraith mortar", "weapons\\rocket launcher\\rocket", "weapons\\frag grenade\\frag grenade",
                       "weapons\\plasma grenade\\plasma grenade", "weapons\\plasma rifle\\charged bolt", "weapons\\fuel rod gun\\fuel rod",
                       "vehicles\\banshee\\banshee fuel rod", "vehicles\\banshee\\mp_banshee fuel rod")
# The light volume (mgs2 widget) of a projectile is FX_LIGHT_ROWS = 2 point rows in the points table (src/fx.h). Row 0 holds count, offset from marker,
# length, radius hither / yon, the radius, offset and colour exponents, the brightness exponent, the near / far fade distances and the perpendicular
# brightness. Row 1 holds the parallel brightness and the colour hither and yon (a, r, g, b). The template row names row 0 in its pl_row field.
FX_LIGHT_ROWS = 2
GEN_PART, GEN_PCTL = 0, 1
FUNCTION_OUT = {"none": -1, "a out": 0, "b out": 1, "c out": 2, "d out": 3}
TICKS = 30.0
STRICT_MAPS = {"a10", "a30"}   # the maps whose emitters are proven marker-complete: a missing marker there is a build error
GRAVITY = 0.0035651792 * TICKS * TICKS   # physics.c :287 global_gravity per tick^2 -> wu/s^2 (point_physics.c :158)
AIR_MASS = 0.0011 * 118613.34             # point_physics.c :41 global_air_mass_over_radius_cubed
BLENDS = {"alpha blend": 0, "add": 1}     # framebuffer blend functions the PVR path draws (level.c draw_fx)
DIST = ["start", "end", "constant", "buildup", "falloff", "buildup and falloff"]
CREATE = ["default", "explosion", "jet"]
# flag bits (src/fx.h FXG_*)
FXG = dict(SELF_ILLUM=1, RANDOM_ANGLE=2, RANDOM_FRAME=4, ANIM_BACK=8, ROTATIONAL=16, TYPE_LOOP=32, TYPE_BACK=64, ONCE_PER_FRAME=128,
           ATTACHED=256, RATE_SCALES=512, SCALE_SCALES=1024, INITIAL_SCALES=2048, MIN_SCALES=4096, DISABLED=8192, MIRROR_U=16384,
           MIRROR_V=32768)
# ParticleFlags (particle.json): 0 can animate backwards, 1 animation stops at rest, 2 starts on random frame, 3 animate once per frame,
# 4 dies at rest, 5 dies on contact with structure, 6 tint from diffuse texture, 7 dies on contact with water, 8 dies on contact with air,
# 9 self illuminated, 10 random horizontal mirroring, 11 random vertical mirroring
PART_DIES_IN_AIR = 1 << 8


class BuildError(ValueError):
    pass


# ---------------------------------------------------------------------------------------------------------------------------------------
# markers (model space, rest pose)

def marker_matrix(q, p):
    """matrix4x3_from_point_and_quaternion: columns forward, left, up (cinematic_markers.matrix convention)."""
    from cinematic_markers import matrix
    return matrix(q, p)


def node_world(model_node):
    from cinematic_markers import matrix
    world = []
    for n in model_node["nodes"]:
        m = matrix(n["default rotation"], n["default translation"])
        parent = n["parent node index"]
        world.append(world[parent] @ m if 0 <= parent < len(world) else m)
    return world


def markers(model, name):
    """objects.c object_get_marker_by_name: every instance of `name` on permutation 0 of its region, in model space (4x4, columns forward,
    left, up, position); '' -> node 0's matrix; None when the model has no such marker (nothing is emitted)."""
    world = node_world(model.node)
    if not name:
        return [world[0] if world else np.eye(4)]
    out = []
    for mk in model.node["markers"]:
        if (mk["name"] or "").lower() != name.lower():   # models.c model_find_marker compares with _stricmp
            continue
        for inst in mk["instances"]:
            if inst["permutation index"] != 0:
                continue
            node = inst["node index"]
            if not 0 <= node < len(world):
                continue
            out.append(world[node] @ marker_matrix(inst["rotation"], inst["translation"]))
    return out or None


def point_row(m):
    return struct.pack("<12f", *m[:3, 3], *m[:3, 0], *m[:3, 1], *m[:3, 2])


# ---------------------------------------------------------------------------------------------------------------------------------------
# bitmaps.json: sprites and sequences

class Sheets:
    def __init__(self, bitmaps_json):
        self.by_tag = {int(e["tag"]): e for e in bitmaps_json}
        self.sprites = []
        self.seqs, self.seq_index = [], {}

    def entry(self, tag, path):
        e = self.by_tag.get(tag.index)
        if e is None:
            raise BuildError(f"{path}: bitmap {tag.path} is not in bitmaps.json (bitmaps step)")
        return e

    def sequence(self, tag, seq_index, path):
        """fx_seq_t index of sequence seq_index of bitmap tag (sprites; a plain sequence uses its bitmaps whole); -> (index, sprite pixel
        extents [(w, h)])."""
        e = self.entry(tag, path)
        seqs = e["sequences"]
        if not seqs:
            seqs = [{"first": 0, "count": len(e["data"]), "sprites": []}]
        seq_index = max(0, min(seq_index, len(seqs) - 1))   # particles.c :528 PIN(sequence, 0, count - 1)
        key = (tag.index, seq_index)
        s = seqs[seq_index]
        rows = [(int(sp["bitmap"]), (float(sp["left"]), float(sp["top"]), float(sp["right"]), float(sp["bottom"]))) for sp in s["sprites"]]
        if not rows:
            rows = [(b, (0.0, 0.0, 1.0, 1.0)) for b in range(int(s["first"]), int(s["first"]) + max(1, int(s["count"])))]
        extents = []
        for b, uv in rows:
            if not 0 <= b < len(e["data"]):
                raise BuildError(f"{path}: {tag.path} sequence {seq_index} sprite on bitmap {b} of {len(e['data'])}")
            d = e["data"][b]
            extents.append((abs(uv[2] - uv[0]) * d["w"], abs(uv[3] - uv[1]) * d["h"]))
        if key not in self.seq_index:   # a new sequence gets its own consecutive sprite rows (fx_seq_t is a range)
            idx0 = len(self.sprites)
            for b, uv in rows:
                self.sprites.append(struct.pack("<IB3x4f", tag.index, b, *uv))
            self.seq_index[key] = len(self.seqs)
            self.seqs.append(struct.pack("<HH", idx0, len(rows)))
        return self.seq_index[key], extents


# ---------------------------------------------------------------------------------------------------------------------------------------
# point physics

def pphy_numbers(dep, radius=None, attached=False):
    """(drag, grav) of a pphy tag. drag: radius None -> drag_k (fraction lost per second per 1 / radius: t = dt drag_k / r), else the
    fraction per second at that radius; grav: downward wu/s^2 (point_physics.c :106-176; attached particles particles.c :731-759)."""
    if not dep:
        return 0.0, 0.0, {}
    n = dep.tag.node
    mass = float(n["mass scale"])
    friction = float(n["air friction"])
    no_gravity = bool(int(n["flags"]) >> 5 & 1)
    if attached:   # particles.c :731-759: friction / mass of the particle alone, no gravity, no air mass
        drag_k = friction / mass if mass > 0 else 0.0
        grav = 0.0
    else:
        drag_k = friction / (mass + AIR_MASS)
        grav = 0.0 if no_gravity else -GRAVITY * float(n["air gravity scale"])
    info = dict(pphy=dep.path, mass_scale=mass, air_friction=friction, air_gravity_scale=float(n["air gravity scale"]), flags=int(n["flags"]))
    if radius is not None:
        return (drag_k / radius if radius > 1e-6 else 0.0), grav, info
    return drag_k, grav, info


# ---------------------------------------------------------------------------------------------------------------------------------------
# flattening

class Packer:
    def __init__(self, sheets):
        self.sheets = sheets
        self.keys, self.tstates, self.gens, self.events, self.effects, self.parts = [], [], [], [], [], []
        self.effect_index, self.effect_report = {}, {}
        self.part_systems = []   # fx_effect_t indices of the particle systems effect parts make (the scripted pctl instances)

    # -- part (effe particles) --
    def part_gen(self, p, location, path, notes):
        part = p["particle type"].tag
        n = part.node
        pflags = int(n["flags"])
        bitmap = n["bitmap"]
        if not bitmap:
            raise BuildError(f"{part.path}: no bitmap")
        blend_name = n["framebuffer blend function"]
        blend = BLENDS.get(blend_name)
        if blend is None:
            notes.append(f"{part.path}: blend {blend_name!r} drawn as alpha blend")
            blend = 0
        first = int(n["first sequence index"])
        ni, nl, nf = int(n["initial sequence count"]), int(n["looping sequence count"]), int(n["final sequence count"])
        seq_rows, extents = [], []
        for s in range(first, first + ni + nl + nf):
            si, ex = self.sheets.sequence(bitmap.tag, s, part.path)
            seq_rows.append(si)
            extents += ex
        if not seq_rows:
            raise BuildError(f"{part.path}: no sequence (initial, looping and final counts are 0)")
        if seq_rows != list(range(seq_rows[0], seq_rows[0] + len(seq_rows))):   # the generator addresses them as one run
            base = len(self.sheets.seqs)
            for si in seq_rows:
                self.sheets.seqs.append(self.sheets.seqs[si])
            seq_rows = list(range(base, base + len(seq_rows)))
        oow = float(n["sprite size"])
        size_k = (sum(max(w, h) for w, h in extents) / len(extents)) * oow if extents and oow > 0 else 1.0
        flags = int(p["flags"])
        attached = bool(flags & 1)
        drag_k, grav, phys = pphy_numbers(n["physics"], attached=attached)
        f = 0
        f |= FXG["SELF_ILLUM"] if pflags >> 9 & 1 else 0
        f |= FXG["RANDOM_ANGLE"] if flags >> 1 & 1 else 0
        f |= FXG["RANDOM_FRAME"] if pflags >> 2 & 1 else 0
        f |= FXG["ANIM_BACK"] if pflags & 1 else 0
        f |= FXG["ONCE_PER_FRAME"] if pflags >> 3 & 1 else 0
        f |= FXG["ATTACHED"] if attached else 0
        f |= FXG["MIRROR_U"] if pflags >> 10 & 1 else 0
        f |= FXG["MIRROR_V"] if pflags >> 11 & 1 else 0
        if pflags & 1:
            notes.append(f"{part.path}: `can animate backwards` not followed")
        if float(n["minimum size"]) > 0:
            notes.append(f"{part.path}: minimum size {float(n['minimum size'])} px not followed")
        if n["orientation"] != "screen facing":
            notes.append(f"{part.path}: orientation {n['orientation']!r} drawn screen facing")
        if pflags & (1 << 4 | 1 << 5):
            notes.append(f"{part.path}: dies at rest / on structure contact not followed (no point physics collision)")
        if flags >> 3 & 3:
            notes.append(f"{path}: tint hsv interpolation drawn in rgb")
        direction = [float(v) for v in p["relative direction vector"]]
        if not any(direction):
            y, pt = p["relative direction"]
            direction = [math.cos(y) * math.cos(pt), math.sin(y) * math.cos(pt), math.sin(pt)]
        count = p["count"]
        row = struct.pack("<8B6HI11f8f6f8f4f3f2I",
                          GEN_PART, blend, location, DIST.index(p["distribution function"]) if isinstance(p["distribution function"], str) else int(p["distribution function"]),
                          0, ni, nl, nf,
                          seq_rows[0], 0, 0, 0, 0, 0,
                          f,
                          float(count[0]), float(count[1]), *map(float, p["distribution radius"]), *map(float, p["velocity"]),
                          float(p["velocity cone angle"]), *map(float, p["angular velocity"]), *map(float, p["radius"]),
                          *map(float, p["tint lower bound"]), *map(float, p["tint upper bound"]),
                          *direction, *map(float, p["relative offset"]),
                          *map(float, n["lifespan"]), float(n["fade in time"]), float(n["fade out time"]), *map(float, n["radius animation"]),
                          *map(float, n["animation rate"]),
                          drag_k, grav, float(n["fade end size"]), size_k,
                          0.0, 0.0, 0.0,
                          int(p["a scales values"]), int(p["b scales values"]))
        assert len(row) == ROW_SIZE["gens"], len(row)
        self.gens.append(row)
        return dict(kind="part", part=part.path, bitmap=bitmap.path, blend=blend_name, life=list(n["lifespan"]),
                    fade=[float(n["fade in time"]), float(n["fade out time"])], radius=list(p["radius"]), radius_animation=list(n["radius animation"]),
                    count=list(count), size_k=round(size_k, 4), sequences=[first, ni, nl, nf], physics=phys, flags=f, location=location)

    # -- pctl types --
    def pctl_gens(self, tag, notes):
        n = tag.node
        rows, report = [], []
        for ti, ty in enumerate(n["particle types"]):
            tflags = int(ty["flags"])
            states, pstates = list(ty["states"]), list(ty["particle states"])
            if not states or not pstates:
                notes.append(f"{tag.path} type {ti}: no type or particle states (particle_system_initialize fails: no system)")
                continue
            if tflags >> 2 & 1:
                notes.append(f"{tag.path} type {ti}: particle states loop not followed (the particle dies after its last state)")
            if tflags >> 7 & 1:
                notes.append(f"{tag.path} type {ti}: rotational sprites animate sideways not followed")
            rotational = ty["complex sprite render mode"] == "rotational"
            if rotational:
                notes.append(f"{tag.path} type {ti}: rotational sprites drawn face-on only (no edge-on sequence)")
            radius = float(ty["radius"])
            tstate_first = len(self.tstates)
            rmult0 = float(states[0]["radius multiplier"])
            for s in states:
                create = s["particle creation physics"]
                create = CREATE.index(create) if isinstance(create, str) else int(create)
                self.tstates.append(struct.pack("<4f2f7fB3x", *map(float, s["duration bounds"]), *map(float, s["transition time bounds"]),
                                                float(s["particle creation rate"]), float(s["minimum particle count"]),
                                                float(s["scale multiplier"]), *map(float, s["color multiplier"]),
                                                float(s["animation rate multiplier"]), float(s["rotation rate multiplier"]), create))
            key_first = len(self.keys)
            t0 = [0.0, 0.0]
            keyrep = []
            for k, ps in enumerate(pstates):
                d, tr = ps["duration bounds"], ps["transition time bounds"]
                t1 = [t0[0] + float(d[0]), t0[1] + float(d[1])]
                bitmap = ps["bitmaps"]
                if not bitmap:
                    raise BuildError(f"{tag.path} type {ti} state {k}: no bitmap")
                si, ex = self.sheets.sequence(bitmap.tag, int(ps["sequence index"]), tag.path)
                e = self.sheets.entry(bitmap.tag, tag.path)
                # build_sprite_compute_scale: scale x the bitmap's pixel width, applied to the sprite's uv extent around its registration point
                half_px = sum(max(w, h) for w, h in ex) / len(ex) / 2.0 if ex else e["data"][0]["w"] / 2.0
                r_phys = radius * rmult0 * float(ps["radius multiplier"])
                drag, grav, phys = pphy_numbers(ps["point physics"], radius=r_phys)
                blend_name = ps["framebuffer blend function"]
                blend = BLENDS.get(blend_name)
                if blend is None:
                    notes.append(f"{tag.path} state {ps['name']}: blend {blend_name!r} drawn as alpha blend")
                    blend = 0
                sc = ps["scale"]
                self.keys.append(struct.pack("<4f2f4f4f2f2f2fHBx", t0[0], t0[1], t1[0], t1[1], float(sc[0]) * half_px, float(sc[1]) * half_px,
                                             *map(float, ps["color 1"]), *map(float, ps["color 2"]),
                                             *map(float, ps["rotation rate"]), *map(float, ps["animation rate"]), drag, grav, si, blend))
                keyrep.append(dict(state=ps["name"], t0=list(t0), t1=list(t1), size=[float(sc[0]) * half_px, float(sc[1]) * half_px],
                                   color=[list(ps["color 1"]), list(ps["color 2"])], bitmap=bitmap.path, blend=blend_name, drag=drag, grav=grav))
                t0 = [t1[0] + float(tr[0]), t1[1] + float(tr[1])]
            f = 0
            f |= FXG["ROTATIONAL"] if rotational else 0
            f |= FXG["TYPE_LOOP"] if tflags & 1 else 0
            f |= FXG["TYPE_BACK"] if tflags >> 1 & 1 else 0
            f |= FXG["DISABLED"] if tflags >> 8 & 1 else 0
            f |= FXG["INITIAL_SCALES"] if tflags >> 10 & 1 else 0
            f |= FXG["MIN_SCALES"] if tflags >> 11 & 1 else 0
            f |= FXG["RATE_SCALES"] if tflags >> 12 & 1 else 0
            f |= FXG["SCALE_SCALES"] if tflags >> 13 & 1 else 0
            k3 = [float(c["k"]) for c in ty["physics constants"]][:3] + [0.0] * 3
            initial_create = ty.get("particle creation physics", "default") if hasattr(ty, "get") else "default"
            initial_create = CREATE.index(initial_create) if isinstance(initial_create, str) else int(initial_create)
            row = struct.pack("<8B6HI11f8f6f8f4f3f2I",
                              GEN_PCTL, 0, 0, initial_create, min(255, int(ty["initial particle count"])), 0, 0, 0,
                              0, key_first, len(pstates), tstate_first, len(states), 0,
                              f, *([0.0] * 11), *([0.0] * 8), *([0.0] * 6), *([0.0] * 8), 0.0, 0.0, 0.0, 0.0, *k3[:3], 0, 0)
            assert len(row) == ROW_SIZE["gens"]
            rows.append(row)
            report.append(dict(kind="pctl", type=ty["name"], radius=radius, rotational=rotational, flags=f, initial=int(ty["initial particle count"]),
                               constants=k3[:3], type_states=[dict(name=s["name"], duration=list(s["duration bounds"]),
                                                                   transition=list(s["transition time bounds"]), rate=float(s["particle creation rate"]),
                                                                   minimum=float(s["minimum particle count"]), create=s["particle creation physics"],
                                                                   color=list(s["color multiplier"])) for s in states],
                               particle_states=keyrep))
        if len(rows) > 4:
            raise BuildError(f"{tag.path}: {len(rows)} particle types, the runtime keeps 4 (FX_EMIT_TYPES)")
        return rows, report

    def effect(self, att_type):
        """fx_effect_t index of an effe / pctl tag (shared by every attachment of it). -> (index, report dict)."""
        tag = att_type.tag
        if tag.index in self.effect_index:
            return self.effect_index[tag.index], self.effect_report[tag.index]
        notes = []
        if att_type.cls == "pctl":
            rows, report = self.pctl_gens(tag, notes)
            gen_first = len(self.gens)
            self.gens.extend(rows)
            locations = [None]   # the attachment's own marker
            row = struct.pack("<I4B6H", tag.index, GEN_PCTL, 0, -1 & 0xFF, -1 & 0xFF, 0, 0, gen_first, len(rows), 1, 0)
            rep = dict(tag=tag.path, cls="pctl", gens=report, notes=notes, locations=["<attachment marker>"], generators=len(rows))
        else:
            n = tag.node
            for ev in n["events"]:   # the particle systems its parts make first: their generators must not split this effect's range
                for pt in ev["parts"]:
                    if pt["type"] and pt["type"].cls == "pctl":
                        sub, _ = self.effect(pt["type"])
                        if sub not in self.part_systems:
                            self.part_systems.append(sub)
            locations = [(loc["marker name"] or "") for loc in n["locations"]]
            event_first, gen_first = len(self.events), len(self.gens)
            evrep = []
            for ei, ev in enumerate(n["events"]):
                g0 = len(self.gens)
                gens = []
                for pi, p in enumerate(ev["particles"]):
                    why = None
                    if not p["particle type"]:
                        why = "no particle tag"
                    elif p["create in"] == "space only":
                        why = "space only: effects.c :2595-2631 vacuum never emits"
                    elif p["create in"] == "water only":
                        why = "water only: the port has no underwater test (never emits)"
                    elif p["create"] == "only in first person":
                        why = "only in first person: a placed object has no first person instance"
                    elif p["violence mode"] == "nonviolent mode only":
                        why = "nonviolent mode only (effect_part_allowed_by_disposition)"
                    elif int(p["particle type"].tag.node["flags"]) & PART_DIES_IN_AIR:
                        why = "the particle dies on contact with air (particles.c :709-718) and the port has no water"
                    elif not 0 <= int(p["location"]) < len(locations):
                        why = f"location {int(p['location'])} of {len(locations)}"
                    if why:
                        gens.append(dict(particle=p["particle type"].path if p["particle type"] else None, skipped=why))
                        continue
                    if len(self.gens) - g0 >= 16:
                        notes.append(f"{tag.path} event {ei}: more than 16 particle blocks, the rest are left out (FX_EMIT_EVENT_GENS)")
                        break
                    gens.append(self.part_gen(p, int(p["location"]), tag.path, notes))
                parts = [dict(type=pt["type"].cls if pt["type"] else None, tag=pt["type"].path if pt["type"] else None) for pt in ev["parts"]]
                part_rows = []
                for pt in ev["parts"]:
                    dep = pt["type"]
                    if not dep:
                        continue
                    kind = PART_KINDS.get(dep.cls, PART_OTHER)
                    sub = 0xFFFF
                    if kind == PART_PCTL:
                        sub, _ = self.effect(dep)
                        if sub not in self.part_systems:
                            self.part_systems.append(sub)
                    loc = int(pt["location"]) if "location" in pt else 0
                    part_rows.append(struct.pack("<BBHII", kind, loc if 0 <= loc < 256 else 0, sub, dep.tag.index, 0))
                kept = [p for p in parts if p["type"] not in PART_KINDS]
                if kept:
                    notes.append(f"{tag.path} event {ei}: {len(kept)} effect parts ({', '.join(sorted({p['type'] or '?' for p in kept}))}) "
                                 "are not made by the runtime (damage, decals, objects)")
                part_first = len(self.parts)
                self.parts.extend(part_rows)
                self.events.append(struct.pack("<5f4H", float(ev["skip fraction"]), *map(float, ev["delay bounds"]),
                                               *map(float, ev["duration bounds"]), g0, len(self.gens) - g0, part_first, len(part_rows)))
                evrep.append(dict(skip=float(ev["skip fraction"]), delay=list(ev["delay bounds"]), duration=list(ev["duration bounds"]),
                                  particles=gens, parts=parts))
            if len(n["events"]) > 127:
                raise BuildError(f"{tag.path}: {len(n['events'])} events")
            ls, le = int(n["loop start event"]), int(n["loop stop event"])
            row = struct.pack("<I2B2b6H", tag.index, GEN_PART, int(n["flags"]) & 0xFF, max(-128, min(127, ls)), max(-128, min(127, le)),
                              event_first, len(n["events"]), gen_first, len(self.gens) - gen_first, max(1, len(locations)), 0)
            rep = dict(tag=tag.path, cls="effe", flags=int(n["flags"]), loop=[ls, le], locations=locations, events=evrep, notes=notes,
                       generators=len(self.gens) - gen_first)
        assert len(row) == ROW_SIZE["effects"], len(row)
        index = len(self.effects)
        self.effects.append(row)
        rep["index"] = index
        rep["location_names"] = locations
        self.effect_index[tag.index] = index
        self.effect_report[tag.index] = rep
        return index, rep


# ---------------------------------------------------------------------------------------------------------------------------------------

PL_ROW_BYTES = 48   # a .pl row (convert_placements.py, src/level.c PL_ROW_BYTES): 32-byte base row + 16-byte halo block


def pl_rows(path):
    data = path.read_bytes()
    if data[:4] != b"DCPL":
        raise BuildError(f"{path}: not a DCPL file")
    count = struct.unpack_from("<I", data, 4)[0]
    return [struct.unpack_from("<I6fBBH", data, 8 + PL_ROW_BYTES * i) for i in range(count)]   # the 32-byte base row of each 48-byte row (halo block: bytes 32-47)


def attachment_rows(obj_node):
    """Every attachments block row of an object tag: (index, class or None, tag path, dep, marker, primary, secondary, change colour)."""
    out = []
    for i, a in enumerate(obj_node["attachments"]):
        t = a["type"]
        out.append(dict(index=i, cls=t.cls if t else None, tag=t.path if t else None, dep=t, marker=a["marker"] or "",
                        primary=a["primary scale"], secondary=a["secondary scale"], change_color=a["change color"]))
    return out


# An arena that imports a vehicle (tools/assets/mp_banshee.py) gets its own effect file per BSP,
# bsp/<bsp>_<arena>.att: the host's tables plus the imported gun's emitter projectiles, read from
# the vehicle's campaign map with every tag renumbered to the host's tagindex rows.
MISSING_TAG = 0x7F000000   # a donor tag the host has no row for: refused if a table names it
TAG_FIELDS = (("sprites", 0), ("gens", 0), ("effects", 0), ("parts", 4), ("insts", 12))


def arena_att_name(short, arena):
    return f"{short}_{arena}.att"


def is_arena_att(stem):
    """A bsp/<bsp>_<arena>.att the vehicle import step wrote: a host rebuild keeps it."""
    import mp_maps
    return any(stem.endswith("_" + a) for a in mp_maps.MP_VEHICLE_ARENAS)


def renumber_to_host(donor_map, root):
    """Give every tag of the donor's map the number of the host's tagindex row of the same class
    and name, so the packed rows name the host's tags."""
    import custom_models as cust
    rows = cust.read_tagindex((root / "tagindex.bin").read_bytes())
    where = {}
    for i, (cls, tag_name, _flags) in enumerate(rows):
        where.setdefault((cls, tag_name), i)
    for t in donor_map.tags:
        key = (t.cls.encode("latin-1")[::-1], t.path)
        t.index = where.get(key, MISSING_TAG + t.index)


def check_host_tags(tables, short):
    """Refuse a table row that names a donor tag the host has no row for."""
    for section, at in TAG_FIELDS:
        for row in tables[section]:
            tag, = struct.unpack_from("<I", row, at)
            if MISSING_TAG <= tag < MISSING_TAG + 0x00FFFFFF:
                raise BuildError(f"{short}: a {section} row names donor tag {tag - MISSING_TAG}, "
                                 "which the host's tagindex lacks (run the vehicle-imports step)")


def build(name, root=None, strict=False, donor_projectiles=(), arena=None):
    """bsp/<bsp>.att and attachments.json of map `name`. With `arena`: the imported projectiles
    `donor_projectiles` ((campaign map, projectile tag), mp_banshee.py) join the host's rows, and
    the files are bsp/<bsp>_<arena>.att and attachments_<arena>.json."""
    import halotags as ht
    root = Path(root or ROOT / "assets_build" / name)
    m = ht.load_map(name)
    scn = m.find("scnr")[0].node
    records = json.loads((root / "placements.json").read_text(encoding="utf-8"))
    sheets = Sheets(json.loads((root / "bitmaps.json").read_text(encoding="utf-8")))
    packer = Packer(sheets)
    palettes = {}
    for kind, (kind_id, table, palette) in cp.PLACEMENT_KINDS.items():
        palettes[kind] = [e["name"].tag for e in scn[palette]]
    vehicle_types = []
    vj = root / "vehicles.json"
    if vj.is_file():
        vehicle_types = [t["path"] for t in json.loads(vj.read_text())["model"]["types"]]

    report = dict(map=name, objects={}, placements=[], effects={}, bsps={}, notes=[])
    obj_cache, func_cache = {}, {}
    missing = []   # marker names a model lacks (report; --strict makes them a build error)

    def object_info(tag):
        """per object tag: attachments, model, functions (cached)."""
        if tag.index in obj_cache:
            return obj_cache[tag.index]
        n = tag.node
        model = n["model"].tag if n["model"] else None
        atts = attachment_rows(n)
        count, blob = of.pack_object_functions(n)
        fn_rows = [of.function_dict(f) for f in list(n["functions"])[:of.MAX_FUNCTIONS]]
        info = dict(tag=tag, model=model, atts=atts, func_count=count, func_blob=blob,
                    incoming=[n.get(k) for k in ("a in", "b in", "c in", "d in")])
        for a in atts:
            a["points"] = None
            if a["cls"] in ("pctl", "effe", "ligh", "lsnd", "cont") and model is not None:
                pts = markers(model, a["marker"])
                a["points"] = None if pts is None else [list(map(float, p[:3, 3])) for p in pts]
        obj_cache[tag.index] = info
        report["objects"][tag.path] = dict(model=model.path if model else None, model_tag=model.index if model else None,
                                           incoming=info["incoming"], functions=fn_rows,
                                           attachments=[{k: v for k, v in a.items() if k != "dep"} for a in atts])
        return info

    # every placement of every kind: the report rows
    by_kind_block = {}
    for r in records:
        tags = palettes.get(r["kind"], [])
        tag = tags[r["palette_index"]] if 0 <= r["palette_index"] < len(tags) else None
        if tag is None:
            continue
        info = object_info(tag)
        if not any(a["cls"] for a in info["atts"]):
            continue
        by_kind_block[r["id"]] = (r, info)
        report["placements"].append(dict(id=r["id"], name=r["name"], object=tag.path, bsps=r["bsps"], not_automatic=r["not_automatic"],
                                         pos=r["pos"], attachments=[a["index"] for a in info["atts"] if a["cls"]]))

    def emitter_rows(info, owner_desc):
        """(effect index, attachment, location point matrices per location) of the owner's pctl / effe attachments; build errors for
        missing markers."""
        out = []
        model = info["model"]
        for a in info["atts"]:
            if a["cls"] not in ("pctl", "effe"):
                continue
            if model is None:
                raise BuildError(f"{owner_desc}: {a['tag']} attached to an object without a model")
            fx_index, rep = packer.effect(a["dep"])
            report["effects"][a["tag"]] = rep
            if not rep["generators"]:   # nothing the runtime draws (an effect of parts only: damage, sounds, decals)
                report["notes"].append(f"{owner_desc}: {a['tag']} makes no particle the runtime draws; no emitter")
                continue
            names = [a["marker"]] if a["cls"] == "pctl" else rep["location_names"]
            locs = []
            for loc in names:
                pts = markers(model, loc)
                if pts is None:   # objects.c object_get_marker_by_name / effects.c effect_build_locations: no marker, nothing emitted there
                    missing.append(dict(owner=owner_desc, tag=a["tag"], marker=loc, model=model.path))
                    if strict:
                        raise BuildError(f"{owner_desc}: {a['cls']} {a['tag']} marker {loc!r}, which {model.path} lacks (OpenCE emits nothing)")
                    pts = []
                locs.append(pts)
            if not any(locs):
                continue   # every marker missing: OpenCE emits nothing at all
            out.append((fx_index, a, locs))
        return out

    # static instances, per BSP .pl
    bsp_insts = {}
    for entry in scn["structure bsps"]:
        short = entry["structure bsp"].path.split("\\")[-1]
        pl_path = root / "bsp" / f"{short}.pl"
        if not pl_path.is_file():
            continue
        rows = pl_rows(pl_path)
        listed = [r for r in records if short in r["bsps"]]
        if len(listed) != len(rows):
            raise BuildError(f"{pl_path}: {len(rows)} rows, placements.json lists {len(listed)} for {short} (rerun the placements step)")
        insts = []
        for row_index, (r, row) in enumerate(zip(listed, rows)):
            if r["model_tag"] != row[0]:
                raise BuildError(f"{pl_path} row {row_index}: model {row[0]}, placements.json {r['id']} has {r['model_tag']}")
            if r["id"] not in by_kind_block:
                continue
            _, info = by_kind_block[r["id"]]
            for fx_index, a, locs in emitter_rows(info, f"{r['id']} ({info['tag'].path})"):
                insts.append(dict(owner_kind=0, pos=row[1:4], model=row[0], pl_row=row_index, effect=fx_index, att=a, locs=locs, info=info,
                                  id=r["id"], incoming=edl.incoming(info["tag"].node, r["kind"], r["id"])))
        bsp_insts[short] = insts

    # scripted effects (2026-10-21): every effe a scenario script fires (hs effect_new at a cutscene flag; x30's pyro, the lifepod launch), and the
    # particle systems their parts make. One instance each, no owner, an identity point per location: the runtime places the emitter at the flag.
    scripted = []
    scripts_json = root / "campaign" / "scripts.json"
    effect_tags = []
    if scripts_json.is_file():
        sj = json.loads(scripts_json.read_text(encoding="utf-8"))
        nodes = {nd["datum"]: nd for nd in sj["nodes"]}
        for ex in sj["expressions"]:
            for c in ex["calls"]:
                if c["name"] == "effect_new" and c["arguments"]:
                    a0 = nodes.get(c["arguments"][0])
                    if a0 is not None:
                        ti = a0["data"] & 0xFFFF
                        if ti < len(m.tags) and m.tags[ti].cls == "effe" and ti not in effect_tags:
                            effect_tags.append(ti)
    # The detonation effects of the projectiles those effects fire (projectiles.c projectile_collision: the struck material's material response
    # `detonation effect`; x30's covenant blast bolt explodes on the Autumn's metal). The runtime starts them where the bolt hits (level.c cinematic_projectiles).
    for ti in list(effect_tags):
        for event in m.tags[ti].node["events"]:
            for part in event["parts"]:
                if not part["type"] or part["type"].cls != "proj":
                    continue
                for response in part["type"].tag.node["projectile material response"]:
                    dep = response["detonation effect"]
                    if dep and dep.cls == "effe" and dep.tag.index not in effect_tags:
                        effect_tags.append(dep.tag.index)
    # The detonation effect of a projectile listed in projectile_effects.py (the Wraith mortar).
    # The runtime starts it where the shell bursts (level.c projectile_effect_start).
    # OpenCE: items/projectiles.c:1358 (the effect index), :1438-1439 (its start).
    for proj in m.find("proj"):
        if proj.path not in projectile_effects.DETONATION_EFFECT_PROJECTILES:
            continue
        dep = proj.node["effect"]
        if dep and dep.cls == "effe" and dep.tag.index not in effect_tags:
            effect_tags.append(dep.tag.index)
    identity = np.eye(4)
    for ti in sorted(effect_tags):
        t = m.tags[ti]
        fx_index, rep = packer.effect(ht.Dep("effe", t.path, t.id, t))
        report["effects"][t.path] = rep
        scripted.append(dict(owner_kind=OWNER_SCRIPTED_EFFECT, pos=(0.0, 0.0, 0.0), model=0, pl_row=0xFFFF, effect=fx_index,
                             att=dict(index=0, primary="none", secondary="none", tag=t.path, marker=""),
                             locs=[[identity] for _ in range(max(1, len(rep["location_names"])))], info=None, id=f"script_effect:{t.path}",
                             incoming=([0, 0, 0, 0], [0.0, 0.0, 0.0, 0.0])))

    # vehicle templates: every vehicles.bin type with pctl / effe attachments (one emitter per created vehicle at runtime)
    templates = []
    for vt, path in enumerate(vehicle_types):
        tag = next((t for t in palettes["vehicle"] if t is not None and t.path == path), None)
        if tag is None:
            continue
        info = object_info(tag)
        for fx_index, a, locs in emitter_rows(info, f"vehicle type {vt} ({path})"):
            templates.append(dict(owner_kind=1, vehicle_type=vt, pos=(0.0, 0.0, 0.0), model=info["model"].index, pl_row=0xFFFF,
                                  effect=fx_index, att=a, locs=locs, info=info, id=f"vehicle_type:{vt}",
                                  incoming=edl.incoming(info["tag"].node, "vehicle", f"vehicle_type:{vt}")))

    # cutscene object templates: every palette object tag with pctl / effe attachments (owner_kind 4, keyed by its model tag)
    cinematic = []
    seen_tags = set()
    for kind, tags in palettes.items():
        for tag in tags:
            if tag is None or tag.index in seen_tags:
                continue
            seen_tags.add(tag.index)
            info = object_info(tag)
            if info["model"] is None:
                continue
            try:
                rows = emitter_rows(info, f"cutscene object ({tag.path})")
            except BuildError as e:
                report["notes"].append(f"cutscene template {tag.path}: {e}")
                continue
            for fx_index, a, locs in rows:
                cinematic.append(dict(owner_kind=OWNER_CINEMATIC, pos=(0.0, 0.0, 0.0), model=info["model"].index, pl_row=0xFFFF, effect=fx_index,
                                      att=a, locs=locs, info=info, id=f"cinematic:{tag.path}",
                                      incoming=edl.incoming(tag.node, kind, f"cinematic:{tag.path}")))
    # #96: OpenCE runs an object's OWN tag's attachments (objects.c:3416-3514); the templates are found by model at runtime, so where several tags with emitters share a
    # model (c10: the teleportation and teleportation short machines on model 1551) each template carries its tag's place (1..15, by tag index) and the
    # scene's CREATE the actor's (build_cinematics.py reads report["cinematic_templates"]); 0 where the model has one tag
    by_model = {}
    for it in cinematic:
        tags_of = by_model.setdefault(it["model"], [])
        if it["info"]["tag"].index not in tags_of:
            tags_of.append(it["info"]["tag"].index)
    report["cinematic_templates"] = {}
    for it in cinematic:
        tags_of = sorted(by_model[it["model"]])
        if len(tags_of) > 15:
            raise BuildError(f"{name}: {len(tags_of)} object tags with emitters share model tag {it['model']}, the scene's CREATE carries 15")
        it["template_ord"] = tags_of.index(it["info"]["tag"].index) + 1 if len(tags_of) > 1 and name != "a10" else 0   # a10's movies stay as baked
        report["cinematic_templates"][it["info"]["tag"].path] = dict(model_tag=it["model"], ord=it["template_ord"])

    # projectiles (owner_kind 5): the pctl / effe attachments of each proj tag in PROJECTILE_EMITTERS (a template per attachment). Packed before the part
    # systems below, because an effect's parts can make particle systems of their own.
    proj_report = []
    projectiles = []

    def projectile_rows(tag, info):
        out = []
        for a in info["atts"]:
            if a["cls"] not in ("pctl", "effe"):
                continue
            fx_index, rep = packer.effect(a["dep"])
            report["effects"][a["tag"]] = rep
            if not rep["generators"]:   # nothing the runtime draws (sounds and lights only)
                continue
            names = [a["marker"]] if a["cls"] == "pctl" else rep["location_names"]
            locs = []
            for loc in names:
                if not loc:   # the projectile's own origin: node 0 of its model, or the identity when it has no model (the frame is the flight's)
                    locs.append(markers(info["model"], "") if info["model"] is not None else [np.eye(4)])
                    continue
                pts = markers(info["model"], loc) if info["model"] is not None else None
                if pts is None:   # objects.c object_get_marker_by_name: a marker the model lacks emits nothing there
                    missing.append(dict(owner=f"projectile ({tag.path})", tag=a["tag"], marker=loc, model=info["model"].path if info["model"] else None))
                    pts = []
                locs.append(pts)
            if any(locs):
                out.append((fx_index, a, locs))
        return out

    def table_counts():
        return dict(gens=len(packer.gens), effects=len(packer.effects), events=len(packer.events), parts=len(packer.parts),
                    keys=len(packer.keys), tstates=len(packer.tstates), sprites=len(sheets.sprites), seqs=len(sheets.seqs))

    def light_rows(tag, info):
        """The light volume (mgs2 widget) of a projectile tag: (FX_LIGHT_ROWS packed point rows, report) or (None, None) when it has none. Frame 0 only;
        the brightness scale function is not followed (the tags here have none)."""
        for w in list(info["tag"].node["widgets"]):
            ref = w["reference"]
            if not ref or ref.cls != "mgs2" or not ref.tag:
                continue
            lv = ref.tag.node
            frames = list(lv["frames"])
            notes = []
            if not frames:
                return None, dict(light=ref.path, count=int(lv["count"]), notes=["no frame: nothing drawn"])
            f = frames[0]
            if len(frames) > 1:
                notes.append(f"{len(frames)} frames: frame 0 only (the frame animation function is not followed)")
            if lv["brightness scale source"] != "none":
                notes.append(f"brightness scale {lv['brightness scale source']} not followed")
            if int(lv["flags"]):
                notes.append(f"flags {int(lv['flags'])}: colours interpolated in rgb")
            if lv["map"] and lv["map"].tag:
                notes.append("light volume bitmap not drawn: the glow sheet stands in for it")
            ch, cy = f["tint color hither"], f["tint color yon"]
            row0 = [float(lv["count"]), float(f["offset from marker"]), float(f["length"]), float(f["radius hither"]), float(f["radius yon"]),
                    float(f["radius exponent"]), float(f["offset exponent"]), float(f["tint color exponent"]), float(f["brightness exponent"]),
                    float(lv["near fade distance"]), float(lv["far fade distance"]), float(lv["perpendicular brightness scale"])]
            row1 = [float(lv["parallel brightness scale"]), *map(float, ch[:4]), *map(float, cy[:4]), 0.0, 0.0, 0.0]
            return [struct.pack("<12f", *row0), struct.pack("<12f", *row1)], dict(light=ref.path, count=int(lv["count"]), notes=notes)
        return None, None

    def add_projectile(tag, on):
        info = object_info(tag)
        emitting = [a for a in info["atts"] if a["cls"] in ("pctl", "effe")]
        if not emitting:
            return
        entry = dict(tag=tag.path, index=tag.index, enabled=on, attachments=[dict(cls=a["cls"], tag=a["tag"], marker=a["marker"]) for a in emitting])
        proj_report.append(entry)
        if not on:
            return
        before = table_counts()
        rows = projectile_rows(tag, info)
        after = table_counts()
        delta = {k: after[k] - before[k] for k in after}
        entry["table_rows"] = delta
        entry["bytes_tables"] = sum(delta[k] * ROW_SIZE[k] for k in delta)   # the rows this tag adds to the BSP's tables (a shared effect adds none the second time)
        lights, lrep = light_rows(tag, info)
        entry["light"] = lrep
        entry["template_rows"] = len(rows)
        for n, (fx_index, a, locs) in enumerate(rows):
            projectiles.append(dict(owner_kind=OWNER_PROJECTILE, pos=(0.0, 0.0, 0.0), model=tag.index, pl_row=0xFFFF, effect=fx_index, att=a, locs=locs,
                                    info=info, id=f"projectile:{tag.path}", incoming=([0, 0, 0, 0], [0.0, 0.0, 0.0, 0.0]),
                                    light=lights if n == 0 else None))

    # projectile rows only for the multiplayer program (its maps and arena files);
    # a campaign BSP file carries none
    import mp_maps
    multiplayer = bool(arena) or name in mp_maps.MP_MAPS
    host_projectiles = m.find("proj") if multiplayer else []
    for tag in host_projectiles:
        add_projectile(tag, tag.path in PROJECTILE_EMITTERS)
    donor_maps = {}
    for donor_name, proj_path in donor_projectiles:
        if donor_name not in donor_maps:
            donor_maps[donor_name] = ht.load_map(donor_name)
            renumber_to_host(donor_maps[donor_name], root)
        tag = donor_maps[donor_name].tag("proj", proj_path)
        if tag.index >= MISSING_TAG:
            raise BuildError(f"{name}: {proj_path} has no host tag row "
                             "(run the vehicle-imports step)")
        add_projectile(tag, True)
    report["projectiles"] = proj_report

    # the particle systems effect parts make (every effect is packed by now: statics, templates, scripted, cutscene templates)
    part_systems = [dict(owner_kind=OWNER_SCRIPTED_PCTL, pos=(0.0, 0.0, 0.0), model=0, pl_row=0xFFFF, effect=fx_index,
                         att=dict(index=0, primary="none", secondary="none", tag=f"effect {fx_index}", marker=""),
                         locs=[[np.eye(4)]], info=None, id=f"part_system:{fx_index}",
                         incoming=([0, 0, 0, 0], [0.0, 0.0, 0.0, 0.0])) for fx_index in packer.part_systems]

    written = {}
    for short, insts in bsp_insts.items():
        allrows = insts + templates + scripted + cinematic + part_systems + projectiles
        locs, points, funcs, inst_rows, func_at = [], [], [], [], {}
        for it in allrows:
            info = it["info"] or dict(tag=None, func_blob=b"", func_count=0)
            key = info["tag"].index if info["tag"] is not None else -1
            if key not in func_at:
                func_at[key] = len(funcs)
                blob = info["func_blob"]
                funcs.extend(blob[i:i + 64] for i in range(0, len(blob), 64))
            if it.get("light"):   # a projectile's light volume: its rows come first in the points table, the template names row 0 (pl_row)
                it["pl_row"] = len(points)
                points.extend(it["light"])
            loc_first = len(locs)
            for pts in it["locs"]:
                locs.append(struct.pack("<HH", len(points), len(pts)))
                points.extend(point_row(p) for p in pts)
            a = it["att"]
            fa = FUNCTION_OUT.get(a["primary"], -1)
            fb = FUNCTION_OUT.get(a["secondary"], -1)
            modes, consts = it["incoming"]
            inst_rows.append(struct.pack("<3fI4H4B2bH4B4f", *it["pos"], it["model"], it["pl_row"], it["effect"], loc_first, func_at[key],
                                         it["owner_kind"], it.get("vehicle_type", 0), info["func_count"], it.get("template_ord", 0), fa, fb, a["index"], *modes, *consts))
        tables = dict(sprites=sheets.sprites, seqs=sheets.seqs, keys=packer.keys, tstates=packer.tstates, gens=packer.gens,
                      events=packer.events, effects=packer.effects, insts=inst_rows, locs=locs, points=points, funcs=funcs, parts=packer.parts)
        if len(packer.gens) > 255:
            raise BuildError(f"{name}: {len(packer.gens)} particle generators, the runtime addresses 255")
        if donor_projectiles:
            check_host_tags(tables, short)
        written[short] = pack_dcat(tables)
        report["bsps"][short] = dict(instances=len(insts), vehicle_templates=len(templates), bytes=len(written[short]),
                                     rows=[dict(id=it["id"], attachment=it["att"]["index"], tag=it["att"]["tag"], marker=it["att"]["marker"],
                                                function=it["att"]["primary"], points=sum(len(p) for p in it["locs"])) for it in allrows])
    if arena:
        for short, blob in written.items():
            (root / "bsp" / arena_att_name(short, arena)).write_bytes(blob)
        side = json.dumps(report, indent=1, default=str) + "\n"
        (root / f"attachments_{arena}.json").write_text(side, encoding="utf-8")
        return report
    for short, blob in written.items():
        (root / "bsp" / f"{short}.att").write_bytes(blob)
    for stale in (root / "bsp").glob("*.att"):
        if stale.stem not in written and not is_arena_att(stale.stem):
            stale.unlink()
    report["missing_markers"] = missing
    for mm in {(x["tag"], x["marker"], x["model"]) for x in missing}:
        print(f"  warning: {mm[0]} marker {mm[1]!r} absent from {mm[2]}: OpenCE emits nothing there (attachments.json missing_markers)")
    report["totals"] = dict(sprites=len(sheets.sprites), sequences=len(sheets.seqs), keys=len(packer.keys), type_states=len(packer.tstates),
                            generators=len(packer.gens), events=len(packer.events), effects=len(packer.effects))
    (root / "attachments.json").write_text(json.dumps(report, indent=1, default=str) + "\n", encoding="utf-8")
    for short in written:
        b = report["bsps"][short]
        print(f"{short:12} {b['instances']:4} emitters + {b['vehicle_templates']} vehicle templates, {b['bytes']} B")
    print(f"{name}: {len(packer.effects)} emitter effects, {len(packer.gens)} generators, {len(sheets.sprites)} sprites -> bsp/*.att, attachments.json")
    return report


def pack_dcat(tables):
    """'DCAT' header (magic, version, 11 x {offset, count}) then the tables in SECTIONS order, each 4 byte aligned."""
    head = 8 + 8 * len(SECTIONS)
    body = bytearray()
    entries = []
    for s in SECTIONS:
        rows = tables[s]
        for r in rows:
            if len(r) != ROW_SIZE[s]:
                raise BuildError(f"DCAT {s}: row of {len(r)} bytes, expected {ROW_SIZE[s]}")
        while (head + len(body)) % 4:
            body.append(0)
        entries.append((head + len(body), len(rows)))
        body += b"".join(rows)
    return MAGIC + struct.pack("<I", VERSION) + b"".join(struct.pack("<II", o, c) for o, c in entries) + bytes(body)


def unpack_dcat(data):
    """-> {section: [row bytes]} (tests, reports)."""
    if data[:4] != MAGIC or struct.unpack_from("<I", data, 4)[0] != VERSION:
        raise ValueError(f"not a DCAT v{VERSION} file")
    out = {}
    for i, s in enumerate(SECTIONS):
        o, c = struct.unpack_from("<II", data, 8 + 8 * i)
        out[s] = [data[o + ROW_SIZE[s] * k:o + ROW_SIZE[s] * (k + 1)] for k in range(c)]
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--map", default="a10")
    ap.add_argument("--assets", type=Path, help="asset root (default assets_build/<map>)")
    ap.add_argument("--strict", action="store_true", help="a marker the owner's model lacks is a build error (a10 and a30 have none)")
    args = ap.parse_args(argv)
    try:
        build(args.map, args.assets, strict=args.strict or args.map in STRICT_MAPS)
    except BuildError as e:
        raise SystemExit(f"export_attachments: {e}")


if __name__ == "__main__":
    main()
