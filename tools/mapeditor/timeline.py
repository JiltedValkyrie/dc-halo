"""Cutscene timelines: cinematics.bin events -> which actors exist where at a tick, the BSP and the shot camera.

Semantics mirror src/cinematic.c apply() (the port's reduced in-engine timeline, DCCI v1) event by event, so what the
editor shows at tick N is what cinematic_update has applied by then:

  1 BSP           frame.bsp = arg                           2 CAMERA   keyed camera (eye, yaw, pitch, roll, fov, duration)
  3 CREATE        actor appears (re-create resets it)       4 DESTROY  removed (a recording token in aux must match)
  5 MOVE          position + angles                         6 SCALE
  7-9, 11 audio   ignored here                              10 CLEAR   every actor removed
  12 ANIMATION    clip index (aux, 0xFFFFFFFF stops) from this tick, v0 = frames; an actor with a PATH (19) leaves it after its
                  last frame (src/cinematic.c end_custom_animations, OpenCE units.c:10492), the others hold that frame
  13 ATTACH       child follows parent's node (cinematic_mount)   14 DETACH
  15 VARIANT      permutation variant (s16 of aux)          16 RECORDING  sets the destroy token
  17 BEAUTIFY     movie-star flag                           18 REPRESENTATION  1 mesh / 2 card (editor override, build output)
  19-22 paths / LOD  only "has a path" is kept (19)       23 NEAR / 24 FADE  screen state, no actor: screen_events()

OpenCE evidence: the events are build_cinematics.py's reduction of the scenario's cinematic scripts (hs object_create,
object_destroy, object_teleport, objects_attach, custom_animation, camera_set); scripted_camera_set
(camera/camera_scripting.c:271-306) builds forward/up with vectors3d_from_euler_angles3d from the camera point's orientation.
Dreamcast departure kept from the runtime: the camera interpolates Euler angles linearly between keys (src/cinematic.c
sample_camera), where OpenCE interpolates forward/up.

By default (source_defaults=True) the model, variant and representation of an actor are the SOURCE ones (scenario placement ->
palette -> model, desired permutation, representation default), not the values the last build baked into the bin: a bin
contains the maintainer's overrides (CREATE aux = overridden model, VARIANT, REPRESENTATION), which would contaminate the
'Default' state (findings: cutscene_editor.py 'source contaminated'). source_defaults=False replays the bin as built.
"""
import bisect
import math
from dataclasses import dataclass, field, replace

import numpy as np

from . import formats as F
from .catalog import Entity, KIND_NAMES

CHECKPOINT = 60                 # ticks between state snapshots (2 s)
DEFAULT_FOV = 1.22173048        # src/cinematic.c cinematic_stop: 70 degrees
TICKS_PER_SECOND = 30


@dataclass
class CameraState:
    eye: tuple
    yaw: float
    pitch: float
    roll: float
    fov: float                   # the camera point's field of view, radians (drawn as 2 atan(0.85 tan(fov / 2)) across at 4:3)
    bsp: "int | None" = None
    tick: float = 0.0

    @property
    def position(self):
        return self.eye

    def forward_up(self):
        """(forward, up) unit vectors, vectors3d_from_euler_angles3d (OpenCE real_math.c)."""
        return F.forward_up(self.yaw, self.pitch, self.roll)

    @property
    def fov_degrees(self):
        return math.degrees(self.fov)

    @property
    def opence_vertical_fov(self):
        """OpenCE's vertical field of view for this camera value (main.c:1170-1174 set_window_camera_values:
        2 * atan(0.75 * 0.85 * tan(fov / 2)), render_cameras.c:298-302 'adjusted field of view tangent'). The port draws the
        same projection in cutscenes and scripted cameras (src/level.c cutscene_focal = 320 / (0.85 tan(fov / 2))): at 4:3 its
        horizontal angle is opence_horizontal_fov(). `fov` is the camera point's raw value."""
        return 2.0 * math.atan(0.75 * 0.85 * math.tan(self.fov * 0.5))

    def opence_horizontal_fov(self, aspect=4.0 / 3.0):
        return 2.0 * math.atan(aspect * math.tan(self.opence_vertical_fov * 0.5))


@dataclass
class CameraEvent:
    tick: int
    camera_id: int
    bsp: int
    eye: tuple
    yaw: float
    pitch: float
    roll: float
    fov: float
    duration: float


@dataclass
class ActorLife:
    object_index: int
    name: str
    kind: str
    model_tag: "int | None"
    model_name: str
    first_tick: int
    last_tick: "int | None"      # destroy tick of the last life, None while it lives to the scene end
    spans: list                  # [(create tick, destroy tick or None)]
    bsps: list                   # BSP indices the actor is alive in


class _Actor:
    __slots__ = ("object_index", "model", "pos", "rot", "scale", "kind", "variant", "parent", "attach", "anim", "anim_tick",
                 "anim_frames", "token", "movie", "rep", "created", "path")

    def copy(self):
        c = _Actor.__new__(_Actor)
        for s in _Actor.__slots__:
            setattr(c, s, getattr(self, s))
        return c


class CutsceneTimeline:
    def __init__(self, catalog, scene, source_defaults=True):
        self.catalog = catalog
        self.scene = scene
        self.scene_index = F.SCENES.index(scene) if isinstance(scene, str) else int(scene)
        self.scene = F.SCENES[self.scene_index]
        self.source_defaults = source_defaults
        first, count, ticks, start_bsp = catalog.cinematics.scenes[self.scene_index]
        self.ticks = int(ticks)
        self.start_bsp = int(start_bsp)
        raw = catalog.cinematics.events[first:first + count]
        self.events = raw
        self._ev = [(int(t), int(o), int(a), int(x), tuple(float(f) for f in v))
                    for t, o, a, x, v in zip(raw["tick"].tolist(), raw["op"].tolist(), raw["arg"].tolist(),
                                             raw["aux"].tolist(), raw["v"].tolist())
                    if a < F.PART_OBJECT_BASE]   # 0x7000 +: effect part objects, 0x8000 +: the weapon a biped holds; made by the compiler, no scenario object of the editor
        self._ticks = [e[0] for e in self._ev]
        self._templates = catalog.cutscene_templates
        self._names = catalog.inventory.get("object names", [])
        self._build()

    # -- public ----------------------------------------------------------------------------------------------------
    @property
    def seconds(self):
        return self.ticks / TICKS_PER_SECOND

    @property
    def camera_events(self):
        return self._camera_events

    @property
    def bsp_events(self):
        """[(tick, bsp)] every BSP switch (BSP ops and the BSP a CAMERA key names), in order."""
        return list(self._bsp_events)

    def screen_events(self):
        """[(tick, 'near', distance)] (OP_NEAR, 0 = the default) and [(tick, 'fade_in' | 'fade_out', (r, g, b), ticks)] (OP_FADE), in order.
        They carry no actor state (src/cinematic.c keeps them in cinematic_frame_t near_clip / fade_argb)."""
        out = []
        for tick, op, arg, aux, v in self._ev:
            if op == F.OP_NEAR:
                out.append((tick, "near", v[0]))
            elif op == F.OP_FADE:
                out.append((tick, "fade_out" if arg == 1 else "fade_in", tuple(v[0:3]), aux))
        return out

    @property
    def actors(self):
        """[ActorLife] every actor the scene ever creates, by object index."""
        return list(self._lives.values())

    def bsp_at(self, tick):
        i = bisect.bisect_right(self._bsp_ticks, tick) - 1
        return self._bsp_values[i] if i >= 0 else self.start_bsp

    def camera_at(self, tick):
        """The shot camera at a tick (src/cinematic.c sample_camera), or None before the first key."""
        i = bisect.bisect_right(self._cam_ticks, tick) - 1
        if i < 0:
            return None
        key = self._cam_keys[i]
        s = _sample(key, tick)
        fov = s[6] if 0.2 <= s[6] <= 2.8 else DEFAULT_FOV
        return CameraState((s[0], s[1], s[2]), s[3], s[4], s[5], fov, key["bsp"], float(tick))

    @property
    def raw_events(self):
        """The bin's rows as (tick, op, arg, aux, (v0 .. v7)) tuples (read only)."""
        return self._ev

    def with_cameras(self, cameras):
        """A copy of this timeline whose CAMERA events are `cameras` (rows like raw_events): the camera edits of a profile (#319, tools/mapeditor/camera_edit.effective). Everything else
        (actors, checkpoints, screen events) is shared with this timeline; the camera keys and the BSP switches the cameras name are rebuilt exactly as _build does."""
        import copy
        other = copy.copy(self)
        merged = sorted([e for e in self._ev if e[1] == F.OP_BSP] + list(cameras), key=lambda e: e[0])
        other._camera_events, other._cam_keys, other._cam_ticks, other._bsp_events = [], [], [], []
        cur = [0.0] * 6 + [DEFAULT_FOV]
        key = dict(frm=cur, to=cur, start=0.0, end=0.0)
        bsp_ticks, bsp_values = [0], [self.start_bsp]
        for tick, op, arg, aux, v in merged:
            if op == F.OP_CAMERA:
                cur = _sample(key, tick)
                key = dict(frm=cur, to=list(v[:7]), start=float(tick), end=float(tick) + v[7], bsp=aux, tick=tick, id=arg)
                other._cam_keys.append(key)
                other._cam_ticks.append(tick)
                other._camera_events.append(CameraEvent(tick, arg, aux, tuple(v[0:3]), v[3], v[4], v[5], v[6], v[7]))
                other._note_bsp(tick, aux, bsp_ticks, bsp_values)
            else:
                other._note_bsp(tick, arg, bsp_ticks, bsp_values)
        other._bsp_ticks, other._bsp_values = bsp_ticks, bsp_values
        return other

    def entities_at(self, tick):
        """Every actor alive at `tick` as Entities, by object index. O(events between the nearest snapshot and the tick)."""
        tick = max(0, min(float(tick), float(self.ticks)))
        state, index = self._state_at(tick)
        bsp = self.bsp_at(tick)
        poses = {}
        out = []
        for obj in sorted(state):
            out.append(self._entity(state[obj], state, tick, bsp, poses))
        return out

    def all_entities(self):
        """One Entity per actor, in the state it is first created in (the outliner's scene-wide list; later moves ignored,
        actors created and destroyed within one tick included)."""
        return [replace(self._first_entities[o]) for o in sorted(self._first_entities)]

    def models_by_bsp(self):
        """{bsp index: {model tag: [object indices]}} - every actor alive in a BSP at some tick (actors carried across a BSP
        switch count in both, like src/cinematic.c cinematic_model_tags). Mixed card/mesh decisions of one model in one BSP
        are made over these sets (src/level.c preload_scene_models)."""
        out = {}
        for life in self._lives.values():
            for b in life.bsps:
                out.setdefault(b, {}).setdefault(life.model_tag, []).append(life.object_index)
        return out

    def alive_range(self, object_index):
        life = self._lives.get(object_index)
        return (life.first_tick, life.last_tick if life.last_tick is not None else self.ticks) if life else None

    # -- construction ----------------------------------------------------------------------------------------------
    def _build(self):
        self._camera_events = []
        self._cam_keys = []
        self._cam_ticks = []
        self._bsp_events = []
        self._lives = {}
        self._first_actor = {}
        cur = [0.0] * 6 + [DEFAULT_FOV]
        key = dict(frm=cur, to=cur, start=0.0, end=0.0)
        bsp_ticks, bsp_values = [0], [self.start_bsp]
        self._checkpoints = {}
        state = {}
        next_cp = 0
        for e_index, e in enumerate(self._ev):
            tick, op = e[0], e[1]
            while next_cp < tick and next_cp <= self.ticks:   # snapshot a checkpoint once its first later event arrives
                self._checkpoints[next_cp] = ({k: v.copy() for k, v in state.items()}, e_index)
                next_cp += CHECKPOINT
            if op == F.OP_CAMERA:
                cur = _sample(key, tick)
                v = e[4]
                key = dict(frm=cur, to=list(v[:7]), start=float(tick), end=float(tick) + v[7], bsp=e[3], tick=tick,
                           id=e[2])
                self._cam_keys.append(key)
                self._cam_ticks.append(tick)
                self._camera_events.append(CameraEvent(tick, e[2], e[3], tuple(v[0:3]), v[3], v[4], v[5], v[6], v[7]))
                self._note_bsp(tick, e[3], bsp_ticks, bsp_values)
            elif op == F.OP_BSP:
                self._note_bsp(tick, e[2], bsp_ticks, bsp_values)
            self._apply(state, e, record=True)
            first = self._first_actor.get(e[2])
            if (first is not None and first.created == tick and e[2] in state and
                    op in (F.OP_VARIANT, F.OP_REPRESENTATION, F.OP_BEAUTIFY, F.OP_MOVE, F.OP_SCALE, F.OP_ANIMATION)):
                self._first_actor[e[2]] = state[e[2]].copy()       # same-tick follow-ups of the first CREATE belong to it
        for cp in range(next_cp, self.ticks + 1, CHECKPOINT):
            self._checkpoints[cp] = ({k: v.copy() for k, v in state.items()}, len(self._ev))
        self._bsp_ticks, self._bsp_values = bsp_ticks, bsp_values
        for life in self._lives.values():
            if life.spans and life.spans[-1][1] is None:
                life.last_tick = None
            elif life.spans:
                life.last_tick = life.spans[-1][1]
        self._record_life_bsps()
        self._first_entities = {}
        for obj, a in self._first_actor.items():
            self._first_entities[obj] = self._entity(a, {obj: a}, a.created, self.bsp_at(a.created), {})

    def _note_bsp(self, tick, bsp, ticks, values):
        if not values or values[-1] != bsp:
            self._bsp_events.append((tick, bsp))
        if ticks and ticks[-1] == tick:
            values[-1] = bsp
        else:
            ticks.append(tick)
            values.append(bsp)

    def _record_life_bsps(self):
        for life in self._lives.values():
            seen = []
            for start, end in life.spans:
                end = self.ticks if end is None else end
                lo = bisect.bisect_right(self._bsp_ticks, start) - 1
                bsp = self._bsp_values[lo] if lo >= 0 else self.start_bsp
                seen.append(bsp)
                for i, t in enumerate(self._bsp_ticks):
                    if start < t <= end:
                        seen.append(self._bsp_values[i])
            life.bsps = sorted(set(seen))

    # -- state machine (src/cinematic.c apply) -----------------------------------------------------------------------
    def _state_at(self, tick):
        cp = int(tick // CHECKPOINT) * CHECKPOINT
        while cp not in self._checkpoints and cp > 0:
            cp -= CHECKPOINT
        saved, start = self._checkpoints[cp]
        state = {k: v.copy() for k, v in saved.items()}
        i = start
        while i < len(self._ev) and self._ev[i][0] <= tick:
            self._apply(state, self._ev[i], record=False)
            i += 1
        return state, i

    def _apply(self, state, e, record):
        tick, op, arg, aux, v = e
        if op == F.OP_CREATE:
            a = state.get(arg)
            if a is None:
                a = _Actor()
                state[arg] = a
            template = self._templates.get(arg)
            a.object_index = arg
            a.model = template["model_tag"] if self.source_defaults and template else aux
            a.pos, a.rot, a.scale = tuple(v[0:3]), tuple(v[3:6]), v[6]
            a.kind = int(v[7]) & 15
            a.variant = template["variant"] if self.source_defaults and template else 0
            a.parent, a.attach = None, None
            a.anim, a.anim_tick, a.anim_frames = -1, 0, 0
            a.token, a.movie, a.rep, a.created = 0, 0, 0, tick
            a.path = False
            if record:
                self._record_create(arg, a, tick)
        elif op == F.OP_VARIANT:
            a = state.get(arg)
            if a and not self.source_defaults:
                a.variant = struct_int16(aux)
        elif op == F.OP_BEAUTIFY:
            a = state.get(arg)
            if a:
                a.movie = aux
        elif op == F.OP_REPRESENTATION:
            a = state.get(arg)
            if a:
                a.rep = aux
        elif op == F.OP_DESTROY:
            a = state.get(arg)
            if a and (not aux or a.token == aux):
                del state[arg]
                if record:
                    self._record_destroy(arg, tick)
        elif op == F.OP_MOVE:
            a = state.get(arg)
            if a:
                a.pos, a.rot = tuple(v[0:3]), tuple(v[3:6])
                if a.parent is None:
                    a.path = False                      # src/cinematic.c OP_MOVE: the teleport ends a free unit's path
        elif op == F.OP_PATH:
            a = state.get(arg)
            if a:
                a.path = True
        elif op == F.OP_SCALE:
            a = state.get(arg)
            if a:
                a.scale = v[0]
        elif op == F.OP_CLEAR:
            if record:
                for obj in list(state):
                    self._record_destroy(obj, tick)
            state.clear()
        elif op == F.OP_RECORDING:
            a = state.get(arg)
            if a:
                a.token = aux
                if not aux:
                    a.path = False                      # recording_kill
        elif op == F.OP_ATTACH:
            a = state.get(arg)
            if a and aux in state and a.parent is None and arg != aux:
                a.parent, a.attach = aux, v
        elif op == F.OP_DETACH:
            a = state.get(arg)
            if a and a.parent == aux:
                # src/cinematic.c cinematic_actor_pose: a detached child keeps the last attached pose
                pose = self._attached_pose(a, state, {})
                if pose is not None:
                    a.pos, a.rot, a.scale = pose
                a.parent, a.attach = None, None
        elif op == F.OP_ANIMATION:
            a = state.get(arg)
            if a:
                a.anim = -1 if aux == F.NONE else aux
                a.anim_tick = tick
                a.anim_frames = int(v[0])

    def _record_create(self, obj, a, tick):
        template = self._templates.get(obj)
        life = self._lives.get(obj)
        if obj not in self._first_actor:
            self._first_actor[obj] = a.copy()
        if life is None:
            name = self._names[obj]["name"] if obj < len(self._names) else f"object {obj}"
            tag = a.model
            life = ActorLife(obj, name, KIND_NAMES[a.kind] if a.kind < len(KIND_NAMES) else "scenery", tag,
                             self.catalog.model_name(tag), tick, None, [], [])
            self._lives[obj] = life
        if life.spans and life.spans[-1][1] is None:
            life.spans[-1] = (life.spans[-1][0], tick)      # re-created in place: the old life ends here
        life.spans.append((tick, None))

    def _record_destroy(self, obj, tick):
        life = self._lives.get(obj)
        if life and life.spans and life.spans[-1][1] is None:
            life.spans[-1] = (life.spans[-1][0], tick)

    # -- attachment (src/level.c cinematic_mount) --------------------------------------------------------------------
    def _attached_pose(self, a, state, memo):
        """World (position, (yaw, pitch, roll), scale) of an attached actor, or None when it has no live parent.

        level.c cinematic_mount: place(parent) * node_world(parent model, attachment node) * local(attachment q, t), with
        the child's scale multiplied by the parent's. The parent's pose is its idle pose (clip frames are not evaluated
        here: a documented limitation), the model's bind pose when it has no rig."""
        if a.parent is None or a.parent not in state:
            return None
        parent = state[a.parent]
        if a.object_index in memo:
            return memo[a.object_index]
        memo[a.object_index] = None                      # cycle guard
        pose = self._attached_pose(parent, state, memo)
        p_pos, p_rot, p_scale = pose if pose else (parent.pos, parent.rot, parent.scale)
        p_scale = p_scale if p_scale > 0 else 1.0
        node = int(a.attach[7])
        try:
            model = self.catalog.model(parent.model, parent.variant, cinematic=True)
            node_world = model.node_matrix(node) if node >= 0 else np.eye(4)
        except KeyError:
            node_world = np.eye(4)
        place = np.eye(4)
        place[:3, :3] = F.opence_rotation(*p_rot) * p_scale
        place[:3, 3] = p_pos
        local = F.bi.mat_from(a.attach[3:7], a.attach[0:3])
        result = place @ node_world @ local
        angles = F.rotation_to_angles(result[:3, :3] / p_scale)
        out = (tuple(result[:3, 3]), angles, a.scale * p_scale)
        memo[a.object_index] = out
        return out

    # -- entities --------------------------------------------------------------------------------------------------------
    def _entity(self, a, state, tick, bsp, poses):
        template = self._templates.get(a.object_index)
        pose = self._attached_pose(a, state, poses)
        pos, rot, scale = pose if pose else (a.pos, a.rot, a.scale)
        name = self._names[a.object_index]["name"] if a.object_index < len(self._names) else f"object {a.object_index}"
        model_name = self.catalog.model_name(a.model)
        kind = KIND_NAMES[a.kind] if a.kind < len(KIND_NAMES) else "scenery"
        clip = clip_frame = clip_frames = None
        clip_index = None
        if a.anim >= 0 and a.path and a.anim_frames and tick >= a.anim_tick + a.anim_frames - 1:
            pass   # src/cinematic.c end_custom_animations (OpenCE units.c:10492): a unit with a path leaves its finished clip; the editor shows its idle
        elif a.anim >= 0:
            clip_index = a.anim
            nm, frames = self.catalog.cinematic_clip(self.scene_index, a.model, a.anim)
            clip = nm or f"clip {a.anim}"
            clip_frames = frames or a.anim_frames or None
            clip_frame = max(0.0, tick - a.anim_tick)
            if clip_frames:
                clip_frame = min(clip_frame, float(clip_frames - 1))
        override = None
        if not self.source_defaults and a.rep in (1, 2):
            override = "mesh" if a.rep == 1 else "card"
        bsp_name = self.catalog.bsp_names[bsp] if bsp is not None and 0 <= bsp < len(self.catalog.bsp_names) else None
        return Entity(key=f"cs:{self.scene}:{a.object_index}", source="cutscene", label=name, kind=kind,
                      model_tag=a.model, model_name=model_name, position=tuple(float(x) for x in pos),
                      rotation=tuple(float(x) for x in rot), scale=float(scale), variant=int(a.variant), bsp=bsp,
                      bsp_name=bsp_name, scene=self.scene, object_index=a.object_index, clip=clip, clip_frame=clip_frame,
                      default_shown_as="model", override=override,
                      parent_object=a.parent if pose else None, clip_index=clip_index, clip_frames=clip_frames)


def struct_int16(value):
    value &= 0xFFFF
    return value - 0x10000 if value & 0x8000 else value


def _sample(key, tick):
    """src/cinematic.c sample_camera: linear in time from `frm` to `to`, angles by the short way round."""
    frm, to, start, end = key["frm"], key["to"], key["start"], key["end"]
    t = (tick - start) / (end - start) if end > start else 1.0
    t = min(1.0, max(0.0, t))
    out = []
    for i in range(7):
        delta = to[i] - frm[i]
        if 3 <= i <= 5:
            while delta > math.pi:
                delta -= 2 * math.pi
            while delta < -math.pi:
                delta += 2 * math.pi
        out.append(frm[i] + delta * t)
    return out
