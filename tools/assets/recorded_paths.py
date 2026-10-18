"""Recorded animations of the scenario (cutscene/recorded_animation_playback.c, recorded_animation_initialize.c) decoded into unit controls.

A recording is an initial unit control plus an event stream; each tick of the recording sets the unit's throttle, facing / aiming / looking
vectors, control flags and animation state (recorded_animations.c recorded_animations_update -> unit_control, units.c:11814). The positions a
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
import math
import struct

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


def _wrap_angle(a):
    return a - 2 * math.pi * math.floor((a + math.pi) / (2 * math.pi))


def simulate_biped(controls, x, y, yaw, clips, label, turn_speed, cosine_threshold):
    """-> per tick (x, y, yaw, clip name, frame) of a biped under `controls`, from the pose (x, y, yaw) in the idle clip of its seat.

    clips: {name: Clip} of the unit's graph; label: the weapon type label ("pistol"); turn_speed: biped `moving turning speed`
    (radians per second); cosine_threshold: biped `cosine stationary turning threshold`."""
    def clip_for(seat, state):
        for s in (seat, "alert" if seat == "stand" else "stand"):
            name = f"{s} {label} {STATE_CLIP[state]}"
            if name in clips: return clips[name]
        return None
    out = []
    state, frame = IDLE, 0
    seat = "stand"
    step = turn_speed / 30.0
    for c in controls:
        seat = "alert" if c.flags & CONTROL_FORCE_ALERT else "stand"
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
