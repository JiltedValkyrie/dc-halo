"""The camera edits of a cutscene profile applied to a compiled scene's events (#319). Pure functions, no I/O: build_cinematics.compile_scene calls apply() on the scene's event rows
`(tick, op, arg, aux, v0 .. v7)` right after they are sorted, and records `source_cameras` (the unedited keys) and the apply report in cinematics_report.json, which the editor reads to
show "changed from the original". NO runtime change: src/cinematic.c plays whatever CAMERA events the bin holds.

CAMERA event: arg = the camera id, aux = the BSP, v0..v2 the eye (wu), v3 yaw, v4 pitch, v5 roll, v6 fov (radians), v7 duration in ticks (0 = a cut). A key that comes after an OP_FOCUS is a
RELATIVE camera (its eye is placed from a focus object by level.c): edits and deletes of it are ignored (reported); a first version edits absolute cameras only.

What is applied (profile rows, cutscene_profiles.CAMERA_FIELDS):
  * `cameras` rows, matched by the key's ordinal among the scene's CAMERA events AND its source tick (tick0: a moved bake makes the row stale: ignored, reported);
  * `camera_inserts` rows: new keys;
  * a row that waits for Lead (needs_lead without lead_ok) is NOT applied: reported as refused, the source key stays;
  * the scene keeps a camera at tick 0 (a row that would leave none is ignored), no key past the scene's end, events stay sorted by tick (stable: a cut and a move at one tick keep their order).
"""
from __future__ import annotations

import math

CAMERA = 2
FOCUS = 27
LOOK_LIMIT_DEG = 5.0   # the look direction may move this much before it is "not the same shot" (Lead 2026-11-12; to tune)
# Camera-critical scenes: keep as framed. Scholar's CRITICAL table (docs/archive/campaign/CAMERA_CRITICAL.md, #319), written with the EDITOR's scene ids: the map's cinematic scenes in
# table order, the first three are x10 / x20 / x30 (tools/mapeditor/formats.py EDITOR_SCENES), checked against the baked catalog 2026-11-13:
#   a10 x10 / x20 / x30 (+ x20_handover, compiled, not edited)   a50 rescue = x20          c10 x50 = x10, extraction = x20     c20 insertion = x10    c40 insertion = x10 (#144)
#   d20 insertion = x10, captain = x20 (#147, cutscene_captain)  d40 x70 = x10, x70_legendary = x20, insertion = x30 (the "d40 x30" of the open list), bridge and lose (slots 4 / 5, not edited)
# The bake names a scene by its table name (captain, insertion, ...), the editor by its slot (x20): is_critical() accepts either.
CAMERA_CRITICAL = {"a10": ("x10", "x20", "x30", "x20_handover"), "a50": ("x20",), "c10": ("x10", "x20"), "c20": ("x10",), "c40": ("x10",), "d20": ("x10", "x20"),
                   "d40": ("x10", "x20", "x30", "bridge", "lose")}
EDITOR_SLOTS = ("x10", "x20", "x30")


def scene_slot(map_name, scene):
    """The editor id (x10 / x20 / x30) of a bake scene name on a map (captain on d20 = x20), or the name itself when it has none."""
    try:
        import campaign_maps
        names = [row[0] for row in campaign_maps.cinematic_scenes(campaign_maps.load(str(map_name)))]
    except (ImportError, ValueError, KeyError, AttributeError, OSError):
        return scene
    return EDITOR_SLOTS[names.index(scene)] if scene in names and names.index(scene) < len(EDITOR_SLOTS) else scene


def profile_scene(scene_names, index) -> str:
    """The name profile rows (cameras, camera_inserts, actors) use for the map's compiled scene `index`: the editor slot for the first three (EDITOR_SLOTS: d20's captain, the
    second scene, is x20), a10's names being those slots; a scene past them keeps its own name (d40 bridge / lose, a10 x20_handover: no editor row names them, and
    CAMERA_CRITICAL lists them by that name). #319: the bake matched rows by the table name, so no edit of a non-a10 map reached its bin."""
    return EDITOR_SLOTS[index] if index < len(EDITOR_SLOTS) else scene_names[index]


def is_critical(map_name, scene) -> bool:
    listed = CAMERA_CRITICAL.get(str(map_name or ""), ())
    return scene in listed or (bool(listed) and scene_slot(map_name, scene) in listed)


def forward_vector(yaw_deg, pitch_deg, roll_deg):
    """The camera's forward unit vector: the first column of OpenCE's matrix4x3_rotation_from_angles (tools/mapeditor/formats.opence_rotation; a test pins them equal)."""
    y, p, r = math.radians(yaw_deg), math.radians(pitch_deg), math.radians(roll_deg)
    cr, sr, cp, sp, cy, sy = math.cos(r), math.sin(r), math.cos(p), math.sin(p), math.cos(y), math.sin(y)
    v = (cy * cp, sy * cr - cy * sp * sr, cy * sp * cr + sy * sr)
    n = math.sqrt(sum(c * c for c in v)) or 1.0
    return tuple(c / n for c in v)


def look_angle(a: dict, b: dict) -> float:
    """Degrees between two cameras' look directions (dicts with yaw / pitch / roll in degrees)."""
    fa, fb = forward_vector(a["yaw"], a["pitch"], a["roll"]), forward_vector(b["yaw"], b["pitch"], b["roll"])
    return math.degrees(math.acos(max(-1.0, min(1.0, sum(x * y for x, y in zip(fa, fb))))))


def rule_reasons(source, edited: dict, *, critical=False, is_new=False, deleted=False) -> list:
    """Scholar's "not the same shot" rule, the part the DATA of one key decides (no actors needed): a camera-critical scene, the look direction moving more than LOOK_LIMIT_DEG, the cut
    points changing (a cut retimed, deleted, inserted, or turned into a move or back). `source` / `edited`: dicts with tick, yaw, pitch, roll, duration in degrees / ticks (source None
    for a new key). The editor adds what needs the actors (a subject leaving the 4:3 picture) in camera_edit.shot_check. The BAKE recomputes this from the source key and the row
    instead of trusting the flag the editor wrote (Parity 2026-11-12)."""
    reasons = []
    if critical:
        reasons.append("camera-critical scene: keep as framed")
    src_cut = source is not None and source["duration"] <= 0
    new_cut = edited["duration"] <= 0 and not deleted
    if deleted:
        if src_cut:
            reasons.append("a cut is deleted (the cut points change)")
    elif is_new:
        if new_cut:
            reasons.append("a new cut (the cut points change)")
    elif source is not None:
        if src_cut != new_cut:
            reasons.append("a cut becomes a move (or a move a cut): the cut points change")
        if src_cut and int(edited["tick"]) != int(source["tick"]):
            reasons.append("a cut is retimed (the cut points change)")
    if not deleted and source is not None and not critical:
        angle = look_angle(source, edited)
        if angle > LOOK_LIMIT_DEG:
            reasons.append(f"the look direction moves {angle:.0f} degrees (more than {LOOK_LIMIT_DEG:g}): the look point changes")
    return reasons


def _degrees(c: dict) -> dict:
    return {"tick": int(c["tick"]), "eye": list(c["eye"]), "yaw": math.degrees(c["yaw"]), "pitch": math.degrees(c["pitch"]), "roll": math.degrees(c["roll"]),
            "fov": math.degrees(c["fov"]), "duration": float(c["duration"])}


def _applies(row) -> bool:
    return not row.get("needs_lead") or bool(row.get("lead_ok"))


def source_cameras(events) -> list:
    """The scene's CAMERA events as dicts (radians as in the bin), with `relative` for a key that follows an OP_FOCUS."""
    out, pending = [], False
    for ev in events:
        if ev[1] == FOCUS:
            pending = True
        elif ev[1] == CAMERA:
            out.append({"index": len(out), "tick": int(ev[0]), "camera_id": int(ev[2]), "bsp": int(ev[3]), "eye": [float(x) for x in ev[4:7]], "yaw": float(ev[7]), "pitch": float(ev[8]),
                        "roll": float(ev[9]), "fov": float(ev[10]), "duration": float(ev[11]), "relative": pending})
            pending = False
    return out


def _patched(ev, row):
    out = list(ev)
    if "eye" in row:
        out[4:7] = [float(x) for x in row["eye"]]
    for name, at in (("yaw", 7), ("pitch", 8), ("roll", 9), ("fov", 10)):
        if name in row:
            out[at] = math.radians(float(row[name]))
    if "duration" in row:
        out[11] = float(row["duration"])
    if "tick" in row:
        out[0] = int(row["tick"])
    return tuple(out)


def apply(events, profile, scene: str, duration_tick: int, include_waiting: bool = False, map_name=None):
    """(events, report). events: the compiled rows, already sorted by tick. report: {applied, refused, ignored, inserted, deleted, source_cameras}: lists of short texts.
    include_waiting: the EDITOR's preview applies the rows that wait for Lead too (she sees what maintainers asked for); the bake never does.
    map_name: the map the scene belongs to (the camera-critical list). The bake does NOT trust the row's `needs_lead` flag alone: it recomputes rule_reasons() from the source key and
    the row, and refuses a row with reasons unless Lead cleared it (lead_ok); a hand-edited or buggy row cannot skip the rule. What needs the actors (a subject leaving the picture) is the
    editor's flag, still honoured."""
    rows = {int(r["index"]): r for r in (profile or {}).get("cameras", []) if r.get("scene") == scene}
    inserts = [r for r in (profile or {}).get("camera_inserts", []) if r.get("scene") == scene]
    report = {"applied": [], "refused": [], "ignored": [], "inserted": 0, "deleted": 0, "source_cameras": source_cameras(events)}
    if not rows and not inserts:
        return list(events), report
    relative = {c["index"]: c["relative"] for c in report["source_cameras"]}
    by_index = {c["index"]: c for c in report["source_cameras"]}
    scene_bsps = {c["bsp"] for c in report["source_cameras"]}
    critical = is_critical(map_name, scene)

    def waits(row, source, is_new=False):
        """(True, reasons) when the row must not be baked yet: it carries needs_lead, or the rule recomputed from the data finds a reason, and Lead has not cleared it."""
        fields = {k: row[k] for k in ("tick", "eye", "yaw", "pitch", "roll", "fov", "duration") if k in row}
        edited = {**(source or {"tick": 0, "eye": [0, 0, 0], "yaw": 0.0, "pitch": 0.0, "roll": 0.0, "fov": 60.0, "duration": 0.0}), **fields}
        reasons = rule_reasons(source, edited, critical=critical, is_new=is_new, deleted=bool(row.get("deleted")))
        flagged = bool(row.get("needs_lead"))
        return (flagged or bool(reasons)) and not row.get("lead_ok"), reasons
    at_zero = sum(1 for c in report["source_cameras"] if c["tick"] == 0)
    out, ordinal = [], -1
    for ev in events:
        if ev[1] != CAMERA:
            out.append(ev)
            continue
        ordinal += 1
        row = rows.get(ordinal)
        if row is None:
            out.append(ev)
            continue
        name = f"{scene} camera #{ordinal} (tick {ev[0]})"
        if int(row.get("tick0", -1)) != int(ev[0]):
            report["ignored"].append(f"{name}: the profile row was made for a key at tick {row.get('tick0')} (the cutscene changed): not applied")
            out.append(ev)
        elif not include_waiting and waits(row, _degrees(by_index[ordinal]))[0]:
            why = "; ".join(waits(row, _degrees(by_index[ordinal]))[1]) or "marked by the editor"
            report["refused"].append(f"{name}: waiting for Lead (not the same shot: {why}): not applied")
            out.append(ev)
        elif relative.get(ordinal):
            report["ignored"].append(f"{name}: a relative (focus object) camera is not editable yet: not applied")
            out.append(ev)
        else:
            leaves = row.get("deleted") or ("tick" in row and int(row["tick"]) != 0)
            if ev[0] == 0 and leaves and at_zero <= 1:
                report["ignored"].append(f"{name}: it is the scene's only camera at tick 0: not applied")
                out.append(ev)
                continue
            if "tick" in row and int(row["tick"]) > duration_tick and not row.get("deleted"):
                report["ignored"].append(f"{name}: tick {row['tick']} is past the scene's end ({duration_tick}): not applied")
                out.append(ev)
                continue
            if ev[0] == 0 and leaves:
                at_zero -= 1
            if row.get("deleted"):
                report["deleted"] += 1
                report["applied"].append(f"{name}: deleted")
                continue
            out.append(_patched(ev, row))
            report["applied"].append(f"{name}: changed ({', '.join(k for k in ('tick', 'eye', 'yaw', 'pitch', 'roll', 'fov', 'duration') if k in row)})")
    next_id = max([c["camera_id"] for c in report["source_cameras"]] + [0]) + 1
    for row in inserts:
        name = f"{scene} new camera (tick {row.get('tick')})"
        if not include_waiting and waits(row, None, True)[0]:
            why = "; ".join(waits(row, None, True)[1]) or "marked by the editor"
            report["refused"].append(f"{name}: waiting for Lead (not the same shot: {why}): not applied")
        elif int(row.get("bsp", -1)) not in scene_bsps:
            report["ignored"].append(f"{name}: BSP {row.get('bsp')} is not one of the BSPs the scene's cameras use ({sorted(scene_bsps)}): not applied")
        elif int(row["tick"]) > duration_tick:
            report["ignored"].append(f"{name}: tick {row['tick']} is past the scene's end ({duration_tick}): not applied")
        else:
            out.append((int(row["tick"]), CAMERA, next_id, int(row["bsp"]), *[float(x) for x in row["eye"]], math.radians(float(row["yaw"])), math.radians(float(row["pitch"])),
                        math.radians(float(row["roll"])), math.radians(float(row["fov"])), float(row["duration"])))
            next_id += 1
            report["inserted"] += 1
            report["applied"].append(f"{name}: inserted")
    return sorted(out, key=lambda ev: ev[0]), report
