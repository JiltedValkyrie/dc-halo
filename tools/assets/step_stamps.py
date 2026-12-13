"""Per-step stamps of a map bake (#315 S1 / S2, docs: the #315 design note): what a step was last run from, so a later build can tell that the
step would write the same bytes again.

A stamp is the sha256 of, for one (map, step), taken BEFORE the step runs:
  sources   the step's scripts and every local module they import, at module level or inside a function, all the way down, plus packages
            (closure: a source too many only loses a skip, a source too few gives a wrong one; the #316 keep gate keeps its narrow rule)
  data      tracked repo files the step reads (declared globs)
  inputs    the files the step reads from assets_build (declared globs, relative to the map folder, or to assets_build with a leading ^): what
            earlier steps wrote; hashing the files themselves covers any upstream step, declared or not
  settings  the config / environment keys the step reads (values hashed, never written: they hold private paths); a source disc counts by
            its path, size and modified time
  tools     the external programs whose output is in the bytes (ffmpeg version, wav2adpcm hash, gcc version)
and the record keeps the sha16 of every output the step wrote (declared globs). A step is "current" only when its stamp matches AND every
recorded output is there with the same bytes (a hand edit, a half-written file, or a later step that rewrote it in place: not current). A step
with no row in STEPS is never current: undeclared = always run. bitmaps and models are cached steps (2026-11-12): later steps (preferred-models,
ff-terminal, skull-model) rewrite their paks in place, so their own outputs are kept in .step_cache/ as written and a skip copies those back.

S2 (DCE_STEP_STAMPS=dry): build_map.py prints "would skip" for a current step and runs it anyway; the dry report
(build/reports/step_stamps_dry.jsonl) is compared with a full bake (--compare). S3 (Lead 2026-11-13, after the S2 proof: 82 would-skip steps,
0 DIFFERENT, docs/BUILD.md "Bake step stamps"): skip is the default; DCE_STEP_STAMPS=off runs every step (and still records). Host only: nothing here
reaches the disc.

    python tools/assets/step_stamps.py --map c40            # each declared step: current, or why not
"""
from __future__ import annotations

import argparse
import ast
import functools
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import time
import warnings
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
B = ROOT / "assets_build"
STAMPS = "step_stamps.json"   # assets_build/<map>/step_stamps.json, PC only (never staged: .json)
DRY_REPORT = ROOT / "build" / "reports" / "step_stamps_dry.jsonl"
MODE_VAR = "DCE_STEP_STAMPS"  # unset / "skip": a current step is skipped (S3, the default); "dry": record + report "would skip" (S2); "off": record only
DISC_KEYS = ("HALO_XISO", "HALO2_XISO")
MODULE_DIRS = ("tools/assets", "tools/audio", "tools")   # where a bake script's `import x` is found (the bake puts these on sys.path)
CREATE_NO_WINDOW = 0x08000000 if os.name == "nt" else 0
# a map's jobs run side by side (a host and its arenas, #315 sharding 1): one writer of step_stamps.json at a time. A threading.Lock: enough because
# build_batches runs those jobs as THREADS of one process (ThreadPoolExecutor; tests/test_step_stamps.py pins it). If they ever become processes
# this lock does not hold: use a lock file then (Parity 2026-11-12).
RECORD_LOCK = threading.Lock()

VEHICLE_C = ("tests/vehicle_bake_probe.c", "tests/plane_probe.c", "src/vehicle.c", "src/vehicle.h", "src/collision.c", "src/collision.h",
             "src/campaign.h", "third_party/SH4DER-PVR/third_party/sh4zam/include/**/*")   # the host DLLs cinematic_vehicles / recorded_paths compile (their %TEMP% cache is keyed by mtime)
NAV = {"sources": ("tools/assets/mp_nav_bake.py",)}
TAG_DEFS = "third_party/invader/src/tag/hek/definition/*.json"   # halotags' tag schema
IMPORT_3D = "import/3d/**/*"   # import_3d reads the map's folder and the shared ones (characters, weapons, vehicles, ...); a10 all of it: the whole tree (40 MB)
CACHE_DIR = ".step_cache"      # assets_build/<map>/.step_cache/<step>/: a cached step's outputs as it wrote them (PC only: staging copies named files only)
# Scripts the import walk reaches (build_map.py imports verify_build_inputs, whose string literals name stage_discs.py, release_gate.py, ...) that never write a byte of a
# map: the gates and checks that judge a bake, the disc stage, the build number and the lock files. They are neither hashed nor followed, so editing a gate
# does not rebake a map (a release_gate.py edit rebaked all 13 MULTIPLAYER maps). What a check decides still reaches the verdict: bake_reuse.check() asks
# verify_build_inputs.stale_bake_steps on every map, and make disc runs the gates itself. A script that writes map bytes belongs NOT here.
NOT_INPUTS = ("tools/release_gate.py", "tools/release_build.py", "tools/verify_build_inputs.py", "tools/stage_discs.py", "tools/mp_exec_image.py",
              "tools/scrub_build_identity.py", "tools/audio_consistency.py", "tools/build_number.py", "tools/build_lock.py", "tools/devmode.py",
              "tools/extract-menu-audio.py", "tools/extract-menu-graphics.py",
              "tools/assets/bake_reuse.py", "tools/assets/step_stamps.py")   # the last two decide whether a bake is current; they write no map byte
# Scripts that are an input through a few names only: the file is hashed as the source of those top-level functions / constants, and its imports are not followed.
# tools/lang_strings.py stages the language tables and the fonts (disabled_codes, bake, ...:
# not map bytes); a map's ja subtitle blob and glyph file read
# only these names (subtitle_blob._ja_charset / encode, convert_subtitles.ja_glyph_file, bake_reuse.text_part).
PARTIAL_INPUTS = {"tools/lang_strings.py": ("JA_NAME_CHARS", "ja_subtitle_text", "ja_level_text", "blob_of", "ja_charset", "encode_ja", "JA_FALLBACK", "_JA_FORMS", "_ja_forms", "ja_fold")}

# step -> {"sources", "data", "inputs", "settings", "tools", "outputs"}; {map} and {arena} are filled per map / hosted arena. Traced 2026-11-12
# (build_map.steps and the step scripts, file:line in the #315 S1 patch note). Only these steps can ever be current; every other step always runs.
STEPS: dict = {
    "audio": {   # campaign: fanfare_audio.py (convert_audio + the fanfare, rewrites sfx.bin / audio_manifest.json / tagindex.bin); MP: mp_audio.py
        "sources": ("tools/audio/convert_audio.py", "tools/assets/fanfare_audio.py", "tools/assets/mp_audio.py"),
        "data": ("tools/audio/sfx_tiers.json", "tools/audio/data/grunt_birthday_party.json"),
        "inputs": ("sfx/sfx_quality.json", "tagindex.bin"),   # sfx_quality.json: written by the later sfx step (the re-encode loop)
        "settings": ("HALO_XISO", "PLAY_MODE", "DISC_CUTS", "FFMPEG", "KOS_BASE"),
        "tools": ("ffmpeg", "wav2adpcm"),
        "outputs": ("audio/*.bin", "audio/audio_manifest.json", "tagindex.bin"),
        # fanfare_audio calls custom_models.read_tagindex / write_tagindex only, but custom_models imports convert_models, convert_bitmaps, cutscene_profiles ... (the whole repo, 120 files). A graphics
        # edit (torch_bump.py, b19) re-ran every map's audio ("sources changed") and three of them at once hit the page file (WinError 1455). custom_models.py itself stays an input.
        "leaf": ("tools/assets/custom_models.py",),
    },
    "cinematics": {
        "sources": ("tools/assets/build_cinematics.py",),
        "data": ("tools/assets/cs_patch/{map}.json", "assets_editable/dce-map-editor/maps/{map}/**/*", "tools/mapeditor/recommended/profiles/{map}.json",
                 *VEHICLE_C),
        "inputs": ("campaign/inventory.json", "campaign/scripts.json", "audio/audio_manifest.json", "models.json", "tags.pak", "tagindex.bin",
                   "attachments.json", "anims.pak", "bsp/*.dcc", "impostors.json", "campaign/scripted_impostors.json", "campaign/cinematic_anims.json",
                   "placements.json", "campaign/runtime_audit.json", "^cutscene-profile-build.json"),   # ^: a10's frozen pin
        # not campaign/cinematics.bin: the step's own output (the old file reaches only the profile check's messages, cutscene_profiles ctx.cinematics), and
        # current() already wants it as recorded. As an input every changed bin cost one more run (S2 proof: c10, bake 2 "inputs changed", same bytes).
        "settings": ("HALO_XISO",),
        "tools": ("gcc",),   # no gcc: the vehicles hold their pose (other bytes, no error), so "none" is an identity too
        "outputs": ("campaign/cinematics.bin", "campaign/cinematic_paths.bin", "campaign/cinematic_vpaths.bin", "campaign/cinematic_anims.pak",
                    "campaign/cinematic_anims.json", "campaign/cinematics_report.json"),
    },
    # bitmaps / models (2026-11-12, cache about 0.20 GB MEASURED): preferred-models, ff-terminal and skull-model rewrite these paks in place
    # after the step, so a skip copies the step's own outputs back from CACHE_DIR (as it wrote them) and the later steps run as before.
    "bitmaps": {
        "sources": ("tools/assets/convert_bitmaps.py", "tools/assets/mp_bitmaps.py"),
        "data": (IMPORT_3D, "tools/assets/opaque_runtime/{map}.json", "tools/assets/holo_flip_side/{map}.json", "tools/assets/metal_relief.json", TAG_DEFS),
        "settings": ("HALO_XISO", "DC_BAKE_NUMBA"), "tools": ("numba",),
        "outputs": ("bitmaps.pak", "bitmaps.json"), "cache": True,
    },
    "models": {
        "sources": ("tools/assets/convert_models.py",),
        "mp_sources": ("tools/assets/mp_models.py",),   # a multiplayer map's step script (convert_models, the female and XFAR Spartan rows): an edit to it never reruns a campaign map
        "data": (IMPORT_3D, "tools/assets/shadow_proxy/*.json", "assets_editable/dce-map-editor/maps/{map}/reflection_materials.json",
                 "tools/mapeditor/recommended/reflection/{map}.json", "assets_editable/dce-map-editor/reflection_all_maps.json",
                 "tools/mapeditor/recommended/reflection/all_maps.json", TAG_DEFS),
        "inputs": ("reflection_catalog.json",),   # read, merged and written back (the bsp step writes it too)
        "settings": ("HALO_XISO", "DC_BAKE_NUMBA"), "tools": ("numba",),
        "mp_data": ("tools/assets/mp_xfar/*",),   # the match's XFAR Spartan cut (mp_xfar.py): only a multiplayer map's stamp reads it
        "outputs": ("models.pak", "models.json", "models_*.pak", "shadow_proxy.pak", "spartan_f.bin", "spartan_f.json", "mp_xfar.json", "reflection_catalog.json"),
        "cache": True,
    },
    "mp-nav": {
        **NAV,
        "data": ("tools/assets/data/nav_train/{map}.tsv",),   # mp_nav_train.py rows
        "inputs": ("bsp/*.dcc", "bsp/*.dcm", "mpgame.bin", "campaign/objcoll.pak",
                   "placements.json"),
        "outputs": ("mpnav.bin",),
    },
}


def _arena_steps():
    import mp_maps
    def collision(h2, suffix):   # the collision the nav is baked over: the objects variant's for the arenas that stage it (mp_nav_bake.map_paths, #499)
        return "^h2/{arena}/{arena}" + (".objects" if h2 in mp_maps.MP_H2_OBJECTS else "") + suffix
    return {f"mp-nav-{h2}": {
        **NAV,
        "arena": h2,
        "data": ("tools/assets/data/nav_train/{arena}.tsv",),   # mp_nav_train.py rows
        "inputs": (collision(h2, ".dcc"), collision(h2, ".dcm"), collision(h2, ".nav.dcc"),   # .nav.dcc: an arena with coils (h2_coil.py)
                   "mpgame_{arena}.bin"),
        "outputs": ("mpnav_{arena}.bin",),
    } for h2 in mp_maps.MP_H2_ALL}


STEPS.update(_arena_steps())   # mp-nav-<h2>: every Halo 2 arena that can be hosted (mp_maps.MP_H2_ALL, Map Pack maps too: the table does not depend on what is extracted), each its own inputs and output


def config_value(key):
    """The environment first, then config/config.local (the last line wins, as mk/mp.mk)."""
    if os.environ.get(key):
        return os.environ[key]
    value = ""
    cfg = ROOT / "config" / "config.local"
    if cfg.is_file():
        for line in cfg.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith(key + "="):
                value = line[len(key) + 1:].strip()
    return value


def sha16(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()[:16]


def source_sha(rel, root=None):
    """sha16 of a closure file: the whole file, or for a PARTIAL_INPUTS file the source of its named top-level functions / constants only (a missing name hashes as such)."""
    root = ROOT if root is None else Path(root)
    names = PARTIAL_INPUTS.get(rel)
    if not names:
        return sha16(root / rel)
    text = (root / rel).read_text(encoding="utf-8", errors="replace")
    found = {}
    for node in ast.parse(text).body:
        for name in ([node.name] if isinstance(node, (ast.FunctionDef, ast.ClassDef)) else [t.id for t in getattr(node, "targets", ()) if isinstance(t, ast.Name)]):
            found[name] = ast.get_source_segment(text, node) or ""
    return hashlib.sha256("\n".join(f"{n}:{found.get(n, 'missing')}" for n in names).encode("utf-8")).hexdigest()[:16]


C_SUFFIXES = (".c", ".h")
# What c_normal does not parse: a raw string literal (R"( ... )": asm blocks, which run over lines), a directive spelled %:, a trigraph. A file
# with one is hashed byte for byte (any edit moves it: never fewer maps, only more).
C_RAW = re.compile(rb'(?:^|[^A-Za-z0-9_])(?:u8|u|U|L)?R"|^[ \t]*%:|\?\?[=/\'()!<>-]', re.M)


def c_normal(data):
    """A C source without its comments and with every run of white space folded, line breaks too, except where a preprocessor line (and its continuation lines) ends. String and
    character literals are copied as written. What the host DLLs of the vehicle bake are made from, minus what the compiler throws away: an edit of a comment or of the layout moves
    nothing."""
    if C_RAW.search(data):
        return data
    s = data.decode("utf-8", "replace")
    out, literals, i, n = [], [], 0, len(s)
    while i < n:
        c = s[i]
        if s.startswith("//", i):
            j = s.find("\n", i)
            i = n if j < 0 else j
        elif s.startswith("/*", i):
            j = s.find("*/", i + 2)
            i = n if j < 0 else j + 2
            out.append(" ")
        elif c in "\"'":
            j = i + 1
            while j < n and s[j] != c and s[j] != "\n":
                j += 2 if s[j] == "\\" else 1
            out.append(f"\0{len(literals)}\0")   # folded around, then put back as written
            literals.append(s[i:j + 1])
            i = j + 1
        else:
            out.append(c)
            i += 1
    rows, code, directive = [], [], False
    for line in "".join(out).splitlines():
        line = " ".join(line.split())
        if not line:
            continue
        if directive or line.startswith("#"):   # a directive keeps its own line; a trailing backslash carries it on
            if code:
                rows.append(" ".join(code))
                code = []
            rows.append(line)
            directive = line.endswith("\\")
        else:
            code.append(line)
    if code:
        rows.append(" ".join(code))
    text = "\n".join(rows)
    for k in range(len(literals) - 1, -1, -1):   # highest first: "\x001\x00" is no prefix of "\x0012\x00"
        text = text.replace(f"\0{k}\0", literals[k])
    return text.encode("utf-8")


def c_sha1(path):
    """sha1 of a C file as c_normal reads it."""
    return hashlib.sha1(c_normal(Path(path).read_bytes())).hexdigest()


def files(base, globs):
    """{posix path relative to base: sha16 of the file} of every file the globs match, sorted; a C source or header as c_normal reads it."""
    found = sorted({p for g in globs for p in Path(base).glob(g) if p.is_file()})
    return {p.relative_to(base).as_posix(): (c_sha1(p)[:16] if p.suffix in C_SUFFIXES else sha16(p)) for p in found}


def setting(key):
    value = config_value(key)
    if key in DISC_KEYS and value and Path(value).is_file():   # a disc: its identity, never its bytes (GBs) and never its path in clear
        st = Path(value).stat()
        value = f"{value}|{st.st_size}|{st.st_mtime_ns}"
    return hashlib.sha256(value.encode("utf-8")).hexdigest()[:16]


def _first_line(argv):
    try:
        r = subprocess.run(argv, capture_output=True, text=True, timeout=30, creationflags=CREATE_NO_WINDOW)
        return (r.stdout or r.stderr).splitlines()[0] if (r.stdout or r.stderr) else f"exit {r.returncode}"
    except (OSError, subprocess.SubprocessError):
        return "none"


def tool_identity(name):
    """What a bake's output depends on of an external program: its version line (ffmpeg, gcc) or its bytes (wav2adpcm); "none" when absent."""
    if name == "ffmpeg":
        exe = config_value("FFMPEG") or shutil.which("ffmpeg")
        line = _first_line([exe, "-version"]) if exe else "none"
    elif name == "gcc":
        exe = shutil.which("gcc")
        line = _first_line([exe, "--version"]) if exe else "none"
    elif name == "numba":   # the jit path of env_reflect / convert_bitmaps (DC_BAKE_NUMBA): installed or not, and which version
        try:
            import importlib.metadata
            line = importlib.metadata.version("numba")
        except Exception:   # not installed (PackageNotFoundError) or no metadata
            line = "none"
    elif name == "wav2adpcm":
        kos = config_value("KOS_BASE")
        exe = next((p for p in (Path(kos) / "utils" / "wav2adpcm" / n for n in ("wav2adpcm.exe", "wav2adpcm")) if p.is_file()), None) if kos else None
        line = sha16(exe) if exe else "none"
    else:
        raise KeyError(name)
    return hashlib.sha256(line.encode("utf-8")).hexdigest()[:16]


def _module_path(name, root):
    """A local module (tools/assets/x.py, tools/audio/x.py, tools/x.py), a package (its folder), or a dotted repo path (tools.mapeditor.formats)."""
    if "." in name:
        p = root.joinpath(*name.split("."))
        return p.with_suffix(".py") if p.with_suffix(".py").is_file() else p if (p / "__init__.py").is_file() else None
    for d in MODULE_DIRS:
        if (root / d / f"{name}.py").is_file():
            return root / d / f"{name}.py"
        if (root / d / name / "__init__.py").is_file():
            return root / d / name
    return None


def source_closure(scripts, root=ROOT, leaf=()):
    """Every local .py the scripts import, at any level of the file (module level or inside a function), followed all the way down; a package
    brings all its .py files. Repo-relative posix paths, sorted. The file list is worked out once per process (a bake does not add imports
    while it runs); the files themselves are hashed on every stamp. `leaf`: repo paths that are hashed but whose imports are not followed: a step that uses one function of a module
    that imports half the repo (the audio step: fanfare_audio -> custom_models, for the tagindex reader / writer only) keys on that file alone, not on every baker behind it."""
    return list(_closure(tuple(scripts), Path(root), tuple(leaf)))


@functools.lru_cache(maxsize=None)
def _closure(scripts, root, leaf=()):
    todo = [root / s for s in scripts if (root / s).is_file()]
    seen = set()
    while todo:
        path = todo.pop()
        rel = path.relative_to(root).as_posix()
        if rel in seen or rel in NOT_INPUTS:
            continue
        seen.add(rel)
        if rel in leaf or rel in PARTIAL_INPUTS:
            continue
        try:
            with warnings.catch_warnings():   # another tool's old escape sequences are not this stamp's business
                warnings.simplefilter("ignore")
                tree = ast.parse(path.read_text(encoding="utf-8", errors="replace"))
        except (OSError, SyntaxError):
            continue
        names = set()
        for node in ast.walk(tree):
            if isinstance(node, ast.Import):
                names |= {a.name for a in node.names} | {a.name.split(".")[0] for a in node.names}
            elif isinstance(node, ast.ImportFrom) and node.module and not node.level:
                names |= {node.module, node.module.split(".")[0]}
        for name in names:
            found = _module_path(name, root)
            if found is None:
                continue
            for f in ([found] if found.is_file() else sorted(found.glob("*.py"))):
                if f.relative_to(root).as_posix() not in seen:
                    todo.append(f)
    return tuple(sorted(seen))


def producer_files(scripts):
    """The #316 rule (release_build.producer_files: module-level imports, one level), for keys that review asked to keep narrow."""
    tools = str(ROOT / "tools")
    if tools not in sys.path:
        sys.path.append(tools)
    import release_build
    return sorted(release_build.producer_files(tuple(scripts), ROOT))


def declared(step):
    return STEPS.get(step)


def _fill(globs, name, row):
    return [g.format(map=name, arena=row.get("arena", "")) for g in globs]


def _is_mp_map(name):
    import mp_maps
    return name in mp_maps.MP_MAPS


def _inputs(map_dir, globs):
    local = [g for g in globs if not g.startswith("^")]
    built = [g[1:] for g in globs if g.startswith("^")]
    out = files(map_dir, local)
    out.update({"^" + k: v for k, v in files(Path(map_dir).parent, built).items()})
    return out


PROCESS_ONLY = ("--chunks",)   # convert_bitmaps --chunks N|auto: the same pak from any count (tests/test_bitmap_chunks.py, the #315 S2 byte compare)


def command_key(command):
    """The step's argv as it means something on any PC: no interpreter, repo paths relative (--vehicle-lod, --aivox-rate N stay); PROCESS_ONLY flags
    (how many processes, never the bytes) left out."""
    out, skip = [], False
    for c in command or ():
        c = str(c)
        if skip or c == sys.executable:
            skip = False
            continue
        if c in PROCESS_ONLY:
            skip = True   # and its value
            continue
        if os.path.isabs(c):
            try:
                c = Path(c).resolve().relative_to(ROOT).as_posix()
            except ValueError:
                pass
        out.append(c.replace("\\", "/"))
    return out


def stamp(map_dir, step, command=None):
    """{"stamp", "parts"} of a declared step, or None for an undeclared one. Take it before the step runs (it may rewrite its own inputs).
    command: the argv the step runs with (its flags change its bytes)."""
    row = declared(step)
    if row is None:
        return None
    map_dir = Path(map_dir)
    name = map_dir.name
    parts = {
        "sources": {s: source_sha(s) for s in source_closure(_fill(row.get("sources", ()) + (row.get("mp_sources", ()) if _is_mp_map(name) else ()), name, row), leaf=row.get("leaf", ()))},
        "data": files(ROOT, _fill(row.get("data", ()) + (row.get("mp_data", ()) if _is_mp_map(name) else ()), name, row)),
        "inputs": _inputs(map_dir, _fill(row.get("inputs", ()), name, row)),
        "settings": {k: setting(k) for k in row.get("settings", ())},
        "tools": {t: tool_identity(t) for t in row.get("tools", ())},
        "command": command_key(command),
    }
    return {"stamp": hashlib.sha256(json.dumps(parts, sort_keys=True).encode()).hexdigest()[:16], "parts": parts}


def read(map_dir):
    try:
        return json.loads((Path(map_dir) / STAMPS).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}


def record(map_dir, step, before, since=None, secs=None):
    """After a step ran: `before` (stamp() taken before it ran) and its outputs' hashes. A declared step only, and only when it wrote at or after
    `since` (a stubbed command or a step that wrote nothing claims nothing). True when recorded."""
    row = declared(step)
    map_dir = Path(map_dir)
    if row is None or before is None or not map_dir.is_dir():
        return False
    outputs = files(map_dir, _fill(row.get("outputs", ()), map_dir.name, row))
    if not outputs:
        return False
    if since is not None and max((map_dir / rel).stat().st_mtime for rel in outputs) < since - 2:
        return False
    if row.get("cache"):
        _cache_outputs(map_dir, step, outputs)
    with RECORD_LOCK:
        _write(map_dir, step, before, outputs, secs)
    return True


def _cache_outputs(map_dir, step, outputs):
    """The step's outputs as it wrote them, into CACHE_DIR/<step>/ (a fresh folder swapped in: never half the old set and half the new)."""
    cache = map_dir / CACHE_DIR / step
    fresh = map_dir / CACHE_DIR / (step + ".new")
    if fresh.exists():
        shutil.rmtree(fresh)   # an interrupted earlier copy of this cache (build output)
    for rel in outputs:
        (fresh / rel).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(map_dir / rel, fresh / rel)
    if cache.exists():
        shutil.rmtree(cache)   # the cache's own earlier copy (build output, rewritten by its own step)
    os.replace(fresh, cache)


def restore(map_dir, step):
    """S3 skip of a cached step: its outputs back from CACHE_DIR, byte for byte as the step wrote them; True when every file came back."""
    map_dir = Path(map_dir)
    rec = read(map_dir).get(step) or {}
    cache = map_dir / CACHE_DIR / step
    if not rec or not all((cache / rel).is_file() for rel in rec["outputs"]):
        return False
    for rel in rec["outputs"]:
        tmp = map_dir / (rel + ".restore")
        shutil.copy2(cache / rel, tmp)
        os.replace(tmp, map_dir / rel)
    return True


def _write(map_dir, step, before, outputs, secs):
    rec = read(map_dir)
    rec[step] = {"stamp": before["stamp"], "parts": before["parts"], "outputs": outputs, "utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                 **({"secs": round(secs, 1)} if secs is not None else {})}
    tmp = map_dir / (STAMPS + ".tmp")
    tmp.write_text(json.dumps(rec, indent=1, sort_keys=True), encoding="utf-8")
    os.replace(tmp, map_dir / STAMPS)


def current(map_dir, step, now=None):
    """(True, "current") when the step would write the same bytes, else (False, the first reason). now: stamp() if already taken."""
    map_dir = Path(map_dir)
    if declared(step) is None:
        return False, "not declared (always runs)"
    rec = read(map_dir).get(step)
    if not rec:
        return False, "no stamp yet"
    now = now or stamp(map_dir, step)
    if now["stamp"] != rec["stamp"]:
        if rec["parts"].get("command") != now["parts"]["command"]:
            return False, "command changed: " + " ".join(now["parts"]["command"][1:])
        for part in ("sources", "data", "inputs", "settings", "tools"):
            old, new = rec["parts"].get(part, {}), now["parts"][part]
            moved = sorted(k for k in set(old) | set(new) if old.get(k) != new.get(k))
            if moved:
                return False, f"{part} changed: {moved[0]}" + (f" (+{len(moved) - 1})" if len(moved) > 1 else "")
        return False, "stamp changed"
    cached = declared(step).get("cache")
    for rel, digest in rec["outputs"].items():
        p = (map_dir / CACHE_DIR / step / rel) if cached else (map_dir / rel)   # cached: later steps rewrite the live files; the cache holds the step's own
        if not p.is_file():
            return False, f"{'cache' if cached else 'output'} missing: {rel}"
        if sha16(p) != digest:
            return False, f"output changed since its bake: {rel}"
    return True, "current"


def dry_report(name, step, verdict, reason, report=None, expected=None):
    """S2: one JSON line per decision (build/reports/step_stamps_dry.jsonl). A "would skip" line carries the outputs the skip would have kept
    (expected); the step still runs, and compare() checks what it wrote against them."""
    report = report or DRY_REPORT
    report.parent.mkdir(parents=True, exist_ok=True)
    with open(report, "a", encoding="utf-8") as out:
        out.write(json.dumps({"map": name, "step": step, "would_skip": verdict, "why": reason, **({"expected": expected} if expected else {}),
                              "utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())}) + "\n")


def compare(report=None, built=None):
    """S2 acceptance: every "would skip" decision (its last line per map and step) against what the step then wrote (the stamp it recorded).
    Returns (identical, different) lists of "map step" and "map step: file"; the skip turns on (S3) only with different == []."""
    report, built = report or DRY_REPORT, built or B
    last = {}
    for line in Path(report).read_text(encoding="utf-8").splitlines():
        row = json.loads(line)
        last[(row["map"], row["step"])] = row
    same, diff = [], []
    for (name, step), row in sorted(last.items()):
        if not row["would_skip"]:
            continue
        wrote = read(built / name).get(step, {}).get("outputs", {})
        moved = sorted(k for k in set(row["expected"]) | set(wrote) if row["expected"].get(k) != wrote.get(k))
        (diff.extend(f"{name} {step}: {k}" for k in moved) if moved else same.append(f"{name} {step}"))
    return same, diff


def mode():
    """"skip" (unset, the default since the S2 proof, Lead 2026-11-13): a current step is not run (a cached one is restored from CACHE_DIR);
    "dry": record + report (S2), every step runs; "off": every step runs, record only."""
    return os.environ.get(MODE_VAR, "").strip().lower() or "skip"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--map")
    ap.add_argument("--compare", action="store_true", help="S2: the dry report's would-skip steps against what they then wrote")
    args = ap.parse_args(argv)
    if args.compare:
        same, diff = compare()
        print(f"would skip, then wrote the same bytes: {len(same)}; DIFFERENT: {len(diff)}")
        for d in diff:
            print("  DIFFERENT " + d)
        return 1 if diff else 0
    if not args.map:
        ap.error("--map or --compare")
    for step in STEPS:
        if step.startswith("mp-nav-") and not (B / args.map / f"mpnav_{STEPS[step]['arena']}.bin").exists():
            continue   # an arena another host carries
        ok, why = current(B / args.map, step)
        print(f"{args.map} {step}: {why}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
