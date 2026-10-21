#!/usr/bin/env python3
"""Object attachments of the placed objects of one map (CE fidelity plan Phase B1, docs/CAMPAIGN_PRESENTATION.md "Attachment emitters").

  python tools/assets/export_attachments.py --map a10

OpenCE (D:/Workspace-Claude/game-decomps/xbox/OpenCE/source):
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
                     effects of the map, then this BSP's instances (static placements of its .pl, plus one template per vehicles.bin type)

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

ROOT = Path(__file__).resolve().parents[2]
MAGIC, VERSION = b"DCAT", 1
SECTIONS = ("sprites", "seqs", "keys", "tstates", "gens", "events", "effects", "insts", "locs", "points", "funcs")
ROW_SIZE = dict(sprites=24, seqs=4, keys=84, tstates=56, gens=192, events=24, effects=20, insts=52, locs=4, points=48, funcs=64)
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
        self.keys, self.tstates, self.gens, self.events, self.effects = [], [], [], [], []
        self.effect_index, self.effect_report = {}, {}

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
                if parts:
                    notes.append(f"{tag.path} event {ei}: {len(parts)} effect parts ({', '.join(sorted({p['type'] or '?' for p in parts}))}) "
                                 "are not made by the B1 runtime")
                self.events.append(struct.pack("<5f2H", float(ev["skip fraction"]), *map(float, ev["delay bounds"]),
                                               *map(float, ev["duration bounds"]), g0, len(self.gens) - g0))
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

def pl_rows(path):
    data = path.read_bytes()
    if data[:4] != b"DCPL":
        raise BuildError(f"{path}: not a DCPL file")
    count = struct.unpack_from("<I", data, 4)[0]
    return [struct.unpack_from("<I6fBBH", data, 8 + 32 * i) for i in range(count)]


def attachment_rows(obj_node):
    """Every attachments block row of an object tag: (index, class or None, tag path, dep, marker, primary, secondary, change colour)."""
    out = []
    for i, a in enumerate(obj_node["attachments"]):
        t = a["type"]
        out.append(dict(index=i, cls=t.cls if t else None, tag=t.path if t else None, dep=t, marker=a["marker"] or "",
                        primary=a["primary scale"], secondary=a["secondary scale"], change_color=a["change color"]))
    return out


def build(name, root=None, strict=False):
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

    written = {}
    for short, insts in bsp_insts.items():
        allrows = insts + templates
        locs, points, funcs, inst_rows, func_at = [], [], [], [], {}
        for it in allrows:
            info = it["info"]
            key = info["tag"].index
            if key not in func_at:
                func_at[key] = len(funcs)
                blob = info["func_blob"]
                funcs.extend(blob[i:i + 64] for i in range(0, len(blob), 64))
            loc_first = len(locs)
            for pts in it["locs"]:
                locs.append(struct.pack("<HH", len(points), len(pts)))
                points.extend(point_row(p) for p in pts)
            a = it["att"]
            fa = FUNCTION_OUT.get(a["primary"], -1)
            fb = FUNCTION_OUT.get(a["secondary"], -1)
            modes, consts = it["incoming"]
            inst_rows.append(struct.pack("<3fI4H4B2bH4B4f", *it["pos"], it["model"], it["pl_row"], it["effect"], loc_first, func_at[key],
                                         it["owner_kind"], it.get("vehicle_type", 0), info["func_count"], 0, fa, fb, a["index"], *modes, *consts))
        tables = dict(sprites=sheets.sprites, seqs=sheets.seqs, keys=packer.keys, tstates=packer.tstates, gens=packer.gens,
                      events=packer.events, effects=packer.effects, insts=inst_rows, locs=locs, points=points, funcs=funcs)
        if len(packer.gens) > 255:
            raise BuildError(f"{name}: {len(packer.gens)} particle generators, the runtime addresses 255")
        written[short] = pack_dcat(tables)
        report["bsps"][short] = dict(instances=len(insts), vehicle_templates=len(templates), bytes=len(written[short]),
                                     rows=[dict(id=it["id"], attachment=it["att"]["index"], tag=it["att"]["tag"], marker=it["att"]["marker"],
                                                function=it["att"]["primary"], points=sum(len(p) for p in it["locs"])) for it in allrows])
    for short, blob in written.items():
        (root / "bsp" / f"{short}.att").write_bytes(blob)
    for stale in (root / "bsp").glob("*.att"):
        if stale.stem not in written:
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
        raise ValueError("not a DCAT v1 file")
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
