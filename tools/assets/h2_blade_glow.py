#!/usr/bin/env python3
r"""The Halo 2 energy sword's glow: the streaks along both edges of the blade and the charge
sparks near its base, baked into one record the game draws from (src/blade_glow.h).

Every number is read from the map: the effect the sword plays while it is on (blade_on), its
two particle systems (glow_blade at the markers glow_1 and glow_2, blade_charge at flare), their
emitters and particle tags, the markers of the sword's render model and the two sprite sheets.

Halo 2's tag functions are evaluated here, once, into small tables by particle age and
particle random, so the game only looks values up. The evaluator follows the decompiled
function_13b390 / function_13bb90 / function_13bc00 (src/unknown_13b390.cpp) and OpenCE's
periodic and transition tables (math/periodic_functions.c). Halo 2 fills its noise table with
random values at start up; a fixed random table stands in for it here.

The record ('BGLW', little endian, 32 B aligned blocks):
  header   64 B: magic, version, sheet side, point counts, the two systems' emission values
  points   48 B each: position, direction and two cone sides (model space, the bind pose)
  systems  per system: four tables of AGE_STEPS x RAND_STEPS f32 (half width in world units,
           alpha, sprite frame, angle in turns) and one of u32 colour (0x00RRGGBB)
  sprites  per system: four rectangles (u0, v0, u1, v1) on its sheet
  sheets   per system: SHEET_SIDE x SHEET_SIDE 4 bit, twiddled: the sheet's grey through the
           game's white coverage palette (16 levels)"""
import math
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import h2_hud  # noqa: E402

BLADE_ON = r"effects\objects\weapons\melee\energy_blade\blade_on"
GLOW_MAGIC = b"BGLW"
GLOW_VERSION = 1
GLOW_HEAD = 64
SHEET_SIDE = 64                 # each sheet resampled to 64 x 64, 4 bit: 2,048 B of VRAM
SHEET_LEVELS = 16               # the white coverage palette's entries (src/hud.c HUD_PAL_BANK)
AGE_STEPS = 16
RAND_STEPS = 4
SPRITES = 4                     # sprites a sheet's sequence holds (both sheets)
POINT_BYTES = 48
SYSTEM_GLOW = 0                 # the edge streaks: one emitter at every glow_1 and glow_2 marker
SYSTEM_CHARGE = 1               # the charge sparks: one emitter at the flare marker
TICKS_PER_SECOND = 30.0         # an emission rate counts particles per 1/30 s tick

# Tag layouts (the effect and particle tags, docs in the decode notes; offsets CONFIRMED)
EFFE_LOCATIONS = 0x0C
EFFE_EVENTS = 0x14
EVENT_BYTES = 0x38
EVENT_SKIP = 0x04
EVENT_DURATION = 0x10
EVENT_SYSTEMS = 0x30
SYSTEM_BYTES = 0x38
SYSTEM_TAG = 0x04
SYSTEM_LOCATION = 0x08
SYSTEM_EMITTERS = 0x30
EMITTER_BYTES = 0xB8
EMITTER_RATE = 0x08
EMITTER_LIFE = 0x18
EMITTER_SPEED = 0x28
EMITTER_ROTATION = 0x38
EMITTER_SIZE = 0x48
EMITTER_TINT = 0x58
EMITTER_ALPHA = 0x68
EMITTER_CONE = 0x8C
EMITTER_OFFSET = 0x9C
PRT3_FLAGS = 0x00
PRT3_PARAMS = 0x14
PRT3_PARAM_BYTES = 0x28
PRT3_PARAM_BITMAP = 0x0C
PRT3_COLOUR = 0x1C
PRT3_ALPHA = 0x2C
PRT3_SIZE = 0x3C
PRT3_ANGLE = 0x4C
PRT3_FRAME = 0x5C
PRT3_MIRROR_U = 1 << 1
PRT3_MIRROR_V = 1 << 2
MODE_MARKER_GROUPS = 0x58
MARKER_GROUP_BYTES = 12
MARKER_BYTES = 36
BITM_SEQUENCES = 0x3C
SEQUENCE_BYTES = 0x3C
SEQUENCE_SPRITES = 0x34
SPRITE_BYTES = 0x20

# Property inputs (decompiled unknown_248df0.cpp 44-112, CONFIRMED)
IN_P_AGE = 0
IN_P_RAND1 = 2
IN_P_RAND2 = 3
IN_E_AGE = 4
IN_E_RAND1 = 5
IN_E_RAND2 = 6
IN_LOD = 7
IN_SCALE_A = 9
IN_SCALE_B = 10
IN_P_ROTATION = 11
MOD_ADD = 1
MOD_MULTIPLY = 2

# Tag functions (src/unknown_13b390.cpp)
FN_IDENTITY, FN_CONSTANT, FN_TRANSITION, FN_PERIODIC, FN_LINEAR, FN_LINEAR_KEY = 0, 1, 2, 3, 4, 5
FN_SPLINE, FN_EXPONENT, FN_SPLINE2 = 7, 9, 10
FN_HEAD = 20
OUT_SCALAR, OUT_CONSTANT, OUT_COLOUR2, OUT_COLOUR3, OUT_COLOUR4 = 0, 1, 2, 3, 4
TABLE_SIZE = 1024               # OpenCE PERIODIC_FUNCTION_TABLE_SIZE
TABLE_RATE = 25.6               # periodic_function_evaluate: table entries a unit of time
PERIODIC_SLIDES = (6, 7)        # slide, slide with a variable period: wrap, not clamp
NOISE_SEED = 612


class GlowError(ValueError):
    pass


def _periodic_values(kind: int, rng) -> np.ndarray:
    """OpenCE periodic_function_build_table, before the byte scaling"""
    index = np.arange(TABLE_SIZE, dtype=np.float64)
    x = index * 0.027343748
    steps = (rng.random(TABLE_SIZE) * 0.25 + 0.25
             + (np.cos(8.2 * math.pi * index / TABLE_SIZE) + 1.0) * rng.random(TABLE_SIZE)
             + (np.cos(10.2 * math.pi * index / TABLE_SIZE) + 1.0) * rng.random(TABLE_SIZE)
             + (np.cos(14.6 * math.pi * index / TABLE_SIZE) + 1.0) * rng.random(TABLE_SIZE))
    sums = np.concatenate([[0.0], np.cumsum(steps)[:-1]])
    random_x = sums / steps.sum() * 28.0
    if kind == 0:
        return np.ones(TABLE_SIZE)
    if kind == 1:
        return np.zeros(TABLE_SIZE)
    if kind in (2, 3):
        return np.cos((x if kind == 2 else random_x) * 2.0 * math.pi)
    if kind in (6, 7):
        return np.fmod(x if kind == 6 else random_x, 1.0)
    if kind in (4, 5):
        r = np.fmod(x if kind == 4 else random_x, 1.0)
        return np.where(r < 0.5, r * 2.0, 1.0 - (r - 0.5) * 2.0)
    if kind == 8:
        return rng.random(TABLE_SIZE)
    if kind in (9, 10):
        return ((np.cos(x * 0.89759791) * np.cos(x * 25.132742)
                 + np.cos(x * 43.9823) * np.sin(x * 1.5707964)) * 0.5
                + np.sin(x * 3.1415927) * np.cos(x * 6.2831855))
    if kind == 11:
        return np.fmod(random_x, 1.0) ** 2
    raise GlowError(f"periodic function {kind} unknown")


def _periodic_table(kind: int) -> np.ndarray:
    values = _periodic_values(kind, np.random.default_rng(NOISE_SEED + kind))
    span = 0.0 if kind in PERIODIC_SLIDES else values.max() - values.min()
    scaled = (values - values.min()) / span if span else values
    return np.clip((scaled * 255.0).astype(np.int64), 0, 255)


PERIODIC = {k: _periodic_table(k) for k in range(12)}


def periodic(kind: int, time: float) -> float:
    """OpenCE periodic_function_evaluate"""
    if kind == 0:
        return 1.0
    time *= TABLE_RATE
    fraction = math.fmod(time, 1.0)
    index = int(time - fraction) & (TABLE_SIZE - 1)
    table = PERIODIC[kind]
    first = table[index] / 255.0
    second = table[(index + 1) & (TABLE_SIZE - 1)] / 255.0
    if kind in PERIODIC_SLIDES:
        if first > 0.75 and second < 0.25:
            second += 1.0
        value = (1.0 - fraction) * first + second * fraction
        return value - 1.0 if value > 1.0 else value
    return min(max((1.0 - fraction) * first + second * fraction, 0.0), 1.0)


def transition(kind: int, value: float) -> float:
    """OpenCE transition_function_evaluate, from the curve itself (the table's steps aside)"""
    value = min(max(value, 0.0), 1.0)
    curves = {0: lambda v: v, 1: lambda v: v ** 0.5, 2: lambda v: v ** 0.25,
              3: lambda v: v ** 2.0, 4: lambda v: v ** 4.0,
              5: lambda v: (math.sin(v * math.pi - math.pi / 2.0) + 1.0) * 0.5}
    if kind not in curves:
        raise GlowError(f"transition function {kind} unknown")
    return curves[kind](value)


class Function:
    """one tag function (the property's data block)"""
    COUNTS = (0, 1, 2, 4, 6, 20, 32, 12, 4, 3, 12)   # parameters a range (g_44178c)

    def __init__(self, blob: bytes):
        if len(blob) < FN_HEAD:
            raise GlowError("a tag function shorter than its header")
        self.type, self.flags, ft0, ft1 = blob[0], blob[1], blob[2], blob[3]
        self.kinds = (ft0, ft1)
        self.lo, self.hi = struct.unpack_from("<2f", blob, 4)
        self.colours = struct.unpack_from("<4I", blob, 4)
        n = (len(blob) - FN_HEAD) // 4
        self.params = struct.unpack_from(f"<{n}f", blob, FN_HEAD)
        if self.type >= len(self.COUNTS):
            raise GlowError(f"tag function type {self.type} unknown")
        if self.type in (6, 8):
            raise GlowError(f"tag function type {self.type} is not read here")

    @property
    def ranged(self) -> bool:
        return bool(self.flags & 1)

    @property
    def output(self) -> int:
        return self.flags >> 4

    def _one(self, p, kind: int, x: float) -> float:
        t = self.type
        if t == FN_TRANSITION:
            return (p[1] - p[0]) * transition(kind, x) + p[0]
        if t == FN_PERIODIC:
            return (p[3] - p[2]) * periodic(kind, p[0] * x + p[1]) + p[2]
        if t == FN_LINEAR:
            return p[4] * x + p[5]
        if t == FN_LINEAR_KEY:
            keys = [min(max((x - p[9 + i]) * p[13 + i], 0.0), 1.0) for i in range(3)]
            return p[19] * keys[2] + p[18] * keys[1] + p[17] * keys[0] + p[16]
        if t == FN_SPLINE:
            c = p[8:12]
            return c[1] * x * x + c[2] * x + c[0] * x ** 3 + c[3]
        if t == FN_EXPONENT:
            e = p[2]
            if abs(e) < 0.0001 or (e < 0.0 and abs(x) < 0.0001):
                return 1.0
            return (p[1] - p[0]) * x ** e + p[0]
        raise GlowError(f"tag function type {t} is not read here")

    def raw(self, x: float, r: float) -> float:
        """function_13b390: 0..1"""
        if self.type == FN_IDENTITY:
            value = x
        elif self.type == FN_CONSTANT:
            value = r if self.ranged else 0.0
        else:
            n = self.COUNTS[self.type]
            value = self._one(self.params[:n], self.kinds[0], x)
            if self.ranged:
                high = self._one(self.params[n:2 * n], self.kinds[1], x)
                value = (1.0 - r) * value + high * r
        return min(max(value, 0.0), 1.0)

    def scalar(self, x: float, r: float) -> float:
        """function_13bb90: the value inside the bounds"""
        value = self.raw(x, r)
        return (self.hi - self.lo) * value + self.lo if not self.output else value

    def colour(self, x: float, r: float) -> np.ndarray:
        """function_13bc00 after function_13b390: r, g, b in 0..1"""
        c = self.colours
        if self.type == FN_CONSTANT and (not self.ranged or self.output <= OUT_CONSTANT):
            return _rgb(c[0])
        value = self.raw(x, r)
        if self.output == OUT_SCALAR:
            return np.array([value] * 3)
        if self.output == OUT_CONSTANT:
            return _rgb(c[0])
        if self.output == OUT_COLOUR2:
            return _lerp_rgb(c[0], c[3], value)
        if self.output == OUT_COLOUR3:
            value *= 2.0
            low = int(value) < 1
            if low:
                return _lerp_rgb(c[0], c[1], value)
            return _lerp_rgb(c[1], c[3], min(value - 1.0, 1.0))
        value *= 3.0
        k = min(int(value), 2)
        return _lerp_rgb(c[k], c[k + 1], min(value - k, 1.0))


def _rgb(word: int) -> np.ndarray:
    return np.array([(word >> 16) & 255, (word >> 8) & 255, word & 255], np.float64) / 255.0


def _lerp_rgb(a: int, b: int, t: float) -> np.ndarray:
    return _rgb(a) + (_rgb(b) - _rgb(a)) * t


class Property:
    """a 0x10 B animated value: its inputs, modifier and function"""

    def __init__(self, mp, at: int):
        self.input, self.range, self.mod, self.mod_input, size, addr = struct.unpack_from(
            "<hhHhiI", mp.m, at)
        self.fn = Function(bytes(mp.m[mp.off(addr):mp.off(addr) + size])) if size > 0 else None

    def _apply(self, value, inputs: dict):
        if self.mod == MOD_ADD:
            return value + inputs.get(self.mod_input, 0.0)
        if self.mod == MOD_MULTIPLY:
            return value * inputs.get(self.mod_input, 1.0)
        return value

    def scalar(self, inputs: dict) -> float:
        if not self.fn:
            return 0.0
        value = self.fn.scalar(inputs.get(self.input, 0.0), inputs.get(self.range, 0.0))
        return self._apply(value, inputs)

    def colour(self, inputs: dict) -> np.ndarray:
        if not self.fn:
            return np.ones(3)
        return self.fn.colour(inputs.get(self.input, 0.0), inputs.get(self.range, 0.0))


def _tag(mp, group: str, datum: int):
    name = mp.ref_name(datum)
    if not name:
        raise GlowError(f"a {group} reference names no tag")
    return name, mp.tag_offset(group, name)


def _sprites(mp, bitmap: str) -> list:
    """the first sequence's sprite rectangles (u0, v0, u1, v1)"""
    n, seq = mp.block(mp.tag_offset("bitm", bitmap), BITM_SEQUENCES)
    if not n:
        raise GlowError(f"{bitmap}: no sprite sequence")
    count, at = mp.block(seq, SEQUENCE_SPRITES)
    if count < SPRITES:
        raise GlowError(f"{bitmap}: {count} sprites, the glow reads {SPRITES}")
    out = []
    for k in range(SPRITES):
        left, right, top, bottom = struct.unpack_from("<4f", mp.m, at + SPRITE_BYTES * k + 8)
        out.append((left, top, right, bottom))
    return out


def _sheet(mp, bitmap: str) -> bytes:
    """the sheet's grey (the colour the shader reads) as 4 bit coverage, twiddled"""
    img = mp.bitmap(bitmap).convert("RGB").resize((SHEET_SIDE, SHEET_SIDE), Image.BOX)
    grey = np.asarray(img).astype(np.float64).mean(axis=2)
    levels = np.clip(np.rint(grey / 255.0 * (SHEET_LEVELS - 1)), 0, SHEET_LEVELS - 1)
    return h2_hud.twiddle4(levels.astype(np.int64))


def _quat_x(q) -> np.ndarray:
    """the marker's +x axis: the quaternion (i, j, k, w) applied to (1, 0, 0)"""
    i, j, k, w = q
    return np.array([1.0 - 2.0 * (j * j + k * k), 2.0 * (i * j + k * w), 2.0 * (i * k - j * w)])


def _sides(d: np.ndarray, cone_deg: float) -> tuple:
    """two vectors across d, each tan(cone) long: a random offset in them stays inside the cone"""
    helper = np.array([0.0, 0.0, 1.0]) if abs(d[2]) < 0.9 else np.array([0.0, 1.0, 0.0])
    a = np.cross(d, helper)
    a /= np.linalg.norm(a)
    b = np.cross(d, a)
    s = math.tan(math.radians(cone_deg))
    return a * s, b * s


def markers(mp, model: str, name: str) -> list:
    """every marker called name: (node, position, rotation); the sword's nodes are the bind
    pose's origin, so a marker's own place is its place in the model"""
    m = mp.m
    n, at = mp.block(mp.tag_offset("mode", model), MODE_MARKER_GROUPS)
    out = []
    for g in range(n):
        row = at + MARKER_GROUP_BYTES * g
        if mp.sid(struct.unpack_from("<I", m, row)[0]) != name:
            continue
        count, first = mp.block(row, 4)
        for k in range(count):
            b = first + MARKER_BYTES * k
            node = m[b + 2]
            pos = struct.unpack_from("<3f", m, b + 4)
            rot = struct.unpack_from("<4f", m, b + 16)
            out.append((node, np.array(pos), rot))
    return out


def _bind_is_origin(mp, model_tag: dict) -> None:
    for nd in model_tag["nodes"]:
        moved = np.abs(np.array(nd["translation"])).max() > 1e-4
        turned = abs(abs(nd["rotation"][3]) - 1.0) > 1e-4
        if moved or turned:
            raise GlowError(f"node {nd['name']} is not at the origin: markers need its bind pose")


class System:
    """one particle system of the effect: its emitter, particle tag and the markers it runs at"""

    def __init__(self, mp, effect_at: int, event: int, entry: int, model: str):
        m = mp.m
        n, events = mp.block(effect_at, EFFE_EVENTS)
        if event >= n:
            raise GlowError(f"blade_on has {n} events")
        ev = events + EVENT_BYTES * event
        self.skip = struct.unpack_from("<f", m, ev + EVENT_SKIP)[0]
        self.duration = struct.unpack_from("<f", m, ev + EVENT_DURATION)[0]
        ns, systems = mp.block(ev, EVENT_SYSTEMS)
        if entry >= ns:
            raise GlowError(f"blade_on event {event} has {ns} particle systems")
        sy = systems + SYSTEM_BYTES * entry
        self.tag, prt3 = _tag(mp, "prt3", struct.unpack_from("<I", m, sy + SYSTEM_TAG)[0])
        location = struct.unpack_from("<i", m, sy + SYSTEM_LOCATION)[0]
        nl, locs = mp.block(effect_at, EFFE_LOCATIONS)
        if not 0 <= location < nl:
            raise GlowError(f"{self.tag}: location {location} of {nl}")
        self.location = mp.sid(struct.unpack_from("<I", m, locs + 4 * location)[0])
        ne, em = mp.block(sy, SYSTEM_EMITTERS)
        if ne != 1:
            raise GlowError(f"{self.tag}: {ne} emitters, the glow reads one")
        self.emitter = {k: Property(mp, em + o) for k, o in (
            ("rate", EMITTER_RATE), ("life", EMITTER_LIFE), ("speed", EMITTER_SPEED),
            ("rotation", EMITTER_ROTATION), ("size", EMITTER_SIZE), ("tint", EMITTER_TINT),
            ("alpha", EMITTER_ALPHA), ("cone", EMITTER_CONE))}
        self.offset = np.array(struct.unpack_from("<3f", m, em + EMITTER_OFFSET))
        self.particle = {k: Property(mp, prt3 + o) for k, o in (
            ("colour", PRT3_COLOUR), ("alpha", PRT3_ALPHA), ("size", PRT3_SIZE),
            ("angle", PRT3_ANGLE), ("frame", PRT3_FRAME))}
        self.flags = struct.unpack_from("<I", m, prt3 + PRT3_FLAGS)[0]
        npar, params = mp.block(prt3, PRT3_PARAMS)
        if not npar:
            raise GlowError(f"{self.tag}: no shader parameter names its sheet")
        self.bitmap = mp.ref_name(struct.unpack_from("<I", m, params + PRT3_PARAM_BITMAP)[0])
        self.markers = markers(mp, model, self.location)
        if not self.markers:
            raise GlowError(f"{self.tag}: the sword has no marker {self.location}")

    def spawn_inputs(self, e1: float, e2: float) -> dict:
        """the inputs at a particle's birth, at full turned_on and level of detail"""
        return {IN_P_AGE: 0.0, IN_E_AGE: 0.0, IN_E_RAND1: e1, IN_E_RAND2: e2, IN_LOD: 1.0,
                IN_SCALE_A: 1.0, IN_SCALE_B: 1.0, IN_P_ROTATION: 0.0}

    def emission(self) -> dict:
        """rate a second, and the life and speed at birth for emitter randoms 0 and 1"""
        lo, hi = self.spawn_inputs(0.0, 0.0), self.spawn_inputs(1.0, 1.0)
        rate = self.emitter["rate"].scalar(lo) * TICKS_PER_SECOND
        return dict(rate=rate,
                    life=(self.emitter["life"].scalar(lo), self.emitter["life"].scalar(hi)),
                    speed=(self.emitter["speed"].scalar(lo), self.emitter["speed"].scalar(hi)),
                    cone=self.emitter["cone"].scalar(lo))

    def tables(self) -> tuple:
        """(half width, alpha, frame, angle) f32 and colour u32, AGE_STEPS x RAND_STEPS each"""
        shape = (AGE_STEPS, RAND_STEPS)
        width, alpha, frame, angle = (np.zeros(shape, np.float32) for _ in range(4))
        colour = np.zeros(shape, np.uint32)
        for a in range(AGE_STEPS):
            for r in range(RAND_STEPS):
                age = (a + 0.5) / AGE_STEPS
                rnd = (r + 0.5) / RAND_STEPS
                v = self.spawn_inputs(0.5, 0.5)
                v.update({IN_P_AGE: age, IN_P_RAND1: rnd, IN_P_RAND2: rnd})
                width[a, r] = self.emitter["size"].scalar(v) * self.particle["size"].scalar(v)
                alpha[a, r] = self.emitter["alpha"].scalar(v) * self.particle["alpha"].scalar(v)
                frame[a, r] = self.particle["frame"].scalar(v)
                angle[a, r] = (self.particle["angle"].scalar(v)
                               + self.emitter["rotation"].scalar(v) / 360.0)
                rgb = self.emitter["tint"].colour(v) * self.particle["colour"].colour(v)
                r8, g8, b8 = (int(round(c * 255.0)) for c in np.clip(rgb, 0.0, 1.0))
                colour[a, r] = (r8 << 16) | (g8 << 8) | b8
        return width, alpha, frame, angle, colour

    def points(self) -> list:
        """(position, direction, side a, side b) of every emitter, model space"""
        cone = self.emission()["cone"]
        out = []
        for _node, pos, rot in self.markers:
            d = _quat_x(rot)
            d /= np.linalg.norm(d)
            a, b = _sides(d, cone)
            out.append((pos + self.offset[0] * d, d, a, b))
        return out


def glow_systems(mp, model: str) -> list:
    """the glow (event 0, its systems at glow_1 and glow_2) and the charge (event 1)"""
    effect_at = mp.tag_offset("effe", BLADE_ON)
    glow = [System(mp, effect_at, 0, k, model) for k in (0, 1)]
    charge = System(mp, effect_at, 1, 0, model)
    if glow[0].tag != glow[1].tag or glow[0].emission() != glow[1].emission():
        raise GlowError("blade_on's two glow systems differ: the record keeps one")
    return [glow, charge]


def glow_record(mp, model: str) -> dict:
    """the record (module docstring) and a report"""
    _bind_is_origin(mp, mp.render_model(model))
    glow, charge = glow_systems(mp, model)
    systems = [glow[0], charge]
    points = [p for s in glow for p in s.points()] + charge.points()
    emit = [s.emission() for s in systems]
    nodes = {n for s in glow + [charge] for n, _p, _r in s.markers}
    if len(nodes) != 1:
        raise GlowError(f"the glow markers ride {sorted(nodes)}: the record keeps one node")
    head = bytearray(GLOW_HEAD)
    struct.pack_into("<4s6H", head, 0, GLOW_MAGIC, GLOW_VERSION, SHEET_SIDE, AGE_STEPS,
                     RAND_STEPS, len(points) - len(charge.markers), len(charge.markers))
    struct.pack_into("<B", head, 16, nodes.pop())
    struct.pack_into("<BB", head, 17, systems[0].flags & 0xFF, systems[1].flags & 0xFF)
    struct.pack_into("<10f", head, 20,
                     emit[0]["rate"], emit[0]["life"][0], emit[0]["speed"][0],
                     emit[1]["rate"], emit[1]["life"][0], emit[1]["life"][1],
                     emit[1]["speed"][0], emit[1]["speed"][1], charge.skip, charge.duration)
    body = bytearray()
    for pos, d, a, b in points:
        body += struct.pack("<12f", *pos, *d, *a, *b)
    for s in systems:
        width, alpha, frame, angle, colour = s.tables()
        body += width.tobytes() + alpha.tobytes() + frame.tobytes() + angle.tobytes()
        body += colour.astype("<u4").tobytes()
    for s in systems:
        for rect in _sprites(mp, s.bitmap):
            body += struct.pack("<4f", *rect)
    body += b"\0" * (-len(body) % 32)
    sheets = b"".join(_sheet(mp, s.bitmap) for s in systems)
    blob = bytes(head) + bytes(body) + sheets
    report = dict(bytes=len(blob), points=len(points), glow_rate=emit[0]["rate"],
                  glow_life=emit[0]["life"][0], charge_rate=emit[1]["rate"],
                  charge_skip=charge.skip, sheets=[s.bitmap for s in systems],
                  locations=[s.location for s in glow + [charge]])
    return dict(blob=blob, report=report)
