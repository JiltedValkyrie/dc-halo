"""Plain-text world positions for the viewport (#121): where the camera is and what was clicked, in the game's own numbers.

The editor world IS the game world: Z up, +X forward at yaw 0, +Y left, positions in world units (1 wu = 3.048 m), no flip. A placement's
position is the scenario / .pl float (src/level.c placement_t.pos, the serial log, FEATURE_GAPS rows such as the Jeffrey hatch at
-54.79, -17.01, 2.04). Yaw is Halo's: radians in the log, shown here in degrees, 0 = +X, counter-clockwise from above (the hatch start point
faces the door at -90). No Qt here: tests/test_mapeditor_readout.py runs it everywhere. Editor only: no game RAM, VRAM or audio cost."""
import math


def xyz(p):
    """'x -54.79  y -17.01  z 2.04' (two decimals: the serial log's precision)."""
    return f"x {p[0]:.2f}  y {p[1]:.2f}  z {p[2]:.2f}"


def facing(yaw, pitch):
    """'facing -90.0 deg  pitch -18.0 deg' from the camera's yaw / pitch in radians."""
    return f"facing {math.degrees(yaw):.1f} deg  pitch {math.degrees(pitch):.1f} deg"


def short_key(key):
    """The entity key as the log and the tracker name it: 'pl:scenery:181' -> 'scenery:181'."""
    return key[3:] if key.startswith("pl:") else key


def lines(camera, selected=None, click=None):
    """The readout lines, top to bottom. `camera` has position / yaw / pitch; `selected` is the one selected entity (key, label, position) or None;
    `click` is the last left click, (key or None, world point or None), shown only for what it hit."""
    out = [f"camera   {xyz(camera.position)}   {facing(camera.yaw, camera.pitch)}"]
    if selected is not None:
        name = f"  {selected.label}" if selected.label and not selected.label.startswith(selected.key) else ""
        out.append(f"object   {xyz(selected.position)}   {short_key(selected.key)}{name}")
    if click is not None and click[1] is not None:
        key, point = click
        what = "" if selected is not None and key == selected.key else f"   {short_key(key)}" if key else "   level"
        out.append(f"surface  {xyz(point)}{what}")
    return out


def text(camera, selected=None, click=None):
    """The same, one block of text for the clipboard."""
    return "\n".join(lines(camera, selected, click))


def object_rows(e, refs, creators):
    """Details rows that name one level placement for a bug report (#121): its id, scenario name, flags and whether OpenCE makes it.
    `refs` are the compiled mission events naming it ("mission_bsp: door bsp5_door -> 3"); `creators` are the script calls and cutscenes that
    create it (creators_from_scripts + cutscene actors), or None when scripts.json is not built (unknown, never 'nothing').
    OpenCE objects.c object_new_from_scenario skips a 'not automatic' placement; only a script's object_create makes it."""
    flags = int(getattr(e, "placement_flags", 0) or 0)
    ni = getattr(e, "name_index", None)
    if not e.script_created:
        opence = "placed at level load (automatic)"
    elif creators is None:
        opence = "Not placed at load; who creates it is unknown (no scripts.json built)"
    elif creators:
        opence = "Not placed at load: a script creates it later"
    else:
        opence = "Not placed by OpenCE: not automatic, no script or cutscene creates it"
    scripts = list(creators or []) + list(refs)
    return [("ID", short_key(e.key)),
            ("Name index", f"{ni}  {e.label}" if ni is not None else "none (no scenario name)"),
            ("Placement flags", f"0x{flags:04x}" + ("  (not automatic)" if flags & 1 else "")),
            ("OpenCE", opence),
            ("Scripts", "\n".join(dict.fromkeys(scripts)) if scripts else "none")]


CREATE_CALLS = ("object_create", "object_create_anew")
CREATE_CONTAINING = ("object_create_containing", "object_create_anew_containing")


def creators_from_scripts(doc, object_names):
    """{object name index: sorted 'script: call'} of every script call that creates a scenario object, from campaign/scripts.json (`doc`).
    Same reading as tools/assets/convert_campaign.py (2255-2290) and OpenCE hs_library_external.c: object_create / object_create_anew name
    the object (the argument node's data holds 0xffff << 16 | name index); the *_containing calls take every object name that holds the
    text argument (strstr, hs_object_iterate_names_containing :549). Cutscene actors are not here (State.script_names has them)."""
    nodes = {n["datum"]: n for n in doc.get("nodes", ())}
    out = {}
    for ex in doc.get("expressions", ()):
        owner = ex.get("name") or f"script {ex.get('index')}"
        for call in ex.get("calls", ()):
            name, args = call.get("name"), call.get("arguments") or ()
            if not args or args[0] not in nodes:
                continue
            arg = nodes[args[0]]
            if name in CREATE_CALLS:
                data = arg.get("data", 0)
                hits = [data & 0xFFFF] if data >> 16 == 0xFFFF and (data & 0xFFFF) < len(object_names) else []
            elif name in CREATE_CONTAINING and arg.get("text"):
                hits = [i for i, row in enumerate(object_names) if arg["text"] in row["name"]]
            else:
                continue
            for i in hits:
                out.setdefault(i, set()).add(f"{owner}: {name}")
    return {i: sorted(v) for i, v in out.items()}
