#!/usr/bin/env python3
"""The mkdcdisc -S sort file of a staged disc folder, in load order (docs/plans/DISC_LOAD_PLAN.md D2).

  python tools/disc_sort.py <disc folder> <sort file out>        one "<disc path> <weight>" line per file

mkdcdisc 0.0.4 (build/mkdcdisc/src/sort_file.cpp) gives every named file a weight; libisofs writes the data of heavier files at lower block
addresses, across directories. Without a sort file the data follows a depth-first strcmp walk, so a map's files lie in alphabetical order:
the files of one BSP load (.dcb, then the pak indexes, then the .pl) are scattered over the whole map block and every file open seeks.

Order (earlier = lower block address; weights count down from WEIGHT_TOP, below the padding file's INT_MAX):
  0. /1ST_READ.BIN (the boot executable mkdcdisc adds from -e), the first block;
  1. the root: the menu's boot files, the DREAMCAST MAGIC files, then the big files (music.dat, gallery_night.dcm, gallery.pak, credits.dcm, credits_art.pak) after the maps;
  2. each map in src/map.c order (the disc 1 maps, or the disc 2 maps, or all ten on the dev image), then FIREFIGHT_FOLDERS (disc 1's ffmaw, as a map with no BSP), and inside a map
     a. the campaign start: map.bin, weapons.bin, bodymesh.bin, tagindex.bin, shield.bin, vehicles.bin, vehpaths.bin, campaign/*;
     b. each BSP in scenario order: .dcb .dcv .dco .dcn .dlu .dcc .dcl .vis .dyl .dcf .dcw .att .pl .dcm (level.c level_view's loads);
     c. the pak files: tags, models (+ the two tier paks), bitmaps, anims, hud_sprites, impostors, vehcoll, vehfeat, objcoll, objfeat;
        then the Halo 2 HUD paks: h2hud.pak and each hosted arena's h2guns_<arena>.pak;
     d. sfx/, aivox/, ambient/;
     e. anything else (name order), so no staged file is ever left out;
     f. the streams last: audio/ and video/.
Paths are those of the disc (root excluded, "-D"), with a leading "/". mkdcdisc splits a line on white space, so a staged name with a space
is refused here. DISC_SORT=0 (Makefile) skips this file: today's order."""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import subtitle_blob  # noqa: E402  (the ONE list of the subtitle files)
WEIGHT_TOP = 1_000_000_000   # libisofs: higher = lower block; the padding file holds INT_MAX (mkdcdisc build_cd.cpp:130)
BOOT_FILE = "/1ST_READ.BIN"   # not in the folder: mkdcdisc adds the -e executable under this name, before it applies the sort file

ROOT_FILES = ("logo.argb", "logo_title.argb", "fonts.pak", "dossier_fonts.pak", "dossier_fonts_ru.pak", "dossier_fonts_ja.pak", "ja_pause.pak", "ja_settings.pak", "ja_controls.pak", "ja_video.pak", "ja_wide.pak", "dossier_fonts_el.pak", "lang_ru.bin", "lang_pt.bin", "lang_fr.bin", "lang_it.bin", "lang_de.bin", "lang_ja.bin", "lang_el.bin", "subtitle_font_latin.pak", "subtitle_font_ru.pak", "hud_fonts_ru.pak", "hud_fonts_el.pak", "subtitle_font_el.pak", "difficulty.argb", "scene.bin", "back.pcm", "cursor.pcm", "forward.pcm")   # difficulty.argb: the menu's difficulty icons, read at boot (main.c)
ROOT_FILES += ("map_marks.argb",)   # the MULTIPLAYER menus' map marks (main.c)
ROOT_STREAMS = ("music.dat", "gallery_night.dcm", "gallery_opening.dcm", "gallery_long.dcm", "gallery_ending.dcm", "gallery_h2theme.dcm", "gallery_h2sky.bin", "gallery.pak", "credits.dcm", "credits_art.pak",
                "dce_no_god_amongst_men.dcm", "dce_outpost_opening.dcm", "dce_outpost_covenant.dcm", "dce_outpost_flood.dcm", "dce_outpost_endtheme.dcm")   # gallery.pak: DREAMCAST MAGIC slice 2, 25-30 MB on each disc
START_FILES = ("map.bin", "weapons.bin", "bodymesh.bin", "tagindex.bin", "shield.bin", "vehicles.bin", "vehpaths.bin")
BSP_EXTENSIONS = (".dcb", ".dcv", ".dco", ".dcn", ".dlu", ".dcc", ".dcl", ".vis", ".dyl", ".dcf", ".dcw", ".att", ".pl", ".dcm")
PAK_FILES = ("tags.pak", "models.pak", "models_b.pak", "models_f.pak", "shadow_proxy.pak", "models_a.pak", "models_x.pak", "cross_quads.pak", "decals.pak", "bitmaps.pak", "anims.pak", "anims_ff.pak", "hud_sprites.pak", "impostors.pak",
             "vehcoll.pak", "vehfeat.pak", "objcoll.pak", "objfeat.pak") + subtitle_blob.disc_file_names()   # subtitles_<code>.bin: F-SUBTITLES-DCSB, read once per level load; right after the paks (seek ESTIMATE, not measured)
H2_HUD_PAK = "h2hud.pak"   # the Halo 2 HUD, on a host of Halo 2 arenas
H2_GUN_PAK = re.compile(r"h2guns_[a-z0-9_]+\.pak")   # one hosted arena's gun HUDs
SMALL_DIRS = ("sfx", "aivox", "ambient")
FIREFIGHT_FOLDERS = ("ffmaw", "ffc40")   # build_map.FIREFIGHT_HOST_FOLDER / FIREFIGHT_FLOOD_FOLDER: a disc 1 folder laid out like a map, ordered after the maps
FIREFIGHT_BSPS = {"ffc40": ["c40_a"]}      # build_map.FIREFIGHT_FLOOD_BSPS: ffc40's arena BSP, loaded as a map's
STREAM_DIRS = ("audio",)


def map_table(map_c=ROOT / "src" / "map.c"):
    """[(map id, [bsp names])] in src/map.c order."""
    text = map_c.read_text(encoding="utf-8")
    block = text[text.index("static const map_info_t maps[MAP_COUNT]"):]
    block = re.sub(r"/\*.*?\*/", "", block[:block.index("};")], flags=re.S)   # the entries carry comments
    out = []
    for m in re.finditer(r'\{\s*"([a-z0-9]+)",\s*"[^"]*",\s*\d+,\s*\d+,\s*\d+,\s*\{([^}]*)\}', block):
        out.append((m.group(1), re.findall(r'"([^"]+)"', m.group(2))))
    return out


def files_of(folder):
    """Every file under folder as a sorted list of disc paths ("/x/y")."""
    return sorted("/" + p.relative_to(folder).as_posix() for p in Path(folder).rglob("*") if p.is_file())


def order(folder, table=None):
    """The disc paths of folder in load order, each exactly once."""
    table = map_table() if table is None else table
    left = files_of(folder)
    have = set(left)
    out = []

    def take(path):
        if path in have:
            have.discard(path)
            out.append(path)

    for name in ROOT_FILES:
        take("/" + name)
    for path in [p for p in left if p.count("/") == 1 and p[1:] not in ROOT_STREAMS]:   # any other root file (the menu's own)
        take(path)
    table = list(table) + [(f, FIREFIGHT_BSPS.get(f, [])) for f in FIREFIGHT_FOLDERS]
    ids = [m for m, _ in table]
    for map_id, bsps in table:
        prefix = f"/{map_id}/"
        mine = sorted(p for p in have if p.startswith(prefix))
        if not mine:
            continue
        for name in START_FILES:
            take(prefix + name)
        for path in [p for p in mine if p.startswith(prefix + "campaign/")]:
            take(path)
        for bsp in bsps:
            for ext in BSP_EXTENSIONS:
                take(f"{prefix}bsp/{bsp}{ext}")
        for name in PAK_FILES:
            take(prefix + name)
        take(prefix + H2_HUD_PAK)
        for path in [p for p in mine if H2_GUN_PAK.fullmatch(p[len(prefix):])]:
            take(path)
        for d in SMALL_DIRS:
            for path in [p for p in mine if p.startswith(f"{prefix}{d}/")]:
                take(path)
        for path in [p for p in mine if not any(p.startswith(f"{prefix}{d}/") for d in STREAM_DIRS)]:   # everything else of the map
            take(path)
        for d in STREAM_DIRS:
            for path in [p for p in mine if p.startswith(f"{prefix}{d}/")]:
                take(path)
    for path in sorted(p for p in have if p.split("/")[1] not in ids and p.count("/") > 1):   # a folder that is no map
        take(path)
    for name in ROOT_STREAMS:
        take("/" + name)
    for path in sorted(have):
        take(path)
    return out


def sort_lines(folder, table=None):
    paths = order(folder, table)
    for p in paths:
        if re.search(r"\s", p):
            raise ValueError(f"mkdcdisc splits sort file lines on white space: {p!r} has a space")
    return [f"{BOOT_FILE} {WEIGHT_TOP + 1}"] + [f"{p} {WEIGHT_TOP - i}" for i, p in enumerate(paths)]


def main(argv):
    if len(argv) != 2:
        sys.exit(__doc__)
    folder, out = Path(argv[0]), Path(argv[1])
    lines = sort_lines(folder)
    out.write_text("# generated by tools/disc_sort.py: load order, one weight per file (higher = lower block)\n" + "\n".join(lines) + "\n", encoding="utf-8")
    print(f"disc_sort: {len(lines)} files from {folder} -> {out}")


if __name__ == "__main__":
    main(sys.argv[1:])
