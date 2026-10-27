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
MOVIES          older spelling: the scene names of a map whose scripts carry the same names, each skippable (empty: no scenes)
SKIPPED_STATICS static scripts that a call site skips and logs instead of inlining {name: reason}
bsp_names(pack, scn)         the structure BSP names in index order (also the `bsp/<name>.dcb` files)
threads(inventory, scripts)  the tracks that start with the map, ((script name, stage gate), ...)
point_bsp(name)              BSP of a cutscene flag that is a hand-placed entry point, or None
strict_starts                True: a BSP with neither a start location nor a switch volume fails the conversion
startup_tracks(compiler, k, start_point)   optional: hand-built tracks emitted before the threads (k = convert_campaign module)
"""
import importlib
import re

AVAILABLE = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")


def cinematic_scenes(module):
    """((scene name, script, options), ...) of a map module: CINEMATIC_SCENES, else MOVIES (name = script, skippable)."""
    rows = getattr(module, "CINEMATIC_SCENES", None)
    if rows is None:
        rows = tuple((name, name, {"skippable": True}) for name in getattr(module, "MOVIES", ()))
    out = []
    for row in rows:
        name, script, options = (*row, {})[:3] if len(row) == 2 else row
        unknown = set(options) - {"bsp", "skippable", "difficulty", "tail", "player_camera", "vm", "movie_at", "merge"}
        if unknown:
            raise ValueError(f"cinematic scene {name}: unknown options {sorted(unknown)}")
        out.append((name, script, dict(options)))
    if len(out) > 8:
        raise ValueError("more than 8 cinematic scenes (src/cinematic.h CINEMATIC_MAX_SCENES)")
    return tuple(out)


def load(name):
    """The map module `name`, or None when the map has no campaign module (an Alpha map: alpha_package)."""
    if not isinstance(name, str) or not re.fullmatch(r"[a-z][0-9a-z_]*", name) or name not in AVAILABLE:
        return None
    return importlib.import_module(f"{__name__}.{name}")
