#!/usr/bin/env python3
"""Split a staged single-disc folder into the two release discs' folders (docs/MAPS.md "Two discs", docs/plans/DISC_LOAD_PLAN.md "CD-R fit").

  python tools/stage_discs.py [SRC] [DEST]       SRC default assets_build/disc (build_map.py --map a10 + build_map.py --stage), DEST default assets_build/discs
  python tools/stage_discs.py --sizes [SRC]      copies nothing: each disc's size as mkdcdisc counts it (sectors, MiB) against the 800 MB CD-R
  python tools/stage_discs.py --marker FOLDER --content campaign|multiplayer|both [--cdi IMAGE]   a single image's /image.bin (F15.content), after the content check
  python tools/stage_discs.py --require-whole FOLDER --content campaign|multiplayer|both --cdi IMAGE   a numbered image needs every map of its half staged (read only)
  python tools/stage_discs.py --mp-stage [DEST] [--release]   the MULTIPLAYER-only single image (assets_build/disc_mp) or release disc 3 from the built MP maps
  python tools/stage_discs.py --add-mp FOLDER    F15.exec: the built MP maps into a staged campaign folder (the single image of both halves; then --marker both)

Each disc must burn to an 800 MB (90-minute, 405,000 sectors) CD-R, 2026-10-28 (mkdcdisc's own warning stays at 80 minutes, 360,000 sectors,
third_party/mkdcdisc/src/disc_layout.hpp CD_80MIN_SECTORS) and the release keeps 3 % of the 800 MB disc free (DISC_LIMIT, 392,850 sectors). DEST/disc1 and DEST/disc2 each get:
  - the map folders of that disc (src/map.c / build_map.MAPS: a10 a30 a50 b30 b40 = 1, c10 c20 c40 d20 d40 = 2; never moved between discs);
  - the root files of SRC (the menu: fonts, sounds, title music.dat, scene, logo; credits_art.pak; story_art.pak (OUTPOST story pictures); gallery.pak + its shadow proxies, which the campaign's
    Halo 2 Chief and OUTPOST's bodies read too; gallery_h2sky.bin), EXCEPT the songs in ROOT_ONE_DISC, which go to one disc only. The game finds every
    song by a presence check, so a disc lists fewer songs and never asks for the other disc;
  - the root folders of ROOT_DIRS whole (ffmusic/: FIREFIGHT's fight music, the same on both discs).
Disc 1 also gets FIREFIGHT's Flood host (build_map.stage_firefight_disc1: ffc40 when SRC has c40, else ffmaw from d40; no campaign data; a Halo: DCE departure).
DEST/disc3 (MULTIPLAYER, tools/assets/mp_maps.py; docs/archive/multiplayer/MP_PORT_PLAN.md S4) only when SRC has a built MP map folder: those folders + the root
files root_on_disc(name, 3) takes (every root file but the one-disc songs); no ROOT_DIRS (FIREFIGHT's music stays on discs 1-2). The exec images (MP.BIN on
disc 3, HALO.BIN on disc 1: arch_exec's plain images) are not staged: make disc / mp-disc add them to the image (tools/mp_exec_image.py --disc, mkdcdisc -f).
It copies, never moves, and refuses a DEST disc folder that already exists (delete it yourself, or pick another DEST): nothing is overwritten.
Then, per disc:
  make disc DISC_ASSETS=<DEST>/disc1 CDI_OUT=<DC_OUT>/halo-dce-disc1.cdi        (and disc2; tools/build-game.ps1 -MakeArgs disc,DISC_ASSETS=...,CDI_OUT=...)
The single image (DISC_ASSETS=assets_build/disc: emulator, GDemu) holds every map and every root file and never asks for a disc; this split is not used for it."""
import fnmatch
import shutil
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import build_map  # noqa: E402
import mp_maps  # noqa: E402
sys.path.insert(0, str(ROOT / "tools"))
import mp_exec_image  # noqa: E402
import release_gate  # noqa: E402  (standard library only: NUMBERED, the name that promises a whole image)

# Root files that only ONE disc carries (fnmatch pattern -> disc); every other root file goes to both. The numbers force it (docs/plans/DISC_LOAD_PLAN.md
# "CD-R fit"): with every root file on both, disc 1 is 450,000 sectors and disc 2 364,000. Only songs are split, and every reader of them probes the file:
#   audio.c tracks[] (track_present: MORE > MUSIC and the viewer list fewer songs), main.c dg_present (DISCOGRAPHY lists fewer tracks, an album with none is hidden),
#   outpost_music.h (a page whose song is missing plays the title theme), outpost_intro.h (the OUTPOST opening plays on without the Halo 2 theme),
# level.c credits_music_path (credits.dcm is on EVERY disc since 2026-11-27, "credits consistent, not separate": 15,083 sectors on disc 1 and disc 2; disc 3 carries the multiplayer roll's credits_mp.dcm instead, root_on_disc).
# UNDER COVER OF NIGHT stays on disc 1: it is the song of most OUTPOST pages (outpost_music.h), and OUTPOST's first contracts are disc 1 maps.
# Never split: gallery.pak + gallery_shadow_proxy.pak (level.c reads gallery.pak outside the viewer: SETTINGS > MASTER CHIEF = HALO 2 in the campaign, the
# OUTPOST / FIREFIGHT bodies), gallery_h2sky.bin (1.5 MB), credits_art.pak, story_art.pak, and the menu's boot files (fonts, sounds, music.dat, scene, logo).
# 0 = BOTH discs for a song that would otherwise match a one-disc pattern below it (the first matching pattern wins): her OUTPOST opening and end theme
# (tools/assets/outpost_music.py) are read on the disc the player is on (outpost_reader_music.h); her two fight songs are the DISCOGRAPHY's only (the fights play the
# copies in ffmusic/, on both discs), so they stay with the other DISCOGRAPHY songs on disc 2.
ROOT_ONE_DISC = {
    "gallery_night.dcm": 1,
    "gallery_opening.dcm": 2, "gallery_long.dcm": 2, "gallery_ending.dcm": 2, "gallery_h2theme.dcm": 2,
    "dce_outpost_opening.dcm": 0, "dce_outpost_endtheme.dcm": 0,   # A ROOM WITH A DOOR, THE LONG WATCH: both discs (8,529 + 9,821 sectors each)
    "dce_*.dcm": 2,          # the DISCOGRAPHY songs (tools/import-discography.py, outpost_music.py), whatever their number
    "map_marks.argb": 3,   # the MULTIPLAYER menus' map marks: MP ELF only
    "credits_mp.dcm": 3,   # the multiplayer roll's song: disc 3 and the image of both halves; disc 3 has no credits.dcm
    "credits.dcm": 0,   # every disc (2026-11-27: the roll plays the same song on the campaign discs and on the MULTIPLAYER disc; +15,083 sectors on disc 1 and 3)
}
# Root FOLDERS that go to both discs whole (any other root folder is a map's and goes with its map): FIREFIGHT's fight music (tools/assets/outpost_music.py, level.c FF_MUSIC_DIR).
ROOT_DIRS = ("ffmusic",)

# mkdcdisc's count (third_party/mkdcdisc/src/disc_image/disc_image.c cd_session_length_in_sectors, disc_layout.cpp): Data/Data layout (-L data-data).
SECTOR = 2048
CD_80MIN_SECTORS = 360_000                  # disc_layout.hpp: the warning "It will not burn to standard media"
CD_74MIN_SECTORS = 333_000                  # disc_layout.cpp estimate_padding_sectors: a smaller disc is padded up to this
CD_90MIN_SECTORS = 405_000                  # a 90-minute (800 MB class) CD-R: 90 * 60 * 75 sectors; mkdcdisc still prints its 80-minute warning past 360,000
CDR_SECTORS = CD_90MIN_SECTORS              # 2026-10-28: the release discs require 800 MB CD-Rs (Dreamcast-Talk reports they work); was the 80-minute disc
DISC_LIMIT = CDR_SECTORS * 97 // 100        # the release keeps 3 % free: 392,850 sectors
SESSION1 = 4500 + 6750 + 150 + 2            # data session overhead: lead-in, first lead-out, pregap, postgap; the ISO comes on top
SESSION2 = 4500 + 2250 + 150 + 300 + 2      # boot-head session: lead-in, lead-out, pregap, 300-sector boot head, postgap
ISO_PADDING_GUESS = 10 * 1024 * 1024 // SECTOR   # estimate_padding_sectors' own allowance for the ISO structures
BOOT_BYTES = 2 << 20                        # 1ST_READ.BIN when no ELF is given (the ELF's loaded segments are about 1.6 MB)


def iso_meta_sectors(paths):
    """The ISO 9660 + Rock Ridge (+ Joliet) structures over the files: system area, descriptors, path tables, directory records. A rounded-up model,
    checked against halo-dce-v0.3.8-b2.cdi (docs/plans/DISC_LOAD_PLAN.md "CD-R fit": within a few hundred sectors, above the real count)."""
    dirs = {"/"}
    for p in paths:
        parts = p.strip("/").split("/")[:-1]
        for i in range(len(parts)):
            dirs.add("/" + "/".join(parts[:i + 1]))
    entries = len(paths) + len(dirs)
    return 64 + 2 * len(dirs) + -(-entries * 256 // SECTOR)


def disc_sectors(sizes, boot_bytes=BOOT_BYTES):
    """{disc path: bytes} -> the whole disc in sectors as mkdcdisc counts it for the 80-minute warning (both sessions, the boot file, the padding)."""
    data = sum(-(-b // SECTOR) for b in sizes.values()) + -(-boot_bytes // SECTOR) + iso_meta_sectors(list(sizes) + ["/1ST_READ.BIN"])
    used = (sum(sizes.values()) + boot_bytes) // SECTOR + ISO_PADDING_GUESS
    pad = CD_74MIN_SECTORS - used if used < CD_74MIN_SECTORS else 0
    return SESSION1 + SESSION2 + data + pad


def elf_boot_bytes(elf):
    """The 1ST_READ.BIN size of an SH-4 ELF: its PT_LOAD span (mkdcdisc fill_bin)."""
    d = Path(elf).read_bytes()
    phoff, = struct.unpack_from("<I", d, 28)
    phent, phnum = struct.unpack_from("<HH", d, 42)
    lo, hi = None, 0
    for i in range(phnum):
        p_type, _off, vaddr, _pa, filesz = struct.unpack_from("<5I", d, phoff + i * phent)
        if p_type == 1 and filesz:
            lo = vaddr if lo is None else min(lo, vaddr)
            hi = max(hi, vaddr + filesz)
    return hi - lo if lo is not None else BOOT_BYTES


def root_on_disc(name, disc, src=None):
    """Does root file `name` go to release disc `disc`? With the staged folder `src` given, release disc 3
    takes the multiplayer roll's song (credits_mp.dcm) instead of the campaign's credits.dcm."""
    if name == "credits.dcm" and disc == mp_maps.DISC_MP and src and (Path(src) / MP_SONG).is_file():
        return False
    for pat, only in ROOT_ONE_DISC.items():
        if fnmatch.fnmatch(name, pat):
            return only == 0 or disc == only
    return True


def firefight_plan(src):
    """(folder, {path inside the folder: bytes}) of disc 1's Flood host as stage_firefight_disc1 would stage it from src, without writing (tags.pak
    counted before its sbsp strip, so the size is an upper bound); (None, {}) for no host."""
    from arena_bake import H2_ARENAS
    for host, folder, bsps in ((build_map.FIREFIGHT_FLOOD_HOST, build_map.FIREFIGHT_FLOOD_FOLDER, build_map.FIREFIGHT_FLOOD_BSPS),
                               (build_map.FIREFIGHT_HOST, build_map.FIREFIGHT_HOST_FOLDER, ())):
        s = Path(src) / host
        if not (s / "models.pak").exists():
            continue
        got = {}
        for f in build_map.FIREFIGHT_HOST_FILES:
            if (s / f).exists():
                got[f] = (s / f).stat().st_size
            elif f in build_map.OUTPOST_REPO_FILES:
                got[f] = len(build_map.OUTPOST_REPO_FILES[f]())
        if (s / "sfx").is_dir():
            for f in build_map.disc_sfx_files(s / "sfx"):
                got["sfx/" + f.name] = f.stat().st_size
        arenas = ROOT / "tools" / "assets" / "outpost_arenas" / f"{host}.bin"
        if arenas.exists():
            got["arenas.bin"] = arenas.stat().st_size
        for b in bsps:
            for suffix in build_map.FIREFIGHT_BSP_SUFFIXES:
                if (s / "bsp" / (b + suffix)).exists():
                    got[f"bsp/{b}{suffix}"] = (s / "bsp" / (b + suffix)).stat().st_size
        for name, (hosts, _pick, _label) in H2_ARENAS.items():   # stage_h2_arenas: the same files stage_map put into the host's own bsp/
            if host in hosts and (s / "bsp").is_dir():
                for f in (s / "bsp").glob(name + ".*"):
                    got["bsp/" + f.name] = f.stat().st_size
        return folder, got
    return None, {}


def release_discs(src):
    """The release discs src stages to: 1 and 2, and 3 (MULTIPLAYER) when src has a built MP map folder (its map.bin)."""
    return (1, 2) + ((mp_maps.DISC_MP,) if any((Path(src) / m / "map.bin").exists() for m in mp_maps.MP_MAPS) else ())


def map_disc(top):
    """The release disc of root folder `top` of a staged folder (a campaign or MP map), else None."""
    return build_map.MAPS.get(top) or mp_maps.MP_MAPS.get(top)


def stage_exec_image(target, name, image):
    """Copy the plain exec image `image` (bytes) to target/name (MP.BIN, HALO.BIN) after mp_exec_image.check_image; refuses an existing file."""
    mp_exec_image.check_image(image)
    out = Path(target) / name
    if out.exists():
        raise ValueError(f"{out} exists: nothing is overwritten")
    out.write_bytes(image)
    return len(image)


def plan(src, exec_bytes=None):
    """{disc: {disc path: bytes}} of the release discs from the staged folder src, without copying; disc 0 is the single image (src itself).
    exec_bytes {"HALO.BIN": n, "MP.BIN": n} (F15.exec, the images make disc / mp-disc add): HALO.BIN on disc 1, MP.BIN on disc 3, both on a single image
    that holds the MP maps (the single image of both halves)."""
    src = Path(src)
    discs = release_discs(src)
    out = {0: {}, **{d: {} for d in discs}}
    for f in sorted(src.rglob("*")):
        if not f.is_file():
            continue
        rel = f.relative_to(src).as_posix()
        size = f.stat().st_size
        out[0]["/" + rel] = size
        top = rel.split("/")[0]
        for disc in discs:
            if ("/" not in rel and root_on_disc(rel, disc, src)) or ("/" in rel and (map_disc(top) == disc or (top in ROOT_DIRS and disc != mp_maps.DISC_MP))):
                out[disc]["/" + rel] = size
    folder, files = firefight_plan(src)
    for rel, size in files.items():
        out[1][f"/{folder}/{rel}"] = size
    for disc in discs:   # F15.content: each release disc's own marker (stage writes it over any single-image marker of src)
        out[disc]["/" + MARKER] = len(image_marker(False, CONTENTS["both"]))
    for name, size in (exec_bytes or {}).items():
        for disc in [d for d in (1 if name == "HALO.BIN" else mp_maps.DISC_MP,) if d in out] + ([0] if mp_maps.DISC_MP in discs else []):
            out[disc]["/" + name] = size
    return out


# ------------------------------------------------------------------------------------------------ build content profiles (F15.content, Lead 2026-11-03)
# docs/archive/multiplayer/MP_PORT_PLAN.md sec 14: a build holds the CAMPAIGN half (campaign, OUTPOST, FIREFIGHT), the MULTIPLAYER half, or both. Each staged
# folder gets the image marker /image.bin (src/disc_swap.h disc_image_parse): a single image says which halves it holds, so the MULTIPLAYER-only image is a
# single image with no campaign map (the old presence rule would read it as release disc 3); every release disc says single 0 (prompts on), and is the same
# disc in every profile.
CONTENTS = {"campaign": 1, "multiplayer": 2, "both": 3}   # src/disc_swap.h DISC_IMAGE_CAMPAIGN | DISC_IMAGE_MP
MARKER = "image.bin"
MARKER_MAGIC = b"DCEIMG"
# The MULTIPLAYER-only SINGLE image leaves out what only the campaign half reads (Lead 2026-11-03 call 4 and 5): OUTPOST's opening and end theme, OUTPOST's
# story pictures. The CREDITS roll's music and pictures stay (2026-11-27: the roll is the same on every image, +30.9 MB here). Release disc 3 keeps today's root set (root_on_disc).
MP_SINGLE_DROP = ("dce_outpost_opening.dcm", "dce_outpost_endtheme.dcm", "story_art.pak")
MP_SINGLE = ROOT / "assets_build" / "disc_mp"   # the MULTIPLAYER-only single image's stage (the campaign's is assets_build/disc, release discs assets_build/discs)
RECYCLE = "move {path} to the Recycle Bin (the build never deletes or overwrites a staged folder), then build again"


def image_marker(single, content):
    """The 16 bytes of /image.bin (tests/disc_swap_test.c holds the same bytes)."""
    if content not in (1, 2, 3):
        raise ValueError(f"content bits {content}: 1 campaign, 2 multiplayer, 3 both")
    return MARKER_MAGIC + bytes((1, 1 if single else 0, content)) + bytes(7)


def write_marker(folder, single, content):
    """Write the marker into a staged folder (the stager's own output: rewritten on every stage)."""
    (Path(folder) / MARKER).write_bytes(image_marker(single, content))


def content_problem(folder, content):
    """Why `folder` cannot be staged as `content` (a half it must not hold is there), or None. Nothing is removed: the person moves it."""
    folder = Path(folder)
    if content == "campaign":
        extra = [m for m in mp_maps.MP_MAPS if (folder / m).exists()] + [n for n in ("MP.BIN",) if (folder / n).exists()]
    elif content == "multiplayer":
        extra = [m for m in build_map.MAPS if (folder / m).exists()] + [n for n in ("HALO.BIN",) if (folder / n).exists()]
    else:
        extra = []
    if not extra:
        return None
    return (f"{folder} is staged for a {content} image but holds {', '.join(extra[:4])}{' ...' if len(extra) > 4 else ''} from another build: "
            + RECYCLE.format(path=folder))


def content_missing(folder, content):
    """The maps of `content`'s halves with no map.bin in `folder` (build_map.MAPS for the campaign half, mp_maps.MP_MAPS for MULTIPLAYER). A single 1 marker
    turns the disc prompts off, so it is written only over a whole half (Parity 2026-11-03)."""
    folder = Path(folder)
    want = (list(build_map.MAPS) if CONTENTS[content] & 1 else []) + (list(mp_maps.MP_MAPS) if CONTENTS[content] & 2 else [])
    return [m for m in want if not (folder / m / "map.bin").is_file()]


def whole_problem(folder, content, cdi=""):
    """PF-7 (Parity's 4.1a audit): None, or one line. A NUMBERED image name (docs/VERSIONING.md) promises a whole half: every map of `content` staged. content_missing is the
    same list the marker uses; before this a partly staged campaign got a quiet `single 0` marker (INSERT DISC prompts) and the build went on, and the preflight looked at a10 only.
    An unnumbered name (CDI_OUT=out/x.cdi, a test image) may keep the old rule: a partly staged disc builds, with its prompts."""
    if not release_gate.NUMBERED.match(Path(str(cdi)).name):
        return None
    missing = content_missing(folder, content)
    if not missing:
        return None
    return (f"{folder} is staged for {Path(str(cdi)).name}, a numbered image, but has no {', '.join(missing)} (map.bin): stage the whole half "
            "(python tools/assets/build_map.py --all, then --map a10 --stage-only; --mp-all for MULTIPLAYER), then build again")


MP_SONG = "credits_mp.dcm"   # export_credits_audio.py --multiplayer


def mp_credits_song(build):
    """The song file the MULTIPLAYER disc carries: credits_mp.dcm (export_credits_audio.py
    --multiplayer), else the campaign roll's credits.dcm; None when neither is built."""
    audio = Path(build) / build_map.CREDITS_MAP / "audio"
    for name in (MP_SONG, "credits.dcm"):
        if (audio / name).is_file():
            return audio / name
    return None


def mp_root_files(single, build=None):
    """{name: source path} of the root files a MULTIPLAYER stage takes: the menu's boot files and songs (assets_build/menu, as stage_a10_disc), the gallery
    pak and its proxies, OUTPOST's story pictures, the credits pictures and the credits song when built. Single image: less MP_SINGLE_DROP; release disc 3: root_on_disc(name, 3)."""
    build = Path(build) if build else build_map.B
    got = {}
    menu = build / "menu"
    for f in sorted(menu.glob("*")) if menu.is_dir() else ():
        if f.is_file() and build_map.disc_file(f) and f.name not in build_map.RETIRED_MENU_FILES:
            got[f.name] = f
    gallery = build / "gallery" / "disc1"
    for name in ("gallery.pak", "gallery_shadow_proxy.pak"):
        if (gallery / name).is_file():
            got[name] = gallery / name
    for f in (build / "story_art.pak", build / build_map.CREDITS_MAP / "credits_art.pak"):
        if f.is_file():
            got[f.name] = f
    keep = (lambda n: n not in MP_SINGLE_DROP) if single else (lambda n: root_on_disc(n, mp_maps.DISC_MP))
    got = {n: p for n, p in got.items() if keep(n)}
    song = mp_credits_song(build)
    if song:
        got[song.name] = song   # credits_mp.dcm, or the campaign's credits.dcm when it is not built
    return got


def stage_mp(dest, single, build=None):
    """Stage a MULTIPLAYER folder from the built MP maps: the single image (dest assets_build/disc_mp, marker single 1, content 2) or release disc 3
    (dest <discs>/disc3, marker single 0, content 3). Refuses an existing dest and a build with no MP map; returns {"files": n, "maps": [...]}."""
    dest = Path(dest)
    if dest.exists():
        raise ValueError(f"{dest} exists: " + RECYCLE.format(path=dest))
    maps = [m for m in mp_maps.MP_MAPS if build_map.built(m)]
    unbuilt = [m for m in mp_maps.MP_MAPS if m not in maps]
    if unbuilt:   # the image says it holds every MP map (marker); a missing one would be a dead row, never a disc to ask for
        raise ValueError(f"MULTIPLAYER map{'s' if len(unbuilt) > 1 else ''} {', '.join(unbuilt)} not built: python tools/assets/build_map.py --mp-all")
    dest.mkdir(parents=True)
    files = 0
    for name, src in mp_root_files(single, build).items():
        shutil.copy2(src, dest / name)
        files += 1
    for m in maps:
        build_map.stage_map(m, dest)
    import convert_fonts   # the LANGUAGE row is on the MP menu too: each translation's menu, HUD and match table beside the font paks mp_root_files took (verify_build_inputs pairs them)
    build_map.stage_lang_tables(dest, convert_fonts.dossier_ships(), blobs=("M", "H", "P"), with_story=False)
    files += sum(1 for p in dest.rglob("*") if p.is_file()) - files
    write_marker(dest, single, CONTENTS["multiplayer"] if single else CONTENTS["both"])
    return {"files": files + 1, "maps": maps}


def add_mp(folder, build=None):
    """F15.exec: stage every built MP map into a staged campaign folder (a10/map.bin there), for the single image of both halves; the root files the MP
    half reads are the campaign's own (mp_root_files is a subset of stage_a10_disc's). Refuses an unbuilt MP map; returns {"maps": [...], "bytes": n}."""
    folder = Path(folder)
    if not (folder / "a10" / "map.bin").is_file():
        raise ValueError(f"{folder} is not a staged campaign folder (no a10/map.bin): python tools/assets/build_map.py --map a10 --stage-only first")
    unbuilt = [m for m in mp_maps.MP_MAPS if not build_map.built(m)]
    if unbuilt:
        raise ValueError(f"MULTIPLAYER map{'s' if len(unbuilt) > 1 else ''} {', '.join(unbuilt)} not built: python tools/assets/build_map.py --mp-all")
    total = 0
    for m in mp_maps.MP_MAPS:
        total += build_map.stage_map(m, folder)
    song = Path(build if build else build_map.B) / build_map.CREDITS_MAP / "audio" / MP_SONG
    if song.is_file():   # the multiplayer roll's own song beside the campaign's credits.dcm
        build_map.copy(song, folder / MP_SONG)
        total += song.stat().st_size
    return {"maps": list(mp_maps.MP_MAPS), "bytes": total}


def native_content(folder):
    """#424: a console joins a PC host only when each stock MP map carries opence_content.bin, opence_source.bin and pvp_manifest.bin (src/net/opence_content_kos.c);
    they derive from the maintainer's own retail map (HALO_XISO), never on the disc itself. The build writes them here, once, right after the MP maps are staged (--add-mp
    and --mp-stage, so the full and the MP-only image both get them) and refuses, ValueError, a stage in which one is still missing."""
    sys.path.insert(0, str(ROOT))
    from tools.net import stage_native_content
    try:
        done = stage_native_content.stage_all(Path(folder))
    except OSError as e:
        raise ValueError(f"native content: {e}") from e
    staged = sorted(n for n in done if n != "_skipped")
    grown = sum((Path(folder) / n / f).stat().st_size for n in staged for f in stage_native_content.REQUIRED)
    print(f"stage_discs: native content: {len(staged)} maps, +{grown / 1024:.1f} KiB" + (f"; skipped {'; '.join(done['_skipped'])}" if done["_skipped"] else ""))
    return done


def stage(src, dest):
    src, dest = Path(src), Path(dest)
    if not (src / "a10" / "map.bin").exists():
        raise ValueError(f"{src} is not a staged disc folder (no a10/map.bin)")
    made = {}
    discs = release_discs(src)
    for disc in discs:
        target = dest / f"disc{disc}"
        if target.exists():
            raise ValueError(f"{target} exists: nothing is overwritten")
    for disc in discs:
        target = dest / f"disc{disc}"
        target.mkdir(parents=True)
        files = 0
        for f in sorted(src.iterdir()):
            if f.is_file():
                if root_on_disc(f.name, disc, src):
                    shutil.copy2(f, target / f.name)
                    files += 1
            elif map_disc(f.name) == disc or (f.name in ROOT_DIRS and disc != mp_maps.DISC_MP):
                shutil.copytree(f, target / f.name)
                files += sum(1 for _ in (target / f.name).rglob("*") if _.is_file())
        if disc == 1:   # FIREFIGHT's Flood host: ffc40 when src has c40 (69 ARENA A4), else ffmaw
            folder, _ = build_map.stage_firefight_disc1(target, src)
            if folder:
                files += sum(1 for _ in (target / folder).rglob("*") if _.is_file())
        write_marker(target, False, CONTENTS["both"])   # F15.content: a release disc, prompts on; the same disc in every build profile
        made[disc] = files + 1
    return made


def size_report(src, boot_bytes=BOOT_BYTES, exec_bytes=None):
    """[(label, files, bytes, sectors)] for the single image and each release disc."""
    rows = []
    for disc, files in plan(src, exec_bytes).items():
        rows.append(("single image" if disc == 0 else f"disc {disc}", len(files), sum(files.values()), disc_sectors(files, boot_bytes)))
    return rows


def vram_table():
    """#574: each MP map's worst-case first-use VRAM against the last logged end-of-load free (tools/assets/mp_vram_demand.py): printed, never refused"""
    import mp_vram_demand
    mp_vram_demand.report()


def main(argv):
    if argv and argv[0] == "--marker":   # --marker FOLDER --content campaign|multiplayer|both: a single image's marker, after the content check
        if len(argv) not in (4, 6) or argv[2] != "--content" or argv[3] not in CONTENTS or (len(argv) == 6 and argv[4] != "--cdi"):
            sys.exit("usage: stage_discs.py --marker FOLDER --content campaign|multiplayer|both [--cdi IMAGE]")
        problem = content_problem(argv[1], argv[3]) or (whole_problem(argv[1], argv[3], argv[5]) if len(argv) == 6 else None)
        if problem:
            sys.exit(f"stage_discs: {problem}")
        missing = content_missing(argv[1], argv[3])
        if missing and argv[3] != "campaign":
            sys.exit(f"stage_discs: {argv[1]} is staged for a {argv[3]} image but has no {', '.join(missing)} (map.bin): stage the whole half, then build again")
        if missing:   # a partly staged campaign disc: single 0 = the INSERT DISC prompts as before F15.content (the old presence rule), and a stale marker is replaced
            write_marker(argv[1], False, CONTENTS["campaign"])
            print(f"stage_discs: {Path(argv[1]) / MARKER}: NOT a single image, {', '.join(missing)} not staged (map.bin): INSERT DISC prompts stay on")
            return 0
        write_marker(argv[1], True, CONTENTS[argv[3]])
        print(f"stage_discs: {Path(argv[1]) / MARKER}: single image, {argv[3]}")
        return 0
    if argv and argv[0] == "--require-whole":   # --require-whole FOLDER --content campaign|multiplayer|both --cdi IMAGE: read only, the preflight of build-game.ps1 (PF-7)
        if len(argv) != 6 or argv[2] != "--content" or argv[3] not in CONTENTS or argv[4] != "--cdi":
            sys.exit("usage: stage_discs.py --require-whole FOLDER --content campaign|multiplayer|both --cdi IMAGE")
        problem = whole_problem(argv[1], argv[3], argv[5])
        if problem:
            sys.exit(f"stage_discs: {problem}")
        print(f"stage_discs: {argv[1]}: whole for {Path(argv[5]).name} ({argv[3]})")
        return 0
    if argv and argv[0] == "--add-mp":   # --add-mp FOLDER: the MP maps into a staged campaign folder (F15.exec, build-game.ps1 -Content both)
        if len(argv) != 2:
            sys.exit("usage: stage_discs.py --add-mp FOLDER")
        try:
            got = add_mp(argv[1])
            native_content(argv[1])
        except ValueError as e:
            sys.exit(f"stage_discs: {e}")
        print(f"stage_discs: {argv[1]}: + MULTIPLAYER maps {', '.join(got['maps'])}, {got['bytes'] / 1048576:.1f} MiB")
        vram_table()
        return 0
    if argv and argv[0] == "--mp-stage":   # --mp-stage [DEST] [--release]: the MULTIPLAYER-only single image (default assets_build/disc_mp) or release disc 3
        release = "--release" in argv
        rest = [a for a in argv[1:] if a != "--release"]
        dest = Path(rest[0]) if rest else (ROOT / "assets_build" / "discs" / "disc3" if release else MP_SINGLE)
        try:
            got = stage_mp(dest, single=not release)
            native_content(dest)
        except ValueError as e:
            sys.exit(f"stage_discs: {e}")
        files = {"/" + p.relative_to(dest).as_posix(): p.stat().st_size for p in dest.rglob("*") if p.is_file()}
        print(f"stage_discs: {dest}: {got['files']} files, maps {', '.join(got['maps'])}, {sum(files.values()) / 1048576:.1f} MiB data, "
              f"{'release disc 3' if release else 'MULTIPLAYER-only single image'}")
        vram_table()
        return 0
    if argv and argv[0] == "--sizes":
        src = Path(argv[1]) if len(argv) > 1 else ROOT / "assets_build" / "disc"
        elf = ROOT / "out" / "halo-dce.elf"
        boot = elf_boot_bytes(elf) if elf.is_file() else BOOT_BYTES
        mp_elf = ROOT / "out" / "halo-dce-mp.elf"
        pad = lambda n: n + (-n % mp_exec_image.ALIGN)
        exec_bytes = {"HALO.BIN": pad(boot), "MP.BIN": pad(elf_boot_bytes(mp_elf) if mp_elf.is_file() else boot)}   # F15.exec (the image copies, ELF span padded to 32)
        print(f"stage_discs: sizes of {src} (1ST_READ.BIN {boot} B); CD-R limit {CDR_SECTORS} sectors (800 MB class), release limit {DISC_LIMIT} (3 % free)")
        over = 0
        for label, n, total, sectors in size_report(src, boot, exec_bytes):
            verdict = "fits" if sectors <= DISC_LIMIT else "OVER the CD-R limit" if sectors > CDR_SECTORS else "over the 3 % margin"
            print(f"  {label:12} {n:5} files {total / 1048576:7.1f} MiB data  {sectors:7} sectors = {sectors * SECTOR / 1048576:6.1f} MiB  "
                  f"{100 * (1 - sectors / CDR_SECTORS):5.1f} % free  {verdict if label != 'single image' else '(GDemu / emulator: no limit)'}")
            over |= label != "single image" and sectors > DISC_LIMIT
        return 1 if over else 0
    src = Path(argv[0]) if argv else ROOT / "assets_build" / "disc"
    dest = Path(argv[1]) if len(argv) > 1 else ROOT / "assets_build" / "discs"
    made = stage(src, dest)
    print(f"stage_discs: {', '.join(f'disc{d} {n} files' for d, n in made.items())} -> {dest}")
    worst = 0
    for disc in made:   # the staged folders themselves, as mkdcdisc will count them (BOOT_BYTES for 1ST_READ.BIN: the ELF is built after this step)
        folder = dest / f"disc{disc}"
        files = {"/" + p.relative_to(folder).as_posix(): p.stat().st_size for p in folder.rglob("*") if p.is_file()}
        sectors = disc_sectors(files)
        print(f"  disc {disc}: {sectors} sectors ({sectors * SECTOR / 1048576:.1f} MiB), {100 * (1 - sectors / CDR_SECTORS):.1f} % of a CD-R free")
        if sectors > DISC_LIMIT:
            print(f"stage_discs: disc {disc} is past {DISC_LIMIT} sectors (an 800 MB CD-R less 3 %): move a song in ROOT_ONE_DISC "
                  f"(docs/plans/DISC_LOAD_PLAN.md \"CD-R fit\")", file=sys.stderr)
        worst = max(worst, sectors)
    return 1 if worst > CDR_SECTORS else 0  # past the margin: a warning; past the CD-R: the disc cannot burn, the build stops


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
