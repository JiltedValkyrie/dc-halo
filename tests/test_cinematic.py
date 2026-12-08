import importlib.util
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


def fixture():
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 3.1, 0, 0, 1.2, 0)),
        event(0, 2, values=(10, 0, 0, -3.1, 0, 0, 1.2, 30)),
        event(0, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)), event(0, 15, 5, 100),
        event(0, 12, 5, 3, (60,)),
        event(0, 7, 12, 255, (5, 3.0, 20.0)), event(10, 1, 1), event(10, 5, 5, values=(7, 2, 3, 0, 0, 0)),
        event(15, 6, 5, values=(2,)), event(18, 12, 5, 0xffffffff), event(20, 4, 5)])
    header = struct.pack("<4s5I", b"DCCI", 1, 3, 33, 48, 0)
    return header + b"".join(struct.pack("<4I", i * 11, 11, 30, 0) for i in range(3)) + events * 3


def recording_fixture():
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(0, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(0, 16, 5, 1, (44,)),
        event(3, 16, 5, 2, (50,)),
        event(4, 4, 5, 1),  # old recording completes after a replacement
        event(6, 4, 5, 2),
    ])
    header = struct.pack("<4s5I", b"DCCI", 1, 3, 18, 48, 0)
    return header + b"".join(struct.pack("<4I", i * 6, 6, 10, 0) for i in range(3)) + events * 3


def beautify_fixture():
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(0, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(0, 17, 5, 1),
        event(1, 3, 6, 43, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(1, 17, 6, 1),
        event(2, 17, 5, 0),
        event(3, 4, 6),
        event(4, 4, 5),
    ])
    header = struct.pack("<4s5I", b"DCCI", 1, 3, 24, 48, 0)
    return header + b"".join(struct.pack("<4I", i * 8, 8, 10, 0) for i in range(3)) + events * 3


def path_fixture():
    """One actor and two baked paths (cinematic_paths.bin, DCRP): (events bytes, sidecar bytes)."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(0, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(2, 19, 5, 0, (0, 0, 0, 0)),     # PATH 0 from tick 2
        event(12, 19, 5, 1, (0, 0, 0, 0)),    # PATH 1 from tick 12, from where the first ended (tick 11)
    ])
    header = struct.pack("<4s5I", b"DCCI", 1, 3, 12, 48, 0)
    scenes = b"".join(struct.pack("<4I", i * 4, 4, 20, 0) for i in range(3))
    def path(samples):
        name = b"alert pistol move-front".ljust(48, bytes(1))
        data = b"".join(struct.pack("<3h2B", k * 512, 0, int(round(k / 9 * 16384)), 0, k) for k in range(samples))   # +0.5 wu a tick, 0..90 degrees
        return struct.pack("<2I", samples, 1) + name + data
    sidecar = struct.pack("<4sII", b"DCRP", 1, 2) + path(10) + path(10)
    return header + scenes + events * 3, sidecar


def pathz_fixture():
    """#288: path_fixture with DCRP v2: floor track 0 rises 0.25 wu a tick under PATH 0 (value[4] = 1); PATH 1 has none (value[4] = 0) and starts where the
    first ended, its height then held: (events bytes, sidecar bytes)."""
    timeline, sidecar = path_fixture()
    timeline = bytearray(timeline)
    for i in range(12):
        tick, op, arg, aux = struct.unpack_from("<4I", timeline, 72 + i * 48)
        if (op, aux) == (19, 0):
            struct.pack_into("<f", timeline, 72 + i * 48 + 16 + 16, 1.0)
    sidecar = bytearray(sidecar)
    struct.pack_into("<I", sidecar, 4, 2)
    track = struct.pack("<I10h", 10, *[k * 64 for k in range(10)])   # 10 samples: 20 bytes, already a multiple of 4
    return bytes(timeline), bytes(sidecar) + struct.pack("<I", 1) + track


def animpath_fixture():
    """Custom animations that end under a path (OpenCE units.c:10492): actor 5 clip 3 of 10 frames at tick 0 then PATH 0 at tick 20, clip 4 of
    30 frames at tick 22; actor 6 clip 3 with no path, then at tick 55 a looping clip 5 of 12 frames (ANIMATION value[2] = 1: the magic seat's idle).
    Uses path_fixture's sidecar: (events bytes, sidecar bytes)."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(0, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(0, 3, 6, 42, (4, 2, 3, 0, 0, 0, 1, 1)),
        event(0, 12, 5, 3, (10,)),
        event(0, 12, 6, 3, (10,)),
        event(20, 19, 5, 0, (0, 0, 0, 0)),
        event(22, 12, 5, 4, (30,)),
        event(55, 12, 6, 5, (12, 0, 1)),
    ])
    header = struct.pack("<4s5I", b"DCCI", 1, 3, 24, 48, 0)
    scenes = b"".join(struct.pack("<4I", i * 8, 8, 60, 0) for i in range(3))
    return header + scenes + events * 3, path_fixture()[1]


def turn_fixture():
    """#144 DEPARTURE (src/cinematic.h animation_turn): ANIMATION value[5] = the clip's net body turn. Actor 5 walks PATH 0 (ends tick 9 at 90 degrees), clip 3 of 10 frames
    at tick 12 with a 1.0 rad turn: at its end (tick 21) the idle of the finished path faces 90 degrees + 1 rad; a MOVE at tick 25 (yaw 0.3) clears it. Actor 6 gets the same
    clip at tick 2 while its PATH 0 still runs (ends tick 11 > the clip's end, tick 6): no commit. Uses path_fixture's sidecar: (events bytes, sidecar bytes)."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(0, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(0, 19, 5, 0, (0, 0, 0, 0)),
        event(0, 3, 6, 42, (4, 2, 3, 0, 0, 0, 1, 1)),
        event(2, 19, 6, 0, (0, 0, 0, 0)),
        event(2, 12, 6, 3, (5, 0, 0, 0, 0, 1.0)),
        event(12, 12, 5, 3, (10, 0, 0, 0, 0, 1.0)),
        event(25, 5, 5, 0, (7, 8, 9, 0.3, 0, 0)),
    ])
    header = struct.pack("<4s5I", b"DCCI", 1, 3, 24, 48, 0)
    scenes = b"".join(struct.pack("<4I", i * 8, 8, 40, 0) for i in range(3))
    return header + scenes + events * 3, path_fixture()[1]


def mixed_fixture():
    """A crewman-like model (208) that is a card for some actors and a mesh for others in one BSP: the x10-alt a10b case.
    Object ids: 10 card, 11 default, 12 explicit mesh, 13 vehicle card, 14 plain mesh; 15 is a card for one tick; 16 is a
    card that CREATE resets to a mesh at tick 8."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    def create(tick, obj, model):
        return event(tick, 3, obj, model, (1, 2, 3, 0, 0, 0, 1, 1))
    events = [
        event(0, 2, 0, 1, (0, 0, 0, 0, 0, 0, 1.2, 0)),
        create(0, 10, 208), event(0, 18, 10, 2), create(0, 11, 208), create(0, 12, 208), event(0, 18, 12, 1),
        create(0, 13, 169), event(0, 18, 13, 2), create(0, 14, 77),
        event(5, 1, 2),
        create(5, 15, 99), event(5, 18, 15, 2), event(5, 4, 15),
        create(5, 16, 55), event(5, 18, 16, 2),
        *[event(6, 4, obj) for obj in (10, 11, 12, 13, 14)],
        create(8, 16, 55),
    ]
    header = struct.pack("<4s5I", b"DCCI", 1, 3, len(events) * 3, 48, 0)
    return header + b"".join(struct.pack("<4I", i * len(events), len(events), 30, 0) for i in range(3)) + b"".join(events) * 3


def emitter_fixture(last_flags=32):
    """CREATE value[7] = kind | 16 non-speaking | 32 no emitter (CINEMATIC_NO_EMITTER). Obj 40: a held weapon (4 | 16 | 32); obj 41: a scenery rifle (0), re-made at tick 2 with the flag; obj 42: a weapon
    placement without it (4); `last_flags` is the value of a 4th CREATE the runtime must reject when it is not a kind plus the three flag bits."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    def create(tick, obj, model, kind):
        return event(tick, 3, obj, model, (1, 2, 3, 0, 0, 0, 1, kind))
    events = [
        event(0, 2, 0, 1, (0, 0, 0, 0, 0, 0, 1.2, 0)),
        create(0, 40, 106, 4 | 16 | 32), create(0, 41, 106, 0), create(0, 42, 106, 4),
        create(2, 41, 106, 32),
    ]
    if last_flags != 32:
        events.append(create(2, 43, 106, last_flags))
    header = struct.pack("<4s5I", b"DCCI", 1, 3, len(events) * 3, 48, 0)
    return header + b"".join(struct.pack("<4I", i * len(events), len(events), 30, 0) for i in range(3)) + b"".join(events) * 3


def scale_fixture():
    """#96: OP_SCALE (6) value[1] = ticks ramps the drawn scale (objects.c:1490 object_start_interpolation); 0 snaps. Obj 50 goes 1 -> 0.1 over 15 ticks from tick 3, obj 51 snaps
    to 0.5 at tick 3, obj 52 is created with template_ord 2 (CREATE value[7] = 4 | 2 << 6) and a 2nd ramp is cut by a snap at tick 6."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    def create(tick, obj, model, flags=1):
        return event(tick, 3, obj, model, (1, 2, 3, 0, 0, 0, 1, flags))
    events = [
        event(0, 2, 0, 1, (0, 0, 0, 0, 0, 0, 1.2, 0)),
        create(0, 50, 208), create(0, 51, 208), create(0, 52, 208, 4 | 2 << 6),
        event(3, 6, 50, 0, (0.1, 15)), event(3, 6, 51, 0, (0.5, 0)), event(3, 6, 52, 0, (3.0, 30)),
        event(6, 6, 52, 0, (2.0, 0)),
    ]
    header = struct.pack("<4s5I", b"DCCI", 1, 3, len(events) * 3, 48, 0)
    return header + b"".join(struct.pack("<4I", i * len(events), len(events), 30, 0) for i in range(3)) + b"".join(events) * 3


def world_fixture(flag=1.0):
    """#105: ANIMATION (12) value[4] = 1 marks a world relative clip (OpenCE objects.c:2677). Obj 60 plays clip 0 world relative at tick 0, then clip 1 (not) at tick 3, then the
    stance idle (aux NONE) at tick 6; obj 61 plays clip 0 without the flag. `flag` other than 0 / 1 must be rejected."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    def create(tick, obj, model):
        return event(tick, 3, obj, model, (1, 2, 3, 0, 0, 0, 1, 1))
    events = [
        event(0, 2, 0, 1, (0, 0, 0, 0, 0, 0, 1.2, 0)),
        create(0, 60, 208), create(0, 61, 208),
        event(0, 12, 60, 0, (30, 0, 0, 0, flag)), event(0, 12, 61, 0, (30,)),
        event(3, 12, 60, 1, (30,)), event(5, 12, 61, 0, (30, 0, 0, 0, 1)),
        event(6, 12, 60, 0xFFFFFFFF),
    ]
    header = struct.pack("<4s5I", b"DCCI", 1, 3, len(events) * 3, 48, 0)
    return header + b"".join(struct.pack("<4I", i * len(events), len(events), 30, 0) for i in range(3)) + b"".join(events) * 3


def held_fixture():
    """A weapon in a hand (src/cinematic.h cinematic_set_held_card_test; tests/cinematic_test.c holds the test: a weapon model is 500 / 501, a hero is the parent 300).
    Bsp 1: weapon 500 (obj 20) attached to the biped 208 (obj 21) at tick 0 and detached at tick 5; weapon 501 (obj 23) attached to the hero 300 (obj 22); weapon 502 (obj 24)
    attached to nothing; a non-weapon prop 503 (obj 25) attached to 208."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    def create(tick, obj, model):
        return event(tick, 3, obj, model, (1, 2, 3, 0, 0, 0, 1, 1))
    hand = (0, 0, 0, 0, 0, 0, 1, 0)
    events = [
        event(0, 2, 0, 1, (0, 0, 0, 0, 0, 0, 1.2, 0)),
        create(0, 21, 208), create(0, 22, 300), create(0, 20, 500), create(0, 23, 501), create(0, 24, 502), create(0, 25, 503),
        event(0, 12 + 1, 20, 21, hand), event(0, 12 + 1, 23, 22, hand), event(0, 12 + 1, 25, 21, hand),
        event(5, 14, 20, 21),
    ]
    header = struct.pack("<4s5I", b"DCCI", 1, 3, len(events) * 3, 48, 0)
    return header + b"".join(struct.pack("<4I", i * len(events), len(events), 30, 0) for i in range(3)) + b"".join(events) * 3


def reposition_fixture():
    """d40 x70's seat snap (objects_attach + objects_detach in one tick, OpenCE objects.c:2180-2214): the Chief (obj 30) 555 wu from the fighter (obj 31).
    Tick 5 attach + detach; tick 10 attach + detach + teleport (the flag wins); tick 12 attach + detach, then the fighter is destroyed."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    seat = (0, 0, 1, 0, 0, 0, 1, -1)
    events = [
        event(0, 2, 0, 1, (0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(0, 3, 31, 208, (1, 2, 3, 0, 0, 0, 1, 1)), event(0, 3, 30, 209, (556, 2, 3, 0, 0, 0, 1, 1)),
        event(5, 13, 30, 31, seat), event(5, 14, 30, 31),
        event(10, 13, 30, 31, seat), event(10, 14, 30, 31), event(10, 5, 30, 0, (7, 7, 7, 0, 0, 0)),
        event(12, 13, 30, 31, seat), event(12, 14, 30, 31), event(12, 4, 31),
    ]
    header = struct.pack("<4s5I", b"DCCI", 1, 3, len(events) * 3, 48, 0)
    return header + b"".join(struct.pack("<4I", i * len(events), len(events), 30, 0) for i in range(3)) + b"".join(events) * 3


def lod_fixture():
    """Editor LOD (op 21): actor 5 low, actor 6 high; actor 5 re-created at tick 2 (CREATE resets it to auto)."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(0, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(0, 21, 5, 2),
        event(1, 3, 6, 43, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(1, 21, 6, 1),
        event(2, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)),
    ])
    header = struct.pack("<4s5I", b"DCCI", 1, 3, 18, 48, 0)
    return header + b"".join(struct.pack("<4I", i * 6, 6, 10, 0) for i in range(3)) + events * 3


def hero_fixture():
    """Editor HERO (op 36): actor 5 forced on, actor 6 forced off; actor 5 re-created at tick 2 (CREATE resets it to the rules)."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(0, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(0, 36, 5, 1),
        event(1, 3, 6, 43, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(1, 36, 6, 2),
        event(2, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)),
    ])
    header = struct.pack("<4s5I", b"DCCI", 1, 3, 18, 48, 0)
    return header + b"".join(struct.pack("<4I", i * 6, 6, 10, 0) for i in range(3)) + events * 3


def lights_fixture():
    """#318 editor LIGHTS (op 45): actor 5 takes no dynamic light, actor 6 is lit; actor 5 re-created at tick 2 (CREATE resets it to lit)."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(0, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(0, 45, 5, 1),
        event(1, 3, 6, 43, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(1, 3, 7, 44, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(2, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)),
    ])
    header = struct.pack("<4s5I", b"DCCI", 1, 3, 18, 48, 0)
    return header + b"".join(struct.pack("<4I", i * 6, 6, 10, 0) for i in range(3)) + events * 3


def hide_fixture():
    """Editor HIDE (op 25): actor 5 (model 42) hidden, actor 6 (model 43) a hidden card, actor 7 (model 44) shown; actor 5
    re-created at tick 2 (CREATE resets it to shown)."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(0, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(0, 25, 5, 1),
        event(0, 3, 6, 43, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(0, 25, 6, 1),
        event(0, 18, 6, 2),
        event(0, 3, 7, 44, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(2, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)),
    ])
    header = struct.pack("<4s5I", b"DCCI", 1, 3, 24, 48, 0)
    return header + b"".join(struct.pack("<4I", i * 8, 8, 10, 0) for i in range(3)) + events * 3


def velocity_fixture():
    """Effect part objects (op 29): actor 0x7000 created at (10, 0, 0) with a velocity of 30 wu/s along +x from tick 3 and detonation effe tags 111, 222, 333
    for the struck material types 5, 6, 7; actor 0x7001 the same with no tags. Both move; the runtime stops them where level.c finds the hull."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(3, 3, 0x7000, 42, (10, 0, 0, 0, 0, 0, 1, 0)),
        event(3, 29, 0x7000, 0, (30, 0, 0, 111, 222, 333)),
        event(3, 3, 0x7001, 42, (10, 5, 0, 0, 0, 0, 1, 0)),
        event(3, 29, 0x7001, 0, (30, 0, 0)),
    ])
    header = struct.pack("<4s5I", b"DCCI", 1, 3, 15, 48, 0)
    return header + b"".join(struct.pack("<4I", i * 5, 5, 30, 0) for i in range(3)) + events * 3


def player_effect_fixture():
    """Scripted player effects (ops 30 SHAKE, 31 RUMBLE): translation at tick 2, rotation at 2, the two motors at 3, start at 4, stop at 9; op 32 DEVICE (machine 10 to position 1) at tick 5; op 33 MARKER_EFFECT (effect 1870 on object 5, node 17) at tick 7."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(2, 30, 0, 0, (0.01, 0.02, 0.03)),
        event(2, 30, 0, 1, (1.5, 2.5, 3.5)),
        event(3, 31, 0, 0, (0.5, 0.25)),
        event(4, 31, 0, 1, (0.8, 2.0)),
        event(5, 32, 10, 0, (1.0,)),
        event(6, 32, 11, 1, (0.0,)),
        event(7, 33, 1870, 5, (0.1, 0.2, 0.3, 0.0, 0.0, 0.0, 1.0, 17)),
        event(9, 31, 0, 2, (1.5,)),
    ])
    header = struct.pack("<4s5I", b"DCCI", 1, 3, 27, 48, 0)
    return header + b"".join(struct.pack("<4I", i * 9, 9, 60, 0) for i in range(3)) + events * 3


def music_carry_fixture():
    """MUSIC (op 8): a loop marked to go on into the level (value[0] = 1, build_cinematics.py music_carry) at tick 2, an unmarked one at tick 3 (F-CINE-MUSIC-WAKE)."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(2, 8, 1234, 255, (1.0,)),
        event(3, 8, 5678, 255),
    ])
    header = struct.pack("<4s5I", b"DCCI", 1, 3, 9, 48, 0)
    return header + b"".join(struct.pack("<4I", i * 3, 3, 6, 0) for i in range(3)) + events * 3


def anim_blend_fixture():
    """ANIMATION value[3] (custom_animation's interpolate flag, F-CINE-ANIM-BLEND): actor 5 gets clip 7 at tick 2 with the flag (the default stance idle is the from pose), clip 9 at tick 4
    inside that blend (the older pose stays), clip 11 at tick 20 (the from pose is clip 9, 16 frames in), clip 13 at tick 30 without the flag (no blend), clip 15 with it at tick 33 (from clip 13, 3 frames in), clip 17 at tick 38, exactly 5 ticks later: that blend is over,
    so the from pose is clip 15, 5 frames in. The stance idle's from frame is the tick it was replaced on (tick 2), not the retrigger's."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(0, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(2, 12, 5, 7, (30, 0, 0, 1)),
        event(4, 12, 5, 9, (30, 0, 0, 1)),
        event(20, 12, 5, 11, (30, 0, 0, 1)),
        event(30, 12, 5, 13, (30, 0, 0, 0)),
        event(33, 12, 5, 15, (30, 0, 0, 1)),
        event(38, 12, 5, 17, (30, 0, 0, 1)),
    ])
    header = struct.pack("<4s5I", b"DCCI", 1, 3, 24, 48, 0)
    return header + b"".join(struct.pack("<4I", i * 8, 8, 40, 0) for i in range(3)) + events * 3


def offset_fixture():
    """Editor OFFSET (op 26): actor 5 moved (1.5, -2, 0.5) and turned 0.7 rad, actor 6 not; actor 5 re-created at tick 2 (CREATE
    resets it to no offset)."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(0, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(0, 26, 5, 1, (1.5, -2, 0.5, 0.7)),
        event(1, 3, 6, 43, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(2, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)),
    ])
    header = struct.pack("<4s5I", b"DCCI", 1, 3, 15, 48, 0)
    return header + b"".join(struct.pack("<4I", i * 5, 5, 10, 0) for i in range(3)) + events * 3


def first_person_fixture():
    """FIRST_PERSON (op 35, hs camera_set_first_person): actor 5 created at tick 0, the first person camera on it at tick 2 (no look track, standing height 0.45,
    a seat camera marker (0.1, 0.2, 0.3) in node 4, seated), a camera_set at tick 4 ends it."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(0, 3, 5, 42, (1, 2, 3, 0, 0, 0, 1, 1)),
        event(2, 35, 5, 0xFFFFFFFF, (0.45, 0.1, 0.2, 0.3, 4, 1)),
        event(4, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
    ])
    header = struct.pack("<4s5I", b"DCCI", 1, 3, 12, 48, 0)
    return header + b"".join(struct.pack("<4I", i * 4, 4, 10, 0) for i in range(3)) + events * 3


def screen_fixture():
    """NEAR (op 23) and FADE (op 24): black at once, a 10 tick fade in from white at tick 2, near 0.01 from tick 5 to 9, a 30 tick
    fade out to (0.8, 0, 1) from tick 14 that holds to the scene end (60)."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(0, 24, 1, 0, (0, 0, 0)),
        event(2, 24, 0, 10, (1, 1, 1)),
        event(5, 23, values=(0.01,)),
        event(9, 23, values=(0,)),
        event(14, 24, 1, 30, (0.8, 0, 1)),
    ])
    header = struct.pack("<4s5I", b"DCCI", 1, 3, 18, 48, 0)
    return header + b"".join(struct.pack("<4I", i * 6, 6, 60, 0) for i in range(3)) + events * 3


def screen_fx_fixture():
    """OP_SCREEN_FX (43): start (clear), set_filter 1 -> 0 / 1 -> 0 over 2 s, black tint; at tick 80 set_filter 0 -> 1 with time 0, at 85 tint yellow, at 90 stop."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(0, 43, 0, 1),
        event(0, 43, 2, 0, (1, 0, 1, 0, 1, 2.0)),
        event(0, 43, 3, 0, (0, 0, 0)),
        event(80, 43, 2, 0, (0, 1, 0, 1, 1, 0.0)),
        event(85, 43, 3, 0, (1, 1, 0)),
        event(90, 43, 1),
    ])
    return struct.pack("<4s5I", b"DCCI", 1, 1, 7, 48, 0) + struct.pack("<4I", 0, 7, 120, 0) + events


def video_fx_fixture():
    """OP_SCREEN_FX arg 4 (set_video): set_filter 1 -> 0 at tick 0; set_video 2 (4x) noise 1 at 20; set_filter at 40 (wipes the video); set_video 1 noise 0.5 at 60;
    start with clear at 80; set_video 0 noise 0 at 90; stop at 100."""
    def event(tick, op, arg=0, aux=0, values=()):
        return struct.pack("<4I8f", tick, op, arg, aux, *values, *([0] * (8 - len(values))))
    events = b"".join([
        event(0, 2, values=(0, 0, 0, 0, 0, 0, 1.2, 0)),
        event(0, 43, 0, 1),
        event(0, 43, 2, 0, (1, 0, 1, 0, 1, 2.0)),
        event(20, 43, 4, 2, (1.0,)),
        event(40, 43, 2, 0, (1, 0, 1, 0, 1, 2.0)),
        event(60, 43, 4, 1, (0.5,)),
        event(80, 43, 0, 1),
        event(90, 43, 4, 0, (0.0,)),
        event(100, 43, 1),
    ])
    return struct.pack("<4s5I", b"DCCI", 1, 1, 9, 48, 0) + struct.pack("<4I", 0, 9, 160, 0) + events


class CinematicTests(unittest.TestCase):
    @staticmethod
    def call_nodes(name, args):
        """scripts.json nodes for (name arg...): args are (type_id, raw data) constants, 6 real, 7 short."""
        from build_cinematics import NONE
        nodes = {0: {"flags": 0, "child": 1}, 1: {"text": name, "next": 2 if args else NONE}}
        for i, (kind, data) in enumerate(args):
            raw = struct.unpack("<I", struct.pack("<f", data))[0] if kind == 6 else data & 0xFFFF
            nodes[2 + i] = {"flags": 1, "data": raw, "type_id": kind, "next": 3 + i if i + 1 < len(args) else NONE}
        return nodes

    def test_set_video_compiles_to_screen_fx(self):
        sys.path.insert(0, str(ROOT / "tools/assets"))
        import build_cinematics
        from build_cinematics import Compiler, SCREEN_FX
        saved_map = build_cinematics.MAP
        build_cinematics.MAP = "c10"
        self.addCleanup(setattr, build_cinematics, "MAP", saved_map)
        compiler = Compiler.__new__(Compiler)
        compiler.inventory = {"scripts": []}
        compiler.events, compiler.tick = [], 1813
        compiler.approximations = __import__("collections").Counter()
        def run(name, args):
            compiler.nodes = self.call_nodes(name, args)
            compiler.eval(0)
            return compiler.events[-1]
        e = run("cinematic_screen_effect_set_video", [(7, 2), (6, 2.0)])   # c10 x50 1:00.4: short overbright 2, real noise 2.0 (pinned to 1)
        self.assertEqual(e[:5], (1813, SCREEN_FX, 4, 2, 1.0))
        e = run("cinematic_screen_effect_set_video", [(7, 1), (6, 0.5)])
        self.assertEqual(e[:5], (1813, SCREEN_FX, 4, 1, 0.5))
        e = run("cinematic_screen_effect_set_video", [(7, 9), (6, -1.0)])   # clamped into what validate_event accepts
        self.assertEqual(e[:5], (1813, SCREEN_FX, 4, 2, 0.0))
        build_cinematics.MAP = "a10"
        count = len(compiler.events)
        run_nodes = self.call_nodes("cinematic_screen_effect_set_video", [(7, 2), (6, 1.0)])
        compiler.nodes = run_nodes
        compiler.eval(0)
        self.assertEqual(len(compiler.events), count + 1)   # a10 too (her order 2026-11-05: a10 gets the fixes)

    def test_near_clip_fades_and_cinematic_stop_compile(self):
        sys.path.insert(0, str(ROOT / "tools/assets"))
        import build_cinematics
        from build_cinematics import Compiler, FADE, NEAR
        saved_map = build_cinematics.MAP
        build_cinematics.MAP = "a10"   # cinematic_stop adds a MODEL_TINT reset on every map but a10 (build_cinematics.py:1622): the module global is whatever an earlier test in this process left
        self.addCleanup(setattr, build_cinematics, "MAP", saved_map)
        compiler = Compiler.__new__(Compiler)
        compiler.inventory = {"scripts": []}
        compiler.events, compiler.tick = [], 2496
        compiler.approximations = __import__("collections").Counter()
        def run(name, args):
            compiler.nodes = self.call_nodes(name, args)
            compiler.eval(0)
            return compiler.events[-1]
        e = run("cinematic_set_near_clip_distance", [(6, 0.01)])
        self.assertEqual(e[:4], (2496, NEAR, 0, 0)); self.assertAlmostEqual(e[4], 0.01, 6)
        self.assertEqual(run("cinematic_set_near_clip_distance", [(6, -1.0)])[4], 0.0)   # <= 0 reads as the default
        compiler.tick = 3968
        e = run("fade_out", [(6, 1.0), (6, 1.0), (6, 1.0), (7, 30)])
        self.assertEqual(e[:4], (3968, FADE, 1, 30)); self.assertEqual(e[4:7], (1.0, 1.0, 1.0))
        e = run("fade_in", [(6, 0.8), (6, 0.0), (6, 1.0), (7, 30)])
        self.assertEqual(e[:4], (3968, FADE, 0, 30)); self.assertAlmostEqual(e[4], 0.8, 6); self.assertEqual(e[5:7], (0.0, 1.0))
        e = run("fade_out", [(6, 2.0), (6, -1.0), (6, 0.5), (7, -5)])   # clamped into what validate_event accepts
        self.assertEqual(e[2:7], (1, 0, 1.0, 0.0, 0.5))
        e = run("cinematic_stop", [])
        self.assertEqual(e[:5], (3968, NEAR, 0, 0, 0.0))                  # cinematics.c:257 resets the near clip
        self.assertEqual((NEAR, FADE), (23, 24))

    def test_player_effects_compile(self):
        """hs player_effect_* (OpenCE effects/player_effects.c scripted_player_effect_*) are SHAKE / RUMBLE rows, not omitted approximations."""
        sys.path.insert(0, str(ROOT / "tools/assets"))
        from build_cinematics import Compiler, RUMBLE, SHAKE
        compiler = Compiler.__new__(Compiler)
        compiler.inventory = {"scripts": []}
        compiler.events, compiler.tick = [], 4100
        compiler.approximations = __import__("collections").Counter()
        def run(name, args):
            compiler.nodes = self.call_nodes(name, args)
            compiler.eval(0)
            return compiler.events[-1]
        e = run("player_effect_set_max_translation", [(6, 0.01), (6, 0.02), (6, 0.03)])
        self.assertEqual(e[:4], (4100, SHAKE, 0, 0)); self.assertEqual([round(v, 4) for v in e[4:7]], [0.01, 0.02, 0.03])
        e = run("player_effect_set_max_rotation", [(6, 1.5), (6, 2.5), (6, 3.5)])
        self.assertEqual(e[:4], (4100, SHAKE, 0, 1)); self.assertEqual(e[4:7], (1.5, 2.5, 3.5))   # degrees: level.c converts like scripted_player_effect_set_rotation
        e = run("player_effect_set_max_rumble", [(6, 0.5), (6, 0.25)])
        self.assertEqual(e[:4], (4100, RUMBLE, 0, 0)); self.assertEqual(e[4:6], (0.5, 0.25))
        e = run("player_effect_start", [(6, 0.8), (6, 2.0)])
        self.assertEqual(e[:4], (4100, RUMBLE, 0, 1)); self.assertEqual(e[4:6], (0.800000011920929, 2.0))
        e = run("player_effect_stop", [(6, 1.5)])
        self.assertEqual(e[:4], (4100, RUMBLE, 0, 2)); self.assertEqual(e[4], 1.5)
        self.assertEqual((SHAKE, RUMBLE), (30, 31))
        from build_cinematics import DEVICE
        e = run("device_set_position", [(41, 10), (6, 1.0)])   # a30 cutscene_bridge: the torpedo bridge machine (object name 10) to position 1
        self.assertEqual(e[:4], (4100, DEVICE, 10, 0)); self.assertEqual(e[4], 1.0)
        self.assertEqual(DEVICE, 32)
        e = run("device_set_power", [(41, 11), (6, 0.0)])   # d40 x70 (space shots) switches a machine's power
        self.assertEqual(e[:4], (4100, DEVICE, 11, 1)); self.assertEqual(e[4], 0.0)
        self.assertFalse([k for k in compiler.approximations if k.startswith("player_effect")])

    def test_game_skip_ticks_mapping(self):
        """main.c:1650 main_skip: game time runs ahead of the world by the skipped ticks. An event strictly after the call's tick moves earlier by the sum of the calls before it; a
        sound's stop keeps the sound's length (the audio runs on world time)."""
        sys.path.insert(0, str(ROOT / "tools/assets"))
        from build_cinematics import Compiler, FADE, SOUND, SOUND_STOP
        compiler = Compiler.__new__(Compiler)
        row = lambda tick, op, arg=0: (tick, op, arg, 0, *([0.0] * 8))   # noqa: E731
        compiler.events = [row(40, FADE), row(50, FADE), row(51, FADE), row(100, SOUND, 7), row(250, SOUND_STOP, 7), row(300, FADE)]
        compiler.stop_origin = {4: 100}
        compiler.game_skips = [(50, 5), (200, 3)]
        compiler.tick = 400
        compiler.apply_game_skips()
        self.assertEqual([40, 50, 46, 95, 245, 292], [e[0] for e in compiler.events])   # 50 itself is not after the call; 100 -> 95; the stop 95 + 150; 300 -> 300 - 5 - 3
        self.assertEqual(392, compiler.tick)

    def test_camera_transitions_run_in_whole_seconds(self):
        """camera_scripting.c:283 camera_time = (short)transition_time / TICKS_PER_SECOND (integer, cseries.h:34): 200 ticks take 180."""
        sys.path.insert(0, str(ROOT / "tools/assets"))
        from build_cinematics import CAMERA, Compiler, camera_transition_ticks
        self.assertEqual([camera_transition_ticks(t) for t in (0, 29, 30, 200, 375, 500, 32767, 32768, 65535)],
                         [0, 0, 30, 180, 360, 480, 32760, 0, 0])
        compiler = Compiler.__new__(Compiler)
        compiler.inventory = {"scripts": [], "cutscene camera points": [{"position": (1, 2, 3), "orientation": (0.1, 0.2, 0.3), "field of view": 1.2}]}
        compiler.events, compiler.tick, compiler.bsp = [], 100, 0
        compiler.approximations = __import__("collections").Counter()
        compiler.nodes = self.call_nodes("camera_set", [(7, 0), (7, 200)])
        compiler.eval(0)
        self.assertEqual(compiler.events[-1][:4], (100, CAMERA, 0, 0))
        self.assertEqual(compiler.events[-1][11], 180.0)
        compiler.nodes = self.call_nodes("camera_time", [])
        self.assertEqual(compiler.eval(0), 180)                           # scripted_camera_time = timer * 30
        real = ROOT / "assets_build/a10/campaign/cinematics.bin"
        if real.exists():
            data = real.read_bytes()
            for i in range(struct.unpack_from("<I", data, 12)[0]):
                tick, op, *_ = struct.unpack_from("<4I", data, 24 + 16 * struct.unpack_from("<I", data, 8)[0] + i * 48)
                if op == CAMERA:
                    self.assertEqual(struct.unpack_from("<f", data, 24 + 16 * struct.unpack_from("<I", data, 8)[0] + i * 48 + 44)[0] % 30, 0, tick)

    def test_x10_creates_the_machines(self):
        """build_cinematics KINDS: the inventory calls a machine 'device machine' (the old key 'machine' never matched): space_display (autumn_glory_2,
        690), x10_light_1-4 and x10_hangar_light_1/2 are created as kind 5 actors."""
        campaign = ROOT / "assets_build/a10/campaign"
        if not (campaign / "cinematics_report.json").exists():
            self.skipTest("a10 cinematics not built")
        import json
        report = json.loads((campaign / "cinematics_report.json").read_text(encoding="utf-8"))
        x10 = report["scenes"][0]
        self.assertNotIn("object_without_renderable_model", x10["approximations"])
        self.assertIn(1704, x10["models_by_bsp"]["7"])                   # the command display model in a10_space
        names = [r["name"] for r in json.loads((campaign / "inventory.json").read_text(encoding="utf-8"))["object names"]]
        data = (campaign / "cinematics.bin").read_bytes()
        first, count = struct.unpack_from("<2I", data, 24)
        creates = {}
        for i in range(first, first + count):
            tick, op, arg, aux, *values = struct.unpack_from("<4I8f", data, 24 + 16 * struct.unpack_from("<I", data, 8)[0] + i * 48)
            if op == 3 and arg < 0x8000:   # 0x8000 +: a weapon a biped holds
                creates.setdefault(names[arg], []).append((tick, aux, int(values[7]) & 15))
        self.assertEqual(creates["space_display"][0], (690, 1704, 5))
        for name in ("x10_light_1", "x10_light_2", "x10_light_3", "x10_light_4", "x10_hangar_light_1", "x10_hangar_light_2"):
            self.assertEqual(creates[name][0][2], 5, name)

    def test_scene_clock_holds_through_every_bsp_load(self):
        """level.c play_campaign_scene: after EVERY BSP load (first_frame) the clock restarts, the SYNC wall clock shifts by the held time;
        the old 'only the first load restarts the clock' rule is gone; the frame's near clip drives near_z and is reset on exit."""
        text = (ROOT / "src/level.c").read_text(encoding="utf-8")
        body = text[text.index("static int play_campaign_scene("):]
        body = body[:body.index("\n}\n")]
        self.assertNotIn("Only the first load restarts the clock", body)
        hold = body[body.index("if(first_frame) {\n            loading_set_hold_fill(0,0);\n            uint64_t resumed=timer_ms_gettime64();"):]   # F-X10-OPENING-HOLDS (7b796dc): the hold fill ends first
        hold = hold[:hold.index("loaded_once=1;")]
        self.assertIn("else diag_cut_start_ms+=resumed-last;", hold)
        self.assertIn("last=resumed;", hold)
        self.assertIn("Cinematic BSP %s load: %lu ms", hold)
        self.assertLess(body.index("while(cinematic_pop_event(&event))"), body.index("uint64_t resumed=timer_ms_gettime64();"))   # after the switch tick's music
        self.assertLess(body.index("last=resumed;"), body.index("render();"))
        self.assertIn("world_near_z=frame->near_clip>0", body)
        self.assertIn("world_near_z=near_z=NEAR_Z_WORLD;", body)
        viewmodel = text[text.index("static void draw_viewmodel("):]
        self.assertIn("near_z = world_near_z;", viewmodel[:viewmodel.index("\n}\n")])

    def test_source_beautify_emits_per_object_flag(self):
        sys.path.insert(0, str(ROOT / "tools/assets"))
        from build_cinematics import BEAUTIFY, Compiler, NONE
        compiler = Compiler.__new__(Compiler)
        compiler.inventory = {"scripts": []}
        compiler.events = []
        compiler.tick = 4
        compiler.nodes = {
            0: {"flags": 0, "child": 1},
            1: {"text": "object_beautify", "next": 2},
            2: {"flags": 1, "data": 5, "type_id": 0, "next": 3},
            3: {"flags": 1, "data": 1, "type_id": 5, "next": NONE},
        }
        compiler.eval(0)
        self.assertEqual(compiler.events[0][:4], (4, BEAUTIFY, 5, 1))
        compiler.nodes[3]["data"] = 0
        compiler.eval(0)
        self.assertEqual(compiler.events[1][:4], (4, BEAUTIFY, 5, 0))

    @staticmethod
    def create_compiler(actors, redundant=False):
        sys.path.insert(0, str(ROOT / "tools/assets"))
        from build_cinematics import Compiler
        compiler = Compiler.__new__(Compiler)
        compiler.events, compiler.tick, compiler.scene_index = [], 7, 0
        compiler.exists, compiler.active, compiler.active_models, compiler.recording_end = set(), {}, {}, {}
        compiler.peak, compiler.approximations = 0, __import__("collections").Counter()
        compiler.teleported, compiler.live_vehicle = {}, {}
        B = chr(92)
        compiler.model_names = {208: "characters" + B + "crewman" + B + "crewman",
                                169: "vehicles" + B + "fighterbomber" + B + "fighterbomber"}
        compiler.model_tags = set(compiler.model_names)
        compiler.templates = {1: (208, [0, 0, 0, 0, 0, 0, 1.0, 1.0], 0), 2: (169, [0, 0, 0, 0, 0, 0, 1.0, 2.0], 0)}
        compiler.profile = {"schema": 2, "actors": actors, "placements": []}
        compiler.emit_redundant_representation = redundant
        compiler.representation_events = compiler.representation_suppressed = 0
        compiler.lod_events = 0
        compiler.hero_events = 0
        compiler.lights_events = 0
        compiler.hide_events = 0
        compiler.offset_events = 0
        return compiler

    def test_hide_is_emitted_right_after_create_and_drops_the_representation(self):
        sys.path.insert(0, str(ROOT / "tools/assets"))
        from build_cinematics import CREATE, HIDE, LOD
        rows = [{"scene": "x10", "object_index": 1, "representation": "card", "lod": "low", "cutscene_hidden": True},
                {"scene": "x10", "object_index": 2, "cutscene_hidden": False}]
        compiler = self.create_compiler(rows)
        compiler.create(1); compiler.create(2)
        ops = [(e[1], e[2], e[3]) for e in compiler.events]
        self.assertEqual(ops, [(CREATE, 1, 208), (HIDE, 1, 1), (LOD, 1, 2), (CREATE, 2, 169)])
        self.assertEqual((HIDE, compiler.hide_events, compiler.representation_events), (25, 1, 0))

    def test_offset_is_emitted_after_create_only_when_set_in_radians(self):
        sys.path.insert(0, str(ROOT / "tools/assets"))
        from build_cinematics import CREATE, LOD, OFFSET
        rows = [{"scene": "x10", "object_index": 1, "lod": "low", "offset": [1.5, -2.0, 0.5], "yaw_offset": 90},
                {"scene": "x10", "object_index": 2, "yaw_offset": -45}]
        compiler = self.create_compiler(rows)
        compiler.create(1); compiler.create(2)
        ops = [(e[1], e[2], e[3]) for e in compiler.events]
        self.assertEqual(ops, [(CREATE, 1, 208), (LOD, 1, 2), (OFFSET, 1, 1), (CREATE, 2, 169), (OFFSET, 2, 1)])
        self.assertEqual((OFFSET, compiler.offset_events), (26, 2))
        first, second = [e for e in compiler.events if e[1] == OFFSET]
        self.assertEqual(first[4:8], (1.5, -2.0, 0.5, __import__("math").radians(90)))
        self.assertEqual(second[4:8], (0.0, 0.0, 0.0, __import__("math").radians(-45)))
        compiler = self.create_compiler([{"scene": "x10", "object_index": 1, "offset": [0, 0, 0], "yaw_offset": 0}])   # zero emits nothing
        compiler.create(1)
        self.assertEqual([e[1] for e in compiler.events], [CREATE])

    def test_hero_is_emitted_after_create_only_when_set(self):
        sys.path.insert(0, str(ROOT / "tools/assets"))
        from build_cinematics import CREATE, HERO
        compiler = self.create_compiler([{"scene": "x10", "object_index": 1, "hero": "on"},
                                         {"scene": "x10", "object_index": 2, "hero": "off"}])
        compiler.create(1); compiler.create(2)
        ops = [(e[1], e[2], e[3]) for e in compiler.events]
        self.assertEqual(ops, [(CREATE, 1, 208), (HERO, 1, 1), (CREATE, 2, 169), (HERO, 2, 2)])
        self.assertEqual((HERO, compiler.hero_events), (36, 2))
        compiler = self.create_compiler([{"scene": "x10", "object_index": 1, "hero": "auto"}])   # the rules: nothing emitted
        compiler.create(1)
        self.assertEqual([e[1] for e in compiler.events], [CREATE])
        self.assertEqual(compiler.hero_events, 0)

    def test_lights_off_is_emitted_after_create_only_when_off(self):
        sys.path.insert(0, str(ROOT / "tools/assets"))
        from build_cinematics import CREATE, HERO, LIGHTS
        compiler = self.create_compiler([{"scene": "x10", "object_index": 1, "hero": "on", "dynamic_lights": "off"},
                                         {"scene": "x10", "object_index": 2, "dynamic_lights": "automatic"}])
        compiler.create(1); compiler.create(2)
        ops = [(e[1], e[2], e[3]) for e in compiler.events]
        self.assertEqual(ops, [(CREATE, 1, 208), (HERO, 1, 1), (LIGHTS, 1, 1), (CREATE, 2, 169)])
        self.assertEqual((LIGHTS, compiler.lights_events), (45, 1))

    def test_lod_is_emitted_after_create_only_when_set(self):
        sys.path.insert(0, str(ROOT / "tools/assets"))
        from build_cinematics import CREATE, LOD, REPRESENTATION
        rows = [{"scene": "x10", "object_index": 1, "representation": "card", "lod": "low"},
                {"scene": "x10", "object_index": 2, "lod": "high"}]
        compiler = self.create_compiler(rows)
        compiler.create(1); compiler.create(2)
        ops = [(e[1], e[2], e[3]) for e in compiler.events]
        self.assertEqual(ops, [(CREATE, 1, 208), (REPRESENTATION, 1, 2), (LOD, 1, 2), (CREATE, 2, 169), (LOD, 2, 1)])
        self.assertEqual((LOD, compiler.lod_events), (21, 2))
        compiler = self.create_compiler([{"scene": "x10", "object_index": 1, "lod": "auto"}])   # Auto emits nothing
        compiler.create(1)
        self.assertEqual([e[1] for e in compiler.events], [CREATE])

    def test_representation_is_emitted_only_when_it_differs_from_the_model_default(self):
        from build_cinematics import CREATE, REPRESENTATION
        rows = [{"scene": "x10", "object_index": 1, "representation": "card"},    # crewman as card: differs from default
                {"scene": "x10", "object_index": 2, "representation": "mesh"}]    # vehicle as model: already the default
        compiler = self.create_compiler(rows)
        compiler.create(1); compiler.create(2)
        ops = [(e[1], e[2], e[3]) for e in compiler.events]
        self.assertEqual(ops, [(CREATE, 1, 208), (REPRESENTATION, 1, 2), (CREATE, 2, 169)])
        self.assertEqual((compiler.representation_events, compiler.representation_suppressed), (1, 1))
        # Model on a non-vehicle is the runtime default too: nothing emitted
        compiler = self.create_compiler([{"scene": "x10", "object_index": 1, "representation": "mesh"}])
        compiler.create(1)
        self.assertEqual([e[1] for e in compiler.events], [CREATE])
        # the legacy stream (used to reproduce older packs) emits for every non-default choice
        compiler = self.create_compiler(rows, redundant=True)
        compiler.create(1); compiler.create(2)
        self.assertEqual([e[1] for e in compiler.events], [CREATE, REPRESENTATION, CREATE, REPRESENTATION])

    def test_card_request_on_a_vehicle_emits_a_card_representation(self):
        sys.path.insert(0, str(ROOT / "tools/assets"))
        from build_cinematics import CREATE, REPRESENTATION
        compiler = self.create_compiler([{"scene": "x10", "object_index": 2, "representation": "card"}])
        compiler.create(2)
        self.assertEqual([(e[1], e[2], e[3]) for e in compiler.events], [(CREATE, 2, 169), (REPRESENTATION, 2, 2)])
        self.assertEqual((compiler.representation_events, compiler.representation_suppressed), (1, 0))

    def test_schema1_source_rows_read_as_default(self):
        from build_cinematics import CREATE
        compiler = self.create_compiler([{"scene": "x10", "object_index": 1, "representation": "source"}])
        compiler.create(1)
        self.assertEqual([e[1] for e in compiler.events], [CREATE])

    def test_pinned_profile_stream_differs_from_legacy_only_by_model_representation_events(self):
        real = ROOT / "assets_build/a10"
        pin = ROOT / "assets_build/cutscene-profile-build.json"
        audio = ROOT / "assets_build/audio/audio_manifest.json"
        needed = ["tags.pak", "tagindex.bin", "models.pak", "models.json", "anims.pak", "campaign/inventory.json",
                  "campaign/scripts.json", "campaign/slice.json"]
        if not pin.exists() or not audio.exists() or any(not (real / n).exists() for n in needed):
            self.skipTest("converted assets, audio manifest or pin snapshot unavailable")
        import json
        with tempfile.TemporaryDirectory() as tmp:
            scratch = Path(tmp) / "a10"       # never the real campaign dir: build_cinematics rewrites its outputs
            for name in needed:
                (scratch / name).parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(real / name, scratch / name)
            out = {}
            for label, flags in (("default", []), ("legacy", ["--emit-redundant-representation"])):
                subprocess.run([sys.executable, str(ROOT / "tools/assets/build_cinematics.py"), "--assets", str(scratch),
                                "--profile", str(pin), *flags], check=True, capture_output=True)
                blob = (scratch / "campaign/cinematics.bin").read_bytes()
                count = struct.unpack_from("<I", blob, 12)[0]
                out[label] = [struct.unpack_from("<4I8f", blob, 24 + 16 * struct.unpack_from("<I", blob, 8)[0] + i * 48) for i in range(count)]
                out[label + "_report"] = json.loads((scratch / "campaign/cinematics_report.json").read_text())
        dropped = [e for e in out["legacy"] if e not in out["default"]]
        # only REPRESENTATION events that repeat the object's default are dropped: Model (1), the default for every model,
        # vehicles included (build_cinematics.py: a profile may name the default explicitly, e.g. a crewman set to Model)
        self.assertTrue(all(e[1] == 18 and e[3] == 1 for e in dropped), dropped[:3])
        self.assertEqual([e for e in out["legacy"] if e in out["default"]], out["default"])
        report = out["default_report"]["cutscene_profile"]
        self.assertEqual(report["representation_events_suppressed_as_default"], len(dropped))
        self.assertEqual(len(out["default"]) + len(dropped), len(out["legacy"]))

    def test_every_source_clip_is_in_resident_model_graph(self):
        import json
        root = ROOT / "assets_build/a10/campaign"
        if not (root / "cinematic_anims.pak").exists():
            self.skipTest("converted cinematic assets unavailable")
        pack = (root / "cinematic_anims.pak").read_bytes()
        graphs = {}
        for i in range(struct.unpack_from("<I", pack, 4)[0]):
            key, offset, size = struct.unpack_from("<3I", pack, 8 + i * 12)
            self.assertLessEqual(offset + size, len(pack))
            self.assertEqual(pack[offset:offset + 4], b"DCN2")
            graphs[key] = struct.unpack_from("<HH", pack, offset + 4)
        timeline = (root / "cinematics.bin").read_bytes()
        counts = []
        for scene in range(3):
            first, count, _, _ = struct.unpack_from("<4I", timeline, 24 + scene * 16)
            actors, recording_tokens, clips = {}, {}, 0
            for i in range(first, first + count):
                _, op, actor, aux, *_ = struct.unpack_from("<4I8f", timeline, 24 + 16 * struct.unpack_from("<I", timeline, 8)[0] + i * 48)
                if op == 3:
                    actors[actor] = aux
                    recording_tokens[actor] = 0
                elif op == 16:
                    recording_tokens[actor] = aux
                elif op == 4:
                    if not aux or recording_tokens.get(actor) == aux:
                        actors.pop(actor, None)
                        recording_tokens.pop(actor, None)
                elif op == 10:
                    actors.clear()
                    recording_tokens.clear()
                elif op == 12 and aux != 0xffffffff and actor in actors:
                    key = (scene << 16) | actors[actor]
                    self.assertIn(key, graphs)
                    self.assertLess(aux, graphs[key][1])
                    clips += 1
            counts.append(clips)
        self.assertTrue(all(c > 0 for c in counts))
        report = json.loads((root / "cinematic_anims.json").read_text())
        bridge = [r for r in report if r["scene"] == 0]
        self.assertTrue(any(r["model"] == 208 and any(c["name"] == "stand_salute" for c in r["clips"]) for r in bridge))
        self.assertTrue(any(r["model"] == 402 and any(c["name"] == "how_did_they" for c in r["clips"]) for r in bridge))

    def test_actual_runtime_synthetic_and_extracted_timelines(self):
        gcc = shutil.which(os.environ.get("CC", "gcc"))
        if not gcc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as tmp:
            tmp = Path(tmp)
            path = tmp / "cinematics.bin"
            path.write_bytes(fixture())
            exe = tmp / "cinematic_test.exe"
            subprocess.run([gcc, "-std=gnu17", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/cinematic_test.c"),
                            str(ROOT / "src/cinematic.c"), str(ROOT / "src/map.c"), "-lm", "-o", str(exe)], check=True)   # cinematic.c samples vehicle paths with SH4ZAM
            subprocess.run([str(exe), str(path)], check=True)
            stalled = bytearray(fixture())
            for scene in range(3):
                struct.pack_into("<I", stalled, 24+scene*16+8, 300)
                struct.pack_into("<I", stalled, 72+(scene*11+10)*48, 240)
            path.write_bytes(stalled)
            subprocess.run([str(exe), str(path), "stall"], check=True)
            path.write_bytes(recording_fixture())
            subprocess.run([str(exe), str(path), "recording"], check=True)
            path.write_bytes(beautify_fixture())
            subprocess.run([str(exe), str(path), "beautify"], check=True)
            path.write_bytes(mixed_fixture())
            subprocess.run([str(exe), str(path), "mixed"], check=True)
            path.write_bytes(held_fixture())
            subprocess.run([str(exe), str(path), "held"], check=True)
            path.write_bytes(reposition_fixture())
            subprocess.run([str(exe), str(path), "reposition"], check=True)
            path.write_bytes(emitter_fixture())
            subprocess.run([str(exe), str(path), "emitter"], check=True)
            for value in (8 | 4, 1024):    # the kind has 3 bits (bit 8 never set) and the flags end at bits 6-9 (#96 template_ord): both are rejected, not read as a flag
                path.write_bytes(emitter_fixture(value))
                subprocess.run([str(exe), str(path), "reject"], check=True)
            path.write_bytes(scale_fixture())
            subprocess.run([str(exe), str(path), "scale"], check=True)
            path.write_bytes(world_fixture())
            subprocess.run([str(exe), str(path), "world"], check=True)
            path.write_bytes(world_fixture(2.0))   # #105: value[4] is 0 or 1
            subprocess.run([str(exe), str(path), "reject"], check=True)
            path.write_bytes(lod_fixture())
            subprocess.run([str(exe), str(path), "lod"], check=True)
            for value in (0, 3):           # OP_LOD aux must be 1 (high) or 2 (low)
                damaged = bytearray(lod_fixture())
                struct.pack_into("<I", damaged, 72 + 2 * 48 + 12, value)
                path.write_bytes(damaged)
                subprocess.run([str(exe), str(path), "reject"], check=True)
            path.write_bytes(hero_fixture())
            subprocess.run([str(exe), str(path), "hero"], check=True)
            for value in (0, 3):           # OP_HERO aux must be 1 (on) or 2 (off)
                damaged = bytearray(hero_fixture())
                struct.pack_into("<I", damaged, 72 + 2 * 48 + 12, value)
                path.write_bytes(damaged)
                subprocess.run([str(exe), str(path), "reject"], check=True)
            path.write_bytes(lights_fixture())
            subprocess.run([str(exe), str(path), "lights"], check=True)
            for value in (0, 2):           # OP_LIGHTS aux must be 1 (off)
                damaged = bytearray(lights_fixture())
                struct.pack_into("<I", damaged, 72 + 2 * 48 + 12, value)
                path.write_bytes(damaged)
                subprocess.run([str(exe), str(path), "reject"], check=True)
            path.write_bytes(hide_fixture())
            subprocess.run([str(exe), str(path), "hide"], check=True)
            for value in (0, 2):           # OP_HIDE aux must be 1
                damaged = bytearray(hide_fixture())
                struct.pack_into("<I", damaged, 72 + 2 * 48 + 12, value)
                path.write_bytes(damaged)
                subprocess.run([str(exe), str(path), "reject"], check=True)
            path.write_bytes(offset_fixture())
            subprocess.run([str(exe), str(path), "offset"], check=True)
            far = bytearray(offset_fixture())              # #288: 500 wu on each axis is accepted (the limit was 100) and reaches the actor whole
            for field, value in ((16, 500.0), (20, -500.0), (24, 250.0)):
                struct.pack_into("<f", far, 72 + 2 * 48 + field, value)
            path.write_bytes(far)
            subprocess.run([str(exe), str(path), "offsetfar"], check=True)
            inf, nan = float("inf"), float("nan")
            for field, value in ((12, 0), (12, 2), (16, 501.0), (20, -501.0), (24, 501.0), (16, inf), (20, nan), (24, -inf), (28, nan), (28, 3.5), (28, -3.5), (8, 65536)):
                damaged = bytearray(offset_fixture())        # OP_OFFSET aux must be 1, each axis within 500 wu and finite, yaw within pi
                struct.pack_into("<f" if isinstance(value, float) else "<I", damaged, 72 + 2 * 48 + field, value)
                path.write_bytes(damaged)
                subprocess.run([str(exe), str(path), "reject"], check=True)
            path.write_bytes(first_person_fixture())
            subprocess.run([str(exe), str(path), "firstperson"], check=True)
            for field, fmt, value in ((8, "<I", 65536), (12, "<I", 48), (16, "<f", 5.5), (16, "<f", -0.1), (32, "<f", 64.0), (32, "<f", -2.0), (32, "<f", 1.5)):
                damaged = bytearray(first_person_fixture())   # FIRST_PERSON: the unit < 65536, the look track a vpath or none, height 0..5 wu, node -1..63
                struct.pack_into(fmt, damaged, 72 + 2 * 48 + field, value)
                path.write_bytes(damaged)
                subprocess.run([str(exe), str(path), "reject"], check=True)
            path.write_bytes(screen_fixture())
            subprocess.run([str(exe), str(path), "screen"], check=True)
            # NEAR: arg / aux 0, distance 0..1; FADE: arg 0..1, ticks <= 32767, colour 0..1; ops past 27 (FOCUS) are refused
            for event, field, value in ((3, 8, 1), (3, 12, 1), (3, 16, 1.5), (3, 16, -0.1), (2, 8, 2), (2, 12, 40000),
                                        (2, 16, 1.5), (5, 24, -0.5), (2, 4, 28)):
                damaged = bytearray(screen_fixture())
                struct.pack_into("<f" if isinstance(value, float) else "<I", damaged, 72 + event * 48 + field, value)
                path.write_bytes(damaged)
                subprocess.run([str(exe), str(path), "reject"], check=True)
            path.write_bytes(screen_fx_fixture())
            subprocess.run([str(exe), str(path), "screenfx"], check=True)
            subprocess.run([str(exe), str(path), "playfx"], check=True)   # #364: the scene hands its filter to play; play's own calls on the game tick
            # SCREEN_FX: arg 0..4 (4 = set_video, its own reject loop below), a start's aux 0..1, set_filter intensities 0..1, additive 1, seconds 0..600, tint 0..1; a stale op past it is refused
            for event, field, value in ((1, 8, 5), (1, 12, 2), (2, 16, 1.5), (2, 32, 0.0), (2, 36, 601.0), (3, 16, -0.5), (5, 20, 2.0)):
                damaged = bytearray(screen_fx_fixture())
                struct.pack_into("<f" if isinstance(value, float) else "<I", damaged, 40 + event * 48 + field, value)
                path.write_bytes(damaged)
                subprocess.run([str(exe), str(path), "reject"], check=True)
            path.write_bytes(video_fx_fixture())
            subprocess.run([str(exe), str(path), "videofx"], check=True)
            # SCREEN_FX arg 4 (set_video): the overbright aux 0..2, the noise 0..1; arg 5 is refused
            for event, field, value in ((3, 12, 3), (3, 16, 1.5), (3, 16, -0.1), (5, 12, 7), (1, 8, 5)):
                damaged = bytearray(video_fx_fixture())
                struct.pack_into("<f" if isinstance(value, float) else "<I", damaged, 40 + event * 48 + field, value)
                path.write_bytes(damaged)
                subprocess.run([str(exe), str(path), "reject"], check=True)
            path.write_bytes(velocity_fixture())
            subprocess.run([str(exe), str(path), "velocity"], check=True)
            path.write_bytes(player_effect_fixture())
            subprocess.run([str(exe), str(path), "playereffect"], check=True)
            path.write_bytes(music_carry_fixture())
            subprocess.run([str(exe), str(path), "musiccarry"], check=True)
            path.write_bytes(anim_blend_fixture())
            subprocess.run([str(exe), str(path), "animblend"], check=True)
            damaged = bytearray(anim_blend_fixture())
            struct.pack_into("<f", damaged, 72 + 2 * 48 + 16 + 12, 2.0)   # ANIMATION value[3] is 0 or 1
            path.write_bytes(damaged)
            subprocess.run([str(exe), str(path), "reject"], check=True)
            for event, field, value in ((1, 8, 1), (1, 12, 2), (4, 8, 1), (4, 12, 3), (1, 4, 34), (5, 8, 65536), (5, 12, 3), (7, 8, 65536), (7, 12, 65536)):   # SHAKE aux 0..1, RUMBLE aux 0..2, arg 0, DEVICE arg < 65536 aux 0..1, MARKER_EFFECT arg and object < 65536, ops past 33 refused
                damaged = bytearray(player_effect_fixture())
                struct.pack_into("<I", damaged, 72 + event * 48 + field, value)
                path.write_bytes(damaged)
                subprocess.run([str(exe), str(path), "reject"], check=True)
            damaged = bytearray(player_effect_fixture())
            struct.pack_into("<f", damaged, 72 + 5 * 48 + 16, 2.0)   # DEVICE: a position past 1
            path.write_bytes(damaged)
            subprocess.run([str(exe), str(path), "reject"], check=True)
            for value in (-1.0, 64.0, 17.5):   # MARKER_EFFECT value[7] is a node index 0..63
                damaged = bytearray(player_effect_fixture())
                struct.pack_into("<f", damaged, 72 + 7 * 48 + 16 + 28, value)
                path.write_bytes(damaged)
                subprocess.run([str(exe), str(path), "reject"], check=True)
            timeline, sidecar = path_fixture()
            path.write_bytes(timeline)
            (tmp / "cinematic_paths.bin").write_bytes(sidecar)
            subprocess.run([str(exe), str(path), "path"], check=True)
            damaged = bytearray(sidecar)
            damaged[-2] = 9            # a clip number past the path's clip count: the whole scene file is refused
            (tmp / "cinematic_paths.bin").write_bytes(bytes(damaged))
            subprocess.run([str(exe), str(path), "reject"], check=True)
            timeline, sidecar = pathz_fixture()   # #288: DCRP v2, the floor track
            path.write_bytes(timeline)
            (tmp / "cinematic_paths.bin").write_bytes(sidecar)
            subprocess.run([str(exe), str(path), "pathz"], check=True)
            (tmp / "cinematic_paths.bin").write_bytes(sidecar[:-28] + struct.pack("<I", 0))   # v2 with no track: refused
            subprocess.run([str(exe), str(path), "reject"], check=True)
            (tmp / "cinematic_paths.bin").write_bytes(sidecar[:-28] + struct.pack("<I", 1) + struct.pack("<I9hxx", 9, *range(9)))   # a track shorter than its path: loads, not used
            subprocess.run([str(exe), str(path), "pathz-ignored"], check=True)
            timeline, sidecar = animpath_fixture()
            path.write_bytes(timeline)
            (tmp / "cinematic_paths.bin").write_bytes(sidecar)
            subprocess.run([str(exe), str(path), "animpath"], check=True)
            loop = [i for i in range(24) if struct.unpack_from("<4I", timeline, 72 + i * 48)[:2] == (55, 12)]
            self.assertEqual(len(loop), 3)   # the same scene three times
            for value in (2.0, -1.0, 0.5):   # ANIMATION value[2] is a flag: 0 or 1 only
                damaged = bytearray(timeline)
                struct.pack_into("<f", damaged, 72 + loop[0] * 48 + 16 + 8, value)
                path.write_bytes(damaged)
                subprocess.run([str(exe), str(path), "reject"], check=True)
            timeline, sidecar = turn_fixture()
            path.write_bytes(timeline)
            subprocess.run([str(exe), str(path), "turn"], check=True)
            damaged = bytearray(timeline)
            struct.pack_into("<f", damaged, 72 + 6 * 48 + 16 + 20, 4.0)   # #144: ANIMATION value[5] is a turn within +-3.5 rad
            path.write_bytes(damaged)
            subprocess.run([str(exe), str(path), "reject"], check=True)
            path.write_bytes(timeline)
            (tmp / "cinematic_paths.bin").unlink()
            # REPRESENTATION validation bounds: aux 1..2 and object < 65536 only (events 2 and 14 are op 18).
            data = mixed_fixture()
            rep = [i for i in range(21) if struct.unpack_from("<4I", data, 72 + i * 48)[1] == 18]
            self.assertTrue(rep)
            for field, value in ((12, 0), (12, 3), (12, 0xFFFFFFFF), (8, 65536)):   # aux, aux, aux, arg
                damaged = bytearray(data)
                struct.pack_into("<I", damaged, 72 + rep[0] * 48 + field, value)
                path.write_bytes(damaged)
                subprocess.run([str(exe), str(path), "reject"], check=True)
            path.write_bytes(data)   # the unmodified pack still loads
            subprocess.run([str(exe), str(path), "mixed"], check=True)
            for offset, value in ((24, 0xFFFFFFFF), (72 + 4, 99), (72 + 16, 0x7FC00000)):
                damaged = bytearray(fixture())
                struct.pack_into("<I", damaged, offset, value)
                path.write_bytes(damaged)
                subprocess.run([str(exe), str(path), "reject"], check=True)
            path.write_bytes(fixture()[:-1])
            subprocess.run([str(exe), str(path), "reject"], check=True)
            real = ROOT / "assets_build/a10/campaign/cinematics.bin"
            if real.exists():
                subprocess.run([str(exe), str(real), "source"], check=True)
                if (real.parent / "cinematic_paths.bin").exists():
                    subprocess.run([str(exe), str(real), "keyes"], check=True)

    def test_scene_tables_agree(self):
        """One scene table per map (campaign_maps CINEMATIC_SCENES): the editor's copies of a10's names, the option checks, LOCKED for a scene with no skip window."""
        sys.path.insert(0, str(ROOT / "tools/assets"))
        sys.path.insert(0, str(ROOT / "tools"))
        import campaign_maps
        import cutscene_profiles as cp
        from mapeditor import formats
        rows = campaign_maps.cinematic_scenes(campaign_maps.load("a10"))
        self.assertEqual(tuple(r[0] for r in rows), cp.SCENES)
        self.assertEqual(cp.SCENES, formats.SCENES)
        self.assertEqual(cp.SCENES[:3], ("x10", "x20", "x30"))   # the testers' a10 scene ids stay 0 / 1 / 2
        self.assertEqual([bool(r[2].get("skippable")) for r in rows], [True, True, True, False])
        with self.assertRaises(ValueError):
            campaign_maps.cinematic_scenes(type("M", (), {"CINEMATIC_SCENES": (("a", "a", {"colour": 1}),)}))
        self.assertEqual(campaign_maps.cinematic_scenes(type("M", (), {"MOVIES": ("x", )})), (("x", "x", {"skippable": True}),))
        self.assertEqual(campaign_maps.cinematic_scenes(type("M", (), {})), ())



class TapeLook(unittest.TestCase):
    """#113: the c10 x50 tape look's tiles are their real size, and the gate never drops the scanlines or the noise."""
    def test_tiles_real_size_and_gate_floor(self):
        src = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8")
        self.assertIn("vfx_noise_tex = pvr_mem_malloc(VFX_NOISE_BYTES);", src)
        self.assertIn("pvr_txr_load(noise, vfx_noise_tex, VFX_NOISE_BYTES);", src)
        self.assertNotIn("pvr_mem_malloc(sizeof(noise))", src)
        self.assertIn("#define SCREEN_FX_GATE_FLOOR 1", src)
        self.assertIn("vfx_level < SCREEN_FX_GATE_FLOOR", src)

if __name__ == "__main__":
    unittest.main()
