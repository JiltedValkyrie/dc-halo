"""Per-map description of a compiled campaign (vehicles spec phase P-A2, docs/plans/vehicles/SPEC.md D1).

`convert_campaign.py` holds the generic compiler and the package writer. Everything that is specific to one map lives in a module
here: `a10.py` (the hand-built opening and bridge tracks, the THREADS list, cheat teleports, BSP file names, the stage gates) and
`a30.py` (generated from the script inventory). A map module exposes:

NAME            map directory name, also the package name (`<NAME>.dccp`)
PLAYABLE        True when `main()` writes the full package. False: `main()` keeps writing the scriptless Alpha package
                and the full compile is only available as `--dry-run` (a30 until phase P-A4).
STRICT          True: an unsupported operation fails the conversion (a10). False: it is skipped and logged (D1).
FLAGS           CAMPAIGN_FLAG_* word of the package header
SCOPE, LIMITATIONS   the text of runtime_audit.json
CINEMATIC_SCENES  the baked in-engine scenes of the map (build_cinematics.py -> campaign/cinematics.bin), in scene index order:
                ((scene name, static script, options), ...). The scene index is the campaign `movie` event's argument and the DCCI scene
                number (src/cinematic.h CINEMATIC_MAX_SCENES 8). The compiler replaces the script by the scene where it is the body of
                `(if (cinematic_skip_start) (script))` or where a static call reaches it (inline_static). Options: "bsp" the BSP index of the
                scene's first camera when no switch_bsp precedes it (a10: 7 / 1 / 6, else 0); "skippable" True when OpenCE wraps it in
                cinematic_skip_start (START skips it; else the DCCI bsp word carries CINEMATIC_SCENE_LOCKED); "difficulty" a tuple of
                game_difficulty_get_real values (0 easy .. 3 legendary) the scene is compiled for and played on (several scenes of one script:
                d40 x70 and its Legendary branch); "tail" the name of a call in the script: only the statements after it are the scene, and the
                compiler does not replace the script (a10's x20 handover after cinematic_skip_stop: the script emits its movie event itself);
                "player_camera" a tail scene's shot, the unit camera at that cutscene flag; "vm" + "movie_at" a script that is a scene but also carries campaign
                effects (a30 cutscene_bridge): "vm" the functions of its top level statements the campaign still runs (a teleport only when it moves a
                player), "movie_at" the statement before which the scene plays (convert_campaign scene_with_vm).
                A Dreamcast rule laid over a row (a stitch "merge", a lock "skippable", a trim "tail", ...) is not written here but in the map's
                cutscene patch, tools/assets/cs_patch/<NAME>.json (cs_patch below, docs/ASSETS.md "Cutscene patches"): cinematic_scenes applies it.
                "merge" (a patch option) the name of a "tail" scene baked onto the end of this scene's timeline (a10 x20 + x20_handover).
MOVIES          older spelling: the scene names of a map whose scripts carry the same names, each skippable (empty: no scenes)
SKIPPED_STATICS static scripts that a call site skips and logs instead of inlining {name: reason}
bsp_names(pack, scn)         the structure BSP names in index order (also the `bsp/<name>.dcb` files)
threads(inventory, scripts)  the tracks that start with the map, ((script name, stage gate), ...)
point_bsp(name)              BSP of a cutscene flag that is a hand-placed entry point, or None
CINEMATIC_WAKE_INLINE   script-name prefixes whose `(wake X)` the baked scene plays inline from the wake tick (build_cinematics.py), else a10's WAKE_INLINE
CINEMATIC_MUSIC_CARRY    sound names (last path part) of music loops the baked scene marks to play on into the level when it ends (MUSIC value[0] = 1)
CINEMATIC_WAKE_VM_SKIP  names of scripts a vm scene's top level `(wake X)` the campaign VM must not run after the scene because the scene plays them inline (the music loops)
strict_starts                True: a BSP with neither a start location nor a switch volume fails the conversion
startup_tracks(compiler, k, start_point)   optional: hand-built tracks emitted before the threads (k = convert_campaign module)
"""
import importlib
import json
import re
from pathlib import Path

AVAILABLE = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")
SCENE_OPTIONS = ("bsp", "skippable", "difficulty", "tail", "player_camera", "vm", "movie_at", "merge", "precreated", "suppress_bsp_objects")
PATCH_DIR = Path(__file__).resolve().parent.parent / "cs_patch"   # tools/assets/cs_patch/<map>.json: the cutscene patches


class PatchError(ValueError):
    """A cutscene patch that does not fit its map's scenes (raised at build time, before any step runs)."""


def _patch_value(where, key, value):
    """A patch option's JSON value as the scene row spells it (lists become tuples), or PatchError."""
    if value is None:
        return None   # null: the option is removed from the row
    kinds = {"bsp": int, "skippable": bool, "tail": str, "player_camera": str, "movie_at": str, "merge": str}
    if key in kinds:
        if type(value) is not kinds[key] or (key == "bsp" and not 0 <= value <= 255):
            raise PatchError(f"{where}: option {key!r} must be {kinds[key].__name__}{' 0..255' if key == 'bsp' else ''}, not {value!r}")
        return value
    if key == "difficulty":
        if not isinstance(value, list) or not value or any(type(v) is not int or not 0 <= v <= 3 for v in value):
            raise PatchError(f"{where}: option 'difficulty' must be a list of 0..3, not {value!r}")
        return tuple(value)
    if key == "vm":
        if not isinstance(value, list) or any(type(v) is not str for v in value):
            raise PatchError(f"{where}: option 'vm' must be a list of function names, not {value!r}")
        return tuple(value)
    raise PatchError(f"{where}: unknown option {key!r} (known: {', '.join(SCENE_OPTIONS)}, why)")


def cs_patch(name):
    """The cutscene patch of map `name` (tools/assets/cs_patch/<name>.json) as {scene: {option: value}}, {} without a file. The file:
    {"map": name, "scenes": {scene: {"why": "...", option: value, ...}}}; "why" (required: the Dreamcast reason, docs/ASSETS.md "Cutscene patches") is
    dropped here. Raises PatchError on a file that is not that shape; whether its scenes exist is checked by cinematic_scenes."""
    path = PATCH_DIR / f"{name}.json"
    if not isinstance(name, str) or not path.is_file():
        return {}
    where = f"tools/assets/cs_patch/{name}.json"
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except ValueError as error:
        raise PatchError(f"{where}: not valid JSON ({error})") from None
    if not isinstance(data, dict) or set(data) - {"map", "scenes", "notes"} or data.get("map") != name or not isinstance(data.get("scenes"), dict):
        raise PatchError(f'{where}: expected {{"map": "{name}", "scenes": {{scene: {{...}}}}}} (optional "notes")')
    out = {}
    for scene, options in data["scenes"].items():
        at = f"{where} scene {scene!r}"
        if not isinstance(options, dict) or not isinstance(options.get("why"), str) or not options["why"].strip():
            raise PatchError(f'{at}: needs an object with a "why" (the Dreamcast reason for the departure)')
        out[scene] = {key: _patch_value(at, key, value) for key, value in options.items() if key != "why"}
        if not out[scene]:
            raise PatchError(f"{at}: patches no option")
    return out


def apply_patch(name, rows, patch):
    """rows ((scene, script, options), ...) with `patch` ({scene: {option: value}}) laid over them; PatchError when the patch names a scene the rows
    lack, or a merge that cannot be baked (the target is no tail scene, the scene itself, or merges in turn)."""
    where = f"tools/assets/cs_patch/{name}.json"
    names = [row[0] for row in rows]
    for scene in patch:
        if scene not in names:
            raise PatchError(f"{where}: scene {scene!r} is not a cutscene of {name} (its scenes: {', '.join(names) or 'none'})")
    out = []
    for scene, script, options in rows:
        options = dict(options)
        for key, value in patch.get(scene, {}).items():
            if value is None:
                options.pop(key, None)
            else:
                options[key] = value
        out.append((scene, script, options))
    by_name = {row[0]: row[2] for row in out}
    for scene, _, options in out:
        if "merge" not in options:
            continue
        target = options["merge"]
        if target not in by_name:
            raise PatchError(f"{where}: scene {scene!r} merges {target!r}, which is not a cutscene of {name} (its scenes: {', '.join(names)})")
        if target == scene:
            raise PatchError(f"{where}: scene {scene!r} merges itself")
        if "tail" not in by_name[target] or "player_camera" not in by_name[target]:
            raise PatchError(f"{where}: scene {scene!r} merges {target!r}, which is no tail scene (it needs the options tail and player_camera: build_cinematics handover)")
        if "merge" in by_name[target]:
            raise PatchError(f"{where}: scene {scene!r} merges {target!r}, which merges in turn (one stitch per scene)")
    return tuple(out)


def cinematic_scenes(module):
    """((scene name, script, options), ...) of a map module: CINEMATIC_SCENES, else MOVIES (name = script, skippable), with the map's cutscene
    patch (cs_patch) laid over them."""
    rows = getattr(module, "CINEMATIC_SCENES", None)
    if rows is None:
        rows = tuple((name, name, {"skippable": True}) for name in getattr(module, "MOVIES", ()))
    out = []
    for row in rows:
        name, script, options = (*row, {})[:3] if len(row) == 2 else row
        unknown = set(options) - set(SCENE_OPTIONS)
        if unknown:
            raise ValueError(f"cinematic scene {name}: unknown options {sorted(unknown)}")
        out.append((name, script, dict(options)))
    name = getattr(module, "NAME", None)
    patch = cs_patch(name)
    if patch:
        out = list(apply_patch(name, out, patch))
    if len(out) > 8:
        raise ValueError("more than 8 cinematic scenes (src/cinematic.h CINEMATIC_MAX_SCENES)")
    return tuple(out)


def load(name):
    """The map module `name`, or None when the map has no campaign module (an Alpha map: alpha_package)."""
    if not isinstance(name, str) or not re.fullmatch(r"[a-z][0-9a-z_]*", name) or name not in AVAILABLE:
        return None
    return importlib.import_module(f"{__name__}.{name}")
