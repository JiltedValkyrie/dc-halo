"""Camera keyframe editing (#319 B): the editor's view of a cutscene's camera keys, the edits on top of the source, and Scholar's "not the same shot" check. No Qt, no GL.

The source keys are the unedited CAMERA events of the scene (cinematics_report.json `source_cameras`, written by build_cinematics; a bin built before that has none, then the bin's own
cameras stand in and `originals_known` is False). The edits are the profile's `cameras` / `camera_inserts` rows (tools/assets/cutscene_profiles.py); they are applied with the SAME
function the bake uses (tools/assets/camera_overrides.apply), so what the editor shows is what the bin will hold. Units in the profile and here: wu, DEGREES, ticks.

Scholar's rule (2026-11-12, Lead): keep the subject in frame, the eye line and reveal target on the same screen point, the same cut points and the same side of the line; change
distance, height and move speed only. A change that alters who is framed or where the look points is "not the same shot": it carries `needs_lead` and the bake does not apply it until Lead
clears it. Camera-critical scenes (CAMERA_CRITICAL) are needs_lead whatever the edit. The checks here are what the data lets the editor detect: subjects leaving the frame, the look
direction moving more than LOOK_LIMIT_DEG, a cut key retimed / deleted / inserted / turned into a move (or the other way).
"""
from __future__ import annotations

import math
from dataclasses import dataclass, field

import numpy as np

from . import ensure_asset_tools

ensure_asset_tools()
import camera_overrides as CO  # noqa: E402
import cutscene_profiles as cp  # noqa: E402

LOOK_LIMIT_DEG = CO.LOOK_LIMIT_DEG          # the look direction may move this much before it is "not the same shot" (Lead 2026-11-12; to tune)
CAMERA_CRITICAL = CO.CAMERA_CRITICAL        # keep as framed: d20 x20 (Keyes, #147) and c40 x10 (the Chief turns, #144); Scholar extends it when she has the other scene ids (camera_overrides.py)
FOCUS = CO.FOCUS


@dataclass
class KeyView:
    """One row of the Cameras list: a source key with its edit, a deleted key, or a new key."""
    index: "int | None"            # the source key's ordinal (what the profile row names); None for a new key
    tick: int
    camera_id: int
    bsp: int
    eye: tuple
    yaw: float                     # degrees
    pitch: float
    roll: float
    fov: float
    duration: float
    source: "dict | None" = None   # the unedited key (degrees) or None for a new key
    changed: tuple = ()            # field names that differ from the source
    deleted: bool = False
    relative: bool = False         # follows an OP_FOCUS: not editable yet
    new: bool = False
    needs_lead: bool = False
    lead_ok: bool = False
    row: "dict | None" = None      # the profile row (edit or insert) behind it

    @property
    def waiting(self):
        return self.needs_lead and not self.lead_ok

    @property
    def is_cut(self):
        return self.duration <= 0.0

    @property
    def arrive(self):
        return self.tick + max(0.0, self.duration)


def key_degrees(key: dict) -> dict:
    """A source_cameras entry (radians) as the editor shows it."""
    return {"tick": int(key["tick"]), "camera_id": int(key["camera_id"]), "bsp": int(key["bsp"]), "eye": tuple(float(x) for x in key["eye"]), "yaw": math.degrees(key["yaw"]),
            "pitch": math.degrees(key["pitch"]), "roll": math.degrees(key["roll"]), "fov": math.degrees(key["fov"]), "duration": float(key["duration"]),
            "relative": bool(key.get("relative"))}


def source_events(source_cameras) -> list:
    """The source keys as compiled-event tuples (a synthetic OP_FOCUS before a relative key, so camera_overrides.apply sees what the bake sees)."""
    out = []
    for c in source_cameras:
        if c.get("relative"):
            out.append((int(c["tick"]), FOCUS, 0, 0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0))
        out.append((int(c["tick"]), CO.CAMERA, int(c["camera_id"]), int(c["bsp"]), *[float(x) for x in c["eye"]], float(c["yaw"]), float(c["pitch"]), float(c["roll"]), float(c["fov"]),
                    float(c["duration"])))
    return out


def source_from_events(raw_events) -> list:
    """source_cameras-style dicts from timeline raw rows `(tick, op, arg, aux, (v0..v7))` (the stand-in when the bin has no report)."""
    out, pending = [], False
    for tick, op, arg, aux, v in raw_events:
        if op == FOCUS:
            pending = True
        elif op == CO.CAMERA:
            out.append({"index": len(out), "tick": int(tick), "camera_id": int(arg), "bsp": int(aux), "eye": [float(x) for x in v[0:3]], "yaw": float(v[3]), "pitch": float(v[4]),
                        "roll": float(v[5]), "fov": float(v[6]), "duration": float(v[7]), "relative": pending})
            pending = False
    return out


def effective(source_cameras, profile, scene, ticks):
    """(camera rows as the timeline wants them (tick, op, arg, aux, (v0..v7)), the camera_overrides report) for the profile's edits of `scene`. The editor PREVIEWS the edits that wait for
    Lead too (include_waiting): she sees and pilots what she asked for; the bake applies only what Lead has cleared."""
    events, report = CO.apply(source_events(source_cameras), profile, scene, int(ticks), include_waiting=True)
    rows = [(int(e[0]), e[1], int(e[2]), int(e[3]), tuple(float(x) for x in e[4:12])) for e in events if e[1] == CO.CAMERA]
    return rows, report


def key_views(source_cameras, profile, scene) -> list:
    """The Cameras list: every source key (edited, deleted, or as it is) in tick order, then the new keys. Edits are shown even when they wait for Lead (the editor shows what she asked
    for; the bake does not apply it)."""
    rows = {int(r["index"]): r for r in profile.get("cameras", []) if r.get("scene") == scene}
    views = []
    for c in source_cameras:
        src = key_degrees(c)
        row = rows.get(int(c["index"]))
        fields = dict(tick=src["tick"], eye=src["eye"], yaw=src["yaw"], pitch=src["pitch"], roll=src["roll"], fov=src["fov"], duration=src["duration"])
        changed = ()
        if row:
            for name in cp.CAMERA_FIELDS:
                if name in row:
                    fields[name] = tuple(row[name]) if name == "eye" else row[name]
            changed = tuple(name for name in cp.CAMERA_FIELDS if name in row and (tuple(row[name]) if name == "eye" else row[name]) != src[name])
        views.append(KeyView(int(c["index"]), fields["tick"], src["camera_id"], src["bsp"], tuple(fields["eye"]), fields["yaw"], fields["pitch"], fields["roll"], fields["fov"],
                             fields["duration"], src, changed, bool(row and row.get("deleted")), src["relative"], False, bool(row and row.get("needs_lead")),
                             bool(row and row.get("lead_ok")), row))
    for row in profile.get("camera_inserts", []):
        if row.get("scene") == scene:
            views.append(KeyView(None, int(row["tick"]), 0, int(row["bsp"]), tuple(row["eye"]), row["yaw"], row["pitch"], row["roll"], row["fov"], row["duration"], None, (), False, False, True,
                                 bool(row.get("needs_lead")), bool(row.get("lead_ok")), row))
    views.sort(key=lambda v: (v.tick, v.index if v.index is not None else 10 ** 6))
    return views


def is_critical(map_id, scene) -> bool:
    return CO.is_critical(map_id, scene)


look_angle = CO.look_angle   # the bake and the editor measure the look direction the same way


def _unit(v):
    v = np.asarray(v, np.float64)
    n = float(np.linalg.norm(v))
    return v / n if n > 1e-12 else v


def _forward(yaw_deg, pitch_deg, roll_deg):
    from . import formats as F
    f, u = F.forward_up(math.radians(yaw_deg), math.radians(pitch_deg), math.radians(roll_deg))
    return _unit(f), _unit(u)


def in_frame(cam: dict, point, aspect=4.0 / 3.0) -> bool:
    """Is the world point inside the camera's picture (the port's projection: the horizontal angle 2 atan(0.85 tan(fov / 2)), 4:3)?"""
    f, u = _forward(cam["yaw"], cam["pitch"], cam["roll"])
    r = _unit(np.cross(f, u))
    d = np.asarray(point, np.float64) - np.asarray(cam["eye"], np.float64)
    depth = float(d @ f)
    if depth <= 0.05:
        return False
    half_h = math.tan(0.5 * 2.0 * math.atan(0.85 * math.tan(math.radians(cam["fov"]) * 0.5)))
    half_v = half_h / aspect
    return abs(float(d @ r)) <= half_h * depth and abs(float(d @ u)) <= half_v * depth


@dataclass
class Check:
    same_shot: bool
    reasons: list = field(default_factory=list)


def shot_check(source: "dict | None", edited: dict, subjects, *, critical=False, is_new=False, deleted=False) -> Check:
    """Scholar's rule for one key. `source`/`edited`: degree dicts with eye, yaw, pitch, roll, fov, duration, tick. `subjects`: [(label, world point)] the shot frames at the key's arrival
    (the actors alive then). Returns the reasons it is NOT the same shot (an empty list = the same shot). A new key is judged by its cut / not cut and its subjects."""
    reasons = CO.rule_reasons(source, edited, critical=critical, is_new=is_new, deleted=deleted)   # the rules the data of one key decides: the bake recomputes the same
    if not deleted and source is not None:
        for label, point in subjects:
            if in_frame(source, point) and not in_frame(edited, point):
                reasons.append(f"{label} leaves the frame")
    elif not deleted and is_new and subjects:
        if not any(in_frame(edited, p) for _l, p in subjects):
            reasons.append("none of the shot's subjects is in the frame")
    return Check(not reasons, reasons)
