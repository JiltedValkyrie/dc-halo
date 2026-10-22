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
MOVIES          cutscene names the `(if (cinematic_skip_start) body)` pattern may replace with a movie event; empty: the pattern
                compiles as an ordinary `if` whose predicate is the approximated-true cinematic_skip_start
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


def load(name):
    """The map module `name`, or None when the map has no campaign module (an Alpha map: alpha_package)."""
    if not isinstance(name, str) or not re.fullmatch(r"[a-z][0-9a-z_]*", name) or name not in AVAILABLE:
        return None
    return importlib.import_module(f"{__name__}.{name}")
