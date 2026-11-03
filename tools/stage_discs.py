#!/usr/bin/env python3
"""Split a staged single-disc folder into the two release discs' folders (docs/MAPS.md "Two discs", docs/plans/DISC_LOAD_PLAN.md "CD-R fit").

  python tools/stage_discs.py [SRC] [DEST]       SRC default assets_build/disc (build_map.py --map a10 + build_map.py --stage), DEST default assets_build/discs
  python tools/stage_discs.py --sizes [SRC]      copies nothing: each disc's size as mkdcdisc counts it (sectors, MiB) against the 800 MB CD-R

Each disc must burn to an 800 MB (90-minute, 405,000 sectors) CD-R, the user's ruling 2026-10-28 (mkdcdisc's own warning stays at 80 minutes, 360,000 sectors,
third_party/mkdcdisc/src/disc_layout.hpp CD_80MIN_SECTORS) and the release keeps 3 % of the 800 MB disc free (DISC_LIMIT, 392,850 sectors). DEST/disc1 and DEST/disc2 each get:
  - the map folders of that disc (src/map.c / build_map.MAPS: a10 a30 a50 b30 b40 = 1, c10 c20 c40 d20 d40 = 2; never moved between discs);
  - the root files of SRC (the menu: fonts, sounds, title music.dat, scene, logo; credits_art.pak; story_art.pak (OUTPOST story pictures); gallery.pak + its shadow proxies, which the campaign's
    Halo 2 Chief and OUTPOST's bodies read too; gallery_h2sky.bin), EXCEPT the songs in ROOT_ONE_DISC, which go to one disc only. The game finds every
    song by a presence check, so a disc lists fewer songs and never asks for the other disc;
  - the root folders of ROOT_DIRS whole (ffmusic/: FIREFIGHT's fight music, the same on both discs).
Disc 1 also gets FIREFIGHT's Flood host (build_map.stage_firefight_disc1: ffc40 when SRC has c40, else ffmaw from d40; no campaign data; a Halo: DCE departure).
DEST/disc3 (MULTIPLAYER, tools/assets/mp_maps.py; docs/archive/multiplayer/MP_PORT_PLAN.md S4) only when SRC has a built MP map folder: those folders + the root
files root_on_disc(name, 3) takes (every root file but the one-disc songs); no ROOT_DIRS (FIREFIGHT's music stays on discs 1-2). The exec images (MP.BIN on
disc 3, HALO.BIN on disc 1: arch_exec's plain images, tools/mp_exec_image.py) go in with stage_exec_image once the Makefile builds them (S7).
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

# Root files that only ONE disc carries (fnmatch pattern -> disc); every other root file goes to both. The numbers force it (docs/plans/DISC_LOAD_PLAN.md
# "CD-R fit"): with every root file on both, disc 1 is 450,000 sectors and disc 2 364,000. Only songs are split, and every reader of them probes the file:
#   audio.c tracks[] (track_present: MORE > MUSIC and the viewer list fewer songs), main.c dg_present (DISCOGRAPHY lists fewer tracks, an album with none is hidden),
#   outpost_music.h (a page whose song is missing plays the title theme), outpost_intro.h (the OUTPOST opening plays on without the Halo 2 theme),
#   level.c credits_music_path (the menu's CREDITS roll is silent without credits.dcm; the roll after d40 is on disc 2, which has it).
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
    "credits.dcm": 2,
}
# Root FOLDERS that go to both discs whole (any other root folder is a map's and goes with its map): FIREFIGHT's fight music (tools/assets/outpost_music.py, level.c FF_MUSIC_DIR).
ROOT_DIRS = ("ffmusic",)

# mkdcdisc's count (third_party/mkdcdisc/src/disc_image/disc_image.c cd_session_length_in_sectors, disc_layout.cpp): the default Audio/Data layout.
SECTOR = 2048
CD_80MIN_SECTORS = 360_000                  # disc_layout.hpp: the warning "It will not burn to standard media"
CD_74MIN_SECTORS = 333_000                  # disc_layout.cpp estimate_padding_sectors: a smaller disc is padded up to this
CD_90MIN_SECTORS = 405_000                  # a 90-minute (800 MB class) CD-R: 90 * 60 * 75 sectors; mkdcdisc still prints its 80-minute warning past 360,000
CDR_SECTORS = CD_90MIN_SECTORS              # the user's ruling 2026-10-28: the release discs require 800 MB CD-Rs (Dreamcast-Talk reports they work); was the 80-minute disc
DISC_LIMIT = CDR_SECTORS * 97 // 100        # the release keeps 3 % free: 392,850 sectors
SESSION1 = 4500 + 6750 + 150 + 300          # the audio session: lead-in, first lead-out, pregap, the 4 s silence track
SESSION2 = 4500 + 2250 + 150 + 2            # the data session: lead-in, lead-out, pregap, postgap; the ISO comes on top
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
    used = SESSION1 + (sum(sizes.values()) + boot_bytes) // SECTOR + ISO_PADDING_GUESS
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


def root_on_disc(name, disc):
    """Does root file `name` go to release disc `disc`?"""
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


def plan(src):
    """{disc: {disc path: bytes}} of the release discs from the staged folder src, without copying; disc 0 is the single image (src itself)."""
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
            if ("/" not in rel and root_on_disc(rel, disc)) or ("/" in rel and (map_disc(top) == disc or (top in ROOT_DIRS and disc != mp_maps.DISC_MP))):
                out[disc]["/" + rel] = size
    folder, files = firefight_plan(src)
    for rel, size in files.items():
        out[1][f"/{folder}/{rel}"] = size
    return out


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
                if root_on_disc(f.name, disc):
                    shutil.copy2(f, target / f.name)
                    files += 1
            elif map_disc(f.name) == disc or (f.name in ROOT_DIRS and disc != mp_maps.DISC_MP):
                shutil.copytree(f, target / f.name)
                files += sum(1 for _ in (target / f.name).rglob("*") if _.is_file())
        if disc == 1:   # FIREFIGHT's Flood host: ffc40 when src has c40 (69 ARENA A4), else ffmaw
            folder, _ = build_map.stage_firefight_disc1(target, src)
            if folder:
                files += sum(1 for _ in (target / folder).rglob("*") if _.is_file())
        made[disc] = files
    return made


def size_report(src, boot_bytes=BOOT_BYTES):
    """[(label, files, bytes, sectors)] for the single image and each release disc."""
    rows = []
    for disc, files in plan(src).items():
        rows.append(("single image" if disc == 0 else f"disc {disc}", len(files), sum(files.values()), disc_sectors(files, boot_bytes)))
    return rows


def main(argv):
    if argv and argv[0] == "--sizes":
        src = Path(argv[1]) if len(argv) > 1 else ROOT / "assets_build" / "disc"
        elf = ROOT / "out" / "halo-dce.elf"
        boot = elf_boot_bytes(elf) if elf.is_file() else BOOT_BYTES
        print(f"stage_discs: sizes of {src} (1ST_READ.BIN {boot} B); CD-R limit {CDR_SECTORS} sectors (800 MB class), release limit {DISC_LIMIT} (3 % free)")
        over = 0
        for label, n, total, sectors in size_report(src, boot):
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
