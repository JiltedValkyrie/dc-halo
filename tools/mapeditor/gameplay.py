"""Gameplay layers of a level: what the Dreamcast campaign package holds, shown where it is.

Reads `campaign/<map>.dccp` (DCAM, the file `src/campaign.c campaign_load` reads; parsed by tools/assets/convert_campaign.py
read_package so there is one format definition), `campaign/runtime_audit.json` (the spawn manifest with encounter / squad /
unit names) and `campaign/inventory.json` (encounter, squad and object names). Nothing here is a second interpretation of
the Xbox scenario: a marker is a row of the package the console loads.

Layers (View > Show): encounters (AI spawns with their waypoints), triggers (trigger volumes, BSP-switch volumes), events
(script events of the compiled tracks, anchored at what they act on), doors (device machines), starts (cutscene flags
and the per-BSP start points). Pickups are the equipment / weapon placements the level already lists (the runtime's
`populate_pickups` substring rule decides which rows are pickups: see pickup_kind).

Entities: `source == "gameplay"`, keys gp:spawn:<id> gp:volume:<i> gp:door:<i> gp:point:<i> gp:event:<instruction index>.
A spawn carries the unit's model tag, so the viewport draws the actual grunt / marine at its starting location.

OpenCE trace: `source/ai/encounters.c` (squads are placed at their starting locations by `ai_place`), `source/scenario/
scenario_trigger_volumes.c scenario_trigger_volume_test_point` (open-interval box test, mirrored by campaign_contains),
`source/hs/` scripts (what convert_campaign.py compiles into tracks). The Dreamcast package keeps the first N starting
locations per squad (max listed difficulty count) and the first 8 command-list points: that is what is shown.
"""
from __future__ import annotations

import json
from dataclasses import dataclass, field

import numpy as np

from . import ensure_asset_tools

ensure_asset_tools()
import convert_campaign as cc  # noqa: E402

from .catalog import Entity  # noqa: E402

NONE = 0xFFFFFFFF
LAYERS = (("encounters", "Encounters (AI spawns)"), ("triggers", "Trigger volumes"), ("events", "Script events"),
          ("doors", "Doors and devices"), ("starts", "Start points and flags"), ("skulls", "Skull places"),
          ("mpstarts", "Multiplayer starts"))
LAYER_TITLE = dict(LAYERS)
EVENT_NAMES = tuple(cc.EVENT)                      # index = CAMP_* event type
OP_NAMES = tuple(cc.OPS)
PRED_NAMES = tuple(cc.PRED)
OP_EVENT, OP_WAIT, OP_DELAY, OP_SET, OP_BRANCH = (cc.OPS[n] for n in ("event", "wait", "delay", "set", "branch"))
PRED_VOLUME = cc.PRED["volume"]
KIND_NAMES = ("crew", "marine", "grunt", "jackal", "elite", "hunter")          # convert_campaign.py kind token order
FACTION_NAMES = {0: "neutral", 1: "human", 2: "covenant"}
COLOR = {"human": (120, 200, 255), "covenant": (255, 130, 120), "neutral": (210, 210, 220),
         "triggers": (90, 220, 230), "switch": (250, 200, 90), "events": (230, 160, 255), "doors": (255, 210, 120),
         "starts": (160, 255, 160), "skulls": (255, 120, 220), "mpstarts": (255, 200, 90)}
# src/level.c populate_pickups: the first substring that matches the model's tag name decides the pickup kind.
PICKUP_RULES = (("health", "health pack"), ("grenade", "grenades"), ("assault rifle ammo", "rifle ammo"),
                ("pistol ammo", "pistol ammo"), ("assault rifle", "assault rifle"), ("pistol", "pistol"))


def pickup_kind(model_name: str) -> str | None:
    """What src/level.c populate_pickups makes of an equipment/weapon .pl row (None: not a pickup at runtime)."""
    name = model_name or ""
    for token, kind in PICKUP_RULES:
        if token in name:
            return kind
    return None


@dataclass
class Marker:
    """The gameplay-specific part of an Entity (Entity.marker)."""
    layer: str
    group: tuple                          # Outliner path under the layer title, e.g. ('cryo_tech', 'tech')
    details: list                         # [(label, value)] read-only rows for Details
    text: str                             # label badge: SPAWN, TRIGGER, EVENT, DOOR, START
    color: tuple = (210, 210, 220)
    lmin: tuple = (-0.25, -0.25, 0.0)     # local bounds (volumes: 0..extent in the volume frame)
    lmax: tuple = (0.25, 0.25, 0.5)
    matrix: "np.ndarray | None" = None    # overrides Entity.matrix() (volumes: basis columns + origin)
    points: tuple = ()                    # waypoint polyline (world), after the entity position
    bsps: tuple = ()                      # BSP indices the marker belongs to
    spawn_id: "int | None" = None
    encounter: str = ""
    squad: str = ""
    switch: "tuple | None" = None         # (source bsp, destination bsp) for a BSP-switch volume
    baked_offset: tuple = (0.0, 0.0, 0.0)  # an AI spawn: the offset the package was last baked with (runtime_audit.json `offset`); the rebake check compares it with the profile's


def cstr(raw) -> str:
    return bytes(raw).split(b"\0", 1)[0].decode("ascii", "replace")


def _short(path: str) -> str:
    return (path or "").split("\\")[-1]


def volume_frame(record):
    """(origin (3,), M (3,3) with columns forward/left/up, extent (3,)) of a DCAM volume row (the baked inverse basis is
    inverted back; for unit axes it is the transpose)."""
    name, *values = record
    origin = np.array(values[0:3], np.float64)
    inverse = np.array(values[3:12], np.float64).reshape(3, 3)
    extent = np.array(values[12:15], np.float64)
    try:
        m = np.linalg.inv(inverse)
    except np.linalg.LinAlgError:
        m = inverse.T
    return origin, m, extent


def volume_corners(record):
    origin, m, extent = volume_frame(record)
    bits = np.array([[i & 1, (i >> 1) & 1, (i >> 2) & 1] for i in range(8)], np.float64)
    return origin[None, :] + (bits * extent[None, :]) @ m.T


def _bsp_of(pos, bsp, bsps_of_point):
    return (int(bsp),) if bsp != NONE and bsp is not None else tuple(bsps_of_point(pos))


def build_entities(package, audit, inventory, bsp_names, bsps_of_point, model_names=None):
    """Entities of every gameplay layer. `bsps_of_point(pos) -> iterable of BSP indices` (the render-chunk test the .pl
    uses); `model_names` {tag: name} for spawn labels when the audit has no unit path."""
    model_names = model_names or {}
    manifest = (audit or {}).get("spawns") or []
    encounters = inventory.get("encounters", [])
    object_names = inventory.get("object names", [])
    names = list(bsp_names)

    def bsp_name(b):
        return names[b] if 0 <= b < len(names) else None

    def make(key, kind, label, pos, rot, marker, model_tag=None, model_name=""):
        bsps = marker.bsps
        b = bsps[0] if bsps else None
        return Entity(key=key, source="gameplay", label=label, kind=kind, model_tag=model_tag, model_name=model_name,
                      position=tuple(float(v) for v in pos), rotation=tuple(float(v) for v in rot), bsp=b, bsp_name=bsp_name(b) if b is not None else None,
                      default_shown_as="model", in_campaign=True, marker=marker)

    out = []
    # -- spawns ---------------------------------------------------------------------------------------------------
    spawns = package.get("spawns", [])
    spawn_pos = {}
    for row in spawns:
        sid, ei, si, platoon, model, variant, bsp, kind, faction, x, y, z, yaw, wpn, *rest = row
        wps = rest[:24]
        flags = rest[24] if len(rest) > 24 else 0
        entry = manifest[sid] if sid < len(manifest) else {}
        baked_offset = (0.0, 0.0, 0.0)
        baked = entry.get("offset")     # #320 D2: the package holds the MOVED start; the scenario position is that minus what the last bake added (State.resolve adds the profile's live offset)
        if isinstance(baked, (list, tuple)) and len(baked) == 3:
            x, y, z = x - float(baked[0]), y - float(baked[1]), z - float(baked[2])
            baked_offset = tuple(float(v) for v in baked)
        enc = entry.get("encounter") or (encounters[ei]["name"] if ei < len(encounters) else f"encounter {ei}")
        squads = encounters[ei].get("squads", []) if ei < len(encounters) else []
        squad = entry.get("squad") or (squads[si]["name"] if si < len(squads) else f"squad {si}")
        unit = _short(entry.get("unit") or model_names.get(model, "")) or (KIND_NAMES[kind] if kind < len(KIND_NAMES) else "unit")
        fac = FACTION_NAMES.get(faction, str(faction))
        points = tuple(tuple(wps[k * 3:k * 3 + 3]) for k in range(int(wpn)))
        details = [("Encounter", enc), ("Squad", squad), ("Spawn id", sid), ("Unit", entry.get("unit") or model_names.get(model, str(model))),
                   ("Faction", fac), ("Kind", KIND_NAMES[kind] if kind < len(KIND_NAMES) else str(kind)),
                   ("Waypoints", f"{int(wpn)} (first 8 command-list points)" if wpn else "none"),
                   ("BSP", bsp_name(bsp) or str(bsp))]
        if platoon != NONE:
            details.append(("Platoon", platoon))
        if flags & cc.SPAWN_FLAG_DISABLED:
            details.append(("In the baked package", "disabled"))
        baked_lod = (flags >> cc.SPAWN_LOD_SHIFT) & 3
        if baked_lod in (1, 2):
            details.append(("Baked LOD", "High" if baked_lod == 1 else "Low"))
        marker = Marker("encounters", (enc, squad), details, "SPAWN", COLOR.get(fac, COLOR["neutral"]), points=points,
                        bsps=(int(bsp),), spawn_id=int(sid), encounter=enc, squad=squad, baked_offset=baked_offset)
        spawn_pos[sid] = ((x, y, z), int(bsp))
        out.append(make(f"gp:spawn:{sid}", "spawn", f"{unit}  {enc}/{squad} #{sid}", (x, y, z), (yaw, 0.0, 0.0), marker,
                        model_tag=int(model) if model != NONE else None, model_name=model_names.get(model, entry.get("unit", ""))))
    # -- volumes --------------------------------------------------------------------------------------------------
    volumes = package.get("volumes", [])
    switches = {s[0]: (s[1], s[2]) for s in package.get("switches", [])}
    tracks = package.get("tracks", [])
    instructions = package.get("instructions", [])
    predicates = package.get("predicates", [])
    volume_tracks = {}
    for ti, (start, count, gate, tname) in enumerate(tracks):
        tname = cstr(tname)
        for pc in range(start, start + count):
            if pc >= len(instructions):
                break
            op, a, b, c, value = instructions[pc]
            span = (a, b) if op in (OP_WAIT, OP_DELAY, OP_BRANCH) else (b, c) if op == OP_SET else None
            if span is None:
                continue
            for p in predicates[span[0]:span[0] + span[1]]:
                if p[0] == PRED_VOLUME:
                    volume_tracks.setdefault(int(p[1]), []).append(tname)
    volume_centre = {}
    for vi, record in enumerate(volumes):
        name = cstr(record[0])
        origin, m, extent = volume_frame(record)
        centre = origin + m @ (extent * 0.5)
        corners = volume_corners(record)
        bsps = sorted({b for c in corners for b in bsps_of_point(c)} | set(bsps_of_point(centre)))
        mat = np.eye(4)
        mat[:3, :3] = m
        mat[:3, 3] = origin
        details = [("Trigger volume", name), ("Size", " x ".join(f"{v:.2f}" for v in extent) + " wu"),
                   ("Used by tracks", ", ".join(sorted(set(volume_tracks.get(vi, [])))) or "none")]
        sw = switches.get(vi)
        if sw is not None:
            details.append(("BSP switch", f"{bsp_name(sw[0]) or sw[0]} -> {bsp_name(sw[1]) or sw[1]}"))
        marker = Marker("triggers", ("BSP switches",) if sw else ("Trigger volumes",), details, "SWITCH" if sw else "TRIGGER",
                        COLOR["switch"] if sw else COLOR["triggers"], lmin=(0.0, 0.0, 0.0), lmax=tuple(extent), matrix=mat,
                        bsps=tuple(bsps), switch=sw)
        volume_centre[vi] = (tuple(centre), bsps[0] if bsps else None)
        out.append(make(f"gp:volume:{vi}", "trigger", name, centre, (0.0, 0.0, 0.0), marker))
    # -- points ---------------------------------------------------------------------------------------------------
    points = package.get("points", [])
    point_pos = {}
    for pi, (raw, x, y, z, yaw, pitch, bsp) in enumerate(points):
        name = cstr(raw)
        start = name.startswith("__start_")
        bsps = _bsp_of((x, y, z), bsp, bsps_of_point)
        label = f"Start of {bsp_name(int(name[8:])) or name[8:]}" if start else name
        details = [("Point", name), ("Yaw", f"{yaw:.3f} rad"), ("BSP", bsp_name(bsps[0]) if bsps else "?"),
                   ("Role", "player start of this BSP (level select, BSP switch)" if start else "cutscene flag (teleport target / script marker)")]
        marker = Marker("starts", ("Player starts",) if start else ("Cutscene flags",), details, "START" if start else "FLAG",
                        COLOR["starts"], bsps=tuple(bsps))
        point_pos[pi] = ((x, y, z), bsps[0] if bsps else None)
        out.append(make(f"gp:point:{pi}", "start" if start else "flag", label, (x, y, z), (yaw, pitch, 0.0), marker))
    # -- doors ----------------------------------------------------------------------------------------------------
    door_pos = {}
    groups = package.get("groups", [])
    machine_types = ("door", "platform", "gear")

    def group_label(index):
        if index == 0xFFFFFFFF or index >= len(groups):
            return "none"
        return f"{cstr(groups[index][0])} (initial {groups[index][1]:.2f})"
    for di, row in enumerate(package.get("doors", [])):
        object_name, model, bsp, flags, x, y, z, yaw, radius, height, position, power = row[:12]   # v4 rows carry more, see DOOR_ROW
        nm = object_names[object_name]["name"] if object_name < len(object_names) else f"device {object_name}"
        bsps = _bsp_of((x, y, z), bsp, bsps_of_point)
        details = [("Device", nm), ("Object id", object_name), ("Door collider", "yes" if flags & 1 else "no"),
                   ("Automatic", "yes" if flags & 2 else "no"), ("Initial position", f"{position:.2f}"), ("Power", f"{power:.2f}"),
                   ("Collider", f"radius {radius:.2f}, height {height:.2f} wu"), ("Model", model_names.get(model, str(model)))]
        if len(row) >= 32:   # DCAM v4: the machine tag and placement
            mtype, mflags, dflags, power_group, position_group = row[12], row[13], row[14], row[16], row[17]
            details[3] = ("Automatic", "yes" if mtype == 0 and not mflags & 1 else "no")
            details += [("Type", machine_types[mtype] if mtype < len(machine_types) else str(mtype)),
                        ("Groups", f"power {group_label(power_group)}, position {group_label(position_group)}"),
                        ("Placement", ", ".join(n for bit, n in ((1, "initially open"), (2, "initially off"), (4, "change once"),
                                                               (8, "reversed"), (16, "not usable")) if dflags & bit) or "default")]
        marker = Marker("doors", ("Doors",) if flags & 1 else ("Devices",), details, "DOOR" if flags & 1 else "DEVICE",
                        COLOR["doors"], lmin=(-radius, -radius, 0.0), lmax=(radius, radius, height), bsps=tuple(bsps))
        door_pos[object_name] = ((x, y, z), bsps[0] if bsps else None)
        out.append(make(f"gp:door:{di}", "door", nm, (x, y, z), (yaw, 0.0, 0.0), marker))
    # -- events ---------------------------------------------------------------------------------------------------
    first_spawn = {}
    for row in spawns:
        first_spawn.setdefault((row[1], None), row[0])
        first_spawn.setdefault((row[1], row[2]), row[0])
    for ti, (start, count, gate, tname) in enumerate(tracks):
        tname = cstr(tname)
        anchor = None
        for pc in range(start, start + count):
            if pc >= len(instructions):
                break
            op, a, b, c, value = instructions[pc]
            if op in (OP_WAIT, OP_DELAY, OP_BRANCH):
                for p in predicates[a:a + b]:
                    if p[0] == PRED_VOLUME and int(p[1]) in volume_centre:
                        anchor = volume_centre[int(p[1])]
                continue
            if op != OP_EVENT:
                continue
            etype = EVENT_NAMES[a] if a < len(EVENT_NAMES) else str(a)
            target, where = None, ""
            if etype in ("spawn", "erase", "kill"):
                enc, scope, child = b & 65535, b >> 30, (b >> 16) & 255
                sid = first_spawn.get((enc, child if scope == 2 else None))
                ename = encounters[enc]["name"] if enc < len(encounters) else f"encounter {enc}"
                where = ename + (f"/squad {child}" if scope == 2 else f"/platoon {child}" if scope == 1 else "")
                target = spawn_pos.get(sid)
            elif etype == "teleport":
                target = point_pos.get(b)
                where = cstr(points[b][0]) if b < len(points) else str(b)
            elif etype == "door":
                target = door_pos.get(b)
                where = (object_names[b]["name"] if b < len(object_names) else str(b)) + f" -> {('open', 'close', 'toggle')[c] if c < 3 else c}"
            elif etype == "wake":
                where = cstr(tracks[b][3]) if b < len(tracks) else str(b)
            elif etype == "bsp":
                where = bsp_name(b) or str(b)
            elif etype == "movie":
                where = ("x10", "x20", "x30")[b] if b < 3 else str(b)
            elif etype in ("music", "dialogue"):
                where = f"tag {b}"
            elif etype == "objective":
                where = f"objective {b}"
            elif etype == "equipment":
                where = f"spawn {b}" if b != NONE else ""
            elif etype == "object":
                where = (object_names[b]["name"] if b < len(object_names) else str(b)) + (" (remove)" if c else " (create)")
            if target is not None:
                anchor = target
            if anchor is None:
                continue          # nothing in this track has a place yet (a bare 'checkpoint' at the top): not shown
            pos, bsp = anchor
            details = [("Event", etype), ("Track", tname), ("Instruction", pc), ("Target", where or "-"),
                       ("Anchored at", "its target" if target is not None else "the track's last trigger volume / target"),
                       ("Value", f"{value:g}")]
            marker = Marker("events", (tname,), details, etype.upper(), COLOR["events"], bsps=(bsp,) if bsp is not None else ())
            out.append(make(f"gp:event:{pc}", "event", f"{etype} {where}".strip() + f"  ({tname})", pos, (0.0, 0.0, 0.0), marker))
    return out


def script_objects(package, inventory) -> dict:
    """{scenario object name: {'create', 'destroy'}} of the 'object' events of every compiled track (convert_campaign.py
    emits one per object_create / object_create_anew / object_destroy of a named object; aux 1 = destroy). The editor asks
    before removing one of these from the game: the mission script expects it."""
    object_names = inventory.get("object names", [])
    kind = cc.EVENT["object"]
    out = {}
    for op, a, b, c, _value in package.get("instructions", []):
        if op != OP_EVENT or a != kind:
            continue
        name = object_names[b]["name"] if 0 <= b < len(object_names) else None
        if name:
            out.setdefault(name, set()).add("destroy" if c else "create")
    return out


def _dccp_rel(paths):
    return f"campaign/{getattr(paths, 'map_id', 'a10')}.dccp"


def load_script_objects(catalog) -> dict:
    """script_objects() of `catalog`'s campaign package (empty when it is not built)."""
    package_path = catalog.paths.file(_dccp_rel(catalog.paths))
    if not package_path.is_file():
        return {}
    return script_objects(cc.read_package(package_path), catalog.inventory)


def skull_entities(catalog, places=None):
    """One Entity per skull place of this map (layer 'skulls', key gp:skull:<skull id>): the pickup's position with its reach readout.
    The only editable gameplay marker (tools/mapeditor/skulls.py saves it); `places` is the json list (default: read it)."""
    from . import skulls as SK
    if places is None:
        _names, places = SK.load()
    map_id = getattr(catalog, "map_id", None)
    names = list(catalog.bsp_names)
    ball = next((tag for tag, info in getattr(catalog, "models", {}).items() if info.name == "weapons" + chr(92) + "ball" + chr(92) + "ball"), None)   # tools/assets/skull_model.py appended it
    out = []
    for p in SK.for_map(places, map_id):
        bsp = int(p["bsp"])
        bname = names[bsp] if 0 <= bsp < len(names) else None
        floor_z, dist, ok = _skull_reach(catalog, bname, p)
        details = [("Skull", p["skull"].replace("_", " ").title()), ("Position", f"x {p['x']:g}   y {p['y']:g}   z {p['z']:g}"),
                   ("Confidence", p["confidence"]), ("Source", p["source"]),
                   ("Floor under it", "unknown" if floor_z is None else f"{floor_z:.2f} wu"),
                   ("Pickup reach", "unknown" if dist is None else f"{dist:.2f} wu from the pill middle ({'in reach' if ok else 'OUT OF REACH, over 0.55 wu'})"),
                   ("Move", "right click the floor > Move skull here, or press K over the floor; Edit > Edit skull place types x y z and the BSP")]
        marker = Marker("skulls", ("Skull places",), details, "SKULL" if ok or dist is None else "SKULL?",
                        COLOR["skulls"] if ok or dist is None else (255, 70, 70), bsps=(bsp,) if bname else ())
        title = p["skull"].replace("_", " ").title()
        out.append(Entity(key=f"gp:skull:{p['skull']}", source="gameplay", label=f"{title} skull ({p['confidence']})", kind="skull", model_tag=ball, model_name="weapons" + chr(92) + "ball" + chr(92) + "ball" if ball is not None else "",
                          position=(float(p["x"]), float(p["y"]), float(p["z"])), rotation=(0.0, 0.0, 0.0), bsp=bsp if bname else None,
                          bsp_name=bname, default_shown_as="model", in_campaign=True, marker=marker))
    return out


def _skull_reach(catalog, bsp_name, place):
    """(floor z, distance, ok) from the baked collision of the BSP, (None, None, False) when it is not built."""
    from . import skulls as SK
    try:
        import arena_bake as ab
        path = catalog.paths.file(f"bsp/{bsp_name}.dcc")
        if not bsp_name or not path.is_file():
            return None, None, False
        coll = ab.Coll(path)
        return SK.reach(place, SK.floor_under(coll, place["x"], place["y"], place["z"]))
    except Exception:   # noqa: BLE001 - the readout is a convenience, never a reason to lose the layer
        return None, None, False


def load(catalog):
    """Entities of every layer for `catalog` (the skull places always; the rest empty when the campaign package is not built)."""
    paths = catalog.paths
    package_path = paths.file(_dccp_rel(paths))
    ents = []
    if package_path.is_file():
        package = cc.read_package(package_path)
        audit_path = paths.file("campaign/runtime_audit.json")
        audit = json.loads(audit_path.read_text(encoding="utf-8")) if audit_path.is_file() else {}
        model_names = {tag: info.name for tag, info in getattr(catalog, "models", {}).items()}
        ents = build_entities(package, audit, catalog.inventory, catalog.bsp_names, catalog.bsps_of_point, model_names)
    try:
        ents += skull_entities(catalog)
    except Exception as error:   # noqa: BLE001 - a damaged skull_places.json must not stop the editor
        catalog.warnings.append(f"skull places unavailable: {error}")
    return ents
