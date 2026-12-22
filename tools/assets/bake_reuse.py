"""Whole-map bake reuse (2026-11-29: "Why are we wasting time for things that didn't fail? It should just re-use them.").

`build_map.py --all` / `--mp-all` keep a map whose bake is current and rebake the rest as before. A map is current when
  - its record (assets_build/<map>/bake_reuse.json, PC only: .json is never staged) is complete and of this VERSION,
  - its fingerprint is unchanged: every step's argv and the local .py files its script imports or runs (step_stamps.source_closure plus the
    scripts named in string literals, followed all the way down), the tracked data the bakes read (DATA_DIRS non-.py, DATA_FILES, the
    #include closure of the probe C files), the settings that change the bytes (disc profile cuts, the source discs,
    src/level.c's CORTANA2 switch, ...), the external tools (ffmpeg, wav2adpcm, gcc, numba, numpy, Pillow, Python) and the build_map flags
    that change the bytes (--bake-impostors),
  - every file of its folder is the one recorded after its last whole bake (a missing, extra, half-written or edited file: not current),
  - the files it reads from OTHER folders (EXTERNAL: a donor map's packs, bloodgulch's tags for the skull, the hosted Halo 2 arenas) are the
    ones it was baked against, and none of those maps is rebaked in the same run,
  - tools/verify_build_inputs.py stale_bake_steps (what `make disc` refuses) reports nothing.
A map that is not current rebakes WHOLE, as before (the step stamps still skip their declared steps). No step-level reuse here: several steps
append to or rewrite an earlier step's packs in place (preferred-models, ff-terminal, skull-model, the fanfare), so a stale step cannot be
rerun on top of a finished folder; per-step reuse is tools/assets/step_stamps.py's job (declared inputs and outputs, a cache for those steps).
`--rebake-all` (build-game.ps1 -RebakeAll) bakes every map as before and records them. make disc's verify_build_inputs stays the authority.
Residuals (accepted, Lead 2026-11-29): a file is hashed again only when its size or mtime moved (Hasher), and HALO_XISO / the Halo 2 maps are
known by name, size and mtime; a same-size same-mtime replacement or edit is not detected: use --rebake-all.
Host only: nothing here reaches the disc.
"""
from __future__ import annotations

import ast
import functools
import hashlib
import json
import os
import re
import sys
import threading
import time
from pathlib import Path

import step_stamps

VERSION = 1   # bump on any logic change in this file or step_stamps.py: the rules part hashes constants only, not function bodies
RECORD = "bake_reuse.json"
ROOT = step_stamps.ROOT
B = step_stamps.B
# folder entries that are bookkeeping, not bake output: never part of the folder digest
VOLATILE_NAMES = {RECORD, RECORD + ".tmp", "bake_record.json", "bake_record.json.tmp", step_stamps.STAMPS, step_stamps.STAMPS + ".tmp",
                  "impostors_inputs.json", "impostor_cards_inputs.json"}
VOLATILE_DIRS = {step_stamps.CACHE_DIR, "__pycache__", ".step_done"}   # .step_done: build_map.py DONE_DIR, bookkeeping
VOLATILE_SUFFIXES = (".tmp", ".restore")
# Written into a host's folder by the stage (build_map.stage_mp_hosted) when missing, after the host's record: a new one is no change
# of the bake. One the record already holds is still compared. Not in rules_part, so adding a name rebakes no map.
STAGE_MADE = ("sky_zanzibar.bin",)
# tracked data the bake scripts read by name (not by import). Their .py files are keyed per step through the closure, so a code change only
# moves the maps whose steps run it; a data change moves every map (no per-step data inventory exists for the undeclared steps).
DATA_DIRS = ("tools/assets", "tools/audio", "tools/mapeditor", "import", "assets_editable")
# TEXT IS NOT MAP DATA (Lead 2026-12-03, her "Why does text rebake maps? That makes zero sense."). src/lang_*.json, tag_text_en.json, menu_widgets.h and the fonts were
# data of EVERY map (Parity 2026-11-29: src/ is outside DATA_DIRS), so one new menu row rebaked every map. What reads them is not a map bake: stage_lang_map /
# stage_lang_tables bake the tables at the disc stage (after all map jobs, into the disc folder, never assets_build/<map>), and convert_fonts writes assets_build/menu with its own
# --if-stale stamp (the stage runs it). The ONE per-map output that reads text is the 'subtitles' step's Japanese blob and glyph file (convert_subtitles.py): the ids are
# indexes into the charset of all of lang_ja.json, and the map's glyph file holds the characters of its H / T text. text_part() hashes exactly that, for the maps that run the step.
TEXT_TTF = "third_party/ibm-plex-sans-jp/*.ttf"   # the glyph bitmaps of the ja glyph file
DATA_FILES = (step_stamps.TAG_DEFS,)
# the sources the vehicle and plane probes are built from (step_stamps.VEHICLE_C): data of the maps whose table runs one of these steps only (cinematics: build_cinematics ->
# cinematic_vehicles; vehicle-paths: recorded_paths), hashed as c_normal reads them (comments and layout move nothing). The 13 MULTIPLAYER maps run neither.
PROBE_STEPS = ("cinematics", "vehicle-paths")
PROBE_DATA = step_stamps.VEHICLE_C
# the C files cinematic_vehicles / recorded_paths compile into host DLLs: their #include "..." closure is data too (VEHICLE_C names the first level only)
PROBE_C = ("tests/vehicle_bake_probe.c", "tests/plane_probe.c", "src/vehicle.c", "src/collision.c")
INCLUDE_DIRS = ("src", "tests", "third_party/SH4DER-PVR/third_party/sh4zam/include", "third_party/SH4DER-PVR/third_party/kosmaths/include")
INCLUDE = re.compile(rb'^[ \t]*(?:#|%:)[ \t]*include[ \t]*(?:"([^"]+)"|<([^>]+)>)', re.M)   # "own folder, then INCLUDE_DIRS"; <INCLUDE_DIRS only>
CORTANA2 = re.compile(r"^\s*#define\s+CORTANA2\s+(\S+)", re.M)   # src/level.c's engine switch (apply_preferred_models.CORTANA2_ENGINE): b40 / c40 / d40's look
EDITOR_MAPS = "assets_editable/dce-map-editor/maps"   # one folder per map: another map's folder never moves this one
# settings that change a bake's bytes (step_stamps.setting: environment first, then config.local; values hashed, never written)
SETTINGS = ("HALO_XISO", "HALO2_XISO", "DCE_SENV_R565", "DC_BAKE_NUMBA", "FFMPEG", "KOS_BASE")
TOOLS = ("ffmpeg", "wav2adpcm", "gcc", "numba")
PACKAGES = ("numpy", "Pillow")   # Pillow: convert_bitmaps / convert_models / custom_models / apply_preferred_models / convert_fonts
# not in the fingerprint, by design: --effort and the thread budget (how many at once, never the bytes), PLAY_MODE / DISC_CUTS as written
# (disc_profile.signature() is what the bakes apply: emulator and gdemu are the same full quality), the content (campaign / multiplayer / both
# chooses WHICH maps are baked; steps() has no content input)


def _sha1(path: Path) -> str:
    h = hashlib.sha1()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


_MEMO = {}   # (absolute path, size, mtime_ns) -> sha1, for this process: the shared data (DATA_DIRS, about 375 MB) is read once, not once per map


class Hasher:
    """sha1 of files, reusing a recorded hash when (size, mtime_ns) are unchanged (the record's own cache: a second --all hashes almost nothing)."""

    def __init__(self, cache=None):
        self.cache = dict(cache or {})
        self.seen = {}

    def __call__(self, path: Path, key: str, digest_of=None) -> str:
        """digest_of: another hash of the file than its bytes' sha1 (step_stamps.c_sha1: a C source without its comments and layout); the key then says so."""
        st = path.stat()
        old = self.cache.get(key)
        memo = (str(Path(path).resolve()), st.st_size, st.st_mtime_ns, digest_of is not None)
        if old and old[0] == st.st_size and old[1] == st.st_mtime_ns:
            digest = old[2]
        else:
            digest = _MEMO.get(memo) or (digest_of or _sha1)(path)
        _MEMO[memo] = digest
        self.seen[key] = [st.st_size, st.st_mtime_ns, digest]
        return digest


def folder_files(folder: Path, hasher: Hasher, prefix: str = "") -> dict:
    """{posix path: sha1} of every bake output under folder (VOLATILE left out)."""
    out = {}
    folder = Path(folder)
    if not folder.is_dir():
        return out
    for dirpath, dirnames, filenames in os.walk(folder):
        dirnames[:] = sorted(d for d in dirnames if d not in VOLATILE_DIRS)
        for f in sorted(filenames):
            if f in VOLATILE_NAMES or f.endswith(VOLATILE_SUFFIXES):
                continue
            p = Path(dirpath) / f
            rel = p.relative_to(folder).as_posix()
            out[rel] = hasher(p, prefix + rel)
    return out


def _script_refs(path: Path, root: Path) -> set:
    """The local scripts a file names in a string literal ("convert_h2bsp.py", T + "x.py", "tools/audio/x.py"): a bake that runs another
    script as a child process reads its code too, which an import walk never sees."""
    try:
        tree = ast.parse(path.read_text(encoding="utf-8", errors="replace"))
    except (OSError, SyntaxError):
        return set()
    out = set()
    for node in ast.walk(tree):
        if isinstance(node, ast.Constant) and isinstance(node.value, str) and node.value.endswith(".py") and len(node.value) < 200:
            name = Path(node.value.replace("\\", "/")).name
            for d in step_stamps.MODULE_DIRS:
                if (root / d / name).is_file():
                    out.add(f"{d}/{name}")
                    break
    return out


def script_closure(scripts, root=None) -> list:
    """step_stamps.source_closure, plus every script named in a string literal of the files found, to a fixed point. Repo-relative, sorted."""
    root = Path(ROOT if root is None else root)
    root = Path(root)
    found, todo = set(), set(scripts)
    while todo:
        new = set(step_stamps.source_closure(sorted(todo), root)) - found
        found |= new
        todo = set()
        for rel in new:
            todo |= _script_refs(root / rel, root) - found
    return sorted(found)


def _script_of(command) -> str:
    return next((str(c).replace("\\", "/") for c in command if str(c).endswith(".py")), "")


def data_files(name: str, hasher: Hasher, root=None, table=None) -> dict:
    """{repo path: sha1} of the tracked non-code inputs of a map bake (DATA_DIRS without .py, DATA_FILES); other maps' editor folders left out. The probe sources (PROBE_DATA and the
    #include closure of PROBE_C) only for a map whose `table` runs a PROBE_STEPS step (every map when no table is given); their C files as step_stamps.c_sha1 reads them."""
    root = Path(ROOT if root is None else root)
    root = Path(root)
    out = {}
    own = f"{EDITOR_MAPS}/{name}/"
    for d in DATA_DIRS:
        base = root / d
        if not base.is_dir():
            continue
        for dirpath, dirnames, filenames in os.walk(base):
            dirnames[:] = sorted(x for x in dirnames if x != "__pycache__")
            for f in sorted(filenames):
                p = Path(dirpath) / f
                rel = p.relative_to(root).as_posix()
                if p.suffix == ".py" or p.suffix == ".pyc":
                    continue
                if rel.startswith(EDITOR_MAPS + "/") and not rel.startswith(own):
                    continue
                out[rel] = hasher(p, "data:" + rel)
    for g in DATA_FILES:
        for p in sorted(root.glob(g)):
            if p.is_file():
                rel = p.relative_to(root).as_posix()
                out[rel] = hasher(p, "data:" + rel)
    if table is not None and not any(s in table for s in PROBE_STEPS):
        return out
    for g in PROBE_DATA:
        for p in sorted(root.glob(g)):
            if p.is_file():
                out[p.relative_to(root).as_posix()] = _probe_hash(hasher, p, root)
    for rel in include_closure(PROBE_C, root):
        if rel not in out:
            out[rel] = _probe_hash(hasher, root / rel, root)
    return out


def _probe_hash(hasher: Hasher, p: Path, root: Path) -> str:
    rel = p.relative_to(root).as_posix()
    if p.suffix in step_stamps.C_SUFFIXES:
        return hasher(p, "cdata:" + rel, step_stamps.c_sha1)
    return hasher(p, "data:" + rel)


def text_part(name: str, table: dict, hasher: Hasher, root=None) -> dict:
    """What a map's bake reads of the translations: only the Japanese subtitle blob and glyph file of a map that runs the 'subtitles' step and has ja rows. {} for every other map:
    a new menu / HUD / tag row, a changed English string or a translation that adds no new Japanese character moves no map. {"charset", "level", "ttf"}: digests of the shared glyph
    list (lang_ja.json + the ja subtitle texts: tools/assets/subtitle_blob.py _ja_charset), of this map's H / T ja text (lang_strings.ja_level_text) and the glyph font."""
    root = Path(ROOT if root is None else root)
    if "subtitles" not in table or not (root / "assets_editable" / "subtitles" / "ja" / f"{name}.json").is_file():
        return {}
    tools = str(root / "tools")
    for extra in (tools, str(Path(tools) / "assets")):
        if extra not in sys.path:
            sys.path.append(extra)
    import lang_strings
    import subtitle_blob
    charset = hashlib.sha1("".join(subtitle_blob._ja_charset()).encode("utf-8")).hexdigest()[:16]
    # the glyph file holds the ids of the non-ASCII characters of this map's H / T text (convert_subtitles.ja_glyph_file), never the text: a new HUD row made of known characters moves no map
    level = hashlib.sha1("".join(sorted({ch for t in lang_strings.ja_level_text(name) for ch in t if ord(ch) > 126})).encode("utf-8")).hexdigest()[:16]
    ttf = {p.relative_to(root).as_posix(): hasher(p, "data:" + p.relative_to(root).as_posix()) for p in sorted(root.glob(TEXT_TTF)) if p.is_file()}
    fallback = {p.relative_to(root).as_posix(): hasher(p, "data:" + p.relative_to(root).as_posix()) for p in (root / "tools" / "assets" / "ja_fallback_readings.json",) if p.is_file()}   # the kanji written as kana (lang_strings.ja_fold)
    return {"charset": charset, "level": level, **ttf, **fallback}


def include_closure(files, root=None) -> list:
    """Repo paths of the C files and every header they reach: #include "..." from the file's own folder first, then INCLUDE_DIRS; #include <...> from
    INCLUDE_DIRS only (the probe DLLs' -I folders), as the compiler looks. A header in none of them (the C library's) is left out. Every branch of an
    #if is followed: a header the host build never compiles is still an input (more maps move, never fewer)."""
    root = Path(ROOT if root is None else root)
    found, todo = set(), [f for f in files if (root / f).is_file()]
    while todo:
        rel = todo.pop()
        if rel in found:
            continue
        found.add(rel)
        try:
            text = (root / rel).read_bytes()
        except OSError:
            continue
        for quoted, angled in INCLUDE.findall(text):
            inc = (quoted or angled).decode("utf-8", "replace")
            for base in ((Path(rel).parent.as_posix(),) if quoted else ()) + INCLUDE_DIRS:
                p = root / base / inc
                if p.is_file():
                    todo.append(p.resolve().relative_to(root.resolve()).as_posix())
                    break
    return sorted(found)


def _version(dist: str) -> str:
    try:
        import importlib.metadata
        return importlib.metadata.version(dist)
    except Exception:
        return "none"


def settings_part() -> dict:
    import disc_profile
    out = {k: step_stamps.setting(k) for k in SETTINGS}
    out["disc_profile"] = disc_profile.signature()   # the cuts the bakes apply (gdrom only), "full" otherwise
    out["h2_maps"] = h2_maps_identity()
    out["CORTANA2"] = cortana2()
    return out


def cortana2(root=None) -> str:
    """The value of src/level.c's #define CORTANA2 ("none" without it): apply_preferred_models bakes b40 / c40 / d40 for it."""
    try:
        m = CORTANA2.search((Path(ROOT if root is None else root) / "src" / "level.c").read_text(encoding="utf-8", errors="replace"))
    except OSError:
        return "none"
    return m.group(1) if m else "none"


def h2_maps_identity() -> str:
    """The Halo 2 map files the H2 bakes read (export/h2/maps and DCE_H2_MAPS): names, sizes, times, hashed (paths never written)."""
    dirs = [Path(p) for p in os.environ.get("DCE_H2_MAPS", "").split(os.pathsep) if p] + [ROOT / "export" / "h2" / "maps"]
    rows = []
    for d in dirs:
        if d.is_dir():
            rows += [f"{p.name}|{p.stat().st_size}|{p.stat().st_mtime_ns}" for p in sorted(d.glob("*.map"))]
    return hashlib.sha256("\n".join(rows).encode()).hexdigest()[:16]


@functools.lru_cache(maxsize=None)   # ffmpeg / gcc are asked once per bake, not once per map
def _tools_identity() -> tuple:
    out = {t: step_stamps.tool_identity(t) for t in TOOLS}
    out.update({p: _version(p) for p in PACKAGES})
    out["python"] = "%d.%d" % sys.version_info[:2]
    return tuple(sorted(out.items()))


def tools_part() -> dict:
    return dict(_tools_identity())


def external_paths(name: str, table: dict) -> dict:
    """{assets_build-relative folder or file: the map whose bake writes it ("" = not a map of this build)} that the map's steps read outside
    its own folder. Audited 2026-11-29 (tests/test_bake_reuse.py pins the list of bake scripts that name assets_build)."""
    import mp_maps
    out = {}
    if "ff-terminal" in table:   # ff_terminal_model.py DONORS: the computer bank is copied from a built donor's packs
        import ff_terminal_model
        for donor in ff_terminal_model.DONORS:
            for f in ("models.pak", "models.json", "bitmaps.pak", "tagindex.bin", "tags.pak"):
                out[f"{donor}/{f}"] = donor
    if "skull-model" in table:   # skull_model.py build_ball_fp: the ball's first person graph out of the source map's converted tags
        import skull_model
        out[f"{skull_model.SOURCE_MAP}/tags.pak"] = skull_model.SOURCE_MAP
    for h2, host in mp_maps.MP_H2_HOSTED.items():   # the hosted Halo 2 arenas: convert_h2bsp.py output (h2_ambience, mp_nav_bake, export_netgame_h2)
        if host == name:
            out[f"h2/{h2}"] = ""
    if "h2-ambience" in table:   # h2_ambience.py CE_LOOPS: an imported Halo CE loop read out of another map's ambient bank
        import h2_ambience
        for h2, host in mp_maps.MP_H2_HOSTED.items():
            ce = h2_ambience.CE_LOOPS.get(h2) if host == name else None
            if ce:
                out[f"{ce['map']}/{ce['file']}"] = ce["map"]
    if "vehicle-imports" in table:   # mp_banshee.py: the Halo CE vehicles' rows read out of built campaign maps (F-MMP-BANSHEE, F-MMP-WRAITH)
        import mp_banshee
        for v in mp_banshee.VEHICLES.values():
            if "donor" not in v:   # a Halo 2 vehicle: read from the Halo 2 map (h2_maps_identity)
                continue
            for f in ("models.pak", "models.json", "bitmaps.pak", "bitmaps.json", "anims.pak", "tagindex.bin", "vehicles.bin", "vehcoll.pak", "vehfeat.pak", "weapons.bin") \
                    + (("tags.pak",) if v["seat_entry"] else ()):   # tags.pak: the enter clip of a seat_entry biped (mp_banshee.seat_entry_offset)
                out[f"{v['donor']}/{f}"] = v["donor"]
    if "cinematics" in table:   # build_cinematics: the frozen profile pin (step_stamps "^cutscene-profile-build.json")
        out["cutscene-profile-build.json"] = ""
    out.pop(name, None)
    return {k: v for k, v in out.items() if v != name}


@functools.lru_cache(maxsize=None)
def _donor_rows(donor: str, index_stat: tuple, models_stat: tuple) -> str:   # the stats key the cache: a donor another step rewrote is read again
    import ff_terminal_model as ff
    rows = ff.cm.read_tagindex((Path(donor) / "tagindex.bin").read_bytes())
    try:
        dtag = next(i for i, (c, n, _f) in enumerate(rows) if c == ff.MODE and n == ff.MODEL)
        blob = dict(ff.cm.read_models((Path(donor) / "models.pak").read_bytes()))[dtag]
    except (StopIteration, KeyError):
        return "missing"
    used = sorted({dtag, *(t for _o, t in ff.tag_refs(blob))})
    return "rows:" + hashlib.sha1(json.dumps([[t, rows[t][0].hex(), rows[t][1], rows[t][2]] for t in used if t < len(rows)]).encode()).hexdigest()


def donor_terminal_rows(donor: Path) -> str:
    """What ff_terminal_model.apply reads out of a donor's tagindex.bin, as a digest: tag id, class, name and flags of the buy terminal model and of
    every tag its blob names (the step copies those rows by name). Rows appended after them (a10's skull model, the fanfare, custom models) do not move
    it, so a10's profile bake (build-game.ps1, after --all) rewriting a10/tagindex.bin no longer leaves the FIREFIGHT maps' records stale. The donor's
    models.pak and bitmaps.pak stay whole-file hashes. "missing" when the donor has no index, no models.pak or no terminal."""
    donor = Path(donor)
    try:
        stats = [(s.st_size, s.st_mtime_ns) for s in ((donor / "tagindex.bin").stat(), (donor / "models.pak").stat())]
        return _donor_rows(str(donor), *stats)
    except (OSError, ValueError):   # no file; ValueError = custom_models.CustomModelError (not a DCTI / DCMP file)
        return "missing"


def externals_part(name: str, table: dict, hasher: Hasher, built=None) -> dict:
    built = Path(B if built is None else built)
    out = {}
    donors = set()
    if "ff-terminal" in table:   # ff_terminal_model DONORS: of the donor's tagindex.bin only the terminal's rows count
        import ff_terminal_model
        donors = {f"{d}/tagindex.bin" for d in ff_terminal_model.DONORS}
    for rel in sorted(external_paths(name, table)):
        p = Path(built) / rel
        if rel in donors and p.is_file():
            out[rel] = donor_terminal_rows(p.parent)
        elif p.is_dir():
            out.update({f"{rel}/{k}": v for k, v in folder_files(p, hasher, "ext:" + rel + "/").items()})
        elif p.is_file():
            out[rel] = hasher(p, "ext:" + rel)
        else:
            out[rel] = "missing"
    return out


def rules_part() -> str:
    """sha of the rules that decide what a map's bake is made from. This module and step_stamps.py are not inputs (step_stamps.NOT_INPUTS), so an
    edit of their code (a message, the gate's own logic) moves nothing; an edit of a rule (a step's inputs, the data folders, the probe set, the
    include rules, what is no input) moves every map once."""
    rules = {"version": VERSION, "data_dirs": DATA_DIRS, "data_files": DATA_FILES, "text_ttf": TEXT_TTF, "probe_steps": PROBE_STEPS, "probe_data": PROBE_DATA,
             "probe_c": PROBE_C, "include_dirs": INCLUDE_DIRS, "include": INCLUDE.pattern.decode("utf-8"), "editor_maps": EDITOR_MAPS, "settings": SETTINGS,
             "tools": TOOLS, "packages": PACKAGES, "volatile": [sorted(VOLATILE_NAMES), sorted(VOLATILE_DIRS), VOLATILE_SUFFIXES],
             "steps": step_stamps.STEPS, "module_dirs": step_stamps.MODULE_DIRS, "vehicle_c": step_stamps.VEHICLE_C, "nav": step_stamps.NAV,
             "tag_defs": step_stamps.TAG_DEFS, "disc_keys": step_stamps.DISC_KEYS, "not_inputs": step_stamps.NOT_INPUTS, "partial": step_stamps.PARTIAL_INPUTS,
             "c_suffixes": step_stamps.C_SUFFIXES, "c_raw": step_stamps.C_RAW.pattern.decode("utf-8"), "process_only": step_stamps.PROCESS_ONLY}
    return hashlib.sha256(json.dumps(rules, sort_keys=True, default=list).encode()).hexdigest()[:16]


def fingerprint(name: str, table: dict, flags: dict, hasher: Hasher, root=None, built=None) -> dict:
    """{"stamp", "parts"}: what the map's bake is made from (VERSION, steps and their code, data, settings, tools, flags, external files)."""
    root = Path(ROOT if root is None else root)
    built = Path(B if built is None else built)
    scripts = sorted({_script_of(c) for c in table.values()} - {""} | {"tools/assets/build_map.py"})
    steps = {s: step_stamps.command_key(c) for s, c in table.items()}
    parts = {
        "version": VERSION,
        "rules": rules_part(),
        "steps": steps,
        "sources": {s: step_stamps.source_sha(s, root) for s in script_closure(scripts, root)},
        "data": data_files(name, hasher, root, table),
        "text": text_part(name, table, hasher, root),
        "settings": settings_part(),
        "tools": tools_part(),
        "flags": dict(sorted(flags.items())),
        "externals": externals_part(name, table, hasher, built),
    }
    return {"stamp": stamp_of(parts), "parts": parts}


def stamp_of(parts: dict) -> str:
    return hashlib.sha256(json.dumps(parts, sort_keys=True).encode()).hexdigest()[:16]


def retake_externals(fp: dict, name: str, table: dict, hasher: Hasher, built=None) -> dict:
    """fp with only its other-map files read again.

    The sources, data and settings stay as the plan took them."""
    parts = dict(fp["parts"])
    parts["externals"] = externals_part(name, table, hasher, built)
    return {"stamp": stamp_of(parts), "parts": parts}


def read(map_dir: Path) -> dict:
    try:
        return json.loads((Path(map_dir) / RECORD).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}


def _first_difference(old: dict, new: dict) -> str:
    if old.get("version") != new.get("version"):
        return f"record version {old.get('version')} (now {new.get('version')})"
    if old.get("rules") != new.get("rules"):
        return "bake rules changed (bake_reuse.py / step_stamps.py rules)"
    for part in ("steps", "sources", "data", "text", "settings", "tools", "flags", "externals"):
        a, b = old.get(part, {}), new.get(part, {})
        moved = sorted(k for k in set(a) | set(b) if a.get(k) != b.get(k))
        if moved:
            return f"{part} changed: {moved[0]}" + (f" (+{len(moved) - 1})" if len(moved) > 1 else "")
    return "fingerprint changed"


def check(name: str, table: dict, flags: dict, root=None, built=None, stale_steps=None):
    """(current, reason, fingerprint, hasher) of one map. stale_steps: verify_build_inputs.stale_bake_steps(built, name, root) (computed here when None)."""
    root = Path(ROOT if root is None else root)
    built = Path(B if built is None else built)
    map_dir = Path(built) / name
    rec = read(map_dir)
    hasher = Hasher(rec.get("hashes"))
    fp = fingerprint(name, table, flags, hasher, root, built)
    if not rec:
        return False, "no reuse record yet", fp, hasher
    if rec.get("version") != VERSION or not rec.get("complete"):
        return False, "record incomplete or from another version", fp, hasher
    if rec.get("stamp") != fp["stamp"]:
        return False, _first_difference(rec.get("parts", {}), fp["parts"]), fp, hasher
    now = folder_files(map_dir, hasher)
    was = rec.get("folder", {})
    missing = sorted(set(was) - set(now))
    if missing:
        return False, f"output missing: {missing[0]}" + (f" (+{len(missing) - 1})" if len(missing) > 1 else ""), fp, hasher
    moved = sorted(k for k in now if was.get(k) != now[k] and not (k in STAGE_MADE and k not in was))
    if moved:
        return False, f"output changed since its bake: {moved[0]}" + (f" (+{len(moved) - 1})" if len(moved) > 1 else ""), fp, hasher
    if stale_steps is None:
        tools = str(Path(root) / "tools")
        if tools not in sys.path:
            sys.path.append(tools)
        import verify_build_inputs
        stale_steps = verify_build_inputs.stale_bake_steps(Path(built), name, Path(root))
    if stale_steps:
        return False, "make disc would refuse: stale " + ", ".join(stale_steps), fp, hasher
    return True, "current", fp, hasher


def plan(names, tables: dict, flags: dict, root=None, built=None, stale=None, force=()) -> dict:
    """{map: (current, reason, fingerprint, hasher)} for a batch. A map that reads a file of a map rebaked in this batch (external_paths) is not
    current either (to a fixed point): it must read what that bake writes. force: maps baked whatever their record says (named on the command line)."""
    root = Path(ROOT if root is None else root)
    built = Path(B if built is None else built)
    out = {n: check(n, tables[n], flags, root, built, None if stale is None else stale.get(n, [])) for n in names}
    for n in force:
        if n in out:
            out[n] = (False, "named on the command line", *out[n][2:])
    changed = True
    while changed:
        changed = False
        for n in names:
            if not out[n][0]:
                continue
            deps = {m for m in external_paths(n, tables[n]).values() if m}
            redo = sorted(m for m in deps if m in out and not out[m][0])
            if redo:
                out[n] = (False, f"reads {redo[0]}, rebaked in this run", *out[n][2:])
                changed = True
    return out


_LOCK = threading.Lock()   # build_batches runs a map's jobs as threads of one process (an MP host and its arenas' jobs share the folder)
_INVALID = set()           # map folders marked incomplete in this process and not recorded since: marked once, not once per job or phase


def invalidate(map_dir: Path) -> None:
    """Before a map's bake writes anything: the record says incomplete, so a bake that stops half way is never reused. Once per folder until
    write() records it again (build_batches marks every map on the main thread before it submits a job; build() calls it for the other callers)."""
    map_dir = Path(map_dir)
    key = str(map_dir.resolve())
    with _LOCK:
        if key in _INVALID:
            return
        _INVALID.add(key)
        if (map_dir / RECORD).is_file():
            tmp = map_dir / (RECORD + ".tmp")
            tmp.write_text(json.dumps({"version": VERSION, "complete": False}), encoding="utf-8")
            os.replace(tmp, map_dir / RECORD)


def write(map_dir: Path, fp: dict, hasher: Hasher) -> None:
    """After the map's whole table ran and succeeded: the fingerprint taken BEFORE it ran (what it was made from; a file another map rewrote
    meanwhile is then seen as changed next time: one more bake, never a wrong reuse) and its folder as it is now."""
    map_dir = Path(map_dir)
    folder = folder_files(map_dir, hasher)
    rec = {"version": VERSION, "complete": True, "stamp": fp["stamp"], "parts": fp["parts"], "folder": folder,
           "hashes": hasher.seen, "utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())}
    with _LOCK:
        tmp = map_dir / (RECORD + ".tmp")
        tmp.write_text(json.dumps(rec, indent=1, sort_keys=True), encoding="utf-8")
        os.replace(tmp, map_dir / RECORD)
        _INVALID.discard(str(map_dir.resolve()))
