"""Offline bake of the VEHICLES of the campaign cutscenes (x10 hangar: the Pelicans, the Warthogs, the Scorpion; the space bombers).

OpenCE plays a recording on a vehicle by feeding the vehicle unit its recorded control every tick (cutscene/recorded_animations.c
recorded_animations_update -> unit_control, units/units.c :11799); the vehicle's own physics (units/vehicles.c vehicle_update) makes the pose.  A recording
holds no position.  This module runs that physics on the PC, once, and keeps the pose per tick:

  human plane  (pelican, fighterbomber)   recorded_paths.py plane_tick / simulate_plane: the port of update_human_plane_physics + physics_update_old that the
                                          a30 Pelican and c_dropship bake already uses (vehicles spec P-C1 appendix).  Ground contact through the real collision BSP.
  human jeep   (warthog)                  the REAL runtime solver src/vehicle.c (vehicles spec D7: update_human_jeep_physics + physics_update_new on mass points,
                                          the P-B2 ground adapter), driven by the recording's controls, built as a host DLL (tests/vehicle_bake_probe.c).
  human tank   (scorpion_cinematic)       the same mass point solver with the tank's vehicle_update rules (vehicles.c :2611 turn is a speed, :1877 treads).

The result is a DCVP v1 path (recorded_paths.encode_path) whose positions are the MODEL ORIGIN, not the centre of mass (header flag PATH_FLAG_ORIGIN): the
cutscene actor is drawn at its model origin, objects.c object_compute_node_matrices = translation(position) * rotation * translation(-center_of_mass).
build_cinematics.py plays them with the PATH6 op (src/cinematic.c).  Nothing here runs on the Dreamcast.
"""
import ctypes
import hashlib
import json
import math
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import export_vehicles as ev  # noqa: E402
import halotags as ht  # noqa: E402
import recorded_paths as rp  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
PATH_FLAG_ORIGIN = 2                       # DCVP header flags bit 1: the positions are model origins (the a30 vehpaths.bin stores centres of mass)
CUTSCENE_VEHICLES = ("vehicles\\pelican\\pelican_astral", "vehicles\\warthog\\warthog", "vehicles\\scorpion\\scorpion_cinematic",
                     "vehicles\\fighterbomber\\fighterbomber")
GROUND_TYPES = {0: "human tank", 1: "human jeep"}
BOUND_POSITION, BOUND_ORIENTATION = 0.25, 3.0      # the bake_chain bounds of the a30 paths: wu and degrees the DCVP codec may lose
STRIDES = (4, 2, 1)                                # the longest stride that keeps the bound (a touchdown or a bump turns a vehicle within a few ticks)
DCCV_MAGIC, DCCV_VERSION = b"DCCV", 1             # campaign/cinematic_vpaths.bin: u32 count, then per path u32 size and the DCVP blob (4-byte aligned)


# ---------------------------------------------------------------------------------------------------------------------------------
# the vehicle data of the cutscene vehicles, straight from the scenario's vehicle palette
# ---------------------------------------------------------------------------------------------------------------------------------
def load_model(map_name="a10", names=CUTSCENE_VEHICLES):
    """-> (model dict in the shape export_vehicles.pack / recorded_paths.plane_model read, {tag path: palette index}).

    The same fields export_vehicles.collect reads, without what needs the animation graphs and seats (the bake never draws, enters or boards): clips -1,
    no seats, no suspension.  Only the palette entries named in `names` are packed; names None: every vehicle of the palette that has physics (another
    map's cutscene vehicles: c10 x50's Pelican)."""
    m = ht.load_map(map_name)
    scn = m.find("scnr")[0].node
    types, physics, points, powered, index = [], [], [], [], {}
    for entry in scn["vehicle palette"]:
        tag = entry["name"].tag
        if (names is not None and tag.path not in names) or tag.path in index:
            continue
        v = tag.node
        if not v["physics"]:
            if names is None:
                continue
            raise ValueError(f"{tag.path}: no physics tag")
        p, pts, pw = ev.physics_of(v["physics"].tag.node)
        vtype = v["vehicle type"]
        vtype = ev.VEHICLE_TYPES.index(vtype) if vtype in ev.VEHICLE_TYPES else int(vtype)
        seat = v["powered seats"][0] if len(v["powered seats"]) else None
        index[tag.path] = len(types)
        types.append({
            "path": tag.path, "vehi_tag": tag.index, "model_tag": v["model"].tag.index, "antr_tag": ev.NONE, "phys_tag": v["physics"].tag.index,
            "coll_tag": ev.NONE, "vehicle_type": vtype, "type_flags": ev.TYPE_PHYS_OLD if p["radius"] > 0 else 0,
            "vehicle_flags": int(v["vehicle flags"]), "unit_flags": int(v["unit flags"]), "max_fwd": v["maximum forward speed"],
            "max_rev": v["maximum reverse speed"], "accel": v["speed acceleration"], "decel": v["speed deceleration"],
            "turn_left": v["maximum left turn"] * ev.DEG, "turn_right": v["maximum right turn"] * ev.DEG, "wheel_circumference": v["wheel circumference"],
            "turn_rate": v["turn rate"] * ev.DEG, "blur_speed": v["blur speed"], "slide_max_left": v["maximum left slide"],
            "slide_max_right": v["maximum right slide"], "slide_accel": v["slide acceleration"], "slide_decel": v["slide deceleration"],
            "flip_min": v["minimum flipping angular velocity"], "flip_max": v["maximum flipping angular velocity"],
            "bounding_radius": v["bounding radius"], "bounding_offset": tuple(v["bounding offset"]), "seat_accel_scale": tuple(v["seat acceleration scale"]),
            "powered_seat_up": seat["driver powerup time"] if seat is not None else 0.0,
            "powered_seat_down": seat["driver powerdown time"] if seat is not None else 0.0,
            "first_point": len(points), "point_count": len(pts), "first_powered": len(powered), "powered_count": len(pw),
            "first_susp": 0, "susp_count": 0, "first_seat": 0, "seat_count": 0, "steering_clip": -1, "ground_speed_clip": -1, "steer_yaw_bound": 0.0,
            "steer_frames": 0, "speed_frames": 0, "marker_engine": -1, "marker_headlight": -1, "marker_taillight": -1, "icon_text": -1,
            "lod_cutoff": (0.0,) * 5})
        physics.append(p)
        points.extend(pts)
        powered.extend(pw)
    missing = [n for n in names or () if n not in index]
    if missing:
        raise ValueError(f"{map_name}: the vehicle palette has no {missing}")
    matg = m.find("matg")[0].node
    materials = [(mat["ground friction scale"], mat["ground friction normal k1 scale"], mat["ground friction normal k0 scale"],
                  mat["ground depth scale"], mat["ground damp fraction scale"]) for mat in matg["materials"]]
    model = {"types": types, "physics": physics, "points": points, "powered": powered, "suspension": [], "seats": [], "placements": [],
             "camera_tracks": [], "materials": materials}
    return model, index


# ---------------------------------------------------------------------------------------------------------------------------------
# the real src/vehicle.c as a host DLL
# ---------------------------------------------------------------------------------------------------------------------------------
class GroundProbe:
    """tests/vehicle_bake_probe.c through ctypes: the runtime mass point solver on a collision BSP (assets_build/<map>/bsp/<name>.dcc)."""
    _libs = {}

    def __init__(self, model, dcc, work=None):
        self.lib = self._library(work)
        self.blob = ev.pack(model)
        self.model = model
        rc = self.lib.vb_open(self.blob, len(self.blob), str(dcc).encode())
        if rc:
            raise RuntimeError(f"vb_open({dcc}) failed with {rc}")

    @classmethod
    def _library(cls, work):
        sources = [ROOT / "tests/vehicle_bake_probe.c", ROOT / "src/vehicle.c", ROOT / "src/vehicle.h", ROOT / "src/collision.c", ROOT / "src/collision.h",
                   ROOT / "src/campaign.h"]
        stamp = hashlib.sha1("".join(f"{p.name}{p.stat().st_mtime_ns}{p.stat().st_size}" for p in sources).encode()).hexdigest()[:10]
        if stamp in cls._libs:
            return cls._libs[stamp]
        work = Path(work or (Path(tempfile.gettempdir()) / "dchalo_vehicle_bake"))
        work.mkdir(parents=True, exist_ok=True)
        dll = work / f"vehicle_bake_{stamp}.dll"
        if not dll.exists():
            cc = shutil.which("gcc")
            if not cc:
                raise RuntimeError("the vehicle bake needs a host gcc (PATH with mingw64/bin)")
            cmd = [cc, "-std=gnu17", "-O2", "-shared", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                   str(ROOT / "tests/vehicle_bake_probe.c"), str(ROOT / "src/collision.c"), "-o", str(dll), "-lm"]
            r = subprocess.run(cmd, capture_output=True, text=True)
            if r.returncode:
                raise RuntimeError(r.stdout + r.stderr)
        lib = ctypes.CDLL(str(dll))
        lib.vb_open.argtypes = [ctypes.c_char_p, ctypes.c_int, ctypes.c_char_p]
        lib.vb_start.argtypes = [ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int]
        lib.vb_tick.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
        lib.vb_floor.argtypes = [ctypes.c_float, ctypes.c_float, ctypes.c_float, ctypes.c_float, ctypes.c_void_p]
        lib.vb_inside.argtypes = [ctypes.c_float, ctypes.c_float, ctypes.c_float]
        cls._libs[stamp] = lib
        return lib

    def start(self, type_index, pos, forward, up, driven=True):
        p, f, u = (np.ascontiguousarray(a, dtype="<f4") for a in (pos, forward, up))
        if self.lib.vb_start(type_index, p.ctypes.data, f.ctypes.data, u.ctypes.data, 1 if driven else 0):
            raise RuntimeError("vb_start refused the type")

    def tick(self, control):
        c = np.array([control.throttle[0], control.throttle[1], *control.facing, float(control.flags), 0.0], dtype="<f4")
        out = np.zeros(24, dtype="<f4")
        self.lib.vb_tick(c.ctypes.data, out.ctypes.data)
        return out.astype(np.float64)

    def floor(self, x, y, z, reach=8.0):
        out = np.zeros(4, dtype="<f4")
        hit = self.lib.vb_floor(x, y, z, reach, out.ctypes.data)
        return (float(out[0]), out[1:].astype(np.float64)) if hit else None

    def inside(self, x, y, z):
        return bool(self.lib.vb_inside(x, y, z))


# ---------------------------------------------------------------------------------------------------------------------------------
# poses
# ---------------------------------------------------------------------------------------------------------------------------------
def flag_axes(position, facing):
    """object_teleport to a cutscene flag (hs_object_orient :960): forward = vector3d_from_euler_angles2d(flag facing), up = cross(normalise(fj, -fi, 0), forward)
    (objects.c :3399).  Returns (position, forward, up) float64."""
    f = np.array(rp.euler_vector(*facing), dtype=np.float64)
    right = np.array([f[1], -f[0], 0.0])
    n = float(np.sqrt(right @ right))
    right = right / n if n >= rp.REAL_EPSILON else np.array([1.0, 0.0, 0.0])
    return np.array(position, dtype=np.float64), f, np.cross(right, f)


def pose_from_axes(com, forward, up, com_offset):
    """-> (model origin, unit quaternion w, i, j, k with w >= 0 of the forward / left / up frame).  origin = com - (forward * c.x + left * c.y + up * c.z)
    with c the physics center_of_mass (objects.c object_compute_node_matrices); left = cross(up, forward)."""
    fwd = np.asarray(forward, dtype=np.float64)
    upv = np.asarray(up, dtype=np.float64)
    left = np.cross(upv, fwd)
    origin = np.asarray(com, dtype=np.float64) - (fwd * com_offset[0] + left * com_offset[1] + upv * com_offset[2])
    q = np.array(rp._matrix_to_quaternion(rp._rotation_rows(fwd, upv), np.float64), dtype=np.float64)
    q /= np.sqrt(q @ q)
    if q[0] < 0:
        q = -q
    return origin, q


def origin_pose(pose, com_offset):
    """A recorded_paths pose (centre of mass, quaternion) -> (model origin, quaternion)."""
    com, q = pose
    frame = rp.quat_frame(q)                 # rows: forward, left, up
    return com - (frame[0] * com_offset[0] + frame[1] * com_offset[1] + frame[2] * com_offset[2]), q


def encode_origin_path(poses, flags=0):
    """poses [(origin, quaternion)] -> (DCVP blob, stride) at the longest stride in STRIDES that keeps the bound; ValueError when none does."""
    worst = None
    for stride in STRIDES:
        if len(poses) < 2:
            raise ValueError("a path needs two poses")
        blob = rp.encode_path(poses, stride, flags | PATH_FLAG_ORIGIN)
        pe, oe, _ = rp.compare(poses, rp.decode_path(blob))
        if pe <= BOUND_POSITION and oe <= BOUND_ORIENTATION:
            return blob, stride
        worst = (stride, pe, oe)
    raise ValueError(f"DCVP loses {worst[1]:.3f} wu / {worst[2]:.2f} deg even at stride {worst[0]}")


# ---------------------------------------------------------------------------------------------------------------------------------
# the bake
# ---------------------------------------------------------------------------------------------------------------------------------
class Baker:
    """Bakes one recording on one vehicle: `kind` is the palette tag path, the start is the cutscene flag the script teleported it to.

    root: assets_build/<map> (bsp/<name>.dcc).  Each (kind, bsp) pair keeps its probe, so the DLL state is loaded once per BSP change."""
    def __init__(self, root, map_name="a10"):
        self.root = Path(root)
        self.model, self.index = load_model(map_name, CUTSCENE_VEHICLES if map_name == "a10" else None)   # a10's own list keeps its bake byte for byte
        self.plane_models = {}
        self.probes = {}

    def com_offset(self, kind):
        return self.model["physics"][self.index[kind]]["com"]

    def vehicle_type(self, kind):
        return self.model["types"][self.index[kind]]["vehicle_type"]

    def kind_of(self, tag_path):
        return tag_path if tag_path in self.index else None

    def probe(self, bsp):
        if bsp not in self.probes:
            self.probes[bsp] = GroundProbe(self.model, self.root / "bsp" / f"{bsp}.dcc")
        return self.probes[bsp]

    def plane_ground(self, bsp):
        return rp.PlaneProbe(self.root / "bsp" / f"{bsp}.dcc").ground if bsp else None

    def bake(self, kind, controls, position, facing, bsp, mode="play", skip=0):
        """-> (blob, poses [(origin, quaternion)], end_state).  position / facing: the flag.  mode "delete" / "play" / "hover": DCVP hold flag only for hover.

        skip: the recording was already running `skip` ticks when the vehicle was teleported (OpenCE keeps the thread: a bomber teleported by a later flight
        script goes on with the controls it had); the bake plays controls[skip:] from the new pose, vehicle_reset having zeroed speed, hover and thrust."""
        controls = controls[skip:]
        t = self.index[kind]
        vtype = self.model["types"][t]["vehicle_type"]
        com = self.model["physics"][t]["com"]
        pos, fwd, up = flag_axes(position, facing)
        if vtype == 3:
            m = self.plane_models.get(kind) or self.plane_models.setdefault(kind, rp.plane_model(self.model, t))
            state = rp.pose_state(tuple(pos), tuple(fwd), np.float64)
            poses, state = rp.simulate_plane(m, controls, state, np.float64, None, None, self.plane_ground(bsp))
            origin = [origin_pose(p, com) for p in poses]
            blob, stride = encode_origin_path(origin, rp.PATH_FLAG_HOLD if mode == "hover" else 0)
            return blob, origin, {"stride": stride, "kind": "plane", "pos": state.pos.copy(), "fwd": state.fwd.copy(), "up": state.up.copy()}
        if vtype == 5 and self.model["physics"][t]["radius"] > 0.0:
            # #367: an alien fighter whose physics radius is > 0 flies OpenCE's update_alien_fighter_physics_old (units/vehicles.c:2404-2405, :1051): the d20 outro's
            # banshee_oldplayback (radius 1). It never reads the turn rate (180 on this tag): the _new first order turn below made it thrash in place, 125 deg off the
            # camera. The a30 lifepod_entry's port of _old (recorded_paths.py pod_tick: thrust / lift, the 4/30 torque, seat power, the antigrav probe on the BSP).
            m = self.plane_models.get(kind) or self.plane_models.setdefault(kind, rp.pod_model(self.model, t))
            tt = self.model["types"][t]
            state = rp.pose_state(tuple(pos), tuple(fwd), np.float64)
            probe = rp.PlaneProbe(self.root / "bsp" / f"{bsp}.dcc") if bsp else None
            poses, state = rp.simulate_pod(m, controls, state, tt["powered_seat_up"], tt["powered_seat_down"], 0, np.float64, None,
                                           probe.ground if probe else None, probe.down if probe else None)
            origin = [origin_pose(p, com) for p in poses]
            blob, stride = encode_origin_path(origin, rp.PATH_FLAG_HOLD if mode == "hover" else 0)
            return blob, origin, {"stride": stride, "kind": "fighter", "pos": state.pos.copy(), "fwd": state.fwd.copy(), "up": state.up.copy()}
        if vtype == 5:   # alien fighter: the Banshee (d20 cinematic_outro, outro_banshee1 / 2). The same first order flight as the AI-flown Banshees (recorded_paths.py fly_controls):
            # the recorded forward throttle and desired facing through the tag's speed seek and turn rate; no ground (a cutscene Banshee flies free).
            m = rp.FighterModel(self.model["types"][t])
            state = rp.flight_state(tuple(pos), tuple(fwd), tuple(up))
            poses, state = rp.fly_controls(m, state, controls)
            origin = [origin_pose(p, com) for p in poses]
            blob, stride = encode_origin_path(origin, rp.PATH_FLAG_HOLD if mode == "hover" else 0)
            return blob, origin, {"stride": stride, "kind": "fighter", "pos": state.pos.copy(), "fwd": state.fwd.copy(), "up": state.up.copy()}
        if vtype not in GROUND_TYPES:
            raise ValueError(f"{kind}: a {ev.VEHICLE_TYPES[vtype]} has no recorded-path solver")
        probe = self.probe(bsp)
        probe.start(t, pos, fwd, up, True)
        rows, origin = [], []
        for c in controls:
            r = probe.tick(c)
            rows.append(r)
            origin.append(pose_from_axes(r[0:3], r[3:6], r[6:9], com))
        blob, stride = encode_origin_path(origin, rp.PATH_FLAG_HOLD if mode == "hover" else 0)
        last = rows[-1]
        return blob, origin, {"stride": stride, "kind": GROUND_TYPES[vtype], "pos": last[0:3], "fwd": last[3:6], "up": last[6:9], "rows": np.array(rows)}


# ---------------------------------------------------------------------------------------------------------------------------------
# campaign/cinematic_vpaths.bin 'DCCV'
# ---------------------------------------------------------------------------------------------------------------------------------
def pack_vpaths(blobs):
    """[DCVP blob] -> bytes: magic, version u32, count u32, then per path size u32 and the blob padded to 4 bytes."""
    out = bytearray(struct.pack("<4sII", DCCV_MAGIC, DCCV_VERSION, len(blobs)))
    for blob in blobs:
        out += struct.pack("<I", len(blob)) + blob + b"\0" * (-len(blob) % 4)
    return bytes(out)


def unpack_vpaths(data):
    magic, version, count = struct.unpack_from("<4sII", data, 0)
    if magic != DCCV_MAGIC or version != DCCV_VERSION:
        raise ValueError("not a DCCV v1 file")
    at, out = 12, []
    for _ in range(count):
        (size,) = struct.unpack_from("<I", data, at)
        at += 4
        if at + size > len(data):
            raise ValueError("DCCV path runs past the end of the file")
        out.append(bytes(data[at:at + size]))
        at += size + (-size % 4)
    if at != len(data):
        raise ValueError("DCCV has trailing bytes")
    return out
