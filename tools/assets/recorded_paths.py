"""Recorded animations of the scenario (cutscene/recorded_animation_playback.c, recorded_animation_initialize.c) decoded into unit controls.

A recording is an initial unit control plus an event stream; each tick of the recording sets the unit's throttle, facing / aiming / looking
vectors, control flags and animation state (recorded_animations.c recorded_animations_update -> unit_control, units.c:11861). The positions a
unit then takes come from its own simulation (units/bipeds.c biped_update_moving); this module decodes the controls and
`simulate_biped` (below) integrates the root motion of the biped's walk clips along them.

Stream (version 4, unit control data version 4):
  initial unit control: byte animation state, byte aiming speed, u16 control flags, u16 weapon index, u16 (skipped), f32 throttle[2], f32 facing[3],
                        f32 aiming[3], f32 looking[3]; then one extra field per further control data version (u32, u16, u16)
  initial direction controllers: facing, aiming, looking, each i16 yaw and i16 pitch (units of pi / 1000 radians)
  events: header byte (bits 0-1 time delta kind: 0 zero, 1 one, 2 a byte follows, 3 a word follows; bits 2-7 the event type), then the data:
    2 animation state (u8), 3 aiming speed (u8), 4 control flags (u16), 5 weapon index (u16), 6 throttle (f32 x2),
    7-14 a vector difference in i8 (yaw, pitch), 15-22 in i16; the type's low three bits say which vectors it moves
    (1 facing, 2 aiming, 4 looking), 1 = end of the stream.
"""
import json
import math
import os
from pathlib import Path
import struct
import sys

EVENT_DATA = (0, 0, 1, 1, 2, 2, 8) + (2,) * 8 + (4,) * 8      # bytes each event type reads after its header (event_data_sizes)
CONTROL_SIZE = {1: 52, 2: 56, 3: 58, 4: 60}   # recorded_animation_unit_control_size by unit control data version
ANGLE = 0.0031415927                            # one controller unit in radians (uncompress_vector_from_controller)


class Controls:
    __slots__ = ("state", "aiming_speed", "flags", "weapon", "throttle", "facing", "aiming", "looking")


def _vector(yaw_units, pitch_units):
    """vector3d_from_euler_angles2d: yaw about up (counter clockwise), pitch positive up."""
    yaw, pitch = yaw_units * ANGLE, pitch_units * ANGLE
    return (math.cos(yaw) * math.cos(pitch), math.sin(yaw) * math.cos(pitch), math.sin(pitch))


def _wrap(value):
    if value > 1000: return value - 1000   # update_controller_*: one wrap, as the source does
    if value < -1000: return value + 1000
    return value


def decode(stream, control_version, length):
    """-> (controls, finished_tick): one Controls per tick of the recording (recorded_animations_update runs once per tick, calling
    recorded_animation_apply_event_stream with the ticks since the start); finished_tick is the tick whose update met the end event
    (None when the stream outlives `length`). Raises ValueError for a stream the source would not play."""
    size = CONTROL_SIZE.get(min(max(control_version, 1), 4))
    if len(stream) < size + 12:
        raise ValueError("recording too short for its unit control")
    state, aiming_speed, flags, weapon, _skip = struct.unpack_from("<BBHHH", stream, 0)
    current = dict(state=state, aiming_speed=aiming_speed, flags=flags, weapon=weapon,
                   throttle=struct.unpack_from("<2f", stream, 8), facing=struct.unpack_from("<3f", stream, 16),
                   aiming=struct.unpack_from("<3f", stream, 28), looking=struct.unpack_from("<3f", stream, 40))
    controllers = [list(struct.unpack_from("<2h", stream, size + 4 * i)) for i in range(3)]   # facing, aiming, looking
    at = size + 12
    ticks = 0
    controls, finished_tick = [], None
    for tick in range(length):
        finished = False
        while True:   # recorded_animation_apply_event_stream
            if at >= len(stream): raise ValueError("damaged recording")
            header = stream[at]
            kind, event = header & 3, header >> 2
            if kind == 0: delta, head = 0, 1
            elif kind == 1: delta, head = 1, 1
            elif kind == 2:
                if at + 2 > len(stream): raise ValueError("damaged recording")
                delta, head = stream[at + 1], 2
            else:
                if at + 3 > len(stream): raise ValueError("damaged recording")
                delta, head = struct.unpack_from("<H", stream, at + 1)[0], 3
            if ticks < delta or event == 1:
                if event == 1 and ticks == delta: finished = True
                break
            at += head
            if event > 22 or at + EVENT_DATA[event] > len(stream):   # the source's event_data_sizes check: a damaged stream stops
                raise ValueError("damaged recording")
            if event == 2: current["state"] = stream[at]; at += 1
            elif event == 3: current["aiming_speed"] = stream[at]; at += 1
            elif event == 4: current["flags"] = struct.unpack_from("<H", stream, at)[0]; at += 2
            elif event == 5: current["weapon"] = struct.unpack_from("<H", stream, at)[0]; at += 2
            elif event == 6: current["throttle"] = struct.unpack_from("<2f", stream, at); at += 8
            elif 7 <= event <= 22:
                wide = event >= 15
                which = (event - (15 if wide else 7)) & 7
                dyaw, dpitch = struct.unpack_from("<2h" if wide else "<2b", stream, at)
                at += 4 if wide else 2
                if which & 1:   # facing
                    controllers[0][0] = _wrap(controllers[0][0] + dyaw); controllers[0][1] += dpitch
                    current["facing"] = _vector(*controllers[0])
                if which & 2:   # aiming: a copy of facing when both move, else its own difference
                    if which & 1: controllers[1] = list(controllers[0]); current["aiming"] = current["facing"]
                    else:
                        controllers[1][0] = _wrap(controllers[1][0] + dyaw); controllers[1][1] += dpitch
                        current["aiming"] = _vector(*controllers[1])
                if which & 4:   # looking: a copy of facing, else of aiming, else its own difference
                    if which & 1: controllers[2] = list(controllers[0]); current["looking"] = current["facing"]
                    elif which & 2: controllers[2] = list(controllers[1]); current["looking"] = current["aiming"]
                    else:
                        controllers[2][0] = _wrap(controllers[2][0] + dyaw); controllers[2][1] += dpitch
                        current["looking"] = _vector(*controllers[2])
            else:
                raise ValueError(f"unknown recording event {event}")
            ticks -= delta
        ticks += 1
        c = Controls()
        c.state, c.aiming_speed, c.flags, c.weapon = current["state"], current["aiming_speed"], current["flags"], current["weapon"]
        c.throttle, c.facing, c.aiming, c.looking = tuple(current["throttle"]), tuple(current["facing"]), tuple(current["aiming"]), tuple(current["looking"])
        controls.append(c)
        if finished:
            finished_tick = tick
            break
    return controls, finished_tick


# ---------------------------------------------------------------------------------------------------------------------------------
# The biped's own simulation under those controls: units/bipeds.c biped_update (4256-4400), biped_update_turning (3240-3532) and
# biped_update_moving (3534-3760), with units/units.c unit_update_animation (10190-10499) and its state rules (7965-8056).
# Per tick: the unit's current clip decides the state it is in; the facing turns (moving: moving_turning_speed per second toward the
# recorded facing, snapping on overshoot; standing: a turn clip when the facing is more than the stationary turning threshold away);
# the throttle picks the move clip; the root motion of the current frame (frame_info dx / dy / dyaw, a displacement per tick in the
# unit's own frame) moves the unit; then the clip advances. Not modelled: the pose blend between states, the ground (the height
# stays), collision, the pose of a unit that is not on the standing seats.
# ---------------------------------------------------------------------------------------------------------------------------------
IDLE, MOVE_FRONT, MOVE_BACK, MOVE_LEFT, MOVE_RIGHT, TURN_LEFT, TURN_RIGHT = range(7)
STATE_CLIP = ("idle", "move-front", "move-back", "move-left", "move-right", "turn-left", "turn-right")
CONTROL_LOOK_DONT_TURN = 1 << 8      # units.h _unit_control_look_dont_turn_bit
CONTROL_EXACT_FACING = 1 << 5
CONTROL_FORCE_ALERT = 1 << 9


class Clip:
    """What the simulation needs of one animation: its frame count, loop frame and frame info rows (dx, dy, dyaw)."""
    def __init__(self, name, frames, loop, rows):
        self.name, self.frames, self.loop, self.rows = name, frames, loop, rows


def frame_info_rows(anim):
    count = {0: 0, 1: 2, 2: 3, 3: 4}[anim.info_type]
    if not count or not anim.info: return [(0.0, 0.0, 0.0)] * anim.frames
    floats = struct.unpack("<%df" % (len(anim.info) // 4), anim.info)
    rows = []
    for i in range(len(floats) // count):
        r = floats[i * count:(i + 1) * count]
        # info_type 1: dx dy; 2: dx dy dyaw; 3: dx dy dz dyaw (animation_frame_info_* in model_animation_definitions.h)
        rows.append((r[0], r[1], r[2] if count == 3 else r[3] if count == 4 else 0.0))
    return rows


def clips_of(animations):
    return {a.name: Clip(a.name, a.frames, a.loop, frame_info_rows(a)) for a in animations}


def find_clip(clips, name):
    """{name: Clip} -> the clip `name`, else a '<name>%N' permutation as src/anim.c find_name_or_permutation picks it (the runtime's
    anim_find_idle rule; bake_impostors.find_name_or_permutation), else None. The captain's graph has only 'stand unarmed idle%1' and
    'alert unarmed idle%1/%2', no plain name. The returned clip keeps its own (graph) name, which anim_find matches exactly."""
    clip = clips.get(name)
    if clip is not None:
        return clip
    from bake_impostors import find_name_or_permutation
    names = list(clips)
    index = find_name_or_permutation(names, name)
    return clips[names[index]] if index >= 0 else None


def _wrap_angle(a):
    return a - 2 * math.pi * math.floor((a + math.pi) / (2 * math.pi))


def simulate_biped(controls, x, y, yaw, clips, label, turn_speed, cosine_threshold, held=0, user=None, user_frame=0, magic_seat=None):
    """-> per tick (x, y, yaw, clip name, frame) of a biped under `controls`, from the pose (x, y, yaw) in the idle clip of its seat.

    clips: {name: Clip} of the unit's graph; label: the weapon type label ("pistol"); turn_speed: biped `moving turning speed`
    (radians per second); cosine_threshold: biped `cosine stationary turning threshold`.
    held: the first `held` ticks the unit is still in a custom (user) animation the recording started under (x10_crew_salute_1/_2: stand_salute,
    then recording_play at once): units.c:8054 unit_animation_state_interruptable refuses every state change out of _unit_state_user_animation,
    so the controls only take effect when the clip ends (units.c:10492 / :10491, the update its frame reaches frame_count - 1). Meanwhile
    biped.state is unknown (bipeds.c:4273-4289), so biped_update_turning neither turns a moving unit nor asks for a turn clip (bipeds.c:3417,
    :3511); the root motion is the user clip's own frame info (bipeds.c:3633, object.animation.state is that clip): `user` (a Clip, None for
    none) from its frame `user_frame`. On the last held tick the unit takes the throttle's state (bipeds.c:3594-3626) at frame 0. These held
    samples carry the seat's idle clip name; the runtime draws the custom animation over them. HYPOTHESIS (unverified): the crew biped has
    neither _biped_turns_without_animating_bit nor a throwing turn (bipeds.c:3418-3420), which would turn it while held.
    magic_seat: the base seat label unit_set_seat gave the unit (units.c:3677); units.c:10316 makes it the desired base seat whatever the controls say (the
    force alert control bit, :10273, still wins), so every clip is of that seat's family; None: the controls decide (stand, or alert with the force alert bit)."""
    def clip_for(seat, state):
        for s in dict.fromkeys((seat, "alert" if seat == "stand" else "stand")):
            clip = find_clip(clips, f"{s} {label} {STATE_CLIP[state]}")
            if clip is not None: return clip
        return None
    out = []
    state, frame = IDLE, 0
    seat = "stand"
    step = turn_speed / 30.0
    for k, c in enumerate(controls):
        seat = "alert" if c.flags & CONTROL_FORCE_ALERT else magic_seat or "stand"
        if k < held:
            idle = clip_for(seat, IDLE)
            if idle is None: return None
            rows = user.rows if user is not None else ()
            dx, dy, dyaw = rows[min(user_frame + k, len(rows) - 1)] if rows else (0.0, 0.0, 0.0)
            out.append((x, y, yaw, idle.name, 0))
            cos_y, sin_y = math.cos(yaw), math.sin(yaw)
            x += cos_y * dx - sin_y * dy
            y += sin_y * dx + cos_y * dy
            if dyaw: yaw = _wrap_angle(yaw + dyaw)
            if k == held - 1:   # the user animation ends: unit_animation_set_state(desired), desired from the throttle only (no turn state)
                thr_x, thr_y = c.throttle
                if abs(thr_x) < 0.1 and abs(thr_y) < 0.1: thr_x = thr_y = 0.0
                state = IDLE
                if thr_x or thr_y:
                    if abs(thr_x) >= abs(thr_y): state = MOVE_FRONT if thr_x >= 0 else MOVE_BACK
                    else: state = MOVE_LEFT if thr_y >= 0 else MOVE_RIGHT
                frame = 0
            continue
        # base seat changes apply when the unit may change clips (unit_update_animation :10186); the clip restarts
        clip = clip_for(seat, state)
        if clip is None: return None
        # --- facing (biped_update_turning)
        fx, fy = math.cos(yaw), math.sin(yaw)
        tx, ty = c.facing[0], c.facing[1]
        length = math.hypot(tx, ty)
        tx, ty = (tx / length, ty / length) if length > 1e-6 else (fx, fy)
        error = tx * fy - ty * fx                   # cross2d(target, forward)
        alignment = tx * fx + ty * fy
        turn_right = error > 0
        if alignment < -0.9:
            if state == TURN_RIGHT: turn_right = True
            elif state == TURN_LEFT: turn_right = False
        desired = IDLE
        moving_now = state in (MOVE_FRONT, MOVE_BACK, MOVE_LEFT, MOVE_RIGHT)
        if moving_now:
            if not c.flags & CONTROL_LOOK_DONT_TURN:
                a = -step if turn_right else step
                fx2, fy2 = fx * math.cos(a) - fy * math.sin(a), fx * math.sin(a) + fy * math.cos(a)
                progress = tx * fy2 - ty * fx2
                if progress < 0 if turn_right else progress > 0:   # overshoot: face the target
                    fx2, fy2 = tx, ty
                yaw = math.atan2(fy2, fx2)
        elif state in (IDLE, TURN_LEFT, TURN_RIGHT):
            threshold = 0.99 if c.flags & CONTROL_EXACT_FACING else cosine_threshold
            if not c.flags & CONTROL_LOOK_DONT_TURN and alignment < threshold:
                desired = TURN_RIGHT if turn_right else TURN_LEFT
        # --- throttle (biped_update_moving)
        thr_x, thr_y = c.throttle
        if abs(thr_x) < 0.1 and abs(thr_y) < 0.1: thr_x = thr_y = 0.0     # biped_update :4297 drops a throttle under 0.1
        if thr_x or thr_y:
            if abs(thr_x) >= abs(thr_y): desired = MOVE_FRONT if thr_x >= 0 else MOVE_BACK
            else: desired = MOVE_LEFT if thr_y >= 0 else MOVE_RIGHT
        # --- root motion of the current frame
        dx, dy, dyaw = clip.rows[min(frame, len(clip.rows) - 1)] if clip.rows else (0.0, 0.0, 0.0)
        cos_y, sin_y = math.cos(yaw), math.sin(yaw)
        out.append((x, y, yaw, clip.name, frame))
        x += cos_y * dx - sin_y * dy
        y += sin_y * dx + cos_y * dy
        if dyaw:
            new_yaw = yaw + dyaw
            if c.flags & CONTROL_EXACT_FACING and state in (TURN_LEFT, TURN_RIGHT):
                before, after = tx * math.sin(yaw) - ty * math.cos(yaw), tx * math.sin(new_yaw) - ty * math.cos(new_yaw)
                if math.cos(yaw - math.atan2(ty, tx)) > 0.5 and before * after <= 0:
                    new_yaw = math.atan2(ty, tx); desired = IDLE; frame = clip.frames   # unit_abort_animation
            yaw = _wrap_angle(new_yaw)
        # --- the clip advances (unit_update_animation): looping states wrap to the loop frame; a finished turn takes the desired state
        frame += 1
        looping = state not in (TURN_LEFT, TURN_RIGHT)
        finished = frame >= clip.frames
        if looping and finished: frame = clip.loop if clip.loop < clip.frames else 0
        interruptable = state not in (TURN_LEFT, TURN_RIGHT) or desired != IDLE
        if desired != state and (interruptable or finished) or (not looping and finished):
            state, frame = desired, 0
    return out


# ---------------------------------------------------------------------------------------------------------------------------------
# VEHICLE RECORDINGS (vehicles spec phase P-C1, docs/plans/vehicles/SPEC.md "P-C1 appendix").
#
# A recording on a vehicle is the same control stream: recorded_animations_update -> unit_control(vehicle) sets throttle, desired facing and
# control flags, and the VEHICLE'S OWN PHYSICS makes the pose (units/vehicles.c vehicle_update). A recording holds no position at all.
# For the plane (Pelican, c_dropship: vehicle type human plane, physics radius 4 > 0) that physics is
#   vehicle_update (:2449) -> update_human_plane_physics (:1492) -> physics_update (physics.c:2232) -> physics_update_old (physics.c:1669)
# and in free flight it is closed form per tick: a magic force and torque from the controls plus the air friction of the mass points.
# What it does NOT have (confirmed, each cited in the SPEC appendix): no powered mass points (so no antigrav probe), no swept collision
# (object_translate, objects.c:3560, just moves the object), no vehicle floor / ceiling in a30 (both 0 on both BSPs). What it has and this
# port leaves out: the ground spring of a mass point whose sphere touches the BSP (compute_ground_plane, physics.c:671) and the water of a
# mass point under media. Both are zero in free flight (a path that nears the ground is a hazard the appendix lists).
#
# `plane_tick` is a literal port of that chain (same operation order; dtype float32 = the engine's `real`, float64 = the offline bake).
# `vehicle_hover` (:371) sets vehicle flag 1; update_human_plane_physics then zeroes the mass points and calls NO physics_update: the
# vehicle stands still on its pose and keeps its velocities. That is `hold()` and `frozen` below.
# SH4ZAM: this is offline PC Python (numpy); the runtime that plays a DCVP path uses shz_vec3_lerp / shz_quat_nlerp (see PATH below).
# ---------------------------------------------------------------------------------------------------------------------------------
import numpy as np

GRAVITY = 0.0035651792            # physics/physics.c:287 global_gravity (wu per tick squared)
CONTROL_CROUCH = 1 << 0           # units.h _unit_control_crouch_modifier_bit
CONTROL_JUMP = 1 << 1             # units.h _unit_control_jump_bit
FRICTION_POINT, FRICTION_FORWARD, FRICTION_LEFT, FRICTION_UP = range(4)
PI = math.pi
REAL_EPSILON = 0.0001             # real_math.h _real_epsilon (normalize3d)


class PlaneModel:
    """What vehicle_update / update_human_plane_physics / physics_update_old read, from assets_build/<map>/vehicles.json (export_vehicles.py).

    max_fwd, max_rev, accel, decel are the physics_variable_speed_parameters at definition+0x2f8 (positive_scale, negative_scale,
    acceleration, deceleration); `reverse_flag` is vehicle flag bit 4 of the definition (Pelican: off)."""
    def __init__(self, vtype, physics, points, powered=None):
        self.max_fwd, self.max_rev, self.accel, self.decel = (vtype[k] for k in ("max_fwd", "max_rev", "accel", "decel"))
        self.reverse_flag = bool(vtype["vehicle_flags"] & (1 << 4))
        self.mass, self.moment, self.radius = physics["mass"], physics["moment_scale"], physics["radius"]
        self.gravity_scale, self.air_friction = physics["gravity_scale"], physics["air_friction"]
        self.ground_friction, self.ground_depth, self.ground_damp = physics["ground_friction"], physics["ground_depth"], physics["ground_damp"]
        self.com = np.array(physics["com"], dtype=np.float64)
        if physics["radius"] <= 0.0:
            raise ValueError("physics radius <= 0 takes physics_update_new (the fighter), not this port")
        self.powered = powered                                                       # P-C5: the antigrav rows of a lifepod (None: a Pelican / c_dropship has none)
        if powered is None and any(p["powered_index"] >= 0 for p in points):
            raise ValueError("a powered mass point (antigrav, thrust, lift) is not modelled: not a Pelican / c_dropship")
        self.p_powered = [p["powered_index"] for p in points]
        self.p_mass = np.array([p["mass"] for p in points], dtype=np.float64)
        self.p_radius = np.array([p["radius"] for p in points], dtype=np.float64)
        self.p_pos = np.array([p["position"] for p in points], dtype=np.float64)
        self.p_fwd = np.array([p["forward"] for p in points], dtype=np.float64)
        self.p_up = np.array([p["up"] for p in points], dtype=np.float64)
        self.p_ftype = [p["friction_type"] for p in points]
        self.p_par = np.array([p["friction_par"] for p in points], dtype=np.float64)
        self.p_perp = np.array([p["friction_perp"] for p in points], dtype=np.float64)


def plane_model(model, type_index):
    """vehicles.json['model'] + palette index -> PlaneModel."""
    t = model["types"][type_index]
    return PlaneModel(t, model["physics"][type_index], model["points"][t["first_point"]:t["first_point"] + t["point_count"]])


class PlaneState:
    """The fields of the vehicle datum the plane solver reads and writes."""
    __slots__ = ("pos", "fwd", "up", "vel", "ang", "speed", "hover", "thrust", "frozen", "desired", "seat")

    def copy(self):
        o = PlaneState()
        for k in self.__slots__:
            v = getattr(self, k)
            setattr(o, k, v.copy() if isinstance(v, np.ndarray) else v)
        return o


def euler_vector(yaw, pitch):
    """vector3d_from_euler_angles2d (the cutscene flag's facing, scenario_cutscene_flag.facing = yaw, pitch)."""
    return (math.cos(yaw) * math.cos(pitch), math.sin(yaw) * math.cos(pitch), math.sin(pitch))


def pose_state(position, forward, dtype=np.float32):
    """The state after object_teleport / object_create: object_reset zeroes both velocities (objects.c:1230), object_set_position takes the
    forward and builds up = cross((fj, -fi, 0) normalised, forward) (objects.c:3543); the vehicle's own speed, hover and thrust start at 0
    and its desired facing is the forward (hs_library_external.c:1024)."""
    s = PlaneState()
    f = np.array(forward, dtype=dtype)
    right = np.array([f[1], -f[0], 0.0], dtype=dtype)
    n = np.sqrt(right @ right)
    right = right / n if n >= REAL_EPSILON else np.array([1, 0, 0], dtype=dtype)
    s.pos, s.fwd, s.up = np.array(position, dtype=dtype), f, np.cross(right, f).astype(dtype)
    s.vel, s.ang = np.zeros(3, dtype=dtype), np.zeros(3, dtype=dtype)
    s.speed = s.hover = s.thrust = s.seat = dtype(0.0)
    s.frozen = False
    s.desired = f.copy()
    return s


def _normalize(v, f):
    """normalize3d (real_math.h:1328): a vector shorter than the epsilon is left alone and reports 0."""
    m = f(np.sqrt(v @ v))
    if REAL_EPSILON > abs(m): return v, f(0.0)
    return v * (f(1.0) / m), m


def _speed_update(speed, m, delta, f):
    """physics_variable_speed_update (physics_variables.c:45)."""
    mag = f(abs(delta)); acc = mag * f(m.accel); dec = mag * f(m.decel)
    if delta > 0:
        if speed <= -dec: speed = speed + dec
        elif speed >= 0: speed = speed + acc
        else: speed = (speed / dec + f(1.0)) * acc
        return min(speed, mag * f(m.max_fwd))
    if delta < 0:
        if speed >= dec: speed = speed - dec
        elif speed <= 0: speed = speed - acc
        else: speed = (speed / dec - f(1.0)) * acc
        return max(-mag * f(m.max_rev), speed)
    return speed


def speed_seek(speed, m, target, f):
    """physics_variable_speed_update_seek with delta 1 (physics_variables.c:85)."""
    if speed > target:
        speed = _speed_update(speed, m, -1.0, f)
        if speed <= target: speed = f(target)
    elif speed < target:
        speed = _speed_update(speed, m, 1.0, f)
        if speed >= target: speed = f(target)
    return speed


def _matrix_to_quaternion(n, f):
    """matrix4x3_rotation_to_quaternion (matrix_math.c:445) of the 3x3 rotation n[row][column] -> (w, i, j, k)."""
    trace = n[0][0] + n[1][1] + n[2][2]
    if trace > 0:
        s = f(np.sqrt(trace + f(1.0)))
        w = f(0.5) * s; s = f(0.5) / s
        return w, (n[2][1] - n[1][2]) * s, (n[0][2] - n[2][0]) * s, (n[1][0] - n[0][1]) * s
    nxt = (1, 2, 0)
    i = 0
    if n[1][1] > n[0][0]: i = 1
    if n[2][2] > n[i][i]: i = 2
    j = nxt[i]; k = nxt[j]
    s = f(np.sqrt(n[i][i] - (n[k][k] + n[j][j]) + f(1.0)))
    q = [f(0.0)] * 3
    q[i] = s * f(0.5)
    if s != 0: s = f(0.5) / s
    q[j] = (n[i][j] + n[j][i]) * s
    q[k] = (n[i][k] + n[k][i]) * s
    return (n[k][j] - n[j][k]) * s, q[0], q[1], q[2]


def _rotation_rows(fwd, up):
    """matrix4x3_rotation_from_vectors: rows forward, left = cross(up, forward), up."""
    return np.array([fwd, np.cross(up, fwd), up])


def _friction(point, force, fwd, up, m, f):
    """friction_evaluate (physics.c:719) for the point's friction type."""
    t = m.p_ftype[point]
    if t == FRICTION_POINT: return force
    axis = fwd if t == FRICTION_FORWARD else np.cross(up, fwd).astype(f) if t == FRICTION_LEFT else up
    par = axis * (force @ axis)                   # component_vectors_from_normal3d
    perp = force - par
    return par * f(m.p_par[point]) + perp * f(m.p_perp[point])


def plane_tick(m, s, c, f=np.float32, trig=None, ground=None):
    """One vehicle_update tick of a human plane under the recorded control `c` (a Controls). Mutates s.

    trig: optional (sin, cos) pair replacing the C library's, to model another trig unit (the SH4 fsca).
    ground: optional callable (points, radii) -> (depth, normal) per mass point (Terrain.ground); None = free flight."""
    sin, cos = trig or (math.sin, math.cos)
    maxf = f(m.max_fwd)
    crouch = bool(c.flags & CONTROL_CROUCH)
    jump = bool(c.flags & CONTROL_JUMP)
    thr_i = f(c.throttle[0])
    reverse = m.reverse_flag and ((thr_i > 0 and s.speed < 0) or (thr_i < 0 and s.speed > 0))
    flag3 = jump or reverse                                                      # vehicles.c:2482
    s.desired = np.array(c.facing, dtype=f)                                       # units.c:11861 unit_control
    s.speed = speed_seek(s.speed, m, f(0.0) if flag3 else thr_i, f)               # :2569 (the slide and turn variables only animate)
    if s.frozen:                                                                  # :1502 hover: mass points zeroed, no physics_update
        return
    seat = f(1.0)                                                                 # seat_power[0]: powerup time 0 -> 1 on the first tick
    throttle = min(max(s.speed, f(0.0)), maxf) / maxf
    throttle = throttle * throttle
    factor = f(0.25) if crouch else (f(1.0) if flag3 else f(0.75))                # :1520
    factor = factor * (f(1.0) - throttle)
    target = factor * seat                                                        # interpolate_scalar(&hover, ., 0.05)
    s.hover = s.hover + min(max(target - s.hover, f(-0.05)), f(0.05))
    s.thrust = throttle * seat
    df = s.desired
    du = np.array([-(df[2] * df[0]), -(df[2] * df[1]), f(1.0) - df[2] * df[2]], dtype=f)
    du, mag = _normalize(du, f)
    if mag == 0: du = np.array([1, 0, 0], dtype=f)
    mass = f(m.mass); g = f(GRAVITY)
    dot = f(s.vel @ s.fwd)
    drive = (s.speed - dot) * s.thrust * mass * f(0.05)
    lift = (f(abs(dot / maxf)) * f(1.05) + s.hover * f(1.3)) * g * mass
    force = s.up * lift + s.fwd * drive
    yaw = (s.vel[1] * df[0] - s.vel[0] * df[1]) * f(PI / 2) / f(abs(m.max_fwd))   # :1573
    sy, cy = f(sin(float(yaw))), f(cos(float(yaw)))
    du = du * cy + np.cross(df, du).astype(f) * sy                                 # yaw_vectors(&desired_up, &desired_forward, ...)
    vehicle_rotation = _rotation_rows(s.fwd, s.up)
    desired_inverse = _rotation_rows(df, du).T                                     # matrix4x3_inverse of a pure rotation
    rotation = desired_inverse @ vehicle_rotation                                  # matrix4x3_multiply(vehicle, inverse(desired))
    w, qi, qj, qk = _matrix_to_quaternion(rotation, f)
    axis = np.array([qi, qj, qk], dtype=f)
    axis, amag = _normalize(axis, f)
    angle = f(2) * f(math.atan2(float(amag), float(w)))                            # quaternion_to_angle_and_vector (real_math.c:2430)
    if angle > PI:
        axis = -axis; angle = f(2 * PI) - angle
    scaled = axis * (angle * f(1.0 / 30))
    scale = f(m.radius) * f(m.radius) * mass * f(0.05)
    torque = (scaled - s.ang) * scale
    force = force * seat; torque = torque * seat                                  # :1608
    _physics_update_old(m, s, force, torque, f, sin, cos, ground)


def pin_fraction(value, begin, end):
    """physics.c:305 pin_fraction."""
    if begin < end:
        return 0.0 if value <= begin else 1.0 if value >= end else (value - begin) / (end - begin)
    return 1.0 if value <= end else 0.0 if value >= begin else (begin - value) / (begin - end)


def _physics_update_old(m, s, magic_force, magic_torque, f, sin, cos, ground=None, down=None):
    """physics_update_old (physics.c:1669) with no water; the ground spring only when `ground` is given. `down` (P-C5, a lifepod's antigrav points, physics.c
    :2050): callable (point, length) -> (hit, fraction of the length, unit plane normal) of the downward probe; the powered points then push with the antigrav of
    their definition scaled by `s.seat` (antigrav_fraction = seat_power[0], the powered rotation stays the identity)."""
    mass = f(m.mass)
    total_force = np.array([0, 0, -m.mass * m.gravity_scale * GRAVITY], dtype=f) + magic_force
    total_torque = magic_torque.copy()
    world = _rotation_rows(s.fwd, s.up)                                            # rows forward, left, up
    local = (m.p_pos - m.com).astype(f)
    pos = local @ world + s.pos                                                    # matrix4x3_transform_point
    nfwd = m.p_fwd.astype(f) @ world
    nup = m.p_up.astype(f) @ world
    radius = pos - s.pos
    velocity = s.vel + np.cross(s.ang, radius).astype(f)
    if ground is not None:
        depths, normals = ground(pos.astype(np.float64), m.p_radius)
    for i in range(len(pos)):
        if ground is not None and depths[i] > 0 and m.ground_depth > 0:            # physics.c:1814
            n = normals[i].astype(f)
            vn = f(velocity[i] @ n)
            gscale = f(-m.p_mass[i] * m.ground_friction)
            magnitude = mass * (f(GRAVITY) / f(m.ground_depth) * f(depths[i]) - vn * f(m.ground_damp))
            rel = velocity[i] - n * vn
            fr = _friction(i, rel * gscale, nfwd[i], nup[i], m, f)
            gf = n * magnitude + fr
            total_force = total_force + gf
            total_torque = total_torque + np.cross(radius[i], gf).astype(f)
        air = velocity[i] * f(-m.p_mass[i] * m.air_friction)                       # physics.c:1969
        air = _friction(i, air, nfwd[i], nup[i], m, f)
        total_force = total_force + air
        total_torque = total_torque + np.cross(radius[i], air).astype(f)
        if down is not None and m.powered is not None and m.p_powered[i] >= 0:      # physics.c:2050 the antigrav bit (flag 6)
            pw = m.powered[m.p_powered[i]]
            if int(pw["flags"]) & 64:
                length = float(m.p_radius[i]) + pw["height"]
                hit, frac, pn = down(pos[i].astype(np.float64), length)
                if hit:
                    height = length * frac - float(m.p_radius[i])
                    alignment = pin_fraction(float(nup[i][2]), pw["k0"], pw["k1"])
                    effect = 1.0 - height / pw["height"] if height > 0.0 else 1.0
                    magnitude = (effect * effect * GRAVITY - float(pn @ velocity[i]) * pw["damp"]) * float(s.seat) * pw["antigrav_strength"] * m.mass * alignment
                    ag = (pn * f(magnitude)).astype(f)
                    total_force = total_force + ag
                    total_torque = total_torque + np.cross(radius[i], ag).astype(f)
    acc = total_force * (f(1.0) / mass) if m.mass != 0 else np.zeros(3, dtype=f)
    ang_acc = np.zeros(3, dtype=f)
    axis, tmag = _normalize(total_torque.copy(), f)
    if tmag != 0:
        inertia = f(0.0)
        for i in range(len(pos)):
            proj = -f(radius[i] @ axis)
            perp = axis * proj + radius[i]
            inertia += (f(perp @ perp) + f(m.p_radius[i]) ** 2 * f(0.4)) * f(m.p_mass[i]) * f(m.moment)
        if inertia != 0: ang_acc = total_torque * (f(1.0) / inertia)
    s.vel = s.vel + acc
    s.ang = s.ang + ang_acc
    s.pos = s.pos + s.vel
    rot_axis, speed = _normalize(s.ang.copy(), f)
    if speed != 0:
        sn, cs = f(sin(float(speed))), f(cos(float(speed)))
        def rotate(v):                                                             # rotate_vector_about_axis (real_math.c:189)
            k = f(rot_axis @ v) * (f(1) - cs)
            cr = np.array([rot_axis[2] * v[1] - v[2] * rot_axis[1], rot_axis[0] * v[2] - v[0] * rot_axis[2],
                           rot_axis[1] * v[0] - v[1] * rot_axis[0]], dtype=f)
            return cs * v + k * rot_axis - sn * cr
        s.fwd = rotate(s.fwd); s.up = rotate(s.up)
        s.fwd, _ = _normalize(s.fwd, f)
        s.up = s.up + (-f(s.up @ s.fwd)) * s.fwd
        s.up, _ = _normalize(s.up, f)


def pose_of(s):
    """(position, unit quaternion w, i, j, k with w >= 0 of the forward / left / up frame) as float64."""
    q = np.array(_matrix_to_quaternion(_rotation_rows(s.fwd.astype(np.float64), s.up.astype(np.float64)), np.float64), dtype=np.float64)
    q /= np.sqrt(q @ q)
    if q[0] < 0: q = -q
    return (s.pos.astype(np.float64).copy(), q)


def simulate_plane(m, controls, state, f=np.float32, trig=None, freeze_at=None, ground=None):
    """-> (poses, state): per tick pose AFTER that tick's update, and the final state. `state` is mutated (copy it to keep the start).

    freeze_at: tick from which vehicle_hover holds the pose (None: never)."""
    poses = []
    for t, c in enumerate(controls):
        if freeze_at is not None and t >= freeze_at: state.frozen = True
        plane_tick(m, state, c, f, trig, ground)
        poses.append(pose_of(state))
    return poses, state


def hold(m, state, last_control, ticks, f=np.float32):
    """The ticks of a vehicle_hover pause between two recordings: the pose, velocities, hover and thrust stand still (the plane's physics is
    skipped, :1502) but vehicle_update still runs the speed seek toward the throttle of the last control (:2569), which stays in the unit."""
    state.frozen = True
    for _ in range(ticks):
        plane_tick(m, state, last_control, f)
    state.frozen = False


# ---------------------------------------------------------------------------------------------------------------------------------
# P-C5: the lifepod_entry (alien fighter, physics radius 1 > 0).  OpenCE trace (read for this phase):
#   units/vehicles.c :2395 update_alien_fighter_physics: radius > 0 -> update_alien_fighter_physics_old (:1051), radius <= 0 -> _new (the Banshee).
#   _old with 2 powered mass points: facing = desired_facing_vector; perpendicular = global up pushed off the facing (fallback +x); speed = forward . velocity;
#   thrust = (vehicle.speed - speed) * mass * 0.05; lift = |speed / max_fwd| * mass * g * 1.05 (g NOT scaled by the physics); force = lift * up + thrust * forward;
#   yaw = (facing.i * v.j - facing.j * v.i) * pi/2 / |max_fwd|, yaw_vectors(perpendicular, facing, sin, cos); the torque is the plane's (quaternion of
#   inverse(desired) * actual, axis * angle) but with the factor 4/30 where the plane has 1/30; both scaled by seat_power[0]; the powered points get
#   antigrav_fraction = seat_power[0] and the identity rotation; physics_update -> physics_update_old (:1669) whose powered branch (:2050) is the antigrav
#   probe: a downward ray of (point radius + antigrav height) from the point, height = length * t - radius, alignment = pin_fraction(point up.k, k0, k1),
#   force = plane normal * ((effect^2 * g - n . v * damp) * antigrav_fraction * strength * mass * alignment), effect = 1 - height / antigrav height (1 when touching).
#   units/units.c :6058 unit_update ramps seat_power[0] by +1 / (powerup * 30) a tick while the unit is actively controlled (a recording thread) and by
#   -1 / (powerdown * 30) otherwise: the lifepod's powerup is 2 s and powerdown 1 s (the plane's is 0).  vehicle_update :2565 speeds as for the plane.
# Not ported (as for the planes): water, object collisions, the swept collision (there is none), the ground spring against walls.  The probe is the collision
# BSP's coll_trace (tests/plane_probe.c pp_down).  A recording_play with no end action (the intro pods) leaves the pod to its physics: the bake appends `tail` ticks
# of the uncontrolled pod (seat power falling, the last desired facing) and the runtime holds the last pose.
# ---------------------------------------------------------------------------------------------------------------------------------
def pod_model(model, type_index):
    """vehicles.json['model'] + palette index -> PlaneModel with its antigrav rows (the lifepod_entry)."""
    t = model["types"][type_index]
    return PlaneModel(t, model["physics"][type_index], model["points"][t["first_point"]:t["first_point"] + t["point_count"]],
                      powered=model["powered"][t["first_powered"]:t["first_powered"] + t["powered_count"]])


def pod_tick(m, s, c, powerup, powerdown, controlled, f=np.float32, trig=None, ground=None, down=None):
    """One vehicle_update tick of a lifepod_entry under the recorded control `c` (a Controls; the last one again for the tail). Mutates s.

    powerup, powerdown: the powered seat times in seconds. controlled: a recording thread is running (the unit is actively controlled)."""
    sin, cos = trig or (math.sin, math.cos)
    maxf = f(m.max_fwd)
    if controlled:                                                                # units.c :6082 / :6097, before vehicle_update in the same tick
        if s.seat != 1: s.seat = min(f(1.0), f(s.seat) + f(1.0 / (powerup * 30.0)))
    elif s.seat != 0:
        s.seat = max(f(0.0), f(s.seat) - f(1.0 / (powerdown * 30.0)))
    flag3 = bool(c.flags & CONTROL_JUMP)
    s.desired = np.array(c.facing, dtype=f)
    s.speed = speed_seek(s.speed, m, f(0.0) if flag3 else f(c.throttle[0]), f)
    df = s.desired
    du = np.array([-(df[2] * df[0]), -(df[2] * df[1]), f(1.0) - df[2] * df[2]], dtype=f)
    du, mag = _normalize(du, f)
    if mag == 0: du = np.array([1, 0, 0], dtype=f)
    mass = f(m.mass); g = f(GRAVITY)
    dot = f(s.vel @ s.fwd)
    thrust = (s.speed - dot) * mass * f(0.05)
    lift = f(abs(dot / maxf)) * mass * g * f(1.05)
    force = s.up * lift + s.fwd * thrust
    yaw = (df[0] * s.vel[1] - df[1] * s.vel[0]) * f(PI / 2) / f(abs(m.max_fwd))
    sy, cy = f(sin(float(yaw))), f(cos(float(yaw)))
    du = du * cy + np.cross(df, du).astype(f) * sy
    desired_inverse = _rotation_rows(df, du).T
    rotation = desired_inverse @ _rotation_rows(s.fwd, s.up)
    w, qi, qj, qk = _matrix_to_quaternion(rotation, f)
    axis, amag = _normalize(np.array([qi, qj, qk], dtype=f), f)
    angle = f(2) * f(math.atan2(float(amag), float(w)))
    if angle > PI:
        axis = -axis; angle = f(2 * PI) - angle
    scaled = axis * (angle * f(4.0 / 30.0))
    scale = f(m.radius) * f(m.radius) * mass * f(0.05)
    torque = (scaled - s.ang) * scale
    _physics_update_old(m, s, force * s.seat, torque * s.seat, f, sin, cos, ground, down)


def simulate_pod(m, controls, state, powerup, powerdown, tail=0, f=np.float32, trig=None, ground=None, down=None):
    """-> (poses, state): the pose after each tick of the recording (controlled) and of `tail` more ticks (uncontrolled, the last control held)."""
    poses = []
    for c in controls:
        pod_tick(m, state, c, powerup, powerdown, True, f, trig, ground, down)
        poses.append(pose_of(state))
    for _ in range(tail):
        pod_tick(m, state, controls[-1], powerup, powerdown, False, f, trig, ground, down)
        poses.append(pose_of(state))
    return poses, state


def orientation_error(qa, qb):
    """Angle in degrees between two unit quaternions."""
    d = min(1.0, abs(float(np.dot(qa, qb))))
    return math.degrees(2.0 * math.acos(d))


def compare(poses_a, poses_b):
    """-> (max position error in wu, max orientation error in degrees, tick of the worst position error)."""
    pe = [float(np.linalg.norm(a[0] - b[0])) for a, b in zip(poses_a, poses_b)]
    oe = [orientation_error(a[1], b[1]) for a, b in zip(poses_a, poses_b)]
    return (max(pe) if pe else 0.0), (max(oe) if oe else 0.0), (int(np.argmax(pe)) if pe else 0)


def fsca_trig(bits=16):
    """sin / cos as the SH4 fsca computes them: the angle is taken in 1/65536 of a turn (HYPOTHESIS: SH4ZAM's shz_sincosf is that
    instruction and the angle rounding is the dominant error), so the angle is rounded to the nearest 2 pi / 65536 first."""
    step = 2.0 * PI / (1 << bits)
    def quant(a): return round(a / step) * step
    return (lambda a: math.sin(quant(a)), lambda a: math.cos(quant(a)))


# ---------------------------------------------------------------------------------------------------------------------------------
# The kinematic path DCVP (phases C2..C4 read it). Little endian.
#   header 32: 'DCVP', version u16 (1), stride u16 (ticks between keys), ticks u32 (poses in the path = recording length),
#              keys u32, flags u32 (bit 0: the last pose is held at the end = play_and_hover; the script, not the path, decides),
#              start x, y, z f32 (the first key's position, world)
#   key 14, `keys` of them: dx, dy, dz i16 (units of 1/128 wu, relative to the previous key's DEQUANTISED position, so the error never
#              accumulates; the first key's delta is 0), w, i, j, k i16 (unit quaternion x 32767, w >= 0, frame forward / left / up)
#   key n is at tick n * stride, the last key is at tick ticks - 1 (its gap may be shorter).
# Runtime: pose(t) = shz_vec3_lerp of the two keys' positions and shz_quat_nlerp of the quaternions (SH4ZAM shz_quat.inl.h:190), then
# forward / up from the quaternion.
# ---------------------------------------------------------------------------------------------------------------------------------
PATH_MAGIC = b"DCVP"
PATH_VERSION = 1
PATH_HEADER = struct.Struct("<4sHHIII3f")
PATH_KEY = struct.Struct("<3h4h")
PATH_POS_UNIT = 1.0 / 128.0
PATH_FLAG_HOLD = 1


def _key_ticks(ticks, stride):
    return list(range(0, ticks - 1, stride)) + [ticks - 1]


def quat_frame(q):
    """The rows (forward, left, up) of the rotation a DCVP quaternion (w, i, j, k) stands for: the standard column-vector matrix of the
    quaternion, n[row][column], which is what matrix4x3_rotation_to_quaternion (matrix_math.c:445) inverts, so row 0 is the object's forward
    and row 2 its up (OpenCE object.forward / object.up)."""
    w, x, y, z = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)],
                     [2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)],
                     [2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)]])


def encode_path(poses, stride, flags=0):
    ticks = len(poses)
    if ticks < 2: raise ValueError("a path needs two poses")
    key_ticks = _key_ticks(ticks, stride)
    out = bytearray(PATH_HEADER.pack(PATH_MAGIC, PATH_VERSION, stride, ticks, len(key_ticks), flags, *[float(x) for x in poses[0][0]]))
    prev = np.array(struct.unpack("<3f", struct.pack("<3f", *[float(x) for x in poses[0][0]])), dtype=np.float64)
    for n, t in enumerate(key_ticks):
        p, q = poses[t]
        d = np.round((p - prev) / PATH_POS_UNIT) if n else np.zeros(3)
        if np.any(np.abs(d) > 32767): raise ValueError("path key moves more than 255 wu: use a shorter stride")
        prev = prev + d * PATH_POS_UNIT
        out += PATH_KEY.pack(*[int(x) for x in d], *[int(x) for x in np.round(q * 32767)])
    return bytes(out)


def decode_path(blob):
    """The reference reader of the runtime: -> list of (position, quaternion) per tick."""
    magic, version, stride, ticks, count, flags, x, y, z = PATH_HEADER.unpack_from(blob, 0)
    if magic != PATH_MAGIC or version != PATH_VERSION: raise ValueError("not a DCVP v1 path")
    if len(blob) != PATH_HEADER.size + count * PATH_KEY.size: raise ValueError("DCVP size does not match its key count")
    keys, prev = [], np.array([x, y, z], dtype=np.float64)
    for n in range(count):
        v = PATH_KEY.unpack_from(blob, PATH_HEADER.size + n * PATH_KEY.size)
        prev = prev + np.array(v[:3], dtype=np.float64) * PATH_POS_UNIT
        q = np.array(v[3:], dtype=np.float64) / 32767.0
        keys.append((prev.copy(), q / np.sqrt(q @ q)))
    key_ticks = _key_ticks(ticks, stride)
    out = []
    for t in range(ticks):
        n = min(t // stride, count - 2)
        t0, t1 = key_ticks[n], key_ticks[n + 1]
        u = (t - t0) / (t1 - t0)
        (p0, q0), (p1, q1) = keys[n], keys[n + 1]
        if np.dot(q0, q1) < 0: q1 = -q1
        q = q0 * (1 - u) + q1 * u
        out.append((p0 * (1 - u) + p1 * u, q / np.sqrt(q @ q)))
    return out


# ---------------------------------------------------------------------------------------------------------------------------------
# Ground contact hazard. The free flight port leaves out the ground spring of physics_update_old (physics.c:1814: a mass point whose
# sphere reaches the BSP, `ground_depth > 0`). `Terrain` casts straight down from a mass point onto the converted RENDER BSP
# (assets_build/<map>/bsp/*.dcb, DCBS). HYPOTHESIS: the render surfaces stand in for the collision BSP (they come from the same structure
# bsp tag; breakable surfaces, weak surfaces and the collision-only extras are not told apart). The margin is vertical, so it is a
# conservative (too small) stand-in for the point to plane distance of compute_ground_plane.
# ---------------------------------------------------------------------------------------------------------------------------------
def mass_point_world(m, s):
    """World positions of the mass points of a plane state (physics.c:1767, transform_point by the forward / left / up frame)."""
    world = _rotation_rows(s.fwd.astype(np.float64), s.up.astype(np.float64))
    return (m.p_pos - m.com) @ world + s.pos.astype(np.float64)


class Terrain:
    def __init__(self, bsp_dir, cell=8.0):
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        from convert_bsp import strip_triangles
        tris = []
        for path in sorted(Path(bsp_dir).glob("*.dcb")):
            d = path.read_bytes()
            if d[:4] != b"DCBS": raise ValueError(f"{path}: not a DCBS file")
            version = struct.unpack_from("<I", d, 4)[0]
            counts = struct.unpack_from("<7I", d, 8)
            offs = struct.unpack_from("<7I", d, 64)
            nm, nc, nch, nv, ni = counts[:5]
            chunks = [struct.unpack_from("<HHIIII6f", d, offs[2] + i * 48) for i in range(nch)]
            verts = np.frombuffer(d, dtype="<f4", count=nv * 8, offset=offs[3]).reshape(-1, 8)
            idx = np.frombuffer(d, dtype="<u2", count=ni, offset=offs[4])
            for c in chunks:
                fi, ic, fv, vc = c[2:6]
                t = strip_triangles(idx[fi:fi + ic]) if version >= 4 else idx[fi:fi + ic].reshape(-1, 3).astype(int)
                if len(t):
                    tris.append(verts[fv:fv + vc, :3].astype(np.float64)[np.array(t)])
        self.tris = np.concatenate(tris)
        self.cell = cell
        self.grid = {}
        lo = self.tris.min(axis=1)[:, :2]; hi = self.tris.max(axis=1)[:, :2]
        for n in range(len(self.tris)):
            for gx in range(int(lo[n, 0] // cell), int(hi[n, 0] // cell) + 1):
                for gy in range(int(lo[n, 1] // cell), int(hi[n, 1] // cell) + 1):
                    self.grid.setdefault((gx, gy), []).append(n)
        self.grid = {k: np.array(v) for k, v in self.grid.items()}

    def surface_below(self, x, y, z, reach=0.0):
        """(height, unit normal pointing up) of the highest triangle over (x, y) whose height is at most z + reach, or None."""
        cand = self.grid.get((int(x // self.cell), int(y // self.cell)))
        if cand is None: return None
        t = self.tris[cand]
        ax, ay = t[:, 0, 0], t[:, 0, 1]
        e1x, e1y = t[:, 1, 0] - ax, t[:, 1, 1] - ay
        e2x, e2y = t[:, 2, 0] - ax, t[:, 2, 1] - ay
        det = e1x * e2y - e1y * e2x
        ok = np.abs(det) > 1e-9
        dx, dy = x - ax, y - ay
        with np.errstate(divide="ignore", invalid="ignore"):
            u = (dx * e2y - dy * e2x) / det
            v = (e1x * dy - e1y * dx) / det
            h = t[:, 0, 2] + u * (t[:, 1, 2] - t[:, 0, 2]) + v * (t[:, 2, 2] - t[:, 0, 2])
            inside = ok & (u >= -1e-6) & (v >= -1e-6) & (u + v <= 1 + 1e-6) & (h <= z + reach + 1e-6)
        if not inside.any(): return None
        k = np.flatnonzero(inside)[int(np.argmax(h[inside]))]
        n = np.cross(t[k, 1] - t[k, 0], t[k, 2] - t[k, 0])
        n /= np.sqrt(n @ n)
        if n[2] < 0: n = -n
        return float(h[k]), n

    def height_below(self, x, y, z):
        """Highest surface height at (x, y) that is at or below z, or None."""
        hit = self.surface_below(x, y, z)
        return None if hit is None else hit[0]

    def nearest(self, p, reach):
        """-> (distance, unit normal from the surface toward p) of the nearest triangle within `reach` of p, or None. Exact point to triangle
        distance (plane distance when the projection falls inside, else the nearest edge)."""
        cx0, cx1 = int((p[0] - reach) // self.cell), int((p[0] + reach) // self.cell)
        cy0, cy1 = int((p[1] - reach) // self.cell), int((p[1] + reach) // self.cell)
        cand = [self.grid[(gx, gy)] for gx in range(cx0, cx1 + 1) for gy in range(cy0, cy1 + 1) if (gx, gy) in self.grid]
        if not cand: return None
        t = self.tris[np.unique(np.concatenate(cand))]
        keep = (t[:, :, 2].min(axis=1) - reach <= p[2]) & (t[:, :, 2].max(axis=1) + reach >= p[2])
        t = t[keep]
        if not len(t): return None
        a, b, c = t[:, 0], t[:, 1], t[:, 2]
        n = np.cross(b - a, c - a)
        ln = np.sqrt((n * n).sum(axis=1))
        good = ln > 1e-12
        t, a, b, c, n, ln = t[good], a[good], b[good], c[good], n[good], ln[good]
        if not len(t): return None
        n = n / ln[:, None]
        dp = ((p - a) * n).sum(axis=1)
        q = p - dp[:, None] * n
        def same_side(u, v, w):
            return (np.cross(v - u, q - u) * n).sum(axis=1) >= -1e-9
        inside = same_side(a, b, c) & same_side(b, c, a) & same_side(c, a, b)
        best_d = np.where(inside, np.abs(dp), np.inf)
        best_q = np.where(inside[:, None], q, 0.0)
        for u, v in ((a, b), (b, c), (c, a)):
            e = v - u
            tt = np.clip(((p - u) * e).sum(axis=1) / np.maximum((e * e).sum(axis=1), 1e-18), 0.0, 1.0)
            cp = u + tt[:, None] * e
            d = np.sqrt(((p - cp) ** 2).sum(axis=1))
            better = d < best_d
            best_d = np.where(better, d, best_d)
            best_q = np.where(better[:, None], cp, best_q)
        k = int(np.argmin(best_d))
        if best_d[k] > reach: return None
        direction = p - best_q[k]
        mag = float(np.sqrt(direction @ direction))
        normal = direction / mag if mag > 1e-6 else (n[k] if dp[k] >= 0 else -n[k])
        return float(best_d[k]), normal

    def ground(self, points, radii):
        """-> (depth, normal) per mass point, the shape physics_update_old wants: depth = radius - distance to the nearest surface
        (compute_ground_plane, physics.c:671; mass_point->ground_depth, > 0 only in contact), normal pointing from the surface to the point.
        Render BSP stand-in for collision_get_features_in_sphere (see the HYPOTHESIS above)."""
        depth = np.full(len(points), -1.0)
        normal = np.tile(np.array([0.0, 0.0, 1.0]), (len(points), 1))
        for i, (p, r) in enumerate(zip(points, radii)):
            hit = self.nearest(p, r)
            if hit is not None:
                depth[i], normal[i] = r - hit[0], hit[1]
        return depth, normal


def ground_margin(m, terrain, s, reach=30.0):
    """Smallest (distance to the nearest render BSP surface - sphere radius) over the mass points, looked up within `reach`; None when
    nothing is that near. <= 0 means a mass point sphere reaches the surface (a ground spring would act)."""
    best = None
    for p, r in zip(mass_point_world(m, s), m.p_radius):
        hit = terrain.nearest(p, reach)
        if hit is None: continue
        margin = hit[0] - r
        best = margin if best is None else min(best, margin)
    return best


# ---------------------------------------------------------------------------------------------------------------------------------
# The REAL runtime collision BSP (bsp/<name>.dcc, the file src/collision.c loads) through tests/plane_probe.c built as a host DLL.
# `ground` is the project's own ground adapter (src/vehicle.c ground_probe, spec D7 adaptation 3): the contact a ported solver sees.
# `clearance` is the distance to the nearest surface; a mass point sphere of radius r touches the level when it is <= r.
# The render BSP above is NOT a substitute: it holds surfaces a Pelican flies through (its recorded flights cross them).
# ---------------------------------------------------------------------------------------------------------------------------------
def probe_sources_hash(sources):
    """A short hash of the probe DLL's sources: a changed source gets a new DLL name, so a DLL that
    another map job has loaded is never rebuilt in place (#624)."""
    import hashlib
    h = hashlib.sha256()
    for p in sources:
        h.update(Path(p).read_bytes())
    return h.hexdigest()[:12]


def probe_publish(own, dll):
    """Move this process's build into place; when another job won the race, its DLL is the same
    build, so ours is left and the published one is loaded."""
    try:
        os.replace(own, dll)
    except PermissionError:
        return dll if dll.exists() else own
    return dll


class PlaneProbe:
    _lib = None

    def __init__(self, dcc, work=None):
        import ctypes, shutil, subprocess, tempfile
        if PlaneProbe._lib is None:
            root = Path(__file__).resolve().parents[2]
            work = Path(work or (Path(tempfile.gettempdir()) / "dchalo_plane_probe"))   # a loaded DLL cannot be deleted on Windows: keep one
            work.mkdir(parents=True, exist_ok=True)
            sources = [root / "tests/plane_probe.c", root / "src/collision.c", root / "src/collision.h"]
            dll = work / f"plane_probe-{probe_sources_hash(sources)}.dll"
            if not dll.exists():
                # This process's own build: no map job writes a file another job has loaded.
                own = work / f"{dll.stem}.{os.getpid()}.dll"
                if not shutil.which("gcc"):
                    raise RuntimeError("the plane probe needs a host gcc (MinGW first on PATH: C:/msys64/mingw64/bin, tests/plane_probe.c is built as a DLL)")
                cmd = [shutil.which("gcc"), "-std=gnu17", "-O2", "-shared", "-Dmemalign(a,n)=malloc(n)", "-I", str(root / "src"),
                       "-I", str(root / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(root / "tests/plane_probe.c"), str(root / "src/collision.c"),
                       "-o", str(own), "-lm"]
                r = subprocess.run(cmd, capture_output=True, text=True)
                if r.returncode: raise RuntimeError(r.stdout + r.stderr)
                dll = probe_publish(own, dll)
            lib = ctypes.CDLL(str(dll))
            lib.pp_load.argtypes = [ctypes.c_char_p]
            lib.pp_ground.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int, ctypes.c_void_p]
            lib.pp_clearance.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_void_p]
            lib.pp_down.argtypes = [ctypes.c_void_p, ctypes.c_float, ctypes.c_void_p]
            PlaneProbe._lib = lib
        if PlaneProbe._lib.pp_load(str(dcc).encode()) != 0:
            raise RuntimeError(f"cannot load {dcc}")
        self.dcc = str(dcc)

    def ground(self, points, radii):
        """-> (depth, normal) per mass point; depth <= 0 where the adapter reports no contact."""
        p = np.ascontiguousarray(points, dtype="<f4").reshape(-1, 3)
        r = np.ascontiguousarray(radii, dtype="<f4")
        out = np.zeros((len(p), 5), dtype="<f4")
        PlaneProbe._lib.pp_ground(p.ctypes.data, r.ctypes.data, len(p), out.ctypes.data)
        depth = np.where(out[:, 0] > 0, out[:, 1], -1.0).astype(np.float64)
        return depth, out[:, 2:5].astype(np.float64)

    def down(self, point, length):
        """P-C5: the antigrav probe, one ray straight down of `length` from `point` through coll_trace -> (hit, fraction, unit normal facing the ray's origin)."""
        p = np.ascontiguousarray(point, dtype="<f4").reshape(3)
        out = np.zeros(5, dtype="<f4")
        PlaneProbe._lib.pp_down(p.ctypes.data, float(length), out.ctypes.data)
        return bool(out[0]), float(out[1]), out[2:5].astype(np.float64)

    def clearance(self, points):
        p = np.ascontiguousarray(points, dtype="<f4").reshape(-1, 3)
        out = np.zeros(len(p), dtype="<f4")
        PlaneProbe._lib.pp_clearance(p.ctypes.data, len(p), out.ctypes.data)
        return out.astype(np.float64)


# ---------------------------------------------------------------------------------------------------------------------------------
# The a30 plane chains (vehicles spec P-C1 appendix). Source: the decoded a30 scripts (hsc_census.py --dump): every Pelican / c_dropship is
# `object_create`d, `object_teleport`ed to a cutscene flag (or `vehicle_hover true`d on it), then plays its recordings in order, each one after
# `vehicle_hover false`; `hover` = recording_play_and_hover (the pose is held at the end), `delete` = recording_play_and_delete.
# One chain per object name; scripts that repeat a chain (fort_cship and pipe_cship in two waves, foehammer_* in the build / extraction
# scripts) start from the same flag, so they share the paths. Recording 15 (back_cship_exit) is used by BOTH pass_cship and back_cship: a path
# belongs to (object, recording), never to the recording alone, because the recorded facing is absolute and the start pose differs.
# ---------------------------------------------------------------------------------------------------------------------------------
A30_PLANE_CHAINS = {
    # object name: (vehicle tag name = last part of the palette path, cutscene flag index, ((recording index, mode), ...))
    "foehammer_first": ("pelican", 12, ((51, "hover"), (52, "hover"), (53, "delete"))),
    "foehammer_rubble": ("pelican", 3, ((0, "hover"), (1, "delete"))),
    "foehammer_cliff": ("pelican", 5, ((5, "hover"), (6, "delete"))),
    "foehammer_river": ("pelican", 22, ((48, "hover"), (62, "delete"))),
    "lz_cship": ("c_dropship", 13, ((21, "hover"), (23, "hover"), (24, "delete"))),
    "pass_cship": ("c_dropship", 14, ((15, "delete"),)),
    "fort_cship": ("c_dropship", 0, ((27, "hover"), (28, "hover"), (29, "delete"))),
    "pipe_cship": ("c_dropship", 15, ((30, "hover"), (31, "hover"), (32, "delete"))),
    "back_cship": ("c_dropship", 1, ((13, "hover"), (14, "hover"), (15, "delete"))),
    "rubble_rock_cship": ("c_dropship", 2, ((33, "hover"), (34, "hover"), (35, "delete"))),
    "rubble_middle_cship": ("c_dropship", 17, ((36, "hover"), (37, "hover"), (38, "delete"))),
    "rubble_boat_cship": ("c_dropship", 16, ((39, "hover"), (40, "hover"), (41, "delete"))),
    "river_boat_cship": ("c_dropship", 18, ((42, "hover"), (43, "hover"), (44, "delete"))),
    "midcliff_cship_1": ("c_dropship", 47, ((57, "delete"),)),
    "midcliff_cship_2": ("c_dropship", 48, ((56, "delete"),)),
    "midrubble_cship_1": ("c_dropship", 50, ((59, "delete"),)),
    "midriver_cship_1": ("c_dropship", 49, ((58, "delete"),)),
}
# J1 (a50 bring-up): the a50 plane chains, decoded the same way (hsc_census.py --map a50 --dump <script>). Unlike a30, one object plays several chains from different flags
# (insertion_pelican is created again by every pelican script), so the key is "<object name>#<script>" (the part before '#' is the scenario object, the recordings are
# distinct per script, so (object, recording) still names one path). `flag` is a cutscene flag index, or ("placement", object name) for a ship that is not teleported
# (hangar_dropship_b hovers where the scenario placed it). "hover" also covers the `recording_play` that the script follows with vehicle_hover true inside the last 60 ticks of the
# recording (pelican_area5_*, pelican_hangar_*, cutscene_insertion): the pose is held at the end, as for recording_play_and_hover.
A50_PLANE_CHAINS = {
    "insertion_pelican#cutscene_insertion": ("pelican", 9, ((0, "hover"), (1, "delete"))),
    "insertion_pelican#pelican_area4_a": ("pelican", 32, ((10, "hover"), (11, "delete"))),
    "insertion_pelican#pelican_area4_b": ("pelican", 33, ((12, "hover"), (13, "delete"))),
    "insertion_pelican#pelican_area5_a": ("pelican", 43, ((21, "hover"), (3, "delete"))),
    "insertion_pelican#pelican_area5_b": ("pelican", 35, ((16, "hover"), (17, "delete"))),
    "insertion_pelican#pelican_hangar_a": ("pelican", 24, ((5, "hover"), (6, "delete"))),
    "insertion_pelican#pelican_hangar_b": ("pelican", 27, ((8, "hover"), (9, "delete"))),
    "c_dropship_a#c_dropship_area4": ("c_dropship", 34, ((14, "hover"), (15, "delete"))),
    "c_dropship_a#c_dropship_area5": ("c_dropship", 38, ((19, "hover"), (20, "delete"))),
    "hangar_dropship_b#hangar_dropship_b": ("c_dropship", ("placement", "hangar_dropship_b"), ((7, "delete"),)),
}
# K2 (b30 ships): the b30 plane chains, decoded the same way (hsc_census.py --map b30 --dump <script>). Key "<object name>#<script>[ variant]": one object can play several
# chains and the shaft A entrance dropship picks one of two exits, so a chain key may carry a suffix after the script name (the part before '#' is the scenario object).
# `flag` is a cutscene flag index. Every ship is `object_create`d and `object_teleport`ed to its flag, then plays its recordings in order, each one after `vehicle_hover false`.
#   cutscene_insertion      insertion_pelican_1 flag 4:  rec 15 recording_play_and_hover, (the cinematic), rec 18 recording_play_and_delete (after vehicle_hover false)
#                           insertion_pelican_2 flag 5:  rec 16 _and_hover, rec 17 _and_delete
#   mission_beach_lz        hog_pelican flag 23:         rec 28 _and_hover (carries the jeep in its cargo seat), rec 29 _and_delete
#   obj_shafta_goal         extraction_pelican flag 10:  rec 19 _and_hover; the player boards; cutscene_extraction_exit (inlined) vehicle_hover false, rec 20 recording_play (no end action:
#                           the thread ends and OpenCE leaves the Pelican to its physics, recorded_animations.c :361-366; the port holds the last pose, RECORDING_PLAY_ENDS_IN_HOVER);
#                           extraction_pelican_2 flag 21: rec 22 recording_play (the same)
#   flavor_lid_cship        lid_cship flag 2: hover until the player is at valley_mouth, rec 9 _and_delete
#   flavor_shafta_inv_cship shafta_inv_cship flag 22: hover until the player is at shaftA_entrance, rec 33 _and_delete
#   flavor_shafta_entrance_cship  shafta_cship flag 24: hover until the player is at beach_3 or beach_5, then rec 27 (beach_5), rec 26 (beach_3 and the default branch), all _and_delete
B30_PLANE_CHAINS = {
    "insertion_pelican_1#cutscene_insertion": ("pelican", 4, ((15, "hover"), (18, "delete"))),
    "insertion_pelican_2#cutscene_insertion": ("pelican", 5, ((16, "hover"), (17, "delete"))),
    "hog_pelican#mission_beach_lz": ("pelican", 23, ((28, "hover"), (29, "delete"))),
    "extraction_pelican#obj_shafta_goal": ("pelican", 10, ((19, "hover"), (20, "hover"))),
    "extraction_pelican_2#obj_shafta_goal": ("pelican", 21, ((22, "hover"),)),
    "lid_cship#flavor_lid_cship": ("c_dropship", 2, ((9, "delete"),)),
    "shafta_inv_cship#flavor_shafta_inv_cship": ("c_dropship", 22, ((33, "delete"),)),
    "shafta_cship#flavor_shafta_entrance_cship beach_5": ("c_dropship", 24, ((27, "delete"),)),
    "shafta_cship#flavor_shafta_entrance_cship beach_3": ("c_dropship", 24, ((26, "delete"),)),
}
# 9c P5a: b40, traced from the decoded scripts (2026-10-25): each ship is created, object_teleported to a cutscene flag, then plays its recordings (plain recording_play ends in a
# hold, the module's RECORDING_PLAY_ENDS_IN_HOVER). pelican / pelican_up: insertion_pelican flag 63, rec 19 (play), then rec 20 (and_delete; cutscene_insertion_b plays the same 20);
# cinematic_ext_a_pelican: pelican_a flag 11, rec 0 (play), rec 1 (and_delete); c_dropship_b is flown by three scripts from three flags.
B40_PLANE_CHAINS = {
    "insertion_pelican#pelican": ("pelican", 63, ((19, "hover"), (20, "delete"))),
    "pelican_a#cinematic_ext_a_pelican": ("pelican", 11, ((0, "hover"), (1, "delete"))),
    "c_dropship_b#ext_b_a_dropship_a": ("c_dropship", 50, ((11, "hover"), (12, "delete"))),
    "c_dropship_b#ext_b_b_dropship_a": ("c_dropship", 53, ((14, "hover"), (15, "delete"))),
    "c_dropship_b#ext_b_b_dropship_b": ("c_dropship", 54, ((16, "delete"),)),
}
# c10 (2026-10-30), traced from `insertion` (hsc_census.py --map c10 --dump insertion): insertion_pelican is created, object_teleported to cutscene flag 19 (insertion_flag), the players are put
# in its p-riderlf / p-riderrf seats, recording 1 plays and hovers (the cinematic ride), then after the conversation recording 0 plays and the ship is deleted (it flies off).
C10_PLANE_CHAINS = {
    "insertion_pelican#insertion": ("pelican", 19, ((1, "hover"), (0, "delete"))),
}
D20_PLANE_CHAINS = {
    # enc5_7_dropship_delivery (object_teleport to flag 11, recording_play of recording 1, destroyed after recording_time, so the plain recording_play ends in a hold); outro_dropship (flag 15, recording_play_and_hover of recording 7)
    "enc5_7_dropship": ("c_dropship", 11, ((1, "hover"),)),
    "outro_dropship": ("c_dropship", 15, ((7, "hover"),)),
}
# d40 (#355, 2026-11-14): the two ships the scripts fly in gameplay. enc6_5_6 -> enc6_5_dropship: object_create, object_teleport to cutscene flag 44, recording_play (unit) of
# recording 0 (449 ticks), sleep recording_time, vehicle_hover true, object_set_ranged_attack_inhibited false; trench_pelican_thread -> trench_attack_pelican: object_create,
# object_teleport to flag 331, recording_play of recording 8 (v_rec_trench_pelican_crash, 924 ticks), effects at flags 334..336, object_destroy 15 ticks after recording_time.
# Both are plain recording_play (no end action, recorded_animations.c:633): the module's RECORDING_PLAY_ENDS_IN_HOVER holds the last pose. Before the fix c_dropship and
# pelican_crashing were not in d40's SIMULATED_VEHICLES, so every op of both was skipped: no ship, the trench crash never flew.
D40_PLANE_CHAINS = {
    "enc6_5_dropship": ("c_dropship", 44, ((0, "hover"),)),
    "v_trench_pelican": ("pelican_crashing", 331, ((8, "hover"),)),
}
PATH_STRIDE = 4                  # ticks between keys, chosen in the appendix (stride sweep)
HOLD_TICKS = 60                  # the pause between two recordings of a chain (vehicle_hover false then the next play): no effect, measured 0 wu


def bake_chain(m, state, controls_list, modes, stride=PATH_STRIDE, ground=None, f=np.float64):
    """-> [(blob, poses)] one DCVP per recording of a chain. The vehicle state carries from one recording to the next through a hover pause
    (velocities, hover and thrust stand still). `modes` per recording: "hover" sets PATH_FLAG_HOLD. Raises when a path breaks the bounds."""
    out = []
    for k, controls in enumerate(controls_list):
        if k:
            hold(m, state, controls_list[k - 1][-1], HOLD_TICKS, f)
        poses, state = simulate_plane(m, controls, state, f, None, None, ground)
        blob = encode_path(poses, stride, PATH_FLAG_HOLD if modes[k] == "hover" else 0)
        pe, oe, _ = compare(poses, decode_path(blob))
        if pe > 0.25 or oe > 3.0:
            raise ValueError(f"DCVP stride {stride} loses {pe:.3f} wu / {oe:.2f} deg: use a shorter stride for this path")
        out.append((blob, poses))
    return out


def bake_a30_planes(root, stride=PATH_STRIDE, ground=True, dtype=np.float64, work=None, only=None):
    """Bake every a30 plane chain -> {(object name, recording index): (blob, poses)}.

    root: assets_build/a30 (vehicles.json, bsp/*.dcc, the scenario through tags). ground: use the real collision BSP through PlaneProbe.
    only: the chain (object) names to bake, None for all 17. J1: a50 bakes A50_PLANE_CHAINS the same way (a chain key "<object>#<script>" names the object before the '#')."""
    root = Path(root)
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import halotags as ht
    from inspect_campaign import load_scenario
    vj = json.loads((root / "vehicles.json").read_text())["model"]
    scenario, _, _ = load_scenario(root)
    rows = scenario["recorded animations"]
    flags = ht.load_map(root.name).find("scnr")[0].node["cutscene flags"]
    models = {t["path"].replace("\\", "/").split("/")[-1]: plane_model(vj, i) for i, t in enumerate(vj["types"]) if t["vehicle_type"] == 3}
    out = {}
    chains = {"a50": A50_PLANE_CHAINS, "b30": B30_PLANE_CHAINS, "b40": B40_PLANE_CHAINS, "c10": C10_PLANE_CHAINS, "d20": D20_PLANE_CHAINS, "d40": D40_PLANE_CHAINS}.get(root.name, A30_PLANE_CHAINS)
    for key, (path, flag, steps) in chains.items():
        name = key.split("#")[0]
        if only is not None and name not in only: continue
        controls = []
        for index, _ in steps:
            r = rows[index]
            c, finished = decode(r["recorded animation event stream"].bytes(), r["unit control data version"], r["length of animation"])
            controls.append(c)
        if isinstance(flag, tuple):   # ("placement", object name): the scenario vehicle placement (position, yaw / pitch rotation) of a ship that is never teleported
            inventory = json.loads((root / "campaign" / "inventory.json").read_text())
            at = next(i for i, n in enumerate(inventory["object names"]) if n["name"] == flag[1])
            fl = next(v for v in inventory["vehicles"] if v["name"] == at)
            fl = {"position": fl["position"], "facing": fl["rotation"][:2]}
        else:
            fl = flags[flag]
        state = pose_state(tuple(fl["position"]), euler_vector(*fl["facing"]), dtype)
        g = None
        if ground:
            dcc = (a50_ground_bsp(root, fl["position"]) if root.name in ("a50", "b40", "c10", "d20") else b30_ground_bsp(root, key, fl["position"]) if root.name == "b30"
                   else D40_GROUND_BSP[name] if root.name == "d40"
                   else "a30_b" if fl["position"][0] < -300 else "a30_a")   # a30: which BSP the flag is in (bsp_index.json bounds; the two overlap near x -300..-384)
            if dcc: g = PlaneProbe(root / "bsp" / f"{dcc}.dcc", work=work).ground
        for (index, _), (blob, poses) in zip(steps, bake_chain(models[path], state, controls, [mode for _, mode in steps], stride, g, dtype)):
            out[(name, index)] = (blob, poses)
    return out


def a50_ground_bsp(root, position, margin=5.0):
    """J1: the a50 BSP whose bounds (bsp_index.json lo / hi) hold `position` (margin wu around), else None: a ship that starts in no BSP is baked in free flight."""
    index = json.loads((Path(root) / "bsp" / "bsp_index.json").read_text())
    for name, row in index.items():
        lo, hi = row.get("lo"), row.get("hi")
        if lo and hi and all(lo[k] - margin <= position[k] <= hi[k] + margin for k in range(3)): return name
    return None


# #355: the d40 BSP each ship flies over, the one loaded while its script runs. enc6_5 is in d40g (index 6: flag 44 at x 460 is inside d40g only); the trench is past the
# "bsp 6,7" switch volume (x 557.5 .. 563.3, OpenCE structure_bsp switch to d40h, index 7) and flag 331 is at x 611, inside both d40g and d40h bounds, so the bounds alone
# (a50_ground_bsp) would pick d40g. d40_terrain (8) and d40_space (9) are cinematic sets only.
D40_GROUND_BSP = {"enc6_5_dropship": "d40g", "v_trench_pelican": "d40h"}


def b30_ground_bsp(root, key, position):
    """K2: the b30 collision BSP (bsp/<name>.dcc) a chain is baked over: always b30a. OpenCE collides a ship with the structure BSP that is loaded, and every b30 script that flies a ship
    runs while b30a (index 0) is loaded: players.c :5072-5114 returns the player to BSP 0 at the `bsp1,0` volume on the shaft A walkway, and obj_shafta_goal creates the extraction Pelican and
    wakes flavor_shafta_inv_cship only once the player stands in vol:shaftA_entrance, past it (campaign_maps/b30.py, "No SHIP_EXTRA_BSPS"). An earlier pass baked the three shaft A ships over b30b
    (which has no collision at the pickup platform) and so let them fly through the floor the player stands on."""
    return "b30a"


# ---------------------------------------------------------------------------------------------------------------------------------
# P-C5: the five lifepod_entry placements of a30 (decoded scripts: mission_first plays lifeboat_1..3, cutscene_intro plays intro_pod and intro_pod_2).
# Each is object_teleported to a cutscene flag and plays ONE recording from rest.  `delete` = recording_play_and_delete (the three lifeboats);
# `play` = recording_play with no end action (the intro pods): the thread ends, the pod is left to its physics until the script destroys it
# (intro_pod: destroyed 290 ticks after the call, inside its 328 tick recording; intro_pod_2: 165 + 30 ticks after a 160 tick recording), so `tail` ticks of
# uncontrolled flight are baked and the runtime holds the last pose.
# ---------------------------------------------------------------------------------------------------------------------------------
A30_POD_CHAINS = {
    # object name: (vehicle tag name, cutscene flag index, recording index, mode, tail ticks)
    "lifeboat_1": ("lifepod_entry", 6, 9, "delete", 0),
    "lifeboat_2": ("lifepod_entry", 7, 10, "delete", 0),
    "lifeboat_3": ("lifepod_entry", 8, 8, "delete", 0),
    "intro_pod": ("lifepod_entry", 11, 54, "play", 60),
    "intro_pod_2": ("lifepod_entry", 52, 61, "play", 90),
}


def bake_a30_pods(root, stride=PATH_STRIDE, ground=True, dtype=np.float64, work=None, only=None):
    """Bake the a30 lifepod_entry chains -> {(object name, recording index): (blob, poses)} (see A30_POD_CHAINS)."""
    root = Path(root)
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import halotags as ht
    from inspect_campaign import load_scenario
    vj = json.loads((root / "vehicles.json").read_text())["model"]
    scenario, _, _ = load_scenario(root)
    rows = scenario["recorded animations"]
    flags = ht.load_map(root.name).find("scnr")[0].node["cutscene flags"]
    index = {t["path"].replace("\\", "/").split("/")[-1]: i for i, t in enumerate(vj["types"])}
    out = {}
    for name, (path, flag, recording, mode, tail) in A30_POD_CHAINS.items():
        if only is not None and name not in only: continue
        m = pod_model(vj, index[path])
        t = vj["types"][index[path]]
        r = rows[recording]
        controls, _ = decode(r["recorded animation event stream"].bytes(), r["unit control data version"], r["length of animation"])
        fl = flags[flag]
        state = pose_state(tuple(fl["position"]), euler_vector(*fl["facing"]), dtype)
        probe = None
        if ground:
            dcc = "a30_b" if fl["position"][0] < -300 else "a30_a"
            probe = PlaneProbe(root / "bsp" / f"{dcc}.dcc", work=work)
        poses, _ = simulate_pod(m, controls, state, t["powered_seat_up"], t["powered_seat_down"], tail, dtype, None,
                                probe.ground if probe else None, probe.down if probe else None)
        for use in sorted({stride, 2, 1}, reverse=True):   # a touchdown turns the pod within a few ticks: the stride is a per-path field (DCVP header), the pods use the longest that keeps the bound
            if use > stride: continue
            blob = encode_path(poses, use, PATH_FLAG_HOLD if mode == "play" else 0)
            pe, oe, _ = compare(poses, decode_path(blob))
            if pe <= 0.25 and oe <= 3.0: break
        else:
            raise ValueError(f"DCVP stride 1 loses {pe:.3f} wu / {oe:.2f} deg on pod {name}")
        out[(name, recording)] = (blob, poses)
    return out


# ---------------------------------------------------------------------------------------------------------------------------------
# P-C4: the AI-flown Banshee (vehicles spec P-C4, docs/VEHICLES.md "Banshees"). No a30 script plays a recording on a Banshee: its two pilots'
# command lists (`lz_banshee_1..3`: set radius, go to, die) drive it. OpenCE evidence, read for this phase:
#   * ai/actor_moving.c :3057 / :3251 (_actor_vehicle_driver_directional_flying): the pilot moves in 3D (move_in_3d), desired facing = toward its
#     movement target; :3184 the vehicle's ai_steering_* limits; :2226 with no path it flies straight ahead.
#   * units/vehicles.c vehicle_update :2565 (speed = physics_variable_speed_update_seek toward the throttle, scaled by maximum_forward_speed,
#     speed_acceleration, speed_deceleration) and update_alien_fighter_physics_new :936 (desired velocity = forward * speed, desired orientation
#     = desired facing with up = global up made orthogonal (no pitch_vectors for an AI driver), angular velocity = angle * turn_rate / pi).
# NOT ported: the antigrav mass points and forces of physics_update (mass 4000, inertia, the two powered points), compute_acceleration's gravity
# term, the sideways yaw lean (`yaw = cross2d(desired, velocity) / max_speed * max_left_turn`), obstacle avoidance (actor_move_vector_avoidance),
# bank. What stays: speed ramp, velocity lag limited to the tag's acceleration / deceleration, first order turn toward the target. DEPARTURE.
# ---------------------------------------------------------------------------------------------------------------------------------
BANSHEE_RECORDING_BASE = 900      # convert_campaign.py: a flight's "recording" = this + the scenario command list index
BANSHEE_ARRIVE = 0.12             # src/ai.c ARRIVE_RADIUS: the smallest destination tolerance (a set radius atom widens it)
BANSHEE_MAX_TICKS = 3600          # 2 minutes: a flight that has not ended is a data error


class FighterModel:
    """The vehicle tag numbers the flight reads (vehicles.json types[]): speed parameters at definition+0x2f8 (max_fwd, max_rev, accel, decel) and
    the turn rate at +0x314 (the tag value, unknown314; export_vehicles.py stores it times pi / 180)."""
    def __init__(self, vtype):
        self.max_fwd, self.max_rev, self.accel, self.decel = (vtype[k] for k in ("max_fwd", "max_rev", "accel", "decel"))
        self.turn = vtype["turn_rate"] / (PI / 180.0)
        if vtype["vehicle_type"] != 5: raise ValueError("not an alien fighter")


def fighter_model(model, type_index):
    return FighterModel(model["types"][type_index])


class FlightState:
    __slots__ = ("pos", "fwd", "up", "vel", "speed")

    def copy(self):
        o = FlightState()
        for k in self.__slots__:
            v = getattr(self, k)
            setattr(o, k, v.copy() if isinstance(v, np.ndarray) else v)
        return o


def flight_up(fwd):
    """update_alien_fighter_physics_new :987: up = global up pushed off the forward (point_from_line3d(up, forward, -forward.k)), normalised; x when vertical."""
    up = np.array([0.0, 0.0, 1.0]) - fwd * fwd[2]
    n = float(np.sqrt(up @ up))
    return up / n if n >= REAL_EPSILON else np.array([1.0, 0.0, 0.0])


def flight_state(position, forward, up=None):
    s = FlightState()
    s.pos = np.array(position, dtype=np.float64)
    s.fwd = np.array(forward, dtype=np.float64)
    s.up = flight_up(s.fwd) if up is None else np.array(up, dtype=np.float64)
    s.vel = np.zeros(3)
    s.speed = 0.0
    return s


def _turn_toward(fwd, want, rate):
    """Rotate `fwd` toward `want` by angle * rate / pi (update_alien_fighter_physics_new :1008, first order, no angular inertia)."""
    d = float(np.clip(fwd @ want, -1.0, 1.0))
    angle = math.acos(d)
    if angle < 1e-9: return fwd
    axis = np.cross(fwd, want)
    n = float(np.sqrt(axis @ axis))
    if n < 1e-12:
        axis = np.cross(fwd, np.array([0.0, 0.0, 1.0]))
        n = float(np.sqrt(axis @ axis)) or 1.0
    axis = axis / n
    a = angle * rate / PI
    out = fwd * math.cos(a) + np.cross(axis, fwd) * math.sin(a) + axis * (axis @ fwd) * (1.0 - math.cos(a))
    return out / float(np.sqrt(out @ out))


def fly_list(m, s, atoms, points, mode):
    """One Banshee flight from state `s`: the atoms of a scenario command list (set radius, go to, die) -> ([(position, quaternion)] per tick, end state).

    A go to flies to the point at full throttle (ai throttle 1: speed seeks it, capped at maximum_forward_speed); the atom ends within max(radius, ARRIVE, one tick of
    full speed) of the point, in 3D (a ship cannot stop on a dime; the port's actor rule is 2D 0.12). `keep moving` atoms do not slow down. After the last atom:
    `die` ends the path at once (the pilot dies, the runtime lets the wreck fall with the velocity it has); otherwise the throttle is 0 and the ship coasts to a stop
    (speed and velocity seek 0 by the tag's deceleration) and the path ends there (hover)."""
    s = s.copy()
    radius = 0.0
    poses = [pose_of_flight(s)]
    for atom in atoms:
        kind = str(atom["atom type"])
        if kind == "set radius":
            radius = float(atom["parameter1"])
        elif kind == "go to":
            target = np.array(points[atom["point 1"]]["position"], dtype=np.float64)
            tolerance = max(radius, BANSHEE_ARRIVE, m.max_fwd)
            while float(np.linalg.norm(target - s.pos)) > tolerance:
                _flight_tick(m, s, target, 1.0)
                poses.append(pose_of_flight(s))
                if len(poses) > BANSHEE_MAX_TICKS: raise ValueError("a Banshee go to has not arrived in two minutes")
        elif kind == "die":
            break
        else:
            raise ValueError(f"atom {kind!r} is not flown")
    if mode != "die":
        while s.speed != 0.0 or float(np.linalg.norm(s.vel)) > 1e-7:
            _flight_tick(m, s, None, 0.0)
            poses.append(pose_of_flight(s))
            if len(poses) > BANSHEE_MAX_TICKS: raise ValueError("a Banshee has not stopped in two minutes")
    if len(poses) < 2: poses.append(pose_of_flight(s))
    return poses, s


def _flight_tick(m, s, target, throttle, want=None):
    """vehicle_update's speed seek, then the facing turn and the velocity lag (the tag's acceleration / deceleration bound the change of the velocity vector)."""
    s.speed = speed_seek(s.speed, m, throttle, np.float64)
    if want is not None:   # a recording's desired facing vector (unit control, update_alien_fighter_physics_new :965 desired_facing_vector)
        n = float(np.sqrt(want @ want))
        if n > REAL_EPSILON: s.fwd = _turn_toward(s.fwd, want / n, m.turn)
        s.up = flight_up(s.fwd)
    elif target is not None:
        want = target - s.pos
        n = float(np.sqrt(want @ want))
        if n > REAL_EPSILON: s.fwd = _turn_toward(s.fwd, want / n, m.turn)
        s.up = flight_up(s.fwd)
    desired = s.fwd * s.speed
    dv = desired - s.vel
    limit = m.decel if float(desired @ desired) < float(s.vel @ s.vel) else m.accel
    mag = float(np.sqrt(dv @ dv))
    s.vel = desired if mag <= limit else s.vel + dv * (limit / mag)
    if s.speed == 0.0 and float(np.linalg.norm(s.vel)) < 1e-7: s.vel = np.zeros(3)
    s.pos = s.pos + s.vel


# d40 (2026-10-30): the two trench Banshees fly a RECORDING (object_teleport to a cutscene flag, recording_play, no end action: scripts trench_attack_banshee_1 / _2), then
# an AI pilot takes the ship over (ai_place, vehicle_load_magic, ai_vehicle_encounter) 450 ticks before the recording ends. {object: (cutscene flag index, recorded animation index)},
# read from the compiled scripts (hsc_census.py --map d40 --dump trench_attack_banshee_1). The unit control of the recording (throttle, desired facing) drives the same first order
# fighter model as the command lists. DEPARTURES: first order flight, as fly_list; the path is baked for the whole recording and holds its last pose, so the AI pilot's own flight
# starts when the recording ends (OpenCE lets it take over 450 ticks earlier); a recorded (not AI) pilot also pitches the facing by the tag's +0x364 angle (:1004), not modelled.
D40_BANSHEE_RECORDINGS = {"v_trench_banshee_1": (332, 10), "v_trench_banshee_2": (333, 9)}
# d20 (#353, 2026-11-14): the two ending Banshees (ending_banshee1 / _2: object_create, object_teleport to cutscene flag 13 / 14, recording_play_and_hover of recording 17 / 18,
# called from ending_banshees in enc7_2) were never baked, so the port logged "no baked path" and they stayed at the flag. Same fighter model as d40; the Elites of
# enc7_4 ride in by vehicle_load_magic and leave at recording_time. OpenCE cutscene/recorded_animations.c:651 recorded_animation_play_and_hover (hs.c:4895).
D20_BANSHEE_RECORDINGS = {"ending_banshee1": (13, 17), "ending_banshee2": (14, 18)}


def fly_controls(m, s, controls):
    """One Banshee recording from state `s`: the recorded unit control per tick (forward throttle, desired facing) -> ([(position, quaternion)] per tick, end state)."""
    s = s.copy()
    poses = [pose_of_flight(s)]
    for c in controls:
        _flight_tick(m, s, None, float(np.clip(c.throttle[0], -1.0, 1.0)), np.array(c.facing, dtype=np.float64))
        poses.append(pose_of_flight(s))
    return poses, s


def bake_banshee_recordings(root, stride=PATH_STRIDE, only=None):
    """-> {(object name, recording): (blob, poses)} for the map's D40_ / D20_BANSHEE_RECORDINGS (hover at the end)."""
    root = Path(root)
    chains = {"d40": D40_BANSHEE_RECORDINGS, "d20": D20_BANSHEE_RECORDINGS}.get(root.name, {})
    if not chains: return {}
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import halotags as ht
    from inspect_campaign import load_scenario
    vj = json.loads((root / "vehicles.json").read_text())["model"]
    scenario, _, _ = load_scenario(root)
    rows = scenario["recorded animations"]
    flags = ht.load_map(root.name).find("scnr")[0].node["cutscene flags"]
    index = next(i for i, t in enumerate(vj["types"]) if t["path"].replace("\\", "/").split("/")[-1] == "banshee")
    m = fighter_model(vj, index)
    out = {}
    for name, (flag, recording) in chains.items():
        if only is not None and name not in only: continue
        r = rows[recording]
        controls, _ = decode(r["recorded animation event stream"].bytes(), r["unit control data version"], r["length of animation"])
        fl = flags[flag]
        poses, _ = fly_controls(m, flight_state(tuple(fl["position"]), euler_vector(*fl["facing"])), controls)
        blob = encode_path(poses, stride, PATH_FLAG_HOLD)
        pe, oe, _ = compare(poses, decode_path(blob))
        if pe > 0.25 or oe > 3.0: raise ValueError(f"DCVP stride {stride} loses {pe:.3f} wu / {oe:.2f} deg on the recording of {name}")
        out[(name, recording)] = (blob, poses)
    return out


def pose_of_flight(s):
    q = np.array(_matrix_to_quaternion(_rotation_rows(s.fwd, s.up), np.float64), dtype=np.float64)
    q /= np.sqrt(q @ q)
    if q[0] < 0: q = -q
    return (s.pos.copy(), q)


def bake_banshee_flights(root, flights, stride=PATH_STRIDE):
    """flights: runtime_audit.json "banshee_flights" -> {(object name index, recording): (blob, poses, end state)}.  A flight starts at the cutscene flag (position and
    facing: object_teleport) or at the end state of the earlier flight of the same Banshee (it hovers there)."""
    root = Path(root)
    if not flights: return {}   # a map with no Banshee flight (a50, J1: no banshee in its palette)
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import halotags as ht
    vj = json.loads((root / "vehicles.json").read_text())["model"]
    inventory = json.loads((root / "campaign" / "inventory.json").read_text())
    flag_rows = ht.load_map(root.name).find("scnr")[0].node["cutscene flags"]
    index = next(i for i, t in enumerate(vj["types"]) if t["path"].replace("\\", "/").split("/")[-1] == "banshee")
    m = fighter_model(vj, index)
    ends, out = {}, {}
    for f in sorted(flights, key=lambda r: (r["name_index"], r["list"])):
        start = f["start"]
        if "flag" in start:
            fl = flag_rows[start["flag"]]
            state = flight_state(tuple(fl["position"]), euler_vector(*fl["facing"]))
        else:
            state = ends[(f["name_index"], BANSHEE_RECORDING_BASE + start["after"])].copy()
            state.vel = np.zeros(3)
            state.speed = 0.0
        cl = inventory["command lists"][f["list"]]
        poses, end = fly_list(m, state, cl["commands"], cl["points"], f["mode"])
        blob = encode_path(poses, stride, 0 if f["mode"] == "die" else PATH_FLAG_HOLD)
        pe, oe, _ = compare(poses, decode_path(blob))
        if pe > 0.25 or oe > 3.0: raise ValueError(f"DCVP stride {stride} loses {pe:.3f} wu / {oe:.2f} deg on flight {f['object']} list {f['list']}")
        ends[(f["name_index"], f["recording"])] = end
        out[(f["name_index"], f["recording"])] = (blob, poses, end)
    return out


# ---------------------------------------------------------------------------------------------------------------------------------
# vehpaths.bin 'DCVQ' v1 (P-C2): the container the disc carries (src/vehicle.c vehicle_paths_load reads it)
#   header 8   'DCVQ', version u16 (1), count u16
#   row 12     name_index u16 (the scenario object name of the vehicle: the objects.bin / inventory "object names" index), recording u16 (the
#              scenario recorded animation index), offset u32 (from the file start, 4-aligned), size u32 (the DCVP blob)
#   blobs      the DCVP v1 files, 4-aligned, after the rows (rows sorted by (name_index, recording))
# ---------------------------------------------------------------------------------------------------------------------------------
PATHS_MAGIC = b"DCVQ"
PATHS_VERSION = 1
PATHS_HEADER = struct.Struct("<4sHH")
PATHS_ROW = struct.Struct("<HHII")


def pack_paths(rows):
    """rows: [(name_index, recording, dcvp blob)] -> vehpaths.bin bytes."""
    rows = sorted(rows, key=lambda r: (r[0], r[1]))
    if len({(r[0], r[1]) for r in rows}) != len(rows): raise ValueError("two paths for one (object, recording)")
    at = PATHS_HEADER.size + PATHS_ROW.size * len(rows)
    table, body = bytearray(), bytearray()
    for name, recording, blob in rows:
        pad = -(at + len(body)) % 4
        body += b"\x00" * pad
        table += PATHS_ROW.pack(name, recording, at + len(body), len(blob))
        body += blob
    return PATHS_HEADER.pack(PATHS_MAGIC, PATHS_VERSION, len(rows)) + bytes(table) + bytes(body)


def unpack_paths(data):
    """The reference reader: vehpaths.bin bytes -> {(name_index, recording): dcvp blob}."""
    magic, version, count = PATHS_HEADER.unpack_from(data, 0)
    if magic != PATHS_MAGIC or version != PATHS_VERSION: raise ValueError("not a DCVQ v1 file")
    out = {}
    for i in range(count):
        name, recording, offset, size = PATHS_ROW.unpack_from(data, PATHS_HEADER.size + i * PATHS_ROW.size)
        if offset % 4 or offset + size > len(data): raise ValueError("DCVQ row out of range")
        out[(name, recording)] = bytes(data[offset:offset + size])
    return out


# ---------------------------------------------------------------------------------------------------------------------------------
# A2: the aim of a unit the port has only as a camera (a30 `chief` in intro_pod_2's invisible "stand" seat, camera_set_first_person, recording 60
# chief_intro_cam). OpenCE: recorded_animations.c calls unit_control every tick, which sets the desired aiming vector (units.c :11813); the cyborg's aiming
# velocity and acceleration maxima are 0 (tag), so units.c :5839 makes the aiming vector the desired one at once; first_person_camera.c uses it as the view's
# forward. The row is a DCVP path keyed (vehicle object, recording): position 0, the quaternion of the frame whose forward is the aim (up = the level up made
# orthogonal, objects.c :3399 rule; the runtime reads row 0 only). runtime_audit.json "aim_tracks" (convert_campaign.py) lists them.
# ---------------------------------------------------------------------------------------------------------------------------------
AIM_BOUND_DEGREES = 0.5   # the encoded forward against the decoded aim, worst tick


def aim_poses(controls):
    """One (position 0, quaternion) per tick of the recording: the frame of the recorded aiming vector."""
    poses = []
    for c in controls:
        s = pose_state((0.0, 0.0, 0.0), c.aiming, np.float64)
        poses.append(pose_of(s))
    return poses


def bake_aim_tracks(root, tracks, stride=PATH_STRIDE):
    """runtime_audit.json `aim_tracks` rows {vehicle, name_index, recording} -> {(name_index, recording): (blob, poses)}."""
    root = Path(root)
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from inspect_campaign import load_scenario
    out = {}
    if not tracks: return out
    scenario, _, _ = load_scenario(root)
    rows = scenario["recorded animations"]
    for t in tracks:
        r = rows[t["recording"]]
        controls, _ = decode(r["recorded animation event stream"].bytes(), r["unit control data version"], r["length of animation"])
        poses = aim_poses(controls)
        for use in range(stride, 0, -1):
            blob = encode_path(poses, use, PATH_FLAG_HOLD)
            if compare(poses, decode_path(blob))[1] <= AIM_BOUND_DEGREES: break
        else:
            raise ValueError(f"DCVP stride 1 loses the aim bound on {t}")
        out[(t["name_index"], t["recording"])] = (blob, poses)
    return out


def bake_vehicle_paths(root, objects, stride=PATH_STRIDE, ground=True, work=None):
    """The vehpaths.bin of a map: the chains of `objects` (scenario object names) baked and packed. name_index is the object's index in the
    campaign inventory's `object names` (the namespace of objects.bin and of the compiled scripts)."""
    root = Path(root)
    inventory = json.loads((root / "campaign" / "inventory.json").read_text())
    index = {row["name"]: i for i, row in enumerate(inventory["object names"])}
    baked = bake_a30_planes(root, stride, ground, np.float64, work, only=set(objects))
    baked.update(bake_a30_pods(root, stride, ground, np.float64, work, only=set(objects)))   # P-C5
    baked.update(bake_banshee_recordings(root, stride, only=set(objects)))   # d40: the trench Banshees' recordings
    missing = set(objects) - {name for name, _ in baked}
    if missing: raise ValueError(f"no plane or pod chain for {sorted(missing)}")
    rows = [(index[name], recording, blob) for (name, recording), (blob, _) in baked.items()]
    audit = root / "campaign" / "runtime_audit.json"
    flights = json.loads(audit.read_text()).get("banshee_flights", []) if audit.exists() else []
    rows += [(name, recording, blob) for (name, recording), (blob, _, _) in bake_banshee_flights(root, flights, stride).items()]   # P-C4: the AI-flown Banshees
    aims = json.loads(audit.read_text()).get("aim_tracks", []) if audit.exists() else []
    rows += [(name, recording, blob) for (name, recording), (blob, _) in bake_aim_tracks(root, aims, stride).items()]   # A2: the camera unit's aim
    return pack_paths(rows)


def _report(argv=None):
    import argparse
    parser = argparse.ArgumentParser(description="P-C1: bake the a30 Pelican / c_dropship recordings into DCVP paths and print the evidence table.")
    parser.add_argument("--map", default="a30")
    parser.add_argument("--stride", type=int, default=PATH_STRIDE)
    parser.add_argument("--no-ground", action="store_true", help="free flight only (no collision BSP, no host compiler needed)")
    parser.add_argument("--out", help="write <object>_<recording>.dcvp files here (PC only; nothing is staged to the disc)")
    parser.add_argument("--pack", action="store_true", help="P-C2: write assets_build/<map>/vehpaths.bin (the map module's VEHICLE_PATH_OBJECTS) and exit")
    args = parser.parse_args(argv)
    root = Path(__file__).resolve().parents[2] / "assets_build" / args.map
    if args.pack:
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import campaign_maps
        module = campaign_maps.load(args.map)
        objects = getattr(module, "VEHICLE_PATH_OBJECTS", ())
        if not objects: raise SystemExit(f"{args.map} declares no VEHICLE_PATH_OBJECTS")
        data = bake_vehicle_paths(root, objects, args.stride, not args.no_ground)
        (root / "vehpaths.bin").write_bytes(data)
        print(f"{args.map}: vehpaths.bin {len(data)} bytes, {len(unpack_paths(data))} paths for {', '.join(objects)}")
        return
    baked = bake_a30_planes(root, args.stride, not args.no_ground)
    total = 0
    for (name, index), (blob, poses) in baked.items():
        pe, oe, _ = compare(poses, decode_path(blob))
        total += len(blob)
        print(f"{name:20s} rec {index:3d} {len(poses):5d} ticks  {len(blob):6d} bytes  format error {pe:.3f} wu {oe:.2f} deg")
        if args.out:
            Path(args.out).mkdir(parents=True, exist_ok=True)
            (Path(args.out) / f"{name}_{index}.dcvp").write_bytes(blob)
    print(f"{len(baked)} paths, {total} bytes")


if __name__ == "__main__":
    _report()
