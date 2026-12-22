#!/usr/bin/env python3
"""Refuse to build a disc image from forbidden or stale inputs (docs/BUILD.md "Strict build requirements", "Build self-checks").

Run by `make disc` before the ELF is scrubbed and the image is written, so every route to an image passes it
(tools/build-game.ps1, tools/build-game.sh, bare make).  Standard library only: it runs under the MSYS2 python too.
Read only: it never writes a file.

usage:
  verify_build_inputs.py <disc assets dir> [assets_build dir] [--root DIR] [--cdi IMAGE] [--release] [--gallery-only]
  verify_build_inputs.py --gallery-status [--root DIR] [--built DIR] [--cdi IMAGE] [--release]
      exit 0 gallery.pak current, 3 stale (build-game.ps1 then runs build_gallery.py), 1 a release build lacks the Halo 2 scene maps
  verify_build_inputs.py --reuse-status [DISC] [--root DIR] [--built DIR]   each map's bake_reuse verdict (read only, exit 0)

Each failure names the map, the file, why, and the exact command that fixes it.  Hard failures (exit 1):
  1. Cortana is the Halo 2 model, never Halo CE's: in a10, b40, c40 and d40 the Cortana row of assets_build/<map>/models.json carries
     `preferred` = the package AND the package's CURRENT signature (preferred_skin / preferred_tex, as tools/assets/apply_preferred_models.py
     signature / texture_signature compute them from the tracked import/prefer/characters/cortana/cortana.dcactor).
  2. Stale stage: every built map of the disc's release disc(s) is staged, and the staged models.pak, bitmaps.pak, tagindex.bin, anims.pak,
     vehcoll.pak, vehfeat.pak and sfx/matfx.bin are byte for byte the built ones; the staged arenas.bin is byte for byte
     tools/assets/outpost_arenas/<map>.bin (also in the FIREFIGHT copies ffc40 / ffmaw).
  3. Stale bake: a staged models.pak, bitmaps.pak, vehcoll.pak, vehfeat.pak, anims.pak or sfx/matfx.bin made by an older generator (STEP_SOURCES).
     With a bake record (assets_build/<map>/bake_record.json, written by build_map.py after each recorded step) the
     generator files' hashes decide; without one, the file's time against the generator files' time (git commit time for a clean tracked
     file, so a fresh clone does not look newer than its assets), and a models.pak without a record is a WARNING naming the re-bake.
  4. The FIREFIGHT / OUTPOST buy terminal (h computer bank) whole in every staged map that hosts a run (tagindex row + models.pak row +
     every bitmap it names).
  5. The disc root: difficulty.argb (the menu's difficulty icons), gallery.pak + gallery_shadow_proxy.pak = assets_build/gallery/disc1 and
     current (gallery_status), story_art.pak = assets_build/story_art.pak and newer than docs/images/outpost (absent folder: warning).
  6a. Disc profile (tools/assets/disc_profile.py): the map audio (audio_manifest.json encoding.profile) and the songs (profile_record.json) were
     baked with the cuts the build is made with (DISC_CUTS, PLAY_MODE); a switch needs the audio steps run again. Nothing recorded is "full".
  7. Locked chunk visibility (#310, tools/assets/static_bakes.py): every staged .vis of a BSP the lock names is the approved table byte for byte
     (artifact and rejected: tools/assets/static_bakes/chunkvis/<bsp>.vis, intentional-none: no table or an empty one), and the store holds the
     recorded bytes. Never a ray: it compares hashes.
  6. A release (numbered) image (--release, or --cdi named halo-dce-v<NN>-b<N>...cdi, or DCE_RELEASE=1): the Halo 2 maps of her
     scene clips (H2_SCENE_MAPS, in DCE_H2_MAPS or export/h2/maps).  Any other build: a warning.
  8. The live normal map (tools/assets/torch_bump.py, always on): every listed map's bitmaps.json holds its listed bump maps at the listed side (torch_problems).
  9. Bake reuse (PF-3, reuse_problems): every staged map's assets_build/<map>/bake_reuse.json (complete, this VERSION, the fingerprint of today's steps, scripts, data, settings, tools, flags and
     files read from other maps, its folder as recorded) is current: the verdict build_map.py --all acts on. A map it would bake again is refused on a numbered image, a warning on any other.
"""
import ast
import hashlib
import json
import os
import re
import struct
import subprocess
import sys
import time
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import devmode  # noqa: E402  (the dev flag file: /devmode.bin)
sys.path.append(str(Path(__file__).resolve().parent / "assets"))   # appended: tools/ never shadows a tools/assets module
import disc_profile  # noqa: E402  (the disc-space cuts and what they were baked with; standard library only)
import static_bakes  # noqa: E402  (#310 locked chunk visibility; standard library only)

ROOT = Path(__file__).resolve().parents[1]
MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")
# mirror of mp_maps.MP_H2_VEHICLES
MP_H2_VEHICLES = ("zanzibar", "foundation", "burial_mounds", "dune", "containment", "triplicate",
                  "turf", "coagulation", "headlong", "waterworks", "deltatap")
MP_H2_PACK = {"dune": "bloodgulch", "warlock": "hangemhigh", "deltatap": "hangemhigh", "gemini": "hangemhigh", "elongation": "hangemhigh",
              "containment": "bloodgulch", "triplicate": "bloodgulch", "turf": "bloodgulch", "backwash": "hangemhigh"}   # mirror of mp_maps.MP_H2_PACK (#589)
MP_H2_RETAIL2 = {"coagulation": "bloodgulch", "headlong": "bloodgulch", "waterworks": "bloodgulch", "h2_beavercreek": "hangemhigh"}   # mirror of mp_maps.MP_H2_RETAIL2 (#594)
MP_H2_OBJECTS = ("midship", "lockout", "cyclotron", "zanzibar", "foundation", "colossus", "burial_mounds", "ascension") + tuple(MP_H2_PACK) + tuple(MP_H2_RETAIL2)   # tools/assets/mp_maps.py MP_H2_OBJECTS (tests/test_mp_disc3.py pins both mirrors): the hosted maps staged as the --objects variant (#499)
MP_H2_HOSTED = {"midship": "hangemhigh", "lockout": "hangemhigh", "cyclotron": "hangemhigh", "zanzibar": "bloodgulch",
                "foundation": "hangemhigh", "colossus": "hangemhigh", "burial_mounds": "bloodgulch", "ascension": "hangemhigh",
                **{h2: host for h2, host in MP_H2_PACK.items()
                   if any((d / f"{h2}.map").is_file() for d in [Path(p) for p in os.environ.get("DCE_H2_MAPS", "").split(os.pathsep) if p] + [ROOT / "export" / "h2" / "maps"])}, **MP_H2_RETAIL2}   # tools/assets/mp_maps.py MP_H2_HOSTED (standard library only here: a mirror, tests/test_mp_disc3.py keeps them equal): the retail maps, then each extracted Map Pack map, then the #594 maps
MP_CE_MAPS = ("beavercreek", "sidewinder", "damnation", "ratrace", "prisoner", "hangemhigh", "chillout", "carousel", "boardingaction", "bloodgulch", "wizard", "putput", "longest")   # mp_maps.MP_MAPS (tests/test_mp_dco_touch.py keeps them equal)
H2_ARENA_GENERATORS = ("tools/assets/convert_h2bsp.py", "tools/assets/h2bsp.py", "tools/assets/h2map.py", "tools/assets/h2_shader_roles.py", "tools/assets/h2_collision.py", "tools/assets/h2_objects.py")   # what makes assets_build/h2/<arena>/<arena>.dcb and .h2bm (the staged hosted arenas are copies of them)
MP_HOSTED_BSP_FILES =(".dcb", ".dco", ".dcn", ".dcc", ".dcm", ".h2bm", ".pl")   # build_map.stage_mp_hosted: what level.c opens of a hosted match map
DISC_OF = {"a10": 1, "a30": 1, "a50": 1, "b30": 1, "b40": 1, "c10": 2, "c20": 2, "c40": 2, "d20": 2, "d40": 2}   # tools/assets/build_map.py MAPS
CORTANA_MODELS = {   # map -> the retail model path the H2 package is built onto (apply_preferred_models.py PREFER_ALSO)
    "a10": "characters\\cortana\\cortana",
    "b40": "characters\\cortana\\halo_enhanced\\halo_enhanced",
    "c40": "characters\\cortana\\halo_enhanced\\halo_enhanced",
    "d40": "characters\\cortana\\cortana",
}
JIGGLE_TARGETS = {"characters\\cortana\\cortana", "characters\\cortana\\halo_enhanced\\halo_enhanced"}   # apply_preferred_models.JIGGLE_PREFERRED
PACKAGE = "import\\prefer\\characters\\cortana\\cortana.dcactor"   # as models.json `preferred` names it
PACKAGE_REL = "import/prefer/characters/cortana/cortana.dcactor"
# FIREFIGHT / OUTPOST buy terminal (src/ff_terminal.h FFT_MODEL_NAME): copied into these maps by the build_map.py ff-terminal step; a10 and d40 carry it natively
FF_TERMINAL_MODEL = "levels\\a10\\devices\\h computer bank\\h computer bank"
FF_TERMINAL_COPIED = ("a30", "b30", "b40", "c10", "c20", "c40", "d20")
FF_TERMINAL_NATIVE = ("a10", "d40")
FF_FOLDERS = {"ffc40": "c40", "ffmaw": "d40"}   # disc 1's FIREFIGHT copies (build_map.stage_firefight_disc1) -> their host map
# the Halo 2 maps of her scene clips in DREAMCAST MAGIC (tools/assets/h2_cortana_anims.py H2_SCENES); build_gallery.py skips a missing one silently
H2_SCENE_MAPS = ("05b_deltatowers.map", "07b_forerunnership.map", "08b_deltacontrol.map")
RELEASE_NAME = re.compile(r"^halo-dce-v\d+\.\d+(?:\.\d+)?-b\d+([-.][^\\/]*)?\.cdi$", re.I)   # docs/VERSIONING.md: a numbered image
# build step -> the generator files whose bytes its output depends on (bake_record.json keeps their hashes; point 5 of the hardening)
STEP_SOURCES = {
    "models": ("tools/assets/convert_models.py", "tools/assets/torch_bump.py", "tools/assets/sky_cloud_mesh.py", "tools/assets/sky_clouds.py", "tools/assets/texanim.py", "tools/assets/custom_models.py", "tools/assets/convert_bsp.py", "tools/assets/lily_quads.py",
               "tools/assets/shadow_proxy.py", *(f"tools/assets/shadow_proxy/{n}.json" for n in ("crewman_shadow_proxy", "crewman_reference_boxes"))),   # shadow_proxy: convert_models writes shadow_proxy.pak in this step (F-SHADOW-PROXY-GUARD)
    "bitmaps": ("tools/assets/convert_bitmaps.py", "tools/assets/torch_bump.py", "tools/assets/convert_bsp.py", "tools/assets/holo_merge.py", "tools/assets/lily_quads.py", "tools/assets/opaque_runtime.py", "tools/assets/metal_relief.py", "tools/assets/metal_relief.json", "tools/assets/pvr_bump.py",
                *(f"tools/assets/opaque_runtime/{m}.json" for m in ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40", "bloodgulch", "hangemhigh")),
                *(f"tools/assets/holo_flip_side/{m}.json" for m in ("b40",))),   # opaque_runtime: the RGB565 stragglers table (F-RGB565-STRAGGLERS); convert_bsp.base_map: both steps read the map through it; holo_merge: the holo flipbook entries; lily_quads: the lily quads' quad (models) and baked bitmap (bitmaps)
    "vehicle-collision": ("tools/assets/convert_vehicle_collision.py",),
    "matfx": ("tools/assets/export_matfx.py",),
    "weapons": ("tools/assets/export_weapons.py", "tools/assets/campaign_sword_weapons.py",
                "tools/assets/mp_weapons.py", "tools/assets/mp_h2_weapons.py",
                "tools/assets/mp_h2_guns.py", "tools/assets/campaign_sword_sounds.py",
                "tools/assets/mp_h2_sounds.py"),   # the sword clips file sfx/h2sword.bin is written by this step too
    "audio": ("tools/audio/convert_audio.py", "tools/assets/fanfare_audio.py", "tools/audio/data/grunt_birthday_party.json"),   # F-GRUNT-BIRTHDAY: the skull fanfare in the sfx pak + its tagindex row (a bake before the fanfare must not ship)
    "anims": ("tools/assets/convert_anims.py", "tools/assets/anim_lib.py"),   # #334: anims.pak + ffbody.bin + anims.json (a10 only for the refresh: stale_bake_steps; the Alpha maps are rebaked whole by --all)
    "vehicle-audio": ("tools/assets/vehicle_audio.py", "tools/assets/ambient_bank.py"),   # sfx/vehsfx.bin + the vehl loop blocks (F-CINE-BANSHEE-AUDIO: a d40 vehsfx baked before the Banshee rule must not ship)
    # her Recommended Settings reach a map through these two (F-REC-B22; a30's pod and pilot, F-A30A-POD-HIDE): the map's own profile json is added per map (step_sources), and nothing else
    # about them is recorded here: the bake-step stamps (tools/assets/step_stamps.py) already decide whether `build_map.py --all` reruns them; this is what --refresh-stale sees
    "placements": ("tools/assets/convert_placements.py", "tools/assets/cutscene_profiles.py"),   # placements.json, bsp/*.pl (HIDDEN_BODY_NAMES, map_pin)
    "campaign-runtime": ("tools/assets/convert_campaign.py", "tools/assets/placed_bodies.py", "tools/assets/cutscene_profiles.py"),   # campaign/*.bin incl. bodies.bin, runtime_audit.json
}
PROFILE_STEPS = ("placements", "campaign-runtime")   # steps that also read the map's shipped Recommended Settings profile
PROFILE_DIR = "tools/mapeditor/recommended/profiles"


def step_sources(step: str, map_name: str) -> tuple:
    """STEP_SOURCES[step], plus the map's own Recommended Settings profile for the steps that apply it (another map's profile never makes this map stale)."""
    return STEP_SOURCES[step] + ((f"{PROFILE_DIR}/{map_name}.json",) if step in PROFILE_STEPS else ())
STEP_OUTPUTS = (("models.pak", "models"), ("bitmaps.pak", "bitmaps"), ("vehcoll.pak", "vehicle-collision"), ("vehfeat.pak", "vehicle-collision"),
                ("sfx/matfx.bin", "matfx"), ("weapons.bin", "weapons"), ("sfx/h2sword.bin", "weapons"), ("sfx/vehsfx.bin", "vehicle-audio"), ("tagindex.bin", "audio"), ("anims.pak", "anims"),
                ("placements.json", "placements"), ("campaign/runtime_audit.json", "campaign-runtime"))   # the last two are never staged (.json audit files, PC only): the make-disc gate skips them, --refresh-stale reads them   # the fanfare wrapper rewrites tagindex.bin on every audio run (a10 keeps its audio in assets_build/audio, so the manifest cannot be the output)
STAGED_SAME = ("models.pak", "models_x.pak", "cross_quads.pak", "decals.pak", "cutscene_cards.pak", "bitmaps.pak", "tagindex.bin", "anims.pak", "anims_ff.pak", "vehcoll.pak", "vehfeat.pak", "sfx/matfx.bin")   # staged == built, byte for byte; the subtitle blobs (staged_same()) exist only after the 'subtitles' step (F-SUBTITLES-DCSB)


def staged_same():
    """STAGED_SAME plus the subtitle files of the languages this disc takes (subtitle_blob.disc_file_names, the list the stage reads)."""
    import subtitle_blob   # tools/assets is on sys.path (line 54)
    import lang_strings
    return STAGED_SAME + subtitle_blob.disc_file_names(lang_strings.disabled_codes())
RECORD = "bake_record.json"
# gallery.pak's inputs (tools/assets/build_gallery.py and what it imports or reads); build_gallery.py records their hashes in GALLERY_RECORD
GALLERY_SOURCES = tuple("tools/assets/" + n for n in (
    "build_gallery.py", "h2_cortana.py", "h2_cortana_anims.py", "h2_codecs.py", "h2_chief.py", "h2_chief_hands.py", "h2_chief_cuts.json",
    "h2_chief_poses.json", "h2map.py", "texanim.py", "convert_models.py", "convert_bitmaps.py", "convert_anims.py", "custom_models.py",
    "shadow_proxy.py", "shadow_proxy/crewman_shadow_proxy.json", "shadow_proxy/crewman_reference_boxes.json",   # F-SHADOW-PROXY-GUARD (Parity): the proxy's JSON too
    "env_reflect.py", "ring_sheen.py", "outpost_bodies.py", "halotags.py",
    "outpost_mark_vi_f.py", "chief_sheen.py")) + ("src/gallery.h", PACKAGE_REL)   # #chief-wiring: the Mark VI armour map and its baked relief and sheen
GALLERY_RECORD = "gallery_inputs.json"
TEXT_SUFFIXES = (".py", ".h", ".c", ".json", ".txt", ".md")   # hashed with CRLF folded to LF: a Windows checkout and a clone agree


def gallery_assets():
    """assets_build-relative files gallery.pak is made from: Cortana's package entry (a10), the graphs and shadow shells of every map, a10's
    and c40's tags (her x20 / c40 cutscene graphs), b30's Chief graph."""
    out = ["a10/" + n for n in ("models.pak", "bitmaps.pak", "tagindex.bin", "anims.json", "tags.pak")]
    out += ["b30/anims.json", "c40/tags.pak"]
    for m in MAPS:
        out += [f"{m}/anims.pak", f"{m}/shadow_proxy.pak"]
    return out


def file_hash(path: Path) -> str:
    """sha1 of a file ('missing' when absent); text sources with CRLF folded to LF."""
    if not path.is_file():
        return "missing"
    data = path.read_bytes()
    if path.suffix.lower() in TEXT_SUFFIXES:
        data = data.replace(b"\r\n", b"\n")
    return hashlib.sha1(data).hexdigest()


def vehcoll_parts(path: Path) -> int:
    """The hull part total of a vehcoll.pak (tools/assets/convert_vehicle_collision.py: 'DCVC', version, type_count, pad, then type_count x {first, count}); -1 unreadable."""
    try:
        b = Path(path).read_bytes()
        magic, _, n, _ = struct.unpack_from("<4s3I", b)
        return sum(struct.unpack_from("<II", b, 16 + 8 * i)[1] for i in range(n)) if magic == b"DCVC" else -1
    except (OSError, struct.error):
        return -1


def sources_digest(root: Path, rels) -> dict:
    return {rel: file_hash(Path(root) / rel) for rel in rels}


def read_record(map_dir: Path) -> dict:
    try:
        return json.loads((Path(map_dir) / RECORD).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}


def record_step(map_dir: Path, step: str, root: Path = ROOT, since: float = None) -> bool:
    """After a build step ran: keep the hashes of its generator files in <map>/bake_record.json (PC only, never staged). Steps without
    STEP_SOURCES are not recorded, and neither is a step whose output (STEP_OUTPUTS) was not written at or after `since` (the step's start:
    a step that wrote nothing, or a test that stubbed the command, must not claim a bake). True when recorded."""
    if step not in STEP_SOURCES:
        return False
    map_dir = Path(map_dir)
    outputs = [map_dir / rel for rel, s in STEP_OUTPUTS if s == step]
    if since is not None and not any(p.is_file() and p.stat().st_mtime >= since - 2 for p in outputs):
        return False
    rec = read_record(map_dir)
    rec.setdefault("version", 1)
    rec.setdefault("steps", {})[step] = {"files": sources_digest(root, step_sources(step, map_dir.name)),
                                         "utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())}
    tmp = map_dir / (RECORD + ".tmp")
    tmp.write_text(json.dumps(rec, indent=1, sort_keys=True) + "\n", encoding="utf-8")
    tmp.replace(map_dir / RECORD)
    return True


def find_h2_map(root: Path, name: str):
    """The first of DCE_H2_MAPS's folders, then export/h2/maps, holding `name` (tools/assets/h2map.find_map), or None."""
    dirs = [Path(p) for p in os.environ.get("DCE_H2_MAPS", "").split(os.pathsep) if p] + [Path(root) / "export" / "h2" / "maps"]
    return next((d / name for d in dirs if (d / name).is_file()), None)


def h2_guns_on(root: Path = ROOT) -> bool:
    """src/weapon.h WPN_H2_ON 1: the Halo 2 guns ship (mirror of mp_h2_weapons.enabled)."""
    text = (Path(root) / "src" / "weapon.h").read_text(encoding="utf-8")
    m = re.search(r"^#define\s+WPN_H2_ON\s+(\d+)", text, re.M)
    return bool(m and int(m.group(1)))


def gallery_input_hashes(root: Path, built: Path) -> dict:
    out = sources_digest(root, GALLERY_SOURCES)
    out.update({"assets_build/" + rel: file_hash(Path(built) / rel) for rel in gallery_assets()})
    for name in H2_SCENE_MAPS:   # her scene clips are left out when a map is missing: a map extracted later must rebuild the pak (its size, not a hash of 100s of MB)
        p = find_h2_map(root, name)
        out["h2/" + name] = f"size:{p.stat().st_size}" if p else "missing"
    return out


def write_gallery_record(out_dir: Path, hashes: dict) -> None:
    """build_gallery.py, after a full build: the input hashes it was made from (computed before it read them)."""
    path = Path(out_dir) / GALLERY_RECORD
    path.write_text(json.dumps({"version": 1, "inputs": hashes}, indent=1, sort_keys=True) + "\n", encoding="utf-8")


class SourceTimes:
    """When a source file's content last changed: its file time, or for a clean tracked file the earlier of that and its last commit time
    (a fresh clone stamps every file with the clone time, which would make every asset look older than its tools).
    A ZIP download (no .git) stamps every file with the archive time, so its file times say nothing: every source reads 0 (never newer
    than a bake). The hash records (bake_record.json, bake_reuse.json, gallery record) still judge those trees."""

    def __init__(self, root: Path, use_git: bool = True):
        self.root = Path(root)
        self.cache = {}
        self.dirty = None   # None: no git (file times only)
        self.zip_tree = use_git and not (self.root / ".git").exists()
        if not use_git or self.zip_tree:
            return
        try:
            r = subprocess.run(["git", "-C", str(self.root), "status", "--porcelain", "--untracked-files=no"], capture_output=True, text=True, timeout=60)
            if r.returncode == 0:
                self.dirty = {line[3:].strip().strip('"').split(" -> ")[-1] for line in r.stdout.splitlines() if len(line) > 3}
        except (OSError, subprocess.SubprocessError):
            self.dirty = None

    def __call__(self, rel: str) -> float:
        if self.zip_tree:
            return 0.0
        if rel in self.cache:
            return self.cache[rel]
        path = self.root / rel
        t = path.stat().st_mtime if path.is_file() else 0.0
        if self.dirty is not None and rel not in self.dirty and t:
            try:
                r = subprocess.run(["git", "-C", str(self.root), "log", "-1", "--format=%ct", "--", rel], capture_output=True, text=True, timeout=60)
                if r.returncode == 0 and r.stdout.strip():
                    t = min(t, float(r.stdout.strip()))
            except (OSError, subprocess.SubprocessError, ValueError):
                pass
        self.cache[rel] = t
        return t

    def newest(self, rels):
        """(time, rel) of the most recently changed of rels; (0, None) for none."""
        best = (0.0, None)
        for rel in rels:
            t = self(rel)
            if t > best[0]:
                best = (t, rel)
        return best


def stamp(t: float) -> str:
    return time.strftime("%Y-%m-%d %H:%M", time.localtime(t))


def is_release(cdi, flag=False) -> bool:
    return bool(flag or os.environ.get("DCE_RELEASE") == "1" or (cdi and RELEASE_NAME.match(Path(cdi).name)))


# ------------------------------------------------------------------------------------------------ formats (custom_models.py, stdlib copies)
def read_tagindex(data: bytes) -> list:
    if len(data) < 8 or data[:4] != b"DCTI":
        raise ValueError("not a DCTI file")
    count, = struct.unpack_from("<I", data, 4)
    out = []
    for i in range(count):
        cls, off, flags = struct.unpack_from("<4sII", data, 8 + 12 * i)
        out.append((cls, data[off:data.index(b"\0", off)].decode("latin-1"), flags))
    return out


def read_rows(data: bytes, magic: bytes, fmt: str) -> list:
    if len(data) < 8 or data[:4] != magic:
        raise ValueError(f"not a {magic.decode()} file")
    row = struct.Struct(fmt)
    count, = struct.unpack_from("<I", data, 4)
    if 8 + count * row.size > len(data):
        raise ValueError("truncated table")
    return [row.unpack_from(data, 8 + i * row.size) for i in range(count)]


def terminal_bitmap_refs(blob: bytes) -> list:
    """Tag ids the terminal's DCMD blob names (ff_terminal_model.tag_refs: each shader's tag and base bitmap, each detail map)."""
    h = struct.unpack_from("<8H", blob, 4)
    off = struct.unpack_from("<9I", blob, 36)
    detail_off, detail_count = struct.unpack_from("<II", blob, 72)
    refs = [struct.unpack_from("<I", blob, off[4] + i * 16 + rel)[0] for i in range(h[4]) for rel in (0, 8)]
    refs += [struct.unpack_from("<I", blob, detail_off + i * 20)[0] for i in range(detail_count)]
    return [t for t in refs if t not in (0, 0xFFFFFFFF)]


def terminal_problem(folder: Path):
    """None when the folder's tagindex.bin, models.pak and bitmaps.pak hold the buy terminal whole, else why not."""
    try:
        tags = read_tagindex((folder / "tagindex.bin").read_bytes())
        models = {t: (o, s) for t, o, s in read_rows((folder / "models.pak").read_bytes(), b"DCMP", "<III")}
        bitmaps = {r[0] for r in read_rows((folder / "bitmaps.pak").read_bytes(), b"DCBM", "<IIIHHHBBBBH8x")}
    except (OSError, ValueError, struct.error) as error:
        return f"cannot read its tag files ({error})"
    mtag = next((i for i, (cls, name, _f) in enumerate(tags) if cls == b"edom" and name == FF_TERMINAL_MODEL), None)
    if mtag is None:
        return "no tagindex row"
    if mtag not in models:
        return f"tagindex row {mtag} but no models.pak row"
    o, s = models[mtag]
    with (folder / "models.pak").open("rb") as f:
        f.seek(o)
        blob = f.read(s)
    try:
        missing = [t for t in terminal_bitmap_refs(blob) if t < len(tags) and tags[t][0] == b"mtib" and t not in bitmaps]
    except struct.error:
        return "its models.pak row is truncated"
    return f"bitmaps.pak lacks its bitmap(s) {', '.join(tags[t][1] for t in missing)}" if missing else None


# ------------------------------------------------------------------------------------------------ the Cortana package signature
def is_cortana_package(value):
    """The same exact relative package, as recorded by Windows or POSIX builders."""
    return isinstance(value, str) and value.replace("\\", "/") == PACKAGE_REL


def he_green_rule(root: Path, model: str):
    """#106: apply_preferred_models.texture_signature adds the HE_GREEN colour rule of a b40 / c40 halo_enhanced target; read as literals
    (HE_GREEN, HE_GREEN_VERSION, HE_AMBER) from that file, standard library only. None: no rule for this model."""
    try:
        tree = ast.parse((Path(root) / "tools" / "assets" / "apply_preferred_models.py").read_text(encoding="utf-8"))
    except (OSError, SyntaxError):
        return None
    found = {}
    for node in tree.body:
        if isinstance(node, ast.Assign) and len(node.targets) == 1 and isinstance(node.targets[0], ast.Name) and node.targets[0].id in ("HE_GREEN", "HE_GREEN_VERSION", "HE_AMBER"):
            try:
                found[node.targets[0].id] = ast.literal_eval(node.value)
            except ValueError:
                return None
    if len(found) != 3 or model not in found["HE_GREEN"]:
        return None
    return [found["HE_GREEN_VERSION"], found["HE_GREEN"][model], found["HE_AMBER"]]


def package_signatures(root: Path, model: str = ""):
    """(preferred_skin, preferred_tex) apply_preferred_models.py writes for a jiggle target (model) from the tracked package, or None when the
    package cannot be read. Mirrors apply_preferred_models.signature (rule + sha1[:12] + jiggle / body versions) and texture_signature (+ HE_GREEN, #106)."""
    package = Path(root) / PACKAGE_REL
    try:
        raw = package.read_bytes()
        with zipfile.ZipFile(package) as z:
            files = {n: z.read(n) for n in z.namelist() if not n.endswith("/")}
        meta = json.loads(files["actor.json"].decode("utf-8"))
    except (OSError, KeyError, ValueError, zipfile.BadZipFile):
        return None
    versions = []
    for name in ("jiggle_weights.py", "body_weights.py"):
        m = re.search(r"(?m)^VERSION\s*=\s*(\d+)", (Path(root) / "tools" / "assets" / name).read_text(encoding="utf-8", errors="replace"))
        versions.append(m.group(1) if m else "?")
    rule = "explicit:" if "skin.json" in files else ("nearest:" if meta.get("skin") == "nearest" else None)
    skin = (rule, hashlib.sha1(raw).hexdigest()[:12] + f"+jig{versions[0]}+body{versions[1]}")
    h = hashlib.sha1()
    for name in sorted(files):
        if name.endswith((".obj", ".json")) and name != "actor.json":
            continue
        h.update(name.encode())
        h.update(files[name])
    h.update(json.dumps(meta.get("materials") or {}, sort_keys=True).encode())
    green = he_green_rule(root, model)
    if green is not None:
        h.update(json.dumps(green, sort_keys=True).encode())
    return skin, h.hexdigest()[:12]


# ------------------------------------------------------------------------------------------------ commands
def stage_cmd():
    return "python tools/assets/build_map.py --map a10 --stage-only"


IMPOSTOR_STEPS = ()   # was ("impostors", "scripted-impostors"): DEPRECATED 2026-10-29; 2026-10-30 brings the cutscene card rows back (build_map.py
                      # IMPOSTORS_DEPRECATED, cutscene_cards.py), so a models / bitmaps change rebakes the atlases the scenes keep again

def has_cutscene_cards(map_name: str) -> bool:
    """A map whose baked scenes keep card atlases (cutscene_cards.py wrote cutscene_cards.pak): its models / bitmaps change rebakes them."""
    return (ROOT / "assets_build" / map_name / "cutscene_cards.pak").is_file()


def audio_chain(map_name: str) -> list:
    """["audio", then every step of AUDIO_REBAKE the map has, in the map's own order]: convert_audio.py rewrites the whole audio folder (music, dialogue, vocals), so
    the stitch / dialogue / vocal / ambient / sfx steps must run after it. Falls back to audio + sfx when build_map.py cannot be imported."""
    try:
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import build_map
        table = build_map.A10_STEPS if map_name == "a10" else build_map.steps(map_name)
        later = AUDIO_REBAKE.split(",")
        chain = ["audio"] + [step for step in table if step in later and step != "sfx"]
        return chain + (["sfx"] if "sfx" in table else [])   # the sound plan reads every block the steps before it wrote: sfx last
    except ImportError:   # a bare checkout without the build tools' imports; any other error is a real bug and surfaces
        return ["audio", "sfx"]


SKULL_ARM_SET = ROOT / "tools" / "assets" / "skull_arm_set.json"   # tools/assets/skull_model.py ARM_SET: the arm set clips her RAM pick drops
SKULL_CLIPS_ALWAYS_DROPPED = ("first-person posing",)   # skull_model.py BALL_CLIPS_DROPPED
SKULL_MODEL_MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")   # tools/assets/export_skulls.py CAMPAIGN (tests/test_skull_model.py pins the two together)


def skull_model_problem_map(map_name: str, root: Path = ROOT) -> bool:
    """True when the map carries the skull model: every campaign map (#474, HEAD START holds the skull on a map with no place too) and any map named in tools/assets/skull_places.json.
    A tree without that file (a test fixture, a bare checkout) has no skull step at all."""
    try:
        places = json.loads((root / "tools" / "assets" / "skull_places.json").read_text(encoding="utf-8")).get("places", [])
    except (OSError, ValueError):
        return False
    return map_name in SKULL_MODEL_MAPS or any(p.get("map") == map_name for p in places)


PLACEMENT_CHAIN = ("placements", "dynamic-lights", "attachments", "object-collision", "map-info", "campaign-runtime", "cinematics", "scripted-impostors", "cutscene-cards")   # everything that reads placements.json / the profile


def placement_chain(map_name: str) -> list:
    """The steps a changed placements / campaign-runtime generator or profile reruns, in the map's own order (a10: its profile-bake group; the step stamps skip any that would write the same bytes).
    Falls back to the two steps themselves when build_map.py cannot be imported."""
    try:
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import build_map
        if map_name == "a10":
            return [s for s in build_map.A10_GROUPS["profile-bake"] if s in build_map.A10_PROFILE_STEPS]
        return [s for s in build_map.steps(map_name) if s in PLACEMENT_CHAIN]
    except ImportError:
        return ["placements", "campaign-runtime"]


def rebake_steps(map_name: str, steps) -> list:
    """The steps that rebuild `steps` of a map and what must follow them (preferred models, impostor cards, the terminal copy), in run order.
    The order is load bearing: bitmaps -> (a10) custom-models -> preferred-models -> (FF maps) ff-terminal. The later steps APPEND to bitmaps.pak / models.pak, so a bare
    `--only bitmaps` drops the Cortana textures (about 125 KB on a10, b40, c40, d40), a10's imported actor and the FIREFIGHT terminal copy (2026-11-02 dither rebake)."""
    steps = list(steps)
    # The fanfare (fanfare_audio.py) is a tagindex row past the retail count: custom_models.apply slices the tagindex back to it, so a rebake of tags / custom-models / models / bitmaps
    # drops the row and the next imported actor takes its tag. Those rebakes run audio + sfx after them (bake order tags -> custom-models -> audio -> sfx); audio alone runs sfx after it.
    fanfare = "audio" in steps or any(x in steps for x in ("tags", "custom-models")) or (map_name == "a10" and any(x in steps for x in ("models", "bitmaps", "anims")))   # only a10 runs custom_models.apply (the slice) after models / bitmaps
    # convert_audio rewrites every pak of the audio dir: the steps that read it follow, sfx last. A vehicle-audio rebake alone: vehicle-audio, then sfx (the sfx planner reads the new play blocks).
    chain = audio_chain(map_name) if fanfare else ["vehicle-audio", "sfx"] if "vehicle-audio" in steps else []
    if fanfare and "vehicle-audio" in steps and "vehicle-audio" not in chain:
        chain.insert(-1, "vehicle-audio")   # the fallback chain (no build_map import)
    if map_name == "a10":
        want = []
        if "bitmaps" in steps:
            want += ["bitmaps", "hud-sprites"]
        if "models" in steps or "bitmaps" in steps:
            want += ["models", "impostors", "custom-models", "preferred-models", "skull-model", "campaign-runtime", "placements", "cinematics", "scripted-impostors", "cutscene-cards"]
        if "anims" in steps:   # #334: custom_models.apply rewrites anims.pak after the step (rig records), preferred-models and skull-model follow it as after models; the audio chain below restores the fanfare row
            if "custom-models" in want:
                want.insert(want.index("custom-models"), "anims")   # models and anims both stale: anims still runs before custom-models appends to it
            else:
                want += ["anims", "custom-models", "preferred-models", "skull-model"]
        want += [s for s in ("matfx", "skull-model") if s in steps]   # a stale skull-model alone is the step itself (it returned [] and build_a10_map([]) then built EVERY step, 2026-11-07 F-BUILD-SFX-PASSES)
        want += chain
        want += placement_chain(map_name) if any(x in steps for x in PROFILE_STEPS) else []
        return [x for x in dict.fromkeys(want) if x not in IMPOSTOR_STEPS]
    want = []
    if "bitmaps" in steps:
        want += ["bitmaps", "hud-sprites"]
    if "models" in steps or "bitmaps" in steps:
        want += ["models"] + (["preferred-models"] if map_name in CORTANA_MODELS else []) + (["impostors", "cutscene-cards"] if has_cutscene_cards(map_name) else [])
    if "anims" in steps:
        want += ["anims"] + (["preferred-models"] if map_name in CORTANA_MODELS else [])   # #334: the Cortana preferred models append to anims.pak
    want += [s for s in ("vehicle-collision", "matfx") if s in steps]
    want += placement_chain(map_name) if any(x in steps for x in PROFILE_STEPS) else []
    want += chain
    if map_name in FF_TERMINAL_COPIED and ("models" in steps or "bitmaps" in steps):
        want.append("ff-terminal")
    if skull_model_problem_map(map_name) and any(x in steps for x in ("tags", "models", "bitmaps", "custom-models", "skull-model", "anims")):
        want.append("skull-model")   # after the steps that append to / slice models.pak, bitmaps.pak and the tagindex
    return [x for x in dict.fromkeys(want) if x not in IMPOSTOR_STEPS]


def rebake_cmd(map_name: str, steps) -> str:
    """The command that rebuilds `steps` of a map and what must follow them (rebake_steps)."""
    want = ",".join(rebake_steps(map_name, steps))
    if map_name == "a10":
        return "python tools/assets/build_map.py --map a10 --only " + want + ("  --force-audio" if "audio" in want.split(",") else "") + "   (it restages)"
    return f"python tools/assets/build_map.py --map {map_name} --only {want}, then {stage_cmd()}"


SKULL_MODEL_NAME = "weapons\\ball\\ball"   # tools/assets/skull_model.py MODEL_NAME


SKULL_BALL_KEYS = (0xB0000000, 0xD0000000, 0x8F000001)   # tools/assets/skull_model.py BALL_GUN_KEY | tag, BALL_ARMS_KEY | tag, GRAPH_KEY | BALL_FP_ANTR_KEY


def ball_fp_present(anims: Path, tag: int) -> bool:
    """True when anims.pak (DCAP: count, rows of key / offset / size) holds the held skull's three rows (#331); only the index is read."""
    try:
        with anims.open("rb") as f:
            head = f.read(8)
            count = struct.unpack_from("<I", head, 4)[0] if head[:4] == b"DCAP" and len(head) == 8 else 0
            table = f.read(12 * count) if count <= 65536 else b""
    except (OSError, struct.error):
        return False
    keys = {struct.unpack_from("<I", table, 12 * i)[0] for i in range(len(table) // 12)}
    return all(k in keys for k in (SKULL_BALL_KEYS[0] | tag, SKULL_BALL_KEYS[1] | tag, SKULL_BALL_KEYS[2]))


def skull_model_problem(built: Path, map_name: str, root: Path = ROOT) -> str:
    """'' when the map needs no skull model or holds it; else why skull_model.py must run (GitHub #33: a map with a skull place carries the ball model in its tagindex,
    models.pak and a report; custom_models.apply slices the tagindex back, so a rebake of tags / models / bitmaps / custom-models drops it)."""
    if not skull_model_problem_map(map_name, root):
        return ""
    report = built / map_name / "skull_model.json"
    tagindex = built / map_name / "tagindex.bin"
    if not report.is_file() or not tagindex.is_file():
        return "no skull_model.json / tagindex.bin"
    try:
        rep = json.loads(report.read_text(encoding="utf-8"))
        tag = rep["model_tag"]
        if "own_bitmap" not in rep:
            return "skull_model.json is from before #214 (the skull wears the floor texture, not its own map)"
        if rep["own_bitmap"] and rep.get("bitmap_format") != "pal8":
            return "skull_model.json baked the skull map as RGB565 + mips (before #474's PAL8, 32 x 32, no mips); rerun skull-model"
        if "ball_fp" not in rep:
            return "skull_model.json has no ball_fp (#331: the held skull's oddball arm set in anims.pak)"
        if "dropped" in rep["ball_fp"]:   # #474: the arm set clips of the report are the clips the switch names now
            try:
                want = sorted(SKULL_CLIPS_ALWAYS_DROPPED + tuple(json.loads(SKULL_ARM_SET.read_text(encoding="utf-8")).get("drop_clips", [])))
            except (OSError, ValueError):
                want = sorted(SKULL_CLIPS_ALWAYS_DROPPED)
            if sorted(rep["ball_fp"]["dropped"]) != want:
                return "skull_model.json baked another arm set than tools/assets/skull_arm_set.json names (#474: the clips cut; rerun skull-model)"
        if not ball_fp_present(built / map_name / "anims.pak", tag):
            return "anims.pak lacks the ball first person rows (#331: an anims rebake or custom-models rewrote it; skull_model.py puts them back)"
        raw = tagindex.read_bytes()
        count = struct.unpack_from("<I", raw, 4)[0]
        if tag >= count:
            return f"tagindex.bin has {count} tags, the skull model is {tag}"
        cls, off, _flags = struct.unpack_from("<4sII", raw, 8 + 12 * tag)
        name = raw[off:raw.index(b"\0", off)].decode("latin-1")
    except (OSError, ValueError, KeyError, struct.error):
        return "skull_model.json or tagindex.bin unreadable"
    return "" if (cls, name) == (b"edom", SKULL_MODEL_NAME) else f"tagindex.bin row {tag} is {name!r}, not the skull model"


FANFARE_NAME = "sound\\sfx\\ui\\grunt_birthday_party"   # tools/assets/fanfare_audio.py NAME


def fanfare_problem(built: Path, map_name: str) -> str:
    """Why the map's built audio lacks a working skull fanfare ('' when it has one or has no built audio): the manifest has no entry, the tagindex.bin has no row of that name, or the
    row's number is not the manifest entry's tag (a models / custom-models rebake sliced the row off and an imported actor took the number)."""
    built = Path(built)
    audio = built / "audio" if map_name == "a10" else built / map_name / "audio"
    manifest, index = audio / "audio_manifest.json", built / map_name / "tagindex.bin"
    if not manifest.is_file() or not index.is_file():
        return ""
    try:
        entries = [e for e in json.loads(manifest.read_text(encoding="utf-8")).get("entries", []) if e.get("sound") == FANFARE_NAME]
        data = index.read_bytes()
        count, = struct.unpack_from("<I", data, 4)
        names = {}
        for i in range(count):
            off, = struct.unpack_from("<I", data, 8 + 12 * i + 4)
            names[data[off:data.index(b"\0", off)].decode("latin-1")] = i
    except (OSError, ValueError, struct.error):
        return "unreadable manifest or tagindex.bin"
    if not entries:
        return "the audio manifest has no fanfare entry"
    if FANFARE_NAME not in names:
        return "tagindex.bin has no fanfare row"
    if names[FANFARE_NAME] != entries[0].get("tag"):
        return f"tagindex.bin gives the fanfare tag {names[FANFARE_NAME]}, the manifest {entries[0].get('tag')}"
    return ""


def stale_bake_steps(built: Path, map_name: str, root: Path = ROOT) -> list:
    """The recorded steps (STEP_SOURCES) of a map whose output in `built` was made by other generator files than the tree's, or has no bake record at
    all (made before records existed: rebaking records it). build_map.py --refresh-stale rebakes them, so `make disc` never refuses a stale bake."""
    rec = read_record(built / map_name).get("steps", {})
    stale = []
    if fanfare_problem(built, map_name):
        stale.append("audio")
    if skull_model_problem(built, map_name, root):
        stale.append("skull-model")
    for rel, step in STEP_OUTPUTS:
        if step in stale or not (built / map_name / rel).is_file():
            continue
        if step == "anims" and map_name != "a10":
            continue   # #334: --all rebakes every Alpha map's anims in each build; a10 never is part of it (b6: a10 ffbody.bin of 2026-11-06 stayed, the OUTPOST bodies played idle only)
        if step not in rec:
            if step not in PROFILE_STEPS:   # placements / campaign-runtime: a bake made before they were recorded is not rebaked blind (a10's cinematics follow it, hours); the next build_map run of the step records it
                stale.append(step)
            continue
        now = sources_digest(root, step_sources(step, map_name))
        if any(rec[step].get("files", {}).get(k) != now[k] for k in now):
            stale.append(step)
    return stale


def missing_h2_scene_maps(root: Path):
    return [n for n in H2_SCENE_MAPS if find_h2_map(root, n) is None]


def h2_extract_cmd(name: str) -> str:
    disc = os.environ.get("HALO2_XISO") or "<your Halo 2 disc image>"
    return f'python tools/audio/xiso.py extract "{disc}" maps/{name} export/h2/maps/{name}'


def same_bytes(a: Path, b: Path) -> bool:
    if a.stat().st_size != b.stat().st_size:
        return False
    with a.open("rb") as fa, b.open("rb") as fb:
        while True:
            x, y = fa.read(1 << 20), fb.read(1 << 20)
            if x != y:
                return False
            if not x:
                return True


# ------------------------------------------------------------------------------------------------ the gallery
def gallery_status(root: Path, built: Path, times: SourceTimes):
    """[reasons gallery.pak must be built again]; [] when assets_build/gallery/disc1/gallery.pak is current."""
    pak = Path(built) / "gallery" / "disc1" / "gallery.pak"
    if not pak.is_file() or not (pak.parent / "gallery_shadow_proxy.pak").is_file():
        return ["assets_build/gallery/disc1/gallery.pak (or its gallery_shadow_proxy.pak) is not built"]
    rec_path = Path(built) / "gallery" / GALLERY_RECORD
    if rec_path.is_file():
        try:
            old = json.loads(rec_path.read_text(encoding="utf-8")).get("inputs", {})
        except ValueError:
            old = {}
        now = gallery_input_hashes(root, built)
        # a Halo 2 scene map counts only when it ARRIVED (the pak lacks its clips); one gone since the build leaves the pak as good as it was
        changed = sorted(k for k in now if old.get(k) != now[k] and not (k.startswith("h2/") and now[k] == "missing"))
        return [f"{k} changed since gallery.pak was built (bake record)" for k in changed]
    made = pak.stat().st_mtime
    reasons = []
    t, rel = times.newest(GALLERY_SOURCES)
    if t > made:
        reasons.append(f"{rel} ({stamp(t)}) is newer than gallery.pak ({stamp(made)})")
    for rel in gallery_assets():
        p = Path(built) / rel
        if p.is_file() and p.stat().st_mtime > made:
            reasons.append(f"assets_build/{rel} ({stamp(p.stat().st_mtime)}) is newer than gallery.pak ({stamp(made)})")
    for name in H2_SCENE_MAPS:
        p = find_h2_map(root, name)
        if p and p.stat().st_mtime > made:
            reasons.append(f"Halo 2 map {name} ({stamp(p.stat().st_mtime)}) arrived after gallery.pak ({stamp(made)}): her scene clips are not in it")
    return reasons


GALLERY_BUILD = "python tools/assets/build_gallery.py --all"


# ------------------------------------------------------------------------------------------------ the checks
def check(disc: Path, built: Path, root: Path = ROOT, release: bool = False, gallery_only: bool = False, times: SourceTimes = None):
    """-> (failures, warnings): lines naming map, file, why and the fix."""
    disc, built, root = Path(disc), Path(built), Path(root)
    bad, warn = [], []
    times = times or SourceTimes(root)

    # F-DOSSIER-SAIRA-DISC: the disc carries dossier_fonts.pak (23,422 B) exactly when src/menu_widgets.h MW_DOSSIER_SAIRA is 1. At 0 Makefile DISC_ASSETS can
    # fall back to assets_build/menu, where an old pak stays (nothing is deleted); at 1 a missing pak would leave DOSSIER in the Halo fonts with the Saira credit rolling
    import convert_fonts
    header = root / "src" / "menu_widgets.h"   # absent only in a fixture tree without sources: no check
    known = header.is_file()
    ships, staged = known and convert_fonts.dossier_ships(header), (disc / "dossier_fonts.pak").is_file()
    if known and staged and not ships:
        bad.append(f"menu: dossier_fonts.pak is in {disc} but src/menu_widgets.h MW_DOSSIER_SAIRA is 0 (the Halo fonts; the pak and its credit do not ship). "
                   f"Fix: {stage_cmd()} (the stage skips it), or move the file out of {disc}")
    elif known and ships and not staged:
        bad.append(f"menu: src/menu_widgets.h MW_DOSSIER_SAIRA is 1 but dossier_fonts.pak is not in {disc} (DOSSIER would fall back to the Halo fonts). "
                   f"Fix: python tools/assets/convert_fonts.py, then {stage_cmd()}")
    # H3 (F-LANG-TABLE): Russian ships as a pair: /cd/lang_ru.bin (the stage bakes src/lang_ru.json) and dossier_fonts_ru.pak (its letters); one alone is not offered
    # F-LANG-EL (#420): Greek ships as a pair too: lang_el.bin and dossier_fonts_el.pak (menu) and hud_fonts_el.pak (HUD atlas)
    import lang_strings
    # LANG_DISABLED_MASK: a language left out is not demanded
    el_json = (root / "src" / "lang_el.json").is_file()
    if known and ships and el_json and "el" not in lang_strings.disabled_codes():
        for name, fix in (("lang_el.bin", stage_cmd()), ("dossier_fonts_el.pak", f"python tools/assets/convert_fonts.py, then {stage_cmd()}"), ("subtitle_font_el.pak", f"python tools/assets/convert_fonts.py, then {stage_cmd()}"), ("hud_fonts_el.pak", f"python tools/assets/convert_fonts.py, then {stage_cmd()}")):
            if not (disc / name).is_file():
                bad.append(f"menu: src/lang_el.json is committed but {name} is not in {disc} (LANGUAGE would not offer Greek). Fix: {fix}")

    if known and ships and (root / "src" / "lang_ru.json").is_file():
        for name, fix in (("lang_ru.bin", stage_cmd()), ("dossier_fonts_ru.pak", f"python tools/assets/convert_fonts.py, then {stage_cmd()}")):
            if not (disc / name).is_file():
                bad.append(f"menu: src/lang_ru.json is committed but {name} is not in {disc} (LANGUAGE would not offer Russian). Fix: {fix}")

    # the disc root: the gallery (her viewer, the H2 Chief and OUTPOST's bodies read it outside the viewer too)
    gpak = built / "gallery" / "disc1"
    stale = gallery_status(root, built, times)
    for reason in stale:
        bad.append(f"gallery: gallery.pak: {reason}. Fix: {GALLERY_BUILD}, then copy assets_build/gallery/disc1/gallery*.pak to the disc root "
                   f"({stage_cmd()} does it; tools/build-game.ps1 does both)")
    if not stale:
        for name in ("gallery.pak", "gallery_shadow_proxy.pak"):
            staged = disc / name
            if not staged.is_file():
                bad.append(f"gallery: {name} is not staged in {disc}. Fix: {stage_cmd()}")
            elif not same_bytes(staged, gpak / name):
                bad.append(f"gallery: staged {name} differs from assets_build/gallery/disc1/{name} (stale stage or a hand copy). Fix: {stage_cmd()}")
    missing = missing_h2_scene_maps(root)
    if missing:
        lines = [f"Halo 2 map {n} (her DREAMCAST MAGIC scene clips) is missing from export/h2/maps and DCE_H2_MAPS. Fix: {h2_extract_cmd(n)}"
                 + ", then " + GALLERY_BUILD for n in missing]
        (bad if release else warn).extend(lines)
    if gallery_only:
        return bad, warn

    # 0. the flag file: every build carries /devmode.bin = 'RELS' (tools/devmode.py, the Makefile disc target writes it). There are no dev builds.
    if devmode.read_magic(disc / devmode.NAME) != devmode.RELEASE:
        bad.append(f"devmode: {disc / devmode.NAME} is missing, not {devmode.SIZE} bytes or not '{devmode.RELEASE.decode()}'. Fix: python tools/devmode.py {disc} (make disc does it)")

    # 0b. MULTIPLAYER disc 3: a hosted Halo 2 match map staged whole (b3 boot 2026-11-03: MIDSHIP failed on a missing bsp/midship.pl)
    for h2, host in MP_H2_HOSTED.items():
        if (disc / host / "mpgame.bin").is_file():
            gone = [h2 + s for s in MP_HOSTED_BSP_FILES if not (disc / host / "bsp" / (h2 + s)).is_file()]
            gone += [f for f in (f"mpgame_{h2}.bin", f"mpnav_{h2}.bin", *((f"vehicles_{h2}.bin",) if h2 in MP_H2_VEHICLES else ())) if not (disc / host / f).is_file()]   # the match files: no nav = bots stand still (Parity 2026-11-07, #52: Zanzibar does not ship without mpnav_zanzibar.bin)
            pl = disc / host / "bsp" / (h2 + ".pl")
            if not gone and (pl.read_bytes()[:4] != b"DCPL" or (pl.stat().st_size - 8) % 48):
                gone.append(h2 + ".pl (not a DCPL file of 48-byte rows)")
            if gone:
                bad.append(f"multiplayer: {host} hosts {h2}, but {disc / host / 'bsp'} lacks {', '.join(gone)} (the match would not load). "
                           f"Fix: python tools/assets/build_map.py --map {host} --stage-only, then python tools/stage_discs.py")
            pak = f"h2guns_{h2}.pak"   # the arena's gun HUDs (hud_game.c h2guns_*)
            if h2_guns_on(root) and not (disc / host / pak).is_file():
                bake = f"python tools/assets/h2_hud_guns.py --map {host}, then "
                bake = "" if (built / host / pak).is_file() else bake
                bad.append(f"multiplayer: {host} hosts {h2}, but {disc / host} lacks {pak} "
                           f"(the Halo 2 guns are on: no gun HUD). Fix: {bake}"
                           f"python tools/assets/build_map.py --map {host} --stage-only, "
                           "then python tools/stage_discs.py")

    # 0b2. the converted Halo 2 arena a hosted match (and FIREFIGHT) stages is older than the converter that makes it: nothing else notices (assets_build/h2 has no bake record), and the
    # stage copies the old bytes (#163, 2026-11-14: zanzibar and cyclotron were still the 2026-10-27 conversion, before the palm cut-out of 2026-11-08, so the palms kept their dark squares)
    for h2, host in MP_H2_HOSTED.items():
        outputs = [built / "h2" / h2 / (h2 + s) for s in (".dcb", ".h2bm")]
        if not all(p.is_file() for p in outputs):
            continue
        if h2 in MP_H2_OBJECTS:   # #499: the staged variant is the objects one; a conversion made before it (or without it) would stage the level without its crate and pillars
            objects = [built / "h2" / h2 / (h2 + ".objects" + s) for s in (".dcb", ".h2bm", ".dcc", ".dcm")]
            lacking = [p.name for p in objects if not p.is_file()]
            if lacking:
                (bad if release else warn).append(f"multiplayer: assets_build/h2/{h2} lacks {', '.join(lacking)} (the objects variant {host} stages). "
                                                  f"Fix: python tools/assets/convert_h2bsp.py {h2}.map --out assets_build/h2/{h2} --objects")
                continue
            outputs += objects
        made = min(p.stat().st_mtime for p in outputs)
        newer = [g for g in H2_ARENA_GENERATORS if times(g) > made + 2]
        if newer:
            (bad if release else warn).append(
                f"multiplayer: assets_build/h2/{h2} was converted before {', '.join(newer)} changed (the staged {host} arena is that old copy). "
                f"Fix: python tools/assets/convert_h2bsp.py {h2}.map --out assets_build/h2/{h2} (the Halo 2 map from export/h2/maps), then python tools/assets/build_map.py --map {host} --stage-only")

    # 0c. MULTIPLAYER chunk owners (F-MP-DCO-TOUCH, tools/assets/dco_touch.py): a staged match map's .dco names every cluster its chunks touch (a wall within 0.2 wu of
    # a cluster border is drawn from both sides), and the staged copy is the built one
    for map_name in MP_CE_MAPS:
        bsp = built / map_name / "bsp"
        if not (disc / map_name / "mpgame.bin").is_file() or not bsp.is_dir():
            continue
        fix = f"python tools/assets/build_map.py --map {map_name} --only dco-touch, then {stage_cmd()}"
        try:
            import dco_touch
            left = [(s, g) for s in dco_touch.bsps_of(bsp) for g in dco_touch.gaps(bsp, s)]
        except ImportError:   # no numpy on this machine: the bake machine checks it
            warn.append(f"{map_name}: .dco owners not checked (numpy missing). Check: python tools/assets/dco_touch.py --map {map_name} --check")
            continue
        if left:
            bad.append(f"{map_name}: bsp/{left[0][0]}.dco: {len(left)} chunk-cluster pairs touch a cluster the owner mask lacks (a wall seen from the next cluster would be missing). Fix: {fix}")
        for dco in sorted(bsp.glob("*.dco")):
            staged = disc / map_name / "bsp" / dco.name
            if staged.is_file() and not same_bytes(dco, staged):
                bad.append(f"{map_name}: staged bsp/{dco.name} differs from assets_build/{map_name}/bsp/{dco.name} (stale stage). Fix: {stage_cmd()}")

    staged_maps = [m for m in MAPS if (disc / m / "map.bin").is_file()]
    discs = {DISC_OF[m] for m in staged_maps}

    # 1. Cortana: the H2 package with its current signature
    sigs = package_signatures(root)
    if sigs is None:
        bad.append(f"cortana: {PACKAGE_REL} is missing or unreadable. Fix: python tools/assets/h2_cortana.py --no-preview, and commit the package")
    for map_name, model in CORTANA_MODELS.items():
        models_json = built / map_name / "models.json"
        if not models_json.is_file():
            continue   # a map that is not built is not on the image either; the stage check catches a staged one
        rows = [r for r in json.loads(models_json.read_text(encoding="utf-8")) if r.get("name") == model]
        fix = f"python tools/assets/apply_preferred_models.py --map {map_name}, then {stage_cmd()}"
        if not rows:
            bad.append(f"{map_name}: models.json: no {model} row. Fix: rebuild the map's models ({rebake_cmd(map_name, ['models'])})")
            continue
        if any(not is_cortana_package(r.get("preferred")) for r in rows):
            bad.append(f"{map_name}: models.pak: {model} is the HALO CE Cortana (no H2 package applied). Fix: {fix}")
            continue
        if sigs is None:
            continue
        (rule, body), tex = package_signatures(root, model)   # #106: b40 / c40 add their green rule
        for r in rows:
            skin = r.get("preferred_skin") or ""
            if (skin != rule + body) if rule else not skin.endswith(body):
                bad.append(f"{map_name}: models.pak: her model was built from another Cortana package or rig rule (preferred_skin {skin or 'none'}, "
                           f"package {(rule or '') + body}). Fix: {fix}")
            elif r.get("preferred_tex") != tex:
                bad.append(f"{map_name}: bitmaps.pak: her textures were built from another package (preferred_tex {r.get('preferred_tex') or 'none'}, "
                           f"package {tex}). Fix: {fix}")

    # 2. the stage: every built map of the staged disc(s), byte for byte
    for map_name in MAPS:
        if (built / map_name / "models.pak").is_file() and DISC_OF[map_name] in discs and map_name not in staged_maps:
            # a test image (not numbered) may carry fewer maps: the menu asks for the missing disc
            (bad if release else warn).append(f"{map_name}: the map is built but not staged in {disc}. Fix: {stage_cmd()}")
    for map_name in staged_maps:
        for rel in staged_same():
            src, dst = built / map_name / rel, disc / map_name / rel
            if src.is_file() and not dst.is_file():
                bad.append(f"{map_name}: {rel} is built but not staged. Fix: {stage_cmd()}")
            elif src.is_file() and not same_bytes(src, dst):
                bad.append(f"{map_name}: staged {rel} differs from assets_build/{map_name}/{rel} (stale stage). Fix: {stage_cmd()}")
    for folder in staged_maps + [f for f in FF_FOLDERS if (disc / f).is_dir()]:
        host = FF_FOLDERS.get(folder, folder)
        src = root / "tools" / "assets" / "outpost_arenas" / f"{host}.bin"
        dst = disc / folder / "arenas.bin"
        if not src.is_file():
            continue
        if not dst.is_file():
            bad.append(f"{folder}: arenas.bin is not staged (OUTPOST contracts need tools/assets/outpost_arenas/{host}.bin). Fix: {stage_cmd()}")
        elif not same_bytes(src, dst):
            why = "older than" if dst.stat().st_mtime < src.stat().st_mtime else "different from"
            bad.append(f"{folder}: staged arenas.bin is {why} tools/assets/outpost_arenas/{host}.bin. Fix: {stage_cmd()}")

    # MULTIPLAYER vehicle hulls present (#100): a staged match map with vehicles.bin carries vehcoll.pak and vehfeat.pak, and vehcoll.pak holds hull parts
    # (a bake from before MP_VEHICLE_HULLS is 48 B with none). Staleness is gated in step 3.
    for map_name in MP_CE_MAPS:
        if not (disc / map_name / "vehicles.bin").is_file():
            continue
        fix = rebake_cmd(map_name, ["vehicle-collision"])
        for rel in ("vehcoll.pak", "vehfeat.pak"):
            staged = disc / map_name / rel
            if not staged.is_file():
                bad.append(f"{map_name}: vehicles.bin is staged but {rel} is not (every vehicle would be walk-through). Fix: {fix}")
            elif rel == "vehcoll.pak" and vehcoll_parts(staged) <= 0:
                bad.append(f"{map_name}: vehcoll.pak ({staged.stat().st_size} B) has no hull parts (a bake from before the match-map hulls): players would walk through "
                           f"every vehicle and no vehicle could splat. Fix: {fix}")

    # 3. stale bakes: the generator files changed after the file was made. A staged match map: its vehicle hulls only (#100: Blood Gulch shipped a vehcoll.pak
    # baked before MP_VEHICLE_HULLS, no hull parts, every vehicle walk-through); its other bakes are not gated here
    mp_staged = [m for m in MP_CE_MAPS if (disc / m / "mpgame.bin").is_file()]
    for map_name in staged_maps + mp_staged:
        rec = read_record(built / map_name).get("steps", {})
        stale_steps, unrecorded = {}, False
        for rel, step in STEP_OUTPUTS:
            if map_name in mp_staged and step != "vehicle-collision":
                continue
            staged = disc / map_name / rel
            if not staged.is_file():
                continue
            if step in rec:
                now = sources_digest(root, step_sources(step, map_name))
                changed = [k for k in now if rec[step].get("files", {}).get(k) != now[k]]
                if changed:
                    stale_steps.setdefault(step, []).append(f"{rel} was baked with another {', '.join(changed)} (bake record {rec[step].get('utc', '?')})")
                continue
            if step in PROFILE_STEPS:   # unrecorded: not judged by file times (a fresh clone's sources look newer than its bake); stale_bake_steps says the same
                continue
            t, src = times.newest(step_sources(step, map_name))
            made = staged.stat().st_mtime
            if t > made:
                stale_steps.setdefault(step, []).append(f"{rel} ({stamp(made)}) is older than {src} ({stamp(t)})")
            elif step == "models":
                unrecorded = True
        for step, why in stale_steps.items():
            bad.append(f"{map_name}: {'; '.join(why)}. Fix: {rebake_cmd(map_name, [step])}")
        if unrecorded and "models" not in stale_steps:
            warn.append(f"{map_name}: models.pak has no bake record (made before records existed): its converter cannot be confirmed. "
                        f"Re-bake to record it: {rebake_cmd(map_name, ['models'])}")

    # 4. the buy terminal in every map that hosts a FIREFIGHT run or an OUTPOST contract
    for folder in staged_maps + [f for f in FF_FOLDERS if (disc / f).is_dir()]:
        host = FF_FOLDERS.get(folder, folder)
        if host not in FF_TERMINAL_COPIED + FF_TERMINAL_NATIVE:
            continue
        why = terminal_problem(disc / folder)
        if why:
            fix = (rebake_cmd(host, ["models"]) if host in FF_TERMINAL_NATIVE else
                   f"python tools/assets/build_map.py --map {host} --only ff-terminal, then {stage_cmd()}")
            bad.append(f"{folder}: models.pak / tagindex.bin / bitmaps.pak: the FIREFIGHT buy terminal ({FF_TERMINAL_MODEL}): {why}. Fix: {fix}")

    # 5. the disc root: the menu's difficulty icons, OUTPOST's story pictures
    if staged_maps or (disc / "fonts.pak").is_file():
        if not (disc / "difficulty.argb").is_file():
            bad.append(f"menu: difficulty.argb (the difficulty skull icons) is not in {disc}. Fix: python tools/extract-menu-graphics.py, then {stage_cmd()}")
        else:
            t, src = times.newest(("tools/extract-menu-graphics.py",))
            made = (disc / "difficulty.argb").stat().st_mtime
            if t > made:
                bad.append(f"menu: difficulty.argb ({stamp(made)}) is older than {src} ({stamp(t)}). Fix: python tools/extract-menu-graphics.py, then {stage_cmd()}")
    pictures_dir = root / "docs" / "images" / "outpost"
    art, staged_art = built / "story_art.pak", disc / "story_art.pak"
    art_fix = f"python tools/assets/story_art.py, then {stage_cmd()}"
    if not pictures_dir.is_dir():
        warn.append("story art: docs/images/outpost is absent: story_art.pak is not checked against its pictures")
    else:
        pictures = [f"docs/images/outpost/{p.name}" for p in pictures_dir.iterdir() if p.is_file() and p.suffix.lower() in (".png", ".jpg", ".jpeg")]
        if pictures and not art.is_file():
            bad.append(f"story art: story_art.pak is not built ({len(pictures)} pictures in docs/images/outpost). Fix: {art_fix}")
        elif art.is_file():
            t, src = times.newest(pictures + ["tools/assets/story_art.py"])
            if t > art.stat().st_mtime:
                bad.append(f"story art: story_art.pak ({stamp(art.stat().st_mtime)}) is older than {src} ({stamp(t)}). Fix: {art_fix}")
    # level banners (tools/assets/build_menu_banners.py, F-MENU-BANNERS): menu_banners_sp.pak is optional (LEVEL SELECT shows no pictures without it, the text stays)
    banner_pak = built / "menu" / "menu_banners_sp.pak"
    banner_fix = f"python tools/assets/build_menu_banners.py, then {stage_cmd()}"
    if banner_pak.is_file():   # absent = no pictures on LEVEL SELECT (not a stale build); present but older than the tool = stale
        t, src = times.newest(["tools/assets/build_menu_banners.py"])
        if t > banner_pak.stat().st_mtime:
            warn.append(f"menu banners: menu_banners_sp.pak ({stamp(banner_pak.stat().st_mtime)}) is older than {src} ({stamp(t)}). Fix: {banner_fix}")
    if art.is_file() and staged_maps:
        if not staged_art.is_file():
            bad.append(f"story art: story_art.pak is built but not staged. Fix: {stage_cmd()}")
        elif not same_bytes(art, staged_art):
            bad.append(f"story art: staged story_art.pak differs from assets_build/story_art.pak (stale stage). Fix: {stage_cmd()}")
    bad += chunkvis_problems(disc, root)
    if not gallery_only:
        bad += profile_problems(disc, built, root)   # 6a: the disc profile gate was written and tested but never called (Parity 4.1a): a PLAY_MODE / DISC_CUTS switch after the bake reached the image
        bad += torch_problems(built, root)
        reuse_bad, reuse_warn = reuse_problems(disc, built, root, release)
        bad += reuse_bad
        warn += reuse_warn
    return bad, warn


def chunkvis_problems(disc: Path, root: Path) -> list:
    """7. The staged .vis of every locked BSP (static_bakes.MANIFEST under `root`) against the approved bytes; a missing manifest (a test tree) checks nothing."""
    store = Path(root) / "tools" / "assets" / "static_bakes"
    if not (store / "chunkvis.json").is_file():
        return []
    try:
        manifest = static_bakes.load_manifest(store / "chunkvis.json")
    except (OSError, ValueError) as e:
        return [f"chunk visibility lock: tools/assets/static_bakes/chunkvis.json unreadable ({e}). Fix: git checkout tools/assets/static_bakes"]
    bad = []
    folders = {m: [m] for m in {r["map"] for r in manifest["bsps"].values()}}
    for ff, host in FF_FOLDERS.items():
        folders.setdefault(host, []).append(ff)
    for name, rec in sorted(manifest["bsps"].items()):
        approved = None
        if rec["status"] != "intentional-none":
            try:
                data = (store / "chunkvis" / rec["artifact"]).read_bytes()
            except OSError:
                data = b""
            if hashlib.sha256(data).hexdigest() != rec["vis_sha256"]:
                bad.append(f"chunk visibility lock: approved {rec['artifact']} is not the recorded bytes. Fix: git checkout tools/assets/static_bakes")
                continue
            approved = rec["vis_sha256"]
        for folder in folders[rec["map"]]:
            staged = disc / folder / "bsp" / f"{name}.vis"
            if not (disc / folder / "bsp" / f"{name}.dcb").is_file():
                continue   # BSP not staged in this folder (a FIREFIGHT copy stages only the BSPs its run opens)
            fix = f"python tools/assets/build_map.py --map {rec['map']} --only chunk-vis (restores the locked table, no rays), then {stage_cmd()}"
            if approved is None:
                if staged.is_file() and (staged.stat().st_size < 40 or struct.unpack_from("<I", staged.read_bytes(), 32)[0] != 0):
                    bad.append(f"{folder}: staged bsp/{name}.vis is a table the lock does not approve ({rec['reason']}). Fix: {fix}")
            elif not staged.is_file():
                bad.append(f"{folder}: staged bsp/{name}.vis is missing (locked {rec['status']}). Fix: {fix}")
            elif hashlib.sha256(staged.read_bytes()).hexdigest() != approved:
                bad.append(f"{folder}: staged bsp/{name}.vis is not the locked table (#310). Fix: {fix}")
    return bad

OUTPOST_SONGS = ("dce_outpost_opening.dcm", "dce_outpost_covenant.dcm", "dce_outpost_flood.dcm", "dce_outpost_endtheme.dcm")   # tools/assets/outpost_music.py SONGS
OUTPOST_SONG_FULL_RATE = 44100   # outpost_music.py FULL_DCM_RATE
# build_map.SFX_REENCODE_STEPS after "audio"
AUDIO_REBAKE = (
    "stitch-music,dialogue,aivox,footsteps,ambient,h2-ambience,h2-weapon-audio,h2-gate-audio,"
    "weapon-audio,vehicle-audio,banshee-audio,outpost-voices,sfx"
)


def profile_problems(disc: Path, built: Path, root: Path) -> list:
    """Failures of the disc profile: audio or songs baked with other cuts than this build uses (switching PLAY_MODE or DISC_CUTS rebakes them)."""
    bad = []
    try:
        want = disc_profile.signature(root=root)
        active = disc_profile.cuts(root)
    except ValueError as error:
        return [f"disc profile: {error}"]
    for name in MAPS:
        for manifest in (built / name / "audio" / "audio_manifest.json", built / "audio" / "audio_manifest.json" if name == "a10" else None):
            if manifest is None or not manifest.is_file():
                continue
            try:
                got = json.loads(manifest.read_text(encoding="utf-8")).get("encoding", {}).get("profile", "full")
            except (OSError, ValueError):
                continue
            if got != want:
                bad.append(f"{name}: audio was baked with the disc profile '{got}', this build uses '{want}'. Fix: {rebake_cmd(name, ['audio'])} "
                           f"(or set DISC_CUTS / PLAY_MODE back)")
            break
    folders = [built / "menu"] + [built / n / "audio" for n in MAPS] + [built / "audio"]
    for folder in folders:
        rec = disc_profile.read_record(folder)
        for key, got in sorted(rec.items()):
            if got != want:
                bad.append(f"songs: {folder.name if folder.name != 'audio' else folder.parent.name}/{disc_profile.RECORD} says {key} was baked with the disc profile '{got}', this build uses "
                           f"'{want}'. Fix: run the song tool again (tools/extract-menu-audio.py, import-discography.py, extract-gallery-music.py, extract-h2-music.py, "
                           f"build_map.py --only credits-audio), then {stage_cmd()}")
    if "music_rates" in active and disc.is_dir():
        for f in sorted(list(disc.glob("*.dcm")) + [disc / "music.dat"]):
            try:
                with f.open("rb") as handle:
                    head = handle.read(8)
            except OSError:
                continue
            if head[:3] == b"DCM" and struct.unpack_from("<I", head, 4)[0] > disc_profile.SONG_RATE_MAX:
                bad.append(f"songs: staged {f.name} is {struct.unpack_from('<I', head, 4)[0]} Hz, the disc profile '{want}' allows {disc_profile.SONG_RATE_MAX}. "
                           f"Fix: bake the song again with this profile, then {stage_cmd()}")
    # texture dither (tools/assets/convert_bitmaps.py DITHER_BAKE, off by 2026-11-02): a bitmaps.json entry with "dither": "round" | "dither" was baked with it on
    try:
        off = re.search(r"^DITHER_BAKE = (True|False)", (root / "tools" / "assets" / "convert_bitmaps.py").read_text(encoding="utf-8"), re.M).group(1) == "False"
    except (OSError, AttributeError):
        off = False
    if off:
        for name in MAPS:
            try:
                rows = json.loads((built / name / "bitmaps.json").read_text(encoding="utf-8"))
            except (OSError, ValueError):
                continue
            n = sum(1 for r in rows for d in (r.get("data") or []) if d.get("dither") in ("round", "dither"))
            if n:
                bad.append(f"{name}: bitmaps.pak was baked with the texture dither on ({n} bitmaps), DITHER_BAKE is off. Fix: {rebake_cmd(name, ['bitmaps'])}")
    # the four OUTPOST songs (tools/assets/outpost_music.py) follow the profile in BOTH directions: 44100 in full mode, 22050 under the gdrom music_rates cut
    # (an old 22050 bake under full mode is as wrong as a 44100 one under the cut)
    want_rate = disc_profile.song_rate(OUTPOST_SONG_FULL_RATE, active)
    for folder in (built / "menu", disc):
        for name in OUTPOST_SONGS:
            try:
                with (folder / name).open("rb") as handle:
                    head = handle.read(8)
            except OSError:
                continue
            got = struct.unpack_from("<I", head, 4)[0] if head[:3] == b"DCM" and len(head) == 8 else None
            if got is not None and got != want_rate:
                bad.append(f"songs: {folder.name}/{name} is {got} Hz, the disc profile '{want}' bakes the OUTPOST songs at {want_rate}. "
                           f"Fix: python tools/assets/outpost_music.py --only dcm, then {stage_cmd()}")
    return bad


def torch_problems(built: Path, root: Path) -> list:
    """8. The live normal map (tools/assets/torch_bump.py, always on since 2026-12-02: no switch, no bake record key) against the bake: every listed map's bitmaps.json holds its
    listed bump maps at the side torch_bump says. A map baked before the list (or before a side changed) draws the pass with the wrong picture; the fix is a bitmaps rebake
    (the stale gate sees the same change through STEP_SOURCES, this reads the result). A map that is not built, or a tree without the list (a test tree), checks nothing."""
    path = Path(root) / "tools" / "assets" / "torch_bump.py"
    if not path.is_file():
        return []
    import importlib.util
    spec = importlib.util.spec_from_file_location("torch_bump_for_check", path)
    module = importlib.util.module_from_spec(spec)
    try:
        spec.loader.exec_module(module)
        listed = dict(module.MAPS)
    except Exception as error:   # a tool that cannot be read must not pass for a clean bake
        return [f"torch: tools/assets/torch_bump.py could not be read ({error})"]
    bad = []
    for name, bumps in sorted(listed.items()):
        try:
            rows = json.loads((built / name / "bitmaps.json").read_text(encoding="utf-8"))
        except (OSError, ValueError):
            continue
        by_name = {str(r.get("name", "")).lower(): r for r in rows if isinstance(r, dict)}
        found, wrong = 0, []
        for tag, side in bumps.items():
            row = by_name.get(tag.lower())
            if row is None:
                continue
            found += 1
            data = row.get("data") or [{}]
            got = data[0].get("side") if isinstance(data[0], dict) else None
            if got != side:
                wrong.append(f"{tag.rsplit(chr(92), 1)[-1]} is {got}, torch_bump.py says {side}")
        if bumps and not found:
            wrong.append(f"none of its {len(bumps)} listed bump maps is in bitmaps.json (baked before the live normal map)")
        if wrong:
            bad.append(f"{name}: bitmaps.pak does not match the normal map list: {'; '.join(wrong[:3])}{' ...' if len(wrong) > 3 else ''}. Fix: {rebake_cmd(name, ['bitmaps'])}")
    return bad


def reuse_maps(disc: Path) -> list:
    """The maps whose bake the staged disc carries and bake_reuse records: the campaign maps but a10 (the full campaign is never part of --all, no record by design) and the
    MULTIPLAYER maps, each when staged (map.bin / mpgame.bin)."""
    disc = Path(disc)
    return [m for m in MAPS[1:] if (disc / m / "map.bin").is_file()] + [m for m in MP_CE_MAPS if (disc / m / "mpgame.bin").is_file()]


def reuse_verdicts(names, built: Path, root: Path, check_fn=None) -> list:
    """PF-3 (Parity's audit item 12): [(map, current, reason)] from tools/assets/bake_reuse.py check(), the verdict `build_map.py --all` itself acts on: the record is complete and of this
    VERSION, its fingerprint (the steps and the scripts they run, the tracked data, the settings, the tools, the flags, the files read from other maps) is the one of today's inputs, and
    its folder is the one recorded. stale_bake_steps is left out (check() runs it itself), so the two gates read the same inputs and cannot disagree (PF-11). Raises ImportError when
    build_map.py cannot be imported here (numpy); check_fn replaces the real check (tests)."""
    if check_fn is None:
        for extra in (str(Path(__file__).resolve().parent / "assets"),):
            if extra not in sys.path:
                sys.path.append(extra)
        import bake_reuse
        import build_map
        flags = build_map.reuse_flags(False)

        def check_fn(name):
            return bake_reuse.check(name, build_map.steps(name), flags, root, built, stale_steps=[])[:2]
    out = []
    for name in names:
        current, reason = check_fn(name)[:2]
        out.append((name, bool(current), reason))
    return out


def reuse_problems(disc: Path, built: Path, root: Path, release: bool, check_fn=None) -> tuple:
    """9. PF-3: the image gate read the step hashes and the file times and never bake_reuse.json, so a change of data, settings or flags the reuse fingerprint covers could pass it while the
    file times looked current. Each staged map's record (assets_build/<map>/bake_reuse.json) against today's inputs: a map `build_map.py --all` would bake again is refused on a numbered image
    (warned on a test image). A tree without bake_reuse.py (a test tree) and a disc with no such map check nothing; build_map.py not importable here (no numpy) is a refusal on a numbered image
    (the check was skipped) and a warning on a test image. -> (bad, warn)."""
    root = Path(root)
    names = reuse_maps(disc)
    if not names or not (root / "tools" / "assets" / "bake_reuse.py").is_file():
        return [], []
    try:
        verdicts = reuse_verdicts(names, Path(built), root, check_fn)
    except ImportError as error:
        text = f"bake reuse: cannot be checked here ({error}): run the gate with the Windows Python (numpy), as tools/build-game.ps1 does"
        return ([text], []) if release else ([], [text])   # a skipped check on a numbered image is a hole (Parity PF-3): refuse; a test image only hears of it
    lines = []
    for name, current, reason in verdicts:
        if not current:
            fix = "python tools/assets/build_map.py --mp-all" if name in MP_CE_MAPS else "python tools/assets/build_map.py --all"
            lines.append(f"{name}: bake_reuse.json says the bake is not current ({reason}): the data, settings, flags or scripts the bake is made from moved after it. "
                         f"Fix: {fix} (only this kind of map bakes again; a current one is kept), then {stage_cmd()}")
    return (lines, []) if release else ([], lines)


def parse(argv):
    opts = {"root": ROOT, "cdi": None, "release": False, "gallery_only": False, "gallery_status": False, "built": None, "reuse_status": False}
    pos, it = [], iter(argv)
    for a in it:
        if a in ("--root", "--cdi", "--built"):
            opts[a[2:]] = next(it, None)
        elif a == "--release":
            opts["release"] = True
        elif a == "--gallery-only":
            opts["gallery_only"] = True
        elif a == "--gallery-status":
            opts["gallery_status"] = True
        elif a == "--reuse-status":
            opts["reuse_status"] = True
        elif a.startswith("-"):
            raise SystemExit(f"verify_build_inputs: unknown option {a}\n" + __doc__)
        else:
            pos.append(a)
    return pos, opts


def main(argv) -> int:
    pos, o = parse(argv[1:])
    root = Path(o["root"])
    release = is_release(o["cdi"], o["release"])
    if o["gallery_status"]:
        built = Path(o["built"]) if o["built"] else root / "assets_build"
        reasons = gallery_status(root, built, SourceTimes(root))
        missing = missing_h2_scene_maps(root)
        for n in missing:
            print(f"verify_build_inputs: {'ERROR' if release else 'WARNING'}: Halo 2 map {n} (her scene clips) is missing. Fix: {h2_extract_cmd(n)}")
        if missing and release:
            return 1
        if reasons:
            print("verify_build_inputs: gallery.pak must be built again:")
            for r in reasons:
                print("  - " + r)
            return 3
        print("verify_build_inputs: gallery.pak current")
        return 0
    if o["reuse_status"]:   # --reuse-status [DISC] [--built DIR]: each map's bake_reuse verdict, read only, never refuses (what the image gate reads for the same maps)
        built = Path(o["built"]) if o["built"] else root / "assets_build"
        disc = Path(pos[0]) if pos else built / "disc"
        names = reuse_maps(disc) or [m for m in (*MAPS[1:], *MP_CE_MAPS) if (built / m).is_dir()]
        try:
            verdicts = reuse_verdicts(names, built, root)
        except ImportError as error:
            print(f"verify_build_inputs: build_map.py cannot be imported here ({error}): use the Windows Python")
            return 2
        for name, current, reason in verdicts:
            print(f"  {name:16} {'current' if current else 'NOT current: ' + reason}")
        print(f"verify_build_inputs: bake reuse: {sum(1 for _, c, _ in verdicts if c)} of {len(verdicts)} maps current")
        return 0
    if not pos:
        print(__doc__)
        return 2
    disc = Path(pos[0])
    built = Path(pos[1]) if len(pos) > 1 else (Path(o["built"]) if o["built"] else root / "assets_build")
    t0 = time.time()
    bad, warn = check(disc, built, root, release, o["gallery_only"])
    for line in warn:
        print("verify_build_inputs: WARNING: " + line)
    if bad:
        print(f"verify_build_inputs: REFUSING TO BUILD ({len(bad)} problem(s){', release build' if release else ''})")
        for line in bad:
            print("  - " + line)
        return 1
    print(f"verify_build_inputs: ok ({'gallery only' if o['gallery_only'] else 'Halo 2 Cortana current, stage current, bakes current, terminal, disc root'}"
          f"{', release build' if release else ''}; {time.time() - t0:.1f} s)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
